#ifndef _FONTS_H_
#define _FONTS_H_

#include <string>
#include "Canvas.h"

/* the label font from "path/size", or a common one if that can't be loaded,
 * and a smaller one for secondary text */
void loadFonts(const std::string &spec, TextFont &font, TextFont &small);

/* cut a label to a width, ending in "..." */
std::string fit(TextFont &font, const std::string &label, int maxW);

#endif
