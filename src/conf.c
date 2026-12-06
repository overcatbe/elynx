/*
 * slynxlilo - reads elilo.conf.
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Keys, their meaning and the order of the kernel command line follow
 * ELILO 3.16 config.c / choosers/simple.c (GPL-2.0-or-later, see CREDITS).
 * The parser itself is new code.
 */
#include "slynxlilo.h"

static VOID
warn(sl_conf_t *c, const CHAR16 *what, const CHAR16 *key)
{
	if (c->nwarn >= SL_WARN_MAX)
		return;
	sl_cpy(c->warn[c->nwarn], 96, what);
	sl_cat(c->warn[c->nwarn], 96, key);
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

/* store a value, complain once if it is too long */
static VOID
put(sl_conf_t *c, CHAR16 *dst, UINTN cap, const CHAR16 *val, const CHAR16 *key)
{
	if (!sl_cpy(dst, cap, val))
		warn(c, L"value too long: ", key);
}

static VOID
set(sl_conf_t *c, const CHAR16 *key, const CHAR16 *val, BOOLEAN has_val)
{
	sl_image_t *im = c->nimg ? &c->img[c->nimg - 1] : NULL;

	if (!sl_icmp(key, L"image")) {
		if (c->nimg >= SL_IMAGES_MAX) {
			warn(c, L"too many images, ignored: ", val);
			return;
		}
		im = &c->img[c->nimg++];
		ZeroMem(im, sizeof *im);
		put(c, im->kname, SL_PATH_MAX, val, key);
		sl_cpy(im->label, SL_LABEL_MAX, val);   /* elilo: no label = file name */
		return;
	}
	/* per image, or global before the first image= */
	if (!sl_icmp(key, L"label")) {
		if (im) put(c, im->label, SL_LABEL_MAX, val, key);
		else warn(c, L"label outside an image: ", val);
	} else if (!sl_icmp(key, L"description")) {
		if (im) put(c, im->desc, 128, val, key);
	} else if (!sl_icmp(key, L"initrd")) {
		put(c, im ? im->initrd : c->initrd, SL_PATH_MAX, val, key);
	} else if (!sl_icmp(key, L"append")) {
		put(c, im ? im->append : c->append, SL_CMD_MAX, val, key);
	} else if (!sl_icmp(key, L"root")) {
		put(c, im ? im->root : c->root, SL_PATH_MAX, val, key);
	} else if (!sl_icmp(key, L"read-only")) {
		if (im) im->readonly = TRUE;
		else c->readonly = TRUE;
	} else if (!sl_icmp(key, L"literal")) {
		if (im) {
			put(c, im->literal, SL_CMD_MAX, val, key);
			im->has_literal = TRUE;
		}
	} else if (!sl_icmp(key, L"default")) {
		put(c, c->deflabel, SL_LABEL_MAX, val, key);
	} else if (!sl_icmp(key, L"prompt")) {
		c->prompt = TRUE;
	} else if (!sl_icmp(key, L"delay")) {
		c->delay = number(val);
	} else if (!sl_icmp(key, L"timeout")) {
		c->timeout = number(val);
	} else if (!sl_icmp(key, L"message")) {
		put(c, c->message, SL_PATH_MAX, val, key);
	} else if (!sl_icmp(key, L"chooser") || !sl_icmp(key, L"verbose") ||
	           !sl_icmp(key, L"debug") || !sl_icmp(key, L"legacy-free") ||
	           !sl_icmp(key, L"text-mode") || !sl_icmp(key, L"noedd30")) {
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
sl_conf_parse(sl_conf_t *c, const CHAR8 *t, UINTN n)
{
	static CHAR16 key[32], val[SL_CMD_MAX];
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
					if (v < SL_CMD_MAX - 1)
						val[v++] = (CHAR16)t[i];
					i++;
				}
				if (i < n && t[i] == '"')
					i++;
			} else {
				while (i < n && !is_space(t[i])) {
					if (v < SL_CMD_MAX - 1)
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
sl_conf_find(const sl_conf_t *c, const CHAR16 *label)
{
	UINTN i;

	for (i = 0; i < c->nimg; i++)
		if (!sl_icmp(c->img[i].label, label))
			return (INTN)i;
	return -1;
}

INTN
sl_conf_default(const sl_conf_t *c)
{
	INTN i;

	if (!c->nimg)
		return -1;
	if (c->deflabel[0]) {
		i = sl_conf_find(c, c->deflabel);
		if (i >= 0)
			return i;
	}
	return 0;
}

/*
 * Same order as elilo:  BOOT_IMAGE=<kernel> + " " + (" " + image append, or
 * the global one) + " root=..." + " ro" + typed words.  A literal= line
 * replaces append/root/ro.  idx < 0: a kernel typed by file name, global
 * options only.
 */
BOOLEAN
sl_conf_cmdline(const sl_conf_t *c, INTN idx, const CHAR16 *kpath,
                const CHAR16 *extra, CHAR16 *out, UINTN cap)
{
	const sl_image_t *im = idx >= 0 ? &c->img[idx] : NULL;
	const CHAR16 *app = (im && im->append[0]) ? im->append : c->append;
	const CHAR16 *rt  = (im && im->root[0]) ? im->root : c->root;
	BOOLEAN ro = (im && im->readonly) || c->readonly;
	BOOLEAN ok;

	ok = sl_cpy(out, cap, L"BOOT_IMAGE=") && sl_cat(out, cap, kpath) &&
	     sl_cat(out, cap, L" ");
	if (im && im->has_literal) {
		ok = ok && sl_cat(out, cap, L" ") && sl_cat(out, cap, im->literal);
	} else {
		if (app[0])
			ok = ok && sl_cat(out, cap, L" ") && sl_cat(out, cap, app);
		if (rt[0])
			ok = ok && sl_cat(out, cap, L" root=") && sl_cat(out, cap, rt);
		if (ro)
			ok = ok && sl_cat(out, cap, L" ro");
	}
	if (extra && extra[0])
		ok = ok && sl_cat(out, cap, L" ") && sl_cat(out, cap, extra);
	return ok;
}
