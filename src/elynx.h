/*
 * elynx - a small UEFI boot loader for Linux. Starts the kernel through
 * its own EFI stub; reads elynx.conf, or an existing elilo.conf.
 *
 * Copyright (C) 2026 overcatbe
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef ELYNX_H
#define ELYNX_H

#include <efi.h>
#include <efilib.h>

#define EL_NAME       L"elynx"
#define EL_VERSION    L"0.2"

#define EL_PATH_MAX   512
#define EL_CMD_MAX    2048
#define EL_LABEL_MAX  64
#define EL_IMAGES_MAX 64
#define EL_WARN_MAX   8
#define EL_REC_MAX    (EL_CMD_MAX + 2 * EL_PATH_MAX + 128)

typedef struct {
	CHAR16  kname[EL_PATH_MAX];
	CHAR16  label[EL_LABEL_MAX];
	CHAR16  initrd[EL_PATH_MAX];
	CHAR16  append[EL_CMD_MAX];
	CHAR16  literal[EL_CMD_MAX];
	CHAR16  root[EL_PATH_MAX];
	CHAR16  desc[128];
	CHAR16  fallback[EL_LABEL_MAX];
	BOOLEAN readonly;
	BOOLEAN has_literal;
} el_image_t;

typedef struct {
	BOOLEAN    prompt;
	UINTN      delay;    /* tenths of a second, used without prompt */
	UINTN      timeout;  /* tenths of a second, used at the prompt */
	CHAR16     deflabel[EL_LABEL_MAX];
	CHAR16     append[EL_CMD_MAX];
	CHAR16     root[EL_PATH_MAX];
	CHAR16     initrd[EL_PATH_MAX];
	CHAR16     message[EL_PATH_MAX];
	CHAR16     fallback[EL_LABEL_MAX];
	BOOLEAN    menu;     /* chooser=menu / textmenu */
	CHAR16     notice[256];  /* shown above the prompt or in the menu */
	BOOLEAN    readonly;
	el_image_t img[EL_IMAGES_MAX];
	UINTN      nimg;
	CHAR16     warn[EL_WARN_MAX][96];
	UINTN      nwarn;
} el_conf_t;

/* one boot as remembered in NVRAM (state.c) */
typedef struct {
	CHAR16  buf[EL_REC_MAX];
	CHAR16 *date, *label, *kpath, *ipath, *opts;
} el_rec_t;

/* str.c */
UINTN   el_len(const CHAR16 *s);
BOOLEAN el_cpy(CHAR16 *dst, UINTN cap, const CHAR16 *src);
BOOLEAN el_cat(CHAR16 *dst, UINTN cap, const CHAR16 *src);
INTN    el_icmp(const CHAR16 *a, const CHAR16 *b);
VOID    el_trim(CHAR16 *s);

/* file.c */
EFI_STATUS el_fs_init(EFI_HANDLE self);
const CHAR16 *el_dir(VOID);
EFI_HANDLE el_device(VOID);
BOOLEAN    el_make_path(const CHAR16 *name, CHAR16 *out, UINTN cap);
EFI_STATUS el_read_file(const CHAR16 *path, VOID **buf, UINTN *size, BOOLEAN dots);
BOOLEAN    el_file_exists(const CHAR16 *path);

/* conf.c */
EFI_STATUS el_conf_parse(el_conf_t *c, const CHAR8 *text, UINTN size);
INTN       el_conf_find(const el_conf_t *c, const CHAR16 *label);
INTN       el_conf_default(const el_conf_t *c);
INTN       el_conf_add_last_good(el_conf_t *c, const el_rec_t *r);
const CHAR16 *el_conf_fallback(const el_conf_t *c, const CHAR16 *label);
BOOLEAN    el_conf_cmdline(const el_conf_t *c, INTN idx, const CHAR16 *kpath,
                           const CHAR16 *extra, CHAR16 *out, UINTN cap);

/* prompt.c */
#define EL_CHOOSE_FILE (-2)
EFI_STATUS el_get_key(UINTN tenths, EFI_INPUT_KEY *k);
INTN el_choose(const el_conf_t *c, BOOLEAN after_error,
               CHAR16 *extra, UINTN extracap, CHAR16 *fname, UINTN fnamecap);

/* menu.c: returns the image to boot; opts set = options edited with "e"
 * (use them instead of the entry's); EL_CHOOSE_FILE etc. as el_choose */
INTN el_menu(el_conf_t *c, BOOLEAN after_error, CHAR16 *opts, UINTN optscap,
             CHAR16 *extra, UINTN extracap, CHAR16 *fname, UINTN fnamecap);

/* state.c: what survives a reset (EFI variables) */
BOOLEAN    el_pending_get(CHAR16 *label, UINTN cap);
EFI_STATUS el_pending_set(const CHAR16 *label);
VOID       el_pending_clear(VOID);
EFI_STATUS el_booted_set(const CHAR16 *label, const CHAR16 *kpath,
                         const CHAR16 *ipath, const CHAR16 *opts);
VOID       el_booted_clear(VOID);
VOID       el_booted_confirm(VOID);
BOOLEAN    el_good_get(el_rec_t *r);

/* boot.c */
EFI_STATUS el_boot(EFI_HANDLE self, const CHAR16 *kpath, const CHAR16 *ipath,
                   const CHAR16 *cmdline);

#endif
