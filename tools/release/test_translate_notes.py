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
    notes, attachments = release.release_notes("v1.18.0-pces_v1.1.0", [ENTRY], [])
    assert "<details>" not in notes
    first_heading = SOURCE.split("\n", 1)[0]
    assert notes.startswith(f'<a id="{release.heading_slug(release.heading_title(first_heading))}"></a>\n\n{first_heading}')


def test_each_heading_has_an_anchor_to_link_to():
    notes, attachments = release.release_notes("v1.18.0-pces_v1.1.0", [ENTRY], [])
    assert '<a id="lora-ota-updating-over-the-mesh"></a>\n\n## LoRa-OTA: Updating over the mesh' in notes
    for index in release.heading_lines(notes):
        assert notes.split("\n")[index - 2].startswith('<a id="')


def test_a_heading_slug_is_githubs():
    assert release.heading_slug("LoRa-OTA: Updating over the mesh") == "lora-ota-updating-over-the-mesh"
    assert release.heading_slug("How It Works") == "how-it-works"
    assert release.heading_slug("Descripción general") == "descripción-general"


def test_a_repeated_heading_gets_a_number_and_code_is_left_alone():
    text = "## Versions\n\n```\n# not a heading\n```\n\n## Versions\n"
    taken = set()
    ids = release.heading_ids(text, taken)
    assert ids == ["versions", "versions-1"]
    anchored = release.anchor_headings(text, ids)
    assert anchored.count("<a id=") == 2
    assert "# not a heading" in anchored


def test_the_english_comes_first_and_each_translation_is_a_section_after_it(tmp_path):
    for language in translate_notes.LANGUAGES:
        text = f"## Translated into {language.english_name}\n\n| a | b | c |\n|---|---|---|\n${{downloads}}\n"
        (tmp_path / f"release-notes.{language.code}.md.in").write_text(text)
    notes, attachments = release.release_notes("v1.18.0-pces_v1.1.0", [ENTRY], [], tmp_path)
    first_line = notes.split("\n", 1)[0]
    for language in translate_notes.LANGUAGES:
        assert f"[{language.name}](#translation-{language.code})" in first_line
        assert f'<a id="translation-{language.code}"></a>' in notes
    english_start = notes.index(SOURCE.split("\n", 1)[0])
    assert '<a id="translations"></a>' in notes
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
    notes, attachments = release.release_notes("v1.18.0-pces_v1.1.0", [ENTRY], [], tmp_path)
    assert notes.count("<details>") == 1
    assert "Deutsch" in notes
    assert "Español" not in notes


def test_a_translations_headings_take_the_english_anchors_with_its_language_code(tmp_path):
    # Each English heading, translated: the same number of headings as the English.
    english_headings = [SOURCE.split("\n")[index] for index in release.heading_lines(SOURCE)]
    spanish = "\n\n".join(f"## {title.lstrip('#').strip()} (es)" for title in english_headings) + "\n"
    (tmp_path / "release-notes.es.md.in").write_text(spanish)
    notes, attachments = release.release_notes("v1.18.0-pces_v1.1.0", [ENTRY], [], tmp_path)
    assert '<a id="es-lora-ota-updating-over-the-mesh"></a>\n\n## LoRa-OTA: Updating over the mesh (es)' in notes
