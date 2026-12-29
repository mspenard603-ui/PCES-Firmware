"""Tests for make_delta.py and the release version packing (pytest tools/mota).

The images here are made up: a body of pseudo-random bytes with an EndF trailer for a known board,
written as an application .hex at the board's base. Needs detools, intelhex and pytest.
"""

import io
import random
import sys
import zipfile
from pathlib import Path

import pytest
from intelhex import IntelHex

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_delta  # noqa: E402
import motalib  # noqa: E402

SENSECAP = make_delta.BOARDS[0]
TOWER = make_delta.BOARDS[1]
IMAGE_SIZE = 300_000


def body_bytes(seed: int, size: int = IMAGE_SIZE) -> bytearray:
    rng = random.Random(seed)
    return bytearray(rng.getrandbits(8) for _ in range(size))


def image_bytes(body: bytes, board, version: str = "v1.18.0-pces1") -> bytes:
    ident = motalib.FwIdent(fw_version=motalib.pack_version(version), target_id=board.target_id,
                            hw_id=board.env.split("_repeater")[0])
    return bytes(body) + motalib.build_endf(bytes(body), ident)


def hex_text(data: bytes, base: int) -> str:
    ih = IntelHex()
    ih.frombytes(data, offset=base)
    out = io.StringIO()
    ih.write_hex_file(out)
    return out.getvalue()


def write_hex(path: Path, data: bytes, base: int) -> Path:
    path.write_text(hex_text(data, base), encoding="ascii")
    return path


def small_change(body: bytearray, seed: int) -> bytearray:
    """A new build: a few bytes changed and a short insertion, as a code change gives."""
    rng = random.Random(seed)
    changed = bytearray(body)
    for _ in range(40):
        changed[rng.randrange(len(changed))] = rng.getrandbits(8)
    at = rng.randrange(len(changed))
    changed[at:at] = bytes(rng.getrandbits(8) for _ in range(300))
    return changed


@pytest.fixture(scope="module")
def pair(tmp_path_factory):
    folder = tmp_path_factory.mktemp("images")
    old_body = body_bytes(1)
    old = image_bytes(old_body, SENSECAP, "v1.18.0-pces1")
    new = image_bytes(small_change(old_body, 2), SENSECAP, "v1.18.1-pces_v1.2.3")
    old_hex = write_hex(folder / "old.hex", old, SENSECAP.app_base)
    new_hex = write_hex(folder / "new.hex", new, SENSECAP.app_base)
    return old, new, old_hex, new_hex


def test_pces_release_uses_the_pces_layout():
    # X 4 bits | Y 6 | Z 6 | A 4 | B 6 | C 6
    assert motalib.pack_version("v1.18.0-pces_v1.2.3") == (1 << 28) | (18 << 22) | (0 << 16) | (1 << 12) | (2 << 6) | 3


def test_pces_release_reads_back():
    assert motalib.version_name(motalib.pack_version("v1.19.4-pces_v2.10.33")) == "1.19.4-pces_v2.10.33"


def test_meshcore_versions_keep_meshcore_layout():
    assert motalib.pack_version("1.16.0") == 0x01100000
    assert motalib.pack_version("1.16.0.2") == 0x01100002
    assert motalib.version_name(0x01120000) == "1.18.0"


def test_the_first_release_name_packs_as_its_images_do():
    assert motalib.pack_version("v1.18.0-pces1") == 0x01120000


def test_a_later_release_orders_after_the_first():
    assert motalib.pack_version("v1.18.0-pces_v1.0.1") > motalib.pack_version("v1.18.0-pces1")


def test_a_field_too_large_is_refused():
    with pytest.raises(ValueError):
        motalib.pack_version("v1.64.0-pces_v1.0.0")


def test_delta_applies_to_the_new_image(pair):
    old, new, old_hex, new_hex = pair
    container = make_delta.make_delta(make_delta.load_image(old_hex), make_delta.load_image(new_hex))
    parsed = motalib.parse_container(container)
    assert make_delta.apply_patch(old, parsed.payload) == new


def test_delta_names_the_old_image_as_its_base(pair):
    old, new, old_hex, new_hex = pair
    container = make_delta.make_delta(make_delta.load_image(old_hex), make_delta.load_image(new_hex))
    manifest = motalib.parse_container(container).manifest
    assert manifest.base_hash == motalib.parse_endf(old)[1]


def test_delta_carries_the_new_image_identity(pair):
    old, new, old_hex, new_hex = pair
    container = make_delta.make_delta(make_delta.load_image(old_hex), make_delta.load_image(new_hex))
    manifest = motalib.parse_container(container).manifest
    assert manifest.target_id == SENSECAP.target_id
    assert manifest.fw_version == motalib.pack_version("v1.18.1-pces_v1.2.3")
    assert manifest.codec_id == motalib.CODEC_DETOOLS_INPLACE


def test_delta_is_not_a_full_image(pair):
    old, new, old_hex, new_hex = pair
    container = make_delta.make_delta(make_delta.load_image(old_hex), make_delta.load_image(new_hex))
    assert not motalib.parse_container(container).manifest.is_full


def test_release_zip_is_read_like_its_hex(pair, tmp_path):
    old, new, old_hex, new_hex = pair
    archive = tmp_path / "SenseCap_Solar_repeater-v1.18.0-pces1.zip"
    with zipfile.ZipFile(archive, "w") as zf:
        zf.writestr("bundle/SenseCap_Solar_repeater_pces_ota-v1.18.0-pces1.hex", old_hex.read_text())
        zf.writestr("bundle/install.txt", "")
    assert make_delta.load_image(archive).data == old


def test_images_for_two_boards_are_refused(pair, tmp_path):
    old, new, old_hex, new_hex = pair
    tower = image_bytes(body_bytes(3), TOWER)
    tower_hex = write_hex(tmp_path / "tower.hex", tower, TOWER.app_base)
    with pytest.raises(make_delta.DeltaError, match="is for"):
        make_delta.make_delta(make_delta.load_image(old_hex), make_delta.load_image(tower_hex))


def test_the_same_image_twice_is_refused(pair):
    old, new, old_hex, new_hex = pair
    image = make_delta.load_image(old_hex)
    with pytest.raises(make_delta.DeltaError, match="same image"):
        make_delta.make_delta(image, image)


def test_an_image_at_the_wrong_base_is_refused(pair, tmp_path):
    old, new, old_hex, new_hex = pair
    moved = write_hex(tmp_path / "moved.hex", old, TOWER.app_base)
    with pytest.raises(make_delta.DeltaError, match="start at"):
        make_delta.load_image(moved)


def test_an_image_without_endf_is_refused(tmp_path):
    plain = write_hex(tmp_path / "plain.hex", bytes(body_bytes(4, 5000)), SENSECAP.app_base)
    with pytest.raises(make_delta.DeltaError, match="EndF"):
        make_delta.load_image(plain)


def test_an_unknown_board_is_refused(tmp_path):
    body = body_bytes(5, 5000)
    ident = motalib.FwIdent(fw_version=0, target_id=0x12345678, hw_id="other")
    other = bytes(body) + motalib.build_endf(bytes(body), ident)
    path = write_hex(tmp_path / "other.hex", other, SENSECAP.app_base)
    with pytest.raises(make_delta.DeltaError, match="not a board"):
        make_delta.load_image(path)


def test_a_delta_too_big_to_stage_exits_2(tmp_path):
    old = image_bytes(body_bytes(6), SENSECAP)
    new = image_bytes(body_bytes(7), SENSECAP)
    old_hex = write_hex(tmp_path / "old.hex", old, SENSECAP.app_base)
    new_hex = write_hex(tmp_path / "new.hex", new, SENSECAP.app_base)
    assert make_delta.main([str(old_hex), str(new_hex), "-o", str(tmp_path / "x.mota")]) == make_delta.EXIT_TOO_BIG


def test_main_writes_the_delta(pair, tmp_path):
    old, new, old_hex, new_hex = pair
    output = tmp_path / "d.mota"
    assert make_delta.main([str(old_hex), str(new_hex), "-o", str(output)]) == make_delta.EXIT_OK
    assert motalib.parse_container(output.read_bytes()).manifest.base_hash == motalib.parse_endf(old)[1]


def test_staging_starts_above_the_apply_workspace():
    image = make_delta.Image("x", b"\0" * 1000, SENSECAP, motalib.FwIdent(), b"\0" * 8)
    start = make_delta.stage_start(SENSECAP, image, 20_000)
    assert start >= SENSECAP.app_base + make_delta.INPLACE_MEMORY


# ---- ESP32 boards: sequential deltas from .bin images ---------------------------------------------

STATION_G3 = next(b for b in make_delta.BOARDS if b.kind == make_delta.KIND_ESP32)
ESP32_IMAGE_SIZE = 200_000


@pytest.fixture(scope="module")
def esp32_pair(tmp_path_factory):
    folder = tmp_path_factory.mktemp("esp32")
    old_body = body_bytes(5, ESP32_IMAGE_SIZE)
    old = image_bytes(old_body, STATION_G3, "v1.18.0-pces_v1.1.0")
    new = image_bytes(small_change(old_body, 6), STATION_G3, "v1.18.0-pces_v1.1.1")
    old_bin = folder / "old.bin"
    new_bin = folder / "new.bin"
    old_bin.write_bytes(old)
    new_bin.write_bytes(new)
    return old, new, old_bin, new_bin


def test_esp32_delta_is_sequential_and_applies(esp32_pair):
    old, new, old_bin, new_bin = esp32_pair
    container = make_delta.make_delta(make_delta.load_image(old_bin), make_delta.load_image(new_bin))
    parsed = motalib.parse_container(container)
    assert parsed.manifest.codec_id == motalib.CODEC_DETOOLS_SEQUENTIAL
    assert make_delta.apply_sequential_patch(old, parsed.payload) == new


def test_esp32_delta_names_the_old_image_as_its_base(esp32_pair):
    old, new, old_bin, new_bin = esp32_pair
    container = make_delta.make_delta(make_delta.load_image(old_bin), make_delta.load_image(new_bin))
    manifest = motalib.parse_container(container).manifest
    assert manifest.base_hash == motalib.parse_endf(old)[1]
    assert manifest.image_size == len(new)


def test_esp32_release_zip_is_read_from_its_update_bin(esp32_pair, tmp_path):
    old, new, old_bin, new_bin = esp32_pair
    zip_path = tmp_path / "Station_G3_ESP32_repeater-v1.18.0-pces_v1.1.0.zip"
    with zipfile.ZipFile(zip_path, "w") as zf:
        folder = "Station_G3_ESP32_repeater-v1.18.0-pces_v1.1.0"
        zf.writestr(f"{folder}/Station_G3_ESP32_repeater_pces_ota-v1.18.0-pces_v1.1.0-update.bin", old)
        zf.writestr(f"{folder}/Station_G3_ESP32_repeater_pces_ota-v1.18.0-pces_v1.1.0-merged.bin", b"merged")
    assert make_delta.load_image(zip_path).body_hash == make_delta.load_image(old_bin).body_hash


def test_esp32_image_as_hex_is_refused(esp32_pair, tmp_path):
    old, new, old_bin, new_bin = esp32_pair
    hex_path = write_hex(tmp_path / "old.hex", old, make_delta.ESP32_APP_BASE)
    with pytest.raises(make_delta.DeltaError):
        make_delta.load_image(hex_path)


def test_nrf52_image_as_bin_is_refused(pair, tmp_path):
    old, new, old_hex, new_hex = pair
    bin_path = tmp_path / "old.bin"
    bin_path.write_bytes(old)
    with pytest.raises(make_delta.DeltaError):
        make_delta.load_image(bin_path)


def test_esp32_delta_too_big_to_stage_exits_2(tmp_path):
    # A new image near the slot's size leaves little room above it; an unrelated build can't fit there.
    size = STATION_G3.slot_size - 40_000
    old = image_bytes(random.Random(7).randbytes(size), STATION_G3, "v1.18.0-pces_v1.1.0")
    new = image_bytes(random.Random(8).randbytes(size), STATION_G3, "v1.18.0-pces_v1.1.1")
    (tmp_path / "old.bin").write_bytes(old)
    (tmp_path / "new.bin").write_bytes(new)
    code = make_delta.main([str(tmp_path / "old.bin"), str(tmp_path / "new.bin"), "-o", str(tmp_path / "x.mota")])
    assert code == make_delta.EXIT_TOO_BIG
    assert not (tmp_path / "x.mota").exists()


def test_esp32_fit_follows_the_firmware_layout():
    # The container is staged sector-aligned at the slot's top; the new image must end below it.
    slot = STATION_G3.slot_size
    image = 1_240_504
    room = make_delta.esp32_room(STATION_G3.slot_size, image)
    assert room == slot - 1_241_088
    assert make_delta.esp32_fits(STATION_G3.slot_size, image, room, 1_000)
    assert not make_delta.esp32_fits(STATION_G3.slot_size, image, room + 1, 1_000)


G3_SLOT_MARKER = b"\x00PCES_OTA_SLOT=0x280000\x00"


def test_the_slot_marker_is_read():
    assert make_delta.image_slot_size(b"abc" + G3_SLOT_MARKER + b"def", 0x140000) == 0x280000
    assert make_delta.image_slot_size(b"no marker here", 0x140000) == 0x140000


def g3_images(old_marked: bool):
    """A Station G3 pair of 1.2 MB images sharing their first 1 MB and differing in the last 200 KB, so
    the delta is about 200 KB: more than the old table leaves beside the image (about 108 KB), well
    within the 2.5 MB slot. The new image carries the marker; the old one when old_marked."""
    common = random.Random(20).randbytes(1_000_000)
    old_body = bytearray(common + random.Random(21).randbytes(200_000))
    new_body = bytearray(common + random.Random(22).randbytes(200_000))
    new_body[500:500 + len(G3_SLOT_MARKER)] = G3_SLOT_MARKER
    if old_marked:
        old_body[500:500 + len(G3_SLOT_MARKER)] = G3_SLOT_MARKER
    old = image_bytes(old_body, STATION_G3, "v1.18.0-pces_v1.1.8")
    new = image_bytes(new_body, STATION_G3, "v1.18.0-pces_v1.1.9")
    return make_delta.image_from_bin("old", old), make_delta.image_from_bin("new", new)


def test_a_g3_delta_from_an_image_on_the_new_table_gets_its_room():
    old, new = g3_images(old_marked=True)
    assert old.slot_size == 0x280000
    container = make_delta.make_esp32_delta(old, new, allow_lzma=False)
    assert len(container) > make_delta.esp32_room(make_delta.ESP32_DEFAULT_SLOT, len(new.data))


def test_a_g3_delta_from_an_image_on_the_old_table_is_sized_for_it():
    # The node runs the old image's table (1.25 MB slots), whatever the new image is built for.
    old, new = g3_images(old_marked=False)
    assert old.slot_size == make_delta.ESP32_DEFAULT_SLOT
    with pytest.raises(make_delta.TooBigError):
        make_delta.make_esp32_delta(old, new, allow_lzma=False)


# ---- ESP32 LZMA deltas (codec 3) -----------------------------------------------------------------

LZMA_MARKER = b"\x00pces-ota-codecs=0,1,2,3\x00"


@pytest.fixture(scope="module")
def lzma_pair(tmp_path_factory):
    """Two ESP32 images whose firmware decodes LZMA (the codecs marker lists 3)."""
    folder = tmp_path_factory.mktemp("lzma")
    old_body = body_bytes(9, ESP32_IMAGE_SIZE)
    old_body[1000:1000 + len(LZMA_MARKER)] = LZMA_MARKER
    old = image_bytes(old_body, STATION_G3, "v1.18.0-pces_v1.1.3")
    new = image_bytes(small_change(old_body, 10), STATION_G3, "v1.18.0-pces_v1.1.4")
    old_bin = folder / "old.bin"
    new_bin = folder / "new.bin"
    old_bin.write_bytes(old)
    new_bin.write_bytes(new)
    return old, new, old_bin, new_bin


def test_the_codecs_marker_is_read():
    assert make_delta.image_codecs(b"abc" + LZMA_MARKER + b"def") == {0, 1, 2, 3}


def test_an_image_without_the_marker_lists_no_codecs():
    assert make_delta.image_codecs(b"no marker here") == set()


def test_lzma_is_used_when_the_old_image_decodes_it(lzma_pair):
    old, new, old_bin, new_bin = lzma_pair
    container = make_delta.make_delta(make_delta.load_image(old_bin), make_delta.load_image(new_bin))
    parsed = motalib.parse_container(container)
    assert parsed.manifest.codec_id == motalib.CODEC_DETOOLS_SEQUENTIAL_LZMA
    patch = make_delta.lzma_patch(parsed.payload)
    assert make_delta.apply_sequential_patch(old, patch) == new


def test_crle_is_used_when_the_old_image_has_no_lzma(esp32_pair):
    old, new, old_bin, new_bin = esp32_pair
    container = make_delta.make_delta(make_delta.load_image(old_bin), make_delta.load_image(new_bin))
    assert motalib.parse_container(container).manifest.codec_id == motalib.CODEC_DETOOLS_SEQUENTIAL


def test_crle_can_be_forced(lzma_pair):
    old, new, old_bin, new_bin = lzma_pair
    container = make_delta.make_delta(make_delta.load_image(old_bin), make_delta.load_image(new_bin),
                                      allow_lzma=False)
    assert motalib.parse_container(container).manifest.codec_id == motalib.CODEC_DETOOLS_SEQUENTIAL


def test_the_lzma_payload_fits_the_firmware_decoder(lzma_pair):
    # The firmware takes a dictionary of at most 64 KB and lc + lp <= 3 (OtaLzmaReader.h).
    old, new, old_bin, new_bin = lzma_pair
    container = make_delta.make_delta(make_delta.load_image(old_bin), make_delta.load_image(new_bin))
    payload = motalib.parse_container(container).payload
    props = payload[4]
    lc = props % 9
    lp = (props // 9) % 5
    dict_size = int.from_bytes(payload[5:9], "little")
    assert lc + lp <= 3
    assert dict_size <= 64 * 1024


def test_a_wrong_lzma_size_prefix_is_caught():
    payload = bytearray(make_delta.lzma_payload(b"some patch bytes"))
    payload[0] += 1
    with pytest.raises(make_delta.DeltaError):
        make_delta.lzma_patch(bytes(payload))


def test_main_names_the_codec(lzma_pair, tmp_path, capsys):
    old, new, old_bin, new_bin = lzma_pair
    code = make_delta.main([str(old_bin), str(new_bin), "-o", str(tmp_path / "d.mota")])
    assert code == make_delta.EXIT_OK
    assert "detools-sequential-lzma" in capsys.readouterr().out


HELTEC_V3 = next(b for b in make_delta.BOARDS if b.env == "Heltec_v3_repeater_pces_ota")


def test_heltec_v3_has_the_8mb_slots_and_room_for_a_large_delta():
    # default_8MB.csv: app0 and app1 of 3264 KB. A 1.22 MB image leaves about 2 MB to stage a .mota.
    assert HELTEC_V3.slot_size == 0x330000
    image = 1_218_312
    room = make_delta.esp32_room(HELTEC_V3.slot_size, image)
    assert room > 2_000_000
    assert make_delta.esp32_fits(HELTEC_V3.slot_size, image, 200_000, 1_000)


def test_heltec_v3_delta_applies(tmp_path):
    old_body = body_bytes(41, ESP32_IMAGE_SIZE)
    old = image_bytes(old_body, HELTEC_V3, "v1.18.0-pces_v1.1.0")
    new = image_bytes(small_change(old_body, 42), HELTEC_V3, "v1.18.0-pces_v1.1.1")
    (tmp_path / "old.bin").write_bytes(old)
    (tmp_path / "new.bin").write_bytes(new)
    code = make_delta.main([str(tmp_path / "old.bin"), str(tmp_path / "new.bin"), "-o", str(tmp_path / "v3.mota")])
    assert code == make_delta.EXIT_OK
    parsed = motalib.parse_container((tmp_path / "v3.mota").read_bytes())
    assert parsed.manifest.target_id == HELTEC_V3.target_id
    assert make_delta.apply_sequential_patch(old, parsed.payload) == new


HELTEC_V4 = next(b for b in make_delta.BOARDS if b.env == "heltec_v4_repeater_pces_ota")


def test_heltec_v4_has_the_16mb_slots():
    # default_16MB.csv: app0 and app1 of 6400 KB each.
    assert HELTEC_V4.slot_size == 0x640000
    assert make_delta.esp32_room(HELTEC_V4.slot_size, 1_216_608) > 5_000_000


def test_heltec_v4_delta_applies(tmp_path):
    old_body = body_bytes(43, ESP32_IMAGE_SIZE)
    old = image_bytes(old_body, HELTEC_V4, "v1.18.0-pces_v1.1.0")
    new = image_bytes(small_change(old_body, 44), HELTEC_V4, "v1.18.0-pces_v1.1.1")
    (tmp_path / "old.bin").write_bytes(old)
    (tmp_path / "new.bin").write_bytes(new)
    code = make_delta.main([str(tmp_path / "old.bin"), str(tmp_path / "new.bin"), "-o", str(tmp_path / "v4.mota")])
    assert code == make_delta.EXIT_OK
    parsed = motalib.parse_container((tmp_path / "v4.mota").read_bytes())
    assert parsed.manifest.target_id == HELTEC_V4.target_id
    assert make_delta.apply_sequential_patch(old, parsed.payload) == new


RAK4631 = next(b for b in make_delta.BOARDS if b.env == "RAK_4631_repeater_pces_ota")
T114 = next(b for b in make_delta.BOARDS if b.env == "Heltec_t114_repeater_pces_ota")
T114_NO_DISPLAY = next(b for b in make_delta.BOARDS if b.env == "Heltec_t114_without_display_repeater_pces_ota")
RAK3401 = next(b for b in make_delta.BOARDS if b.env == "RAK_3401_repeater_pces_ota")


def test_rak3401_delta_applies_at_its_app_start(tmp_path):
    # The RAK3401 is on S140 6.1.1 like the RAK4631, but its own target: a RAK4631 delta never fits it.
    assert RAK3401.app_base == 0x26000
    assert RAK3401.target_id != RAK4631.target_id
    old_body = body_bytes(71)
    old = image_bytes(old_body, RAK3401, "v1.18.0-pces_v1.1.0")
    new = image_bytes(small_change(old_body, 72), RAK3401, "v1.18.0-pces_v1.1.1")
    old_hex = write_hex(tmp_path / "old.hex", old, RAK3401.app_base)
    new_hex = write_hex(tmp_path / "new.hex", new, RAK3401.app_base)
    out = tmp_path / "rak3401.mota"
    code = make_delta.main([str(old_hex), str(new_hex), "-o", str(out)])
    assert code == make_delta.EXIT_OK
    assert motalib.parse_container(out.read_bytes()).manifest.target_id == RAK3401.target_id


def test_rak4631_delta_applies_at_its_app_start(tmp_path):
    # The RAK4631 is on SoftDevice S140 6.1.1, so its app starts at 0x26000 like the MeshTower's.
    assert RAK4631.app_base == 0x26000
    old_body = body_bytes(51)
    old = image_bytes(old_body, RAK4631, "v1.18.0-pces_v1.1.0")
    new = image_bytes(small_change(old_body, 52), RAK4631, "v1.18.0-pces_v1.1.1")
    old_hex = write_hex(tmp_path / "old.hex", old, RAK4631.app_base)
    new_hex = write_hex(tmp_path / "new.hex", new, RAK4631.app_base)
    code = make_delta.main([str(old_hex), str(new_hex), "-o", str(tmp_path / "rak.mota")])
    assert code == make_delta.EXIT_OK
    parsed = motalib.parse_container((tmp_path / "rak.mota").read_bytes())
    assert parsed.manifest.target_id == RAK4631.target_id


def test_t114_deltas_apply_at_its_app_start(tmp_path):
    # Both T114 builds are on SoftDevice S140 6.1.1 (app at 0x26000) and are separate targets:
    # a delta made for one is never taken as the other's.
    assert T114.target_id != T114_NO_DISPLAY.target_id
    for board in (T114, T114_NO_DISPLAY):
        assert board.app_base == 0x26000
        old_body = body_bytes(61)
        old = image_bytes(old_body, board, "v1.18.0-pces_v1.1.0")
        new = image_bytes(small_change(old_body, 62), board, "v1.18.0-pces_v1.1.1")
        old_hex = write_hex(tmp_path / "old.hex", old, board.app_base)
        new_hex = write_hex(tmp_path / "new.hex", new, board.app_base)
        out = tmp_path / "t114.mota"
        code = make_delta.main([str(old_hex), str(new_hex), "-o", str(out)])
        assert code == make_delta.EXIT_OK
        parsed = motalib.parse_container(out.read_bytes())
        assert parsed.manifest.target_id == board.target_id
