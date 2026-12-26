#!/usr/bin/env python3
"""Compara as fotos das telas do Linux e do Windows: as duas versões têm de ser iguais.

As letras são desenhadas por programas diferentes em cada sistema, e a borda delas muda um pouco: por isso
há um limite para a foto inteira e outro para cada quadradinho, que pega um botão fora do lugar.

uso: compare_screens.py <pasta do Linux> <pasta do Windows>
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

STEP = 48  # lado dos quadrados em que as diferenças são contadas
SEEN = 32  # diferença por canal que já dá para ver
WHOLE = 1.0  # % da foto
VER = {"principal.png": [(0, 0, 640, 300), (870, 90, 1300, 300)], "--help-window.png": [(0, 60, 700, 420)], "--analisador.png": [(840, 270, 1280, 480)], "--piano.png": [(870, 190, 1300, 420)]}  # VER-TEMP
PLACE = 30  # % de um quadrado


def places(different):
    """Os quadrados mais diferentes: (quantos pixels, x, y)."""
    found = []
    for y in range(0, different.shape[0], STEP):
        for x in range(0, different.shape[1], STEP):
            count = int(different[y:y + STEP, x:x + STEP].sum())
            if count:
                found.append((count, x, y))
    return sorted(found, reverse=True)


def main():
    linux, windows = Path(sys.argv[1]), Path(sys.argv[2])
    bad = 0
    photos = sorted(linux.glob("*.png"))
    if not photos:
        sys.exit("nenhuma foto para comparar")
    for photo in photos:
        name = photo.name.removeprefix("linux")
        other = windows / ("windows" + name)
        if not other.exists():
            print(f"FALTA  {name}")
            bad += 1
            continue
        a, b = (np.asarray(Image.open(p).convert("RGB")).astype(np.int16) for p in (photo, other))
        if a.shape != b.shape:
            print(f"FALHA  {name}: {a.shape[1]}x{a.shape[0]} no Linux, {b.shape[1]}x{b.shape[0]} no Windows")
            bad += 1
            continue
        different = np.abs(a - b).max(axis=2) > SEEN
        share = 100 * float(different.mean())
        for box in VER.get(name, []):  # VER-TEMP
            import base64, io
            crop = [Image.open(p).convert("RGB").crop(box) for p in (photo, other)]
            both = Image.new("RGB", (crop[0].width, 2 * crop[0].height))
            both.paste(crop[0], (0, 0)), both.paste(crop[1], (0, crop[0].height))
            out = io.BytesIO()
            both.save(out, "PNG")
            text = base64.b64encode(out.getvalue()).decode()
            for i in range(0, len(text), 2000):
                print("IMG", name, box[0], text[i:i + 2000])
        worst = places(different)[:4]
        wrong = share > WHOLE or any(100 * count > PLACE * STEP * STEP for count, _, _ in worst)
        bad += wrong
        print(f"{'FALHA' if wrong else 'ok   '}  {name}: {share:.3f}% diferente")
        for count, x, y in worst:
            print(f"         {count:5d} pixels perto de {x},{y}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
