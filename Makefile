# Makefile — CircuitVisualizer (кросс-сборка под Windows x64)
#
# Требуется MinGW-w64:
#   x86_64-w64-mingw32-gcc, x86_64-w64-mingw32-windres
#
# Цели:
#   make          — собрать circuitVisualizer.exe
#   make clean    — удалить артефакты сборки
#   make run      — запустить через wine

CC       := x86_64-w64-mingw32-gcc
WINDRES  := x86_64-w64-mingw32-windres
TARGET   := circuitVisualizer.exe

# Исходники (рекурсивный обход подкаталогов src/)
SRCS     := $(wildcard src/*.c) \
            $(wildcard src/core/*.c) \
            $(wildcard src/core/elements/*.c) \
            $(wildcard src/render/*.c) \
            $(wildcard src/ui/*.c) \
            $(wildcard src/io/*.c)

OBJDIR   := build
OBJS     := $(patsubst %.c,$(OBJDIR)/%.o,$(SRCS))
RES      := $(OBJDIR)/res/app.res

CFLAGS   := -std=c11 -O2 -Wall -Wextra -municode \
            -DUNICODE -D_UNICODE \
            -Isrc -Isrc/core -Isrc/render -Isrc/ui -Isrc/io

LDFLAGS  := -mwindows -municode
LDLIBS   := -lgdi32 -lgdiplus -lcomdlg32 -lcomctl32 -luser32 -lkernel32 -lole32

.PHONY: all clean run test
GFXTESTBIN := build/test_gfx
EDTESTBIN  := build/test_editor
SCTESTBIN  := build/test_scope
STRTESTBIN := build/test_stress

all: $(TARGET)

$(TARGET): $(OBJS) $(RES)
	$(CC) $(OBJS) $(RES) -o $@ $(LDFLAGS) $(LDLIBS)
	@echo "==> Собрано: $@"

$(OBJDIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

ICONS    := $(wildcard res/icons/*.png)

$(RES): res/app.rc res/app.ico res/app.manifest res/resource.h res/icons.rc res/icons.h $(ICONS)
	@mkdir -p $(dir $@)
	$(WINDRES) -I res -O coff res/app.rc -o $@

clean:
	rm -rf $(OBJDIR) $(TARGET) $(TESTBIN) $(GFXTESTBIN) $(EDTESTBIN) $(SCTESTBIN) $(STRTESTBIN)
	@echo "==> Очищено."

run: $(TARGET)
	wine $(TARGET)

# ------------------------------------------------------------------
# Тесты численного ядра (сборка нативным компилятором хоста).
# ------------------------------------------------------------------
TESTCC  := cc
TESTBIN := build/test_core

CORE_SRCS := src/core/sim.c src/core/lu.c src/core/elm.c src/core/factory.c \
             src/core/gfx.c src/core/editor.c src/core/serialize.c \
             src/core/scope.c \
             src/render/scene.c \
             $(wildcard src/core/elements/*.c)

test: $(TESTBIN) $(GFXTESTBIN) $(EDTESTBIN) $(SCTESTBIN) $(STRTESTBIN)
	@echo "==> Запуск тестов ядра..."
	@./$(TESTBIN)
	@echo "==> Запуск тестов графики..."
	@./$(GFXTESTBIN)
	@echo "==> Запуск тестов редактора..."
	@./$(EDTESTBIN)
	@echo "==> Запуск тестов осциллографа..."
	@./$(SCTESTBIN)
	@echo "==> Стресс-тест..."
	@./$(STRTESTBIN)

$(TESTBIN): $(CORE_SRCS) tests/test_core.c
	@mkdir -p $(dir $@)
	$(TESTCC) -std=c11 -Wall -Wextra -Isrc/core -Isrc -Isrc/render \
	    $(CORE_SRCS) tests/test_core.c -o $@ -lm

$(GFXTESTBIN): $(CORE_SRCS) tests/test_gfx.c
	@mkdir -p $(dir $@)
	$(TESTCC) -std=c11 -Wall -Wextra -Isrc/core -Isrc -Isrc/render \
	    $(CORE_SRCS) tests/test_gfx.c -o $@ -lm

EDTESTBIN := build/test_editor

$(EDTESTBIN): $(CORE_SRCS) tests/test_editor.c
	@mkdir -p $(dir $@)
	$(TESTCC) -std=c11 -Wall -Wextra -Isrc/core -Isrc -Isrc/render \
	    $(CORE_SRCS) tests/test_editor.c -o $@ -lm

$(SCTESTBIN): $(CORE_SRCS) tests/test_scope.c
	@mkdir -p $(dir $@)
	$(TESTCC) -std=c11 -Wall -Wextra -Isrc/core -Isrc -Isrc/render \
	    $(CORE_SRCS) tests/test_scope.c -o $@ -lm

$(STRTESTBIN): $(CORE_SRCS) tests/test_stress.c
	@mkdir -p $(dir $@)
	$(TESTCC) -std=c11 -Wall -Wextra -Isrc/core -Isrc -Isrc/render \
	    $(CORE_SRCS) tests/test_stress.c -o $@ -lm
