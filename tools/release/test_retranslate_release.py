"""retranslate_release.py without the API: the page split into its English and translations, laid out
again, and a language that fails keeping its earlier section."""

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import retranslate_release  # noqa: E402
import translate_notes  # noqa: E402

ENGLISH = """## Overview

PCES firmware, edited on the release page after it was published. See `get pces.load`.

## New For This Release

- Standby repeater (`pces.standby`, off by default)
"""


TAG = "v1.18.0-pces_v1.1.10"


def fake_translate(client, source, language):
    return source.replace("Overview", f"Overview-{language.code}")


def test_a_page_with_translations_splits_back_into_its_english(tmp_path):
    first = tmp_path / "first"
    retranslate_release.translate_all(None, ENGLISH, "", first, translate=fake_translate)
    page = retranslate_release.assemble(ENGLISH, first, TAG)[0]
    assert page.startswith("🌐 ")
    assert '<a id="overview"></a>' in page
    english, translations = retranslate_release.split_page(page)
    assert english == ENGLISH
    assert "## Translations" in translations
    spanish = translate_notes.LANGUAGES[0]
    assert "Overview-es" in retranslate_release.earlier_section(translations, spanish)
    # laid out again from the same parts: the same page
    assert retranslate_release.assemble(english, first, TAG)[0] == page


def test_a_page_in_english_only(tmp_path):
    english, translations = retranslate_release.split_page(ENGLISH)
    assert english == ENGLISH
    assert translations == ""


def test_a_language_that_fails_keeps_its_earlier_section(tmp_path):
    first = tmp_path / "first"
    retranslate_release.translate_all(None, ENGLISH, "", first, translate=fake_translate)
    english, earlier = retranslate_release.split_page(retranslate_release.assemble(ENGLISH, first, TAG)[0])
    edited = english.replace("edited on the release page", "edited again on the release page")
    failing = translate_notes.LANGUAGES[1]

    def translate_some(client, source, language):
        if language.code == failing.code:
            raise RuntimeError("API error")
        if language.code == "de":
            return source.replace("`get pces.load`", "get pces.load")   # a code span lost: fails the check
        return fake_translate(client, source, language)

    second = tmp_path / "second"
    translated, kept = retranslate_release.translate_all(None, edited, earlier, second, translate=translate_some)
    assert (translated, kept) == (len(translate_notes.LANGUAGES) - 2, 2)
    assert "edited again" in (second / "release-notes.es.md.in").read_text()
    assert "edited again" not in (second / f"release-notes.{failing.code}.md.in").read_text()
    assert "edited again" not in (second / "release-notes.de.md.in").read_text()
    page = retranslate_release.assemble(edited, second, TAG)[0]
    assert page.count("<details>") == len(translate_notes.LANGUAGES)


def test_translations_too_long_for_the_page_are_attached_and_read_back(tmp_path, monkeypatch):
    """A page over GitHub's limit keeps the English; each translation is an attached file, and a
    language whose translation fails next time keeps its attached file's text."""
    monkeypatch.setattr(retranslate_release.release, "RELEASE_BODY_MAX", 1000)
    first = tmp_path / "first"
    retranslate_release.translate_all(None, ENGLISH, "", first, translate=fake_translate)
    page, attachments = retranslate_release.assemble(ENGLISH, first, TAG)
    assert "<details>" not in page
    assert len(attachments) == len(translate_notes.LANGUAGES)
    attached = tmp_path / "attached"
    attached.mkdir()
    for name, text in attachments.items():
        (attached / name).write_text(text)
    english, earlier = retranslate_release.split_page(page)
    assert english == ENGLISH
    assert earlier == ""
    failing = translate_notes.LANGUAGES[1]

    def translate_some(client, source, language):
        if language.code == failing.code:
            raise RuntimeError("API error")
        return fake_translate(client, source, language)

    second = tmp_path / "second"
    translated, kept = retranslate_release.translate_all(None, english, earlier, second,
                                                         translate=translate_some, attached=attached)
    assert (translated, kept) == (len(translate_notes.LANGUAGES) - 1, 1)
    kept_text = (second / f"release-notes.{failing.code}.md.in").read_text()
    assert kept_text == fake_translate(None, ENGLISH, failing)
