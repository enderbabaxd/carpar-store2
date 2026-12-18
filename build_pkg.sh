#!/usr/bin/env bash
set -euo pipefail

: "${OO_PS4_TOOLCHAIN:?OO_PS4_TOOLCHAIN ayarlı değil! Örn: export OO_PS4_TOOLCHAIN=/opt/OpenOrbis/PS4Toolchain}"

TITLE_ID="CRPR00001"
CONTENT_ID="IV0000-${TITLE_ID}_00-CARPARSTORE00001"
PKG_TOOL="$OO_PS4_TOOLCHAIN/bin/linux/PkgTool.Core"

for required in \
  "$OO_PS4_TOOLCHAIN/link.x" \
  "$OO_PS4_TOOLCHAIN/include/c++/v1/string" \
  "$OO_PS4_TOOLCHAIN/lib/crt1.o" \
  "$PKG_TOOL"; do
  if [[ ! -e "$required" ]]; then
    echo "HATA: OpenOrbis Toolchain dosyası bulunamadı: $required" >&2
    exit 1
  fi
done

if [[ ! -x "$PKG_TOOL" ]]; then
  echo "HATA: PkgTool.Core çalıştırılabilir değil: $PKG_TOOL" >&2
  exit 1
fi

echo "[1/4] eboot.bin derleniyor..."
make clean
make --no-builtin-rules

echo "[2/4] sce_sys ve param.sfo hazırlanıyor..."
mkdir -p sce_sys assets

"$PKG_TOOL" sfo_new sce_sys/param.sfo
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo APP_TYPE --type Integer --maxsize 4 --value 1
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo APP_VER --type Utf8 --maxsize 8 --value "01.00"
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo ATTRIBUTE --type Integer --maxsize 4 --value 0
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo CATEGORY --type Utf8 --maxsize 4 --value "gd"
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo CONTENT_ID --type Utf8 --maxsize 48 --value "$CONTENT_ID"
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo FORMAT --type Utf8 --maxsize 4 --value "obs"
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo PARENTAL_LEVEL --type Integer --maxsize 4 --value 1
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo SYSTEM_VER --type Integer --maxsize 4 --value 0
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo TITLE --type Utf8 --maxsize 128 --value "CARPAR STORE 2.0 ULTRA"
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo TITLE_ID --type Utf8 --maxsize 12 --value "$TITLE_ID"
"$PKG_TOOL" sfo_setentry sce_sys/param.sfo VERSION --type Utf8 --maxsize 8 --value "01.00"

echo "[3/4] Gerekli varlıklar kontrol ediliyor..."
for req in sce_sys/icon0.png sce_sys/pic0.png sce_sys/pic1.png assets/font.ttf LICENSE catalog.json pkg.gp4; do
  if [[ ! -f "$req" ]]; then
    echo "HATA: Eksik dosya: $req" >&2
    exit 1
  fi
done

if [[ ! -s eboot.bin ]]; then
  echo "HATA: eboot.bin oluşturulmadı veya boş." >&2
  exit 1
fi

echo "[4/4] .pkg paketi oluşturuluyor..."
"$PKG_TOOL" pkg_build pkg.gp4 .

OUTPUT_PKG="${CONTENT_ID}.pkg"
if [[ ! -s "$OUTPUT_PKG" ]]; then
  echo "HATA: PKG aracı beklenen çıktıyı oluşturmadı: $OUTPUT_PKG" >&2
  exit 1
fi

echo "Tamamlandı: ${OUTPUT_PKG}"
