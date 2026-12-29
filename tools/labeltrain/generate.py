"""Lets a language model write made-up mails to train and test the label model.

Usage: python generate.py <address of llama-server> <train|test|final> <number per language and label> <output.jsonl> [seed] [languages left out]
Goes on where an interrupted run stopped. Real mails are never used.
"""
import concurrent.futures
import json
import pathlib
import random
import re
import sys
import urllib.request

import scenarios

LANGUAGES = {
    "bg": "Bulgarian", "cs": "Czech", "da": "Danish", "de": "German", "el": "Greek", "en": "English", "es": "Spanish", "et": "Estonian",
    "fi": "Finnish", "fr": "French", "ga": "Irish", "hr": "Croatian", "hu": "Hungarian", "it": "Italian", "lt": "Lithuanian", "lv": "Latvian",
    "mt": "Maltese", "nl": "Dutch", "pl": "Polish", "pt": "Portuguese (Portugal)", "ro": "Romanian", "sk": "Slovak", "sl": "Slovenian", "sv": "Swedish"}
LENGTHS = [("one or two short sentences", 2), ("three to five sentences", 4), ("about 100 words in several paragraphs", 4), ("about 200 words", 0.5)]
PERSONAL = ["casual", "friendly", "polite", "short and dry", "in a hurry, with small typing mistakes", "formal"]
COMPANY = ["plain", "friendly and modern", "formal", "with a heading, short blocks and web addresses in between", "with contact details at the end"]
SPAM = ["badly translated", "very professional, like a real company", "urgent, with capital letters", "friendly and personal", "like a normal notice of a company",
        "polite business letter"]
FOOTER = {
    "newsletter": "End with a footer that says why the reader gets it and how to unsubscribe.",
    "receipt": "Name numbers, articles and amounts.",
    "archive": "It was written by a program, nobody expects an answer.",
    "spam": "The tricks must be visible only from what is written, never call it spam or a fake.",
    "message": "It must not ask anything and must not need an answer.",
    "reply": "It must be clear that the writer waits for an answer."}
# How often a mail of a label comes from a known sender, through a mailing list, and from a program. No sign is
# certain, so the model has to read the text
HEADERS = {"reply": (0.6, 0.03, 0.01), "message": (0.55, 0.15, 0.05), "archive": (0.05, 0.3, 0.6), "newsletter": (0.06, 0.85, 0.15),
           "receipt": (0.08, 0.15, 0.55), "spam": (0.02, 0.3, 0.1)}


def ask(server, prompt, seed):
    """Returns the answer of the language model."""
    body = {"messages": [{"role": "user", "content": prompt}], "temperature": 0.95, "top_p": 0.95, "seed": seed, "max_tokens": 700,
            "chat_template_kwargs": {"enable_thinking": False}}
    request = urllib.request.Request(server + "/v1/chat/completions", json.dumps(body).encode(), {"Content-Type": "application/json"})

    with urllib.request.urlopen(request, timeout=600) as answer:
        choice = json.load(answer)["choices"][0]

    return choice["message"]["content"] if choice["finish_reason"] == "stop" else ""


def make(server, kind, language, label, number, seed):
    """Returns one mail, or None when the language model did not keep to the form."""
    rng = random.Random(f"{seed}/{kind}/{language}/{label}/{number}")
    situations = getattr(scenarios, kind.upper())[label].split("\n")

    # Every situation is used about equally often; the training has more of them than mails of one language
    if kind == "train":
        situation = rng.choice(situations)
    elif kind == "test":
        situation = situations[(number + rng.randrange(3) * 7) % len(situations)]
    else:
        situation = situations[(list(LANGUAGES).index(language) * 3 + number) % len(situations)]

    length = rng.choices([entry[0] for entry in LENGTHS], [entry[1] for entry in LENGTHS])[0]
    style = rng.choice(SPAM if label == "spam" else PERSONAL if label in ("reply", "message") else COMPANY)
    known, bulk, automatic = (rng.random() < chance for chance in HEADERS[label])
    name = LANGUAGES[language]
    prompt = (f"Write one realistic e-mail in {name}. Situation: {situation}.\nLength: {length}. Style: {style}. {FOOTER[label]}\n"
              f"Invent believable {name} names, companies, places, dates and details; no placeholders in brackets. Letter of inspiration: "
              f"{rng.choice('ABCDEFGHIJKLMNOPRSTUVZ')}.\nEverything the reader sees is in {name}. Answer in exactly this form and nothing else:\n"
              "FROM: sender name <address>\nSUBJECT: subject\nTEXT:\nthe mail")
    answer = ask(server, prompt, rng.randrange(1 << 30)).replace("**", "")
    found = re.match(r"\s*FROM:\s*(.*?)\s*<([^<>\s]+@[^<>\s]+)>\s*\n+\s*SUBJECT:\s*(.+?)\s*\n+\s*TEXT:\s*(.+)", answer, re.S)

    if not found or len(found[4]) < 20 or "\n" in found[3] or re.search(r"\[[^\]]{3,40}\]", found[4]):
        return None

    return {"id": f"{language}/{label}/{number}", "lang": language, "label": label, "situation": situation, "name": found[1].strip('" '),
            "email": found[2], "subject": found[3], "text": found[4].strip(), "known": known, "bulk": bulk, "automatic": automatic}


def main():
    server, kind, count, output = sys.argv[1], sys.argv[2], int(sys.argv[3]), pathlib.Path(sys.argv[4])
    seed = sys.argv[5] if len(sys.argv) > 5 else "1"
    left_out = sys.argv[6].split(",") if len(sys.argv) > 6 else []
    done = {json.loads(line)["id"] for line in output.open(encoding="utf-8")} if output.exists() else set()
    work = [(language, label, number) for number in range(count) for language in LANGUAGES if language not in left_out for label in scenarios.LABELS
            if f"{language}/{label}/{number}" not in done]
    failed = 0

    with output.open("a", encoding="utf-8", newline="\n") as file, concurrent.futures.ThreadPoolExecutor(16) as pool:
        for mail in pool.map(lambda job: make(server, kind, *job, seed), work):
            if mail:
                file.write(json.dumps(mail, ensure_ascii=False) + "\n")
                file.flush()
            else:
                failed += 1

    print(f"{len(work) - failed} mails, {failed} not usable")


if __name__ == "__main__":
    main()
