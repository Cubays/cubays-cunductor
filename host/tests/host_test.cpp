#include "cunductor/session_ids.h"
#include "internal.h"
#include "selection.h"
#include "text.h"
#include "text_value.h"

#include <cmath>
#include <cstdio>

#include "check.h"

using namespace cunductor::host;

int checks = 0, failures = 0;

static const void* h(uintptr_t n) { return reinterpret_cast<const void*>(n); }
static uint64_t n(uint64_t v) { return v; }

static void selection()
{
    // Tracks 1 .. 4, where 2 and 3 share a name in Cubase: only handles are compared.
    auto list = [](int a, int b = 0) {
        std::vector<Row> rows;
        for (int i = 1; i <= 4; ++i) rows.push_back({ h(i), i == a || i == b });
        return rows;
    };
    Choice c = choose(list(3), h(3), true);
    CHECK(c.selection == Selection::Track && c.rows.size() == 1 && c.rows[0] == 2 && !c.hidden);
    c = choose(list(2), h(2), true);
    CHECK(c.selection == Selection::Track && c.rows[0] == 1);
    // A MIDI or folder track: selected, but no active track.
    c = choose(list(4), nullptr, false);
    CHECK(c.selection == Selection::NotCovered && c.rows[0] == 3 && c.count == 1);
    CHECK(choose(list(0), nullptr, false).selection == Selection::None);
    CHECK(choose({}, nullptr, false).selection == Selection::NoTracks);
    // A MIDI track and an audio track: never just the audio one.
    c = choose(list(1, 4), h(1), true);
    CHECK(c.selection == Selection::Several && c.rows.size() == 2 && c.count == 2);
    // The selected track is hidden; alone, and beside a MIDI track.
    c = choose(list(0), h(9), true);
    CHECK(c.selection == Selection::Track && c.hidden && c.rows.empty() && c.count == 1);
    CHECK(choose(list(4), h(9), true).selection == Selection::Several);
    CHECK(choose({}, h(9), true).selection == Selection::Track);
    // The list says 3, the active track still 2; or the active track is gone.
    CHECK(choose(list(3), h(2), true).selection == Selection::Changing);
    CHECK(choose(list(0), h(9), false).selection == Selection::Changing);
}

static void ids()
{
    SessionIds t('t'), i('p');
    t.newSession(7);
    i.newSession(7);
    std::string a = t.idFor(n(100)), b = t.idFor(n(200));
    CHECK(a != b && a == t.idFor(n(100)) && a[0] == 't');
    CHECK(t.find(a) == n(100) && t.find(b) == n(200));
    CHECK(!t.find("") && !t.find("t-1") && !i.find(a) && t.idFor(0).empty());
    CHECK(i.idFor(n(100)) != a);
    // Another project or a reloaded mod: old ids are not found, also when the numbers start again.
    t.newSession(7);
    std::string c = t.idFor(n(300));
    CHECK(c != a && !t.find(a) && t.find(c) == n(300));
    CHECK(t.isOld(a) && t.isOld(b) && !t.isOld(c) && !t.isOld("Vox") && !t.isOld("") && !i.isOld(a));
    // Away to another project and back: Cubays hands out new handles, and even an equal one gets no old id again.
    t.newSession(8);
    CHECK(t.idFor(n(300)) != c && !t.find(c) && t.isOld(c));
}

static void texts()
{
    CHECK(hasWords("Filter 1 Cutoff", "") && hasWords("Filter 1 Cutoff", "cutoff FILTER") && hasWords("Filter 1 Cutoff", " 1  cut "));
    CHECK(!hasWords("Filter 1 Cutoff", "filter 2") && !hasWords("", "x") && hasWords("", ""));
    CHECK(hasWords("\xC3\x84nderung", "\xC3\xA4nder") && hasWords("\xE4\xB8\xBB\xE9\x9F\xB3\xE9\x87\x8F", "\xE9\x9F\xB3"));
    CHECK(withUnit("469", "Hz") == "469 Hz" && withUnit("8.1 dB", "dB") == "8.1 dB" && withUnit("8.1dB ", " dB") == "8.1dB");
    CHECK(withUnit("Off", "") == "Off" && withUnit("", "Hz").empty());
}

static std::string format(const char* f, double v)
{
    char buf[64];
    snprintf(buf, sizeof buf, f, v);
    return buf;
}

static void textToValue()
{
    CHECK(sameText("-6.0 dB", "-6 dB") && sameText("-6.0 dB", "-6") && sameText("1.20 kHz", "1200 Hz") && sameText("1200 Hz", "1.2k") == false);
    CHECK(!sameText("-60.0 dB", "banana") && !sameText("10.0 ms", "1 s") && !sameText("-5.0 dB", "-6 dB") && !sameText("", ""));
    CHECK(sameText("-oo dB", "-inf dB") && sameText("\xE2\x88\x92" "6.0 dB", "-6 dB") && sameText("Saw", " saw ") && sameText("0,5 s", "0.5 s"));

    // A level from -60 to +12 dB that does not run in a straight line; the plug-in's own conversion lies, or knows nothing.
    TextSource level;
    level.shown = [](double v) { return format("%.1f dB", -60 + 72 * v * v); };
    for (int kind = 0; kind < 2; ++kind) {
        level.convert = [=](const std::string&) { return kind ? std::optional<double>(0.0) : std::nullopt; };
        auto r = findValue(level, "-6 dB");
        CHECK(r.value && level.shown(*r.value) == "-6.0 dB");
        r = findValue(level, "-6");
        CHECK(r.value && level.shown(*r.value) == "-6.0 dB");
        r = findValue(level, "banana");
        CHECK(!r.value && r.choices.size() == 11 && r.choices.front().second == "-60.0 dB" && r.choices.back().second == "12.0 dB");
        r = findValue(level, "20 dB");                          // out of reach: the values at that end
        CHECK(!r.value && r.choices.back().second == "12.0 dB" && r.choices.front().first > 0.5);
        CHECK(!findValue(level, "-6 Hz").value);
    }
    level.convert = [](const std::string&) { return std::optional<double>(std::sqrt(54.0 / 72)); };
    CHECK(std::fabs(*findValue(level, "-6.0 dB").value - std::sqrt(54.0 / 72)) < 1e-12);

    // Hz below 1000 and kHz above; and one that falls.
    TextSource freq;
    freq.convert = [](const std::string&) { return std::nullopt; };
    freq.shown = [](double v) { const double hz = 20 * std::pow(1000, v); return hz < 1000 ? format("%.0f Hz", hz) : format("%.2f kHz", hz / 1000); };
    for (const char* t : { "440 Hz", "2.5 kHz", "2500 Hz", "20 kHz", "1000 Hz" }) {
        auto r = findValue(freq, t);
        CHECK(r.value && sameText(freq.shown(*r.value), t));
    }
    freq.shown = [](double v) { return format("%.0f ms", 100 - 90 * v); };
    CHECK(freq.shown(*findValue(freq, "37 ms").value) == "37 ms");

    TextSource two;
    two.convert = [](const std::string&) { return std::nullopt; };
    two.shown = [](double v) { return format("%.0f%%", 100 * v) + format(" [%.1f dB]", -60 + 60 * v); };
    for (const char* t : { "25%", "-9 dB", "85% [-9.0 dB]" }) CHECK(findValue(two, t).value);
    CHECK(two.shown(*findValue(two, "-9 dB").value) == "85% [-9.0 dB]" && two.shown(*findValue(two, "25 %").value).starts_with("25%"));
    CHECK(!findValue(two, "25 Hz").value && findValue(two, "25 Hz").choices.back().second.ends_with(" dB]"));

    TextSource wave;
    wave.steps = 3;
    wave.convert = [](const std::string&) { return std::optional<double>(0.1); };
    wave.shown = [](double v) { static const char* n[] = { "Sine", "Saw", "Square", "Noise" }; return std::string(n[(int)std::lround(v * 3)]); };
    CHECK(std::fabs(*findValue(wave, "square").value - 2.0 / 3) < 1e-12);
    CHECK(!findValue(wave, "Triangle").value && findValue(wave, "Triangle").choices.size() == 4);
}

void languages()
{
    using enum cunductor::Language;
    const char* const ja = "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", *zh = "\xE6\x97\xA5\xE8\xAF\xAD";
    CHECK(languageFor("zh", zh, 0x0804) == SimplifiedChinese && languageFor("zh", zh, 0x0409) == SimplifiedChinese);
    CHECK(languageFor("zh", zh, 0x0404) == TraditionalChinese && languageFor("zh", zh, 0x0C04) == TraditionalChinese);
    CHECK(languageFor("en", ja, 0x0409) == Japanese && languageFor("en", "Japanese", 0x0404) == English && languageFor("en", "Japanisch", 0x0411) == English && languageFor("", "", 0) == English);
}

int main()
{
    languages();
    textToValue();
    selection();
    ids();
    texts();
    songTests();
    audioTests();
    expressionTests();
    barsTests();
    chainTests();
    activeProjectTests();
    whatChangedTests();
    commandTests();
    marksTests();
    modulationTests();
    patternTests();
    pointingTests();
    pointingOldCoreTests();
    printf("host: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
