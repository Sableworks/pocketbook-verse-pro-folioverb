#!/usr/bin/env python3
"""Filter Beside Reader gloss data and pack device lexicons for study."""

from __future__ import annotations

import json
import re
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC_CANDIDATES = [
    ROOT.parent / "beside-reader" / "data",
    Path("/Users/mateusz/Desktop/Cursor/beside-reader/data"),
]
SRC = next((path for path in SRC_CANDIDATES if path.exists()), SRC_CANDIDATES[0])
OUT = ROOT / "data"

DE_EXTRA = {
    "nach Hause": "do domu",
    "zu Hause": "w domu, w domu",
    "Bescheid sagen": "dać znać, powiadomić",
    "Bescheid wissen": "być zorientowanym, wiedzieć",
    "im Stich lassen": "zostawić na lodzie",
    "auf dem Holzweg": "w błędzie, na fałszywym tropie",
    "ins Gras beißen": "kopnąć w kalendarz",
    "keine Ahnung": "nie mam pojęcia",
    "zum Beispiel": "na przykład",
    "auf jeden Fall": "w każdym razie, na pewno",
    "im Moment": "w tej chwili",
    "vor allem": "przede wszystkim",
    "unter anderem": "między innymi",
    "in der Regel": "z reguły",
    "mit anderen Worten": "innymi słowy",
    "im Großen und Ganzen": "ogólnie rzecz biorąc",
    "Angst haben": "bać się",
    "Recht haben": "mieć rację",
    "Lust haben": "mieć ochotę",
    "Zeit haben": "mieć czas",
    "Hunger haben": "być głodnym",
    "Rad fahren": "jeździć na rowerze",
    "Staub saugen": "odkurzać",
    "sich freuen auf": "cieszyć się na",
    "warten auf": "czekać na",
    "denken an": "myśleć o",
    "achten auf": "uważać na, zwracać uwagę na",
    "abhängen von": "zależeć od",
    "bestehen aus": "składać się z",
    "gehören zu": "należeć do",
    "sprechen über": "mówić o",
    "bitten um": "prosić o",
    "sich kümmern um": "zajmować się, troszczyć się o",
    "in Frage kommen": "wchodzić w grę",
    "zur Verfügung stehen": "być do dyspozycji",
    "in Ordnung": "w porządku",
    "keine Ursache": "nie ma za co",
    "Daumen drücken": "trzymać kciuki",
    "Schwein haben": "mieć szczęście",
    "die Nase voll haben": "mieć czegoś dość",
    "Bescheid geben": "dać znać",
    "Gute Nacht": "dobranoc",
    "Guten Morgen": "dzień dobry",
    "Guten Abend": "dobry wieczór",
    "auf Wiedersehen": "do widzenia",
    "Es tut mir leid": "przykro mi",
    "nach und nach": "stopniowo",
    "ab und zu": "od czasu do czasu",
    "hin und her": "tam i z powrotem",
    "mehr oder weniger": "mniej więcej",
    "früher oder später": "prędzej czy później",
    "Kopf stehen": "stanąć na głowie",
    "ins Fettnäpfchen treten": "popełnić gafę",
    "den Nagel auf den Kopf treffen": "trafić w sedno",
    "zwei Fliegen mit einer Klappe": "upiec dwie pieczenie przy jednym ogniu",
    "um den heißen Brei reden": "owijać w bawełnę",
    "die Katze im Sack kaufen": "kupować kota w worku",
    "nicht alle Tassen im Schrank haben": "mieć nierówno pod sufitem",
    "Ich verstehe nur Bahnhof": "nic z tego nie rozumiem",
    "Tomaten auf den Augen haben": "nie widzieć tego, co oczywiste",
}


POS_PREFIX = (
    "prep_phrase ",
    "adv_phrase ",
    "adj_phrase ",
    "noun_phrase ",
    "verb_phrase ",
    "prep phrase ",
    "noun phrase ",
    "verb phrase ",
    "adjective phrase ",
    "adverb phrase ",
)

META_PREFIX = (
    "verb ",
    "noun ",
    "noun,",
    "adjective ",
    "adverb ",
    "pronoun ",
    "preposition ",
)


BARE_POS = {
    "prep_phrase",
    "adv_phrase",
    "adj_phrase",
    "noun_phrase",
    "verb_phrase",
    "prep phrase",
    "noun phrase",
    "verb phrase",
    "adjective phrase",
    "adverb phrase",
}


def clean_gloss(text: str) -> str:
    gloss = (text or "").strip()
    low = gloss.lower()
    if low in BARE_POS:
        return ""
    for prefix in POS_PREFIX:
        if low.startswith(prefix):
            gloss = gloss[len(prefix) :].strip()
            low = gloss.lower()
            break
    if low in BARE_POS:
        return ""
    return gloss


def usable_gloss(text: str) -> bool:
    gloss = clean_gloss(text)
    if not gloss:
        return False
    low = gloss.lower()
    return not low.startswith(META_PREFIX)


POS_MARK = re.compile(r"\b(rzecz|czas|przym|przysł|przyim|spójn|zaim)\.\s*")
BAD_CLAUSE = ("homoseksual", "stosunek seksual", "seksualn")


def clip_sense(chunk: str, pos: str) -> str:
    chunk = (chunk or "").split("•")[0]
    chunk = re.sub(r"\([^)]*\)", " ", chunk)
    chunk = re.sub(r"\b(impf|perf|imperf)\b", " ", chunk, flags=re.I)
    kept = []
    limit = 2 if pos == "przym" else 3
    for part in re.split(r"[;]", chunk):
        part = re.sub(r"\s+", " ", part).strip(" .,")
        if not part:
            continue
        low = part.lower()
        if any(bad in low for bad in BAD_CLAUSE):
            continue
        if low.startswith(("forma ", "imiesłów", "partizip", "past ", "imieslow")):
            continue
        if low.startswith(("straße:", "mil.", "mil ")):
            continue
        if pos == "przym":
            bits = [bit.strip() for bit in part.split(",") if bit.strip()]
            kept.extend(bits[:2])
        else:
            kept.append(part)
        if len(kept) >= limit:
            break
    return ", ".join(kept)[:90]


def study_gloss(entry: dict) -> str:
    full = entry.get("f") or ""
    short = clean_gloss(entry.get("g") or "")
    senses = []
    for match in POS_MARK.finditer(full):
        start = match.end()
        nxt = POS_MARK.search(full, start)
        chunk = clip_sense(full[start : nxt.start() if nxt else len(full)], match.group(1))
        if not chunk or not usable_gloss(chunk):
            continue
        senses.append(f"{match.group(1)}. {chunk}")
    if not senses:
        return short
    out = ""
    for sense in senses:
        piece = sense if not out else "; " + sense
        if len(out) + len(piece) > 220:
            break
        if out and len(out) + len(piece) > 180 and sense.startswith("czas."):
            break
        out += piece
    return out or short


def keep_phrase(key: str, entry: dict) -> bool:
    if " " not in key:
        return False
    if key[:1].isdigit():
        return False
    gloss = clean_gloss(entry.get("g") or "")
    if not usable_gloss(gloss):
        return False
    low = gloss.lower()
    if low.startswith(("nazwa", "imię", "imie", "nazwisko")):
        return False
    parts = key.split()
    if not (2 <= len(parts) <= 6):
        return False
    if all(part[:1].isupper() for part in parts if part[:1].isalpha()):
        return False
    return True


def write_str(buf: bytearray, text: str) -> None:
    raw = text.encode("utf-8")
    if len(raw) > 65535:
        raw = raw[:65535]
    buf.extend(struct.pack("<H", len(raw)))
    buf.extend(raw)


def pack(data: dict, dest: Path) -> None:
    words = data.get("words") or {}
    forms = data.get("forms") or {}
    phrases = data.get("phrases") or {}
    buf = bytearray()
    buf.extend(b"BRLX")
    buf.extend(struct.pack("<IIII", 1, len(words), len(forms), len(phrases)))
    for key, entry in words.items():
        write_str(buf, key)
        write_str(buf, entry.get("g") or "")
        zipf = int(round(float(entry.get("z") or 0) * 100))
        buf.extend(struct.pack("<h", max(-32768, min(32767, zipf))))
    for key, lemma in forms.items():
        write_str(buf, key)
        write_str(buf, lemma)
    for key, entry in phrases.items():
        write_str(buf, key)
        write_str(buf, entry.get("g") or "")
        zipf = int(round(float(entry.get("z") or 0) * 100))
        buf.extend(struct.pack("<h", max(-32768, min(32767, zipf))))
    dest.write_bytes(buf)
    print(dest.name, dest.stat().st_size, "words", len(words), "forms", len(forms), "phrases", len(phrases))


def load_pair(name: str) -> dict:
    path = SRC / name
    if not path.exists():
        raise SystemExit(f"Missing {path}")
    return json.loads(path.read_text(encoding="utf-8"))


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    en = load_pair("en-pl.json")
    de = load_pair("de-pl.json")
    for pair in (en, de):
        for bucket in ("words", "phrases"):
            cleaned = {}
            for key, entry in pair.get(bucket, {}).items():
                gloss = study_gloss(entry)
                if not usable_gloss(gloss):
                    continue
                entry = dict(entry)
                entry["g"] = gloss
                cleaned[key] = entry
            pair[bucket] = cleaned
    en["phrases"] = {k: v for k, v in en.get("phrases", {}).items() if keep_phrase(k, v)}
    de_phrases = {k: v for k, v in de.get("phrases", {}).items() if keep_phrase(k, v)}
    for key, gloss in DE_EXTRA.items():
        de_phrases.setdefault(key, {"g": gloss, "z": 3.4, "f": gloss})
        low = key.lower()
        if low != key:
            de_phrases.setdefault(low, {"g": gloss, "z": 3.4, "f": gloss})
    de["phrases"] = de_phrases
    pack(en, OUT / "en-pl.brl")
    pack(de, OUT / "de-pl.brl")
    print("en give up", en["phrases"].get("give up"))
    print("de nach Hause", de["phrases"].get("nach Hause"))


if __name__ == "__main__":
    main()
