#include <algorithm>
#include <iostream>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "Fonts.h"

/* the first of some common fonts that is installed, as a path without .ttf */
static std::string fallbackFont()
{
    static const char *const names[] = {
        "dejavu/DejaVuSans", "TTF/DejaVuSans", "truetype/dejavu/DejaVuSans",
        "liberation/LiberationSans-Regular", "truetype/liberation/LiberationSans-Regular",
        "liberation-sans/LiberationSans-Regular", "TTF/LiberationSans-Regular",
        "noto/NotoSans-Regular", "truetype/noto/NotoSans-Regular", "google-noto/NotoSans-Regular",
        "ubuntu/Ubuntu-R", "truetype/ubuntu/Ubuntu-R", "freefont/FreeSans",
        "truetype/freefont/FreeSans", "cantarell/Cantarell-Regular", "droid/DroidSans",
        "truetype/droid/DroidSans" };
    static const char *const roots[] = { "/usr/share/fonts/", "/usr/local/share/fonts/" };
    for (size_t r = 0; r < sizeof(roots) / sizeof(roots[0]); r++)
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        {
            std::string path = std::string(roots[r]) + names[i];
            if (access((path + ".ttf").c_str(), R_OK) == 0)
                return path;
        }
    return "";
}

/* cut a label to a width, ending in "..." */
std::string fit(TextFont &font, const std::string &label, int maxW)
{
    int tw = 0, th = 0;
    font.size(label, tw, th);
    if (tw <= maxW) return label;

    std::vector<size_t> ends; /* where characters start */
    for (size_t n = 0; n < label.size(); n++)
        if ((label[n] & 0xc0) != 0x80)
            ends.push_back(n);

    size_t low = 0, high = ends.empty() ? 0 : ends.size() - 1;
    while (low < high)
    {
        size_t middle = (low + high + 1) / 2;
        font.size(label.substr(0, ends[middle]) + "...", tw, th);
        if (tw <= maxW)
            low = middle;
        else
            high = middle - 1;
    }
    return label.substr(0, ends.empty() ? 0 : ends[low]) + "...";
}


void loadFonts(const std::string &spec, TextFont &font, TextFont &small)
{
    std::string path = spec;
    int pt = 11;
    size_t slash = path.rfind('/');
    if (slash != std::string::npos)
    {
        pt = atoi(path.c_str() + slash + 1);
        if (pt < 6) pt = 11;
        path = path.substr(0, slash);
        const char *home = getenv("HOME");
        if (home) imlib_add_path_to_font_path(home);
    }

    char size[16];
    snprintf(size, sizeof(size), "/%d", pt);
    font.load(path + size);
    if (!font.loaded())
    {
        std::cout << "Problem load font file. " << spec << std::endl;
        std::string other = fallbackFont();
        if (!other.empty())
        {
            path = other;
            font.load(path + size);
            if (font.loaded())
                std::cout << "Using " << other << ".ttf instead" << std::endl;
        }
    }
    snprintf(size, sizeof(size), "/%d", std::max(pt - 2, 6));
    small.load(path + size);
}
