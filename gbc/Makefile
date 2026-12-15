GBDK = tools/gbdk
LCC = $(GBDK)/bin/lcc
ROM = a-lenda-da-alvorada-gbc.gbc
# MBC5+RAM+BATERIA, 1 banco RAM (8KB), 8 bancos ROM (128KB), GBC only
FLAGS = -Wm-yt0x1B -Wm-ya1 -Wm-yo8 -Wm-yC -Wm-yn"ALVORADA" -Wl-j
all: $(ROM)
$(ROM): src/main.c src/bank1.c src/data.c src/assets.c src/assets.h src/data.h
	$(LCC) $(FLAGS) -o $@ src/main.c src/bank1.c src/data.c src/assets.c
clean:
	rm -f $(ROM)
