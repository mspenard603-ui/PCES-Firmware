"""Tests for release.py (pytest tools/release): a release assembled from made-up images.

Each board gets a build folder (nRF52: firmware.hex, firmware.zip; ESP32: firmware.bin,
firmware-merged.bin) and an earlier release zip holding the earlier image (and, for nRF52, the OTA
bootloader file), as GitHub serves them. Needs detools, intelhex, pytest.
"""

import json
import random
import struct
import sys
import zipfile
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "mota"))
import release  # noqa: E402
import test_make_delta as images  # noqa: E402

EARLIER_TAG = "v1.18.0-pces1"
NEW_TAG = "v1.18.0-pces_v1.1.0"
BUILD_DATE = "6 Dec 2026"


PLAIN_BASE = 0x26000


# The release's path for a plain nRF52 board (a NO_OTA zip) is tested with this stand-in when boards.json
# lists no such board (it lists the XIAO nRF52840 now), added to the list the tests release.
PLAIN_NRF52_STAND_IN = {
    "kind": "nrf52",
    "env": "Stand_in_nrf52_repeater",
    "bundle": "Stand_in_nrf52_repeater",
    "title": "Stand-in nRF52 board (tests only)",
    "ble": "STANDIN_OTA",
    "tested": "not yet",
    "defaults": "869.618 MHz / 62.5 kHz / SF8, 22 dBm",
    "notes": ["A board for the tests only."],
}


def boards_config():
    config = json.loads((HERE / "boards.json").read_text())
    if not any(board["kind"] == release.KIND_NRF52 for board in config["boards"]):
        config["boards"].append(PLAIN_NRF52_STAND_IN)
    return config


def boards_args(root: Path, config: dict) -> list:
    """The --boards argument for release.main, with config written next to the test's files."""
    path = root / "boards.json"
    path.write_text(json.dumps(config))
    return ["--boards", str(path)]


def ota_boards(config):
    return [b for b in config["boards"] if b["kind"] in release.OTA_KINDS]


def plain_boards(config):
    return [b for b in config["boards"] if b["kind"] not in release.OTA_KINDS]


def esp32_ota_board(config):
    return next(b for b in config["boards"] if b["kind"] == release.KIND_ESP32_OTA)


def make_plain_files(root: Path, board: dict, seed: int, new_tag: str = NEW_TAG) -> bytes:
    """The build folder of a board without updates over the mesh; returns its image bytes."""
    image = images.body_bytes(seed, 5_000) + new_tag.encode() + b"\0" + images.body_bytes(seed + 1, 3_000)
    build = root / "build" / board["env"]
    build.mkdir(parents=True)
    if board["kind"] == release.KIND_NRF52:
        images.write_hex(build / "firmware.hex", image, PLAIN_BASE)
        with zipfile.ZipFile(build / "firmware.zip", "w") as zf:
            zf.writestr("manifest.json", "{}")
    else:
        (build / "firmware.bin").write_bytes(image)
        (build / "firmware-merged.bin").write_bytes(b"merged" + image)
    return image


def make_all_files(root: Path, config: dict, step: int, new_tag: str = NEW_TAG) -> dict:
    pairs = {}
    for seed, board in enumerate(config["boards"], start=10):
        if board.get("same_image_as"):
            continue   # built with the board it names; no earlier zip of its own
        if board["kind"] in release.OTA_KINDS:
            pairs[board["env"]] = make_board_files(root, board, config, seed * step, new_tag)
        else:
            pairs[board["env"]] = make_plain_files(root, board, seed * step, new_tag)
    return pairs


def apply_container(old: bytes, container: bytes) -> bytes:
    """The image a .mota makes from old, by its codec."""
    motalib = release.motalib
    parsed = motalib.parse_container(container)
    codec = parsed.manifest.codec_id
    if codec == motalib.CODEC_DETOOLS_SEQUENTIAL_LZMA:
        patch = release.make_delta.lzma_patch(parsed.payload)
        return release.make_delta.apply_sequential_patch(old, patch)
    if codec == motalib.CODEC_DETOOLS_SEQUENTIAL:
        return release.make_delta.apply_sequential_patch(old, parsed.payload)
    return release.make_delta.apply_patch(old, parsed.payload)


def bootloader_name(board, config):
    return f"update-{board['blboard']}_bootloader-{config['bootloader_version']}_nosd.uf2"


def make_board_files(root: Path, board: dict, config: dict, seed: int, new_tag: str = NEW_TAG):
    """The build folder and the earlier zip for one board; returns (earlier image, new image) bytes."""
    target = next(b for b in release.make_delta.BOARDS if b.env == board["env"])
    old_body = images.body_bytes(seed, 60_000)
    old = images.image_bytes(old_body, target, EARLIER_TAG)
    new = images.image_bytes(images.small_change(old_body, seed + 1), target, new_tag)

    build = root / "build" / board["env"]
    build.mkdir(parents=True)
    previous = root / "previous"
    previous.mkdir(exist_ok=True)
    bundle = f"{board['bundle']}-{EARLIER_TAG}"
    if board["kind"] == release.KIND_ESP32_OTA:
        # Both images carry the codecs marker of LZMA-capable firmware, as the real ones do.
        old_body = images.LZMA_MARKER + old_body
        old = images.image_bytes(old_body, target, EARLIER_TAG)
        new = images.image_bytes(images.small_change(old_body, seed + 1), target, new_tag)
        (build / "firmware.bin").write_bytes(new)
        (build / "firmware-merged.bin").write_bytes(b"merged" + new)
        with zipfile.ZipFile(previous / f"{bundle}.zip", "w") as zf:
            zf.writestr(f"{bundle}/{board['env']}-{EARLIER_TAG}-update.bin", old)
        return old, new

    images.write_hex(build / "firmware.hex", new, target.app_base)
    with zipfile.ZipFile(build / "firmware.zip", "w") as zf:
        zf.writestr("manifest.json", "{}")
    with zipfile.ZipFile(previous / f"{bundle}.zip", "w") as zf:
        zf.writestr(f"{bundle}/{board['env']}-{EARLIER_TAG}.hex", images.hex_text(old, target.app_base))
        zf.writestr(f"{bundle}/{bootloader_name(board, config)}", b"bootloader")
    return old, new


@pytest.fixture(scope="module")
def released(tmp_path_factory):
    root = tmp_path_factory.mktemp("release")
    config = boards_config()
    pairs = make_all_files(root, config, 10)
    code = release.main(["--tag", NEW_TAG, "--build", str(root / "build"), "--previous", str(root / "previous"),
                         "--out", str(root / "out"), "--build-date", BUILD_DATE] + boards_args(root, config))
    return root / "out", code, pairs, config


def test_release_succeeds(released):
    out, code, pairs, config = released
    assert code == 0


def test_one_zip_per_board(released):
    out, code, pairs, config = released
    names = sorted(p.name for p in out.glob("*.zip"))
    expected = [f"{b['bundle']}-{NEW_TAG}.zip" for b in ota_boards(config)]
    expected += [f"{b['env']}_NO_OTA-{NEW_TAG}.zip" for b in plain_boards(config)]
    assert names == sorted(expected)


def test_each_zip_holds_a_delta_from_the_earlier_image(released):
    out, code, pairs, config = released
    for board in ota_boards(config):
        bundle = f"{board['bundle']}-{NEW_TAG}"
        with zipfile.ZipFile(out / f"{bundle}.zip") as zf:
            member = f"{bundle}/deltas/{board['bundle']}-{EARLIER_TAG}-to-{NEW_TAG}.mota"
            container = zf.read(member)
        old, new = pairs[board["env"]]
        assert apply_container(old, container) == new


def test_bootloader_is_carried_over(released):
    out, code, pairs, config = released
    board = config["boards"][0]
    bundle = f"{board['bundle']}-{NEW_TAG}"
    with zipfile.ZipFile(out / f"{bundle}.zip") as zf:
        assert zf.read(f"{bundle}/{bootloader_name(board, config)}") == b"bootloader"


def test_images_json_lists_the_delta_by_earlier_body_hash(released):
    out, code, pairs, config = released
    index = json.loads((out / "images.json").read_text())
    entry = index["boards"][0]
    old, new = pairs[entry["env"]]
    assert entry["deltas"][0]["from_body_hash"] == release.motalib.parse_endf(old)[1].hex()


def test_images_json_names_the_new_image(released):
    out, code, pairs, config = released
    index = json.loads((out / "images.json").read_text())
    entry = index["boards"][0]
    old, new = pairs[entry["env"]]
    assert entry["image"]["body_hash"] == release.motalib.parse_endf(new)[1].hex()
    assert index["fw_version"] == release.motalib.pack_version(NEW_TAG)


def test_install_text_has_no_unfilled_placeholders(released):
    out, code, pairs, config = released
    board = config["boards"][1]
    bundle = f"{board['bundle']}-{NEW_TAG}"
    with zipfile.ZipFile(out / f"{bundle}.zip") as zf:
        text = zf.read(f"{bundle}/install.txt").decode()
    assert "${" not in text
    assert f"{NEW_TAG} (Build: {BUILD_DATE})" in text


def test_sums_cover_the_deltas(released):
    out, code, pairs, config = released
    board = config["boards"][0]
    bundle = f"{board['bundle']}-{NEW_TAG}"
    with zipfile.ZipFile(out / f"{bundle}.zip") as zf:
        sums = zf.read(f"{bundle}/SHA256SUMS").decode()
    assert f"deltas/{board['bundle']}-{EARLIER_TAG}-to-{NEW_TAG}.mota" in sums


def test_an_image_built_with_another_version_is_refused(tmp_path):
    config = boards_config()
    make_all_files(tmp_path, config, 7, new_tag="v1.18.0-pces_v1.9.0")
    code = release.main(["--tag", NEW_TAG, "--build", str(tmp_path / "build"), "--previous",
                         str(tmp_path / "previous"), "--out", str(tmp_path / "out"), "--build-date", BUILD_DATE] + boards_args(tmp_path, config))
    assert code == 1


@pytest.mark.parametrize("tag", ["v1.18.0", "v1.18.0-pces2", "v1.18.0-pces_v16.0.0"])
def test_a_tag_not_in_the_release_form_is_refused(tmp_path, tag):
    code = release.main(["--tag", tag, "--build", str(tmp_path), "--previous", str(tmp_path),
                         "--out", str(tmp_path / "out"), "--build-date", BUILD_DATE])
    assert code == 1


def test_uf2_blocks_carry_address_and_family():
    data = bytes(random.Random(1).getrandbits(8) for _ in range(600))
    uf2 = release.uf2_from_image(data, 0x27000)
    assert len(uf2) == 3 * release.UF2_BLOCK
    fields = struct.unpack_from("<IIIIIIII", uf2, release.UF2_BLOCK)
    assert fields[3] == 0x27100
    assert fields[5:8] == (1, 3, release.NRF52840_FAMILY)


def test_zip_name_gives_the_tag():
    path = Path("SenseCap_Solar_repeater-v1.18.0-pces1.zip")
    assert release.tag_from_zip_name(path, "SenseCap_Solar_repeater") == "v1.18.0-pces1"
    assert release.tag_from_zip_name(path, "Heltec_tower_v2_repeater") is None


def test_images_json_gives_the_body_length_as_ota_image_does(released):
    out, code, pairs, config = released
    index = json.loads((out / "images.json").read_text())
    entry = index["boards"][0]
    old, new = pairs[entry["env"]]
    assert entry["image"]["len"] == len(new) - release.motalib.ENDF_LEN


def test_a_plain_image_built_with_another_version_is_refused(tmp_path):
    config = boards_config()
    make_all_files(tmp_path, config, 7)
    board = plain_boards(config)[0]
    build = tmp_path / "build" / board["env"]
    for path in build.iterdir():
        path.write_bytes(path.read_bytes().replace(NEW_TAG.encode(), b"v1.18.0-pces_v1.9.0"))
    code = release.main(["--tag", NEW_TAG, "--build", str(tmp_path / "build"), "--previous",
                         str(tmp_path / "previous"), "--out", str(tmp_path / "out"), "--build-date", BUILD_DATE] + boards_args(tmp_path, config))
    assert code == 1


@pytest.mark.parametrize("kind", [release.KIND_NRF52, release.KIND_ESP32])
def test_a_no_ota_zip_holds_its_images_and_texts(released, kind):
    out, code, pairs, config = released
    board = next(b for b in plain_boards(config) if b["kind"] == kind)
    bundle = f"{board['env']}_NO_OTA-{NEW_TAG}"
    name = f"{board['env']}-{NEW_TAG}"
    with zipfile.ZipFile(out / f"{bundle}.zip") as zf:
        members = set(zf.namelist())
        install = zf.read(f"{bundle}/install.txt").decode()
        about = zf.read(f"{bundle}/about.txt").decode()
        if kind == release.KIND_NRF52:
            uf2 = zf.read(f"{bundle}/{name}.uf2")
    if kind == release.KIND_NRF52:
        files = {f"{name}.uf2", f"{name}.hex", f"{name}-dfu.zip"}
        assert uf2 == release.uf2_from_image(pairs[board["env"]], PLAIN_BASE)
    else:
        files = {f"{name}-update.bin", f"{name}-merged.bin"}
    assert {f"{bundle}/{f}" for f in files} <= members
    assert "${" not in install
    assert "NO_OTA" in install
    assert "${" not in about
    assert "ota install" not in about


def test_ota_about_has_the_update_section(released):
    out, code, pairs, config = released
    board = ota_boards(config)[0]
    bundle = f"{board['bundle']}-{NEW_TAG}"
    with zipfile.ZipFile(out / f"{bundle}.zip") as zf:
        about = zf.read(f"{bundle}/about.txt").decode()
    assert "${" not in about
    assert "ota install" in about
    assert "What it is" in about
    assert "How it works" in about


def test_release_notes_list_every_zip(released):
    out, code, pairs, config = released
    notes = (out / "release-notes.md").read_text()
    for path in out.glob("*.zip"):
        assert path.name in notes
    assert "${" not in notes


def test_images_json_lists_the_no_ota_boards(released):
    out, code, pairs, config = released
    index = json.loads((out / "images.json").read_text())
    assert len(index["boards"]) == len(ota_boards(config))
    assert len(index["no_ota"]) == len(plain_boards(config))


def test_an_esp32_ota_zip_holds_both_images_and_no_bootloader(released):
    out, code, pairs, config = released
    board = esp32_ota_board(config)
    bundle = f"{board['bundle']}-{NEW_TAG}"
    name = f"{board['env']}-{NEW_TAG}"
    old, new = pairs[board["env"]]
    with zipfile.ZipFile(out / f"{bundle}.zip") as zf:
        members = set(zf.namelist())
        assert zf.read(f"{bundle}/{name}-update.bin") == new
        assert zf.read(f"{bundle}/{name}-merged.bin") == b"merged" + new
        install = zf.read(f"{bundle}/install.txt").decode()
        about = zf.read(f"{bundle}/about.txt").decode()
        readme = zf.read(f"{bundle}/deltas/README.txt").decode()
    assert not any(m.endswith(".uf2") or m.endswith(".hex") for m in members)
    assert "$" not in install
    assert board["chip"] in install
    assert "ota confirm" in about
    assert "-update.bin" in readme
    assert "pces1 has no" not in readme


def test_images_json_gives_an_esp32_ota_board_no_bootloader(released):
    out, code, pairs, config = released
    board = esp32_ota_board(config)
    index = json.loads((out / "images.json").read_text())
    entry = next(e for e in index["boards"] if e["env"] == board["env"])
    assert entry["kind"] == release.KIND_ESP32_OTA
    assert entry["bootloader"] is None
    assert entry["image"]["file"].endswith("-update.bin")
    assert len(entry["deltas"]) == 1


def test_an_esp32_ota_delta_is_lzma_when_the_earlier_image_decodes_it(released):
    out, code, pairs, config = released
    board = esp32_ota_board(config)
    bundle = f"{board['bundle']}-{NEW_TAG}"
    member = f"{bundle}/deltas/{board['bundle']}-{EARLIER_TAG}-to-{NEW_TAG}.mota"
    with zipfile.ZipFile(out / f"{bundle}.zip") as zf:
        container = zf.read(member)
    codec = release.motalib.parse_container(container).manifest.codec_id
    assert codec == release.motalib.CODEC_DETOOLS_SEQUENTIAL_LZMA


def test_every_ota_bootloader_is_kept_in_the_repository():
    # A release must build even when no earlier release is left to carry the bootloader over from.
    config = boards_config()
    for board in ota_boards(config):
        if board["kind"] == release.KIND_OTA:
            assert (release.BOOTLOADERS / bootloader_name(board, config)).is_file()


def test_the_kept_bootloader_is_used_without_an_earlier_zip(tmp_path):
    config = boards_config()
    board = ota_boards(config)[0]
    name = bootloader_name(board, config)
    copied = release.carried_bootloader([], name, tmp_path)
    assert copied.read_bytes() == (release.BOOTLOADERS / name).read_bytes()


TEST_BUILD_DATE = BUILD_DATE + release.TEST_SUFFIX


@pytest.fixture(scope="module")
def first_release(tmp_path_factory):
    """A release with no earlier zips, and a test build of every OTA board."""
    root = tmp_path_factory.mktemp("first")
    config = boards_config()
    pairs = make_all_files(root, config, 7)
    for path in (root / "previous").glob("*.zip"):
        path.unlink()
    tests = {}
    for board in ota_boards(config):
        if board.get("same_image_as"):
            continue   # its test build is the one of the board it names
        target = next(b for b in release.make_delta.BOARDS if b.env == board["env"])
        old, new = pairs[board["env"]]
        marker = (BUILD_DATE + release.TEST_SUFFIX).encode()
        body_len = len(new) - len(release.motalib.build_endf(b"", release.motalib.parse_endf_ident(new)))
        test = images.image_bytes(new[:body_len] + marker, target, NEW_TAG)
        tests[board["env"]] = test
        folder = root / "build-test" / board["env"]
        folder.mkdir(parents=True)
        if board["kind"] == release.KIND_ESP32_OTA:
            (folder / "firmware.bin").write_bytes(test)
        else:
            images.write_hex(folder / "firmware.hex", test, target.app_base)
    code = release.main(["--tag", NEW_TAG, "--build", str(root / "build"), "--previous", str(root / "previous"),
                         "--test-build", str(root / "build-test"), "--out", str(root / "out"),
                         "--build-date", BUILD_DATE] + boards_args(root, config))
    return root / "out", code, pairs, tests, config


def test_a_first_release_carries_test_deltas_there_and_back(first_release):
    out, code, pairs, tests, config = first_release
    assert code == 0
    for board in ota_boards(config):
        old, new = pairs[board["env"]]
        test = tests[board["env"]]
        bundle = f"{board['bundle']}-{NEW_TAG}"
        base = f"{bundle}/deltas/test/{board['bundle']}-{NEW_TAG}"
        with zipfile.ZipFile(out / f"{bundle}.zip") as zf:
            there = zf.read(f"{base}-release-to-test.mota")
            back = zf.read(f"{base}-test-to-release.mota")
            readme = zf.read(f"{bundle}/deltas/test/README.txt").decode()
            deltas_readme = zf.read(f"{bundle}/deltas/README.txt").decode()
        assert apply_container(new, there) == test
        assert apply_container(test, back) == new
        assert TEST_BUILD_DATE in readme
        assert "test/README.txt" in deltas_readme


def test_images_json_lists_test_deltas_apart(first_release):
    out, code, pairs, tests, config = first_release
    index = json.loads((out / "images.json").read_text())
    for entry in index["boards"]:
        assert entry["deltas"] == []
        assert [row["from"] for row in entry["test_deltas"]] == ["release", "test"]


def test_no_test_deltas_when_an_earlier_release_exists(released):
    out, code, pairs, config = released
    index = json.loads((out / "images.json").read_text())
    for entry in index["boards"]:
        assert entry["test_deltas"] == []


def shared_boards(config):
    return [b for b in config["boards"] if b.get("same_image_as")]


def test_a_board_sharing_a_build_takes_deltas_from_the_other_boards_zips(released):
    out, code, pairs, config = released
    assert shared_boards(config), "boards.json has no board marked same_image_as"
    index = json.loads((out / "images.json").read_text())
    by_zip = {entry["zip"]: entry for entry in index["boards"]}
    for board in shared_boards(config):
        entry = by_zip[f"{board['bundle']}-{NEW_TAG}.zip"]
        other = by_zip[f"{board['same_image_as']}-{NEW_TAG}.zip"]
        assert entry["image"]["body_hash"] == other["image"]["body_hash"]
        assert [row["from_body_hash"] for row in entry["deltas"]] == [row["from_body_hash"] for row in other["deltas"]]
        assert entry["bootloader"]["file"].startswith(f"{board['bundle']}-{NEW_TAG}/")


def board_stand_in(bundle, env="RAK_4631_repeater_pces_ota", kind="nrf52_ota", shared=None):
    board = {"bundle": bundle, "env": env, "kind": kind}
    if shared:
        board["same_image_as"] = shared
    return board


def test_shared_image_problems_are_named():
    plain = board_stand_in("A")
    assert release.shared_image_problem([plain, board_stand_in("B", shared="A")]) is None
    assert "share" in release.shared_image_problem([plain, board_stand_in("B")])
    assert "no other board" in release.shared_image_problem([plain, board_stand_in("B", shared="C")])
    assert "no other board" in release.shared_image_problem([board_stand_in("B", shared="B")])
    other_env = board_stand_in("B", env="RAK_3401_repeater_pces_ota", shared="A")
    assert "another build" in release.shared_image_problem([plain, other_env])


def test_the_boards_list_has_no_shared_image_problem():
    assert release.shared_image_problem(boards_config()["boards"]) is None



def long_translations(folder):
    """Translations long enough that the page with all of them is over GitHub's limit."""
    folder.mkdir()
    long_text = "## Section\n\n" + "word " * 6000 + "\n"
    for language in release.translate_notes.LANGUAGES:
        (folder / f"release-notes.{language.code}.md.in").write_text(long_text)
    return folder


def run_release(root, config, translations):
    return release.main(["--tag", NEW_TAG, "--build", str(root / "build"), "--previous", str(root / "previous"),
                         "--out", str(root / "out"), "--build-date", BUILD_DATE,
                         "--translations", str(translations)] + boards_args(root, config))


def test_translations_too_long_for_the_page_are_attached(tmp_path):
    """GitHub refuses a release page over 125,000 characters (v1.1.10's first runs). The page then keeps
    the English, and each translation becomes a file attached to the release, linked from the top."""
    config = boards_config()
    make_all_files(tmp_path, config, 10)
    code = run_release(tmp_path, config, long_translations(tmp_path / "translations"))
    assert code == 0
    page = (tmp_path / "out" / "release-notes.md").read_text()
    assert len(page) <= release.RELEASE_BODY_MAX
    assert "<details>" not in page
    first_line = page.split("\n", 1)[0]
    for language in release.translate_notes.LANGUAGES:
        attached = tmp_path / "out" / f"release-notes.{language.code}.md"
        assert attached.read_text().startswith(f"# {language.label}\n")
        url = f"{release.REPOSITORY}/releases/download/{NEW_TAG}/release-notes.{language.code}.md"
        assert f"[{language.name}]({url})" in first_line


def test_english_too_long_for_the_page_stops_the_run(tmp_path, monkeypatch, capsys):
    """When even the English alone is too long, main fails in the Assemble step, before the tag."""
    config = boards_config()
    make_all_files(tmp_path, config, 10)
    monkeypatch.setattr(release, "RELEASE_BODY_MAX", 1000)
    code = run_release(tmp_path, config, long_translations(tmp_path / "translations"))
    assert code == 1
    assert not (tmp_path / "out" / "release-notes.md").exists()
    assert "1000" in capsys.readouterr().err
