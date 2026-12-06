#include <algorithm>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fstream>
#include <set>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "Apps.h"

std::string lowerCase(std::string s)
{
    for (size_t i = 0; i < s.size(); i++)
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] += 'a' - 'A';
    return s;
}

static std::string trim(const std::string &s)
{
    size_t from = s.find_first_not_of(" \t\r"), to = s.find_last_not_of(" \t\r");
    return from == std::string::npos ? "" : s.substr(from, to - from + 1);
}

static std::vector<std::string> split(const std::string &s, char sep)
{
    std::vector<std::string> out;
    size_t from = 0;
    while (from <= s.size())
    {
        size_t to = s.find(sep, from);
        if (to == std::string::npos) to = s.size();
        std::string part = s.substr(from, to - from);
        if (!part.empty()) out.push_back(part);
        from = to + 1;
    }
    return out;
}

static std::string unescape(const std::string &s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); i++)
    {
        if (s[i] == '\\' && i + 1 < s.size())
        {
            char c = s[++i];
            out += c == 's' ? ' ' : c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c;
        }
        else
            out += s[i];
    }
    return out;
}

static bool inList(const std::vector<std::string> &list, const std::string &item)
{
    return std::find(list.begin(), list.end(), item) != list.end();
}

static bool onPath(const std::string &program)
{
    if (program.empty()) return true;
    if (program[0] == '/') return access(program.c_str(), X_OK) == 0;
    const char *path = getenv("PATH");
    std::vector<std::string> dirs = split(path ? path : "/usr/local/bin:/usr/bin:/bin", ':');
    for (size_t i = 0; i < dirs.size(); i++)
        if (access((dirs[i] + "/" + program).c_str(), X_OK) == 0)
            return true;
    return false;
}

/* what the environment says about which applications to show and how */
struct Locale
{
    std::string full, shortName;   /* "fr_FR" and "fr": the languages to prefer for names */
    std::vector<std::string> here; /* the desktops this one counts as */

    Locale()
    {
        const char *current = getenv("XDG_CURRENT_DESKTOP");
        if (current) here = split(current, ':');

        const char *names[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
        for (int i = 0; i < 3; i++)
        {
            const char *v = getenv(names[i]);
            if (!v || !*v) continue;
            std::string l = v;
            l = l.substr(0, l.find_first_of(".@"));
            if (l == "C" || l == "POSIX") return;
            full = l;
            shortName = l.substr(0, l.find('_'));
            return;
        }
    }
};

/* reads one file; false if it is not an application to show */
static bool readDesktop(const std::string &file, const Locale &locale, App &app)
{
    std::ifstream in(file.c_str());
    if (!in.is_open()) return false;

    int nameRank = 0, genericRank = 0, commentRank = 0, keywordRank = 0;
    bool inEntry = false, noDisplay = false, hidden = false, application = false;
    std::vector<std::string> only, notIn;
    std::string tryExec, line;

    while (std::getline(in, line))
    {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[')
        {
            if (inEntry) break; /* the actions after it are not applications */
            inEntry = line == "[Desktop Entry]";
            continue;
        }
        if (!inEntry) continue;

        size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        std::string key = trim(line.substr(0, equals));
        std::string value = unescape(trim(line.substr(equals + 1)));

        /* Name[fr_FR] ranks above Name[fr], which ranks above Name */
        int rank = 1;
        size_t bracket = key.find('[');
        if (bracket != std::string::npos)
        {
            std::string lang = key.substr(bracket + 1, key.size() - bracket - 2);
            key = key.substr(0, bracket);
            if (!locale.full.empty() && lang == locale.full) rank = 3;
            else if (!locale.shortName.empty() && lang == locale.shortName) rank = 2;
            else continue;
        }

        if (key == "Name" && rank > nameRank) { app.name = value; nameRank = rank; }
        else if (key == "GenericName" && rank > genericRank) { app.generic = value; genericRank = rank; }
        else if (key == "Comment" && rank > commentRank) { app.comment = value; commentRank = rank; }
        else if (key == "Keywords" && rank > keywordRank)
        {
            std::string k = value;
            std::replace(k.begin(), k.end(), ';', ' ');
            app.keywords = k;
            keywordRank = rank;
        }
        else if (rank == 1 && key == "Exec") app.exec = value;
        else if (rank == 1 && key == "Icon") app.icon = value;
        else if (rank == 1 && key == "Path") app.workdir = value;
        else if (rank == 1 && key == "Terminal") app.terminal = value == "true";
        else if (rank == 1 && key == "Type") application = value == "Application";
        else if (rank == 1 && key == "NoDisplay") noDisplay = value == "true";
        else if (rank == 1 && key == "Hidden") hidden = value == "true";
        else if (rank == 1 && key == "TryExec") tryExec = value;
        else if (rank == 1 && key == "OnlyShowIn") only = split(value, ';');
        else if (rank == 1 && key == "NotShowIn") notIn = split(value, ';');
    }

    if (!application || noDisplay || hidden || app.name.empty() || app.exec.empty())
        return false;
    if (!tryExec.empty() && !onPath(tryExec))
        return false;
    for (size_t i = 0; i < notIn.size(); i++)
        if (inList(locale.here, notIn[i])) return false;
    if (!only.empty())
    {
        bool shown = false;
        for (size_t i = 0; i < only.size(); i++)
            if (inList(locale.here, only[i])) shown = true;
        if (!shown) return false;
    }

    app.file = file;
    app.nameLow = lowerCase(app.name);
    app.genericLow = lowerCase(app.generic);
    app.commentLow = lowerCase(app.comment);
    app.keywordsLow = lowerCase(app.keywords);

    /* the program's own name: the first word of the command, without its path */
    std::string e = app.exec;
    size_t from = 0;
    while (from < e.size() && (e[from] == ' ' || e[from] == '"')) from++;
    size_t to = e.find_first_of(" \"", from);
    std::string program = e.substr(from, to == std::string::npos ? std::string::npos : to - from);
    if (program == "env") /* env VAR=x program */
    {
        std::vector<std::string> words = split(e, ' ');
        for (size_t i = 1; i < words.size(); i++)
            if (words[i].find('=') == std::string::npos) { program = words[i]; break; }
    }
    size_t slash = program.rfind('/');
    app.execLow = lowerCase(slash == std::string::npos ? program : program.substr(slash + 1));
    return true;
}

static bool isDirectory(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

/* every .desktop file below dir; ids follow the spec: subfolders joined with - */
static void scanDir(const std::string &root, const std::string &sub, int depth,
        const Locale &locale, std::set<std::string> &seen, std::vector<App> &out)
{
    DIR *d = opendir((root + sub).c_str());
    if (!d) return;

    std::vector<std::pair<std::string, unsigned char> > names; /* and the type */
    while (struct dirent *e = readdir(d))
        if (e->d_name[0] != '.')
            names.push_back(std::make_pair(std::string(e->d_name), e->d_type));
    closedir(d);
    std::sort(names.begin(), names.end());

    for (size_t i = 0; i < names.size(); i++)
    {
        const std::string &name = names[i].first;
        unsigned char type = names[i].second;
        std::string rel = sub + name;
        std::string path = root + rel;

        /* only links, and file systems that don't tell, need a closer look */
        if (type == DT_DIR || ((type == DT_LNK || type == DT_UNKNOWN) && isDirectory(path)))
        {
            if (depth < 4) scanDir(root, rel + "/", depth + 1, locale, seen, out);
            continue;
        }
        if (name.size() < 9 || name.compare(name.size() - 8, 8, ".desktop") != 0)
            continue;

        std::string id = rel;
        std::replace(id.begin(), id.end(), '/', '-');
        if (!seen.insert(id).second) continue; /* a folder earlier in the list wins, even if it hides it */

        App app;
        app.id = id;
        if (readDesktop(path, locale, app))
            out.push_back(app);
    }
}

static bool byName(const App &a, const App &b)
{
    if (a.nameLow != b.nameLow) return a.nameLow < b.nameLow;
    return a.id < b.id;
}

std::vector<App> scanApps()
{
    std::vector<std::string> dirs;
    const char *home = getenv("HOME");
    const char *dataHome = getenv("XDG_DATA_HOME");
    if (dataHome && *dataHome == '/') dirs.push_back(dataHome);
    else if (home) dirs.push_back(std::string(home) + "/.local/share");

    const char *dataDirs = getenv("XDG_DATA_DIRS");
    std::vector<std::string> more = split(dataDirs && *dataDirs ? dataDirs
            : "/usr/local/share:/usr/share", ':');
    dirs.insert(dirs.end(), more.begin(), more.end());

    std::set<std::string> seen;
    std::vector<App> apps;
    Locale locale;
    for (size_t i = 0; i < dirs.size(); i++)
        scanDir(dirs[i] + "/applications/", "", 0, locale, seen, apps);

    std::sort(apps.begin(), apps.end(), byName);
    return apps;
}

/* ---- starting ---- */

static std::string quoted(const std::string &s)
{
    std::string out = "'";
    for (size_t i = 0; i < s.size(); i++)
    {
        if (s[i] == '\'') out += "'\\''";
        else out += s[i];
    }
    return out + "'";
}

/* the Exec line as a shell command: the codes for files and URLs are dropped */
static std::string command(const App &app)
{
    std::string out;
    const std::string &e = app.exec;
    for (size_t i = 0; i < e.size(); i++)
    {
        /* a quoted file code goes with its quotes, leaving no empty argument */
        if (e[i] == '"' && i + 3 < e.size() && e[i + 1] == '%' && e[i + 3] == '"'
                && strchr("fFuUdDnNvm", e[i + 2]))
        {
            i += 3;
            continue;
        }
        if (e[i] != '%' || i + 1 == e.size())
        {
            out += e[i];
            continue;
        }
        char c = e[++i];
        if (c == '%') out += '%';
        else if (c == 'i' && !app.icon.empty()) out += "--icon " + quoted(app.icon);
        else if (c == 'c') out += quoted(app.name);
        else if (c == 'k') out += quoted(app.file);
        /* %f %F %u %U and the deprecated ones: no files to open */
    }
    return out;
}

/* in the child: no terminal, own session, then the program */
static void detach()
{
    setsid();
    int null = open("/dev/null", O_RDWR);
    if (null >= 0)
    {
        dup2(null, 0);
        dup2(null, 1);
        dup2(null, 2);
        if (null > 2) close(null);
    }
}

bool runShell(const std::string &cmd)
{
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid > 0) return true;

    detach();
    execl("/bin/sh", "sh", "-c", cmd.c_str(), (char *)NULL);
    _exit(127);
}

bool openFile(const std::string &path)
{
    return runShell("xdg-open " + quoted(path));
}

bool launchApp(const App &app)
{
    if (!app.terminal && app.workdir.empty())
        return runShell(command(app));

    std::string cmd = command(app);
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid > 0) return true;

    detach();
    if (!app.workdir.empty() && chdir(app.workdir.c_str()) != 0 && chdir("/") != 0)
        _exit(1);

    if (app.terminal)
    {
        const char *term = getenv("TERMINAL");
        std::string t = term && *term ? term : onPath("x-terminal-emulator")
                ? "x-terminal-emulator" : "xterm";
        execlp(t.c_str(), t.c_str(), "-e", "sh", "-c", cmd.c_str(), (char *)NULL);
        _exit(127);
    }
    execl("/bin/sh", "sh", "-c", cmd.c_str(), (char *)NULL);
    _exit(127);
}

/* ---- history: "count id" lines ---- */

std::map<std::string, int> loadHistory(const std::string &file)
{
    std::map<std::string, int> counts;
    std::ifstream in(file.c_str());
    std::string line;
    while (std::getline(in, line))
    {
        size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        int n = atoi(line.substr(0, space).c_str());
        if (n > 0) counts[line.substr(space + 1)] = n;
    }
    return counts;
}

static void makeDirs(const std::string &path)
{
    for (size_t at = path.find('/', 1); ; at = path.find('/', at + 1))
    {
        mkdir(path.substr(0, at).c_str(), 0755);
        if (at == std::string::npos) break;
    }
}

void saveLaunch(const std::string &file, const std::string &id)
{
    std::map<std::string, int> counts = loadHistory(file);
    counts[id]++;
    makeDirs(file.substr(0, file.rfind('/')));

    std::string tmp = file + ".tmp";
    {
        std::ofstream out(tmp.c_str());
        if (!out.is_open()) return;
        for (std::map<std::string, int>::const_iterator i = counts.begin(); i != counts.end(); ++i)
            out << i->second << ' ' << i->first << '\n';
    }
    rename(tmp.c_str(), file.c_str());
}

std::vector<std::string> loadRecent(const std::string &file)
{
    std::vector<std::string> ids;
    std::ifstream in(file.c_str());
    std::string line;
    while (std::getline(in, line))
        if (!line.empty()) ids.push_back(line);
    return ids;
}

void saveRecent(const std::string &file, const std::string &id)
{
    std::vector<std::string> ids = loadRecent(file);
    ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
    ids.insert(ids.begin(), id);
    if (ids.size() > 12) ids.resize(12);
    makeDirs(file.substr(0, file.rfind('/')));

    std::string tmp = file + ".tmp";
    {
        std::ofstream out(tmp.c_str());
        if (!out.is_open()) return;
        for (size_t i = 0; i < ids.size(); i++)
            out << ids[i] << '\n';
    }
    rename(tmp.c_str(), file.c_str());
}

bool loadPinned(const std::string &file, std::vector<std::string> &ids)
{
    std::ifstream in(file.c_str());
    if (!in.is_open()) return false;
    std::string line;
    ids.clear();
    while (std::getline(in, line))
    {
        line = trim(line);
        if (!line.empty() && line[0] != '#') ids.push_back(line);
    }
    return true;
}

void savePinned(const std::string &file, const std::vector<std::string> &ids)
{
    makeDirs(file.substr(0, file.rfind('/')));
    std::string tmp = file + ".tmp";
    {
        std::ofstream out(tmp.c_str());
        if (!out.is_open()) return;
        for (size_t i = 0; i < ids.size(); i++)
            out << ids[i] << '\n';
    }
    rename(tmp.c_str(), file.c_str());
}
