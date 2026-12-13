"""Tests of the docs translations: the page layout (language line, English, translations at the end),
the check on a translation. Nothing here calls the Claude API."""

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import release  # noqa: E402
import translate_docs  # noqa: E402
from translate_notes import LANGUAGES  # noqa: E402

PAGE = translate_docs.DEFAULT_PAGES[0]
PAGE_TEXT = PAGE.read_text()
ENGLISH, SECTION = translate_docs.split_page(PAGE_TEXT)
SOURCE = translate_docs.english_source(ENGLISH)
BODIES = translate_docs.earlier_bodies(SECTION)


def test_the_page_has_every_language_at_the_end():
    assert sorted(BODIES) == sorted(language.code for language in LANGUAGES)


def test_the_language_line_is_under_the_title_and_links_to_the_sections():
    lines = PAGE_TEXT.split("\n")
    assert lines[0].startswith("# ")
    assert lines[1] == ""
    assert lines[2] == translate_docs.language_line(LANGUAGES)
    for language in LANGUAGES:
        assert f'<a id="{release.translation_id(language)}"></a>' in SECTION


def test_laying_the_page_out_again_changes_nothing():
    commit = SECTION.split("last run at ")[1].split(" ")[0]
    assert translate_docs.layout(SOURCE, BODIES, commit) == PAGE_TEXT


def test_translated_headings_carry_the_english_anchors_with_the_language_code():
    english_ids = release.heading_ids(SOURCE, set())
    for language in LANGUAGES:
        for english_id in english_ids:
            assert f'<a id="{language.code}-{english_id}"></a>' in SECTION, (language.code, english_id)


def test_each_translation_is_a_section_that_opens_on_a_click():
    for language in LANGUAGES:
        assert f"<details>\n<summary><b>{language.label}</b></summary>" in SECTION


def test_the_english_passes_its_own_check():
    assert translate_docs.check_doc_translation(SOURCE, SOURCE) == []


def test_a_changed_code_block_is_caught():
    damaged = SOURCE.replace("ota on, idle; boot normal; bl: ok, resumes\n", "ota on, inactivo\n", 1)
    problems = translate_docs.check_doc_translation(SOURCE, damaged)
    assert any(problem.startswith("fenced code blocks changed") for problem in problems)


def test_a_code_span_that_wraps_is_compared_as_one():
    wrapped = "Run `pip install\n  intelhex` first."
    rewrapped = "Ejecuta primero `pip install intelhex`."
    assert translate_docs.check_doc_translation(wrapped, rewrapped) == []


def test_a_page_without_translations_is_only_the_english():
    english, section = translate_docs.split_page("# Title\n\nText.\n")
    assert section == ""
    assert translate_docs.layout(translate_docs.english_source(english), {}, "abc") == "# Title\n\nText.\n"
