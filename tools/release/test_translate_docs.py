"""Tests of the docs translations: the page layout (language line, English, translations at the end),
the check on a translation. Nothing here calls the Claude API."""

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import release  # noqa: E402
import translate_docs  # noqa: E402
from translate_notes import LANGUAGES  # noqa: E402

import pytest  # noqa: E402

PAGES = translate_docs.DEFAULT_PAGES


def parts(page: Path):
    """(the page's text, its English, its translations section, what is translated, the bodies)."""
    page_text = page.read_text()
    english, section = translate_docs.split_page(page_text)
    source = translate_docs.english_source(english)
    return page_text, english, section, source, translate_docs.earlier_bodies(section)


@pytest.mark.parametrize("page", PAGES, ids=lambda page: page.name)
def test_the_page_has_every_language_at_the_end(page):
    page_text, english, section, source, bodies = parts(page)
    assert sorted(bodies) == sorted(language.code for language in LANGUAGES)


@pytest.mark.parametrize("page", PAGES, ids=lambda page: page.name)
def test_the_language_line_is_under_the_title_and_links_to_the_sections(page):
    page_text, english, section, source, bodies = parts(page)
    lines = page_text.split("\n")
    assert lines[0].startswith("# ")
    assert lines[1] == ""
    assert lines[2] == translate_docs.language_line(LANGUAGES)
    for language in LANGUAGES:
        assert f'<a id="{release.translation_id(language)}"></a>' in section


@pytest.mark.parametrize("page", PAGES, ids=lambda page: page.name)
def test_laying_the_page_out_again_changes_nothing(page):
    page_text, english, section, source, bodies = parts(page)
    commit = section.split("last run at ")[1].split(" ")[0]
    assert translate_docs.layout(source, bodies, commit) == page_text


@pytest.mark.parametrize("page", PAGES, ids=lambda page: page.name)
def test_translated_headings_carry_the_english_anchors_with_the_language_code(page):
    page_text, english, section, source, bodies = parts(page)
    english_ids = release.heading_ids(source, set())
    for language in LANGUAGES:
        for english_id in english_ids:
            assert f'<a id="{language.code}-{english_id}"></a>' in section, (language.code, english_id)


@pytest.mark.parametrize("page", PAGES, ids=lambda page: page.name)
def test_each_translation_is_a_section_that_opens_on_a_click(page):
    page_text, english, section, source, bodies = parts(page)
    for language in LANGUAGES:
        assert f"<details>\n<summary><b>{language.label}</b></summary>" in section


@pytest.mark.parametrize("page", PAGES, ids=lambda page: page.name)
def test_the_english_passes_its_own_check(page):
    page_text, english, section, source, bodies = parts(page)
    assert translate_docs.check_doc_translation(source, source) == []


@pytest.mark.parametrize("page", PAGES, ids=lambda page: page.name)
def test_a_changed_code_block_is_caught(page):
    page_text, english, section, source, bodies = parts(page)
    found = translate_docs.FENCE.search(source)
    if found is None:
        pytest.skip("this page has no code block")
    first_block = found.group(0)
    damaged = source.replace(first_block, "```\nchanged\n```", 1)
    problems = translate_docs.check_doc_translation(source, damaged)
    assert any(problem.startswith("fenced code blocks changed") for problem in problems)


def test_a_code_span_that_wraps_is_compared_as_one():
    wrapped = "Run `pip install\n  intelhex` first."
    rewrapped = "Ejecuta primero `pip install intelhex`."
    assert translate_docs.check_doc_translation(wrapped, rewrapped) == []


def test_a_page_without_translations_is_only_the_english():
    english, section = translate_docs.split_page("# Title\n\nText.\n")
    assert section == ""
    assert translate_docs.layout(translate_docs.english_source(english), {}, "abc") == "# Title\n\nText.\n"
