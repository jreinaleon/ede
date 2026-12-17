# Set emacs mode -*- Makefile -*-
## Process this file with Automake to make a Makefile.in file

SUBDIRS = locale

CFLAGS = -O2
CXXFLAGS = -O2

bin_PROGRAMS = emastermind
emastermind_SOURCES = mm.cpp ui.cpp 
	
emastermind_LDFLAGS = `@FLTK_CONFIG@ --ldflags`
INCLUDES = `@FLTK_CONFIG@ --cxxflags` -DPREFIX=\"$(prefix)\"

strip: emastermind
	strip -R .comment -R .note emastermind
