// What the tests of the panel share: their counters, a made-up font and an example of a round.
#pragma once
#include <cstdio>
#include <string>

#include "head.h"
#include "list.h"
#include "opened.h"

using namespace cunductor;
using namespace cunductor::panel;
using C = ChangeState;
using P = Permission::State;
using On = Hit::On;
using Look = RoundLine::Look;

inline int g_failed = 0, g_passed = 0;

inline void check(bool ok, const char* expr, const char* file, int line)
{
    if (ok) { ++g_passed; return; }
    ++g_failed;
    std::fprintf(stderr, "FAIL %s line %d: %s\n", file, line, expr);
}
#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

void headTests();
void languageTests();
void listTests();
void openedTests();

// 7 per ASCII character, 13 per other one.
inline float width(const std::string& s)
{
    float w = 0;
    for (unsigned char c : s) w += c < 0x80 ? 7.f : (c & 0xC0) == 0xC0 ? 13.f : 0.f;
    return w;
}
inline float widthFont(const std::string& s, CuFontRole) { return width(s); }

inline bool within(CuRect in, CuRect out) { return in.x >= out.x && in.y >= out.y && in.x + in.w <= out.x + out.w + .01f && in.y + in.h <= out.y + out.h + .01f; }
inline bool apart(CuRect a, CuRect b) { return a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y; }
inline CuPoint middle(CuRect r) { return { r.x + r.w / 2, r.y + r.h / 2 }; }

inline Change change(uint64_t id, std::string title, Effect e = Effect::Change, size_t rows = 1)
{
    Change c;
    c.id = id;
    c.title = std::move(title);
    c.summary = std::to_string(rows) + " rows";
    c.effect = e;
    c.state = C::Done;
    for (size_t i = 0; i < rows; ++i)
        c.rows.push_back({ DetailRow::Kind::Text, "row " + std::to_string(i), RowValue{ "-4.0 dB" }, RowValue{ "-6.0 dB" } });
    return c;
}

inline Change dial(uint64_t id)
{
    Change c = change(id, "Low Cut, Equalizer on Rhodes", Effect::Change, 0);
    c.rows.push_back({ DetailRow::Kind::Dial, "Low Cut", RowValue{ "40 Hz", 0.2 }, RowValue{ "120 Hz", 0.4 } });
    c.opens = true;
    return c;
}

// Five changes: the third deletes, the fifth is a parameter.
inline RoundPage example()
{
    RoundPage p;
    p.line = { 7, "Bass for the chorus", "14:32, 5 changes, Studio Chat", "Done", Look::Done };
    p.summary = "The chorus has a bass now.\nListen to bar 21.";
    p.totals = "1 new track, 46 new notes";
    p.changes = { change(1, "New track", Effect::Create), change(2, "Notes", Effect::Create, 6), change(3, "Old part", Effect::Delete), change(4, "Volumes", Effect::Change, 2), dial(5) };
    p.offersBack = p.backWorks = true;
    return p;
}
