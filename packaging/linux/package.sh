#!/bin/sh
# Gera o .deb e o AppImage a partir de um app já compilado.
#   packaging/linux/package.sh <executável> <versão> <pasta do FFmpeg feito por packaging/ffmpeg.sh>
set -e
cd "$(dirname "$0")/../.."
BIN=$1
VERSION=$2
FFMPEG=$3 # o .deb e o AppImage levam o mesmo FFmpeg do Windows
rm -rf dist/deb dist/AppDir
mkdir -p dist

install_tree() { # $1 = raiz
  install -Dm755 "$BIN" "$1/usr/bin/zest-studio"
  install -Dm644 packaging/linux/zest-studio.desktop "$1/usr/share/applications/zest-studio.desktop"
  install -Dm644 packaging/linux/zest-studio.xml "$1/usr/share/mime/packages/zest-studio.xml"
  install -Dm644 packaging/icon.png "$1/usr/share/icons/hicolor/512x512/apps/zest-studio.png"
  install -Dm644 LICENSE "$1/usr/share/doc/zest-studio/copyright"
  for f in native/assets/fonts/*-LICENSE.txt; do
    install -Dm644 "$f" "$1/usr/share/doc/zest-studio/$(basename "$f")"
  done
}

install_tree dist/deb
install -Dm755 "$FFMPEG/ffmpeg" dist/deb/usr/lib/zest-studio/ffmpeg
install -Dm644 "$FFMPEG/FFMPEG.txt" dist/deb/usr/share/doc/zest-studio/FFMPEG.txt
strip dist/deb/usr/bin/zest-studio
mkdir -p dist/deb/DEBIAN
cat > dist/deb/DEBIAN/control <<CONTROL
Package: zest-studio
Version: $VERSION
Architecture: amd64
Maintainer: Zest Studio <noreply@github.com>
Section: sound
Priority: optional
Depends: libc6 (>= 2.35), libasound2 | libasound2t64, libfreetype6, libfontconfig1, libx11-6, libxext6, libxinerama1, libxrandr2, libxcursor1, libxi6
Description: Estúdio de música com patterns, piano roll, playlist e mixer
 Sequenciador de passos, instrumentos e efeitos embutidos, clipes de áudio,
 gravação e exportação em WAV, MP3, FLAC, OGG, AIFF e MIDI.
CONTROL
dpkg-deb --root-owner-group --build dist/deb "dist/zest-studio_${VERSION}_amd64.deb"

install_tree dist/AppDir
install -Dm755 "$FFMPEG/ffmpeg" dist/AppDir/usr/bin/ffmpeg
install -Dm644 "$FFMPEG/FFMPEG.txt" dist/AppDir/usr/share/doc/zest-studio/FFMPEG.txt
strip dist/AppDir/usr/bin/zest-studio
cp packaging/linux/zest-studio.desktop dist/AppDir/
cp packaging/icon.png dist/AppDir/zest-studio.png
cat > dist/AppDir/AppRun <<'RUN'
#!/bin/sh
# o AppImage informa a própria pasta em APPDIR; readlink e dirname só se rodar a pasta solta
exec "${APPDIR:-$(dirname "$(readlink -f "$0")")}/usr/bin/zest-studio" "$@"
RUN
chmod +x dist/AppDir/AppRun
if [ ! -x dist/appimagetool ]; then
  curl -fsSL -o dist/appimagetool \
    https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage
  chmod +x dist/appimagetool
fi
ARCH=x86_64 dist/appimagetool --appimage-extract-and-run dist/AppDir "dist/ZestStudio-${VERSION}-x86_64.AppImage"
