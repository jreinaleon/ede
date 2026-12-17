# Set emacs mode -*- Makefile -*-
## Process this file with Automake to make a Makefile.in file

SUBDIRS = pixmaps locale

CFLAGS = -O2
CXXFLAGS = -O2

bin_PROGRAMS = exbill
exbill_SOURCES = Bucket.cpp Cable.cpp Computer.cpp Game.cpp Horde.cpp \
	Library.cpp Monster.cpp Network.cpp Scorelist.cpp Spark.cpp \
	Picture.cpp x11-fltk.cpp x11.cpp 
	
exbill_LDFLAGS = `@FLTK_CONFIG@ --ldflags`
INCLUDES = `@FLTK_CONFIG@ --cxxflags` -DPREFIX=\"$(prefix)\"

strip: exbill
	strip -R .comment -R .note exbill
