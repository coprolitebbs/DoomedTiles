# Интерактивная сказка «Белоснежка» — сборка.
#
# Linux / macOS:
#   make
#   ./fairy snow_white.txt
#
# Windows (MSYS2 / MINGW64):
#   mingw32-make
#   .\fairy.exe snow_white.txt
#
# Разовая сборка без make:
#   gcc -O2 -Wall -Wextra -Wpedantic -std=c99 -o fairy main.c posix_funcs.c

CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra -Wpedantic -std=c99

ifeq ($(OS),Windows_NT)
  TARGET := fairy.exe
else
  TARGET := fairy
endif

OBJS := main.o posix_funcs.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

main.o: main.c fairy.h posix_funcs.h
	$(CC) $(CFLAGS) -c main.c

posix_funcs.o: posix_funcs.c posix_funcs.h fairy.h
	$(CC) $(CFLAGS) -c posix_funcs.c

run: $(TARGET)
	./$(TARGET) snow_white.txt

check: $(TARGET)
	./$(TARGET) snow_white.txt < /dev/null

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all run check clean
