#include <vector>

#include "gamedescr.h"
#include "mameconf.h"

extern void     mame_query              (std::vector<GameDescr> &list);
extern void     read_mame_config        ();
extern void     find_roms               (const mstr &rompath,
					 std::vector<GameDescr> &lista);
