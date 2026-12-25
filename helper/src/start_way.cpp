#include "start_way.h"

namespace cunductor::helper {
namespace {

bool isConsole(HANDLE h)
{
    DWORD mode = 0;
    return GetConsoleMode(h, &mode) != 0;
}
bool isNothing(HANDLE h) { return !h || h == INVALID_HANDLE_VALUE || GetFileType(h) == FILE_TYPE_UNKNOWN; }

} // namespace

bool openedByHand(HANDLE in, HANDLE out) { return isConsole(in) || (isNothing(in) && (isNothing(out) || isConsole(out))); }

std::wstring byHandText(LANGID language, bool waits)
{
    struct { const wchar_t *what, *key; } say = { L"MCP server for Cubase. AI clients start it themselves; it need not be opened.", L"Press any key to close" };
    const WORD sub = SUBLANGID(language);
    if (PRIMARYLANGID(language) == LANG_JAPANESE) say = { L"Cubase 用の MCP サーバー。AI クライアントが自動で起動するため、開く必要はありません。", L"何かキーを押すと閉じます" };
    else if (PRIMARYLANGID(language) == LANG_CHINESE && (sub == SUBLANG_CHINESE_TRADITIONAL || sub == SUBLANG_CHINESE_HONGKONG || sub == SUBLANG_CHINESE_MACAU))
        say = { L"Cubase 的 MCP 伺服器。AI 工具會自行啟動它，無需開啟。", L"按任意鍵關閉" };
    else if (PRIMARYLANGID(language) == LANG_CHINESE) say = { L"Cubase 的 MCP 服务器。AI 工具会自行启动它，无需打开。", L"按任意键关闭" };
    std::wstring text = std::wstring(L"Cunductor\r\n") + say.what + L"\r\n";
    if (waits) text += std::wstring(L"\r\n") + say.key + L"\r\n";
    return text;
}

void tellByHand()
{
    bool waits = AllocConsole() != 0;           // refused where there is one already
    if (waits) SetConsoleTitleW(L"Cunductor");
    else {
        DWORD others[2];
        waits = GetConsoleProcessList(others, 2) == 1 && GetConsoleWindow();
    }
    // Not to stdout: that belongs to the protocol.
    const HANDLE out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    const std::wstring text = byHandText(GetUserDefaultUILanguage(), waits);
    DWORD n = 0;
    if (out != INVALID_HANDLE_VALUE) WriteConsoleW(out, text.data(), (DWORD)text.size(), &n, nullptr);
    if (!waits || out == INVALID_HANDLE_VALUE) return;
    const HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    INPUT_RECORD r{};
    while (ReadConsoleInputW(in, &r, 1, &n) && !(r.EventType == KEY_EVENT && r.Event.KeyEvent.bKeyDown)) {}
}

void leaveOwnWindow()
{
    DWORD others[2];
    if (GetConsoleProcessList(others, 2) == 1) FreeConsole();
}

} // namespace cunductor::helper
