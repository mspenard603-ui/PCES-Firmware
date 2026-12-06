#!/usr/bin/env python3
"""Assemble a PCES release: one zip per board, with deltas from every earlier release's image.

    python3 tools/release/release.py --tag v1.18.0-pces_v1.1.0 --build .pio/build \
        --previous previous-zips/ --out out/

--build holds the PlatformIO build of each board's OTA env (<env>/firmware.hex and firmware.zip),
built with FIRMWARE_VERSION set to the tag. --previous holds the board zips of earlier releases
(as downloaded from GitHub); each one's .hex is the image a repeater runs after installing it,
and the delta to the new image is made from it. The OTA bootloader file is carried over from the
newest earlier zip that has it (boards.json names its version).

Writes to --out: <bundle>-<tag>.zip per board, images.json (what each zip holds, for senders and
people looking for their delta), SHA256SUMS-bundles and release-notes.md (a draft to edit).
Runs the same on a laptop as in the release Action (.github/workflows/pces-release.yml).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import struct
import sys
import zipfile
from dataclasses import dataclass
from pathlib import Path
from string import Template

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "mota"))
import make_delta  # noqa: E402
import motalib  # noqa: E402

IMAGES_FORMAT = 1
NRF52840_FAMILY = 0xADA52840
UF2_MAGIC_START0 = 0x0A324655
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_FAMILY = 0x2000
UF2_BLOCK = 512
UF2_PAYLOAD = 256
RULE_WIDTH = 100


class ReleaseError(Exception):
    pass


@dataclass
class Earlier:
    """An earlier release's image of one board."""
    tag: str
    zip_path: Path
    image: make_delta.Image


def sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def tag_order(tag: str) -> int:
    return motalib.pack_version(tag)


def uf2_from_image(data: bytes, base: int, family: int = NRF52840_FAMILY) -> bytes:
    """A UF2 file of an image at `base`, block for block as uf2conv.py makes it from the .hex."""
    if base % UF2_PAYLOAD != 0:
        raise ReleaseError(f"base 0x{base:x} is not {UF2_PAYLOAD}-byte aligned")
    count = (len(data) + UF2_PAYLOAD - 1) // UF2_PAYLOAD
    out = bytearray()
    for number in range(count):
        chunk = data[number * UF2_PAYLOAD:(number + 1) * UF2_PAYLOAD].ljust(UF2_PAYLOAD, b"\0")
        header = struct.pack("<IIIIIIII", UF2_MAGIC_START0, UF2_MAGIC_START1, UF2_FLAG_FAMILY,
                             base + number * UF2_PAYLOAD, UF2_PAYLOAD, number, count, family)
        block = header + chunk
        block = block.ljust(UF2_BLOCK - 4, b"\0") + struct.pack("<I", UF2_MAGIC_END)
        out += block
    return bytes(out)


def tag_from_zip_name(path: Path, bundle: str) -> str | None:
    """'SenseCap_Solar_repeater-v1.18.0-pces1.zip' -> 'v1.18.0-pces1' for that bundle, else None."""
    prefix = f"{bundle}-"
    if not path.name.startswith(prefix) or path.suffix != ".zip":
        return None
    return path.name[len(prefix):-len(".zip")]


def earlier_images(previous: Path, bundle: str, tag: str) -> tuple[list[Earlier], list[str]]:
    """The OTA images in earlier zips of this board, oldest first, and notes on zips skipped."""
    found = []
    notes = []
    for path in sorted(previous.glob(f"{bundle}-*.zip")):
        earlier_tag = tag_from_zip_name(path, bundle)
        if earlier_tag is None or earlier_tag == tag:
            continue
        try:
            image = make_delta.load_image(path)
        except make_delta.DeltaError as e:
            notes.append(f"{path.name}: skipped ({e})")
            continue
        found.append(Earlier(earlier_tag, path, image))
    found.sort(key=lambda e: tag_order(e.tag))
    return found, notes


def carried_bootloader(earlier: list[Earlier], file_name: str, folder: Path) -> Path:
    """Copy the OTA bootloader file out of the newest earlier zip that has it."""
    for item in reversed(earlier):
        with zipfile.ZipFile(item.zip_path) as zf:
            for member in zf.namelist():
                if member.endswith("/" + file_name):
                    target = folder / file_name
                    target.write_bytes(zf.read(member))
                    return target
    raise ReleaseError(f"no earlier zip holds {file_name}: put it in --previous as a board zip, or "
                       "build the bootloader (docs/pces/ota.md)")


def bullet_notes(notes: list[str]) -> str:
    """Board notes as '- ' bullets wrapped to the template's width, after the stock-image line."""
    import textwrap

    text = ""
    for note in notes:
        lines = textwrap.wrap(note, width=RULE_WIDTH - 2)
        text += "- " + "\n  ".join(lines) + "\n"
    return text


def render_install(board: dict, tag: str, name: str, blname: str, blver: str, build_date: str) -> str:
    template = Template((HERE / "install.txt.in").read_text())
    stock_version = tag.split("-pces")[0]
    return template.substitute(
        title=board["title"], tag=tag, name=name, blname=blname, blver=blver, blboard=board["blboard"],
        tested=board["tested"], defaults=board["defaults"], sd=board["sd"], appstart=board["appstart"],
        drive=board["drive"], ble=board["ble"], notes=bullet_notes(board["notes"]), build_date=build_date,
        stock_version=stock_version, rule="=" * RULE_WIDTH)


def deltas_readme(board: dict, tag: str, new: make_delta.Image, rows: list[dict]) -> str:
    lines = [
        f"Firmware deltas to {tag} for {board['title']}",
        "",
        f"This image: body {new.body_hash.hex()} ({new.version}, len {new.body_len}).",
        "",
        "Send the .mota whose \"from body\" is the image the repeater runs. The repeater prints it:",
        "    ota image        <board> <version> target <id> body <hash> len <body length>",
        "(v1.18.0-pces1 has no `ota image`: it is the only image of that release, listed below.",
        "Its `ota status` shows a newer release's version as numbers such as 20.128.16: it reads only",
        "MeshCore's version layout. After the install the version reads correctly.)",
        "",
    ]
    for row in rows:
        if row.get("file"):
            lines.append(f"from {row['from_tag']}  body {row['from_body_hash']}  ->  {row['file']}  "
                         f"({row['size']} bytes, {row['blocks']} blocks)")
        else:
            lines.append(f"from {row['from_tag']}  body {row['from_body_hash']}  ->  USB only ({row['reason']})")
    if not rows:
        lines.append("No earlier release image of this board: install over USB (install.txt).")
    lines += [
        "",
        "Not listed (your own build): make one with tools/mota/make_delta.py from that image's .hex",
        "(Windows: make_delta.exe from the release page, no Python needed):",
        "    make_delta.exe OLD.hex NEW.hex -o update.mota",
        "",
    ]
    return "\n".join(lines)


def build_board(board: dict, blver: str, tag: str, build_date: str, build: Path, previous: Path,
                out: Path) -> dict:
    env = board["env"]
    bundle = f"{board['bundle']}-{tag}"
    name = f"{env}-{tag}"
    blname = f"update-{board['blboard']}_bootloader-{blver}_nosd.uf2"
    folder = out / bundle
    if folder.exists():
        shutil.rmtree(folder)
    (folder / "deltas").mkdir(parents=True)

    hex_path = folder / f"{name}.hex"
    shutil.copy(build / env / "firmware.hex", hex_path)
    shutil.copy(build / env / "firmware.zip", folder / f"{name}-dfu.zip")
    new = make_delta.load_image(hex_path)
    if new.board.env != env:
        raise ReleaseError(f"{hex_path.name}: the image is for {new.board.env}")
    if new.ident.fw_version != motalib.pack_version(tag):
        raise ReleaseError(f"{hex_path.name}: built as {new.version}, not {tag} (set FIRMWARE_VERSION)")
    (folder / f"{name}.uf2").write_bytes(uf2_from_image(new.data, new.board.app_base))

    earlier, notes = earlier_images(previous, board["bundle"], tag)
    carried_bootloader(earlier, blname, folder)

    rows = []
    seen = set()
    for item in earlier:
        body = item.image.body_hash.hex()
        if body in seen or item.image.body_hash == new.body_hash:
            continue
        seen.add(body)
        row = {"from_tag": item.tag, "from_version": item.image.version, "from_body_hash": body,
               "from_len": item.image.body_len}
        try:
            container = make_delta.make_delta(item.image, new)
        except make_delta.TooBigError as e:
            row["reason"] = str(e)
            rows.append(row)
            continue
        file_name = f"deltas/{board['bundle']}-{item.tag}-to-{tag}.mota"
        (folder / file_name).write_bytes(container)
        row["file"] = file_name
        row["size"] = len(container)
        row["blocks"] = motalib.parse_container(container).manifest.block_count
        row["sha256"] = hashlib.sha256(container).hexdigest()
        rows.append(row)

    (folder / "deltas" / "README.txt").write_text(deltas_readme(board, tag, new, rows))
    (folder / "install.txt").write_text(render_install(board, tag, name, blname, blver, build_date))
    about = Template((HERE / "about.txt").read_text()).safe_substitute(tag=tag)
    (folder / "about.txt").write_text(about)

    listed = sorted(p for p in folder.rglob("*") if p.is_file() and p.name not in ("SHA256SUMS",))
    sums = "".join(f"{sha256_file(p)}  {p.relative_to(folder).as_posix()}\n" for p in listed)
    (folder / "SHA256SUMS").write_text(sums)

    zip_path = out / f"{bundle}.zip"
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
        for path in sorted(p for p in folder.rglob("*") if p.is_file()):
            zf.write(path, f"{bundle}/{path.relative_to(folder).as_posix()}")
    shutil.rmtree(folder)

    return {
        "board": board["title"], "env": env, "hw_id": new.ident.hw_id,
        "target_id": f"{new.ident.target_id:08x}", "app_base": f"0x{new.board.app_base:x}",
        "zip": zip_path.name, "zip_sha256": sha256_file(zip_path),
        "image": {"file": f"{bundle}/{name}.hex", "version": new.version, "fw_version": new.ident.fw_version,
                  "body_hash": new.body_hash.hex(), "len": new.body_len},
        "bootloader": {"file": f"{bundle}/{blname}", "version": blver},
        "deltas": [dict(row, file=f"{bundle}/{row['file']}") if row.get("file") else row for row in rows],
        "skipped": notes,
    }


def release_notes(tag: str, entries: list[dict]) -> str:
    lines = [f"PCES repeater firmware {tag}", "", "One zip per board; install.txt inside says how.", ""]
    for entry in entries:
        lines.append(f"### {entry['board']}: `{entry['zip']}`")
        lines.append(f"Image body `{entry['image']['body_hash']}`. Updates over the mesh to it:")
        for row in entry["deltas"]:
            if row.get("file"):
                lines.append(f"- from {row['from_tag']} (body `{row['from_body_hash']}`): {row['size']} bytes, "
                             f"{row['blocks']} blocks")
            else:
                lines.append(f"- from {row['from_tag']} (body `{row['from_body_hash']}`): USB only")
        if not entry["deltas"]:
            lines.append("- none (no earlier image)")
        lines.append("")
    lines.append("images.json lists every image and delta (for senders). Other images: tools/mota/make_delta.py, "
                 "or make_delta.exe on Windows (attached here, no Python needed).")
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Assemble the PCES release zips with deltas.")
    parser.add_argument("--tag", required=True, help="the release tag, e.g. v1.18.0-pces_v1.1.0")
    parser.add_argument("--build", type=Path, required=True, help="PlatformIO build dir (.pio/build)")
    parser.add_argument("--previous", type=Path, required=True, help="earlier releases' board zips")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--build-date", required=True, help="as `ver` shows it, e.g. '6 Dec 2026'")
    args = parser.parse_args(argv)

    if not motalib.is_pces_release(args.tag):
        print(f"error: {args.tag} is not a PCES release tag (vX.Y.Z-pces_vA.B.C: MeshCore X.Y.Z, PCES A.B.C)",
              file=sys.stderr)
        return 1
    try:
        motalib.pack_version(args.tag)
    except ValueError as e:
        print(f"error: {args.tag}: {e}", file=sys.stderr)
        return 1
    config = json.loads((HERE / "boards.json").read_text())
    args.out.mkdir(parents=True, exist_ok=True)
    entries = []
    try:
        for board in config["boards"]:
            entry = build_board(board, config["bootloader_version"], args.tag, args.build_date, args.build,
                                args.previous, args.out)
            entries.append(entry)
            print(f"{entry['zip']}: {len(entry['deltas'])} earlier image(s)")
            for note in entry["skipped"]:
                print(f"  {note}")
    except (ReleaseError, make_delta.DeltaError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1

    images = {"format": IMAGES_FORMAT, "tag": args.tag, "fw_version": motalib.pack_version(args.tag),
              "boards": entries}
    (args.out / "images.json").write_text(json.dumps(images, indent=2) + "\n")
    zips = sorted(args.out.glob("*.zip"))
    (args.out / "SHA256SUMS-bundles").write_text("".join(f"{sha256_file(p)}  {p.name}\n" for p in zips))
    (args.out / "release-notes.md").write_text(release_notes(args.tag, entries))
    return 0


if __name__ == "__main__":
    sys.exit(main())
