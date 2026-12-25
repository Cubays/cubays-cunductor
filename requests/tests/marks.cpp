#include "marks.h"

#include <cctype>

#include "cunductor/words.h"

namespace cunductor::requests {
namespace {

// Words of a sentence, not of a name: a track is called "Bass", hardly "is not".
bool isEnglish(const std::string& word)
{
    static const std::set<std::string> kWords = { "the", "a", "is", "are", "was", "were", "not", "no", "of", "to", "on", "off", "at", "with", "and", "or", "but",
                                                  "from", "cannot", "since", "now", "after", "before", "new", "bar", "bars", "note", "notes", "track", "part", "channel" };
    if (word == "A" || word == "New" || word == "Off" || word == "Note") return false;      // a track, a note, a value and one of an LFO of Cubase's in the tests
    std::string low;
    for (const char c : word) low += (char)std::tolower((unsigned char)c);
    return kWords.contains(low);
}

void look(const std::string& s)
{
    ++g_looked;
    std::string word;
    bool ours = false;
    for (const char c : s + ' ') {
        if (c == kBegin || c == kEnd) ours = c == kBegin;
        if (!ours && std::isalpha((unsigned char)c)) {
            word += c;
            continue;
        }
        if (isEnglish(word)) g_unmarked.insert(s);
        word.clear();
    }
}

} // namespace

// Not the titles and the summary: the client wrote them.
void lookForMarks(const PanelView& v)
{
    if (spoken() != Language::Marked) return;
    for (const RoundLine& r : v.rounds) look(r.about), look(r.state);
    if (std::string what = v.permission.what; v.permission.working) {
        for (const RoundLine& r : v.rounds)
            if (const size_t at = r.title.empty() ? std::string::npos : what.find(r.title); at != std::string::npos) what.erase(at, r.title.size());
        look(what);
    }
    if (!v.opened) return;
    look(v.opened->totals);
    look(v.opened->message);
    for (const Change& c : v.opened->changes) {
        for (const std::string* s : { &c.title, &c.summary, &c.note, &c.warning, &c.message }) look(*s);
        if (c.reached) look(c.reached->text);
        for (const DetailRow& r : c.rows) {
            look(r.label);
            if (r.oldValue) look(r.oldValue->text);
            if (r.newValue) look(r.newValue->text);
        }
    }
}

} // namespace cunductor::requests
