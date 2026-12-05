#ifndef _MATCH_H_
#define _MATCH_H_

#include <map>
#include <string>
#include <vector>
#include "Apps.h"

/* Indexes of the applications that match the query, best first. Words in the
 * query all have to match; letters may be spread out ("ffx" finds Firefox).
 * With no query, the ones started most often come first. */
std::vector<int> search(const std::vector<App> &apps, const std::string &query,
        const std::map<std::string, int> &history);

#endif
