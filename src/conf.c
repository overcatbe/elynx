/*
 * elynx - reads elynx.conf, or an existing elilo.conf (same keys).
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "elynx.h"

static VOID
warn(el_conf_t *c, const CHAR16 *what, const CHAR16 *key)
{
	if (c->nwarn >= EL_WARN_MAX)
		return;
	el_cpy(c->warn[c->nwarn], 96, what);
	el_cat(c->warn[c->nwarn], 96, key);
	c->nwarn++;
}

static UINTN
number(const CHAR16 *s)
{
	UINTN n = 0;

	while (*s >= L'0' && *s <= L'9')
		n = n * 10 + (UINTN)(*s++ - L'0');
	return n;
}

static BOOLEAN
is_space(CHAR8 ch)
{
	return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

static BOOLEAN
is_keych(CHAR8 ch)
{
	return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
	       (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
}

/*
 * vga= is for the old BIOS boot path: the kernel's EFI stub never reads it,
 * the kernel calls it unknown and hands it to init.  Dropped from config
 * options (an elilo.conf usually has it); words typed at boot are left alone.
 */
static VOID
drop_vga(CHAR16 *s)
{
	CHAR16 *r = s, *w = s;

	while (*r) {
		CHAR16 *word = r;
		BOOLEAN vga;

		while (*r == L' ')
			r++;
		word = r;
		while (*r && *r != L' ')
			r++;
		vga = (r - word >= 4 && word[0] == L'v' && word[1] == L'g' &&
		       word[2] == L'a' && word[3] == L'=');
		if (!vga && r > word) {
			if (w != s)
				*w++ = L' ';
			while (word < r)
				*w++ = *word++;
		}
	}
	*w = 0;
}

/* store a value, complain once if it is too long */
static VOID
put(el_conf_t *c, CHAR16 *dst, UINTN cap, const CHAR16 *val, const CHAR16 *key)
{
	if (!el_cpy(dst, cap, val))
		warn(c, L"value too long: ", key);
}

static VOID
set(el_conf_t *c, const CHAR16 *key, const CHAR16 *val, BOOLEAN has_val)
{
	el_image_t *im = c->nimg ? &c->img[c->nimg - 1] : NULL;

	if (!el_icmp(key, L"image")) {
		if (c->nimg >= EL_IMAGES_MAX) {
			warn(c, L"too many images, ignored: ", val);
			return;
		}
		im = &c->img[c->nimg++];
		ZeroMem(im, sizeof *im);
		put(c, im->kname, EL_PATH_MAX, val, key);
		el_cpy(im->label, EL_LABEL_MAX, val);   /* no label: the file name is the label */
		return;
	}
	/* per image, or global before the first image= */
	if (!el_icmp(key, L"label")) {
		if (im) put(c, im->label, EL_LABEL_MAX, val, key);
		else warn(c, L"label outside an image: ", val);
	} else if (!el_icmp(key, L"fallback")) {
		put(c, im ? im->fallback : c->fallback, EL_LABEL_MAX, val, key);
	} else if (!el_icmp(key, L"description")) {
		if (im) put(c, im->desc, 128, val, key);
	} else if (!el_icmp(key, L"initrd")) {
		put(c, im ? im->initrd : c->initrd, EL_PATH_MAX, val, key);
	} else if (!el_icmp(key, L"append")) {
		put(c, im ? im->append : c->append, EL_CMD_MAX, val, key);
		drop_vga(im ? im->append : c->append);
	} else if (!el_icmp(key, L"root")) {
		put(c, im ? im->root : c->root, EL_PATH_MAX, val, key);
	} else if (!el_icmp(key, L"read-only")) {
		if (im) im->readonly = TRUE;
		else c->readonly = TRUE;
	} else if (!el_icmp(key, L"literal")) {
		if (im) {
			put(c, im->literal, EL_CMD_MAX, val, key);
			drop_vga(im->literal);
			im->has_literal = TRUE;
		}
	} else if (!el_icmp(key, L"default")) {
		put(c, c->deflabel, EL_LABEL_MAX, val, key);
	} else if (!el_icmp(key, L"prompt")) {
		c->prompt = TRUE;
	} else if (!el_icmp(key, L"delay")) {
		c->delay = number(val);
	} else if (!el_icmp(key, L"timeout")) {
		c->timeout = number(val);
	} else if (!el_icmp(key, L"message")) {
		put(c, c->message, EL_PATH_MAX, val, key);
	} else if (!el_icmp(key, L"chooser")) {
		c->menu = !el_icmp(val, L"menu") || !el_icmp(val, L"textmenu");
	} else if (!el_icmp(key, L"verbose") ||
	           !el_icmp(key, L"debug") || !el_icmp(key, L"legacy-free") ||
	           !el_icmp(key, L"text-mode") || !el_icmp(key, L"noedd30")) {
		/* elilo options with no meaning here: accepted silently */
	} else {
		warn(c, L"ignored: ", key);
	}
	(void)has_val;
}

/*
 * elilo.conf: key or key=value, value maybe "quoted", '#' starts a comment
 * outside quotes, several pairs per line allowed.
 */
EFI_STATUS
el_conf_parse(el_conf_t *c, const CHAR8 *t, UINTN n)
{
	static CHAR16 key[32], val[EL_CMD_MAX];
	UINTN i = 0;

	while (i < n) {
		UINTN k = 0, v = 0;
		BOOLEAN has_val = FALSE;

		while (i < n && is_space(t[i]))
			i++;
		if (i >= n)
			break;
		if (t[i] == '#') {
			while (i < n && t[i] != '\n')
				i++;
			continue;
		}
		if (!is_keych(t[i])) {
			i++;            /* stray character: skip */
			continue;
		}
		while (i < n && is_keych(t[i])) {
			if (k < 31)
				key[k++] = (CHAR16)t[i];
			i++;
		}
		key[k] = 0;
		while (i < n && (t[i] == ' ' || t[i] == '\t'))
			i++;
		if (i < n && t[i] == '=') {
			has_val = TRUE;
			i++;
			while (i < n && (t[i] == ' ' || t[i] == '\t'))
				i++;
			if (i < n && t[i] == '"') {
				i++;
				while (i < n && t[i] != '"' && t[i] != '\n') {
					if (v < EL_CMD_MAX - 1)
						val[v++] = (CHAR16)t[i];
					i++;
				}
				if (i < n && t[i] == '"')
					i++;
			} else {
				while (i < n && !is_space(t[i])) {
					if (v < EL_CMD_MAX - 1)
						val[v++] = (CHAR16)t[i];
					i++;
				}
			}
		}
		val[v] = 0;
		set(c, key, val, has_val);
	}
	return c->nimg ? EFI_SUCCESS : EFI_NOT_FOUND;
}

INTN
el_conf_find(const el_conf_t *c, const CHAR16 *label)
{
	UINTN i;

	for (i = 0; i < c->nimg; i++)
		if (!el_icmp(c->img[i].label, label))
			return (INTN)i;
	return -1;
}

INTN
el_conf_default(const el_conf_t *c)
{
	INTN i;

	if (!c->nimg)
		return -1;
	if (c->deflabel[0]) {
		i = el_conf_find(c, c->deflabel);
		if (i >= 0)
			return i;
	}
	return 0;
}

/*
 * Order (as elilo did it, so /proc/cmdline looks familiar):
 *   BOOT_IMAGE=<kernel> + " " + (" " + image append, or
 * the global one) + " root=..." + " ro" + typed words.  A literal= line
 * replaces append/root/ro.  idx < 0: a kernel typed by file name, global
 * options only.
 */
BOOLEAN
el_conf_cmdline(const el_conf_t *c, INTN idx, const CHAR16 *kpath,
                const CHAR16 *extra, CHAR16 *out, UINTN cap)
{
	const el_image_t *im = idx >= 0 ? &c->img[idx] : NULL;
	const CHAR16 *app = (im && im->append[0]) ? im->append : c->append;
	const CHAR16 *rt  = (im && im->root[0]) ? im->root : c->root;
	BOOLEAN ro = (im && im->readonly) || c->readonly;
	BOOLEAN ok;

	ok = el_cpy(out, cap, L"BOOT_IMAGE=") && el_cat(out, cap, kpath) &&
	     el_cat(out, cap, L" ");
	if (im && im->has_literal) {
		ok = ok && el_cat(out, cap, L" ") && el_cat(out, cap, im->literal);
	} else {
		if (app[0])
			ok = ok && el_cat(out, cap, L" ") && el_cat(out, cap, app);
		if (rt[0])
			ok = ok && el_cat(out, cap, L" root=") && el_cat(out, cap, rt);
		if (ro)
			ok = ok && el_cat(out, cap, L" ro");
	}
	if (extra && extra[0])
		ok = ok && el_cat(out, cap, L" ") && el_cat(out, cap, extra);
	return ok;
}

/* the fallback for a booted label: its own fallback= wins over the global one */
const CHAR16 *
el_conf_fallback(const el_conf_t *c, const CHAR16 *label)
{
	INTN i = el_conf_find(c, label);

	if (i >= 0 && c->img[i].fallback[0])
		return c->img[i].fallback;
	return c->fallback;
}

/*
 * Add the last working boot as an entry of its own ("last-good"): exactly
 * that kernel, initrd and option string, whatever the config says today.
 */
INTN
el_conf_add_last_good(el_conf_t *c, const el_rec_t *r)
{
	el_image_t *im;

	if (c->nimg >= EL_IMAGES_MAX)
		return -1;
	im = &c->img[c->nimg];
	ZeroMem(im, sizeof *im);
	if (!el_cpy(im->kname, EL_PATH_MAX, r->kpath) ||
	    !el_cpy(im->initrd, EL_PATH_MAX, r->ipath) ||
	    !el_cpy(im->literal, EL_CMD_MAX, r->opts))
		return -1;
	el_cpy(im->label, EL_LABEL_MAX, L"last-good");
	el_cpy(im->desc, 128, r->date);
	im->has_literal = TRUE;
	return (INTN)c->nimg++;
}
