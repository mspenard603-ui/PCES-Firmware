#!/usr/bin/env python3
"""Assemble a PCES release: one zip per board, with deltas from every earlier release's image.

    python3 tools/release/release.py --tag v1.18.0-pces_v1.1.0 --build .pio/build \
        --previous previous-zips/ --out out/

boards.json lists the boards, each of one kind:
- nrf52_ota: firmware updates over the mesh. --build holds its OTA env's build (<env>/firmware.hex
  and firmware.zip). --previous holds the board zips of earlier releases (as downloaded from
  GitHub); each one's .hex is the image a repeater runs after installing it, and the delta to the
  new image is made from it. The OTA bootloader file is carried over from the newest earlier zip
  that has it (boards.json names its version).
- esp32_ota: firmware updates over the mesh on ESP32 (two app slots, no bootloader to carry). --build
  holds its OTA env's firmware.bin and firmware-merged.bin; earlier zips' -update.bin are the images
  the deltas are made from.
- nrf52 and esp32: no firmware updates over the mesh. Their zips are named <env>_NO_OTA-<tag>.zip
  and hold the images for USB, Bluetooth or Wi-Fi (nrf52: firmware.hex and firmware.zip; esp32:
  firmware.bin and firmware-merged.bin from `pio run -t mergebin`).
Every image must be built with FIRMWARE_VERSION set to the tag.

A board sold as its own product but running another board's build (e.g. a RAK4631 inside a maker's
case) is listed with that board's env and its own bundle, title and notes, plus "same_image_as": the
other board's bundle. Its zip then also takes deltas from the other board's earlier zips, so a unit
flashed with the other board's release updates over the mesh from the first release of its own.

Writes to --out: one zip per board, images.json (what each zip holds, for senders and people
looking for their delta), SHA256SUMS-bundles and release-notes.md (a draft to edit).
Runs the same on a laptop as in the release Action (.github/workflows/pces-release.yml).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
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
sys.path.insert(0, str(HERE))
import translate_notes  # noqa: E402

IMAGES_FORMAT = 1
NRF52840_FAMILY = 0xADA52840
UF2_MAGIC_START0 = 0x0A324655
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_FAMILY = 0x2000
UF2_BLOCK = 512
UF2_PAYLOAD = 256
ERASED = b"\xff"
RULE_WIDTH = 100
KIND_OTA = "nrf52_ota"
KIND_NRF52 = "nrf52"
KIND_ESP32 = "esp32"
KIND_ESP32_OTA = "esp32_ota"
OTA_KINDS = (KIND_OTA, KIND_ESP32_OTA)
NO_OTA_SUFFIX = "_NO_OTA"
REPOSITORY = "https://github.com/mspenard603-ui/PCES-Firmware"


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
        # The last chunk is padded as erased flash, as uf2conv.py pads it.
        chunk = data[number * UF2_PAYLOAD:(number + 1) * UF2_PAYLOAD].ljust(UF2_PAYLOAD, ERASED)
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


def image_bundles(board: dict) -> list[str]:
    """The bundles whose earlier zips hold images this board may run: its own, then the board it
    shares its build with (same_image_as), if any."""
    bundles = [board["bundle"]]
    shared = board.get("same_image_as")
    if shared:
        bundles.append(shared)
    return bundles


def earlier_images(previous: Path, bundles: list[str], tag: str) -> tuple[list[Earlier], list[str]]:
    """The OTA images in earlier zips of these bundles, oldest first, and notes on zips skipped."""
    found = []
    notes = []
    for bundle in bundles:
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


BOOTLOADERS = HERE / "bootloaders"


def carried_bootloader(earlier: list[Earlier], file_name: str, folder: Path) -> Path:
    """Copy the OTA bootloader file out of the newest earlier zip that has it, else from
    tools/release/bootloaders/ (kept there so a release builds with no earlier release left)."""
    target = folder / file_name
    for item in reversed(earlier):
        with zipfile.ZipFile(item.zip_path) as zf:
            for member in zf.namelist():
                if member.endswith("/" + file_name):
                    target.write_bytes(zf.read(member))
                    return target
    kept = BOOTLOADERS / file_name
    if kept.is_file():
        shutil.copy(kept, target)
        return target
    raise ReleaseError(f"neither an earlier zip nor tools/release/bootloaders/ holds {file_name}: put it in "
                       "--previous as a board zip, or build the bootloader (docs/pces/ota-using.md, 'Building your own images')")


def bullet_notes(notes: list[str]) -> str:
    """Board notes as '- ' bullets wrapped to the template's width, after the stock-image line."""
    import textwrap

    text = ""
    for note in notes:
        lines = textwrap.wrap(note, width=RULE_WIDTH - 2)
        text += "- " + "\n  ".join(lines) + "\n"
    return text


def nrf52_ways(name: str, ble: str) -> str:
    """The Bluetooth and USB steps every nRF52 install.txt shares."""
    template = Template((HERE / "nrf52-ways.txt.in").read_text())
    return template.substitute(name=name, ble=ble)


def render_install(board: dict, tag: str, name: str, build_date: str, blname: str = "", blver: str = "") -> str:
    """The board's install.txt, from the template of its kind."""
    template_files = {KIND_OTA: "install.txt.in", KIND_NRF52: "install-nrf52.txt.in",
                      KIND_ESP32: "install-esp32.txt.in", KIND_ESP32_OTA: "install-esp32-ota.txt.in"}
    template = Template((HERE / template_files[board["kind"]]).read_text())
    values = {
        "title": board["title"], "tag": tag, "name": name, "tested": board["tested"],
        "defaults": board["defaults"], "notes": bullet_notes(board["notes"]), "build_date": build_date,
        "stock_version": tag.split("-pces")[0], "rule": "=" * RULE_WIDTH,
        "blname": blname, "blver": blver,
    }
    if board["kind"] in (KIND_OTA, KIND_NRF52):
        values["nrf52_ways"] = nrf52_ways(name, board["ble"])
    if board["kind"] == KIND_OTA:
        for key in ("blboard", "sd", "appstart", "drive", "ble"):
            values[key] = board[key]
    if board["kind"] in (KIND_ESP32, KIND_ESP32_OTA):
        values["chip"] = board["chip"]
    return template.substitute(values)


def render_about(board: dict, tag: str) -> str:
    """about.txt: what the firmware is and how it works, with the part on updates over the mesh
    that fits this board's build."""
    if board["kind"] in OTA_KINDS:
        ota_section = (HERE / "about-ota.txt").read_text()
        if board["kind"] == KIND_ESP32_OTA:
            ota_section = (HERE / "about-ota-esp32.txt").read_text()
        ota_off = "    set pces.ota off            (firmware updates over the mesh; off by default)\n"
        ota_cli = (HERE / "about-ota-cli.txt").read_text()
    else:
        ota_section = (HERE / "about-no-ota.txt").read_text()
        ota_off = ""
        ota_cli = ""
    template = Template((HERE / "about.txt").read_text())
    return template.substitute(tag=tag, ota_section=ota_section, ota_off=ota_off, ota_cli=ota_cli)


def write_zip(folder: Path, out: Path, bundle: str) -> Path:
    """Write SHA256SUMS into the folder, zip it as <bundle>/..., and remove the folder."""
    listed = sorted(p for p in folder.rglob("*") if p.is_file() and p.name != "SHA256SUMS")
    sums = "".join(f"{sha256_file(p)}  {p.relative_to(folder).as_posix()}\n" for p in listed)
    (folder / "SHA256SUMS").write_text(sums)
    zip_path = out / f"{bundle}.zip"
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
        for path in sorted(p for p in folder.rglob("*") if p.is_file()):
            zf.write(path, f"{bundle}/{path.relative_to(folder).as_posix()}")
    shutil.rmtree(folder)
    return zip_path


def fresh_folder(path: Path) -> Path:
    if path.exists():
        shutil.rmtree(path)
    path.mkdir(parents=True)
    return path


def require_version(data: bytes, tag: str, file_name: str) -> None:
    """A build without the tag as its version string was built for another release."""
    if tag.encode() not in data:
        raise ReleaseError(f"{file_name}: no version string {tag} in the image (set FIRMWARE_VERSION)")


def image_from_plain_hex(path: Path) -> tuple[bytes, int]:
    """The bytes and start address of a .hex holding one contiguous image."""
    from intelhex import IntelHex

    ih = IntelHex(str(path))
    segments = ih.segments()
    if len(segments) != 1:
        raise ReleaseError(f"{path.name}: {len(segments)} segments, expected one contiguous image")
    start, end = segments[0]
    return ih.tobinstr(start=start, end=end - 1), start


def deltas_readme(board: dict, tag: str, new: make_delta.Image, rows: list[dict], has_tests: bool = False) -> str:
    lines = [
        f"Firmware deltas to {tag} for {board['title']}",
        "",
        f"This image: body {new.body_hash.hex()} ({new.version}, len {new.body_len}).",
        "",
        "Send the .mota whose \"from body\" is the image the repeater runs. The repeater prints it:",
        "    ota image        <board> <version> target <id> body <hash> len <body length>",
    ]
    if board["kind"] == KIND_OTA:
        lines += [
            "(v1.18.0-pces1 has no `ota image`: it is the only image of that release, listed below.",
            "Its `ota status` shows a newer release's version as numbers such as 20.128.16: it reads only",
            "MeshCore's version layout. After the install the version reads correctly.)",
        ]
    lines.append("")
    for row in rows:
        if row.get("file"):
            lines.append(f"from {row['from_tag']}  body {row['from_body_hash']}  ->  {row['file']}  "
                         f"({row['size']} bytes, {row['blocks']} blocks)")
        else:
            lines.append(f"from {row['from_tag']}  body {row['from_body_hash']}  ->  USB only ({row['reason']})")
    if not rows:
        lines.append("No earlier release image of this board: install over USB (install.txt).")
    if has_tests:
        lines.append("To try an update over the mesh on it: test/README.txt (there and back to this release).")
    image_file = ".hex"
    if board["kind"] == KIND_ESP32_OTA:
        image_file = "-update.bin"
    old_name = f"OLD{image_file}"
    new_name = f"NEW{image_file}"
    lines += [
        "",
        f"Not listed (your own build): make one with tools/mota/make_delta.py from that image's {image_file}",
        "(Windows: make_delta.exe from the release page, no Python needed):",
        f"    make_delta.exe {old_name} {new_name} -o update.mota",
        "",
    ]
    return "\n".join(lines)


TEST_DIR = "deltas/test"


def load_test_image(board: dict, tag: str, new: make_delta.Image, test_build: Path) -> make_delta.Image:
    """The test build of this board: the same release built with another build date, so its body differs."""
    env = board["env"]
    file_name = "firmware.hex"
    if board["kind"] == KIND_ESP32_OTA:
        file_name = "firmware.bin"
    test = make_delta.load_image(test_build / env / file_name)
    if test.board.env != env:
        raise ReleaseError(f"test build of {env}: the image is for {test.board.env}")
    if test.ident.fw_version != motalib.pack_version(tag):
        raise ReleaseError(f"test build of {env}: built as {test.version}, not {tag}")
    if test.body_hash == new.body_hash:
        raise ReleaseError(f"test build of {env}: the same image as the release (build it with another build date)")
    return test


def test_deltas(board: dict, tag: str, new: make_delta.Image, test: make_delta.Image, folder: Path) -> list[dict]:
    """deltas/test/: this release to its test build and back, for a first release with no earlier image
    to make a delta from. Sending both exercises a whole update and leaves the node on this release."""
    (folder / TEST_DIR).mkdir()
    rows = []
    steps = [("release", new, "test", test), ("test", test, "release", new)]
    for from_name, old_image, to_name, new_image in steps:
        container = make_delta.make_delta(old_image, new_image)
        file_name = f"{TEST_DIR}/{board['bundle']}-{tag}-{from_name}-to-{to_name}.mota"
        (folder / file_name).write_bytes(container)
        rows.append({"from": from_name, "to": to_name, "from_body_hash": old_image.body_hash.hex(),
                     "to_body_hash": new_image.body_hash.hex(), "file": file_name, "size": len(container),
                     "blocks": motalib.parse_container(container).manifest.block_count,
                     "sha256": hashlib.sha256(container).hexdigest()})
    (folder / TEST_DIR / "README.txt").write_text(test_readme(board, tag, new, test, rows))
    return rows


def test_readme(board: dict, tag: str, new: make_delta.Image, test: make_delta.Image, rows: list[dict]) -> str:
    first = rows[0]
    second = rows[1]
    lines = [
        f"Test deltas for {board['title']}, {tag}",
        "",
        "This is the first release with updates over the mesh for this board, so there is no earlier image to",
        "make a delta from. These two try a whole update over the mesh and leave the node where it started:",
        "",
        f"1. {first['file'].split('/')[-1]}  ({first['size']} bytes, {first['blocks']} blocks)",
        f"   from this release (body {new.body_hash.hex()}) to its test build (body {test.body_hash.hex()}).",
        "   Send it, install it, then check:",
        f"       ver            {tag} (Build: {test_build_date_of(test)})",
        f"       ota image      ... body {test.body_hash.hex()} ...",
        f"2. {second['file'].split('/')[-1]}  ({second['size']} bytes, {second['blocks']} blocks)",
        "   from the test build back to this release. Send it, install it, and `ota image` shows",
        f"   body {new.body_hash.hex()} again.",
        "",
        "The test build is this release's source and settings, built with another build date: nothing else",
        "differs. A node left on it works like the release.",
    ]
    if board["kind"] == KIND_ESP32_OTA:
        lines += [
            "Each install is on trial for an hour: it is kept once the node hears its own advert relayed",
            "or an admin logs in to it over LoRa (`ota status`: \"confirmed by ...\"). Wait for that before step 2.",
        ]
    return "\n".join(lines) + "\n"


def test_build_date_of(image: make_delta.Image) -> str:
    """The build date the test image's `ver` shows, read from the image (the release's date + TEST_SUFFIX)."""
    found = re.search(rb"\d{1,2} [A-Z][a-z]{2} \d{4}" + re.escape(TEST_SUFFIX.encode()), image.data)
    if found is None:
        return "<date>" + TEST_SUFFIX
    return found.group(0).decode()


TEST_SUFFIX = " test"


def build_ota_board(board: dict, blver: str, tag: str, build_date: str, build: Path, previous: Path,
                    out: Path, test_build: Path | None = None) -> dict:
    """A board with firmware updates over the mesh: its images, deltas from every earlier release's
    image, install.txt and about.txt. nRF52 (nrf52_ota): .hex, .uf2, DFU zip and the OTA bootloader
    carried over. ESP32 (esp32_ota): -update.bin (the image) and -merged.bin (USB)."""
    env = board["env"]
    bundle = f"{board['bundle']}-{tag}"
    name = f"{env}-{tag}"
    is_esp32 = board["kind"] == KIND_ESP32_OTA
    blname = ""
    if not is_esp32:
        blname = f"update-{board['blboard']}_bootloader-{blver}_nosd.uf2"
    folder = fresh_folder(out / bundle)
    (folder / "deltas").mkdir()

    if is_esp32:
        image_path = folder / f"{name}-update.bin"
        shutil.copy(build / env / "firmware.bin", image_path)
        shutil.copy(build / env / "firmware-merged.bin", folder / f"{name}-merged.bin")
    else:
        image_path = folder / f"{name}.hex"
        shutil.copy(build / env / "firmware.hex", image_path)
        shutil.copy(build / env / "firmware.zip", folder / f"{name}-dfu.zip")
    new = make_delta.load_image(image_path)
    if new.board.env != env:
        raise ReleaseError(f"{image_path.name}: the image is for {new.board.env}")
    if new.ident.fw_version != motalib.pack_version(tag):
        raise ReleaseError(f"{image_path.name}: built as {new.version}, not {tag} (set FIRMWARE_VERSION)")
    if not is_esp32:
        (folder / f"{name}.uf2").write_bytes(uf2_from_image(new.data, new.board.app_base))

    earlier, notes = earlier_images(previous, image_bundles(board), tag)
    if not is_esp32:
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

    tests = []
    if not rows and test_build is not None and (test_build / env).is_dir():
        test = load_test_image(board, tag, new, test_build)
        tests = test_deltas(board, tag, new, test, folder)
    (folder / "deltas" / "README.txt").write_text(deltas_readme(board, tag, new, rows, bool(tests)))
    (folder / "install.txt").write_text(render_install(board, tag, name, build_date, blname, blver))
    (folder / "about.txt").write_text(render_about(board, tag))
    zip_path = write_zip(folder, out, bundle)

    bootloader = None
    if not is_esp32:
        bootloader = {"file": f"{bundle}/{blname}", "version": blver}
    return {
        "board": board["title"], "env": env, "kind": board["kind"], "hw_id": new.ident.hw_id,
        "target_id": f"{new.ident.target_id:08x}", "app_base": f"0x{new.board.app_base:x}",
        "zip": zip_path.name, "zip_sha256": sha256_file(zip_path),
        "image": {"file": f"{bundle}/{image_path.name}", "version": new.version, "fw_version": new.ident.fw_version,
                  "body_hash": new.body_hash.hex(), "len": new.body_len},
        "bootloader": bootloader,
        "deltas": [dict(row, file=f"{bundle}/{row['file']}") if row.get("file") else row for row in rows],
        "test_deltas": [dict(row, file=f"{bundle}/{row['file']}") for row in tests],
        "skipped": notes,
    }


def build_plain_board(board: dict, tag: str, build_date: str, build: Path, out: Path) -> dict:
    """A board without firmware updates over the mesh: its images, install.txt and about.txt."""
    env = board["env"]
    bundle = f"{board['bundle']}{NO_OTA_SUFFIX}-{tag}"
    name = f"{env}-{tag}"
    folder = fresh_folder(out / bundle)
    source = build / env
    if board["kind"] == KIND_NRF52:
        hex_path = folder / f"{name}.hex"
        shutil.copy(source / "firmware.hex", hex_path)
        shutil.copy(source / "firmware.zip", folder / f"{name}-dfu.zip")
        data, start = image_from_plain_hex(hex_path)
        require_version(data, tag, hex_path.name)
        (folder / f"{name}.uf2").write_bytes(uf2_from_image(data, start))
    elif board["kind"] == KIND_ESP32:
        update = folder / f"{name}-update.bin"
        shutil.copy(source / "firmware.bin", update)
        shutil.copy(source / "firmware-merged.bin", folder / f"{name}-merged.bin")
        require_version(update.read_bytes(), tag, update.name)
    else:
        raise ReleaseError(f"{env}: unknown kind {board['kind']}")
    (folder / "install.txt").write_text(render_install(board, tag, name, build_date))
    (folder / "about.txt").write_text(render_about(board, tag))
    zip_path = write_zip(folder, out, bundle)
    return {"board": board["title"], "env": env, "kind": board["kind"], "zip": zip_path.name,
            "zip_sha256": sha256_file(zip_path)}


# GitHub refuses a release whose text is longer than this many characters (HTTP 422, "body is too long").
# v1.1.10's first run failed that way after building everything and pushing its tag. Translations that
# don't fit go as attached files (lay_out_page); main still stops, before the tag is pushed, when the
# English alone is too long.
RELEASE_BODY_MAX = 125000

# The heading of the translations at the end of the page.
TRANSLATIONS_HEADING = "Translations"

# GitHub gives the headings of a release page no anchors (it does on a README), so release_notes puts an
# <a id> before each one. GitHub keeps the id (as user-content-<id>) and its page script scrolls to it for
# a link ending in #<id>, so every section has a URL to send: .../releases/tag/<tag>#<id>.
HEADING_PREFIX = "#"
CODE_FENCE = "```"


def heading_slug(title: str) -> str:
    """A heading's anchor as GitHub makes one on a README: lower case, letters, digits, '-' and '_'
    kept, spaces made '-', everything else dropped. "LoRa-OTA: Updating over the mesh" ->
    "lora-ota-updating-over-the-mesh"."""
    kept = []
    for character in title.strip().lower():
        if character.isalnum() or character in "-_":
            kept.append(character)
        elif character == " ":
            kept.append("-")
    return "".join(kept)


def heading_lines(text: str) -> list:
    """The indices of text's Markdown heading lines, code blocks left out."""
    indices = []
    in_code = False
    for index, line in enumerate(text.split("\n")):
        if line.startswith(CODE_FENCE):
            in_code = not in_code
        elif not in_code and line.startswith(HEADING_PREFIX):
            indices.append(index)
    return indices


def heading_title(line: str) -> str:
    return line.lstrip(HEADING_PREFIX).strip()


def anchor_headings(text: str, ids: list) -> str:
    """text with an empty <a id> before each heading, the ids in heading order."""
    lines = text.split("\n")
    for index, anchor in reversed(list(zip(heading_lines(text), ids))):
        lines[index:index] = [f'<a id="{anchor}"></a>', ""]
    return "\n".join(lines)


def heading_ids(text: str, taken: set, prefix: str = "") -> list:
    """An id for each heading of text, from its title, made unique against taken (as GitHub does:
    -1, -2 for a repeat), and added to taken."""
    lines = text.split("\n")
    ids = []
    for index in heading_lines(text):
        base = prefix + heading_slug(heading_title(lines[index]))
        anchor = base
        repeat = 0
        while anchor in taken:
            repeat += 1
            anchor = f"{base}-{repeat}"
        taken.add(anchor)
        ids.append(anchor)
    return ids


def translation_id(language) -> str:
    """The anchor of a language's section at the end of the page."""
    return f"translation-{language.code}"


def translations_present(translations: Path | None) -> list:
    """The languages translate_notes.py made a translation for, in translate_notes.LANGUAGES order."""
    if translations is None:
        return []
    present = []
    for language in translate_notes.LANGUAGES:
        if (translations / f"release-notes.{language.code}.md.in").exists():
            present.append(language)
    return present


def translations_line(languages: list) -> str:
    """One line for the top of the page, pointing to the translations at the end (empty without any)."""
    if not languages:
        return ""
    names = " · ".join(f"[{language.name}](#{translation_id(language)})" for language in languages)
    return f"🌐 {names} (machine translations, at the end of this page)\n\n"


def translated_ids(body: str, english_ids: list, language, taken: set) -> list:
    """The anchors of a translation's headings: the English ones with the language code in front
    (es-lora-ota-updating-over-the-mesh), so a link names the same section in every language; from the
    translated titles instead when the translation has a different number of headings."""
    if len(heading_lines(body)) != len(english_ids):
        return heading_ids(body, taken, f"{language.code}-")
    ids = []
    for english in english_ids:
        anchor = f"{language.code}-{english}"
        taken.add(anchor)
        ids.append(anchor)
    return ids


def translated_body(fields: dict, translations: Path, language, english_ids: list, taken: set) -> str:
    """A language's translation, filled in like the English, with anchors on its headings."""
    path = translations / f"release-notes.{language.code}.md.in"
    body = Template(path.read_text()).safe_substitute(fields).strip()
    return anchor_headings(body, translated_ids(body, english_ids, language, taken))


def translated_sections(fields: dict, translations: Path | None, languages: list, english_ids: list,
                        taken: set) -> str:
    """The translations, filled in like the English, under one heading at the end of the page, each
    a section that opens on a click, with anchors on the section and its headings. Empty without
    translations."""
    if not languages:
        return ""
    sections = []
    for language in languages:
        body = translated_body(fields, translations, language, english_ids, taken)
        sections.append(f'<a id="{translation_id(language)}"></a>\n\n'
                        f"<details>\n<summary><b>{language.label}</b></summary>\n\n{body}\n\n</details>\n")
    heading = f"## {TRANSLATIONS_HEADING}"
    heading_anchor = heading_ids(heading, taken)
    return "\n---\n\n" + anchor_headings(heading, heading_anchor) + "\n\n" + "\n".join(sections)


def attachment_name(language) -> str:
    """The file a translation is attached to the release as, when the page has no room for it."""
    return f"release-notes.{language.code}.md"


def attachment_url(tag: str, language) -> str:
    return f"{REPOSITORY}/releases/download/{tag}/{attachment_name(language)}"


def attached_translations_line(languages: list, tag: str) -> str:
    """The language line for a page whose translations are attached files."""
    names = " · ".join(f"[{language.name}]({attachment_url(tag, language)})" for language in languages)
    return f"🌐 {names} (machine translations, attached to this release)\n\n"


def lay_out_page(english: str, fields: dict, translations: Path | None, tag: str) -> tuple[str, dict]:
    """The release page and the files to attach to the release: {file name: text}.

    The translations go on the page, each a section at the end that opens on a click, while the whole
    page stays within RELEASE_BODY_MAX. When it would not, the page keeps only the English, and each
    translation is attached as release-notes.<code>.md, linked from the language line at the top.
    english is the filled-in English without anchors."""
    languages = translations_present(translations)
    english = english.rstrip()
    taken = {translation_id(language) for language in translate_notes.LANGUAGES}
    english_ids = heading_ids(english, taken)
    anchored = anchor_headings(english, english_ids)
    page = (translations_line(languages) + anchored + "\n"
            + translated_sections(fields, translations, languages, english_ids, set(taken)))
    if len(page) <= RELEASE_BODY_MAX:
        return page, {}
    attachments = {}
    for language in languages:
        body = translated_body(fields, translations, language, english_ids, set(taken))
        attachments[attachment_name(language)] = f"# {language.label}\n\n{body}\n"
    return attached_translations_line(languages, tag) + anchored + "\n", attachments


def release_notes(tag: str, ota_entries: list[dict], plain_entries: list[dict],
                  translations: Path | None = None) -> tuple[str, dict]:
    """The release page text and the files to attach: what it is, how it works, the downloads and
    the deltas. With translations: a line at the top naming them, and at the end each one as a
    section that opens on a click, so the English comes first (GitHub's release list shows only the
    start of the text); attached files instead when the page would be too long (lay_out_page)."""
    template = Template((HERE / "release-notes.md.in").read_text())
    rows = []
    for entry in ota_entries:
        rows.append(f"| {entry['board']} | `{entry['zip']}` | yes |")
    for entry in plain_entries:
        rows.append(f"| {entry['board']} | `{entry['zip']}` | NO_OTA |")
    deltas = []
    for entry in ota_entries:
        deltas.append(f"**{entry['board']}**: this release's image has body `{entry['image']['body_hash']}`.")
        for row in entry["deltas"]:
            if row.get("file"):
                deltas.append(f"- from {row['from_tag']} (body `{row['from_body_hash']}`): "
                              f"{row['size']} bytes, {row['blocks']} blocks")
            else:
                deltas.append(f"- from {row['from_tag']} (body `{row['from_body_hash']}`): USB only")
        if not entry["deltas"]:
            deltas.append("- none: no earlier release image of this board")
        if entry.get("test_deltas"):
            deltas.append("- to try an update over the mesh: `deltas/test/`, to a test build and back")
        deltas.append("")
    fields = {"tag": tag, "repository": REPOSITORY, "downloads": "\n".join(rows),
              "deltas": "\n".join(deltas).rstrip() + "\n"}
    return lay_out_page(template.substitute(fields), fields, translations, tag)


def shared_image_problem(boards: list[dict]) -> str | None:
    """What is wrong with the boards' same_image_as fields, or None. Each must name another OTA board
    of the same env and kind, and two boards may share an env only that way."""
    by_bundle = {board["bundle"]: board for board in boards}
    for board in boards:
        shared = board.get("same_image_as")
        if not shared:
            continue
        other = by_bundle.get(shared)
        if other is None or other is board:
            return f"{board['bundle']}: same_image_as names no other board ({shared})"
        if other["env"] != board["env"] or other["kind"] != board["kind"]:
            return f"{board['bundle']}: same_image_as {shared} is another build"
        if board["kind"] not in OTA_KINDS:
            return f"{board['bundle']}: same_image_as is for boards with updates over the mesh"
    envs = {}
    for board in boards:
        if board.get("same_image_as"):
            continue
        if board["env"] in envs:
            return f"{board['bundle']} and {envs[board['env']]} share {board['env']}: mark one same_image_as the other"
        envs[board["env"]] = board["bundle"]
    return None


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Assemble the PCES release zips with deltas.")
    parser.add_argument("--tag", required=True, help="the release tag, e.g. v1.18.0-pces_v1.1.0")
    parser.add_argument("--build", type=Path, required=True, help="PlatformIO build dir (.pio/build)")
    parser.add_argument("--previous", type=Path, required=True, help="earlier releases' board zips")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--build-date", required=True, help="as `ver` shows it, e.g. '6 Dec 2026'")
    parser.add_argument("--test-build", type=Path, default=None,
                        help="build dir of the OTA boards built with the build date + ' test': deltas/test/ "
                             "for a board with no earlier release image")
    parser.add_argument("--boards", type=Path, default=HERE / "boards.json",
                        help="the board list (default: boards.json next to this script)")
    parser.add_argument("--translations", type=Path, default=None,
                        help="translate_notes.py's output: release-notes.<code>.md.in, one per language")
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
    config = json.loads(args.boards.read_text())
    problem = shared_image_problem(config["boards"])
    if problem:
        print(f"error: {args.boards.name}: {problem}", file=sys.stderr)
        return 1
    args.out.mkdir(parents=True, exist_ok=True)
    ota_entries = []
    plain_entries = []
    try:
        for board in config["boards"]:
            if board["kind"] in OTA_KINDS:
                entry = build_ota_board(board, config["bootloader_version"], args.tag, args.build_date,
                                        args.build, args.previous, args.out, args.test_build)
                ota_entries.append(entry)
                print(f"{entry['zip']}: {len(entry['deltas'])} earlier image(s)")
                for note in entry["skipped"]:
                    print(f"  {note}")
            else:
                entry = build_plain_board(board, args.tag, args.build_date, args.build, args.out)
                plain_entries.append(entry)
                print(f"{entry['zip']}")
    except (ReleaseError, make_delta.DeltaError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1

    images = {"format": IMAGES_FORMAT, "tag": args.tag, "fw_version": motalib.pack_version(args.tag),
              "boards": ota_entries, "no_ota": plain_entries}
    (args.out / "images.json").write_text(json.dumps(images, indent=2) + "\n")
    zips = sorted(args.out.glob("*.zip"))
    (args.out / "SHA256SUMS-bundles").write_text("".join(f"{sha256_file(p)}  {p.name}\n" for p in zips))
    notes, attachments = release_notes(args.tag, ota_entries, plain_entries, args.translations)
    if len(notes) > RELEASE_BODY_MAX:
        print(f"error: the English release notes alone are {len(notes)} characters; GitHub takes at most "
              f"{RELEASE_BODY_MAX} on a release page (shorten release-notes.md.in)", file=sys.stderr)
        return 1
    (args.out / "release-notes.md").write_text(notes)
    for name, text in attachments.items():
        (args.out / name).write_text(text)
    if attachments:
        print(f"release notes: translations attached as files ({len(attachments)}), the page would be too long")
    return 0


if __name__ == "__main__":
    sys.exit(main())
