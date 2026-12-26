"""Checks the translations in i18n and resources/help against the English originals.

Usage: python tools/i18ncheck.py
Ends with exit code 1 when something is missing or different.
"""
import pathlib
import re
import sys
import xml.etree.ElementTree as ET

ROOT = pathlib.Path(__file__).resolve().parent.parent
# Number of plural forms Qt expects for a language
FORMS = {"hu": 1, "cs": 3, "sk": 3, "pl": 3, "hr": 3, "lt": 3, "lv": 3, "ga": 3, "ro": 3, "sl": 4, "mt": 4}
PLACEHOLDER = re.compile(r"%n|%\d")
# Everything in the help text that is not text: elements with their attributes and colour names
MARKUP = re.compile(r"<[^>]+>|\{\{\w+\}\}")

problems = []


def languages():
    """Returns the language codes of CMakeLists.txt, English excluded."""
    text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")

    return re.search(r"set\(BREEZE_LANGUAGES ([^)]+)\)", text).group(1).split()


def table_languages():
    """Returns the language codes in the table of src/Translator.cpp."""
    text = (ROOT / "src/Translator.cpp").read_text(encoding="utf-8")

    return re.findall(r'\{\s*"([a-z]{2})"\s*,', text)


def check_texts(code):
    """Checks one .ts file and returns its source texts."""
    sources = set()

    for context in ET.parse(ROOT / f"i18n/breezemail_{code}.ts").getroot().iter("context"):
        for message in context.iter("message"):
            translation = message.find("translation")

            if translation.get("type") in ("obsolete", "vanished"):
                continue

            source = message.findtext("source")
            plural = message.get("numerus") == "yes"
            sources.add((context.findtext("name"), source))
            forms = [form.text or "" for form in translation.iter("numerusform")] if plural else [translation.text or ""]

            if translation.get("type") == "unfinished" or not all(forms):
                problems.append(f"{code}: not translated: {source!r}")
                continue

            if plural and len(forms) != FORMS.get(code, 2):
                problems.append(f"{code}: {len(forms)} plural forms: {source!r}")

            for form in forms:
                if sorted(PLACEHOLDER.findall(form)) != sorted(PLACEHOLDER.findall(source)):
                    problems.append(f"{code}: placeholders differ: {source!r} -> {form!r}")

    return sources


def check_help(code, original):
    """Compares the structure of one help text with the English one."""
    text = (ROOT / f"resources/help/help_{code}.html").read_text(encoding="utf-8")

    for number, (wanted, found) in enumerate(zip(MARKUP.findall(original), MARKUP.findall(text)), 1):
        # The language of the page is the only difference
        if wanted != found and not found.startswith("<html"):
            problems.append(f"{code}: help differs at element {number}: {wanted} -> {found}")
            break

    if len(MARKUP.findall(original)) != len(MARKUP.findall(text)):
        problems.append(f"{code}: help has {len(MARKUP.findall(text))} elements instead of {len(MARKUP.findall(original))}")


def main():
    codes = languages()

    if sorted(codes + ["en"]) != sorted(table_languages()):
        problems.append("the languages of CMakeLists.txt and src/Translator.cpp differ")

    original = (ROOT / "resources/help/help.html").read_text(encoding="utf-8")
    check_texts("en")
    reference = None

    for code in codes:
        sources = check_texts(code)
        reference = reference or sources

        for context, source in sorted(reference ^ sources):
            problems.append(f"{code}: differs from {codes[0]}: {context}: {source!r}")

        check_help(code, original)

    print("\n".join(problems) if problems else f"{len(codes)} languages, {len(reference)} texts and the help are complete.")

    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
