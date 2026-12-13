/* KOS builds only.  KallistiOS's own banner.o names the user and the machine that built the library, and every program
   carries that string.  These three replace it (banner.o is then not linked), so the discs given out hold no name. */
#include <kos/banner.h>

const char *kos_get_banner(void) { return "KallistiOS\n"; }
const char *kos_get_license(void) { return "KallistiOS: see its doc/LICENSE.md"; }
const char *kos_get_authors(void) { return "The KallistiOS authors, see its doc/AUTHORS"; }
