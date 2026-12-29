"""Reads mails for training and describes them exactly like LabelPrompt::describe in src/LabelPrompt.cpp."""
import json
import pathlib
import random
import re
import unicodedata

from scenarios import LABELS

FOLDER = pathlib.Path(__file__).resolve().parent
# The limits of src/LabelPrompt.cpp
MAX_TEXT, MAX_LINE = 2000, 200


def line(text):
    return " ".join(text.split())[:MAX_LINE]


def describe(mail):
    """Returns what the model reads about a mail."""
    text = re.sub(r"^>.*\n?", "", mail["text"], flags=re.M)
    text = re.sub(r"\s*\n\s*\n\s*", "\n", text).strip()[:MAX_TEXT]
    yes = lambda key: "yes" if mail[key] else "no"

    return (f"From: {line(mail['name'])} <{line(mail['email'])}>\nSender is in the address book: {yes('known')}\nSent to a mailing list: {yes('bulk')}\n"
            f"Sent automatically: {yes('automatic')}\nSubject: {line(mail['subject'])}\n\n{text}")


def read(path):
    """Returns the mails of a .jsonl or .json file."""
    text = pathlib.Path(path).read_text(encoding="utf-8")

    return json.loads(text) if str(path).endswith(".json") else [json.loads(row) for row in text.splitlines()]


def written():
    """Returns the mails of written.txt. The signs from the headers are chosen like in generate.py."""
    from generate import HEADERS

    rng = random.Random(7)
    result, language = [], ""

    for row in (FOLDER / "written.txt").read_text(encoding="utf-8").splitlines():
        if row.startswith("== "):
            language = row[3:]
        elif row and not row.startswith("#"):
            label, name, email, subject, text = row.split("|")

            plain = unicodedata.normalize("NFKD", name).encode("ascii", "ignore").decode().lower()
            plain = re.sub(r"[^a-z0-9]+", ".", plain).strip(".") or "mail"

            if email == "-":
                email = plain + "@" + rng.choice(["posta.example", "mail.example", "gmail.com", "outlook.com"])
            elif email == "+":
                email = rng.choice(["info", "noreply", "mail", "contact", "office", "service"]) + "@" + plain.replace(".", "-") + ".example"

            known, bulk, automatic = (rng.random() < chance for chance in HEADERS[label])
            result.append({"lang": language, "label": label, "name": name, "email": email, "subject": subject,
                           "text": text.replace(" / ", "\n"), "known": known, "bulk": bulk, "automatic": automatic})

    return result


# Ends of mails that say nothing about their label
ENDS = ["Sent from my phone", "--\n{name}\nTel. 01 555 {number}", "{name}\n{number} Station Road\nwww.{domain}", "www.{domain}", "{name} | {email} | 0800 {number}",
        "This e-mail may contain confidential information. If you are not the intended recipient, please delete it.",
        "Please consider the environment before printing this e-mail.", "© 2026 {name}", "[image: {name}]"]


def groups(mails):
    """Returns the mails by language and label, for vary."""
    result = {}

    for mail in mails:
        result.setdefault((mail["lang"], mail["label"]), []).append(mail["text"])

    return result


def vary(mail, rng, others):
    """Returns a changed copy of a training mail, so the model does not rely on one single sign."""
    mail = dict(mail)
    text = mail["text"]

    # Longer mails: two of the same kind, or news before or after a question, which stays a question
    if rng.random() < 0.35:
        label = "message" if mail["label"] == "reply" and rng.random() < 0.7 else mail["label"]
        both = [text, rng.choice(others[mail["lang"], label])]
        rng.shuffle(both)
        text = "\n".join(both)

    # Signs of the headers are sometimes wrong
    for key in ("known", "bulk", "automatic"):
        if rng.random() < 0.12:
            mail[key] = not mail[key]

    if rng.random() < 0.10:
        mail["subject"] = ""

    if rng.random() < 0.10:
        mail["name"] = ""

    # The address of the made-up sender gives away too much
    if rng.random() < 0.7:
        domain = mail["email"].split("@")[-1]
        mail["email"] = rng.choice(["info", "mail", "office", "news", "contact", "service", "m.k"]) + "@" + rng.choice(
            [domain, "example.com", "mail-service.example", "gmail.com", "company.example"])

    parts = re.split(r"(?<=[.!?…])\s+|\n+", text)

    if len(parts) > 4 and rng.random() < 0.3:
        drop = rng.randrange(1, len(parts))
        parts.pop(drop)
        text = "\n".join(parts)

    if rng.random() < 0.08:
        text = text.lower()

    if rng.random() < 0.3:
        text += "\n" + rng.choice(ENDS).format(name=mail["name"] or "M. K.", email=mail["email"], domain=mail["email"].split("@")[-1], number=rng.randrange(100, 9999))

    mail["text"] = text

    return mail


def targets(mails):
    return [LABELS.index(mail["label"]) for mail in mails]
