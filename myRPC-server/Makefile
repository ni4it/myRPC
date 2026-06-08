# Makefile for myRPC-server
#
# Targets:
#   all   - build the myRPC-server binary
#   clean - remove objects, binary and packaging artefacts
#   deb   - build a .deb package

CC      ?= gcc
CFLAGS  ?= -std=gnu11 -Wall -Wextra -O2 -g
CPPFLAGS += -I../common
LDFLAGS ?=

BIN      = myRPC-server
SRC      = src/myRPC-server.c ../common/proto.c ../common/config.c
OBJ      = $(SRC:.c=.o)

PREFIX  ?= /usr
BINDIR   = $(PREFIX)/sbin
CONFDIR  = /etc/myRPC

PKG      = myrpc-server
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
	install -d $(DESTDIR)$(CONFDIR)
	install -m 0644 config/myRPC.conf  $(DESTDIR)$(CONFDIR)/myRPC.conf
	install -m 0644 config/users.conf  $(DESTDIR)$(CONFDIR)/users.conf
	install -d $(DESTDIR)/lib/systemd/system
	install -m 0644 config/myRPC-server.service \
	  $(DESTDIR)/lib/systemd/system/myRPC-server.service

clean:
	rm -f $(OBJ) $(BIN)
	rm -rf $(DEBDIR) *.deb

deb: all
	rm -rf $(DEBDIR)
	install -d $(DEBDIR)/DEBIAN
	install -d $(DEBDIR)$(BINDIR)
	install -d $(DEBDIR)$(CONFDIR)
	install -d $(DEBDIR)/lib/systemd/system
	install -m 0755 $(BIN) $(DEBDIR)$(BINDIR)/$(BIN)
	install -m 0644 config/myRPC.conf $(DEBDIR)$(CONFDIR)/myRPC.conf
	install -m 0644 config/users.conf $(DEBDIR)$(CONFDIR)/users.conf
	install -m 0644 config/myRPC-server.service \
	  $(DEBDIR)/lib/systemd/system/myRPC-server.service
	install -m 0644 debian/control  $(DEBDIR)/DEBIAN/control
	install -m 0644 debian/conffiles $(DEBDIR)/DEBIAN/conffiles
	install -m 0755 debian/postinst $(DEBDIR)/DEBIAN/postinst
	install -m 0755 debian/prerm    $(DEBDIR)/DEBIAN/prerm
	dpkg-deb --build --root-owner-group $(DEBDIR)
	@echo "Built $(DEBDIR).deb"
