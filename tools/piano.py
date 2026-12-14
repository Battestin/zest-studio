#!/usr/bin/env python3
"""Prepara as gravações do Zest Grand a partir das amostras da University of Iowa.

    python3 tools/piano.py <pasta com mf-060.aiff, ff-021.aiff, ...> native/assets/piano

Uma nota a cada três semitons, duas forças (mf e ff). Corta o que vem antes da martelada, encurta, iguala o volume
(a dinâmica é dada pelo motor) e grava em OGG. Precisa do ffmpeg."""
import array
import pathlib
import re
import subprocess
import sys

source, target = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
target.mkdir(parents=True, exist_ok=True)


def seconds(note):
    return 7.0 if note < 48 else 5.0 if note < 72 else 3.0 if note < 84 else 2.0


def run(args):
    return subprocess.run(["ffmpeg", "-hide_banner", "-nostdin", "-y", *args], capture_output=True, text=True, check=True).stderr


for path in sorted(source.glob("*.aiff")):
    layer, note = path.stem.split("-")
    if layer == "pp":  # o chiado fica a só 27 dB da nota: as teclas fracas usam a gravação mf, mais baixa
        continue
    note = int(note)
    length = seconds(note)
    # começa na martelada (e não num limiar de silêncio: nas fracas o ruído chega perto da nota),
    # para as três forças entrarem juntas quando o motor as mistura
    raw = subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-i", str(path), "-ac", "1", "-f", "f32le", "-"],
                         capture_output=True, check=True).stdout
    samples = array.array("f", raw)
    loudest = max(map(abs, samples))
    onset = next(i for i, x in enumerate(samples) if abs(x) > loudest * 0.2) / 44100
    start = max(0.0, onset - 0.012)
    trim = f"aresample=44100,atrim={start}:{start + length},asetpts=PTS-STARTPTS"
    report = run(["-i", str(path), "-af", trim + ",volumedetect", "-f", "null", "-"])
    peak = float(re.search(r"max_volume: (-?[\d.]+) dB", report).group(1))
    fade = length * 0.3
    filters = f"{trim},volume={-3 - peak}dB,afftdn=nr=15:nf=-45:tn=1,afade=t=in:d=0.004,afade=t=out:st={length - fade}:d={fade}"
    run(["-i", str(path), "-af", filters, "-ac", "2", "-ar", "44100", "-c:a", "libvorbis", "-q:a", "4",
         str(target / f"{layer}_{note:03d}.ogg")])
    print(layer, note, f"{peak:.1f} dB")
