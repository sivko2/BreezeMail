"""Trains the label model and calibrates its probabilities.

Usage: python train.py <start model from prepare.py> <development mails.jsonl> <final mails.jsonl> <output folder> [epochs] [more training mails.jsonl]

The training mails are those of written.txt. The other ones come from a language model. The development
mails show what the training lacks: their mistakes are printed. The final mails, from situations of
their own, set the temperature and measure; nobody should read their mistakes to improve the training.
To measure fairly, every half of them (by situation) is judged with the temperature of the other half.
tools/aitest/mails.json only measures. The temperature is built into the last layer, so a softmax over
the answers of the finished model gives calibrated probabilities.
"""
import json
import math
import os
import pathlib
import random
import shutil
import sys

# Transformers must not fetch anything, above all no code ("kernels"), from the internet
os.environ.update(HF_HUB_OFFLINE="1", USE_HUB_KERNELS="NO")

import numpy
import torch
from safetensors.torch import save_file
from sentencepiece import SentencePieceProcessor
from transformers import XLMRobertaConfig, XLMRobertaForSequenceClassification

import mails
from scenarios import LABELS

# Longest description of a mail in tokens, like MAX_TOKENS in src/LabelModel.cpp
MAX_TOKENS = 256
BATCH = 32
RATE, HEAD_RATE = 5e-5, 5e-4
DEVICE = "cuda" if torch.cuda.is_available() else "cpu"


class Tokens:
    """Turns descriptions of mails into tokens."""

    def __init__(self, folder):
        self.words = SentencePieceProcessor(model_file=str(pathlib.Path(folder) / "sentencepiece.bpe.model"))

    def __call__(self, mail):
        found = self.words.encode(mails.describe(mail))

        # The model has <s>, <pad>, </s> and <unk> in front of the words
        return [0] + [index + 1 if index else 3 for index in found[:MAX_TOKENS - 2]] + [2]


def batches(rows):
    """Returns the tokens as a rectangle, and which of them count."""
    longest = max(map(len, rows))
    ids = torch.tensor([row + [1] * (longest - len(row)) for row in rows])

    return ids.to(DEVICE), (ids != 1).long().to(DEVICE)


def answers(model, tokens, chosen):
    """Returns the answers (logits) of the model for mails."""
    model.eval()
    result = []

    with torch.no_grad():
        for start in range(0, len(chosen), 64):
            ids, mask = batches([tokens(mail) for mail in chosen[start:start + 64]])
            result.append(model(input_ids=ids, attention_mask=mask).logits.float().cpu())

    return torch.cat(result)


def measure(name, logits, expected):
    """Prints how often the model is right, and how honest its probabilities are."""
    chances = logits.softmax(-1).numpy()
    expected = numpy.array(expected)
    sure, given = chances.max(-1), chances.argmax(-1)
    right = given == expected
    error = 0.0

    # Expected calibration error with ten groups of the same size
    for group in numpy.array_split(numpy.argsort(sure), 10):
        error += len(group) / len(sure) * abs(sure[group].mean() - right[group].mean())

    loss = -numpy.log(numpy.maximum(chances[numpy.arange(len(expected)), expected], 1e-9)).mean()
    print(f"{name}: right {right.mean():.1%} of {len(expected)}, mean sureness {sure.mean():.1%}, calibration error {error:.3f}, log loss {loss:.3f}")

    return right


def temperature(logits, expected):
    """Returns the divisor of the answers with the smallest log loss."""
    target = torch.tensor(expected)
    scale = torch.zeros(1, requires_grad=True)
    optimizer = torch.optim.LBFGS([scale], lr=0.1, max_iter=100)

    def step():
        optimizer.zero_grad()
        loss = torch.nn.functional.cross_entropy(logits / scale.exp(), target)
        loss.backward()

        return loss

    optimizer.step(step)

    return scale.exp().item()


def main():
    start, output = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[4])
    epochs = int(sys.argv[5]) if len(sys.argv) > 5 else 14
    rng = random.Random(1)
    torch.manual_seed(1)
    training = mails.written() + (mails.read(sys.argv[6]) if len(sys.argv) > 6 else [])
    development, test = mails.read(sys.argv[2]), mails.read(sys.argv[3])
    first = set()

    # Both halves have the same number of situations of every label
    for label in LABELS:
        situations = sorted({mail["situation"] for mail in test if mail["label"] == label})
        rng.shuffle(situations)
        first |= set(situations[::2])

    halves = [mail for mail in test if mail["situation"] in first], [mail for mail in test if mail["situation"] not in first]
    test = halves[0] + halves[1]
    old = mails.read(mails.FOLDER.parent / "aitest" / "mails.json")
    print(f"{len(training)} mails to train, {len(development)} to develop, {len(halves[0])} + {len(halves[1])} and {len(old)} to test, on {DEVICE}")

    config = XLMRobertaConfig.from_pretrained(start, num_labels=len(LABELS), id2label=dict(enumerate(LABELS)),
                                              label2id={label: index for index, label in enumerate(LABELS)}, classifier_dropout=0.2)
    model = XLMRobertaForSequenceClassification.from_pretrained(start, config=config, dtype=torch.float32).to(DEVICE)
    # The words stay as they are: training sees only few of them
    model.roberta.embeddings.word_embeddings.weight.requires_grad = False
    tokens = Tokens(start)
    others = mails.groups(training)
    head = [value for name, value in model.named_parameters() if name.startswith("classifier")]
    body = [value for name, value in model.named_parameters() if not name.startswith("classifier") and value.requires_grad]
    optimizer = torch.optim.AdamW([{"params": body, "lr": RATE}, {"params": head, "lr": HEAD_RATE}], weight_decay=0.01)
    steps = epochs * math.ceil(len(training) / BATCH)
    schedule = torch.optim.lr_scheduler.LambdaLR(optimizer, lambda step: min(1, (step + 1) / (0.1 * steps)) * max(0.02, 1 - step / steps))

    # Mean of the weights of the second half: steadier than those of the last step
    mean = {}
    taken = 0

    for epoch in range(epochs):
        model.train()
        order = [mails.vary(mail, rng, others) for mail in training]
        rng.shuffle(order)
        total = 0.0

        for begin in range(0, len(order), BATCH):
            part = order[begin:begin + BATCH]
            ids, mask = batches([tokens(mail) for mail in part])

            with torch.autocast(DEVICE, torch.float16 if DEVICE == "cuda" else torch.bfloat16, enabled=DEVICE == "cuda"):
                logits = model(input_ids=ids, attention_mask=mask).logits

            loss = torch.nn.functional.cross_entropy(logits.float(), torch.tensor(mails.targets(part)).to(DEVICE), label_smoothing=0.05)
            optimizer.zero_grad()
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            optimizer.step()
            schedule.step()
            total += loss.item() * len(part)

        print(f"epoch {epoch + 1}: loss {total / len(order):.3f}", flush=True)
        measure("  development", answers(model, tokens, development), mails.targets(development))

        if epoch >= epochs // 2:
            taken += 1

            for name, value in model.state_dict().items():
                if value.is_floating_point():
                    mean[name] = value.clone() if name not in mean else mean[name] + (value - mean[name]) / taken

    model.load_state_dict(mean, strict=False)

    logits = answers(model, tokens, test)
    middle = len(halves[0])
    expected = mails.targets(test)
    measure("test before calibration", logits, expected)
    measure("aitest before calibration", answers(model, tokens, old), mails.targets(old))
    divisors = temperature(logits[middle:], expected[middle:]), temperature(logits[:middle], expected[:middle])
    right = measure("test", torch.cat([logits[:middle] / divisors[0], logits[middle:] / divisors[1]]), expected)
    divisor = temperature(logits, expected)
    print(f"temperature {divisor:.3f}, of the halves {divisors[1]:.3f} and {divisors[0]:.3f}")

    for mail, row in zip(development, (answers(model, tokens, development) / divisor).softmax(-1)):
        if LABELS[row.argmax()] != mail["label"]:
            print("  to improve:", mail["lang"], mail["label"], "->", LABELS[row.argmax()], f"({row.max():.2f})", mail["situation"])

    with torch.no_grad():
        model.classifier.out_proj.weight /= divisor
        model.classifier.out_proj.bias /= divisor

    given = logits.argmax(-1).tolist()
    logits = answers(model, tokens, old)
    measure("aitest", logits, mails.targets(old))
    languages = {}

    for mail, good in zip(test, right):
        languages.setdefault(mail["lang"], []).append(bool(good))

    print("test by language:", " ".join(f"{name} {sum(good)}/{len(good)}" for name, good in sorted(languages.items())))
    print("rows expected, columns given:", *LABELS)

    for index, label in enumerate(LABELS):
        print(f"{label:11}", *(f"{sum(1 for mail, got in zip(test, given) if mail['label'] == label and got == column):4}" for column in range(len(LABELS))))

    output.mkdir(parents=True, exist_ok=True)
    save_file({name: value.contiguous().clone().cpu() for name, value in model.state_dict().items() if "position_ids" not in name},
              str(output / "model.safetensors"), {"format": "pt"})
    config.save_pretrained(output)
    # Some versions of Transformers leave the class out
    text = json.loads((output / "config.json").read_text(encoding="utf-8"))
    text.update(architectures=["XLMRobertaForSequenceClassification"], id2label=dict(enumerate(LABELS)))
    (output / "config.json").write_text(json.dumps(text, indent=1), encoding="utf-8")

    for name in ("sentencepiece.bpe.model", "tokenizer_config.json"):
        shutil.copy(start / name, output / name)


if __name__ == "__main__":
    main()
