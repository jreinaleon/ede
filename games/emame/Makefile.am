# Set emacs mode -*- Makefile -*-
## Process this file with Automake to make a Makefile.in file

SUBDIRS = doc

CFLAGS = -O2
CXXFLAGS = -O2

bin_PROGRAMS = emame
emame_SOURCES = \
  emame.cpp main.cpp callbacks.cpp envinfo.cpp mquery.cpp gamedescr.cpp \
  mstr.cpp gamesdb.cpp mamestart.cpp mameout.cpp output_win.cpp \
  db_wait.cpp gameslist.cpp about.cpp xmame_cfg.cpp general_opt.cpp
  
emame_LDFLAGS := $(shell @FLTK_CONFIG@ --ldflags) -lstdc++ -lz
INCLUDES := $(shell @FLTK_CONFIG@ --cxxflags) -DPREFIX=\"$(prefix)\"

strip: emame
	strip -R .comment -R .note emame
