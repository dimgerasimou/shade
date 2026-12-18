# shade
# See LICENSE file for copyright and license details.

VERSION ?= 0.1.0
CC      ?= cc

CFLAGS ?= -Os
CFLAGS += -std=c23 -Wall -Wextra -Wpedantic -Wpointer-arith -Wshadow -Wstrict-prototypes \
	-Wmissing-prototypes -Wold-style-definition -Wformat=2 -Wconversion -Wsign-conversion

PKG_CONFIG ?= pkg-config

CPPFLAGS += -MMD -MP -DVERSION=\"${VERSION}\" $(shell $(PKG_CONFIG) --cflags libsystemd)
LIBS     := $(shell $(PKG_CONFIG) --libs libsystemd) -lm

PREFIX    ?= /usr/local
MANPREFIX ?= ${PREFIX}/share/man
BASHCOMPDIR ?= ${PREFIX}/share/bash-completion/completions
ZSHCOMPDIR  ?= ${PREFIX}/share/zsh/site-functions
FISHCOMPDIR ?= ${PREFIX}/share/fish/vendor_completions.d

SRCDIR   := src
BUILDDIR := build
BINDIR   := $(BUILDDIR)/bin
OBJDIR   := $(BUILDDIR)/obj
DOCDIR   := docs

BIN := shade

SRCS := shade.c config.c device.c ddc.c util.c
OBJS := $(SRCS:%.c=$(OBJDIR)/%.o)
DEPS := $(OBJS:.o=.d)

TARGET := $(BINDIR)/$(BIN)

COLOR  ?= 1
PRINTF ?= printf

ifeq ($(COLOR),0)
COLOR_RESET  :=
COLOR_GREEN  :=
COLOR_YELLOW :=
COLOR_BLUE   :=
COLOR_CYAN   :=
else
COLOR_RESET  := \033[0m
COLOR_GREEN  := \033[1;32m
COLOR_YELLOW := \033[1;33m
COLOR_BLUE   := \033[1;34m
COLOR_CYAN   := \033[1;36m
endif

all: $(TARGET)

$(TARGET): $(OBJS) | $(BINDIR)
	@$(PRINTF) "$(COLOR_GREEN)Linking:$(COLOR_RESET) %s\n" "$@"
	@$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

$(OBJDIR)/%.o: $(SRCDIR)/%.c | $(OBJDIR)
	@$(PRINTF) "$(COLOR_BLUE)Compiling:$(COLOR_RESET) %s\n" "$@"
	@$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BINDIR) $(OBJDIR):
	@mkdir -p $@

clean:
	@$(PRINTF) "$(COLOR_YELLOW)Cleaning:$(COLOR_RESET) %s\n" "$(BUILDDIR)"
	@rm -rf $(BUILDDIR)

install: all
	@$(PRINTF) "$(COLOR_CYAN)Installing $(BIN) at:$(COLOR_RESET) %s\n" "$(DESTDIR)$(PREFIX)/bin"
	@install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/$(BIN)
	@$(PRINTF) "$(COLOR_CYAN)Installing man page at:$(COLOR_RESET) %s\n" "$(DESTDIR)$(MANPREFIX)/man1"
	@install -d $(DESTDIR)$(MANPREFIX)/man1
	@sed "s/VERSION/$(VERSION)/g" < $(DOCDIR)/$(BIN).1 > $(DESTDIR)$(MANPREFIX)/man1/$(BIN).1
	@chmod 644 $(DESTDIR)$(MANPREFIX)/man1/$(BIN).1
	@$(PRINTF) "$(COLOR_CYAN)Installing shell completions at:$(COLOR_RESET) %s\n" "$(DESTDIR)$(PREFIX)/share"
	@install -Dm644 completions/$(BIN).bash $(DESTDIR)$(BASHCOMPDIR)/$(BIN)
	@install -Dm644 completions/_$(BIN)     $(DESTDIR)$(ZSHCOMPDIR)/_$(BIN)
	@install -Dm644 completions/$(BIN).fish $(DESTDIR)$(FISHCOMPDIR)/$(BIN).fish
	@$(PRINTF) "\n$(COLOR_GREEN)Installed.$(COLOR_RESET) Optional config: %s\n" \
		'$$XDG_CONFIG_HOME/$(BIN)/config.ini (default ~/.config/$(BIN)/config.ini)'

uninstall:
	@$(PRINTF) "$(COLOR_CYAN)Uninstalling $(BIN) from:$(COLOR_RESET) %s\n" "$(DESTDIR)$(PREFIX)/bin"
	@rm -f $(DESTDIR)$(PREFIX)/bin/$(BIN) $(DESTDIR)$(MANPREFIX)/man1/$(BIN).1
	@rm -f $(DESTDIR)$(BASHCOMPDIR)/$(BIN) $(DESTDIR)$(ZSHCOMPDIR)/_$(BIN) \
	       $(DESTDIR)$(FISHCOMPDIR)/$(BIN).fish

.PHONY: all clean install uninstall

-include $(DEPS)
