/*
 * slynxlilo - a small UEFI boot loader that reads elilo.conf and starts
 * Linux through the kernel's own EFI stub.
 *
 * Copyright (C) 2026 overcatbe
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Config format, prompt behaviour and command line order follow ELILO 3.16
 * (GPL-2.0-or-later; Copyright (C) 1999-2003 Hewlett-Packard Co.,
 * 1999-2000 VA Linux Systems, 2006-2009 Intel Corporation), see CREDITS.
 */
#ifndef SLYNXLILO_H
#define SLYNXLILO_H

#include <efi.h>
#include <efilib.h>

#define SL_NAME       L"slynxlilo"
#define SL_VERSION    L"0.1"

#define SL_PATH_MAX   512
#define SL_CMD_MAX    2048
#define SL_LABEL_MAX  64
#define SL_IMAGES_MAX 64
#define SL_WARN_MAX   8

typedef struct {
	CHAR16  kname[SL_PATH_MAX];
	CHAR16  label[SL_LABEL_MAX];
	CHAR16  initrd[SL_PATH_MAX];
	CHAR16  append[SL_CMD_MAX];
	CHAR16  literal[SL_CMD_MAX];
	CHAR16  root[SL_PATH_MAX];
	CHAR16  desc[128];
	BOOLEAN readonly;
	BOOLEAN has_literal;
} sl_image_t;

typedef struct {
	BOOLEAN    prompt;
	UINTN      delay;    /* tenths of a second, used without prompt */
	UINTN      timeout;  /* tenths of a second, used at the prompt */
	CHAR16     deflabel[SL_LABEL_MAX];
	CHAR16     append[SL_CMD_MAX];
	CHAR16     root[SL_PATH_MAX];
	CHAR16     initrd[SL_PATH_MAX];
	CHAR16     message[SL_PATH_MAX];
	BOOLEAN    readonly;
	sl_image_t img[SL_IMAGES_MAX];
	UINTN      nimg;
	CHAR16     warn[SL_WARN_MAX][96];
	UINTN      nwarn;
} sl_conf_t;

/* str.c */
UINTN   sl_len(const CHAR16 *s);
BOOLEAN sl_cpy(CHAR16 *dst, UINTN cap, const CHAR16 *src);
BOOLEAN sl_cat(CHAR16 *dst, UINTN cap, const CHAR16 *src);
INTN    sl_icmp(const CHAR16 *a, const CHAR16 *b);
VOID    sl_trim(CHAR16 *s);

/* file.c */
EFI_STATUS sl_fs_init(EFI_HANDLE self);
const CHAR16 *sl_dir(VOID);
EFI_HANDLE sl_device(VOID);
BOOLEAN    sl_make_path(const CHAR16 *name, CHAR16 *out, UINTN cap);
EFI_STATUS sl_read_file(const CHAR16 *path, VOID **buf, UINTN *size, BOOLEAN dots);
BOOLEAN    sl_file_exists(const CHAR16 *path);

/* conf.c */
EFI_STATUS sl_conf_parse(sl_conf_t *c, const CHAR8 *text, UINTN size);
INTN       sl_conf_find(const sl_conf_t *c, const CHAR16 *label);
INTN       sl_conf_default(const sl_conf_t *c);
BOOLEAN    sl_conf_cmdline(const sl_conf_t *c, INTN idx, const CHAR16 *kpath,
                           const CHAR16 *extra, CHAR16 *out, UINTN cap);

/* prompt.c */
#define SL_CHOOSE_FILE (-2)
INTN sl_choose(const sl_conf_t *c, BOOLEAN after_error,
               CHAR16 *extra, UINTN extracap, CHAR16 *fname, UINTN fnamecap);

/* boot.c */
EFI_STATUS sl_boot(EFI_HANDLE self, const CHAR16 *kpath, const CHAR16 *ipath,
                   const CHAR16 *cmdline);

#endif
