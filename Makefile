# Simple Makefile for wlaunch. Needs g++, make, pkg-config, libx11 and imlib2 (dev packages).

CXX      ?= g++
CXXFLAGS ?= -O2 -Wall
PKG_CONFIG ?= pkg-config

PREFIX  ?= /usr
BINDIR  ?= $(PREFIX)/bin
DOCDIR  ?= $(PREFIX)/share/doc/wlaunch
VERSION ?= dev

PKGS = x11 imlib2

DEFS = -DVERSION='"$(VERSION)"'

SRCS = $(addprefix src/, Main.cc Apps.cc Match.cc Calc.cc Files.cc Icons.cc Settings.cc Fonts.cc Power.cc Canvas.cc Scrollbar.cc XUtil.cc)
OBJS = $(SRCS:.cc=.o)
DEPS = $(OBJS:.o=.d)

ALL_CXXFLAGS = $(CXXFLAGS) $(DEFS) -Isrc $(shell $(PKG_CONFIG) --cflags $(PKGS)) -MMD -MP
LIBS = $(shell $(PKG_CONFIG) --libs $(PKGS))

all: wlaunch

wlaunch: $(OBJS)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LIBS)

%.o: %.cc
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c -o $@ $<

clean:
	$(RM) wlaunch $(OBJS) $(DEPS)

install: wlaunch
	install -Dm755 wlaunch $(DESTDIR)$(BINDIR)/wlaunch
	install -Dm644 data/wlaunch.conf $(DESTDIR)$(DOCDIR)/wlaunch.conf.example
	install -Dm644 data/wlaunch.png $(DESTDIR)$(PREFIX)/share/pixmaps/wlaunch.png

uninstall:
	$(RM) $(DESTDIR)$(BINDIR)/wlaunch $(DESTDIR)$(DOCDIR)/wlaunch.conf.example \
		$(DESTDIR)$(PREFIX)/share/pixmaps/wlaunch.png

.PHONY: all clean install uninstall

-include $(DEPS)
