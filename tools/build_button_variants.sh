#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PLUGIN="$ROOT/01_plugins/mhw_ls_rebuild"
TRACKED="$PLUGIN/mhw_ls_rebuild.nro"
SRC_ROMFS="${SRC_ROMFS:-$ROOT/romfs}"
OUT_ROOT="${OUT_ROOT:-$ROOT/variants}"
SCROLL_ARTS="${SCROLL_ARTS:-0}"
RELOC_CHECK="${CHECK_RELOCATIONS:-/home/fajar/Projects/MHW-Long-Sword-Moveset-for-MHGU-main/tools/check_relocations.py}"

EXPECTED_TRACKED=1868d3e030141896a9451c7f0a8f49da5a7eb84d8751d42568d5ef23d68ee3ee
if [ "$SCROLL_ARTS" = "1" ]; then
    EXPECTED_ARC="${EXPECTED_ARC:-85b8641a37696ee234ce2434248e3c7bdbe1d4ae4bd3b8f903fec2f07fc26a1e}"
else
    EXPECTED_ARC="${EXPECTED_ARC:-141af4405d501dd3a2aabe1d6c821ba2e246dc23746a23c36ec2030fcd8f4b3e}"
fi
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

# Both button layouts are always built with the Hunter Art sheathe buffer so
# the ledge fix, timeout fix and R+B pre-input are part of every variant.
# There is no flag-off build anymore.
build() {
    local r_flag="$1"
    local scroll_flag=""
    if [ "$SCROLL_ARTS" = "1" ]; then
        scroll_flag="ML_WORLD_SCROLL_ARTS=1"
    fi
    (
        cd "$PLUGIN"
        if [ "$r_flag" = "1" ]; then
            env $scroll_flag \
            ML_WORLD_COMBAT=1 ML_WORLD_INPUT_VM=1 ML_WORLD_PRESENTATION=1 \
            ML_WORLD_QUICK_SHEATHE_RISE=1 ML_WORLD_ART_SHEATHE_BUFFER=1 \
            ML_WORLD_R_COMBOS=1 \
            cargo forge build --release
        else
            env -u ML_WORLD_R_COMBOS $scroll_flag \
            ML_WORLD_COMBAT=1 ML_WORLD_INPUT_VM=1 ML_WORLD_PRESENTATION=1 \
            ML_WORLD_QUICK_SHEATHE_RISE=1 ML_WORLD_ART_SHEATHE_BUFFER=1 \
            cargo forge build --release
        fi
    )
}

echo "== build ZR + ART =="
build 0
cp "$TRACKED" "$OUT_ROOT/zr/romfs/nativeNX/plugins/mhw_ls_rebuild.nro"

echo "== build R + ART =="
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
echo "HASH ZR+ART $ZR_HASH"
echo "HASH R+ART  $R_HASH"
if [ -n "$EXPECT_ZR" ] && [ "$ZR_HASH" != "$EXPECT_ZR" ]; then
    echo "FAIL ZR+ART: $ZR_HASH (expected $EXPECT_ZR)" >&2
    exit 1
fi
if [ -n "$EXPECT_R" ] && [ "$R_HASH" != "$EXPECT_R" ]; then
    echo "FAIL R+ART: $R_HASH (expected $EXPECT_R)" >&2
    exit 1
fi
check_hash ARC_ZR "$OUT_ROOT/zr/romfs/nativeNX/arc/player/quest/w07.arc" "$EXPECTED_ARC"
check_hash ARC_R "$OUT_ROOT/r/romfs/nativeNX/arc/player/quest/w07.arc" "$EXPECTED_ARC"

if [ "$SCROLL_ARTS" = "1" ]; then
    check_hash AUDIO_ZR "$OUT_ROOT/zr/romfs/nativeNX/arc/forge/world_audio.arc" 257bfa731e8cbfcd282df13f2c4037a78b29e47a931dcb74209106a5d93b40e9
    check_hash SIMPLE_FX_ZR "$OUT_ROOT/zr/romfs/nativeNX/arc/forge/world_simple_fx.arc" 7acca3b53231db5af953f6502d1f23d1f63f55f43bb5f9a4ee89b0ca1932914c
    check_hash RISE_LS_ZR "$OUT_ROOT/zr/romfs/nativeNX/arc/forge/rise_longsword.arc" 881a6b2aa68f09b43eb538d8a414fc8d986238503f6ceef379267d943c5e526c
    check_hash SACRED_ZR "$OUT_ROOT/zr/romfs/nativeNX/arc/forge/rise_sacred_charge.arc" b093234b7951e1b6f9167bfae9eef9504bed939efc3024f693bfcafbdabe96d9
    for id in g00 g01 g02 g04 g07 g08 g10 g11; do
        case "$id" in
            g00) want=498b8241dfd99571cca3c72a2d82771e717cdb005093b1dcd7a310e179599c05 ;;
            g01) want=f16893bed7b9370f0b36ab0f50104cd8b8aee9744fdc94ac166308fb84866007 ;;
            g02) want=bc05abb05f1eae51326ec2a33c6ec4c760a789c1f73d2fd9792561753e710874 ;;
            g04) want=cfab9e13ea5990716a54de686addb2e81f01880deb615ff42f9f4e934f793b12 ;;
            g07) want=9096b0ad08cc3526d012d65478ccd6348c914e3b5869ec84ad05c26a30781dc5 ;;
            g08) want=1dac9ca0ad6b323c21558ce58fb3043f2276bfb3a63efebb0a387485f1fe14d0 ;;
            g10) want=99728cb8d3402701290e881c5f17502cd1d3dda25e39c86f57fe398bad334624 ;;
            g11) want=1025ad5695da8cc25219072a847399fb7d0ef0523a74c198b2b3427b10479a8f ;;
        esac
        check_hash "WEAPON_${id}_ZR" "$OUT_ROOT/zr/romfs/nativeNX/arc/weapon/w07/$id.arc" "$want"
    done
fi

if [ -f "$RELOC_CHECK" ]; then
    python3 "$RELOC_CHECK" \
        "$OUT_ROOT/zr/romfs/nativeNX/plugins/mhw_ls_rebuild.nro" \
        "$OUT_ROOT/r/romfs/nativeNX/plugins/mhw_ls_rebuild.nro"
else
    echo "SKIP relocation check: $RELOC_CHECK not found"
fi

echo
echo "Variants ready (both with ML_WORLD_ART_SHEATHE_BUFFER=1):"
echo "  ZR + ART: $OUT_ROOT/zr/romfs"
echo "  R  + ART: $OUT_ROOT/r/romfs"
echo "Tracked NRO will be restored to $EXPECTED_TRACKED on exit."
