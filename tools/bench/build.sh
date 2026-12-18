#!/bin/sh
# Native build for a board with libbsnnrt 0.13.0 and a C++17 compiler.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
g++ -O2 -std=c++17 -I"$here/../../runtime/cpp/include" \
    -I"$here/../../runtime/cpp/usr/include" -I/usr/include/bsnn \
    "$here/bsnn_bench.cpp" -o "$here/bsnn_bench" -L/usr/lib -lbsnnrt -lbsrpc -lpthread -ldl
