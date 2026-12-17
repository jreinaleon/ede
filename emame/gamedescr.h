#ifndef GAMEDESCR_H
#define GAMEDESCR_H

#include "mstr.h"

struct VideoMode {
  uint x, y;

  VideoMode (uint ax, uint ay) : x(ax), y(ay) {};
  VideoMode () : x(0), y(0) {};
};

struct GameDescr {
  char sname[12];
  char FullName[64];
  char Manufacturer[64];
  char Year[8];
  bool present;
  VideoMode vm;

  GameDescr () : present(0), vm() { blank(); };
  void blank();
};

extern void buf_encode (const GameDescr &gd, mstr &buf);
extern void buf_decode (GameDescr &gd, const mstr &buf);

#endif
