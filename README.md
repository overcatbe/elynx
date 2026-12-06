# slynxlilo (working name)

A small UEFI boot loader for Linux in the spirit of ELILO: one `.efi`, one
`elilo.conf`, one prompt. It reads an existing `elilo.conf` unchanged.

Unlike ELILO it does not build the kernel's boot parameters, memory map or
screen information itself. Every current kernel is also an EFI program (the
EFI stub, `CONFIG_EFI_STUB=y`), so slynxlilo lets the firmware load it, passes
the command line as its load options and hands over the initrd through the
kernel's own interface (LoadFile2, `LINUX_EFI_INITRD_MEDIA_GUID`, Linux 5.8+).
The kernel then does the rest itself, so new kernels need nothing new here.

## Config
`slynxlilo.conf` beside the `.efi` is read first, else `elilo.conf`.
Keys: `image label initrd append root read-only literal description default
prompt delay timeout message` (global or per image, as in ELILO).
`chooser verbose debug legacy-free text-mode noedd30` are accepted and ignored.

Kernel command line, same order as ELILO:
`BOOT_IMAGE=<kernel>  <append> root=<root> ro <words typed at the prompt>`

## Prompt
Enter boots the default, a label boots that entry, extra words are added to
its options, TAB lists the labels or shows one label's command line, Esc
clears the line. Any key stops the countdown. A failed boot comes back to
the prompt instead of resetting.

## Build
Needs gnu-efi (Slackware: `d/gnu-efi`), gcc, binutils: `make`.

## Test without touching the machine
`test/run-qemu.sh <workdir> <conf> [seconds] [file name ...]` boots the
loader in QEMU with UEFI firmware (OVMF), no window, serial log in
`<workdir>/serial.log`. The EFI partition is a scratch folder.

## Licence
GPL-3.0-or-later (COPYING). Modelled on ELILO 3.16 (GPL-2.0-or-later); see CREDITS.
