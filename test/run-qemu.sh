#!/bin/sh
# Boot elynx.efi in an invisible QEMU with UEFI firmware (OVMF).
# Nothing on the real machine is touched: the ESP is a scratch folder that
# QEMU shows to the guest as a read-only FAT disk.
#   [CONFNAME=elynx.conf] test/run-qemu.sh <workdir> <conf> [seconds] [file name ...]
# Serial output (firmware, elynx, kernel) ends up in <workdir>/serial.log
set -e
WORK=$1; CONF=$2; SECS=${3:-60}; shift 3 || true
[ -n "$WORK" ] && [ -f "$CONF" ] || { echo "usage: $0 workdir conf [secs] [files...]"; exit 2; }
HERE=$(cd "$(dirname "$0")/.." && pwd)
ESP=$WORK/esp
rm -rf "$ESP"; mkdir -p "$ESP/EFI/BOOT"
cp "$HERE/elynx.efi" "$ESP/EFI/BOOT/BOOTX64.EFI"
cp "$CONF" "$ESP/EFI/BOOT/${CONFNAME:-elilo.conf}"
while [ $# -ge 2 ]; do cp "$1" "$ESP/EFI/BOOT/$2"; shift 2; done
# KEEPVARS=1 keeps the firmware variables (NVRAM) from the previous run
[ -n "$KEEPVARS" ] && [ -f "$WORK/vars.fd" ] || cp /usr/share/qemu/edk2-i386-vars.fd "$WORK/vars.fd"
rm -f "$WORK/serial.log"
timeout "$SECS" qemu-system-x86_64 -enable-kvm -cpu host -m 2048 -machine q35 \
  -drive if=pflash,format=raw,unit=0,readonly=on,file=/usr/share/qemu/edk2-x86_64-code.fd \
  -drive if=pflash,format=raw,unit=1,file="$WORK/vars.fd" \
  -drive file=fat:"$ESP",format=raw,if=virtio,readonly=on \
  -display none -serial file:"$WORK/serial.log" -monitor none \
  -net none -no-reboot || true
