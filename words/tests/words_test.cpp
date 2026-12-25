// How a text of ours is put together, and that none can miss a language.
#include <cstdio>

#include "cunductor/counted.h"
#include "cunductor/panel_texts.h"

using namespace cunductor;

static int g_failed = 0, g_passed = 0;
#define CHECK(expr) ((expr) ? (void)++g_passed : (void)(++g_failed, std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr)))

// The constructor of Text asks this while it is compiled.
static_assert(words::complete({ "{0} of {1}", "{1}\xE4\xB8\xAD {0}", "{1} {0}", "{1}: {0}" }));
static_assert(!words::complete({ "a", "b", "", "d" }));
static_assert(!words::complete({ "{0} on {1}", "{0} {1}", "{0}", "{1} {0}" }));

int main()
{
    constexpr Text kOn{ "{0} on {1}", "{1}\xE4\xB8\x8A\xE7\x9A\x84 {0}", "{1}: {0}", "{1} / {0}" };
    CHECK(say(kOn, "Vital", "Bass").shown() == "Vital on Bass");
    speak(Language::Japanese);
    const Words both = say(kOn, say(kOn, "Mix", "Vital"), 3);
    CHECK(both.en() == "Mix on Vital on 3" && both.shown() == "3 / Vital / Mix");
    CHECK(say(kOn, "{1}", "x").shown() == "x / {1}");                               // a name is no place
    CHECK(("the " + both).shown() == "the 3 / Vital / Mix");
    CHECK(sentence("ab").shown() == "ab\xE3\x80\x82" && sentence("ab").en() == "Ab." && sentence("Ab.") == "Ab." && sentence("").empty());
    speak(Language::Marked);
    CHECK(say(kOn, "Vital", "Bass").shown() == "Vital\x02 on \x03" "Bass" && say(kOn, "Vital", "Bass").en() == "Vital on Bass");
    speak(Language::English);
    CHECK(plural(1, "note").shown() == "1 note" && plural(3, "note").shown() == "3 notes");
    CHECK(listOf({ "a" }, 3) == "a" && listOf({ "a", "b" }, 3) == "a and b" && listOf({ "a", "b", "c" }, 3) == "a, b and c" && listOf({ "a", "b", "c", "d" }, 2) == "a, b and 2 more");
    std::printf("cunductor-words-test: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
