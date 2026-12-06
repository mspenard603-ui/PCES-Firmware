#!/usr/bin/env python3
"""Make a firmware delta (.mota) from one PCES OTA image to another.

A .mota delta takes a repeater from the exact image it runs to a new one. It is built from both
images and checked here by applying it, as the bootloader will:

    python3 tools/mota/make_delta.py FROM TO -o delta.mota

FROM and TO are each a firmware .hex of an OTA build (the `_pces_ota` env's firmware.hex, or the
.hex in a release zip) or a release zip itself. Both must be builds for the same board. The
repeater's `ota image` command prints the body hash of the image it runs: FROM must have that hash.

Exit status: 0 written; 1 an error (wrong files, the check by applying failed); 2 the delta is too
big to stage on the board (update that one over USB). No network, no Commsol: detools and intelhex
only (pip install detools intelhex).
"""

from __future__ import annotations

import argparse
import io
import sys
import zipfile
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import motalib  # noqa: E402

BLOCK_SIZE = 1024             # bytes per block on air (docs/pces/ota.md)
SEGMENT_SIZE = 4096           # detools in-place segment = the nRF52 flash page
INPLACE_MEMORY = 0x98000      # the bootloader's apply workspace from the app base (OtaFlashLayout_nrf52.h)
FS_START = 0xD4000            # staging ceiling: the filesystem starts here (OtaFlashLayout_nrf52.h)
FLASH_PAGE = 4096
COMPRESSION = "crle"

EXIT_OK = 0
EXIT_ERROR = 1
EXIT_TOO_BIG = 2


@dataclass(frozen=True)
class Board:
    """A board with a PCES OTA build: its env name and where its application starts in flash."""
    env: str
    app_base: int
    title: str

    @property
    def target_id(self) -> int:
        return motalib.target_id_for_env(self.env)


# Boards tested with firmware updates over the mesh. Add a board here once its OTA env has been
# tested on a device (an update over the air, and a power cut during one).
BOARDS = [
    Board("SenseCap_Solar_repeater_pces_ota", 0x27000, "Seeed SenseCAP Solar"),
    Board("Heltec_tower_v2_repeater_pces_ota", 0x26000, "Heltec MeshTower S1 V2"),
]


class DeltaError(Exception):
    """A reason no delta can be made from these files."""


class TooBigError(DeltaError):
    """The delta was made but the board can't stage it."""


@dataclass
class Image:
    """One firmware image: the bytes from the app base to the end of its EndF trailer."""
    name: str
    data: bytes
    board: Board
    ident: motalib.FwIdent
    body_hash: bytes

    @property
    def body_len(self) -> int:
        """The image without its EndF trailer: the length `ota image` prints."""
        return len(self.data) - motalib.ENDF_LEN

    @property
    def version(self) -> str:
        return motalib.version_name(self.ident.fw_version)


def board_for_target(target_id: int) -> Board:
    for board in BOARDS:
        if board.target_id == target_id:
            return board
    raise DeltaError(f"target {target_id:08x} is not a board with tested PCES OTA support")


def hex_from_zip(path: Path) -> tuple[str, str]:
    """The OTA image .hex inside a release zip: (its name, its text)."""
    with zipfile.ZipFile(path) as zf:
        names = [n for n in zf.namelist() if n.endswith(".hex") and "_pces_ota" in n]
        if len(names) != 1:
            raise DeltaError(f"{path.name}: expected one _pces_ota .hex inside, found {len(names)}")
        return names[0], zf.read(names[0]).decode("ascii")


def image_from_hex_text(name: str, text: str) -> Image:
    """Read an nRF52 application .hex: one contiguous run from the app base, ending in EndF."""
    from intelhex import IntelHex

    ih = IntelHex(io.StringIO(text))
    segments = ih.segments()
    if len(segments) != 1:
        raise DeltaError(f"{name}: expected the application only (one contiguous region), found {len(segments)}")
    start, end = segments[0]
    data = ih.tobinarray(start=start, size=end - start).tobytes()
    ident = motalib.parse_endf_ident(data)
    if ident is None:
        raise DeltaError(f"{name}: no EndF trailer at the end (not an OTA build)")
    board = board_for_target(ident.target_id)
    if start != board.app_base:
        raise DeltaError(f"{name}: starts at 0x{start:x}; {board.title} applications start at 0x{board.app_base:x}")
    _, body_hash = motalib.parse_endf(data)
    return Image(name=name, data=data, board=board, ident=ident, body_hash=body_hash)


def load_image(path: Path) -> Image:
    if path.suffix.lower() == ".zip":
        name, text = hex_from_zip(path)
        return image_from_hex_text(f"{path.name}:{name}", text)
    if path.suffix.lower() == ".hex":
        return image_from_hex_text(path.name, path.read_text(encoding="ascii"))
    raise DeltaError(f"{path.name}: give a .hex or a release .zip")


def make_patch(old: bytes, new: bytes) -> bytes:
    import detools

    patch = io.BytesIO()
    detools.create_patch(io.BytesIO(old), io.BytesIO(new), patch, compression=COMPRESSION,
                         patch_type="in-place", memory_size=INPLACE_MEMORY, segment_size=SEGMENT_SIZE)
    return patch.getvalue()


def apply_patch(old: bytes, patch: bytes) -> bytes:
    """Apply an in-place patch as the bootloader does: the old image at the start of the workspace."""
    import detools

    workspace = bytearray(b"\xff" * INPLACE_MEMORY)
    workspace[:len(old)] = old
    memory = io.BytesIO(workspace)
    size = detools.apply_patch_in_place(memory, io.BytesIO(patch))
    return memory.getvalue()[:size]


def stage_start(board: Board, old: Image, container_size: int) -> int | None:
    """Where the repeater stages a .mota of this size, or None when it can't.

    The repeater places it page-aligned so it ends at FS_START (mota_nrf52_stage_plan). It must start
    above the running image, and above the bootloader's apply workspace, or the apply can't finish.
    """
    start = (FS_START - container_size) & ~(FLASH_PAGE - 1)
    lowest = max(board.app_base + len(old.data), board.app_base + INPLACE_MEMORY)
    if start < lowest:
        return None
    return start


def staging_room(board: Board) -> int:
    """The largest .mota the board can stage (when the running image is below the workspace end)."""
    return FS_START - (board.app_base + INPLACE_MEMORY)


def make_delta(old: Image, new: Image) -> bytes:
    """The .mota taking `old` to `new`, checked by applying it. Raises DeltaError / TooBigError."""
    if old.board != new.board:
        raise DeltaError(f"{old.name} is for {old.board.title}, {new.name} for {new.board.title}")
    if old.body_hash == new.body_hash:
        raise DeltaError("both files are the same image (same body hash)")
    if len(new.data) > INPLACE_MEMORY:
        raise DeltaError(f"{new.name}: {len(new.data)} bytes, more than the apply workspace ({INPLACE_MEMORY})")

    patch = make_patch(old.data, new.data)
    if apply_patch(old.data, patch) != new.data:
        raise DeltaError("the delta, applied to the old image, does not give the new one")

    manifest = motalib.build_manifest(
        target_id=new.ident.target_id, fw_version=new.ident.fw_version, image_size=len(new.data),
        payload=patch, block_size=BLOCK_SIZE, image_hash=motalib.sha256(new.data),
        codec_id=motalib.CODEC_DETOOLS_INPLACE, is_full=False, base_hash=old.body_hash, hw_id=new.ident.hw_id)
    container = motalib.build_container(manifest, patch)

    problems = motalib.verify(motalib.parse_container(container))
    if problems:
        raise DeltaError("the container does not check: " + "; ".join(problems))
    if stage_start(old.board, old, len(container)) is None:
        raise TooBigError(f"the delta is {len(container)} bytes; {old.board.title} can stage at most "
                          f"{staging_room(old.board)}: update over USB")
    return container


def describe(image: Image) -> str:
    return f"{image.board.env} {image.version} body {image.body_hash.hex()} len {image.body_len}"


def default_output(old: Image, new: Image) -> str:
    return f"{new.board.env}-{old.version}_{old.body_hash.hex()[:8]}-to-{new.version}.mota"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Make a .mota delta from one PCES OTA image to another.")
    parser.add_argument("old", type=Path, help="the image the repeater runs: .hex or release .zip")
    parser.add_argument("new", type=Path, help="the image to update it to: .hex or release .zip")
    parser.add_argument("-o", "--output", type=Path, help="the .mota to write (default: a name from both versions)")
    args = parser.parse_args(argv)

    try:
        old = load_image(args.old)
        new = load_image(args.new)
        print(f"from {describe(old)}")
        print(f"to   {describe(new)}")
        container = make_delta(old, new)
    except TooBigError as e:
        print(f"too big: {e}", file=sys.stderr)
        return EXIT_TOO_BIG
    except (DeltaError, OSError, ValueError) as e:
        print(f"error: {e}", file=sys.stderr)
        return EXIT_ERROR

    output = args.output
    if output is None:
        output = Path(default_output(old, new))
    output.write_bytes(container)
    blocks = motalib.parse_container(container).manifest.block_count
    print(f"wrote {output} ({len(container)} bytes, {blocks} blocks of {BLOCK_SIZE}); checked by applying it")
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
