#!/bin/bash
# EPINOX SHUTTER FX - instalador Mac (.pkg com VST3 + AU). Uso: build-pkg.sh <versao> <pasta de build> [saida]
set -euo pipefail
VER="${1:?versao}"
BUILD="${2:?pasta de build}"
OUT="${3:-installer-out}"
HERE="$(cd "$(dirname "$0")" && pwd)"

VST3=$(find "$BUILD" -type d -name "EPINOX SHUTTER FX.vst3" -path "*Release*" | head -1)
AU=$(find "$BUILD" -type d -name "EPINOX SHUTTER FX.component" -path "*Release*" | head -1)
[ -d "$VST3" ] || { echo "VST3 nao encontrado"; exit 1; }
[ -d "$AU" ] || { echo "AU nao encontrado"; exit 1; }

# assinatura "ad hoc" (sem notarizacao): o Gatekeeper pode pedir botao direito > Abrir; o postinstall tira a quarentena
for B in "$VST3" "$AU"; do
  codesign --force --deep -s - "$B"
  codesign --verify --deep --strict "$B"
done

WORK=$(mktemp -d)
mkdir -p "$WORK/vst3" "$WORK/au" "$OUT"
ditto "$VST3" "$WORK/vst3/EPINOX SHUTTER FX.vst3"
ditto "$AU" "$WORK/au/EPINOX SHUTTER FX.component"

pkgbuild --root "$WORK/vst3" --install-location "/Library/Audio/Plug-Ins/VST3" \
  --identifier com.epinoxmusic.shutterfx.vst3 --version "$VER" --min-os-version 10.13 \
  --scripts "$HERE/scripts" "$WORK/vst3.pkg"
pkgbuild --root "$WORK/au" --install-location "/Library/Audio/Plug-Ins/Components" \
  --identifier com.epinoxmusic.shutterfx.au --version "$VER" --min-os-version 10.13 \
  --scripts "$HERE/scripts" "$WORK/au.pkg"

cat > "$WORK/dist.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>EPINOX SHUTTER FX $VER</title>
  <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <allowed-os-versions><os-version min="10.13"/></allowed-os-versions>
  <choices-outline><line choice="vst3"/><line choice="au"/></choices-outline>
  <choice id="vst3" title="VST3 (Ableton Live, outras DAWs)"><pkg-ref id="com.epinoxmusic.shutterfx.vst3"/></choice>
  <choice id="au" title="Audio Unit (Logic, GarageBand, Ableton)"><pkg-ref id="com.epinoxmusic.shutterfx.au"/></choice>
  <pkg-ref id="com.epinoxmusic.shutterfx.vst3" version="$VER">vst3.pkg</pkg-ref>
  <pkg-ref id="com.epinoxmusic.shutterfx.au" version="$VER">au.pkg</pkg-ref>
</installer-gui-script>
EOF
productbuild --distribution "$WORK/dist.xml" --package-path "$WORK" "$OUT/EPINOX-SHUTTER-FX-v$VER-Mac.pkg"
ditto -c -k --keepParent "$VST3" "$OUT/EPINOX-SHUTTER-FX-v$VER-Mac-VST3.zip"
pkgutil --check-signature "$OUT/EPINOX-SHUTTER-FX-v$VER-Mac.pkg" || true
echo "Criado $OUT/EPINOX-SHUTTER-FX-v$VER-Mac.pkg"
