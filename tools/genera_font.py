#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Flavio Gambardella
"""Genera i font e le icone del display (specifica v0.6, §4).

Legge i font originali da tools/font-originali/, controlla che siano quelli
attesi (SHA-256), disegna ogni carattere a 1 bit con Pillow e scrive in
src/fonts/ i file nel formato GFXfont di Adafruit GFX. Preparazione e uso
sono descritti in tools/README.md.

La codifica a un byte è quella di src/text_encoding.cpp: Windows-1252
limitato ai 202 caratteri della specifica. Se cambia una, cambia l'altra.
"""

import hashlib
import sys
from dataclasses import dataclass
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

TOOLS = Path(__file__).resolve().parent
ORIGINALI = TOOLS / "font-originali"
USCITA = TOOLS.parent / "src" / "fonts"

ARCHIVO = "Archivo-wdth-wght.ttf"
SOURCE = "SourceSans3-wght.ttf"
WEATHER = "weathericons-regular-webfont.ttf"

SHA256 = {
    ARCHIVO: "0e094a7d3c7c4c25cf1310c4b30014f1dae9332220b1c2c88f4fa996f0b05053",
    SOURCE: "042fe2cc0b933e328410d7acbd0aa6a1873dca5aef81875f4bc214b08825c7b9",
    WEATHER: "176bda6661f213dde47c2114d76e476ec8ca9aae07dd54f9550d2d28fe02b4fd",
}

# Corpo a cui si misurano gli avanzamenti: abbastanza grande da non perdere
# decimali.
CORPO_MISURA = 2000

EXTRA = "‘’“”–—…€•Œœ"
INSIEME = (
    [chr(c) for c in range(0x20, 0x7F)]
    + [chr(c) for c in range(0xA0, 0x100)]
    + list(EXTRA)
)
assert len(INSIEME) == 202
ORE = list("0123456789:")
# Caratteri dei messaggi in grande_44 (§6.6).
MESSAGGI = sorted(
    set("Nessun evento oggi" "Nessun altro evento oggi" "Eventi non disponibili"
        "Calendario non collegato")
)

# Icone del §4.3, nell'ordine dell'enumerazione Icon in fonts.h.
ICONE = [
    ("kThunderstorm", "thunderstorm", 0xF01E),
    ("kSleet", "sleet", 0xF0B5),
    ("kSnow", "snow", 0xF01B),
    ("kRain", "rain", 0xF019),
    ("kSprinkle", "sprinkle", 0xF01C),
    ("kFog", "fog", 0xF014),
    ("kCloudy", "cloudy", 0xF013),
    ("kDayCloudy", "day-cloudy", 0xF002),
    ("kDaySunny", "day-sunny", 0xF00D),
]


@dataclass
class Font:
    nome: str
    file: str
    corpo: int
    peso: int
    caratteri: list


FONT = [
    Font("titolo_36", ARCHIVO, 36, 700, INSIEME),
    Font("grande_44", ARCHIVO, 44, 700, MESSAGGI),
    Font("ora_24", ARCHIVO, 24, 700, ORE),
    Font("fine_17", ARCHIVO, 17, 400, ORE),
    Font("evento_25", SOURCE, 25, 400, INSIEME),
    Font("evento_forte_25", SOURCE, 25, 600, INSIEME),
    Font("testo_20", SOURCE, 20, 500, INSIEME),
    Font("testo_forte_20", SOURCE, 20, 700, INSIEME),
    Font("piccolo_17", SOURCE, 17, 600, INSIEME),
    Font("piccolo_forte_17", SOURCE, 17, 700, INSIEME),
]


def apri(file, corpo, peso=None):
    font = ImageFont.truetype(
        str(ORIGINALI / file), corpo, layout_engine=ImageFont.Layout.BASIC
    )
    if peso is not None:
        valori = []
        for asse in font.get_variation_axes():
            nome = asse["name"]
            nome = nome.decode() if isinstance(nome, bytes) else nome
            if nome.lower().startswith("weight"):
                valori.append(peso)
            elif nome.lower().startswith("width"):
                valori.append(100)
            else:
                sys.exit(f"{file}: asse sconosciuto {nome}")
        font.set_variation_by_axes(valori)
    return font


def glifo(font, grande, corpo, carattere):
    """(righe di bit, larghezza, altezza, avanzamento, xOffset, yOffset)."""
    lato = corpo * 4
    origine = corpo * 2
    tela = Image.new("1", (lato, lato), 0)
    penna = ImageDraw.Draw(tela)
    penna.fontmode = "1"
    penna.text((origine, origine), carattere, font=font, fill=1, anchor="ls")
    # Avanzamento naturale del font, arrotondato una volta sola. Al corpo vero
    # Pillow dà quello già adattato alla griglia, che rende i testi irregolari.
    avanza = round(grande.getlength(carattere) * corpo / CORPO_MISURA)
    riquadro = tela.getbbox()
    if riquadro is None:
        return [], 0, 0, avanza, 0, 0
    x0, y0, x1, y1 = riquadro
    bit = [
        1 if tela.getpixel((x, y)) else 0 for y in range(y0, y1) for x in range(x0, x1)
    ]
    return bit, x1 - x0, y1 - y0, avanza, x0 - origine, y0 - origine


def impacchetta(bit):
    """Bit consecutivi, dal più significativo, senza riempimento a fine riga."""
    byte = bytearray((len(bit) + 7) // 8)
    for i, b in enumerate(bit):
        if b:
            byte[i // 8] |= 0x80 >> (i % 8)
    return bytes(byte)


def scrivi(nome, origine, licenza, corpo, glifi):
    """glifi: dizionario codice -> (glifo, nome per il commento)."""
    primo, ultimo = min(glifi), max(glifi)
    bitmap = bytearray()
    tabella = []
    for codice in range(primo, ultimo + 1):
        if codice not in glifi:
            tabella.append("    {0, 0, 0, 0, 0, 0},")
            continue
        (bit, w, h, avanza, dx, dy), commento = glifi[codice]
        for valore, minimo, massimo in (
            (w, 0, 255), (h, 0, 255), (avanza, 0, 255), (dx, -128, 127), (dy, -128, 127),
        ):
            if not minimo <= valore <= massimo:
                sys.exit(f"{nome}: carattere 0x{codice:02X} fuori dai limiti di GFXglyph")
        tabella.append(
            f"    {{{len(bitmap)}, {w}, {h}, {avanza}, {dx}, {dy}}},  // 0x{codice:02X} {commento}"
        )
        bitmap += impacchetta(bit)
    if len(bitmap) > 0xFFFF:
        sys.exit(f"{nome}: bitmap oltre 64 KB")
    righe = [
        "// SPDX-License-Identifier: OFL-1.1",
        "// Generato da tools/genera_font.py: non modificare a mano.",
        f"// Disegnato da {origine}, corpo {corpo} px, 1 bit.",
        f"// Licenza: licenses/{licenza}",
        "",
        '#include "fonts.h"',
        "",
        "namespace fonts {",
        "",
        "namespace {",
        "",
        "const uint8_t kBitmap[] = {",
    ]
    for i in range(0, len(bitmap), 16):
        righe.append("    " + " ".join(f"0x{b:02X}," for b in bitmap[i : i + 16]))
    righe += [
        "};",
        "",
        "// Posizione, larghezza, altezza, avanzamento, scarto x, scarto y.",
        "const GFXglyph kGlyphs[] = {",
        *tabella,
        "};",
        "",
        "}  // namespace",
        "",
        f"const GFXfont {nome} = {{const_cast<uint8_t*>(kBitmap), const_cast<GFXglyph*>(kGlyphs),",
        f"    0x{primo:02X}, 0x{ultimo:02X}, {corpo}}};",
        "",
        "}  // namespace fonts",
        "",
    ]
    (USCITA / f"{nome}.cpp").write_text("\n".join(righe), encoding="utf-8")
    peso = len(bitmap) + 8 * (ultimo - primo + 1)
    print(f"{nome:18} {len(glifi):4} caratteri, {peso:6} byte")
    return peso


def nome_carattere(c):
    # Una barra rovesciata a fine riga continuerebbe il commento.
    return {" ": "spazio", "\u00a0": "spazio unificatore", "\u00ad": "trattino facoltativo",
            "\\": "barra rovesciata"}.get(c, c)


def main():
    for file, atteso in SHA256.items():
        trovato = hashlib.sha256((ORIGINALI / file).read_bytes()).hexdigest()
        if trovato != atteso:
            sys.exit(f"{file}: SHA-256 {trovato}, atteso {atteso}")
    USCITA.mkdir(parents=True, exist_ok=True)
    totale = 0
    for f in FONT:
        font = apri(f.file, f.corpo, f.peso)
        grande = apri(f.file, CORPO_MISURA, f.peso)
        glifi = {
            c.encode("cp1252")[0]: (glifo(font, grande, f.corpo, c), nome_carattere(c))
            for c in f.caratteri
        }
        archivo = f.file == ARCHIVO
        totale += scrivi(
            f.nome,
            ("Archivo" if archivo else "Source Sans 3") + f", peso {f.peso}",
            "OFL-Archivo.txt" if archivo else "OFL-SourceSans3.txt",
            f.corpo,
            glifi,
        )
    font = apri(WEATHER, 42)
    grande = apri(WEATHER, CORPO_MISURA)
    glifi = {
        i: (glifo(font, grande, 42, chr(codice)), f"{nome} (U+{codice:04X})")
        for i, (_, nome, codice) in enumerate(ICONE)
    }
    totale += scrivi("icone_42", "Weather Icons", "OFL-WeatherIcons.txt", 42, glifi)
    print(f"Totale {totale} byte")


if __name__ == "__main__":
    main()
