#include <algorithm>
#include <dirent.h>
#include <fstream>
#include <set>
#include <sstream>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "Apps.h"
#include "Files.h"
#include "XUtil.h"

namespace {

const size_t MAX_ENTRIES = 40000;
const int MAX_DEPTH = 5;
const long long MAX_MS = 250;

struct Entry
{
    std::string path, name, low;
    bool dir;
    int recent; /* 0: not recent; else 1 and up, higher for newer */
};

std::vector<Entry> known;
bool built = false;
std::string homeDir;

std::string trim(const std::string &s)
{
    size_t from = s.find_first_not_of(" \t\r"), to = s.find_last_not_of(" \t\r");
    return from == std::string::npos ? "" : s.substr(from, to - from + 1);
}

bool boundary(char c)
{
    return c == ' ' || c == '-' || c == '_' || c == '.' || c == '/';
}

std::string expand(const std::string &path)
{
    if (path.compare(0, 2, "~/") == 0) return homeDir + path.substr(1);
    if (path == "~") return homeDir;
    if (path.compare(0, 6, "$HOME/") == 0) return homeDir + path.substr(5);
    return path;
}

bool isFolder(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::string baseName(const std::string &path)
{
    return path.substr(path.rfind('/') + 1);
}

void initHome()
{
    const char *home = getenv("HOME");
    homeDir = home ? home : "";
}

/* the folder is shown with ~ for the home folder */
FileHit makeHit(const std::string &path, bool dir)
{
    FileHit h;
    h.path = path;
    h.name = baseName(path);
    h.isDir = dir;
    std::string folder = path.substr(0, path.size() - h.name.size() - 1);
    if (!homeDir.empty() && folder.compare(0, homeDir.size(), homeDir) == 0
            && (folder.size() == homeDir.size() || folder[homeDir.size()] == '/'))
        folder = "~" + folder.substr(homeDir.size());
    h.dir = folder.empty() ? "/" : folder;
    return h;
}

void add(const std::string &path, bool dir, int recent)
{
    Entry e;
    e.path = path;
    e.name = baseName(path);
    e.low = lowerCase(e.name);
    e.dir = dir;
    e.recent = recent;
    known.push_back(e);
}

/* the folders of the desktop's user directories, or the usual names */
std::vector<std::string> userDirs()
{
    std::vector<std::string> out;
    const char *xdg = getenv("XDG_CONFIG_HOME");
    std::string conf = xdg && *xdg == '/' ? xdg : homeDir + "/.config";
    static const char *const keys[] = { "XDG_DOCUMENTS_DIR", "XDG_DOWNLOAD_DIR", "XDG_DESKTOP_DIR",
            "XDG_PICTURES_DIR", "XDG_MUSIC_DIR", "XDG_VIDEOS_DIR" };

    std::ifstream in((conf + "/user-dirs.dirs").c_str());
    std::string line;
    while (std::getline(in, line))
        for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++)
        {
            std::string key = std::string(keys[k]) + "=";
            if (line.compare(0, key.size(), key) != 0) continue;
            std::string v = trim(line.substr(key.size()));
            if (v.size() >= 2 && v[0] == '"' && v[v.size() - 1] == '"') v = v.substr(1, v.size() - 2);
            out.push_back(expand(v));
        }
    if (out.empty())
    {
        static const char *const names[] = { "Documents", "Downloads", "Desktop", "Pictures", "Music", "Videos" };
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
            out.push_back(homeDir + "/" + names[i]);
    }
    return out;
}

void scan(const std::string &dir, int depth, long long deadline, std::set<std::string> &seen)
{
    if (known.size() >= MAX_ENTRIES || nowMs() > deadline) return;
    DIR *d = opendir(dir.c_str());
    if (!d) return;

    std::vector<std::pair<std::string, unsigned char> > names;
    while (struct dirent *e = readdir(d))
        if (e->d_name[0] != '.' && strcmp(e->d_name, "node_modules") != 0)
            names.push_back(std::make_pair(std::string(e->d_name), e->d_type));
    closedir(d);
    std::sort(names.begin(), names.end());

    for (size_t i = 0; i < names.size() && known.size() < MAX_ENTRIES; i++)
    {
        std::string path = dir + "/" + names[i].first;
        unsigned char type = names[i].second;
        bool follow = type == DT_DIR; /* a link to a folder is listed, but not entered */
        if (type == DT_LNK || type == DT_UNKNOWN)
        {
            struct stat st;
            if (stat(path.c_str(), &st) != 0) continue;
            type = S_ISDIR(st.st_mode) ? DT_DIR : S_ISREG(st.st_mode) ? DT_REG : DT_UNKNOWN;
            follow = follow || (names[i].second == DT_UNKNOWN && type == DT_DIR);
        }
        if (type != DT_DIR && type != DT_REG) continue;
        if (seen.insert(path).second) add(path, type == DT_DIR, 0);
        if (follow && depth < MAX_DEPTH) scan(path, depth + 1, deadline, seen);
    }
}

std::string unescape(const std::string &s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); i++)
    {
        if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2]))
        {
            out += (char)strtol(s.substr(i + 1, 2).c_str(), NULL, 16);
            i += 2;
        }
        else if (s[i] == '&')
        {
            static const struct { const char *entity; char c; } table[] = {
                { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' } };
            bool done = false;
            for (size_t t = 0; t < 5 && !done; t++)
                if (s.compare(i, strlen(table[t].entity), table[t].entity) == 0)
                {
                    out += table[t].c;
                    i += strlen(table[t].entity) - 1;
                    done = true;
                }
            if (!done) out += s[i];
        }
        else
            out += s[i];
    }
    return out;
}

/* ~/.local/share/recently-used.xbel: the links to files that still exist,
 * newest first, each once */
std::vector<std::string> readRecent()
{
    std::vector<std::string> newest;
    const char *dataHome = getenv("XDG_DATA_HOME");
    std::string file = (dataHome && *dataHome == '/' ? std::string(dataHome) : homeDir + "/.local/share")
            + "/recently-used.xbel";
    std::ifstream in(file.c_str());
    if (!in.is_open()) return newest;
    std::stringstream all;
    all << in.rdbuf();
    std::string s = all.str();

    std::vector<std::string> paths; /* in the file, the newest is last */
    for (size_t at = s.find("href=\"file://"); at != std::string::npos; at = s.find("href=\"file://", at))
    {
        at += 13;
        size_t end = s.find('"', at);
        if (end == std::string::npos) break;
        std::string path = unescape(s.substr(at, end - at));
        struct stat st;
        if (!path.empty() && path[0] == '/' && stat(path.c_str(), &st) == 0)
            paths.push_back(path);
        at = end;
    }
    std::set<std::string> seen;
    for (size_t i = paths.size(); i-- > 0; )
        if (seen.insert(paths[i]).second)
            newest.push_back(paths[i]);
    return newest;
}

void loadRecent(std::set<std::string> &seen)
{
    std::vector<std::string> paths = readRecent();
    for (size_t i = 0; i < paths.size(); i++)
        if (seen.insert(paths[i]).second)
            add(paths[i], isFolder(paths[i]), 1 + std::max(0, 50 - (int)i));
}

void build(const std::string &setting)
{
    if (built) return;
    built = true;
    initHome();
    long long deadline = nowMs() + MAX_MS;

    std::set<std::string> seen;
    loadRecent(seen);

    std::vector<std::string> dirs;
    if (trim(setting).empty())
        dirs = userDirs();
    else
        for (size_t from = 0; from <= setting.size(); )
        {
            size_t to = setting.find(',', from);
            if (to == std::string::npos) to = setting.size();
            std::string d = trim(setting.substr(from, to - from));
            from = to + 1;
            if (!d.empty()) dirs.push_back(expand(d));
        }
    for (size_t i = 0; i < dirs.size(); i++)
    {
        while (dirs[i].size() > 1 && dirs[i][dirs[i].size() - 1] == '/') dirs[i].erase(dirs[i].size() - 1);
        if (dirs[i] == homeDir || !isFolder(dirs[i])) continue; /* the whole home is too much */
        scan(dirs[i], 1, deadline, seen);
    }
}

struct Scored
{
    int score;
    size_t index;
};

bool better(const Scored &a, const Scored &b)
{
    if (a.score != b.score) return a.score > b.score;
    return a.index < b.index;
}

} /* namespace */

std::vector<FileHit> searchFiles(const std::string &query, const std::string &dirs, size_t limit)
{
    build(dirs);

    std::vector<std::string> words;
    std::string q = lowerCase(query);
    for (size_t from = 0; from < q.size(); )
    {
        size_t start = q.find_first_not_of(' ', from);
        if (start == std::string::npos) break;
        size_t end = q.find(' ', start);
        if (end == std::string::npos) end = q.size();
        words.push_back(q.substr(start, end - start));
        from = end;
    }

    std::vector<Scored> hits;
    if (words.empty()) return std::vector<FileHit>();
    for (size_t i = 0; i < known.size(); i++)
    {
        const Entry &e = known[i];
        int total = 0;
        bool all = true, inName = false;
        std::string folder;
        bool haveFolder = false;
        for (size_t w = 0; w < words.size() && all; w++)
        {
            size_t at = e.low.find(words[w]);
            if (at != std::string::npos)
            {
                total += at == 0 ? 300 : boundary(e.low[at - 1]) ? 200 : 100;
                inName = true;
                continue;
            }
            /* a word may also be in the name of a folder above it */
            if (!haveFolder)
            {
                folder = lowerCase(e.path.substr(0, e.path.size() - e.name.size()));
                haveFolder = true;
            }
            if (folder.find(words[w]) != std::string::npos) total += 20;
            else all = false;
        }
        if (!all || !inName) continue;

        if (e.recent) total += 100 + e.recent;
        if (e.dir) total += 15;
        total -= std::min<int>(e.name.size(), 80) / 4;
        Scored s = { total, i };
        hits.push_back(s);
    }
    size_t n = std::min(limit, hits.size());
    std::partial_sort(hits.begin(), hits.begin() + n, hits.end(), better);

    std::vector<FileHit> out;
    for (size_t i = 0; i < n; i++)
    {
        out.push_back(makeHit(known[hits[i].index].path, known[hits[i].index].dir));
    }
    return out;
}

std::string fileIconName(const FileHit &hit)
{
    if (hit.isDir) return "folder";
    size_t dot = hit.name.rfind('.');
    std::string ext = dot == std::string::npos ? "" : lowerCase(hit.name.substr(dot + 1));
    static const struct { const char *icon; const char *exts; } kinds[] = {
        { "image-x-generic", " png jpg jpeg gif bmp webp svg tif tiff ico " },
        { "audio-x-generic", " mp3 flac ogg opus wav m4a aac wma " },
        { "video-x-generic", " mp4 mkv avi mov webm wmv flv m4v " },
        { "application-pdf", " pdf " },
        { "package-x-generic", " zip tar gz xz bz2 zst 7z rar deb rpm " },
        { "x-office-document", " doc docx odt rtf " },
        { "x-office-spreadsheet", " xls xlsx ods csv " },
        { "x-office-presentation", " ppt pptx odp " } };
    for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
        if (!ext.empty() && std::string(kinds[i].exts).find(" " + ext + " ") != std::string::npos)
            return kinds[i].icon;
    return "text-x-generic";
}

std::vector<FileHit> recentFiles(size_t limit)
{
    initHome();
    std::vector<std::string> paths = readRecent();
    std::vector<FileHit> out;
    for (size_t i = 0; i < paths.size() && out.size() < limit; i++)
        out.push_back(makeHit(paths[i], isFolder(paths[i])));
    return out;
}
