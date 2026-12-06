#!/bin/sh
#
# elynx - put a freshly installed kernel on the EFI partition and into
# elynx.conf.  Slackware: install as /etc/geninitrd.d/post-install/elynx.sh
# (executable); geninitrd runs it after building the initrd, with KERNEL and
# KERNEL_VERSION in the environment.  Can also be run by hand:
#   KERNEL=/boot/vmlinuz-7.3.8 KERNEL_VERSION=7.3.8 elynx-kernel-hook.sh
#
# - copies /boot/vmlinuz-<ver> and /boot/initrd-<ver>.img to the elynx folder
#   as vmlinuz-<short> and initrd-<short>.gz (7.3.8 -> 738), checked byte for byte
# - elynx.conf: a kernel already listed is left alone; otherwise the entry
#   labelled "new" is renamed to its own short version and a new "new" entry
#   with the same options goes in front of it
# - never deletes anything
#
# Settings (environment or /etc/default/elynx): ELYNX_DIR (the folder with
# elynx.efi and elynx.conf), ELYNX_NEW (the label of the newest kernel),
# BOOT_DIR.
#
# Copyright (C) 2026 overcatbe
# SPDX-License-Identifier: GPL-3.0-or-later

[ -r /etc/default/elynx ] && . /etc/default/elynx
ELYNX_DIR=${ELYNX_DIR:-/boot/efi/EFI/Slackware}
ELYNX_NEW=${ELYNX_NEW:-new}
BOOT_DIR=${BOOT_DIR:-/boot}
CONF=$ELYNX_DIR/elynx.conf

say() { echo "elynx: $*"; }

[ -r "$CONF" ] || exit 0                      # this machine does not boot with elynx
[ -n "$KERNEL_VERSION" ] || { say "no KERNEL_VERSION given, nothing done"; exit 0; }

KFILE=$BOOT_DIR/vmlinuz-$KERNEL_VERSION
[ -r "$KFILE" ] || KFILE=$(readlink -f "${KERNEL:-}" 2>/dev/null)
IFILE=$BOOT_DIR/initrd-$KERNEL_VERSION.img
SHORT=$(echo "$KERNEL_VERSION" | tr -d '.')
KNAME=vmlinuz-$SHORT
INAME=initrd-$SHORT.gz

if [ ! -r "$KFILE" ] || [ ! -r "$IFILE" ]; then
  say "kernel or initrd for $KERNEL_VERSION not found in $BOOT_DIR, nothing done"
  exit 0
fi

# 1. the files, checked
for pair in "$KFILE:$KNAME" "$IFILE:$INAME"; do
  src=${pair%%:*}; dst=$ELYNX_DIR/${pair##*:}
  if ! cmp -s "$src" "$dst"; then
    cp "$src" "$dst.tmp" && mv "$dst.tmp" "$dst" || { say "copy to $dst failed"; exit 1; }
    cmp -s "$src" "$dst" || { say "$dst differs after copying"; exit 1; }
    say "copied $(basename "$src") to $dst"
  fi
done

# 2. elynx.conf
if grep -Eq "^[[:space:]]*image[[:space:]]*=[[:space:]]*$KNAME[[:space:]]*\$" "$CONF"; then
  say "$KNAME is already in elynx.conf"
  exit 0
fi

awk -v new="$ELYNX_NEW" -v kname="$KNAME" -v iname="$INAME" '
  # read the whole file, cut it into the global part and image blocks
  { line[NR] = $0 }
  /^[[:space:]]*label[[:space:]]*=/ { l = $0; sub(/^[^=]*=[[:space:]]*/, "", l); sub(/[[:space:]]*$/, "", l); used[l] = 1 }
  /^[[:space:]]*image[[:space:]]*=/ { start[++n] = NR }
  END {
    stop[n] = NR
    for (b = 1; b < n; b++) stop[b] = start[b + 1] - 1
    first = n ? start[1] - 1 : NR
    nb = 0
    for (b = 1; b <= n; b++)
      for (i = start[b]; i <= stop[b]; i++)
        if (line[i] ~ "^[[:space:]]*label[[:space:]]*=[[:space:]]*" new "[[:space:]]*$") nb = b
    for (i = 1; i <= first; i++) print line[i]
    for (b = 1; b <= n; b++) {
      if (b == nb) {
        # the new kernel, with the options of the old "new"
        print "image=" kname
        for (i = start[b] + 1; i <= stop[b]; i++) {
          l = line[i]
          if (l ~ /^[[:space:]]*label[[:space:]]*=/)       { sub(/=.*/, "=" new, l) }
          else if (l ~ /^[[:space:]]*initrd[[:space:]]*=/) { sub(/=.*/, "=" iname, l) }
          if (l !~ /^[[:space:]]*$/) print l
        }
        print ""
      }
      for (i = start[b]; i <= stop[b]; i++) {
        l = line[i]
        if (b == nb && l ~ /^[[:space:]]*label[[:space:]]*=/) {
          # the old "new" gets its own short version as label: vmlinuz-737 -> 737
          k = line[start[b]]; sub(/^[^=]*=[[:space:]]*/, "", k); sub(/^vmlinuz-?/, "", k)
          if (k == "") k = "previous"
          if (k in used) k = k "-old"     # never two entries with one label
          sub(/=.*/, "=" k, l)
        }
        print l
      }
    }
    if (!nb) {
      # no "new" entry: add one at the end, global options apply
      print ""
      print "image=" kname
      print "        label=" new
      print "        initrd=" iname
      print "        read-only"
    }
  }' "$CONF" > "$CONF.tmp" && mv "$CONF.tmp" "$CONF" || { say "could not write $CONF"; exit 1; }

say "elynx.conf: \"$ELYNX_NEW\" is now $KNAME"
exit 0
