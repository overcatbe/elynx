/*
 * slynxlilo - small CHAR16 string helpers with explicit capacities.
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "slynxlilo.h"

UINTN
sl_len(const CHAR16 *s)
{
	UINTN n = 0;
	while (s && s[n])
		n++;
	return n;
}

/* Copy src into dst (cap = size of dst in CHAR16). FALSE if it did not fit. */
BOOLEAN
sl_cpy(CHAR16 *dst, UINTN cap, const CHAR16 *src)
{
	if (!cap)
		return FALSE;
	dst[0] = 0;
	return sl_cat(dst, cap, src);
}

/* Append src to dst. On overflow dst stays unchanged and FALSE comes back. */
BOOLEAN
sl_cat(CHAR16 *dst, UINTN cap, const CHAR16 *src)
{
	UINTN d = sl_len(dst), s = sl_len(src), i;

	if (d + s + 1 > cap)
		return FALSE;
	for (i = 0; i < s; i++)
		dst[d + i] = src[i];
	dst[d + s] = 0;
	return TRUE;
}

static CHAR16
lower(CHAR16 c)
{
	return (c >= L'A' && c <= L'Z') ? (CHAR16)(c - L'A' + L'a') : c;
}

INTN
sl_icmp(const CHAR16 *a, const CHAR16 *b)
{
	while (*a && lower(*a) == lower(*b)) {
		a++;
		b++;
	}
	return (INTN)lower(*a) - (INTN)lower(*b);
}

/* Remove leading and trailing blanks in place. */
VOID
sl_trim(CHAR16 *s)
{
	UINTN n = sl_len(s), start = 0, i;

	while (n && (s[n - 1] == L' ' || s[n - 1] == L'\t'))
		s[--n] = 0;
	while (s[start] == L' ' || s[start] == L'\t')
		start++;
	if (start) {
		for (i = 0; s[start + i]; i++)
			s[i] = s[start + i];
		s[i] = 0;
	}
}
