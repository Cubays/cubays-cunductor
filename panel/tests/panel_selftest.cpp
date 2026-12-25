// cunductor-panel-selftest: texts, states and layout of the panel, without Cubase. Runs after every build; a failed check fails
// the build.
#include <limits>

#include "sample.h"

namespace {

void testCleanText()
{
    CHECK(cleanText("Lead Vocal", 120) == "Lead Vocal");
    CHECK(cleanText("  a\r\n\tb \x01\x7F c  ", 120) == "a b c");
    CHECK(cleanText("a\xE2\x80\xAE" "b\xE2\x80\x8B" "c\xEF\xBB\xBF" "d", 120) == "abcd");          // U+202E, U+200B, U+FEFF
    CHECK(cleanText("a\xF3\xA0\x81\x81" "b", 120) == "ab");                                         // a tag character
    CHECK(cleanText("a\xE2\x80\xA8" "b", 120) == "a b");                                            // U+2028
    CHECK(cleanText("\xE4\xB8\xBB\xE5\x94\xB1", 120) == "\xE4\xB8\xBB\xE5\x94\xB1");
    CHECK(cleanText("x\xFFy", 120) == "x\xEF\xBF\xBDy");
    CHECK(cleanText("\xE4\xB8", 120) == "\xEF\xBF\xBD\xEF\xBF\xBD");                                // cut inside a character
    CHECK(cleanText("\xC0\xAF", 120) == "\xEF\xBF\xBD\xEF\xBF\xBD");                                // overlong
    CHECK(cleanText("\xED\xA0\x80", 120).find("\xED") == std::string::npos);                        // a surrogate
    CHECK(cleanText("abcdef", 6) == "abcdef");
    CHECK(cleanText("abcdefg", 6) == "abcde\xE2\x80\xA6");
    CHECK(cleanText("abcd  efg", 6) == "abcd\xE2\x80\xA6" || cleanText("abcd  efg", 6) == "abcd \xE2\x80\xA6");
    CHECK(cleanText(std::string("a\0b", 3), 6) == "ab");
    std::string stack = "e";
    for (int i = 0; i < 50; ++i) stack += "\xCC\x81";
    CHECK(cleanText(stack, 120).size() == 1 + 4 * 2);
    CHECK(cleanText("\n \t", 120).empty());
}

void testWrap()
{
    Wrapped w = wrapText("one two three four", 7 * 9, 3, width);
    CHECK(w.lines.size() == 2 || w.lines.size() == 3);
    CHECK(!w.cut && w.lines[0] == "one two" && w.lines[1] == "three" && w.lines[2] == "four");
    w = wrapText("one two three four", 7 * 9, 2, width);
    CHECK(w.cut && w.lines.size() == 2 && w.lines[1].size() > 3 && width(w.lines[1]) <= 63);
    w = wrapText(std::string(100, 'x'), 70, 3, width);              // one long word
    CHECK(w.cut && w.lines.size() == 3 && w.lines[0].size() == 10);
    const std::string cjk = "\xE4\xBD\x8E\xE9\xA2\x91\xE5\xA4\xAA\xE5\xA4\x9A\xEF\xBC\x8C\xE7\x9B\x96\xE4\xBD\x8F\xE8\xB4\x9D\xE6\x96\xAF";
    w = wrapText(cjk, 13 * 4, 4, width);                            // four fit, the fifth is a comma
    CHECK(!w.cut && w.lines.size() == 3 && w.lines[0].size() == 9);
    CHECK(w.lines[0] + w.lines[1] + w.lines[2] == cjk);
    CHECK(wrapText("", 50, 3, width).lines.empty());
    CHECK(wrapText("ab", 1, 3, width).lines.size() == 2);           // narrower than a character: still ends
}

void testCleaned()
{
    PanelView v;
    v.permission = { P::Asked, "Studio\nChat", " Softer  pads ", false };
    v.rounds = { { 3, "\n", "14:32", "Done", Look::Done } };
    v.opened = example();
    v.opened->summary = "First.\n\n  Second\xE2\x80\xAE one. \n";
    v.opened->changes.assign(2, change(1, "Many", Effect::Change, 6000));
    v.opened->changes[1].rows[0] = { DetailRow::Kind::Dial, "Mix", RowValue{ "", std::numeric_limits<double>::quiet_NaN() }, RowValue{ "", 7 } };
    Content c;
    CHECK(c.set(v) && c.data().permission.who == "Studio Chat" && c.data().permission.what == "Softer pads" && c.data().rounds[0].title == "(no name)");
    CHECK(c.paragraphs() == std::vector<std::string>({ "First.", "Second one." }));
    const std::vector<Change> all = c.data().opened->changes;
    CHECK(all[0].rows.size() == kRowsMax && all[0].moreRows == 6000 - kRowsMax);
    CHECK(all[1].rows[0].oldValue->place == 0 && all[1].rows[0].newValue->place == 1 && all[1].rows[0].newValue->text == "1.000");
    v.opened->changes[0].moreRows = 4;
    CHECK(c.set(v) && c.data().opened->changes[0].moreRows == 6004 - kRowsMax);
    v.opened->summary = std::string(9000, 'x');
    CHECK(c.set(v) && c.paragraphs().size() == 1 && c.paragraphs()[0].size() < kSummaryMax + 4);
    v.opened = example();
    CHECK(c.set(v) && !c.set(v));       // the same again paints nothing
}

// What each state says, and what stands out in the list.
void testWords()
{
    Change c = change(1, "Volume of Pad");
    c.summary = "-6.0 dB to -8.0 dB";
    CHECK(stateText(c) == c.summary && !warns(c) && !dimmed(c) && messageOf(c).empty());
    c.effect = Effect::Delete;
    CHECK(stateText(c) == "Deleted");
    c.state = C::Waiting;
    CHECK(stateText(c) == "Deletes" && dimmed(c));
    c.effect = Effect::Overwrite;
    CHECK(stateText(c) == "Overwrites");
    c.state = C::DoneOther;
    c.reached = RowValue{ "-5.9 dB" };
    CHECK(warns(c) && stateText(c) == "Other value" && messageOf(c) == "Now: -5.9 dB");
    c.message = "It rounds.";
    CHECK(messageOf(c) == "It rounds. Now: -5.9 dB");
    for (const C s : { C::DonePart, C::Failed, C::Unknown, C::Kept, C::ChangedSince }) {
        c.state = s;
        CHECK(warns(c) && !stateText(c).empty());
        c.message.clear();
        c.reached.reset();
        CHECK(messageOf(c).empty() == (s != C::Unknown));      // the state says it all, but then he has to look himself
    }
    c.state = C::PutBack;
    CHECK(!warns(c) && dimmed(c) && stateText(c) == "Put back");
}

void testDial()
{
    Change c = dial(1);
    const auto is = [&](const char* first, const char* a, const char* second, const char* b) {
        const DialPair d = dialOf(c, 0);
        return std::string(d.first.label) == first && d.first.text == a && std::string(d.second.label) == second && d.second.text == b;
    };
    CHECK(is("Before", "40 Hz", "Now", "120 Hz"));
    c.state = C::Waiting;
    CHECK(is("Now", "40 Hz", "New", "120 Hz"));
    c.state = C::PutBack;
    CHECK(is("Was", "120 Hz", "Now", "40 Hz"));
    c.state = C::Unknown;
    CHECK(is("Before", "40 Hz", "Asked", "120 Hz"));
    c.state = C::DoneOther;
    c.reached = RowValue{ "110 Hz", .37 };
    CHECK(is("Before", "40 Hz", "Now", "110 Hz") && dialOf(c, 0).second.place == .37);
}

// Folded, except what went wrong or stands alone; his own click counts for longer than that.
void testFolds()
{
    PanelView v;
    v.opened = example();
    Content c;
    c.set(v);
    const auto open = [&](size_t i) { return c.unfolded(c.data().opened->changes[i]); };
    CHECK(!open(0) && !open(1) && !c.atWork());
    c.toggle(v.opened->changes[0].id);
    CHECK(open(0));
    v.opened->changes[0].state = v.opened->changes[1].state = C::Failed;
    v.opened->changes[2].state = C::Running;
    c.set(v);
    CHECK(open(0) && open(1) && c.atWork() == size_t{ 2 });
    c.toggle(v.opened->changes[1].id);
    v.opened->message = "another";
    c.set(v);
    CHECK(!open(1));
    v.opened->changes.resize(1);
    v.opened->changes[0] = change(99, "Alone");
    c.set(v);
    CHECK(open(0));
}

}  // namespace

int main()
{
    testCleanText();
    testWrap();
    testCleaned();
    testWords();
    testDial();
    testFolds();
    headTests();
    languageTests();
    listTests();
    openedTests();
    std::printf("cunductor-panel-selftest: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
