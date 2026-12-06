/*
 * elynx - state kept across a reset in one EFI variable.
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * ElynxPending holds the label of the entry being booted.  elynx writes it
 * just before handing over to the kernel; the booted system deletes it once
 * it is fully up (a line in rc.local, see README).  Still there at the next
 * start = the last boot never finished, so the fallback entry is used.
 * Linux sees it as
 *   /sys/firmware/efi/efivars/ElynxPending-ca97568a-c864-4723-bbf1-86075c08c311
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
