#ifndef _APPS_H_
#define _APPS_H_

/* the installed applications, read from their .desktop files */
#include <map>
#include <string>
#include <vector>

struct App
{
    std::string id;       /* file name below applications/, with / written as - */
    std::string file;     /* full path of the .desktop file */
    std::string name, generic, comment, keywords;
    std::string exec, icon, workdir;
    bool terminal;
    /* lower case, for searching */
    std::string nameLow, genericLow, commentLow, keywordsLow, execLow;

    App() : terminal(false) {}
};

/* all applications that are meant to be shown, sorted by name */
std::vector<App> scanApps();

/* start it, detached from this program */
bool launchApp(const App &app);

/* run a shell command, detached from this program */
bool runShell(const std::string &command);

/* how often each application was started, by id */
std::map<std::string, int> loadHistory(const std::string &file);
void saveLaunch(const std::string &file, const std::string &id);

/* the ids of the applications started last, newest first */
std::vector<std::string> loadRecent(const std::string &file);
void saveRecent(const std::string &file, const std::string &id);

std::string lowerCase(std::string text);

#endif
