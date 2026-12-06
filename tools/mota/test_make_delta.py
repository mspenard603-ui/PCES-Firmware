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
