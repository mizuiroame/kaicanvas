# Renders KaiCanvas' screens on the PC and checks every touch target, in the kaicanvas-host image:
#   make -C tests/preview
# Writes build/shots/*.png. KAICANVAS_CJK_FONT may name a font for Japanese, Chinese and Korean.
CC      ?= gcc
SRC     := ../../source
TP      := ../../third_party
OUT     := build
SAN     := -fsanitize=address,undefined -fno-omit-frame-pointer
SQLITE_FLAGS := -DSQLITE_OS_OTHER=1 -DSQLITE_THREADSAFE=0 -DSQLITE_TEMP_STORE=3 -DSQLITE_OMIT_LOAD_EXTENSION \
                -DSQLITE_OMIT_WAL -DSQLITE_DEFAULT_MEMSTATUS=0
CFLAGS  := -std=gnu11 -O1 -g -Wall -Wextra -fwrapv -pthread $(SAN) -DKAICANVAS_VERSION=\"1.1.0\" -I$(SRC) -I$(TP) -I$(TP)/sqlite -I$(OUT)
SOURCES := $(filter-out %_switch.c %/font_system.c %/keyboard_system.c %/sysinfo.c %/main.c %/gfx_gl.c %/inkgl.c %/net.c %/updatefetch.c,$(wildcard $(SRC)/*.c))
EMBED   := $(OUT)/font_regular_ttf.c $(OUT)/font_bold_ttf.c $(OUT)/about_icon_png.c $(OUT)/brand_seal_png.c \
           $(OUT)/brand_word_png.c $(foreach l,de es fr it ja ko pt zh,$(OUT)/lang_$(l)_txt.c)

.PHONY: run clean

# Every screen in English (build/shots), then in each language of data/, three at a time
# (langs.sh, into build/lang-<id>/shots): a text a translation makes too long fails it
# (fitcheck.h). LANGS="de ja" draws only those; LANGS= none.
LANGS   ?= $(patsubst ../../data/lang_%.txt,%,$(wildcard ../../data/lang_*.txt))

run: $(OUT)/preview
	rm -rf $(OUT)/home $(OUT)/shots && mkdir -p $(OUT)/home $(OUT)/shots
	cd $(OUT) && timeout 900 setarch $$(uname -m) -R ./preview shots
	python3 topng.py $(OUT)/shots
	printf '%s\n' $(LANGS) | xargs -r -P 3 -n 1 sh langs.sh

$(OUT)/%_ttf.c: ../../data/%.ttf embed.py
	python3 embed.py $< $(OUT) $*_ttf

$(OUT)/%_png.c: ../../data/%.png embed.py
	python3 embed.py $< $(OUT) $*_png

$(OUT)/lang_%_txt.c: ../../data/lang_%.txt embed.py
	python3 embed.py $< $(OUT) lang_$*_txt

$(OUT)/sqlite3.o: $(TP)/sqlite/sqlite3.c
	@mkdir -p $(OUT)
	$(CC) -O1 -g $(SQLITE_FLAGS) -c $< -o $@

$(OUT)/preview: preview.c previewkit.c preview_v1.c preview_tools.c preview_layers.c preview_menus.c demo.c host_stubs.c font_system_host.c update_host.c ../mouse_sim.c $(SOURCES) $(wildcard $(SRC)/*.h) previewkit.h $(EMBED) $(OUT)/sqlite3.o
	@echo building the preview
	@$(CC) $(CFLAGS) preview.c previewkit.c preview_v1.c preview_tools.c preview_layers.c preview_menus.c demo.c host_stubs.c font_system_host.c update_host.c ../mouse_sim.c $(SOURCES) $(EMBED) $(OUT)/sqlite3.o -o $@ -lm -pthread -ljansson -lz

clean:
	rm -rf $(OUT)
