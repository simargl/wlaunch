#ifndef _FILES_H_
#define _FILES_H_

#include <string>
#include <vector>

struct FileHit
{
    std::string path, name;
    std::string dir;  /* the folder it is in, with ~ for the home folder */
    bool isDir;
};

/* Files and folders whose names contain all the words of the query: the
 * recently used documents of the desktop first, then those found in `dirs`
 * (comma separated; empty: Documents, Downloads, Desktop, Pictures, Music and
 * Videos). The folders are read once, when this is first called. */
std::vector<FileHit> searchFiles(const std::string &query, const std::string &dirs, size_t limit);

/* the documents most recently used, newest first, from the desktop's list */
std::vector<FileHit> recentFiles(size_t limit);

/* the name of the icon for the kind of file */
std::string fileIconName(const FileHit &hit);

#endif
