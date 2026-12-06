/*
 * elynx - the boot prompt: Enter = default, a label = that entry, extra
 * words are added to its options, TAB lists labels or shows a command line.
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "elynx.h"

#define LINE_MAX 1024

/* Wait for a key, at most `tenths` (0 = forever). EFI_TIMEOUT if none came. */
EFI_STATUS
el_get_key(UINTN tenths, EFI_INPUT_KEY *k)
{
	EFI_EVENT ev[2];
	UINTN n = 1, idx;
	EFI_STATUS st;

	for (;;) {
		st = uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, k);
		if (st == EFI_SUCCESS)
			return st;
		ev[0] = ST->ConIn->WaitForKey;
		n = 1;
		if (tenths) {
			st = uefi_call_wrapper(BS->CreateEvent, 5, EVT_TIMER, 0, NULL, NULL, &ev[1]);
			if (EFI_ERROR(st))
				return st;
			/* timer unit is 100 ns: one tenth of a second = 1 000 000 */
			uefi_call_wrapper(BS->SetTimer, 3, ev[1], TimerRelative,
			                  (UINT64)tenths * 1000000ULL);
			n = 2;
		}
		st = uefi_call_wrapper(BS->WaitForEvent, 3, n, ev, &idx);
		if (n == 2)
			uefi_call_wrapper(BS->CloseEvent, 1, ev[1]);
		if (EFI_ERROR(st))
			return st;
		if (n == 2 && idx == 1)
			return EFI_TIMEOUT;
		tenths = 0;   /* a key arrived; read it in the next round */
	}
}

static VOID
list_labels(const el_conf_t *c)
{
	INTN d = el_conf_default(c);
	UINTN i;

	Print(L"\n");
	if (d >= 0)
		Print(L"%s ", c->img[d].label);
	for (i = 0; i < c->nimg; i++)
		if ((INTN)i != d)
			Print(L"%s ", c->img[i].label);
	Print(L"  (or a kernel file name)\n");
}

static VOID
show_label(const el_conf_t *c, const CHAR16 *word)
{
	static CHAR16 kpath[EL_PATH_MAX], cmd[EL_CMD_MAX + EL_PATH_MAX];
	INTN i = el_conf_find(c, word);

	Print(L"\n");
	if (i < 0) {
		Print(L"no label \"%s\"\n", word);
		return;
	}
	if (c->img[i].desc[0])
		Print(L"desc   : %s\n", c->img[i].desc);
	if (!el_make_path(c->img[i].kname, kpath, EL_PATH_MAX) ||
	    !el_conf_cmdline(c, i, kpath, NULL, cmd, EL_CMD_MAX + EL_PATH_MAX)) {
		Print(L"cmdline: (too long)\n");
		return;
	}
	Print(L"cmdline: %s\n", cmd);
	if (c->img[i].initrd[0] || c->initrd[0])
		Print(L"initrd : %s\n", c->img[i].initrd[0] ? c->img[i].initrd : c->initrd);
}

/* split "label rest of words" */
static VOID
split(CHAR16 *line, CHAR16 *first, UINTN fcap, CHAR16 *rest, UINTN rcap)
{
	UINTN i = 0, f = 0;

	el_trim(line);
	while (line[i] && line[i] != L' ' && line[i] != L'\t') {
		if (f < fcap - 1)
			first[f++] = line[i];
		i++;
	}
	first[f] = 0;
	el_cpy(rest, rcap, line + i);
	el_trim(rest);
}

/*
 * Returns the image index to boot, or EL_CHOOSE_FILE with fname set when
 * the first word is not a label (it is then tried as a kernel file name).
 * after_error: a boot just failed: always ask, never count down.
 */
INTN
el_choose(const el_conf_t *c, BOOLEAN after_error,
          CHAR16 *extra, UINTN extracap, CHAR16 *fname, UINTN fnamecap)
{
	static CHAR16 line[LINE_MAX];
	CHAR16 first[EL_PATH_MAX];
	EFI_INPUT_KEY k;
	UINTN len = 0, wait;
	BOOLEAN have_key = FALSE;
	EFI_STATUS st;
	INTN idx;

	extra[0] = fname[0] = 0;

	if (!after_error && !c->prompt) {
		/* no prompt: wait `delay` for any key, else boot the default */
		if (!c->delay || el_get_key(c->delay, &k) == EFI_TIMEOUT)
			return el_conf_default(c);
		have_key = TRUE;
	}

	wait = (after_error || have_key) ? 0 : c->timeout;
	for (;;) {
		line[0] = 0;
		len = 0;
		Print(L"%s boot: ", EL_NAME);
		for (;;) {
			if (have_key) {
				have_key = FALSE;
				st = EFI_SUCCESS;
			} else {
				st = el_get_key(wait, &k);
			}
			if (st == EFI_TIMEOUT) {
				idx = el_conf_default(c);
				Print(L"%s\n", idx >= 0 ? c->img[idx].label : L"");
				return idx;
			}
			if (EFI_ERROR(st))
				continue;
			wait = 0;   /* the first key stops the countdown for good */

			if (k.UnicodeChar == CHAR_CARRIAGE_RETURN ||
			    k.UnicodeChar == CHAR_LINEFEED) {
				Print(L"\n");
				break;
			}
			if (k.UnicodeChar == CHAR_BACKSPACE) {
				if (len) {
					line[--len] = 0;
					Print(L"\b \b");
				}
				continue;
			}
			if (k.ScanCode == SCAN_ESC) {
				while (len) {
					line[--len] = 0;
					Print(L"\b \b");
				}
				continue;
			}
			if (k.UnicodeChar == CHAR_TAB) {
				CHAR16 rest[8];

				split(line, first, EL_PATH_MAX, rest, 8);
				if (first[0])
					show_label(c, first);
				else
					list_labels(c);
				Print(L"%s boot: %s", EL_NAME, line);
				len = el_len(line);
				continue;
			}
			if (k.UnicodeChar >= 0x20 && len < LINE_MAX - 1) {
				CHAR16 echo[2] = { k.UnicodeChar, 0 };

				line[len++] = k.UnicodeChar;
				line[len] = 0;
				Print(L"%s", echo);
			}
		}

		split(line, first, EL_PATH_MAX, extra, extracap);
		if (!first[0])
			return el_conf_default(c);
		idx = el_conf_find(c, first);
		if (idx >= 0)
			return idx;
		el_cpy(fname, fnamecap, first);
		return EL_CHOOSE_FILE;
	}
}
