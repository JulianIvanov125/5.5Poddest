#!/bin/sh
# Host tests for Cover Flow's drawing (apps/ipodui/cflow_draw.c). Pure C.
# CFLOW_PREVIEW=<dir> also writes pictures of the scene (PPM).
# Compiler: cc; override with HOSTCC=...
set -u
cd "$(dirname "$0")/../.."
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
"${HOSTCC:-cc}" -std=gnu99 -O1 -g -Wall -Wextra -Werror -Wno-attributes -fsanitize=address,undefined \
    -Iapps/ipodui -o "$TMP/t" tests/cflow/test_cflow.c \
    apps/ipodui/cflow_draw.c apps/ipodui/np_draw.c -lm || exit 1
"$TMP/t" ${CFLOW_PREVIEW:+"$CFLOW_PREVIEW"}
