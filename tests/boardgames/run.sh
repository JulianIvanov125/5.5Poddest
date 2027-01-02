#!/bin/sh
# Host test of the rules of 2048, Minesweeper and Snake
# (apps/ipodui/games/*/..._core.c).
#   sh tests/boardgames/run.sh
set -e
cd "$(dirname "$0")/../.."
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
G=apps/ipodui/games
${HOSTCC:-cc} -std=gnu99 -O1 -g -Wall -Wextra -Werror -I$G -o "$TMP/t" \
    tests/boardgames/test_boardgames.c $G/tiles/tiles_core.c \
    $G/mines/mines_core.c $G/snake/snake_core.c
"$TMP/t"
