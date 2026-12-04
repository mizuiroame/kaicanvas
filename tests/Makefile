# Host builds of the tests, with sanitizers, in the kaicanvas-host image.
#   make -C tests run            unit tests (GROUPS="store saver" for some only)
#   make -C tests coverage       the same, then line coverage per file
#   make -C tests tsan           the saver's thread under ThreadSanitizer
#   make -C tests gl             the GPU's ink against the CPU's (Mesa's software OpenGL ES)
#   make -C tests perf           times, without sanitizers
CC      ?= gcc
SRC     := ../source
TP      := ../third_party
SAN     := -fsanitize=address,undefined -fno-omit-frame-pointer
# SQLite as on the console: KaiCanvas' own VFS (kvfs.c), no threads, temporary tables in memory.
SQLITE_FLAGS := -DSQLITE_OS_OTHER=1 -DSQLITE_THREADSAFE=0 -DSQLITE_TEMP_STORE=3 -DSQLITE_OMIT_LOAD_EXTENSION \
                -DSQLITE_OMIT_WAL -DSQLITE_DEFAULT_MEMSTATUS=0
BASE    := -DKAICANVAS_VERSION=\"1.1.0\" -std=gnu11 -g -Wall -Wextra -fwrapv -pthread -I$(SRC) -I$(TP) -I$(TP)/sqlite
CFLAGS  := $(BASE) -O1 $(SAN)
OBJDIR  := build

CORE    := ink.c stroke.c page.c idlist.c paper.c inkcpu.c viewport.c gesture.c stickcursor.c touchring.c ktrace.c pacing.c \
           fileio.c store.c store_data.c library.c saver.c saver_jobs.c kvfs.c applog.c lang.c measure.c \
           export.c plainname.c util.c inktext.c image_impl.c pdf.c pdf_content.c pdffont.c shape.c hsv.c inkcut.c pixel.c symmetry.c layers.c brush.c lasso.c pagesize.c
DRAW    := tiles.c inkdraw_cpu.c gfx.c
APP     := app.c app_canvas.c app_draw.c app_text.c app_library.c app_panels.c app_menu.c app_measure.c prefs.c inktools.c app_mouse.c mousecore.c touch.c kinetic.c input.c notice.c theme.c app_pixel.c app_symmetry.c app_layers.c app_lasso.c app_new.c \
           languages.c background.c ui_hit.c approot.c app_update.c update.c updaterelease.c
TESTS   := test_main.c test_ink.c test_page.c test_render.c test_files.c test_store.c test_library.c test_saver.c \
           test_cuts.c cutdisk.c test_app.c test_measure.c test_mouse.c test_pacing.c mouse_sim.c preview/host_stubs.c \
           test_update.c test_export.c test_compat.c preview/update_host.c test_text.c test_pdf.c test_shape.c test_color.c test_paper.c test_guides.c test_cut.c test_pixel.c test_symmetry.c test_layers.c test_brush.c test_lasso.c test_pagesize.c test_menus.c
EMBED   := $(foreach l,de es fr it ja ko pt zh,preview/build/lang_$(l)_txt.c) preview/build/font_regular_ttf.c
# Every file operation goes through cutdisk.c: it records them, fails them, and refuses to open a file twice.
WRAP    := -Wl,--wrap=open,--wrap=write,--wrap=close,--wrap=fsync,--wrap=ftruncate,--wrap=remove,--wrap=rename,--wrap=fopen,--wrap=fclose
LDFLAGS := -pthread -lm -ljansson -lz $(WRAP)
NOASLR  := setarch $$(uname -m) -R
LIMIT   := timeout 900

.PHONY: run coverage tsan gl perf testcopy clean pdfcheck

run: $(OBJDIR)/test_main
	rm -rf /tmp/kaicanvas_test && mkdir -p /tmp/kaicanvas_test
	$(LIMIT) $(NOASLR) $(OBJDIR)/test_main $(GROUPS)

# The PDFs test_pdf.c, test_brush.c and test_pagesize.c leave, read by qpdf, poppler and MuPDF, and drawn against the CPU's picture.
pdfcheck: $(OBJDIR)/test_main
	rm -rf /tmp/kaicanvas_test && mkdir -p /tmp/kaicanvas_test
	$(LIMIT) $(NOASLR) $(OBJDIR)/test_main pdf brush pagesize
	sh pdfcheck.sh /tmp/kaicanvas_test/pdfcheck

coverage: run
	cd $(OBJDIR) && gcov -n *.gcda 2>/dev/null | grep -A1 "File '.*source/" | grep -v "^--"

$(OBJDIR)/sqlite3.o: $(TP)/sqlite/sqlite3.c
	@mkdir -p $(OBJDIR)
	$(CC) -O1 -g $(SQLITE_FLAGS) -c $< -o $@

preview/build/%_txt.c: ../data/%.txt preview/embed.py
	python3 preview/embed.py $< preview/build $*_txt

preview/build/%_ttf.c: ../data/%.ttf preview/embed.py
	python3 preview/embed.py $< preview/build $*_ttf

$(OBJDIR)/test_main: $(TESTS) check.h helpers.h cutdisk.h $(addprefix $(SRC)/,$(CORE) $(DRAW) $(APP)) $(wildcard $(SRC)/*.h) $(OBJDIR)/sqlite3.o $(EMBED)
	@mkdir -p $(OBJDIR)
	cd $(OBJDIR) && $(CC) $(BASE:-I%=-I../%) -I../preview/build -O1 $(SAN) --coverage \
		$(addprefix ../,$(TESTS)) ../../inputtest/source/series.c $(addprefix ../$(SRC)/,$(CORE) $(DRAW) $(APP)) \
		$(addprefix ../,$(EMBED)) sqlite3.o -o test_main $(SAN) $(LDFLAGS) --coverage

# The saver against the app's thread: races.
tsan: $(OBJDIR)/sqlite3.o
	$(CC) $(BASE) -O1 -fsanitize=thread tsan_saver.c $(addprefix $(SRC)/,$(CORE)) $(OBJDIR)/sqlite3.o -o $(OBJDIR)/tsan_saver -pthread -lm -lz
	rm -rf /tmp/kaicanvas_tsan && $(LIMIT) $(NOASLR) $(OBJDIR)/tsan_saver

GLSRC   := gltest.c $(addprefix $(SRC)/,inkgl.c gfx_gl.c gfx.c tiles.c $(filter-out saver.c saver_jobs.c library.c store.c store_data.c kvfs.c export.c plainname.c util.c pdf.c pdf_content.c pdffont.c,$(CORE)))
gl: $(OBJDIR)/gltest
	$(LIMIT) $(NOASLR) $(OBJDIR)/gltest

$(OBJDIR)/gltest: $(GLSRC) helpers.h $(wildcard $(SRC)/*.h) preview/build/font_regular_ttf.c
	@mkdir -p $(OBJDIR)
	$(CC) $(BASE) -Ipreview/build -O2 -DKAI_GPU $(GLSRC) preview/build/font_regular_ttf.c -o $@ -lEGL -lGLESv2 -lm

perf: $(OBJDIR)/sqlite3.o
	$(CC) $(BASE) -O2 perf.c $(addprefix $(SRC)/,$(CORE) $(DRAW)) $(OBJDIR)/sqlite3.o -o $(OBJDIR)/perf -pthread -lm -lz
	rm -rf /tmp/kaicanvas_perf && mkdir -p /tmp/kaicanvas_perf && $(LIMIT) $(OBJDIR)/perf

# What the console's test copy begins with (make_test_copy.c), into COPY.
COPY ?= build/testcopy
COPY_ARGS ?=
testcopy: $(OBJDIR)/sqlite3.o
	$(CC) $(BASE) -O1 $(SAN) make_test_copy.c $(addprefix $(SRC)/,$(CORE) prefs.c inktools.c) $(OBJDIR)/sqlite3.o -o $(OBJDIR)/make_test_copy -pthread -lm -lz
	mkdir -p $(COPY) && $(LIMIT) $(NOASLR) $(OBJDIR)/make_test_copy $(COPY) $(COPY_ARGS)

clean:
	rm -rf $(OBJDIR)
