# elynx

A small UEFI boot loader for Linux: one `.efi`, one config, a menu or a
prompt, and a fallback to the last boot that worked.

It reads an existing `elilo.conf` unchanged, so coming from ELILO needs no
retyping. It is about 1700 lines of C, comments included, and does one thing: start Linux.

## Why

ELILO, the classic EFI loader that Slackware still ships, stopped changing in
2013. It builds everything for the kernel by hand: the boot parameters, the
memory map, the screen information. That worked for years, but new machines
and new kernels keep finding the gaps. One example that started elynx: on a
laptop whose firmware puts the screen above 4 GB (the GPU's memory window
sits there, as with "Above 4G decoding" / resizable BAR), ELILO passes only the lower 32 bits of
the screen address. The kernel is told its screen is at address 0, and a
current kernel stays on a black screen.

elynx does not build any of that. Every current kernel is also an EFI program
(the EFI stub), so elynx lets the firmware load it, gives it the command line
and hands over the initrd through the kernel's own interface. The kernel sets
up memory, screen and the rest itself, so new kernels need nothing new here.

## What it needs

- A 64-bit (x86_64) UEFI machine. No legacy BIOS boot, no 32-bit UEFI.
- A kernel built with the EFI stub (`CONFIG_EFI_STUB=y`). As far as we know
  all the big distributions build their kernels that way.
- Linux 5.8 or newer (the initrd hand-over, `LINUX_EFI_INITRD_MEDIA_GUID`).
- The kernels and initrds on the EFI system partition, next to `elynx.efi`,
  as with ELILO: the firmware can only read that FAT partition.
- Secure Boot off. elynx and the kernels are not signed (not yet).

CPU make, laptop or desktop, file system, dracut or mkinitrd: none of that
matters. Tested so far on Slackware64-current (kernels 7.3.x, an AMD laptop)
and in QEMU with OVMF.

## Install (Slackware, next to ELILO)

The safe way: elynx goes next to ELILO, is tried for exactly one boot, and only
then becomes the default. ELILO stays as it is the whole time.

1. Build it (needs gnu-efi, Slackware `d/gnu-efi`, gcc, binutils):

       make

2. As root, copy it next to ELILO:

       cp elynx.efi /boot/efi/EFI/Slackware/

3. Give it its own config (or skip this: it then reads `elilo.conf` as is):

       cp /boot/efi/EFI/Slackware/elilo.conf /boot/efi/EFI/Slackware/elynx.conf

   and add what you want to it (see the example below), e.g. `chooser=menu`
   and `fallback=last`. **Never put elynx's own keys into an `elilo.conf`
   that ELILO still reads: ELILO stops at keys it does not know.**

   | | only `elilo.conf` | own `elynx.conf` |
   |---|---|---|
   | entries, labels, `append`, `initrd`, `root`, `read-only` | yes | yes |
   | prompt, countdown, TAB, typed options | yes | yes |
   | `vga=` dropped | yes | yes |
   | menu (`chooser=menu`) | no: ELILO does not know `menu`* | yes |
   | fallback (`fallback=`) | no: ELILO does not know `fallback` | yes |
   | ELILO still reads the same file | yes | ELILO keeps its own |

   \* `chooser=textmenu` is ELILO's own key and elynx reads it as the menu
   too, but ELILO would then show its old text menu, which needs a hand-made
   screen file. With an `elynx.conf` that question does not come up.

4. For the fallback (optional, recommended): let the booted system say "I am
   up". Add these two lines at the end of `/etc/rc.d/rc.local`:

       V=/sys/firmware/efi/efivars/ElynxPending-ca97568a-c864-4723-bbf1-86075c08c311
       [ -e $V ] && chattr -i $V && rm -f $V

5. Make a firmware boot entry **without** putting it into the boot order
   (`-C`; use your disk and the partition number of the EFI partition):

       efibootmgr -C -d /dev/nvme0n1 -p 1 -L elynx -l '\EFI\Slackware\elynx.efi'

   It prints all entries; note the number of the new one, e.g. `Boot0007`.

6. Try it for one boot only:

       efibootmgr -n 0007
       reboot

   `BootNext` is used once and then deleted by the firmware. If anything goes
   wrong, switch off: the next start is your old loader again, nothing to undo.

7. When it works, make it the default and keep ELILO second. Use your own
   numbers from `efibootmgr` and keep the other entries (USB, network) after:

       efibootmgr -o 0007,0000,0001,0002

   Back to ELILO at any time: the same with `0000` first. If elynx itself
   cannot start, the firmware moves on to the next entry (ELILO) by itself;
   the firmware's boot menu at power-on also lists both.

## After a kernel update (Slackware)

Slackware's kernel packages run `geninitrd`, which builds the initrd and then
runs every executable `*.sh` in `/etc/geninitrd.d/post-install/`. elynx's hook
puts the new kernel in place there:

    cp tools/elynx-kernel-hook.sh /etc/geninitrd.d/post-install/elynx.sh
    chmod 755 /etc/geninitrd.d/post-install/elynx.sh

On every kernel install it copies `/boot/vmlinuz-<version>` and
`/boot/initrd-<version>.img` next to `elynx.efi` as `vmlinuz-738` and
`initrd-738.gz` (for 7.3.8), checked byte for byte. In `elynx.conf` the entry
labelled `new` becomes the new kernel with the same options, and the previous
one keeps its own entry, labelled by its version (`737`). A kernel already
listed is left alone, nothing is ever deleted, and a machine without an
`elynx.conf` is not touched. Settings in `/etc/default/elynx`: `ELYNX_DIR`
(default `/boot/efi/EFI/Slackware`), `ELYNX_NEW` (default `new`). It can also
be run by hand: `KERNEL_VERSION=7.3.8 /etc/geninitrd.d/post-install/elynx.sh`.

For a good initrd every time, give `geninitrd` your own `/etc/mkinitrd.conf`
(without it, Slackware guesses the options and adds LVM and RAID support).
Note: mkinitrd switches LVM and RAID on for *any* value there, even `"0"`;
leave them out to keep them off. Add `MICROCODE_ARCH=/boot/amd-ucode.img` (or
the Intel one) for early microcode.

On other distributions, copy the kernel and initrd to the EFI partition and
add an entry by hand, as with ELILO (a hook for them is not written yet).

## Example elynx.conf

    chooser=menu
    timeout=50
    default=new
    fallback=last
    image=vmlinuz-738
            label=new
            description="Linux 7.3.8"
            initrd=initrd-738.gz
            read-only
            append="root=/dev/nvme0n1p3"
    image=vmlinuz-737
            label=737
            initrd=initrd-737.gz
            read-only
            append="root=/dev/nvme0n1p3"

## Config

`elynx.conf` beside the `.efi` is read first, else an existing `elilo.conf`.
Keys: `image label initrd append root read-only literal description default
fallback prompt delay timeout message` (global or per image), as in ELILO.
`chooser` picks the menu (`menu`, or ELILO's name `textmenu`) or the prompt
(`simple`). `verbose debug legacy-free text-mode noedd30` are accepted and
ignored. `timeout` and `delay` are in tenths of a second.

Kernel command line, in the order ELILO used, so nothing looks different:
`BOOT_IMAGE=<kernel>  <append> root=<root> ro <words typed or edited at boot>`

`vga=` words are dropped from config options: the kernel's EFI stub never
reads them (the kernel would call them unknown and pass them to init).
Words typed or edited at boot are left alone.

## Menu

`chooser=menu` shows every entry with its label and description (else the
kernel file), the default marked `*`, and a countdown that the first key stops.

- Up/Down, PgUp/PgDn, Home/End: choose
- Enter: boot
- `e`: edit the options of the chosen entry for this one boot (Left/Right,
  Home/End, Del, Backspace; Enter boots, Esc goes back)
- `p`: the plain prompt

Notes (a boot that did not finish, config warnings) show above the list.

## Prompt

`chooser=simple` (ELILO's prompt): Enter boots the default, a label boots that
entry, extra words are added to its options, TAB lists the labels or shows one
label's command line, Esc clears the line. Any key stops the countdown. A
failed boot comes back to the prompt instead of resetting.

## Fallback

`fallback=last` boots the **last working** boot again when the previous one
never finished: exactly that kernel file, initrd and options, whatever the
config says now. New kernels get new file names, so this is the old one that
worked. `fallback=<label>` boots a fixed entry instead. Global, or per image
(the image's own wins). Without `fallback=` nothing is written to NVRAM.

How it knows (EFI variables, vendor GUID `ca97568a-c864-4723-bbf1-86075c08c311`):

- before each boot: `ElynxPending` (the label) and `ElynxBooted` (date, label,
  kernel, initrd, options);
- the booted system deletes `ElynxPending` once it is fully up (rc.local,
  Install step 4);
- next start, `ElynxPending` gone: `ElynxBooted` becomes `ElynxGood`. Still
  there: the boot failed, `ElynxGood` is offered as the entry `last-good` and
  made the default. Menu or prompt and countdown stay, so another choice is
  still possible.

A boot that fails inside elynx (file missing) is not counted. The firmware
watchdog is armed (5 minutes) just before the hand-over, so a hang while the
firmware is still in charge resets the machine.

## Test without touching the machine

`test/run-qemu.sh <workdir> <conf> [seconds] [file name ...]` boots the loader
in QEMU with UEFI firmware (OVMF), no window, serial log in
`<workdir>/serial.log`. The EFI partition is a scratch folder.
`KEEPVARS=1` keeps the firmware variables between runs (for the fallback).
`test/keys.py` types at the menu or prompt through QEMU's virtual keyboard
and takes screenshots.

## Licence

GPL-3.0-or-later (COPYING). Inspired by ELILO; see CREDITS.
