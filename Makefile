# shade
# See LICENSE file for copyright and license details.

VERSION ?= 0.1.0
CC      ?= cc

CFLAGS ?= -Os
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Wpointer-arith -Wshadow -Wstrict-prototypes \
	-Wmissing-prototypes -Wold-style-definition -Wformat=2 -Wconversion -Wsign-conversion

PKG_CONFIG ?= pkg-config
CPPFLAGS += -MMD -MP -DVERSION=\"$(VERSION)\" $(shell $(PKG_CONFIG) --cflags libsystemd)
LIBS     := $(shell $(PKG_CONFIG) --libs libsystemd) -lm

PREFIX    ?= /usr/local
MANPREFIX ?= $(PREFIX)/share/man

SRC := $(wildcard src/*.c)
OBJ := $(SRC:src/%.c=build/%.o)
BIN := shade

.PHONY: all clean install uninstall test

all: build/$(BIN)

build/$(BIN): $(OBJ)
	$(CC) $(LDFLAGS) $(OBJ) -o $@ $(LIBS)

build/%.o: src/%.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build:
	@mkdir -p $@

clean:
	rm -rf build

install: all
	install -Dm755 build/$(BIN) $(DESTDIR)$(PREFIX)/bin/$(BIN)
	install -d $(DESTDIR)$(MANPREFIX)/man1
	sed "s/VERSION/$(VERSION)/g" < docs/$(BIN).1 > $(DESTDIR)$(MANPREFIX)/man1/$(BIN).1
	chmod 644 $(DESTDIR)$(MANPREFIX)/man1/$(BIN).1

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(BIN) $(DESTDIR)$(MANPREFIX)/man1/$(BIN).1

test: all
	@sh tests/run.sh build/$(BIN)

-include $(OBJ:.o=.d)
