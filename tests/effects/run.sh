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
#***************************************************************************

# Effects > Surround and Analog Sound (lib/rbcodec/dsp/wide.c, tape.c) on
# the host, in C: what the ARM code of tape_arm.S does is not run here.
set -e
cd "$(dirname "$0")/../.."
mkdir -p build/effects
B=build/effects
I="-Itests/effects/stub -Ilib/fixedpoint -Ilib/rbcodec/dsp
-Ilib/rbcodec/metadata -Ifirmware/include -Iapps -Ifirmware/export"
# shellcheck disable=SC2086
${CC:-cc} $I -std=gnu99 -O2 -g -Wall -Wno-absolute-value \
    -Wno-constant-conversion -fsanitize=undefined,address \
    -fno-sanitize=shift \
    tests/effects/test_effects.c lib/rbcodec/dsp/dsp_filter.c \
    lib/fixedpoint/fixedpoint.c -lm -o "$B/test"
"$B/test"
