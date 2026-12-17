# Set emacs mode -*- Makefile -*-
## Process this file with Automake to make a Makefile.in file

SUBDIRS = locale

CFLAGS = -O2
CXXFLAGS = -O2

bin_PROGRAMS = equbix
equbix_SOURCES = qubix.cpp
	
equbix_LDFLAGS = `@FLTK_CONFIG@ --ldflags`
INCLUDES = `@FLTK_CONFIG@ --cxxflags` -DPREFIX=\"$(prefix)\"

strip: equbix
	strip -R .comment -R .note equbix
