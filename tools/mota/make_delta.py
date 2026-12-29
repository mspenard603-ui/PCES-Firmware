#!/usr/bin/env python3
"""Make a firmware delta (.mota) from one PCES OTA image to another.

A .mota delta takes a repeater from the exact image it runs to a new one. It is built from both
images and checked here by applying it, as the bootloader will:

    python3 tools/mota/make_delta.py FROM TO -o delta.mota

FROM and TO are each an image of an OTA build or a release zip holding one: for an nRF52 board the
`_pces_ota` env's firmware.hex (or the .hex in a release zip), for an ESP32 board its firmware.bin (or
the -update.bin in a release zip). Both must be builds for the same board. The repeater's `ota image`
command prints the body hash of the image it runs: FROM must have that hash.

nRF52 boards take an in-place delta, applied by the OTA bootloader over the running image. ESP32 boards
take a sequential delta, decoded by the firmware into the spare app slot, which boots pending verify
and rolls back unless an admin logs in over LoRa within an hour. For ESP32 the delta is compressed with
LZMA (codec 3, about a quarter the size) when the image FROM can decode it (its codecs marker lists 3),
else with crle (codec 1); --crle forces crle.

Exit status: 0 written; 1 an error (wrong files, the check by applying failed); 2 the delta is too
big to stage on the board (update that one over USB). No network, no Commsol: detools and intelhex
only (pip install detools intelhex).
"""

from __future__ import annotations

import argparse
import io
import lzma
import re
import struct
import sys
import zipfile
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import motalib  # noqa: E402

BLOCK_SIZE = 1024             # bytes per block on air (docs/pces/ota_protocol_spec.md)
SEGMENT_SIZE = 4096           # detools in-place segment = the nRF52 flash page
INPLACE_MEMORY = 0x98000      # the bootloader's apply workspace from the app base (OtaFlashLayout_nrf52.h)
FS_START = 0xD4000            # staging ceiling: the filesystem starts here (OtaFlashLayout_nrf52.h)
FLASH_PAGE = 4096
COMPRESSION = "crle"
ESP32_SECTOR = 4096           # flash erase unit; the .mota is staged sector-aligned (OtaStoreFlashEsp32)
ESP32_META_CAP = 65536        # header, manifest and leaves held in RAM while staging (OTA_ESP32_META_CAP)

# Codec 3 (ESP32): the patch as one LZMA "alone" stream. The firmware's decoder takes a dictionary of
# at most 64 KB and lc + lp <= 3 (OtaLzmaReader.h); 16 KB costs under 1 % against 64 KB.
LZMA_DICT_SIZE = 16 * 1024
LZMA_FILTERS = [{"id": lzma.FILTER_LZMA1, "preset": 9 | lzma.PRESET_EXTREME, "dict_size": LZMA_DICT_SIZE,
                 "lc": 3, "lp": 0, "pb": 2}]
# The codecs an image applies, as its firmware writes them into the image (MyMeshPcesOta.cpp).
CODECS_MARKER = re.compile(rb"pces-ota-codecs=([0-9,]+)")

KIND_NRF52 = "nrf52"
KIND_ESP32 = "esp32"

EXIT_OK = 0
EXIT_ERROR = 1
EXIT_TOO_BIG = 2


@dataclass(frozen=True)
class Board:
    """A board with a PCES OTA build. nRF52: where its application starts in flash. ESP32: the size of
    its app slots in the board's stock partition table (4 MB layout: two of 0x140000; 8 MB: 0x330000).
    An ESP32 image built for another table says so itself (Image.slot_size)."""
    env: str
    app_base: int
    title: str
    kind: str = KIND_NRF52
    slot_size: int = 0

    @property
    def target_id(self) -> int:
        return motalib.target_id_for_env(self.env)


# Boards with an OTA build.
ESP32_APP_BASE = 0x10000      # app0 in the stock partition table (the image itself is position-free)
ESP32_DEFAULT_SLOT = 0x140000   # default.csv (Station G3 up to v1.18.0-pces_v1.1.7)
ESP32_8MB_SLOT = 0x330000       # default_8MB.csv (Heltec V3)
ESP32_16MB_SLOT = 0x640000      # default_16MB.csv (Heltec V4)

BOARDS = [
    Board("SenseCap_Solar_repeater_pces_ota", 0x27000, "Seeed SenseCAP Solar"),
    Board("Heltec_tower_v2_repeater_pces_ota", 0x26000, "Heltec MeshTower S1 V2"),
    Board("RAK_4631_repeater_pces_ota", 0x26000, "RAK WisBlock RAK4631"),
    Board("Heltec_t114_repeater_pces_ota", 0x26000, "Heltec T114 with display"),
    Board("Heltec_t114_without_display_repeater_pces_ota", 0x26000, "Heltec T114 without display"),
    Board("RAK_3401_repeater_pces_ota", 0x26000, "RAK WisBlock RAK3401 1 W"),
    Board("Station_G3_ESP32_repeater_pces_ota", ESP32_APP_BASE, "B&Q Station G3", kind=KIND_ESP32,
          slot_size=ESP32_DEFAULT_SLOT),
    Board("Heltec_v3_repeater_pces_ota", ESP32_APP_BASE, "Heltec WiFi LoRa 32 V3", kind=KIND_ESP32,
          slot_size=ESP32_8MB_SLOT),
    Board("heltec_v4_repeater_pces_ota", ESP32_APP_BASE, "Heltec V4", kind=KIND_ESP32,
          slot_size=ESP32_16MB_SLOT),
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

    @property
    def slot_size(self) -> int:
        """The ESP32 app slot this image was built to run in: the PCES_OTA_SLOT marker it carries (the
        Station G3's own table from v1.18.0-pces_v1.1.8), else the board's stock table."""
        return image_slot_size(self.data, self.board.slot_size)


# An ESP32 build with its own partition table keeps its slot size in the image: "PCES_OTA_SLOT=0x280000".
SLOT_MARKER = b"PCES_OTA_SLOT="
SLOT_MARKER_DIGITS = 10   # "0x" and up to 8 hex digits


def image_slot_size(data: bytes, stock: int) -> int:
    """The slot size named by the image's PCES_OTA_SLOT marker, or `stock` when it has none."""
    at = data.find(SLOT_MARKER)
    if at < 0:
        return stock
    start = at + len(SLOT_MARKER)
    text = data[start:start + SLOT_MARKER_DIGITS].split(b"\0")[0]
    try:
        return int(text.decode("ascii"), 0)
    except (UnicodeDecodeError, ValueError):
        raise DeltaError(f"the image's slot marker is unreadable: {text!r}")


def board_for_target(target_id: int) -> Board:
    for board in BOARDS:
        if board.target_id == target_id:
            return board
    raise DeltaError(f"target {target_id:08x} is not a board with PCES OTA support")


def image_from_zip(path: Path) -> Image:
    """The OTA image inside a release zip: the _pces_ota .hex (nRF52) or -update.bin (ESP32)."""
    with zipfile.ZipFile(path) as zf:
        names = [n for n in zf.namelist() if "_pces_ota" in n and (n.endswith(".hex") or n.endswith("-update.bin"))]
        if len(names) != 1:
            raise DeltaError(f"{path.name}: expected one _pces_ota .hex or -update.bin inside, found {len(names)}")
        name = names[0]
        data = zf.read(name)
    if name.endswith(".hex"):
        return image_from_hex_text(f"{path.name}:{name}", data.decode("ascii"))
    return image_from_bin(f"{path.name}:{name}", data)


def image_from_bin(name: str, data: bytes) -> Image:
    """Read an ESP32 application .bin, ending in EndF."""
    ident = motalib.parse_endf_ident(data)
    if ident is None:
        raise DeltaError(f"{name}: no EndF trailer at the end (not an OTA build)")
    board = board_for_target(ident.target_id)
    if board.kind != KIND_ESP32:
        raise DeltaError(f"{name}: a .bin, but {board.title} images are .hex")
    _, body_hash = motalib.parse_endf(data)
    return Image(name=name, data=data, board=board, ident=ident, body_hash=body_hash)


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
    if board.kind != KIND_NRF52:
        raise DeltaError(f"{name}: a .hex, but {board.title} images are .bin (firmware.bin or -update.bin)")
    if start != board.app_base:
        raise DeltaError(f"{name}: starts at 0x{start:x}; {board.title} applications start at 0x{board.app_base:x}")
    _, body_hash = motalib.parse_endf(data)
    return Image(name=name, data=data, board=board, ident=ident, body_hash=body_hash)


def load_image(path: Path) -> Image:
    suffix = path.suffix.lower()
    if suffix == ".zip":
        return image_from_zip(path)
    if suffix == ".hex":
        return image_from_hex_text(path.name, path.read_text(encoding="ascii"))
    if suffix == ".bin":
        return image_from_bin(path.name, path.read_bytes())
    raise DeltaError(f"{path.name}: give a .hex, a .bin or a release .zip")


def make_patch(old: bytes, new: bytes) -> bytes:
    """An in-place patch, as the nRF52 OTA bootloader applies it."""
    import detools

    patch = io.BytesIO()
    detools.create_patch(io.BytesIO(old), io.BytesIO(new), patch, compression=COMPRESSION,
                         patch_type="in-place", memory_size=INPLACE_MEMORY, segment_size=SEGMENT_SIZE)
    return patch.getvalue()


def make_sequential_patch(old: bytes, new: bytes, compression: str = COMPRESSION) -> bytes:
    """A sequential patch, as the ESP32 firmware decodes it into the spare app slot."""
    import detools

    patch = io.BytesIO()
    detools.create_patch(io.BytesIO(old), io.BytesIO(new), patch, compression=compression)
    return patch.getvalue()


def image_codecs(data: bytes) -> set[int]:
    """The codecs the firmware in this image applies, from its marker; empty for builds without one
    (those apply codecs 0, 1 and 2)."""
    found = CODECS_MARKER.search(data)
    if found is None:
        return set()
    return {int(c) for c in found.group(1).split(b",") if c}


def lzma_payload(patch: bytes) -> bytes:
    """Codec 3's payload: the patch's length (u32 little-endian), then the patch in one LZMA stream."""
    return struct.pack("<I", len(patch)) + lzma.compress(patch, format=lzma.FORMAT_ALONE, filters=LZMA_FILTERS)


def lzma_patch(payload: bytes) -> bytes:
    """The patch inside a codec 3 payload, checked against its length prefix."""
    (size,) = struct.unpack_from("<I", payload)
    patch = lzma.decompress(payload[4:], format=lzma.FORMAT_ALONE)
    if len(patch) != size:
        raise DeltaError(f"the LZMA payload holds {len(patch)} bytes, its prefix says {size}")
    return patch


def apply_sequential_patch(old: bytes, patch: bytes) -> bytes:
    import detools

    out = io.BytesIO()
    detools.apply_patch(io.BytesIO(old), io.BytesIO(patch), out)
    return out.getvalue()


def esp32_fits(slot_size: int, new_size: int, container_size: int, meta_bytes: int) -> bool:
    """Whether the ESP32 firmware stages this .mota (OtaStoreFlashEsp32::layout for a delta): the whole
    container sector-aligned at the top of the spare slot, the new image decoded below it, and the
    header, manifest and leaves within the RAM it holds them in."""
    if meta_bytes + ESP32_SECTOR > ESP32_META_CAP:
        return False
    if container_size > slot_size:
        return False
    write_start = (slot_size - container_size) & ~(ESP32_SECTOR - 1)
    return new_size <= write_start


def esp32_room(slot_size: int, new_size: int) -> int:
    """The largest .mota an ESP32 app slot of this size can stage beside a new image of this size."""
    image_end = (new_size + ESP32_SECTOR - 1) & ~(ESP32_SECTOR - 1)
    return slot_size - image_end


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


def make_esp32_delta(old: Image, new: Image, allow_lzma: bool = True) -> bytes:
    """The sequential .mota for an ESP32 board, checked by applying it: LZMA (codec 3) when the old
    image's firmware decodes it and allow_lzma, else crle (codec 1). It must fit the slot the old image
    runs in (the node's partition table is the one the old image came with)."""
    board = new.board
    slot_size = old.slot_size
    if len(new.data) > slot_size:
        raise DeltaError(f"{new.name}: {len(new.data)} bytes, more than the app slot ({slot_size})")
    use_lzma = allow_lzma and motalib.CODEC_DETOOLS_SEQUENTIAL_LZMA in image_codecs(old.data)
    if use_lzma:
        patch = make_sequential_patch(old.data, new.data, compression="none")
        payload = lzma_payload(patch)
        if lzma_patch(payload) != patch:
            raise DeltaError("the LZMA payload does not decompress to the patch")
        codec = motalib.CODEC_DETOOLS_SEQUENTIAL_LZMA
    else:
        patch = make_sequential_patch(old.data, new.data)
        payload = patch
        codec = motalib.CODEC_DETOOLS_SEQUENTIAL
    if apply_sequential_patch(old.data, patch) != new.data:
        raise DeltaError("the delta, applied to the old image, does not give the new one")

    manifest = motalib.build_manifest(
        target_id=new.ident.target_id, fw_version=new.ident.fw_version, image_size=len(new.data),
        payload=payload, block_size=BLOCK_SIZE, image_hash=motalib.sha256(new.data),
        codec_id=codec, is_full=False, base_hash=old.body_hash, hw_id=new.ident.hw_id)
    container = motalib.build_container(manifest, payload)

    parsed = motalib.parse_container(container)
    problems = motalib.verify(parsed)
    if problems:
        raise DeltaError("the container does not check: " + "; ".join(problems))
    meta_bytes = len(container) - len(payload) - len(motalib.TRAILER)
    if not esp32_fits(slot_size, len(new.data), len(container), meta_bytes):
        raise TooBigError(f"the delta is {len(container)} bytes; {board.title} ({old.version}) can stage at most "
                          f"{esp32_room(slot_size, len(new.data))} beside the new image: update over USB or Wi-Fi")
    return container


def make_delta(old: Image, new: Image, allow_lzma: bool = True) -> bytes:
    """The .mota taking `old` to `new`, checked by applying it. Raises DeltaError / TooBigError."""
    if old.board != new.board:
        raise DeltaError(f"{old.name} is for {old.board.title}, {new.name} for {new.board.title}")
    if old.body_hash == new.body_hash:
        raise DeltaError("both files are the same image (same body hash)")
    if new.board.kind == KIND_ESP32:
        return make_esp32_delta(old, new, allow_lzma)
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
    parser.add_argument("--crle", action="store_true",
                        help="ESP32: compress with crle (codec 1) even when the old image decodes LZMA")
    args = parser.parse_args(argv)

    try:
        old = load_image(args.old)
        new = load_image(args.new)
        print(f"from {describe(old)}")
        print(f"to   {describe(new)}")
        if new.board.kind == KIND_ESP32 and not args.crle:
            if motalib.CODEC_DETOOLS_SEQUENTIAL_LZMA not in image_codecs(old.data):
                print("note: the old image has no LZMA decoder (an earlier build): the delta uses crle, "
                      "about 4 times larger", file=sys.stderr)
        container = make_delta(old, new, allow_lzma=not args.crle)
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
    manifest = motalib.parse_container(container).manifest
    codec = motalib.CODEC_NAMES.get(manifest.codec_id, str(manifest.codec_id))
    print(f"wrote {output} ({len(container)} bytes, {manifest.block_count} blocks of {BLOCK_SIZE}, "
          f"{codec}); checked by applying it")
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
