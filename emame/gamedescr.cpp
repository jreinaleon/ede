#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gamedescr.h"

void
GameDescr::blank()
{
  this->sname[0] = 0;
  this->FullName[0] = 0;
  this->Manufacturer[0] = 0;
  this->Year[0] = 0;
  this->vm.x = this->vm.y = 0;
}

void
buf_decode (GameDescr &gd, const mstr &buf)
{
  int rv;

  rv = sscanf (buf.cstr(), 
	       "%8s\t" \
	       "%63[^\t\n]\t" \
	       "%63[^\t\n]\t" \
	       "%4s\t" \
	       "%i %i",
	       gd.sname, gd.FullName, gd.Manufacturer, gd.Year,
	       & gd.vm.x, & gd.vm.y);
  
  if (rv < 6)
    gd.blank();
}

void
buf_encode (const GameDescr &gd, mstr &buf)
{
  char linea[256];

  sprintf (linea, "%s\t%s\t%s\t%4s\t%i %i",
	   gd.sname, gd.FullName, gd.Manufacturer, gd.Year,
	   gd.vm.x, gd.vm.y);

  buf = (const char *) linea;
}
