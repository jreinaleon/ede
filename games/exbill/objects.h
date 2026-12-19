#ifndef OBJECTS_H
#define OBJECTS_H

#include "i18n.h"

#include <stdio.h>
#include <errno.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#if defined(WIN32) && !defined(__CYGWIN__)
#else
#include <unistd.h>
#endif

#include <time.h>

#include "Horde.h"
#include "Network.h"
#include "Library.h"
#include "Bucket.h"
#include "Spark.h"
#include "Game.h"
#include "Scorelist.h"

extern Horde bill;
extern Network net;
extern Library OS;
extern Bucket bucket;
extern Spark spark;
extern Scorelist scores;
extern Game game;
extern Picture icon;

#endif
