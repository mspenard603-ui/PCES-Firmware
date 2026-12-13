#!/usr/bin/env python3
"""Translate the release notes template (release-notes.md.in) into the release page's other languages.

The English template is the only one anyone edits. The release Action runs this before release.py:
each language is translated by the Claude API from the English text of that commit, checked, and
written as release-notes.<code>.md.in into --out. release.py then puts them at the end of the release page,
after the English, each as a section that opens on a click, with a line at the top naming them.

A translation is checked before it is used: the template placeholders (${downloads} and the like),
every URL and every `code span` must come through exactly as in the English. A language that fails
the check, or an API error for one language, leaves that language out with a warning. When not one
language comes through (no credit on the API account, a revoked key...), the exit status is 1, so
the release stops before it pushes its tag or makes a draft. Without ANTHROPIC_API_KEY nothing is
translated (exit status 0; the release Action checks for the key itself).

Usage: translate_notes.py --out DIR [--source release-notes.md.in]
"""

from __future__ import annotations

import argparse
import os
import re
import sys
from collections import Counter
from dataclasses import dataclass
from pathlib import Path

HERE = Path(__file__).resolve().parent
SOURCE = HERE / "release-notes.md.in"

MODEL = "claude-opus-5-5"
MAX_TOKENS = 32000
# Server-side fallback: if the model declines a request, the API runs it again on a fallback model.
FALLBACK_BETA = "server-side-fallback-2026-07-01"


@dataclass(frozen=True)
class Language:
    code: str           # file suffix: release-notes.<code>.md.in
    name: str           # the language's own name, for the line at the top of the release page
    label: str          # the section's title on the release page, in the language itself
    english_name: str   # the language as the translator is asked for it
    style: str          # register and conventions for this language


# The order here is the order on the release page.
LANGUAGES = [
    Language("es", "Español", "Español (traducción automática)", "Spanish",
             "Neutral international Spanish, informal 'tú' for the reader."),
    Language("fr", "Français", "Français (traduction automatique)", "French",
             "Standard French with French typography (a space before : ; ? !), 'vous' for the reader."),
    Language("de", "Deutsch", "Deutsch (maschinelle Übersetzung)", "German",
             "Standard German, informal 'du' for the reader, as in open-source projects."),
    Language("ja", "日本語", "日本語（機械翻訳）", "Japanese",
             "Polite です/ます style. Keep English technical terms in Latin letters where Japanese "
             "radio and software users would (LoRa, MeshCore, OTA, CLI, SNR)."),
    Language("zh", "简体中文", "简体中文（机器翻译）", "Mandarin Chinese, written in Simplified Chinese characters",
             "Standard written Mandarin (Mainland usage), simplified characters, '你' for the reader, "
             "full-width Chinese punctuation in Chinese sentences. Keep English technical terms in Latin "
             "letters where Chinese radio and software users would (LoRa, MeshCore, OTA, CLI, SNR)."),
]

SYSTEM_PROMPT = """\
You translate the release notes of an open-source firmware project from English into {language}.
The firmware runs on LoRa mesh repeaters (MeshCore); its readers are radio and mesh operators who
install firmware on their own boards, so the wording of install and update steps must stay exact.

Output only the translated document, nothing before or after it.

Keep exactly as they are, character for character:
- the Markdown structure: headings, lists and their numbering, tables, bold and italics, line breaks;
- every template placeholder, such as ${{downloads}} or $tag (the release tool fills them in later);
- every URL, and every `code span` (commands such as `ota install`, file names, version tags);
- product and board names (MeshCore, PCES, Heltec V3, SenseCAP Solar, Station G3, Wadamesh, Commsol...)
  and the terms LoRa, LoRa-OTA, OTA, .mota, flood, advert, CLI.
Translate the link texts, table header cells and everything else. Don't add, drop or explain anything.

Style: {style}"""

PLACEHOLDER = re.compile(r"\$(?:\{[A-Za-z_][A-Za-z0-9_]*\}|[A-Za-z_][A-Za-z0-9_]*)")
URL = re.compile(r"https?://[^\s)>\]]+")
CODE_SPAN = re.compile(r"`[^`\n]+`")


def check_translation(source: str, translated: str) -> list[str]:
    """What a translation lost or changed of the parts that must stay as they are (empty: none)."""
    problems = []
    for what, pattern in (("placeholder", PLACEHOLDER), ("URL", URL), ("code span", CODE_SPAN)):
        expected = Counter(pattern.findall(source))
        found = Counter(pattern.findall(translated))
        missing = expected - found
        extra = found - expected
        for item in sorted(missing):
            problems.append(f"{what} {item} missing")
        for item in sorted(extra):
            problems.append(f"{what} {item} not in the English")
    return problems


def translate(client, source: str, language: Language, prompt: str = SYSTEM_PROMPT) -> str:
    """One language, from the Claude API. Raises RuntimeError when no usable answer comes back.
    prompt: the system prompt, with {language} and {style} to fill in (the release notes' by default)."""
    system = prompt.format(language=language.english_name, style=language.style)
    with client.beta.messages.stream(
        model=MODEL,
        max_tokens=MAX_TOKENS,
        system=system,
        messages=[{"role": "user", "content": source}],
        betas=[FALLBACK_BETA],
        fallbacks="default",
    ) as stream:
        message = stream.get_final_message()
    if message.stop_reason == "refusal":
        raise RuntimeError("the model declined the request")
    if message.stop_reason == "max_tokens":
        raise RuntimeError(f"the answer was cut off at {MAX_TOKENS} tokens")
    parts = []
    for block in message.content:
        if block.type == "text":
            parts.append(block.text)
    text = "".join(parts).strip()
    if not text:
        raise RuntimeError("the answer had no text")
    return text + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Translate the release notes template.")
    parser.add_argument("--out", type=Path, required=True, help="where release-notes.<code>.md.in go")
    parser.add_argument("--source", type=Path, default=SOURCE, help="the English template")
    args = parser.parse_args(argv)

    if not os.environ.get("ANTHROPIC_API_KEY"):
        print("::warning::ANTHROPIC_API_KEY is not set: the release notes stay English only")
        return 0
    import anthropic

    source = args.source.read_text()
    args.out.mkdir(parents=True, exist_ok=True)
    client = anthropic.Anthropic()
    translated = 0
    for language in LANGUAGES:
        try:
            text = translate(client, source, language)
        except (anthropic.APIError, RuntimeError) as e:
            print(f"::warning::{language.english_name}: no translation ({e}); left out")
            continue
        problems = check_translation(source, text)
        if problems:
            print(f"::warning::{language.english_name}: translation left out: " + "; ".join(problems))
            continue
        (args.out / f"release-notes.{language.code}.md.in").write_text(text)
        print(f"{language.english_name}: translated ({len(text)} characters)")
        translated += 1
    if translated == 0:
        print("::error::no language was translated (see the warnings above); the release stops here")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
