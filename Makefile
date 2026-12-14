# Moisture Rule Compiler - Jarwin Worquie Monboe | 26233 | Group A
CC     = gcc
CFLAGS = -std=c11 -Wall -Wextra -O2

all: moisture_cli moisture_gui

moisture_cli: ast.c main_cli.c ast.h
	$(CC) $(CFLAGS) -o moisture_cli ast.c main_cli.c

moisture_gui: ast.c gui.c ast.h
	$(CC) $(CFLAGS) -o moisture_gui ast.c gui.c `pkg-config --cflags --libs gtk+-3.0`

# Windows (MinGW gcc, e.g. from MSYS2 / Code::Blocks / w64devkit): make win
win:
	$(CC) $(CFLAGS) -o moisture_cli.exe ast.c main_cli.c
	$(CC) $(CFLAGS) -o moisture_gui.exe ast.c gui_win32.c -mwindows

clean:
	rm -f moisture_cli moisture_gui moisture_cli.exe moisture_gui.exe
