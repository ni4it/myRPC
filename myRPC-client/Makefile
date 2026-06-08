# Makefile for myRPC-client
#
# Targets:
#   all   - build the myRPC-client binary
#   clean - remove objects, binary and packaging artefacts
#   deb   - build a .deb package

CC      ?= gcc
CFLAGS  ?= -std=gnu11 -Wall -Wextra -O2 -g
CPPFLAGS += -I../common
LDFLAGS ?=

BIN      = myRPC-client
SRC      = src/myRPC-client.c ../common/proto.c ../common/config.c
OBJ      = $(SRC:.c=.o)

PREFIX  ?= /usr
BINDIR   = $(PREFIX)/bin

PKG      = myrpc-client
VERSION  = 1.0.0
ARCH    := $(shell dpkg --print-architecture 2>/dev/null || echo amd64)
DEBDIR   = $(PKG)_$(VERSION)_$(ARCH)

.PHONY: all clean deb install

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) -o $@ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

install: $(BIN)
	install -d $(DESTDIR)$(BINDIR)
	install -m 0755 $(BIN) $(DESTDIR)$(BINDIR)/$(BIN)

clean:
	rm -f $(OBJ) $(BIN)
	rm -rf $(DEBDIR) *.deb

# Build a binary deb package using the debian/ control files.
deb: all
	rm -rf $(DEBDIR)
	install -d $(DEBDIR)/DEBIAN
	install -d $(DEBDIR)$(BINDIR)
	install -m 0755 $(BIN) $(DEBDIR)$(BINDIR)/$(BIN)
	install -m 0644 debian/control $(DEBDIR)/DEBIAN/control
	dpkg-deb --build --root-owner-group $(DEBDIR)
	@echo "Built $(DEBDIR).deb"
