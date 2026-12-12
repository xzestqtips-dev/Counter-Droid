#pragma once
// Windows-only string functions used by pm_shared.
#include <strings.h>
#ifndef stricmp
#define stricmp strcasecmp
#define strnicmp strncasecmp
#endif
