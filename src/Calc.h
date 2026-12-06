#ifndef _CALC_H_
#define _CALC_H_

#include <string>

/* Arithmetic typed into the search box. Plain sums such as "2+3*4" or "(10-4)/3"
 * count as soon as they have an operator; with a leading "=" the functions sqrt,
 * sin, cos, tan, asin, acos, atan, log, ln, exp, abs, floor, ceil, round and
 * the constants pi and e work too. A comma may stand for the decimal point.
 * False if the text is not a sum, or has no result (division by zero). */
bool calculate(const std::string &text, std::string &result);

#endif
