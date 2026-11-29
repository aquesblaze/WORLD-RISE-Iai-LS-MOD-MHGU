#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PLUGIN="$ROOT/01_plugins/mhw_ls_rebuild"
TRACKED="$PLUGIN/mhw_ls_rebuild.nro"
SRC_ROMFS="$ROOT/Rise-LS-MHGU/romfs"
OUT_ROOT="$ROOT/variants"
RELOC_CHECK="${CHECK_RELOCATIONS:-/home/fajar/Projects/MHW-Long-Sword-Moveset-for-MHGU-main/tools/check_relocations.py}"

EXPECTED_TRACKED=1868d3e030141896a9451c7f0a8f49da5a7eb84d8751d42568d5ef23d68ee3ee
EXPECTED_ARC=141af4405d501dd3a2aabe1d6c821ba2e246dc23746a23c36ec2030fcd8f4b3e
# Optional: set EXPECT_ZR / EXPECT_R to pin the current variant hashes.
EXPECT_ZR="${EXPECT_ZR:-}"
EXPECT_R="${EXPECT_R:-}"

sha() { sha256sum "$1" | cut -d' ' -f1; }

tmp="$(mktemp -d)"
cp "$TRACKED" "$tmp/tracked.nro"
if [ "$(sha "$tmp/tracked.nro")" != "$EXPECTED_TRACKED" ]; then
    echo "ERROR: tracked NRO is not $EXPECTED_TRACKED" >&2
    rm -rf "$tmp"
    exit 1
fi
restore() { cp "$tmp/tracked.nro" "$TRACKED"; rm -rf "$tmp"; }
trap restore EXIT

for variant in zr r; do
    dst="$OUT_ROOT/$variant/romfs"
    rm -rf "$dst"
    mkdir -p "$dst/nativeNX/plugins"
    cp -a "$SRC_ROMFS/." "$dst/"
done

build() {
    local r_flag="$1"
    (
        cd "$PLUGIN"
        if [ "$r_flag" = "1" ]; then
            ML_WORLD_COMBAT=1 ML_WORLD_INPUT_VM=1 ML_WORLD_PRESENTATION=1 \
            ML_WORLD_QUICK_SHEATHE_RISE=1 ML_WORLD_R_COMBOS=1 \
            cargo forge build --release
        else
            env -u ML_WORLD_R_COMBOS \
            ML_WORLD_COMBAT=1 ML_WORLD_INPUT_VM=1 ML_WORLD_PRESENTATION=1 \
            ML_WORLD_QUICK_SHEATHE_RISE=1 \
            cargo forge build --release
        fi
    )
}

echo "== build ZR =="
build 0
cp "$TRACKED" "$OUT_ROOT/zr/romfs/nativeNX/plugins/mhw_ls_rebuild.nro"

echo "== build R =="
build 1
cp "$TRACKED" "$OUT_ROOT/r/romfs/nativeNX/plugins/mhw_ls_rebuild.nro"

check_hash() {
    local label="$1" file="$2" expected="$3" actual
    actual="$(sha "$file")"
    if [ "$actual" != "$expected" ]; then
        echo "FAIL $label: $actual (expected $expected)" >&2
        exit 1
    fi
    echo "OK   $label $actual"
}

ZR_HASH="$(sha "$OUT_ROOT/zr/romfs/nativeNX/plugins/mhw_ls_rebuild.nro")"
R_HASH="$(sha "$OUT_ROOT/r/romfs/nativeNX/plugins/mhw_ls_rebuild.nro")"
echo "HASH ZR $ZR_HASH"
echo "HASH R  $R_HASH"
if [ -n "$EXPECT_ZR" ] && [ "$ZR_HASH" != "$EXPECT_ZR" ]; then
    echo "FAIL ZR: $ZR_HASH (expected $EXPECT_ZR)" >&2
    exit 1
fi
if [ -n "$EXPECT_R" ] && [ "$R_HASH" != "$EXPECT_R" ]; then
    echo "FAIL R: $R_HASH (expected $EXPECT_R)" >&2
    exit 1
fi
check_hash ARC_ZR "$OUT_ROOT/zr/romfs/nativeNX/arc/player/quest/w07.arc" "$EXPECTED_ARC"
check_hash ARC_R "$OUT_ROOT/r/romfs/nativeNX/arc/player/quest/w07.arc" "$EXPECTED_ARC"

if [ -f "$RELOC_CHECK" ]; then
    python3 "$RELOC_CHECK" \
        "$OUT_ROOT/zr/romfs/nativeNX/plugins/mhw_ls_rebuild.nro" \
        "$OUT_ROOT/r/romfs/nativeNX/plugins/mhw_ls_rebuild.nro"
else
    echo "SKIP relocation check: $RELOC_CHECK not found"
fi

echo
echo "Variants ready:"
echo "  $OUT_ROOT/zr/romfs"
echo "  $OUT_ROOT/r/romfs"
echo "Tracked NRO will be restored to $EXPECTED_TRACKED on exit."
