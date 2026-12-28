#!/usr/bin/env python3
"""Translate operator guides in docs/ into the release page's languages, at the end of the page.

The English is the only text anyone edits. For each page given (by default ota-using.md, airtime-reserve_using.md, PCES_about.md, load_using.md, link-stats_using.md, bridge-guard_using.md and standby_using.md in docs/pces),
this translates the English into each language of translate_notes.LANGUAGES and lays the page out as
the release page is laid out (release.py):

- a line under the title linking to each translation (#translation-<code>);
- the English;
- a "Translations" heading, then each language as a section that opens on a click, with an anchor on
  the section (translation-es) and on each of its headings: the English heading's anchor with the
  language code in front (es-5-install), so a link names the same section in every language.

The translations section starts at a comment line (TRANSLATIONS_MARK); everything above it is the
English. Run again after the English changes: the translations section is rebuilt.

The translator and its checks are the release notes' (translate_notes.py), plus two for docs: every
fenced code block (command output, examples) must come through exactly as in the English, and code
spans may wrap onto the next line. A language that fails its check, or an API error for one language,
keeps its earlier section, with a warning. When not one language comes through, the exit status is 1.
Without ANTHROPIC_API_KEY nothing is translated (exit status 1: run by hand, a silent no-op would
look like success).

Usage: translate_docs.py [page.md ...] [--commit SHA]
Run by the "Translate Docs" Action (.github/workflows/translate-docs.yml), which commits the result.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import release  # noqa: E402
from translate_notes import LANGUAGES, Language, check_translation, translate  # noqa: E402

REPO = HERE.parent.parent
DEFAULT_PAGES = [
    REPO / "docs" / "pces" / "ota-using.md",
    REPO / "docs" / "pces" / "airtime-reserve_using.md",
    REPO / "docs" / "pces" / "PCES_about.md",
    REPO / "docs" / "pces" / "load_using.md",
    REPO / "docs" / "pces" / "link-stats_using.md",
    REPO / "docs" / "pces" / "bridge-guard_using.md",
    REPO / "docs" / "pces" / "standby_using.md",
]

# The English page's language line starts with this, so a later run finds and replaces it.
LANGUAGE_LINE_MARK = "🌐"
# The first line of the translations section; everything above it is the English.
TRANSLATIONS_MARK = "<!-- translations -->"
TRANSLATIONS_COMMENT = ("<!-- Machine translations of the English above, last run at {commit} by "
                        "tools/release/translate_docs.py. Edit the English, not these. -->")
# An earlier section of a language starts at its anchor line.
SECTION_ANCHOR = re.compile(r'^<a id="translation-([a-z]+)"></a>$', re.MULTILINE)

FENCE = re.compile(r"^```.*?^```", re.MULTILINE | re.DOTALL)
# A code span may run onto the next line (but not across a blank line).
CODE_SPAN = re.compile(r"`[^`\n]+(?:\n[^`\n]+)*`")

DOC_PROMPT = """\
You translate an operator's guide of an open-source firmware project from English into {language}.
The firmware runs on LoRa mesh repeaters (MeshCore); its readers are radio and mesh operators who
install firmware on their own boards and update it over the mesh, so the wording of every step,
warning and table must stay exact.

Output only the translated document, nothing before or after it.

Keep exactly as they are, character for character:
- the Markdown structure: headings, lists and their numbering, tables (same rows and columns), bold
  and italics, line breaks;
- every fenced code block (``` ... ```), untouched: it is command output;
- every URL and every link target (such as ota_protocol_spec.md), and every `code span` (commands
  such as `ota install`, file names, environment names, version tags, status words such as `idle`);
- product and board names (MeshCore, PCES, Wadamesh, Commsol, Heltec V3, SenseCAP Solar, Station G3,
  RAK4631, PlatformIO...) and the terms LoRa, LoRa-OTA, OTA, .mota, delta, flood, advert, CLI, DFU,
  UF2, SoftDevice.
Translate the headings, link texts, image alt texts, table header cells and everything else. Don't
add, drop or explain anything.

Style: {style}"""


def code_spans(text: str) -> Counter:
    """The `code spans` outside fenced blocks, whitespace collapsed: a span may wrap onto the next line,
    and a translation may wrap it elsewhere."""
    spans = Counter()
    for span in CODE_SPAN.findall(FENCE.sub("", text)):
        spans[" ".join(span.split())] += 1
    return spans


def check_doc_translation(source: str, translated: str) -> list[str]:
    """The release notes' check (its code spans can't wrap; these are compared here instead), plus
    the fenced code blocks (empty: nothing lost or changed)."""
    problems = []
    for problem in check_translation(FENCE.sub("", source), FENCE.sub("", translated)):
        if not problem.startswith("code span "):
            problems.append(problem)
    expected = code_spans(source)
    found = code_spans(translated)
    for item in sorted(expected - found):
        problems.append(f"code span {item} missing")
    for item in sorted(found - expected):
        problems.append(f"code span {item} not in the English")
    expected = Counter(FENCE.findall(source))
    found = Counter(FENCE.findall(translated))
    if expected != found:
        problems.append(f"fenced code blocks changed ({sum(expected.values())} in the English, "
                        f"{sum((expected & found).values())} kept)")
    return problems


def language_line(languages: list) -> str:
    """The line under the title that links to every translation on the page."""
    links = []
    for language in languages:
        links.append(f"[{language.name}](#{release.translation_id(language)})")
    return f"{LANGUAGE_LINE_MARK} " + " · ".join(links) + " (machine translations, at the end of this page)"


def split_page(page_text: str) -> tuple[str, str]:
    """(the English, the translations section) of a page; the section is empty when there is none."""
    index = page_text.find(TRANSLATIONS_MARK)
    if index < 0:
        return page_text, ""
    return page_text[:index], page_text[index:]


def english_source(english: str) -> str:
    """What is translated: the English less its language line (and the blank line after it)."""
    kept = []
    skip_blank = False
    for line in english.split("\n"):
        if line.startswith(LANGUAGE_LINE_MARK + " "):
            skip_blank = True
            continue
        if skip_blank and line.strip() == "":
            skip_blank = False
            continue
        skip_blank = False
        kept.append(line)
    return "\n".join(kept).strip() + "\n"


def with_language_line(source: str, languages: list) -> str:
    """The English with the language line right under the first heading."""
    lines = source.strip().split("\n")
    title = 0
    while title < len(lines) and not lines[title].startswith("# "):
        title += 1
    if title == len(lines):
        return language_line(languages) + "\n\n" + "\n".join(lines) + "\n"
    rest = lines[title + 1:]
    while rest and rest[0].strip() == "":
        rest.pop(0)
    return "\n".join(lines[:title + 1] + ["", language_line(languages), ""] + rest) + "\n"


def earlier_bodies(section: str) -> dict:
    """Each language's translation in an earlier translations section, by code, without the
    <details> wrapping and the heading anchors (so it can be laid out again)."""
    bodies = {}
    starts = list(SECTION_ANCHOR.finditer(section))
    for number, start in enumerate(starts):
        end = len(section)
        if number + 1 < len(starts):
            end = starts[number + 1].start()
        part = section[start.end():end]
        opened = part.find("</summary>")
        closed = part.rfind("</details>")
        if opened < 0 or closed < 0:
            continue
        body = part[opened + len("</summary>"):closed]
        body = re.sub(r'^<a id="[^"]*"></a>\n\n', "", body, flags=re.MULTILINE)
        bodies[start.group(1)] = body.strip() + "\n"
    return bodies


def translations_section(source: str, bodies: dict, commit: str) -> str:
    """The translations at the end of the page, laid out as release.py lays out the release page's."""
    taken = set()
    english_ids = release.heading_ids(source, taken)
    heading = f"## {release.TRANSLATIONS_HEADING}"
    parts = [TRANSLATIONS_MARK, TRANSLATIONS_COMMENT.format(commit=commit), "", "---", "",
             release.anchor_headings(heading, release.heading_ids(heading, taken)), ""]
    for language in LANGUAGES:
        if language.code not in bodies:
            continue
        body = bodies[language.code].strip()
        body = release.anchor_headings(body, release.translated_ids(body, english_ids, language, taken))
        parts.append(f'<a id="{release.translation_id(language)}"></a>\n\n'
                     f"<details>\n<summary><b>{language.label}</b></summary>\n\n{body}\n\n</details>\n")
    return "\n".join(parts)


def layout(source: str, bodies: dict, commit: str) -> str:
    """The whole page: language line, English, translations."""
    languages = [language for language in LANGUAGES if language.code in bodies]
    if not languages:
        return source
    return with_language_line(source, languages) + "\n" + translations_section(source, bodies, commit)


def head_commit() -> str:
    try:
        result = subprocess.run(["git", "rev-parse", "--short=8", "HEAD"], cwd=REPO,
                                capture_output=True, text=True, check=True)
    except (OSError, subprocess.CalledProcessError):
        return "unknown"
    return result.stdout.strip()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Translate operator guides in docs/.")
    parser.add_argument("pages", nargs="*", type=Path, help="English pages (default: ota-using.md, airtime-reserve_using.md, PCES_about.md, load_using.md, link-stats_using.md, bridge-guard_using.md and standby_using.md in docs/pces)")
    parser.add_argument("--commit", default=None, help="the English commit to name (default: HEAD)")
    args = parser.parse_args(argv)

    if not os.environ.get("ANTHROPIC_API_KEY"):
        print("::error::ANTHROPIC_API_KEY is not set: nothing translated")
        return 1
    import anthropic

    pages = args.pages or DEFAULT_PAGES
    commit = args.commit or head_commit()
    client = anthropic.Anthropic()
    translated = 0
    for page in pages:
        english, section = split_page(page.read_text())
        source = english_source(english)
        bodies = earlier_bodies(section)
        for language in LANGUAGES:
            try:
                body = translate(client, source, language, DOC_PROMPT)
            except (anthropic.APIError, RuntimeError) as e:
                print(f"::warning::{page.name} {language.english_name}: no translation ({e}); earlier one kept")
                continue
            problems = check_doc_translation(source, body)
            if problems:
                print(f"::warning::{page.name} {language.english_name}: earlier translation kept: " + "; ".join(problems))
                continue
            bodies[language.code] = body
            print(f"{page.name} {language.english_name}: translated ({len(body)} characters)")
            translated += 1
        page.write_text(layout(source, bodies, commit))
    if translated == 0:
        print("::error::no page was translated (see the warnings above)")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
