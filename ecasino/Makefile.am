# Set emacs mode -*- Makefile -*-
## Process this file with Automake to make a Makefile.in file

SUBDIRS = cards help locale

CFLAGS = -O2
CXXFLAGS = -O2

bin_PROGRAMS = ecasino
ecasino_SOURCES = mainwindow.cpp main.cpp cards.cpp desk.cpp
	
ecasino_LDFLAGS = `@FLTK_CONFIG@ --ldflags`
INCLUDES = `@FLTK_CONFIG@ --cxxflags` -DPREFIX=\"$(prefix)\"

strip: ecasino
	strip -R .comment -R .note ecasino
