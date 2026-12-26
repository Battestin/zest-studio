#!/bin/sh
# Compila um FFmpeg pequeno (LGPL), só com o que a exportação de MP3 usa, a partir do código oficial do
# FFmpeg e da LAME. Os instaladores levam o resultado, para ninguém precisar instalar nada à parte.
#   packaging/ffmpeg.sh <pasta de saída>
# Precisa só de um compilador C, make, curl e tar (no Windows, o MSYS2).
set -e
VERSION=9.1
SHA256=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
LAME=3.100
LAME_SHA256=ddfe36cab873794038ae2c1210557ad34857a4b6bdc515785d1da9e175b1da1e
JOBS=${JOBS:-$(nproc)}
OUT=$(mkdir -p "$1" && cd "$1" && pwd)
WORK=$OUT/build
mkdir -p "$WORK"
cd "$WORK"

fetch() { # $1 = arquivo, $2 = sha256, $3 = endereço
  [ -f "$1" ] || curl -fsSL -o "$1" "$3"
  echo "$2  $1" | sha256sum -c -
}
fetch lame.tar.gz "$LAME_SHA256" "https://downloads.sourceforge.net/project/lame/lame/$LAME/lame-$LAME.tar.gz"
fetch ffmpeg.tar.xz "$SHA256" "https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz"
rm -rf "lame-$LAME" "ffmpeg-$VERSION" prefix
tar -xf lame.tar.gz
tar -xf ffmpeg.tar.xz

# só o codificador: o decodificador traria outra biblioteca junto
(cd "lame-$LAME" \
  && ./configure --prefix="$WORK/prefix" --disable-shared --enable-static --disable-frontend --disable-decoder > ../lame.log 2>&1 \
  && make -j"$JOBS" >> ../lame.log 2>&1 && make install >> ../lame.log 2>&1) || { tail -40 lame.log; exit 1; }

cd "ffmpeg-$VERSION"
./configure --disable-everything --disable-autodetect --disable-network --disable-doc --disable-debug \
  --disable-ffplay --disable-ffprobe --disable-x86asm --enable-small --enable-static --disable-shared \
  --enable-libmp3lame --enable-encoder=libmp3lame,aac --enable-muxer=mp3,ipod --enable-demuxer=wav \
  --enable-decoder=pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le --enable-protocol=file \
  --enable-filter=aresample,aformat,anull \
  --extra-cflags="-I$WORK/prefix/include" --extra-ldflags="-static -L$WORK/prefix/lib" --extra-libs=-lm \
  > "$WORK/configure.log" || { tail -40 ffbuild/config.log; exit 1; }
make -j"$JOBS" > "$WORK/make.log" 2>&1 || { tail -40 "$WORK/make.log"; exit 1; }

EXE=ffmpeg
[ -f ffmpeg.exe ] && EXE=ffmpeg.exe
./$EXE -hide_banner -encoders | grep -q libmp3lame
./$EXE -hide_banner -encoders | grep -q " aac "
strip "$EXE"
cp "$EXE" "$OUT/$EXE"
{
  echo "O Zest Studio traz o FFmpeg $VERSION (https://ffmpeg.org) com a LAME $LAME (https://lame.sourceforge.io),"
  echo "os dois sob a LGPL, como um programa à parte usado para exportar MP3."
  echo "Código-fonte: https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz"
  echo "              https://downloads.sourceforge.net/project/lame/lame/$LAME/lame-$LAME.tar.gz"
  echo "Como foi compilado: packaging/ffmpeg.sh em https://github.com/Battestin/zest-studio"
  echo
  cat COPYING.LGPLv2.1
} > "$OUT/FFMPEG.txt"
