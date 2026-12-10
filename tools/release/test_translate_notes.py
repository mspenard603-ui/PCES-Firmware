"""Tests of the release notes translations: the check on a translation, and the release page with
them. Nothing here calls the Claude API."""

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import release  # noqa: E402
import translate_notes  # noqa: E402

SOURCE = (HERE / "release-notes.md.in").read_text()

ENTRY = {"board": "Seeed SenseCAP Solar (nRF52840)", "zip": "SenseCap_Solar_repeater-v1.18.0-pces_v1.1.0.zip",
         "image": {"body_hash": "0011223344556677"}, "deltas": []}


def test_the_english_template_passes_its_own_check():
    assert translate_notes.check_translation(SOURCE, SOURCE) == []


def test_a_lost_placeholder_is_caught():
    damaged = SOURCE.replace("${downloads}", "")
    assert "placeholder ${downloads} missing" in translate_notes.check_translation(SOURCE, damaged)


def test_a_translated_code_span_is_caught():
    damaged = SOURCE.replace("`ota install`", "`ota instalar`", 1)
    problems = translate_notes.check_translation(SOURCE, damaged)
    assert "code span `ota install` missing" in problems
    assert "code span `ota instalar` not in the English" in problems


def test_a_changed_url_is_caught():
    url = "https://github.com/mspenard603-ui/PCES-Firmware/blob/main/docs/pces/PCES_about.md"
    damaged = SOURCE.replace(url, url.replace("PCES_about", "PCES_acerca"))
    assert f"URL {url} missing" in translate_notes.check_translation(SOURCE, damaged)


def test_without_translations_the_page_is_the_english():
    notes = release.release_notes("v1.18.0-pces_v1.1.0", [ENTRY], [])
    assert "<details>" not in notes
    assert notes.startswith(SOURCE.split("\n", 1)[0])


def test_the_english_comes_first_and_each_translation_is_a_section_after_it(tmp_path):
    for language in translate_notes.LANGUAGES:
        text = f"## Translated into {language.english_name}\n\n| a | b | c |\n|---|---|---|\n${{downloads}}\n"
        (tmp_path / f"release-notes.{language.code}.md.in").write_text(text)
    notes = release.release_notes("v1.18.0-pces_v1.1.0", [ENTRY], [], tmp_path)
    first_line = notes.split("\n", 1)[0]
    for language in translate_notes.LANGUAGES:
        assert f"[{language.name}](#translations)" in first_line
    english_start = notes.index(SOURCE.split("\n", 1)[0])
    assert english_start < notes.index("## Translations")
    positions = []
    for language in translate_notes.LANGUAGES:
        position = notes.index(f"<summary><b>{language.label}</b></summary>")
        assert position > notes.index("## Translations")
        positions.append(position)
    assert positions == sorted(positions)
    assert notes.count(ENTRY["zip"]) == len(translate_notes.LANGUAGES) + 1
    assert notes.count("<details>") == notes.count("</details>") == len(translate_notes.LANGUAGES)
    assert "${" not in notes


def test_a_missing_language_is_left_out(tmp_path):
    (tmp_path / "release-notes.de.md.in").write_text("## Übersicht\n\n${downloads}\n")
    notes = release.release_notes("v1.18.0-pces_v1.1.0", [ENTRY], [], tmp_path)
    assert notes.count("<details>") == 1
    assert "Deutsch" in notes
    assert "Español" not in notes
