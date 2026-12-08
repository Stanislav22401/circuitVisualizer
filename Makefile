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
LDLIBS   := -lgdi32 -lcomdlg32 -lcomctl32 -luser32 -lkernel32 -lole32

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(OBJS) $(RES)
	$(CC) $(OBJS) $(RES) -o $@ $(LDFLAGS) $(LDLIBS)
	@echo "==> Собрано: $@"

$(OBJDIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(RES): res/app.rc res/app.ico res/resource.h
	@mkdir -p $(dir $@)
	$(WINDRES) -I res -O coff $< -o $@

clean:
	rm -rf $(OBJDIR) $(TARGET)
	@echo "==> Очищено."

run: $(TARGET)
	wine $(TARGET)
