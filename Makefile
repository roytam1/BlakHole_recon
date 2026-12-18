CC = gcc
CFLAGS = -std=c89 -pedantic -Wall -Wextra -O2

all: arccomp.exe arcext.exe

arccomp.exe: src/arccomp.c src/bh_util.c src/bh.h
	$(CC) $(CFLAGS) -o $@ src/arccomp.c src/bh_util.c

arcext.exe: src/arcext.c src/bh_util.c src/bh.h
	$(CC) $(CFLAGS) -o $@ src/arcext.c src/bh_util.c

clean:
	-del /q arccomp.exe arcext.exe arccomp.obj arcext.obj bh_util.obj 2>nul
