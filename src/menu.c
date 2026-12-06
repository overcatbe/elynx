/*
 * elynx - the boot menu: arrows to choose, a visible countdown, "e" to edit
 * the options of one boot, "p" for the plain prompt.
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "elynx.h"

#define A_TEXT   (EFI_LIGHTGRAY | EFI_BACKGROUND_BLACK)
#define A_DIM    (EFI_DARKGRAY | EFI_BACKGROUND_BLACK)
#define A_TITLE  (EFI_WHITE | EFI_BACKGROUND_BLACK)
#define A_SEL    (EFI_BLACK | EFI_BACKGROUND_LIGHTGRAY)
#define A_NOTE   (EFI_YELLOW | EFI_BACKGROUND_BLACK)

static UINTN cols = 80, rows = 25;

static VOID
attr(UINTN a)
{
	uefi_call_wrapper(ST->ConOut->SetAttribute, 2, ST->ConOut, a);
}

static VOID
at(UINTN col, UINTN row)
{
	uefi_call_wrapper(ST->ConOut->SetCursorPosition, 3, ST->ConOut, col, row);
}

static VOID
cursor(BOOLEAN on)
{
	uefi_call_wrapper(ST->ConOut->EnableCursor, 2, ST->ConOut, on);
}

/* text at (col,row), cut or padded to exactly `width` columns */
static VOID
put(UINTN col, UINTN row, UINTN width, const CHAR16 *text, UINTN a)
{
	static CHAR16 line[512];
	UINTN i = 0, n = el_len(text);

	if (width > 511)
		width = 511;
	for (; i < width; i++)
		line[i] = i < n ? text[i] : L' ';
	line[width] = 0;
	if (n > width && width > 1)
		line[width - 1] = L'>';
	attr(a);
	at(col, row);
	Print(L"%s", line);
}

static VOID
screen_size(VOID)
{
	UINTN c, r;

	if (!EFI_ERROR(uefi_call_wrapper(ST->ConOut->QueryMode, 4, ST->ConOut,
	                                 ST->ConOut->Mode->Mode, &c, &r)) && c >= 40 && r >= 12) {
		cols = c;
		rows = r;
	}
}

/* the options of entry i, as they would go to the kernel, without BOOT_IMAGE= */
static BOOLEAN
entry_opts(const el_conf_t *c, INTN i, CHAR16 *out, UINTN cap)
{
	static CHAR16 kpath[EL_PATH_MAX], cmd[EL_CMD_MAX + EL_PATH_MAX];

	if (!el_make_path(c->img[i].kname, kpath, EL_PATH_MAX) ||
	    !el_conf_cmdline(c, i, kpath, NULL, cmd, EL_CMD_MAX + EL_PATH_MAX))
		return FALSE;
	if (!el_cpy(out, cap, cmd + 11 + el_len(kpath)))
		return FALSE;
	el_trim(out);
	return TRUE;
}

/*
 * One-line editor at `row`, scrolling sideways.  TRUE = Enter, FALSE = Esc.
 */
static BOOLEAN
edit_line(UINTN row, CHAR16 *buf, UINTN cap)
{
	UINTN len = el_len(buf), pos = len, left = 0, width = cols - 2, i;
	EFI_INPUT_KEY k;

	cursor(TRUE);
	for (;;) {
		static CHAR16 view[512];

		if (pos < left)
			left = pos;
		if (pos >= left + width)
			left = pos - width + 1;
		for (i = 0; i < width && i < 511; i++)
			view[i] = left + i < len ? buf[left + i] : L' ';
		view[i] = 0;
		attr(A_SEL);
		at(1, row);
		Print(L"%s", view);
		at(1 + pos - left, row);

		if (EFI_ERROR(el_get_key(0, &k)))
			continue;
		if (k.UnicodeChar == CHAR_CARRIAGE_RETURN || k.UnicodeChar == CHAR_LINEFEED) {
			cursor(FALSE);
			return TRUE;
		}
		if (k.ScanCode == SCAN_ESC) {
			cursor(FALSE);
			return FALSE;
		}
		if (k.ScanCode == SCAN_LEFT && pos)
			pos--;
		else if (k.ScanCode == SCAN_RIGHT && pos < len)
			pos++;
		else if (k.ScanCode == SCAN_HOME)
			pos = 0;
		else if (k.ScanCode == SCAN_END)
			pos = len;
		else if ((k.ScanCode == SCAN_DELETE && pos < len) ||
		         (k.UnicodeChar == CHAR_BACKSPACE && pos)) {
			if (k.UnicodeChar == CHAR_BACKSPACE)
				pos--;
			for (i = pos; i < len; i++)
				buf[i] = buf[i + 1];
			len--;
		} else if (k.UnicodeChar >= 0x20 && len + 1 < cap) {
			for (i = len + 1; i > pos; i--)
				buf[i] = buf[i - 1];
			buf[pos++] = k.UnicodeChar;
			len++;
		}
	}
}

static VOID
draw(const el_conf_t *c, INTN sel, INTN top, UINTN list_rows, INTN def)
{
	CHAR16 line[512];
	UINTN r = 0, i;
	INTN n;

	attr(A_TEXT);
	uefi_call_wrapper(ST->ConOut->ClearScreen, 1, ST->ConOut);
	SPrint(line, sizeof line, L"%s %s", EL_NAME, EL_VERSION);
	put(1, r++, cols - 2, line, A_TITLE);
	r++;
	if (c->notice[0])
		put(1, r++, cols - 2, c->notice, A_NOTE);
	for (i = 0; i < c->nwarn && i < 3; i++) {
		SPrint(line, sizeof line, L"config: %s", c->warn[i]);
		put(1, r++, cols - 2, line, A_NOTE);
	}
	if (c->notice[0] || c->nwarn)
		r++;

	for (n = top; n < (INTN)c->nimg && n < top + (INTN)list_rows; n++) {
		const el_image_t *im = &c->img[n];
		const CHAR16 *what = im->desc[0] ? im->desc : im->kname;

		/* gnu-efi's SPrint has no %-16s: pad the label by hand */
		{
			UINTN l = el_len(im->label), j;

			line[0] = L' ';
			line[1] = n == def ? L'*' : L' ';
			line[2] = L' ';
			for (j = 0; j < 16; j++)
				line[3 + j] = j < l ? im->label[j] : L' ';
			line[19] = L' ';
			line[20] = 0;
			el_cat(line, 512, what);
		}
		put(1, r++, cols - 2, line, n == sel ? A_SEL : A_TEXT);
	}
	if (top > 0)
		put(cols - 4, 2 + (c->notice[0] ? 1 : 0), 3, L" ^ ", A_DIM);
	if (top + (INTN)list_rows < (INTN)c->nimg)
		put(cols - 4, r - 1, 3, L" v ", A_DIM);

	put(1, rows - 2, cols - 2,
	    L"Up/Down choose   Enter boot   e edit options   p prompt", A_DIM);
}

static VOID
draw_countdown(UINTN tenths, const el_conf_t *c, INTN def)
{
	CHAR16 line[128];

	if (tenths)
		SPrint(line, sizeof line, L"Booting %s in %d s", def >= 0 ? c->img[def].label : L"",
		       (INTN)((tenths + 9) / 10));
	else
		line[0] = 0;
	put(1, rows - 3, cols - 2, line, A_TEXT);
}

INTN
el_menu(el_conf_t *c, BOOLEAN after_error, CHAR16 *opts, UINTN optscap,
        CHAR16 *extra, UINTN extracap, CHAR16 *fname, UINTN fnamecap)
{
	INTN def = el_conf_default(c), sel = def < 0 ? 0 : def, top = 0;
	UINTN head, list_rows, left;
	EFI_INPUT_KEY k;
	EFI_STATUS st;

	opts[0] = extra[0] = fname[0] = 0;
	if (!c->nimg)
		return -1;
	screen_size();
	cursor(FALSE);
	head = 2 + (c->notice[0] ? 1 : 0) + (c->nwarn < 3 ? c->nwarn : 3) +
	       ((c->notice[0] || c->nwarn) ? 1 : 0);
	list_rows = rows > head + 4 ? rows - head - 4 : 1;
	left = after_error ? 0 : (c->timeout ? c->timeout : c->delay);

	for (;;) {
		if (sel < top)
			top = sel;
		if (sel >= top + (INTN)list_rows)
			top = sel - (INTN)list_rows + 1;
		draw(c, sel, top, list_rows, def);
		draw_countdown(left, c, def);

		/* one tick of the countdown is a second; any key ends it */
		st = el_get_key(left ? (left < 10 ? left : 10) : 0, &k);
		if (st == EFI_TIMEOUT) {
			left = left > 10 ? left - 10 : 0;
			if (!left) {
				attr(A_TEXT);
				uefi_call_wrapper(ST->ConOut->ClearScreen, 1, ST->ConOut);
				return def;
			}
			continue;
		}
		if (EFI_ERROR(st))
			continue;
		if (left) {
			left = 0;
			draw_countdown(0, c, def);   /* a key ends the countdown: say so */
		}

		if (k.ScanCode == SCAN_UP && sel > 0)
			sel--;
		else if (k.ScanCode == SCAN_DOWN && sel + 1 < (INTN)c->nimg)
			sel++;
		else if (k.ScanCode == SCAN_PAGE_UP)
			sel = sel > (INTN)list_rows ? sel - (INTN)list_rows : 0;
		else if (k.ScanCode == SCAN_PAGE_DOWN)
			sel = sel + (INTN)list_rows < (INTN)c->nimg ? sel + (INTN)list_rows
			                                             : (INTN)c->nimg - 1;
		else if (k.ScanCode == SCAN_HOME)
			sel = 0;
		else if (k.ScanCode == SCAN_END)
			sel = (INTN)c->nimg - 1;
		else if (k.UnicodeChar == CHAR_CARRIAGE_RETURN || k.UnicodeChar == CHAR_LINEFEED) {
			attr(A_TEXT);
			uefi_call_wrapper(ST->ConOut->ClearScreen, 1, ST->ConOut);
			return sel;
		} else if (k.UnicodeChar == L'e' || k.UnicodeChar == L'E') {
			if (!entry_opts(c, sel, opts, optscap))
				continue;
			put(1, rows - 5, cols - 2, L"Options for this boot (Enter boot, Esc back):", A_TEXT);
			if (edit_line(rows - 4, opts, optscap)) {
				attr(A_TEXT);
				uefi_call_wrapper(ST->ConOut->ClearScreen, 1, ST->ConOut);
				return sel;
			}
			opts[0] = 0;
		} else if (k.UnicodeChar == L'p' || k.UnicodeChar == L'P') {
			attr(A_TEXT);
			uefi_call_wrapper(ST->ConOut->ClearScreen, 1, ST->ConOut);
			cursor(TRUE);
			return el_choose(c, TRUE, extra, extracap, fname, fnamecap);
		}
	}
}
