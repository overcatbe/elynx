/*
 * elynx - start Linux through its own EFI stub.
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * elynx does not build boot_params, an E820 map or screen_info
 * itself.  The kernel image is a PE/COFF EFI program (CONFIG_EFI_STUB):
 * the firmware loads it, the command line goes in as its LoadOptions and
 * the initrd is offered through the LoadFile2 protocol on the
 * LINUX_EFI_INITRD_MEDIA_GUID vendor device path, which the kernel's stub
 * asks for (drivers/firmware/efi/libstub, efi_load_initrd_dev_path,
 * Linux 5.8 and later).  The stub does all of that itself.
 */
#include "elynx.h"

#define LINUX_EFI_INITRD_MEDIA_GUID \
	{ 0x5568e427, 0x68fc, 0x4f3d, { 0xac, 0x74, 0xca, 0x55, 0x52, 0x31, 0xcc, 0x68 } }

typedef struct {
	VENDOR_DEVICE_PATH       vendor;
	EFI_DEVICE_PATH_PROTOCOL end;
} __attribute__((packed)) initrd_dp_t;

static initrd_dp_t initrd_dp = {
	.vendor = {
		.Header = { MEDIA_DEVICE_PATH, MEDIA_VENDOR_DP,
		            { sizeof(VENDOR_DEVICE_PATH), 0 } },
		.Guid   = LINUX_EFI_INITRD_MEDIA_GUID,
	},
	.end = { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE,
	         { sizeof(EFI_DEVICE_PATH_PROTOCOL), 0 } },
};

static VOID  *initrd_buf;
static UINTN  initrd_size;

static EFI_STATUS EFIAPI
initrd_load(EFI_LOAD_FILE2_PROTOCOL *this, EFI_DEVICE_PATH_PROTOCOL *path,
            BOOLEAN boot_policy, UINTN *size, VOID *buf)
{
	(void)this;
	(void)path;
	if (boot_policy)
		return EFI_UNSUPPORTED;
	if (!size)
		return EFI_INVALID_PARAMETER;
	if (!initrd_buf)
		return EFI_NOT_FOUND;
	if (!buf || *size < initrd_size) {
		*size = initrd_size;
		return EFI_BUFFER_TOO_SMALL;
	}
	CopyMem(buf, initrd_buf, initrd_size);
	*size = initrd_size;
	return EFI_SUCCESS;
}

static EFI_LOAD_FILE2_PROTOCOL initrd_lf2 = { initrd_load };
static EFI_HANDLE initrd_handle;

static EFI_STATUS
initrd_offer(VOID)
{
	EFI_STATUS st;

	initrd_handle = NULL;
	st = uefi_call_wrapper(BS->InstallProtocolInterface, 4, &initrd_handle,
	                       &DevicePathProtocol, EFI_NATIVE_INTERFACE, &initrd_dp);
	if (EFI_ERROR(st))
		return st;
	st = uefi_call_wrapper(BS->InstallProtocolInterface, 4, &initrd_handle,
	                       &LoadFile2Protocol, EFI_NATIVE_INTERFACE, &initrd_lf2);
	if (EFI_ERROR(st)) {
		uefi_call_wrapper(BS->UninstallProtocolInterface, 3, initrd_handle,
		                  &DevicePathProtocol, &initrd_dp);
		initrd_handle = NULL;
	}
	return st;
}

static VOID
initrd_withdraw(VOID)
{
	if (initrd_handle) {
		uefi_call_wrapper(BS->UninstallProtocolInterface, 3, initrd_handle,
		                  &LoadFile2Protocol, &initrd_lf2);
		uefi_call_wrapper(BS->UninstallProtocolInterface, 3, initrd_handle,
		                  &DevicePathProtocol, &initrd_dp);
		initrd_handle = NULL;
	}
	if (initrd_buf)
		FreePool(initrd_buf);
	initrd_buf = NULL;
	initrd_size = 0;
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

/* Only comes back when something failed; the caller shows the prompt again. */
EFI_STATUS
el_boot(EFI_HANDLE self, const CHAR16 *kpath, const CHAR16 *ipath,
        const CHAR16 *cmdline)
{
	EFI_DEVICE_PATH *kdp = NULL;
	EFI_HANDLE kimg = NULL;
	EFI_LOADED_IMAGE *kli;
	VOID *kbuf = NULL;
	UINTN ksize = 0, optsize;
	CHAR16 *opts = NULL;
	EFI_STATUS st;

	Print(L"Loading kernel %s...", base_name(kpath));
	st = el_read_file(kpath, &kbuf, &ksize, TRUE);
	if (EFI_ERROR(st)) {
		Print(L" failed: %r\n", st);
		return st;
	}
	Print(L" done\n");

	kdp = FileDevicePath(el_device(), (CHAR16 *)kpath);
	st = uefi_call_wrapper(BS->LoadImage, 6, FALSE, self, kdp, kbuf, ksize, &kimg);
	FreePool(kbuf);
	if (kdp)
		FreePool(kdp);
	if (EFI_ERROR(st)) {
		if (st == EFI_SECURITY_VIOLATION || st == EFI_ACCESS_DENIED)
			Print(L"The firmware refused the kernel (%r): Secure Boot is on?\n", st);
		else
			Print(L"Not an EFI kernel (%r): it needs CONFIG_EFI_STUB=y\n", st);
		return st;
	}

	if (ipath && ipath[0]) {
		Print(L"Loading initrd %s...", base_name(ipath));
		st = el_read_file(ipath, &initrd_buf, &initrd_size, TRUE);
		if (EFI_ERROR(st)) {
			Print(L" failed: %r\n", st);
			goto fail;
		}
		Print(L" done\n");
		st = initrd_offer();
		if (EFI_ERROR(st)) {
			Print(L"Could not hand over the initrd: %r\n", st);
			goto fail;
		}
	}

	st = uefi_call_wrapper(BS->HandleProtocol, 3, kimg, &LoadedImageProtocol,
	                       (VOID **)&kli);
	if (EFI_ERROR(st))
		goto fail;
	optsize = (el_len(cmdline) + 1) * sizeof(CHAR16);
	opts = AllocatePool(optsize);
	if (!opts) {
		st = EFI_OUT_OF_RESOURCES;
		goto fail;
	}
	CopyMem(opts, (VOID *)cmdline, optsize);
	kli->LoadOptions = opts;
	kli->LoadOptionsSize = (UINT32)optsize;

	/*
	 * Watchdog back on (5 minutes): if the hand-over hangs while the firmware
	 * is still in charge, the machine resets and the fallback can step in.
	 * ExitBootServices, done by the kernel, switches it off again.
	 */
	uefi_call_wrapper(BS->SetWatchdogTimer, 4, 300, 0, 0, NULL);

	/* the kernel exits boot services itself; on success we never return */
	st = uefi_call_wrapper(BS->StartImage, 3, kimg, NULL, NULL);
	uefi_call_wrapper(BS->SetWatchdogTimer, 4, 0, 0, 0, NULL);
	Print(L"The kernel returned: %r\n", st);
	kimg = NULL;        /* StartImage unloads an image that exits */

fail:
	if (kimg)
		uefi_call_wrapper(BS->UnloadImage, 1, kimg);
	initrd_withdraw();
	if (opts)
		FreePool(opts);
	return EFI_ERROR(st) ? st : EFI_LOAD_ERROR;
}
