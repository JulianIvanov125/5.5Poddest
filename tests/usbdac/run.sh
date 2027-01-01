#!/bin/sh
# Host test of the USB DAC's rules (firmware/usbstack/usb_dac_core.h).
set -e
cd "$(dirname "$0")/../.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
${HOSTCC:-cc} -std=gnu99 -Wall -Wextra -Werror -O1 -Ifirmware/usbstack \
    tests/usbdac/main.c -o "$T/usbdac"
"$T/usbdac"
