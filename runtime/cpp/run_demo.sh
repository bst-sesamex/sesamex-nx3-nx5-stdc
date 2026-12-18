#!/bin/sh

set -e

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$SCRIPT_DIR"

detect_platform() {
    sysinfo=""
    for p in \
        /proc/device-tree/compatible \
        /proc/device-tree/model \
        /sys/firmware/devicetree/base/compatible \
        /sys/firmware/devicetree/base/model \
        /etc/os-release; do
        if [ -r "$p" ]; then
            sysinfo="$sysinfo $(tr '\000' ' ' < "$p" 2>/dev/null || true)"
        fi
    done
    sysinfo="$sysinfo $(uname -a 2>/dev/null || true)"
    sysinfo_lc=$(printf '%s' "$sysinfo" | tr '[:upper:]' '[:lower:]')
    case "$sysinfo_lc" in
        *a1000*) echo "a1000" ;;
        *c1200*) echo "c1200" ;;
        *) echo "c1200" ;;
    esac
}

PLATFORM=""
if [ "$#" -ge 1 ]; then
    case "$1" in
        c1200|-C1200|-c1200|C1200)
            PLATFORM="c1200"
            shift
            ;;
        a1000|-A1000|-a1000|A1000)
            PLATFORM="a1000"
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [c1200|a1000|-C1200|-A1000] [stdc args...]" >&2
            exit 0
            ;;
        -*)
            PLATFORM=$(detect_platform)
            ;;
        *)
            echo "Usage: $0 [c1200|a1000|-C1200|-A1000] [stdc args...]" >&2
            exit 1
            ;;
    esac
else
    PLATFORM=$(detect_platform)
fi

BUILD_CAND="build-C1200"
if [ "$PLATFORM" = "a1000" ]; then
    BUILD_CAND="build-A1000B"
fi

TARGET=""
for cand in \
    "$SCRIPT_DIR/stdc-$PLATFORM" \
    "$SCRIPT_DIR/../prebuild/stdc-$PLATFORM" \
    "$SCRIPT_DIR/$BUILD_CAND/stdc"; do
    if [ -x "$cand" ]; then
        TARGET="$cand"
        break
    fi
done
if [ -z "$TARGET" ]; then
    echo "stdc-$PLATFORM not found in $SCRIPT_DIR, ../prebuild, or ./$BUILD_CAND" >&2
    exit 1
fi

MODEL=""
for cand in \
    "$SCRIPT_DIR/stdc-$PLATFORM/stdc.meta" \
    "$SCRIPT_DIR/../../model/$PLATFORM/stdc-$PLATFORM/stdc.meta"; do
    if [ -f "$cand" ]; then
        MODEL="$cand"
        break
    fi
done
if [ -z "$MODEL" ]; then
    echo "Model meta for $PLATFORM not found" >&2
    exit 1
fi

DEFAULT_IMG=""
for cand in \
    "$SCRIPT_DIR/munich_000000_000019_leftImg8bit.png" \
    "$SCRIPT_DIR/../../test_data/munich_000000_000019_leftImg8bit.png"; do
    if [ -f "$cand" ]; then
        DEFAULT_IMG="$cand"
        break
    fi
done

mkdir -p "$SCRIPT_DIR/output"

if [ "$#" -gt 0 ]; then
    exec "$TARGET" -m "$MODEL" "$@"
fi

if [ -z "$DEFAULT_IMG" ]; then
    echo "Default test image not found" >&2
    exit 1
fi

exec "$TARGET" -m "$MODEL" -img "$DEFAULT_IMG" -o "$SCRIPT_DIR/output/result.jpg"
