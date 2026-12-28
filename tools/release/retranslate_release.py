#!/usr/bin/env python3
"""Translate a published (or draft) release page again, from the English it shows now.

The release Action translates the notes only when asked, from the template of that commit. After a
release, the English is often edited on the release page itself, and those edits are never
translated. This takes the page's current text, keeps its English (everything between the language
line at the top and the "Translations" heading at the end), translates that English into each
language of translate_notes.LANGUAGES, and lays the page out again as release.py does: the language
line at the top, anchors on the headings, and each translation as a section that opens on a click.

A language whose translation fails its check, or an API error for one language, keeps the section
the page had for it (with a warning), so a bad run never loses a translation. When not one language
is translated (no credit on the API account, a revoked key...), the exit status is 1 and nothing is
written: the page stays as it was.

Usage: retranslate_release.py --body-in page.md --body-out new.md --work DIR
Run by the "Translate Release Notes" Action (.github/workflows/translate-release-notes.yml), which reads
the page with `gh release view` and writes it back with `gh release edit`.
"""

from __future__ import annotations

import argparse
import os
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import release  # noqa: E402
import translate_notes  # noqa: E402

# The language line release.translations_line puts at the top of the page.
LANGUAGE_LINE_MARK = "🌐"
# The rule and heading release.translated_sections puts before the translations (the heading may
# carry its anchor line).
TRANSLATIONS_START = re.compile(r'\n---\n\n(?:<a id="[^"]*"></a>\n\n)?## ' + re.escape(release.TRANSLATIONS_HEADING) + r"\n")
# The anchor release.anchor_headings puts before a heading, with the blank line after it.
ANCHOR_LINE = re.compile(r'^<a id="[^"]*"></a>\n\n', re.MULTILINE)


def split_page(body: str) -> tuple[str, str]:
    """The page's English (without the language line and the heading anchors) and its translations
    part (from the rule before the "Translations" heading to the end; empty when it has none)."""
    body = body.replace("\r\n", "\n")
    translations = ""
    match = TRANSLATIONS_START.search(body)
    if match is not None:
        translations = body[match.start():]
        body = body[:match.start()]
    if body.startswith(LANGUAGE_LINE_MARK):
        first_break = body.find("\n\n")
        body = body[first_break + 2:]
    english = ANCHOR_LINE.sub("", body).strip() + "\n"
    return english, translations


def earlier_section(translations: str, language) -> str | None:
    """The text of a language's section in the page's translations part, without its anchors (None
    when the page has no section for it)."""
    opening = f"<summary><b>{language.label}</b></summary>\n\n"
    start = translations.find(opening)
    if start < 0:
        return None
    start += len(opening)
    end = translations.find("\n\n</details>", start)
    if end < 0:
        return None
    return ANCHOR_LINE.sub("", translations[start:end]).strip() + "\n"


def assemble(english: str, translated: Path) -> str:
    """The page, laid out as release.release_notes lays it out, from the English and the
    release-notes.<code>.md.in files in *translated*."""
    languages = release.translations_present(translated)
    taken = {release.translation_id(language) for language in translate_notes.LANGUAGES}
    english = english.rstrip()
    english_ids = release.heading_ids(english, taken)
    return (release.translations_line(languages) + release.anchor_headings(english, english_ids) + "\n"
            + release.translated_sections({}, translated, languages, english_ids, taken))


def translate_all(client, english: str, earlier: str, out: Path, translate=translate_notes.translate) -> tuple[int, int]:
    """Each language into out/release-notes.<code>.md.in: translated now, or the page's earlier
    section when that fails. -> (translated now, kept from before)."""
    out.mkdir(parents=True, exist_ok=True)
    translated = 0
    kept = 0
    for language in translate_notes.LANGUAGES:
        text = None
        try:
            text = translate(client, english, language)
            problems = translate_notes.check_translation(english, text)
            if problems:
                print(f"::warning::{language.english_name}: translation failed its check: " + "; ".join(problems))
                text = None
        except Exception as e:  # noqa: BLE001 - an API error for one language must not stop the others
            print(f"::warning::{language.english_name}: no translation ({e})")
        if text is not None:
            (out / f"release-notes.{language.code}.md.in").write_text(text)
            print(f"{language.english_name}: translated ({len(text)} characters)")
            translated += 1
            continue
        before = earlier_section(earlier, language)
        if before is not None:
            (out / f"release-notes.{language.code}.md.in").write_text(before)
            print(f"::warning::{language.english_name}: the page's earlier translation kept")
            kept += 1
    return translated, kept


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Translate a release page again from its current English.")
    parser.add_argument("--body-in", type=Path, required=True, help="the release page's text now")
    parser.add_argument("--body-out", type=Path, required=True, help="where the new page text goes")
    parser.add_argument("--work", type=Path, required=True, help="a scratch folder")
    args = parser.parse_args(argv)

    if not os.environ.get("ANTHROPIC_API_KEY"):
        print("::error::ANTHROPIC_API_KEY is not set: nothing translated")
        return 1
    import anthropic

    english, earlier = split_page(args.body_in.read_text())
    (args.work / "english.md").parent.mkdir(parents=True, exist_ok=True)
    (args.work / "english.md").write_text(english)
    translated, kept = translate_all(anthropic.Anthropic(), english, earlier, args.work / "translations")
    if translated == 0:
        print("::error::no language was translated (see the warnings above); the release page is left as it was")
        return 1
    args.body_out.write_text(assemble(english, args.work / "translations"))
    print(f"{translated} language(s) translated, {kept} kept from before")
    return 0


if __name__ == "__main__":
    sys.exit(main())
