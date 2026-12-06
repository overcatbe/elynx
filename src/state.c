/*
 * elynx - state kept across a reset in one EFI variable.
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * ElynxPending  label of the entry being booted.  elynx writes it just
 *               before handing over; the booted system deletes it once it is
 *               fully up (a line in rc.local, see README).  Linux sees it as
 *   /sys/firmware/efi/efivars/ElynxPending-ca97568a-c864-4723-bbf1-86075c08c311
 * ElynxBooted   exactly what was booted (date, label, kernel, initrd, options).
 * ElynxGood     the last ElynxBooted that the system confirmed: at the next
 *               start, no ElynxPending = confirmed, so Booted becomes Good.
 */
#include "elynx.h"

static EFI_GUID elynx_guid =
	{ 0xca97568a, 0xc864, 0x4723, { 0xbb, 0xf1, 0x86, 0x07, 0x5c, 0x08, 0xc3, 0x11 } };

#define PENDING L"ElynxPending"
#define ATTRS   (EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | \
                 EFI_VARIABLE_RUNTIME_ACCESS)

BOOLEAN
el_pending_get(CHAR16 *label, UINTN cap)
{
	UINTN size = cap * sizeof(CHAR16);
	UINT32 attr;
	EFI_STATUS st;

	label[0] = 0;
	st = uefi_call_wrapper(RT->GetVariable, 5, PENDING, &elynx_guid, &attr, &size, label);
	if (EFI_ERROR(st) || size < sizeof(CHAR16))
		return FALSE;
	label[cap - 1] = 0;
	if (size / sizeof(CHAR16) < cap)
		label[size / sizeof(CHAR16)] = 0;
	return label[0] != 0;
}

EFI_STATUS
el_pending_set(const CHAR16 *label)
{
	return uefi_call_wrapper(RT->SetVariable, 5, PENDING, &elynx_guid, ATTRS,
	                         (el_len(label) + 1) * sizeof(CHAR16), (VOID *)label);
}

VOID
el_pending_clear(VOID)
{
	uefi_call_wrapper(RT->SetVariable, 5, PENDING, &elynx_guid, ATTRS, 0, NULL);
}

/* --- records: date, label, kernel, initrd, options, one per line ------- */

static EFI_STATUS
var_set(const CHAR16 *name, const CHAR16 *text)
{
	return uefi_call_wrapper(RT->SetVariable, 5, (CHAR16 *)name, &elynx_guid, ATTRS,
	                         text ? (el_len(text) + 1) * sizeof(CHAR16) : 0, (VOID *)text);
}

static BOOLEAN
var_get(const CHAR16 *name, CHAR16 *buf, UINTN cap)
{
	UINTN size = (cap - 1) * sizeof(CHAR16);
	UINT32 attr;

	buf[0] = 0;
	if (EFI_ERROR(uefi_call_wrapper(RT->GetVariable, 5, (CHAR16 *)name, &elynx_guid,
	                                &attr, &size, buf)))
		return FALSE;
	buf[size / sizeof(CHAR16)] = 0;
	return buf[0] != 0;
}

static VOID
now(CHAR16 *out, UINTN cap)
{
	EFI_TIME t;

	out[0] = 0;
	if (EFI_ERROR(uefi_call_wrapper(RT->GetTime, 2, &t, NULL)))
		return;
	SPrint(out, cap * sizeof(CHAR16), L"%04d-%02d-%02d %02d:%02d",
	       (UINTN)t.Year, (UINTN)t.Month, (UINTN)t.Day, (UINTN)t.Hour, (UINTN)t.Minute);
}

static CHAR16 recbuf[EL_REC_MAX];

EFI_STATUS
el_booted_set(const CHAR16 *label, const CHAR16 *kpath, const CHAR16 *ipath,
              const CHAR16 *opts)
{
	CHAR16 date[24];
	const CHAR16 *part[5];
	UINTN i;

	now(date, 24);
	part[0] = date; part[1] = label; part[2] = kpath; part[3] = ipath; part[4] = opts;
	recbuf[0] = 0;
	for (i = 0; i < 5; i++)
		if ((i && !el_cat(recbuf, EL_REC_MAX, L"\n")) ||
		    !el_cat(recbuf, EL_REC_MAX, part[i]))
			return EFI_BUFFER_TOO_SMALL;
	return var_set(L"ElynxBooted", recbuf);
}

VOID
el_booted_clear(VOID)
{
	var_set(L"ElynxBooted", NULL);
}

/* Booted -> Good: the last boot was confirmed by the system */
VOID
el_booted_confirm(VOID)
{
	if (var_get(L"ElynxBooted", recbuf, EL_REC_MAX))
		var_set(L"ElynxGood", recbuf);
	var_set(L"ElynxBooted", NULL);
}

/* split a record in place into its five lines */
BOOLEAN
el_good_get(el_rec_t *r)
{
	CHAR16 *p, *f[5];
	UINTN n = 0;

	if (!var_get(L"ElynxGood", r->buf, EL_REC_MAX))
		return FALSE;
	f[n++] = r->buf;
	for (p = r->buf; *p && n < 5; p++)
		if (*p == L'\n') {
			*p = 0;
			f[n++] = p + 1;
		}
	if (n != 5)
		return FALSE;
	r->date = f[0]; r->label = f[1]; r->kpath = f[2]; r->ipath = f[3]; r->opts = f[4];
	return r->kpath[0] != 0;
}
