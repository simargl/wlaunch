#include <algorithm>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "Icons.h"
#include "Apps.h"

/* scale to the wanted size, keeping the aspect; takes ownership of img */
static Bitmap fit(Imlib_Image img, int size)
{
    Bitmap b;
    if (!img) return b;

    imlib_context_set_image(img);
    int w = imlib_image_get_width(), h = imlib_image_get_height();
    if (w > 0 && h > 0 && std::max(w, h) != size)
    {
        imlib_context_set_anti_alias(1);
        Imlib_Image scaled = imlib_create_cropped_scaled_image(0, 0, w, h,
                w >= h ? size : std::max(1, size * w / h),
                h >= w ? size : std::max(1, size * h / w));
        imlib_free_image();
        if (!scaled) return b;
        imlib_context_set_image(scaled);
    }

    b.w = imlib_image_get_width();
    b.h = imlib_image_get_height();
    DATA32 *data = imlib_image_get_data_for_reading_only();
    b.px.assign(data, data + (size_t)b.w * b.h);
    if (!imlib_image_has_alpha())
        for (size_t i = 0; i < b.px.size(); i++)
            b.px[i] |= 0xff000000U;
    imlib_free_image();
    return b;
}

static bool exists(const std::string &path)
{
    return access(path.c_str(), R_OK) == 0;
}

/* the folders of the icon themes: hicolor first, then any other */
static const std::vector<std::string> &themes()
{
    static std::vector<std::string> list;
    static bool done = false;
    if (done) return list;
    done = true;

    std::vector<std::string> roots;
    const char *home = getenv("HOME");
    const char *dataHome = getenv("XDG_DATA_HOME");
    if (dataHome && *dataHome == '/') roots.push_back(std::string(dataHome) + "/icons/");
    else if (home) roots.push_back(std::string(home) + "/.local/share/icons/");
    if (home) roots.push_back(std::string(home) + "/.icons/");
    /* the same data folders the .desktop files come from (Flatpak adds its own) */
    const char *dataDirs = getenv("XDG_DATA_DIRS");
    std::string all = dataDirs ? dataDirs : "";
    all += ":/usr/local/share:/usr/share";
    for (size_t from = 0; from < all.size(); )
    {
        size_t to = all.find(':', from);
        if (to == std::string::npos) to = all.size();
        std::string dir = all.substr(from, to - from);
        from = to + 1;
        while (dir.size() > 1 && dir[dir.size() - 1] == '/') dir.erase(dir.size() - 1);
        if (!dir.empty() && std::find(roots.begin(), roots.end(), dir + "/icons/") == roots.end())
            roots.push_back(dir + "/icons/");
    }

    for (size_t r = 0; r < roots.size(); r++)
        if (exists(roots[r] + "hicolor")) list.push_back(roots[r] + "hicolor");
    for (size_t r = 0; r < roots.size(); r++)
    {
        DIR *d = opendir(roots[r].c_str());
        if (!d) continue;
        std::vector<std::string> names;
        while (struct dirent *e = readdir(d))
            if (e->d_name[0] != '.' && std::string(e->d_name) != "hicolor")
                names.push_back(e->d_name);
        closedir(d);
        std::sort(names.begin(), names.end());
        for (size_t i = 0; i < names.size(); i++)
            list.push_back(roots[r] + names[i]);
    }
    return list;
}

/* the file of a named icon: the smallest size that is large enough, else the
 * largest; png and xpm are what Imlib2 reads everywhere */
static std::string themeFile(const std::string &name, int size)
{
    static const char *const types[] = { ".png", ".xpm" };
    int sizes[] = { size, 32, 48, 64, 72, 96, 128, 256, 24, 22, 16 };
    const std::vector<std::string> &dirs = themes();

    for (int pass = 0; pass < 2; pass++) /* big enough first, then the rest */
        for (size_t t = 0; t < dirs.size(); t++)
            for (int s = 0; s < 11; s++)
            {
                if ((sizes[s] >= size) != (pass == 0)) continue;
                for (int k = 0; k < 2; k++)
                {
                    char a[48], b[48];
                    snprintf(a, sizeof(a), "/%dx%d/apps/", sizes[s], sizes[s]);
                    snprintf(b, sizeof(b), "/apps/%d/", sizes[s]);
                    std::string f1 = dirs[t] + a + name + types[k];
                    if (exists(f1)) return f1;
                    std::string f2 = dirs[t] + b + name + types[k];
                    if (exists(f2)) return f2;
                }
            }

    for (int k = 0; k < 2; k++)
    {
        std::string path = "/usr/share/pixmaps/" + name + types[k];
        if (exists(path)) return path;
    }

    /* drawn icons: only if this Imlib2 has a loader for them */
    for (size_t t = 0; t < dirs.size(); t++)
    {
        std::string path = dirs[t] + "/scalable/apps/" + name + ".svg";
        if (exists(path)) return path;
    }
    return "";
}

Bitmap appIcon(const std::string &icon, int size)
{
    if (icon.empty()) return Bitmap();

    std::string path = icon[0] == '/' ? icon : themeFile(icon, size);
    if (path.empty() && icon[0] != '/')
    {
        /* "foo.png" for an icon that is a name with an extension */
        size_t dot = icon.rfind('.');
        std::string ext = dot == std::string::npos ? "" : lowerCase(icon.substr(dot));
        if (ext == ".png" || ext == ".xpm" || ext == ".svg") /* org.example.App stays whole */
            path = themeFile(icon.substr(0, dot), size);
    }
    if (path.empty() || !exists(path)) return Bitmap();
    return fit(imlib_load_image_without_cache(path.c_str()), size);
}
