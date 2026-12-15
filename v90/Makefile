# Build do jogo completo para o V90 (MiyooCFW 1.3.3, SDL 1.2, estatico uClibc)
# Toolchain: imagem Docker miyoocfw/toolchain-static-uclibc extraida em
# ~/.cache/miyoo/rootfs (ou aponte MIYOO para /opt/miyoo dentro do Docker).
MIYOO ?= $(HOME)/.cache/miyoo/rootfs/opt/miyoo
CROSS  = $(MIYOO)/bin/arm-linux-
SYSROOT = $(MIYOO)/arm-miyoo-linux-uclibcgnueabi/sysroot
CC = $(CROSS)gcc
CFLAGS = -O2 -Wall -Wextra -mcpu=arm926ej-s -I$(SYSROOT)/usr/include -Isrc
LDFLAGS = -static -L$(SYSROOT)/usr/lib
LDLIBS = -lSDL -lasound -lm -ldl -lts -lpthread
SRC = src/main.c src/render.c src/content.c src/logic.c src/audio.c

all: lenda-auralia.elf

lenda-auralia.elf: $(SRC) src/game.h
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDFLAGS) $(LDLIBS)
	$(CROSS)strip $@

desktop:
	gcc -O2 -Wall -Wextra -DGAME_DESKTOP -Isrc -o /tmp/auralia-desktop $(SRC) -lm

test: desktop
	mkdir -p /tmp/auralia-test
	/tmp/auralia-desktop /tmp/auralia-test

clean:
	rm -f lenda-auralia.elf
