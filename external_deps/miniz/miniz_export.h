#pragma once

/* miniz is built statically into BusinessDeskApi. Keep its public symbols
 * local to this executable rather than generating an export header. */
#ifndef MINIZ_EXPORT
#define MINIZ_EXPORT
#endif
#ifndef MINIZ_NO_EXPORT
#define MINIZ_NO_EXPORT
#endif
