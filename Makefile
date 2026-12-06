# slynxlilo - build with gnu-efi (Slackware: d/gnu-efi)
NAME     ?= slynxlilo
EFIINC   ?= /usr/include/efi
EFILIB   ?= /usr/lib64
GNUEFI   ?= /usr/lib64/gnuefi

CC       ?= gcc
OBJCOPY  ?= objcopy

CFLAGS   = -std=gnu11 -O2 -Wall -Wextra -Werror \
           -I$(EFIINC) -I$(EFIINC)/x86_64 \
           -ffreestanding -fpic -fshort-wchar -fno-stack-protector \
           -fno-stack-check -fno-strict-aliasing -mno-red-zone \
           -maccumulate-outgoing-args -DGNU_EFI_USE_MS_ABI
LDFLAGS  = -nostdlib -znocombreloc -shared -Bsymbolic \
           -T $(GNUEFI)/elf_x86_64_efi.lds -L$(EFILIB)

SRC = $(wildcard src/*.c)
OBJ = $(SRC:.c=.o)

all: $(NAME).efi

src/%.o: src/%.c src/slynxlilo.h
	$(CC) $(CFLAGS) -c $< -o $@

$(NAME).so: $(OBJ)
	$(LD) $(LDFLAGS) $(GNUEFI)/crt0-efi-x86_64.o $(OBJ) -o $@ -lefi -lgnuefi

$(NAME).efi: $(NAME).so
	$(OBJCOPY) -j .text -j .sdata -j .data -j .rodata -j .dynamic -j .dynsym \
	  -j .rel -j .rela -j '.rel.*' -j '.rela.*' -j .reloc \
	  -O efi-app-x86_64 --subsystem=10 $< $@

clean:
	rm -f src/*.o $(NAME).so $(NAME).efi

.PHONY: all clean
