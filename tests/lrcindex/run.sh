#!/bin/sh
#***************************************************************************
#               __________                   __    __________
#    Open       \______   \_______    ____  |  | __\______   \  ____  ___  ___
#    Source      |     ___/\_  __ \  /  _ \ |  |/ / |    |  _/ /  _ \ \  \/  /
#    Player      |    |     |  | \/ (  <_> )|    <  |    |   \(  <_> ) >    <
#    Firmware    |____|     |__|     \____/ |__|_ \ |______  / \____/ /__/\_ \
#                                                \/        \/               \/
#
# Custom firmware for the iPod Video, 5th generation (5G and 5.5G).
# Not affiliated with or endorsed by Apple Inc.
#
# Copyright (C) 2026 prokopto-dev
#
# This program is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation; either version 2
# of the License, or (at your option) any later version.
#
# This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
# KIND, either express or implied.
#

# The names in /Lyrics (apps/ipodui/lrc_index.c): found whatever the case of
# A-Z, "._" files and other types left out, a stop keeps it owed, a folder
# with more files than it holds says "look".
set -e
cd "$(dirname "$0")"
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
${CC:-cc} -std=gnu99 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -Istub -I../../apps test.c -o "$O/t"
"$O/t"
