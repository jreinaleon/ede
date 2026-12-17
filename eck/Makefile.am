# Set emacs mode -*- Makefile -*-
## Process this file with Automake to make a Makefile.in file

SUBDIRS = images

CFLAGS = -O2
CXXFLAGS = -O2

bin_PROGRAMS = eck
eck_SOURCES = main.cpp Board.cpp
	
eck_LDFLAGS = `@FLTK_CONFIG@ --ldflags`
INCLUDES = `@FLTK_CONFIG@ --cxxflags` -DPREFIX=\"$(prefix)\"

strip: eck
	strip -R .comment -R .note eck
