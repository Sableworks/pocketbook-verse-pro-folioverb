#!/usr/bin/env python3
"""Embed the showcase EPUBs into a C header."""

from __future__ import annotations

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "sample_books.h"


def emit(name: str, data: bytes) -> str:
    lines = [f"static const unsigned char {name}[] = {{"]
    for i in range(0, len(data), 12):
        chunk = ", ".join(f"0x{b:02x}" for b in data[i : i + 12])
        lines.append(f"  {chunk},")
    lines.append("};")
    lines.append(f"static const unsigned int {name}_len = {len(data)};")
    return "\n".join(lines)


def main() -> None:
    en = (ROOT / "samples" / "the-glass-key.epub").read_bytes()
    de = (ROOT / "samples" / "der-glaeserne-schluessel.epub").read_bytes()
    text = "\n".join(
        [
            "#ifndef BOOK_VOCAB_SAMPLE_BOOKS_H",
            "#define BOOK_VOCAB_SAMPLE_BOOKS_H",
            "",
            emit("SAMPLE_EN_EPUB", en),
            "",
            emit("SAMPLE_DE_EPUB", de),
            "",
            "#endif",
            "",
        ]
    )
    OUT.write_text(text, encoding="ascii")
    print(OUT.name, OUT.stat().st_size)


if __name__ == "__main__":
    main()
