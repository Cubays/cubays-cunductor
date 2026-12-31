// Which language Cubase shows: Cubays says "zh" or not, and Cubase's own word for Japanese tells the rest.
#include <windows.h>

#include "cunductor/host.h"
#include "internal.h"

namespace cunductor::host {
namespace {

// Cubase has one Chinese, the simplified one: he reads the other where his Windows is in it.
bool traditional(LANGID l)
{
    const WORD sub = SUBLANGID(l);
    return PRIMARYLANGID(l) == LANG_CHINESE && (sub == SUBLANG_CHINESE_TRADITIONAL || sub == SUBLANG_CHINESE_HONGKONG || sub == SUBLANG_CHINESE_MACAU);
}

} // namespace

std::string cubasesWord(const char* english)
{
    char text[64]{};
    if (!CU_HOST_HAS_FN(H, cubaseTranslate) || H->cubaseTranslate(english, text, sizeof text) >= (int)sizeof text) return {};
    return text;
}

Language languageFor(const std::string& uiLanguage, const std::string& wordForJapanese, uint16_t windows)
{
    if (uiLanguage == "zh") return traditional(windows) ? Language::TraditionalChinese : Language::SimplifiedChinese;
    return wordForJapanese == "日本語" ? Language::Japanese : Language::English;
}

void learnLanguage()
{
    const char* ui = CU_HOST_HAS_FN(H, uiLanguage) ? H->uiLanguage() : nullptr;
    speak(languageFor(ui ? ui : "", cubasesWord("Japanese"), GetUserDefaultUILanguage()));
}

} // namespace cunductor::host
