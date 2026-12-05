#ifndef _ICONS_H_
#define _ICONS_H_

#include <string>
#include "Canvas.h"

/* The icon an application names: a file path, or a name looked up in the icon
 * themes. The longer side of the result is `size`; empty if nothing is found. */
Bitmap appIcon(const std::string &icon, int size);

#endif
