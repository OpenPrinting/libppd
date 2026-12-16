#!/bin/sh
#
# Check that libppd does not export any symbol which libcups exports too
# (https://github.com/OpenPrinting/libppd/issues/52).
#
# Licensed under Apache License v2.0.  See the file "LICENSE" for more
# information.
#

lib=.libs/libppd.so
test -f "$lib" || exit 77
command -v nm >/dev/null && command -v ldd >/dev/null || exit 77

# The libcups which this libppd is linked against
cups=$(ldd "$lib" | awk '$1 ~ /^libcups\.so/ || $1 ~ /^libcups3\.so/ {print $3; exit}')
test -n "$cups" || exit 77

tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT

for f in "$lib" "$cups"; do
  nm -D --defined-only "$f" | awk '{sub(/@.*/, "", $3); print $3}' |
      grep -E '^_?(ppd|cups|pwg)' | LC_ALL=C sort -u >"$tmp/$(basename "$f").sym"
done

clash=$(LC_ALL=C comm -12 "$tmp/$(basename "$lib").sym" "$tmp/$(basename "$cups").sym")
if test -n "$clash"; then
  echo "Symbols exported by both libppd and libcups:"
  echo "$clash"
  exit 1
fi
