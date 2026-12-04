CC ?= gcc
AR ?= ar
CFLAGS = -ansi -O3 -fpic -pedantic -g -Wall -Wno-unused
LFLAGS = -fpic
ECFLAGS = -std=c99 -O3 -g

LIBDIR = $(PREFIX)/lib
PREFIX ?= /usr/local

OBJECT = tgc.o
STATIC = libtgc.a
DYNAMIC = libtgc.so

all: $(STATIC) $(DYNAMIC)

$(OBJECT): tgc.c tgc.h
	$(CC) -c $(CFLAGS) tgc.c

$(DYNAMIC): $(OBJECT)
	$(CC) -shared -o $@ $^

$(STATIC): $(OBJECT)
	$(AR) rcs $@ $^

install: all
	mkdir -p $(PREFIX)/lib $(PREFIX)/include
	cp -f $(STATIC) $(PREFIX)/lib/libtgc.a
	cp -f $(DYNAMIC) $(PREFIX)/lib/libtgc.so
	cp -f tgc.h $(PREFIX)/include/tgc.h
	-ldconfig

clean:
	rm -rf $(STATIC) $(DYNAMIC) $(OBJECT)
