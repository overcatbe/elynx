# elynx

A small UEFI boot loader for Linux: one `.efi`, one config, one prompt.
It also reads an existing `elilo.conf` unchanged, so switching is easy.

elynx does not build the kernel's boot parameters, memory map or
screen information itself. Every current kernel is also an EFI program (the
EFI stub, `CONFIG_EFI_STUB=y`), so elynx lets the firmware load it, passes
the command line as its load options and hands over the initrd through the
kernel's own interface (LoadFile2, `LINUX_EFI_INITRD_MEDIA_GUID`, Linux 5.8+).
The kernel then does the rest itself, so new kernels need nothing new here.

## Config
`elynx.conf` beside the `.efi` is read first, else an existing `elilo.conf`.
Keys: `image label initrd append root read-only literal description default
fallback prompt delay timeout message` (global or per image).
`chooser` picks menu or prompt; `verbose debug legacy-free text-mode noedd30`
are accepted and ignored.

Kernel command line (the order ELILO used, so nothing looks different):
`BOOT_IMAGE=<kernel>  <append> root=<root> ro <words typed at the prompt>`

## Fallback
`fallback=last` boots the **last working** boot again when the previous
one never finished: exactly that kernel file, initrd and options, whatever
the config says now (new kernels get new file names, so this is the old
one that worked). `fallback=<label>` boots a fixed entry instead. Global,
or per image (the image's own wins). Without `fallback=` nothing is
written to NVRAM.

How it knows (EFI variables, vendor GUID ca97568a-c864-4723-bbf1-86075c08c311):
- before each boot: `ElynxPending` (the label) and `ElynxBooted` (date,
  label, kernel, initrd, options);
- the system deletes `ElynxPending` once it is fully up (rc.local, below);
- next start, `ElynxPending` gone: `ElynxBooted` becomes `ElynxGood`;
  still there: the boot failed, `ElynxGood` is offered as the entry
  `last-good` and made the default. Prompt and countdown stay.
A boot that fails inside elynx (file missing) is not counted. The watchdog
is armed (5 minutes) just before the hand-over, so a hang while the
firmware is still in charge resets the machine.

Put `fallback=` in `elynx.conf`, never in an `elilo.conf` that ELILO still
reads: ELILO stops at keys it does not know.

The system side, last line of `/etc/rc.d/rc.local` (Slackware):

    V=/sys/firmware/efi/efivars/ElynxPending-ca97568a-c864-4723-bbf1-86075c08c311
    [ -e $V ] && chattr -i $V && rm -f $V

## Menu
`chooser=menu` (or ELILO's name `textmenu`) shows a menu: every entry with
its label and description (else the kernel file), the default marked `*`,
a countdown (`timeout`, else `delay`, in tenths) that the first key stops.
Up/Down, PgUp/PgDn, Home/End choose, Enter boots, `e` edits the options of
the chosen entry for this one boot (Left/Right, Home/End, Del, Backspace;
Enter boots, Esc goes back), `p` switches to the prompt. Notes (a boot that
did not finish, config warnings) show above the list. `chooser=simple`
keeps the plain prompt.

`vga=` words are dropped from config options: the kernel's EFI stub never
reads them (the kernel would call them unknown and pass them to init).
Words typed or edited at boot are left alone.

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
GPL-3.0-or-later (COPYING). Inspired by ELILO; see CREDITS.
