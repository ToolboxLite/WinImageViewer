# Same toolchain as WinToolboxLite: MinGW-w64, windres and GNU make.
# Run from MSYS2 UCRT64 or w64devkit.
CC      := gcc
WINDRES ?= windres
BUILD   := build
TARGET  := $(BUILD)/WinImageViewer.exe
RES_OBJ := $(BUILD)/app.res.o
SRCS    := src/main.c src/image.c src/theme.c tests/selftest.c
HEADERS := src/platform.h src/image.h src/resource.h src/icons.h src/theme.h src/version.h
CFLAGS  := -std=c11 -O2 -Wall -Wextra -Wpedantic -Isrc -DUNICODE -D_UNICODE \
           -finput-charset=UTF-8 -fexec-charset=UTF-8
LDFLAGS := -municode -mwindows -static -s
LIBS    := -lgdiplus -lwindowscodecs -lcomdlg32 -lcomctl32 -lshell32 -lshlwapi -luser32 -lgdi32 -lole32 -ladvapi32 -ldwmapi -luxtheme -lm

.PHONY: all test clean
all: $(TARGET)

$(BUILD):
	mkdir -p $(BUILD)

$(RES_OBJ): res/app.rc res/icon.ico res/app.manifest src/resource.h src/version.h | $(BUILD)
	$(WINDRES) -I src -O coff res/app.rc -o $@

$(TARGET): $(SRCS) $(HEADERS) $(RES_OBJ) | $(BUILD)
	$(CC) $(CFLAGS) $(SRCS) $(RES_OBJ) $(LDFLAGS) $(LIBS) -o $@

test: $(TARGET)
	mkdir -p $(BUILD)/test-output
	./$(TARGET) --selftest $(BUILD)/test-output
	cat $(BUILD)/test-output/selftest.txt

clean:
	rm -rf $(BUILD)
