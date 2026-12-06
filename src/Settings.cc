/* wlaunch.conf: one "key = value" per line; # at the start of a line or after
 * a space starts a comment */
#include <fstream>
#include <iostream>
#include <stdlib.h>
#include "Options.h"
#include "Apps.h"

static std::string trim(const std::string &s)
{
    size_t from = s.find_first_not_of(" \t\r"), to = s.find_last_not_of(" \t\r");
    return from == std::string::npos ? "" : s.substr(from, to - from + 1);
}

static bool toInt(const std::string &v, int lowest, int highest, int &out)
{
    char *end = NULL;
    long n = strtol(v.c_str(), &end, 10);
    if (v.empty() || *end || n < lowest || n > highest) return false;
    out = (int)n;
    return true;
}

/* 0xAARRGGBB, or 0xRRGGBB for an opaque color; the 0x may be left out */
static bool toColor(const std::string &v, unsigned int &out)
{
    std::string digits = v.compare(0, 2, "0x") == 0 || v.compare(0, 2, "0X") == 0 ? v.substr(2) : v;
    if ((digits.size() != 6 && digits.size() != 8)
            || digits.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        return false;
    out = (unsigned int)strtoul(digits.c_str(), NULL, 16);
    if (digits.size() == 6) out |= 0xff000000U;
    return true;
}

static bool toBool(const std::string &v, bool &out)
{
    std::string l = lowerCase(v);
    if (l == "on" || l == "yes" || l == "true" || l == "1") out = true;
    else if (l == "off" || l == "no" || l == "false" || l == "0") out = false;
    else return false;
    return true;
}

bool loadSettings(const std::string &file, Options &opt)
{
    std::ifstream in(file.c_str());
    if (!in.is_open()) return false;

    std::string line;
    for (int n = 1; std::getline(in, line); n++)
    {
        for (size_t hash = line.find('#'); hash != std::string::npos; hash = line.find('#', hash + 1))
            if (hash == 0 || line[hash - 1] == ' ' || line[hash - 1] == '\t')
            {
                line.erase(hash);
                break;
            }
        line = trim(line);
        if (line.empty()) continue;

        size_t equals = line.find('=');
        std::string key = lowerCase(trim(line.substr(0, equals)));
        std::string value = equals == std::string::npos ? "" : trim(line.substr(equals + 1));
        bool ok = equals != std::string::npos && !value.empty();
        std::string problem = "needs a value, as in key = value";

        if (ok)
        {
            problem = "has a value that isn't understood: " + value;
            if (key == "width") ok = toInt(value, 300, 4000, opt.width);
            else if (key == "height") ok = toInt(value, 200, 3000, opt.height);
            else if (key == "columns") ok = toInt(value, 1, 12, opt.columns);
            else if (key == "rows") ok = toInt(value, 1, 30, opt.rows);
            else if (key == "icon_size") ok = toInt(value, 16, 256, opt.iconSize);
            else if (key == "style")
            {
                ok = value == "grid" || value == "list" || value == "start";
                if (ok)
                {
                    opt.grid = value == "grid";
                    opt.start = value == "start";
                }
            }
            else if (key == "top") ok = toInt(value, 0, 90, opt.top);
            else if (key == "font") opt.font = value;
            else if (key == "pinned") opt.pinned = value;
            else if (key == "margin") ok = toInt(value, 0, 500, opt.margin);
            else if (key == "files") ok = toBool(value, opt.files);
            else if (key == "file_dirs") opt.fileDirs = value;
            else if (key == "cmd_logout") opt.cmdLogout = value;
            else if (key == "cmd_reboot") opt.cmdReboot = value;
            else if (key == "cmd_poweroff") opt.cmdPoweroff = value;
            else if (key == "cmd_suspend") opt.cmdSuspend = value;
            else if (key == "background")
            {
                ok = toColor(value, opt.background);
                if (ok) opt.backgroundSet = true;
            }
            else
            {
                ok = false;
                problem = "is not a setting";
            }
        }
        if (!ok)
            std::cout << file << ":" << n << ": '" << key << "' " << problem << std::endl;
    }
    return true;
}
