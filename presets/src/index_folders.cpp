// Where the plug-ins keep their presets: their own settings files first, else the usual place.
#include <windows.h>
#include <shlobj.h>

#include "bounded_json.h"
#include "bytes.h"
#include "cunductor/preset_index.h"
#include "file_bytes.h"
#include "text.h"

namespace cunductor::presets {
namespace {

std::wstring knownPlace(const KNOWNFOLDERID& id)
{
    PWSTR path = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &path)) && path) out = path;
    CoTaskMemFree(path);
    return out;
}

bool isFolder(const std::wstring& path)
{
    DWORD attributes = path.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(longPath(path).c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

// A text member of a settings file in JSON; "" = no such file or member.
std::wstring setting(const std::wstring& file, const char* name)
{
    std::vector<uint8_t> bytes;
    if (readWhole(file, 4u << 20, bytes) != FileRead::Ok) return {};
    auto json = parseBounded(asText(bytes), nullptr);
    std::wstring path = json ? wide((*json)[name].str()) : std::wstring();
    while (path.size() > 3 && (path.back() == L'\\' || path.back() == L'/')) path.pop_back();
    return path;
}

void add(std::vector<Folder>& out, const char* of, const std::wstring& fromSettings, const std::wstring& usual, const wchar_t* below)
{
    bool own = isFolder(fromSettings);
    std::wstring path = own ? fromSettings : usual;
    if (*below && isFolder(path + below)) path += below;
    if (isFolder(path)) out.push_back({ of, path, own });
}

} // namespace

Places placesOfUser()
{
    return { knownPlace(FOLDERID_Documents), knownPlace(FOLDERID_RoamingAppData), knownPlace(FOLDERID_ProgramData) };
}

std::vector<Folder> knownFolders(const Places& places)
{
    std::vector<Folder> out;
    const std::wstring &documents = places.documents, &roaming = places.roaming;
    if (!documents.empty()) {
        add(out, "Vital", setting(roaming + L"\\vital\\Vital.config", "data_directory"), documents + L"\\Vital", L"");
        add(out, "Serum", setting(roaming + L"\\Xfer\\Serum\\SerumPrefs.json", "Serum Presets Path"), documents + L"\\Xfer\\Serum Presets", L"\\Presets");
        add(out, "Serum 2", setting(roaming + L"\\Xfer\\Serum 2\\Serum2Prefs.json", "Serum Presets Path"), documents + L"\\Xfer\\Serum 2 Presets", L"\\Presets");
    }
    for (const std::wstring* place : { &documents, &roaming, &places.programData })     // the three VST3 names
        if (!place->empty()) add(out, "VST3 presets", {}, *place + L"\\VST3 Presets", L"");
    return out;
}

} // namespace cunductor::presets
