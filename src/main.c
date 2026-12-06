/*
 * slynxlilo - entry point.
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "slynxlilo.h"

static sl_conf_t *conf;

static VOID
wait_any_key(VOID)
{
	EFI_INPUT_KEY k;
	UINTN idx;

	Print(L"Press a key to return to the firmware.\n");
	uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &idx);
	uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &k);
}

/* slynxlilo.conf beside us wins, else elilo.conf */
static EFI_STATUS
load_conf(VOID)
{
	static const CHAR16 *names[] = { L"slynxlilo.conf", L"elilo.conf" };
	CHAR16 path[SL_PATH_MAX];
	VOID *text;
	UINTN size, i;
	EFI_STATUS st = EFI_NOT_FOUND;

	for (i = 0; i < sizeof names / sizeof names[0]; i++) {
		if (!sl_make_path(names[i], path, SL_PATH_MAX) || !sl_file_exists(path))
			continue;
		st = sl_read_file(path, &text, &size, FALSE);
		if (EFI_ERROR(st)) {
			Print(L"Cannot read %s: %r\n", path, st);
			return st;
		}
		st = sl_conf_parse(conf, text, size);
		FreePool(text);
		if (EFI_ERROR(st))
			Print(L"%s has no image= entries\n", path);
		return st;
	}
	Print(L"No slynxlilo.conf or elilo.conf in %s\n", sl_dir());
	return st;
}

static VOID
show_message(VOID)
{
	CHAR16 path[SL_PATH_MAX];
	CHAR8 *text;
	UINTN size, i;

	if (!conf->message[0] || !sl_make_path(conf->message, path, SL_PATH_MAX))
		return;
	if (EFI_ERROR(sl_read_file(path, (VOID **)&text, &size, FALSE)))
		return;
	for (i = 0; i < size; i++) {
		CHAR16 ch[2] = { (CHAR16)text[i], 0 };

		if (text[i] == '\n')
			Print(L"\r\n");
		else if (text[i] != '\r')
			Print(L"%s", ch);
	}
	FreePool(text);
}

/* called by gnu-efi's crt0 with the SysV convention (rdi, rsi): no EFIAPI */
EFI_STATUS
efi_main(EFI_HANDLE self, EFI_SYSTEM_TABLE *systab)
{
	static CHAR16 extra[SL_CMD_MAX], fname[SL_PATH_MAX];
	static CHAR16 kpath[SL_PATH_MAX], ipath[SL_PATH_MAX];
	static CHAR16 cmd[SL_CMD_MAX + SL_PATH_MAX];
	BOOLEAN after_error = FALSE;
	EFI_STATUS st;
	UINTN i;

	InitializeLib(self, systab);
	/* the boot manager arms a 5 minute watchdog; we may wait at the prompt */
	uefi_call_wrapper(BS->SetWatchdogTimer, 4, 0, 0, 0, NULL);

	Print(L"%s %s\n", SL_NAME, SL_VERSION);

	st = sl_fs_init(self);
	if (EFI_ERROR(st)) {
		Print(L"Cannot open the partition we started from: %r\n", st);
		wait_any_key();
		return st;
	}
	conf = AllocateZeroPool(sizeof *conf);
	if (!conf) {
		Print(L"Out of memory\n");
		wait_any_key();
		return EFI_OUT_OF_RESOURCES;
	}
	st = load_conf();
	if (EFI_ERROR(st)) {
		wait_any_key();
		return st;
	}
	for (i = 0; i < conf->nwarn; i++)
		Print(L"elilo.conf: %s\n", conf->warn[i]);
	show_message();

	for (;;) {
		INTN idx = sl_choose(conf, after_error, extra, SL_CMD_MAX,
		                     fname, SL_PATH_MAX);
		const CHAR16 *kname, *iname;

		after_error = TRUE;   /* from now on always ask, never count down */
		if (idx == SL_CHOOSE_FILE) {
			kname = fname;
			iname = conf->initrd;
		} else if (idx >= 0) {
			kname = conf->img[idx].kname;
			iname = conf->img[idx].initrd[0] ? conf->img[idx].initrd : conf->initrd;
		} else {
			Print(L"Nothing to boot\n");
			continue;
		}
		if (!sl_make_path(kname, kpath, SL_PATH_MAX) ||
		    (iname[0] && !sl_make_path(iname, ipath, SL_PATH_MAX))) {
			Print(L"Path too long\n");
			continue;
		}
		if (!iname[0])
			ipath[0] = 0;
		if (idx == SL_CHOOSE_FILE && !sl_file_exists(kpath)) {
			Print(L"No label or file \"%s\"\n", fname);
			continue;
		}
		if (!sl_conf_cmdline(conf, idx, kpath, extra, cmd, SL_CMD_MAX + SL_PATH_MAX)) {
			Print(L"Command line too long\n");
			continue;
		}
		sl_boot(self, kpath, ipath, cmd);
		/* only here when it failed: back to the prompt */
	}
}
