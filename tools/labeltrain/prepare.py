"""Makes the small start model: multilingual-e5-small (MIT license) without the tokens of scripts that no
official language of the European Union uses. This halves the file and changes nothing for these languages.

Usage: python prepare.py <folder of multilingual-e5-small> <output folder>
"""
import json
import pathlib
import sys
import unicodedata

import torch
from safetensors.torch import load_file, save_file
from sentencepiece import sentencepiece_model_pb2

SCRIPTS = ("LATIN", "GREEK", "CYRILLIC")
# Letters beyond ASCII of the official languages. Tokens with other letters belong to other languages
LETTERS = set("áàâäãåăąāæçćčċďđéèêëěęēėðğģġħíìîïīįiıķĺľłļñńňņóòôöõőøōœŕřßśšşșťţțþúùûüůűūųýÿźžż"
              "αβγδεζηθικλμνξοπρστυφχψωςάέήίόύώϊϋΐΰ" "абвгдежзийклмнопрстуфхцчшщъьюя")


def keep(piece):
    """Tells whether a token can appear in a mail in one of the languages."""
    for sign in piece.replace("\u2581", "").lower():
        if sign.isalpha() and ord(sign) > 127:
            if not unicodedata.name(sign, "").startswith(SCRIPTS) or sign not in LETTERS:
                return False

    return True


def main():
    source, target = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    target.mkdir(parents=True, exist_ok=True)
    pieces = sentencepiece_model_pb2.ModelProto()
    pieces.ParseFromString((source / "sentencepiece.bpe.model").read_bytes())
    normal = sentencepiece_model_pb2.ModelProto.SentencePiece.NORMAL
    kept = [index for index, piece in enumerate(pieces.pieces) if piece.type != normal or keep(piece.piece)]
    # Transformers counts: <s>, <pad>, </s>, <unk>, then the tokens from the fourth one on, <mask> at the end
    old = load_file(str(source / "model.safetensors"))
    words = old["embeddings.word_embeddings.weight"]
    rows = [0, 1, 2, 3] + [index + 1 for index in kept if index >= 3] + [250001]
    chosen = [pieces.pieces[index] for index in kept]
    del pieces.pieces[:]
    pieces.pieces.extend(chosen)
    (target / "sentencepiece.bpe.model").write_bytes(pieces.SerializeToString())

    new = {"roberta." + name: value.contiguous().clone() for name, value in old.items()
           if not name.startswith("pooler") and "position_ids" not in name}
    new["roberta.embeddings.word_embeddings.weight"] = words[rows].clone()
    places = old["embeddings.position_embeddings.weight"]
    # RoBERTa starts to count positions at 2
    new["roberta.embeddings.position_embeddings.weight"] = torch.cat([torch.zeros(2, places.shape[1]), places])
    new["roberta.embeddings.token_type_embeddings.weight"] = old["embeddings.token_type_embeddings.weight"][:1].clone()
    save_file(new, str(target / "model.safetensors"), {"format": "pt"})
    config = json.loads((source / "config.json").read_text(encoding="utf-8"))
    config = {key: config[key] for key in ("attention_probs_dropout_prob", "hidden_act", "hidden_dropout_prob", "hidden_size", "initializer_range",
                                           "intermediate_size", "layer_norm_eps", "num_attention_heads", "num_hidden_layers")}
    config.update(model_type="xlm-roberta", architectures=["XLMRobertaForSequenceClassification"], vocab_size=len(rows), max_position_embeddings=514,
                  type_vocab_size=1, bos_token_id=0, pad_token_id=1, eos_token_id=2, tokenizer_class="XLMRobertaTokenizer")
    (target / "config.json").write_text(json.dumps(config, indent=1), encoding="utf-8")
    (target / "tokenizer_config.json").write_text(json.dumps(
        {"tokenizer_class": "XLMRobertaTokenizer", "bos_token": "<s>", "eos_token": "</s>", "sep_token": "</s>", "cls_token": "<s>",
         "unk_token": "<unk>", "pad_token": "<pad>", "mask_token": "<mask>", "model_max_length": 512}), encoding="utf-8")
    print(f"{len(rows)} of {words.shape[0]} tokens kept")


if __name__ == "__main__":
    main()
