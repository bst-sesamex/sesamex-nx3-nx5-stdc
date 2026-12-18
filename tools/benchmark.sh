#!/bin/sh
# Run on the board from the repository root. Pass one package directory.
set -eu
if [ "$#" -ne 1 ] || [ ! -d "$1" ]; then
    echo "Usage: sh tools/benchmark.sh model/CHIP/PACKAGE" >&2
    exit 2
fi
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bench="$here/bench/bsnn_bench"
if [ ! -x "$bench" ]; then
    sh "$here/bench/build.sh"
fi
export BST_BSNN_TARGET_ENGINE=auto
probe=$("$bench" "$1" --loops 2 --rounds 1 --stress-sec 0) || {
    printf '%s\n' "$probe" >&2
    exit 1
}
loops=$(printf '%s\n' "$probe" | LC_ALL=C awk -F= '
    $1 == "MEDIAN_MS" && $2 ~ /^[0-9]+[.][0-9]+$/ && $2 + 0 > 0 {
        t = $2 + 0
        print (t < 15 ? 50 : t < 80 ? 20 : t < 300 ? 8 : 3)
        exit
    }')
if [ -z "$loops" ]; then
    echo "Missing or invalid probe latency" >&2
    exit 1
fi
echo "LOOPS=$loops"
exec "$bench" "$1" --loops "$loops" --rounds 3 --stress-sec 5
