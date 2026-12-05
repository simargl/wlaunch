#include <algorithm>
#include "Match.h"

static bool boundary(char c)
{
    return c == ' ' || c == '-' || c == '_' || c == '.' || c == '/';
}

/* how well one word matches a text: -1 for not at all; both are lower case */
static int wordScore(const std::string &word, const std::string &text, bool spread)
{
    if (text.empty()) return -1;

    size_t at = text.find(word);
    if (at != std::string::npos)
    {
        int s = at == 0 ? (text.size() == word.size() ? 1000 : 800)
                : boundary(text[at - 1]) ? 600 : 400;
        s -= std::min<int>(text.size() - word.size(), 100) / 4;
        return s;
    }
    if (!spread || word.size() < 2) return -1;

    /* the letters in order, starting at the beginning of a word ("ffx" is Firefox,
     * but "fire" is not LibreOffice); rewarded for being together and at word starts */
    int best = -1;
    for (size_t start = 0; start < text.size(); start++)
    {
        if (text[start] != word[0] || (start && !boundary(text[start - 1]))) continue;

        int s = 0;
        size_t w = 0, last = start;
        for (size_t i = start; i < text.size() && w < word.size(); i++)
        {
            if (text[i] != word[w]) continue;
            s += 10;
            if (w && i == last + 1) s += 15;
            if (i == 0 || boundary(text[i - 1])) s += 12;
            last = i;
            w++;
        }
        if (w < word.size()) continue;
        s -= std::min<int>(last - start, 60);
        best = std::max(best, std::max(1, std::min(s + 100, 390)));
    }
    return best;
}

static int appScore(const std::string &word, const App &a)
{
    int best = -1;
    int s;
    if ((s = wordScore(word, a.nameLow, true)) >= 0) best = std::max(best, s);
    if ((s = wordScore(word, a.execLow, true)) >= 0) best = std::max(best, s * 7 / 10);
    if ((s = wordScore(word, a.genericLow, false)) >= 0) best = std::max(best, s * 8 / 10);
    if ((s = wordScore(word, a.keywordsLow, false)) >= 0) best = std::max(best, s * 6 / 10);
    if ((s = wordScore(word, a.commentLow, false)) >= 0) best = std::max(best, s * 3 / 10);
    return best;
}

struct Hit
{
    int score, index;
};

static bool better(const Hit &a, const Hit &b)
{
    if (a.score != b.score) return a.score > b.score;
    return a.index < b.index; /* the list is sorted by name */
}

std::vector<int> search(const std::vector<App> &apps, const std::string &query,
        const std::map<std::string, int> &history)
{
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

    std::vector<Hit> hits;
    for (size_t i = 0; i < apps.size(); i++)
    {
        int total = 0;
        bool all = true;
        for (size_t w = 0; w < words.size() && all; w++)
        {
            int s = appScore(words[w], apps[i]);
            if (s < 0) all = false;
            else total += s;
        }
        if (!all) continue;

        /* what is used often comes first; for a good match a little is enough */
        std::map<std::string, int>::const_iterator h = history.find(apps[i].id);
        int used = h == history.end() ? 0 : std::min(h->second, 50);
        Hit hit = { total + used * (words.empty() ? 1000 : 3), (int)i };
        hits.push_back(hit);
    }
    std::sort(hits.begin(), hits.end(), better);

    std::vector<int> out;
    for (size_t i = 0; i < hits.size(); i++)
        out.push_back(hits[i].index);
    return out;
}
