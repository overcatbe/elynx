/*
 * elynx - entry point.
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "elynx.h"

static el_conf_t *conf;

static VOID
wait_any_key(VOID)
{
	EFI_INPUT_KEY k;
	UINTN idx;

	Print(L"Press a key to return to the firmware.\n");
	uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &idx);
	uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &k);
}

static VOID
wait_key_only(VOID)
{
	EFI_INPUT_KEY k;

	while (EFI_ERROR(el_get_key(0, &k)))
		;
}

/* elynx.conf beside us wins, else elilo.conf */
static EFI_STATUS
load_conf(VOID)
{
	static const CHAR16 *names[] = { L"elynx.conf", L"elilo.conf" };
	CHAR16 path[EL_PATH_MAX];
	VOID *text;
	UINTN size, i;
	EFI_STATUS st = EFI_NOT_FOUND;

	for (i = 0; i < sizeof names / sizeof names[0]; i++) {
		if (!el_make_path(names[i], path, EL_PATH_MAX) || !el_file_exists(path))
			continue;
		st = el_read_file(path, &text, &size, FALSE);
		if (EFI_ERROR(st)) {
			Print(L"Cannot read %s: %r\n", path, st);
			return st;
		}
		st = el_conf_parse(conf, text, size);
		FreePool(text);
		if (EFI_ERROR(st))
			Print(L"%s has no image= entries\n", path);
		return st;
	}
	Print(L"No elynx.conf or elilo.conf in %s\n", el_dir());
	return st;
}

static VOID
show_message(VOID)
{
	CHAR16 path[EL_PATH_MAX];
	CHAR8 *text;
	UINTN size, i;

	if (!conf->message[0] || !el_make_path(conf->message, path, EL_PATH_MAX))
		return;
	if (EFI_ERROR(el_read_file(path, (VOID **)&text, &size, FALSE)))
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

static const CHAR16 *
base_name(const CHAR16 *p)
{
	const CHAR16 *b = p;

	for (; *p; p++)
		if (*p == L'\\')
			b = p + 1;
	return b;
}

/*
 * ElynxPending gone   = the last boot was confirmed by the system: what was
 *                       booted becomes the last working one (ElynxGood).
 * ElynxPending there  = the last boot never finished.  fallback=last boots
 *                       the last working one (same kernel, initrd, options);
 *                       fallback=<label> boots that entry.  The prompt and
 *                       countdown stay, so another choice is still possible.
 */
static VOID
check_last_boot(VOID)
{
	static CHAR16 last[EL_LABEL_MAX];
	static el_rec_t good;
	const CHAR16 *fb;
	INTN i;

	if (!el_pending_get(last, EL_LABEL_MAX)) {
		el_booted_confirm();
		return;
	}
	/* it failed: forget it, it must never become the "good" one */
	el_pending_clear();
	el_booted_clear();

	fb = el_conf_fallback(conf, last);
	if (!el_icmp(fb, L"last")) {
		if (!el_good_get(&good)) {
			SPrint(conf->notice, sizeof conf->notice, L"The last boot of \"%s\" did not finish (no working boot known yet).", last);
			return;
		}
		if (!el_file_exists(good.kpath) || (good.ipath[0] && !el_file_exists(good.ipath))) {
			SPrint(conf->notice, sizeof conf->notice, L"The last boot of \"%s\" did not finish; the last working one (%s) is gone.",
			      last, base_name(good.kpath));
			return;
		}
		i = el_conf_add_last_good(conf, &good);
		if (i < 0)
			return;
		SPrint(conf->notice, sizeof conf->notice, L"The last boot of \"%s\" did not finish: starting the last working one "
		       L"(%s, %s, label \"last-good\").", last, base_name(good.kpath), good.date);
		el_cpy(conf->deflabel, EL_LABEL_MAX, L"last-good");
		return;
	}
	if (!fb[0] || el_conf_find(conf, fb) < 0) {
		SPrint(conf->notice, sizeof conf->notice, L"The last boot of \"%s\" did not finish (no fallback set).", last);
		return;
	}
	SPrint(conf->notice, sizeof conf->notice, L"The last boot of \"%s\" did not finish: falling back to \"%s\".", last, fb);
	el_cpy(conf->deflabel, EL_LABEL_MAX, fb);
}

/* called by gnu-efi's crt0 with the SysV convention (rdi, rsi): no EFIAPI */
EFI_STATUS
efi_main(EFI_HANDLE self, EFI_SYSTEM_TABLE *systab)
{
	static CHAR16 extra[EL_CMD_MAX], fname[EL_PATH_MAX];
	static CHAR16 kpath[EL_PATH_MAX], ipath[EL_PATH_MAX];
	static CHAR16 cmd[EL_CMD_MAX + EL_PATH_MAX], edited[EL_CMD_MAX + EL_PATH_MAX];
	BOOLEAN after_error = FALSE;
	EFI_STATUS st;
	UINTN i;

	InitializeLib(self, systab);
	/* the boot manager arms a 5 minute watchdog; we may wait at the prompt */
	uefi_call_wrapper(BS->SetWatchdogTimer, 4, 0, 0, 0, NULL);

	Print(L"%s %s\n", EL_NAME, EL_VERSION);

	st = el_fs_init(self);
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
	check_last_boot();
	if (!conf->menu) {
		for (i = 0; i < conf->nwarn; i++)
			Print(L"config: %s\n", conf->warn[i]);
		if (conf->notice[0])
			Print(L"%s\n", conf->notice);
		show_message();
	}

	for (;;) {
		INTN idx;

		edited[0] = 0;
		if (conf->menu)
			idx = el_menu(conf, after_error, edited, EL_CMD_MAX + EL_PATH_MAX,
			              extra, EL_CMD_MAX, fname, EL_PATH_MAX);
		else
			idx = el_choose(conf, after_error, extra, EL_CMD_MAX, fname, EL_PATH_MAX);
		const CHAR16 *kname, *iname, *label;

		after_error = TRUE;   /* from now on always ask, never count down */
		if (idx == EL_CHOOSE_FILE) {
			kname = fname;
			iname = conf->initrd;
		} else if (idx >= 0) {
			kname = conf->img[idx].kname;
			iname = conf->img[idx].initrd[0] ? conf->img[idx].initrd : conf->initrd;
		} else {
			Print(L"Nothing to boot\n");
			continue;
		}
		if (!el_make_path(kname, kpath, EL_PATH_MAX) ||
		    (iname[0] && !el_make_path(iname, ipath, EL_PATH_MAX))) {
			Print(L"Path too long\n");
			continue;
		}
		if (!iname[0])
			ipath[0] = 0;
		if (idx == EL_CHOOSE_FILE && !el_file_exists(kpath)) {
			Print(L"No label or file \"%s\"\n", fname);
			continue;
		}
		if (edited[0]) {
			/* options edited in the menu: exactly those, for this boot */
			if (!el_cpy(cmd, EL_CMD_MAX + EL_PATH_MAX, L"BOOT_IMAGE=") ||
			    !el_cat(cmd, EL_CMD_MAX + EL_PATH_MAX, kpath) ||
			    !el_cat(cmd, EL_CMD_MAX + EL_PATH_MAX, L"  ") ||
			    !el_cat(cmd, EL_CMD_MAX + EL_PATH_MAX, edited)) {
				Print(L"Command line too long\n");
				continue;
			}
		} else if (!el_conf_cmdline(conf, idx, kpath, extra, cmd, EL_CMD_MAX + EL_PATH_MAX)) {
			Print(L"Command line too long\n");
			continue;
		}
		/* remember what we boot: if it never finishes, the next start knows */
		label = idx >= 0 ? conf->img[idx].label : fname;
		if (el_conf_fallback(conf, label)[0]) {
			/* the options without "BOOT_IMAGE=<kernel> ", as a literal */
			static CHAR16 opts[EL_CMD_MAX + EL_PATH_MAX];

			el_cpy(opts, EL_CMD_MAX + EL_PATH_MAX, cmd + 11 + el_len(kpath));
			el_trim(opts);
			el_booted_set(label, kpath, ipath, opts);
			el_pending_set(label);
		}
		el_boot(self, kpath, ipath, cmd);
		/* only here when it failed inside elynx: not a hang, forget it */
		el_pending_clear();
		el_booted_clear();
		if (conf->menu) {
			Print(L"Press a key to go back to the menu.\n");
			wait_key_only();
		}
	}
}
