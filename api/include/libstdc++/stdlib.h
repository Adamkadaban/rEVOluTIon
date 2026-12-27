// Used instead of the compiler's header, which expects functions that are not here.
#ifndef _GLIBCXX_INCLUDE_NEXT_C_HEADERS
#include <cstdlib>
using std::abs;
#else
#include_next <stdlib.h>
#endif
