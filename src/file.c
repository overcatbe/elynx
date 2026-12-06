/*
 * elynx - files on the partition we were started from (the ESP).
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "elynx.h"

#define READ_CHUNK (1024 * 1024)

static EFI_HANDLE      dev;
static EFI_FILE_HANDLE root;
static CHAR16          dir[EL_PATH_MAX];   /* e.g. \EFI\Slackware */

EFI_HANDLE   el_device(VOID) { return dev; }
const CHAR16 *el_dir(VOID)   { return dir; }

/* Build our own path from the FILEPATH nodes of the loaded image's path. */
static BOOLEAN
own_path(EFI_DEVICE_PATH *dp, CHAR16 *out, UINTN cap)
{
	out[0] = 0;
	for (; dp && !IsDevicePathEnd(dp); dp = NextDevicePathNode(dp)) {
		UINTN bytes, n, i;
		CHAR16 c;
		UINT8 *p;

		if (DevicePathType(dp) != MEDIA_DEVICE_PATH ||
		    DevicePathSubType(dp) != MEDIA_FILEPATH_DP)
			continue;
		bytes = DevicePathNodeLength(dp);
		if (bytes < 4)
			return FALSE;
		n = (bytes - 4) / sizeof(CHAR16);
		p = (UINT8 *)dp + 4;   /* PathName may be unaligned: copy bytewise */
		if (el_len(out) && out[el_len(out) - 1] != L'\\')
			if (!el_cat(out, cap, L"\\"))
				return FALSE;
		for (i = 0; i < n; i++) {
			CHAR16 one[2];

			CopyMem(&c, p + i * sizeof(CHAR16), sizeof(CHAR16));
			if (!c)
				break;
			one[0] = (c == L'/') ? L'\\' : c;
			one[1] = 0;
			if (!el_cat(out, cap, one))
				return FALSE;
		}
	}
	return out[0] != 0;
}

EFI_STATUS
el_fs_init(EFI_HANDLE self)
{
	EFI_LOADED_IMAGE *li;
	EFI_STATUS st;
	CHAR16 path[EL_PATH_MAX];
	UINTN n;

	st = uefi_call_wrapper(BS->HandleProtocol, 3, self, &LoadedImageProtocol, (VOID **)&li);
	if (EFI_ERROR(st))
		return st;
	dev = li->DeviceHandle;
	root = LibOpenRoot(dev);
	if (!root)
		return EFI_NOT_FOUND;

	if (!own_path(li->FilePath, path, EL_PATH_MAX))
		path[0] = 0;
	/* strip our own file name, keep the folder */
	n = el_len(path);
	while (n && path[n - 1] != L'\\')
		n--;
	if (n > 1)
		n--;                  /* drop the trailing backslash, keep "\" alone */
	path[n] = 0;
	if (!path[0])
		el_cpy(path, EL_PATH_MAX, L"\\");
	if (path[0] != L'\\') {
		if (!el_cpy(dir, EL_PATH_MAX, L"\\") || !el_cat(dir, EL_PATH_MAX, path))
			return EFI_BUFFER_TOO_SMALL;
	} else if (!el_cpy(dir, EL_PATH_MAX, path)) {
		return EFI_BUFFER_TOO_SMALL;
	}
	return EFI_SUCCESS;
}

/* name relative to our folder unless it starts with \ or /; / becomes \ */
BOOLEAN
el_make_path(const CHAR16 *name, CHAR16 *out, UINTN cap)
{
	UINTN i;

	out[0] = 0;
	if (name[0] != L'\\' && name[0] != L'/') {
		if (!el_cpy(out, cap, dir))
			return FALSE;
		if (el_len(out) && out[el_len(out) - 1] != L'\\')
			if (!el_cat(out, cap, L"\\"))
				return FALSE;
	}
	if (!el_cat(out, cap, name))
		return FALSE;
	for (i = 0; out[i]; i++)
		if (out[i] == L'/')
			out[i] = L'\\';
	return TRUE;
}

static EFI_STATUS
open_ro(const CHAR16 *path, EFI_FILE_HANDLE *fh)
{
	return uefi_call_wrapper(root->Open, 5, root, fh, (CHAR16 *)path,
	                         EFI_FILE_MODE_READ, 0ULL);
}

BOOLEAN
el_file_exists(const CHAR16 *path)
{
	EFI_FILE_HANDLE fh;

	if (EFI_ERROR(open_ro(path, &fh)))
		return FALSE;
	uefi_call_wrapper(fh->Close, 1, fh);
	return TRUE;
}

/* Read a whole file into pool memory. dots: one '.' per MiB, so a long load shows progress */
EFI_STATUS
el_read_file(const CHAR16 *path, VOID **buf, UINTN *size, BOOLEAN dots)
{
	EFI_FILE_HANDLE fh;
	EFI_FILE_INFO *info;
	EFI_STATUS st;
	UINT8 *p;
	UINTN total, done = 0;

	*buf = NULL;
	*size = 0;
	st = open_ro(path, &fh);
	if (EFI_ERROR(st))
		return st;
	info = LibFileInfo(fh);
	if (!info) {
		uefi_call_wrapper(fh->Close, 1, fh);
		return EFI_DEVICE_ERROR;
	}
	total = (UINTN)info->FileSize;
	FreePool(info);

	p = AllocatePool(total ? total : 1);
	if (!p) {
		uefi_call_wrapper(fh->Close, 1, fh);
		return EFI_OUT_OF_RESOURCES;
	}
	while (done < total) {
		UINTN want = total - done;

		if (want > READ_CHUNK)
			want = READ_CHUNK;
		st = uefi_call_wrapper(fh->Read, 3, fh, &want, p + done);
		if (EFI_ERROR(st) || want == 0) {
			FreePool(p);
			uefi_call_wrapper(fh->Close, 1, fh);
			return EFI_ERROR(st) ? st : EFI_END_OF_FILE;
		}
		done += want;
		if (dots)
			Print(L".");
	}
	uefi_call_wrapper(fh->Close, 1, fh);
	*buf = p;
	*size = total;
	return EFI_SUCCESS;
}
