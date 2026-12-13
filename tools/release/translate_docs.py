#!/usr/bin/env python3
"""Translate operator guides in docs/ into the release page's languages.

The English page is the only one anyone edits. For each page given (docs/pces/ota-using.md by
default) and each language in translate_notes.LANGUAGES, this writes <page>.<code>.md next to it, so
its relative links and images work unchanged, and keeps a line at the top of the English page that
links to them. Each translation opens with a line linking back to the English and a comment naming
the English commit it was made from.

The translator and its checks are the release notes' (translate_notes.py), plus one for docs:
every fenced code block (command output, examples) must come through exactly as in the English. A
language that fails the check, or an API error for one language, keeps its earlier file, with a
warning. When not one language comes through, the exit status is 1. Without ANTHROPIC_API_KEY
nothing is translated (exit status 1: run by hand, a silent no-op would look like success).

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
from translate_notes import LANGUAGES, Language, check_translation, translate  # noqa: E402

REPO = HERE.parent.parent
DEFAULT_PAGES = [REPO / "docs" / "pces" / "ota-using.md"]

# The English page's language line starts with this, so a later run finds and replaces it.
LANGUAGE_LINE_MARK = "🌐"
# A translation's first line is the way back to the English; the comment after it names the source.
SOURCE_COMMENT = "<!-- Machine translation of {page} at {commit}, made by tools/release/translate_docs.py. Edit the English page, not this one. -->"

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


def translation_path(page: Path, language: Language) -> Path:
    return page.with_name(f"{page.stem}.{language.code}{page.suffix}")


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


def language_line(page: Path) -> str:
    """The line at the top of the English page that links to every translation."""
    links = []
    for language in LANGUAGES:
        links.append(f"[{language.name}]({translation_path(page, language).name})")
    return f"{LANGUAGE_LINE_MARK} " + " · ".join(links) + " (machine translations)"


def with_language_line(english: str, page: Path) -> str:
    """The English page with its language line right under the first heading (replaced if there)."""
    lines = english.split("\n")
    lines = [line for line in lines if not line.startswith(LANGUAGE_LINE_MARK + " ")]
    heading = 0
    while heading < len(lines) and not lines[heading].startswith("# "):
        heading += 1
    if heading == len(lines):
        heading = -1
    # The heading, a blank line, the language line, and the rest without the blank lines that
    # followed the heading (one is put back after the language line).
    rest = lines[heading + 1:]
    while rest and rest[0].strip() == "":
        rest.pop(0)
    head = lines[:heading + 1]
    return "\n".join(head + ([""] if head else []) + [language_line(page), ""] + rest)


def without_language_line(english: str) -> str:
    """What is translated: the English page less its language line."""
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
    return "\n".join(kept)


def assemble(page: Path, language: Language, body: str, commit: str) -> str:
    """A translation's file: the line back to the English, the source comment, the translation."""
    back = f"🌐 [English]({page.name}) · **{language.label}**"
    comment = SOURCE_COMMENT.format(page=page.name, commit=commit)
    return f"{back}\n{comment}\n\n{body.strip()}\n"


def head_commit() -> str:
    try:
        result = subprocess.run(["git", "rev-parse", "--short=8", "HEAD"], cwd=REPO,
                                capture_output=True, text=True, check=True)
    except (OSError, subprocess.CalledProcessError):
        return "unknown"
    return result.stdout.strip()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Translate operator guides in docs/.")
    parser.add_argument("pages", nargs="*", type=Path, help="English pages (default: docs/pces/ota-using.md)")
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
        english = page.read_text()
        source = without_language_line(english)
        for language in LANGUAGES:
            try:
                body = translate(client, source, language, DOC_PROMPT)
            except (anthropic.APIError, RuntimeError) as e:
                print(f"::warning::{page.name} {language.english_name}: no translation ({e}); earlier file kept")
                continue
            problems = check_doc_translation(source, body)
            if problems:
                print(f"::warning::{page.name} {language.english_name}: translation left out: " + "; ".join(problems))
                continue
            translation_path(page, language).write_text(assemble(page, language, body, commit))
            print(f"{page.name} {language.english_name}: translated ({len(body)} characters)")
            translated += 1
        page.write_text(with_language_line(english, page))
    if translated == 0:
        print("::error::no page was translated (see the warnings above)")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
