#include "EdeIntegration.h"

#include "config.h"

#if HAVE_EDELIB
#include <edelib/Resource.h>
#endif

namespace glimmer {

std::string ede_preferred_terminal() {
#if HAVE_EDELIB
    // Same file and key as ede-launch: user file first, then the system one.
    edelib::Resource r;
    if (!r.load("ede-launch"))
        return {};
    char buf[256] = {0};
    if (r.get("Preferred", "terminal", buf, sizeof buf) && buf[0])
        return buf;
#endif
    return {};
}

}  // namespace glimmer
