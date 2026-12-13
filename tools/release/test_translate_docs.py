"""Tests of the docs translations: the language line, the check on a translation, the committed
translations. Nothing here calls the Claude API."""

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import translate_docs  # noqa: E402
from translate_notes import LANGUAGES  # noqa: E402

PAGE = translate_docs.DEFAULT_PAGES[0]
ENGLISH = PAGE.read_text()
SOURCE = translate_docs.without_language_line(ENGLISH)


def test_the_english_page_has_its_language_line():
    assert translate_docs.language_line(PAGE) in ENGLISH


def test_the_language_line_is_put_in_once():
    once = translate_docs.with_language_line(SOURCE, PAGE)
    assert translate_docs.with_language_line(once, PAGE) == once
    assert translate_docs.without_language_line(once) == SOURCE


def test_the_language_line_goes_under_the_title():
    lines = translate_docs.with_language_line(SOURCE, PAGE).split("\n")
    assert lines[0].startswith("# ")
    assert lines[1] == ""
    assert lines[2] == translate_docs.language_line(PAGE)


def test_the_english_page_passes_its_own_check():
    assert translate_docs.check_doc_translation(SOURCE, SOURCE) == []


def test_a_changed_code_block_is_caught():
    damaged = SOURCE.replace("ota on, idle; boot normal; bl: ok, resumes\n", "ota on, inactivo\n", 1)
    problems = translate_docs.check_doc_translation(SOURCE, damaged)
    assert any(problem.startswith("fenced code blocks changed") for problem in problems)


def test_every_language_has_a_translation_linking_back():
    # Not checked against the English here: an English edit not yet translated again would fail
    # it. translate_docs.py checks each translation against the English it was made from.
    for language in LANGUAGES:
        path = translate_docs.translation_path(PAGE, language)
        assert path.exists(), path.name
        text = path.read_text()
        assert text.startswith(f"🌐 [English]({PAGE.name}) · **{language.label}**\n")
