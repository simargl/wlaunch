#include <algorithm>
#include <dirent.h>
#include <map>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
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

static bool isDirectory(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

/* one size within one theme: the folders for it that exist, in either layout */
struct SizeDirs
{
    size_t theme;
    int size;
    std::vector<std::string> dirs; /* ending in / */
};

/* looked up once, so that finding an icon only tries folders that are there:
 * most themes have few of the possible ones */
static const std::vector<SizeDirs> &sizeDirs(int wanted)
{
    static std::map<int, std::vector<SizeDirs> > known; /* by wanted size */
    std::map<int, std::vector<SizeDirs> >::iterator cached = known.find(wanted);
    if (cached != known.end()) return cached->second;

    std::vector<SizeDirs> &list = known[wanted];
    std::set<int> sizes;
    const int common[] = { wanted, 16, 22, 24, 32, 48, 64, 72, 96, 128, 256 };
    sizes.insert(common, common + 11);
    const std::vector<std::string> &all = themes();
    for (size_t t = 0; t < all.size(); t++)
        for (std::set<int>::const_iterator s = sizes.begin(); s != sizes.end(); ++s)
        {
            SizeDirs found;
            found.theme = t;
            found.size = *s;
            /* applications first; the others are for files and folders */
            static const char *const kinds[] = { "apps", "mimetypes", "places" };
            for (int k = 0; k < 3; k++)
            {
                char a[64], b[64];
                snprintf(a, sizeof(a), "/%dx%d/%s/", *s, *s, kinds[k]);
                snprintf(b, sizeof(b), "/%s/%d/", kinds[k], *s);
                if (isDirectory(all[t] + a)) found.dirs.push_back(all[t] + a);
                if (isDirectory(all[t] + b)) found.dirs.push_back(all[t] + b);
            }
            if (!found.dirs.empty()) list.push_back(found);
        }
    return list;
}

static std::string inDirs(const SizeDirs &where, const std::string &name)
{
    static const char *const types[] = { ".png", ".xpm" };
    for (int k = 0; k < 2; k++)
        for (size_t d = 0; d < where.dirs.size(); d++)
        {
            std::string path = where.dirs[d] + name + types[k];
            if (exists(path)) return path;
        }
    return "";
}

/* the file of a named icon: in the first theme that has one large enough, the
 * wanted size or else the smallest; failing that a smaller one. png and xpm are
 * what Imlib2 reads everywhere */
static std::string themeFile(const std::string &name, int size)
{
    const std::vector<SizeDirs> &all = sizeDirs(size); /* in the order of the themes */

    for (int pass = 0; pass < 2; pass++) /* big enough first, then the rest */
        for (size_t from = 0, to; from < all.size(); from = to)
        {
            for (to = from + 1; to < all.size() && all[to].theme == all[from].theme; to++) {}

            /* the order of preference: the wanted size, common ones, small ones */
            const int order[] = { size, 32, 48, 64, 72, 96, 128, 256, 24, 22, 16 };
            for (int o = 0; o < 11; o++)
            {
                if ((order[o] >= size) != (pass == 0)) continue;
                for (size_t i = from; i < to; i++)
                    if (all[i].size == order[o])
                    {
                        std::string path = inDirs(all[i], name);
                        if (!path.empty()) return path;
                    }
            }
        }

    static const char *const types[] = { ".png", ".xpm" };
    for (int k = 0; k < 2; k++)
    {
        std::string path = "/usr/share/pixmaps/" + name + types[k];
        if (exists(path)) return path;
    }

    /* drawn icons: only if this Imlib2 has a loader for them */
    const std::vector<std::string> &dirs = themes();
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
