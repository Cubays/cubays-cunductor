#include "file_bytes.h"

#include <windows.h>

#include <algorithm>

namespace cunductor::presets {
namespace {

FileRead readFrom(const std::wstring& path, size_t count, bool whole, std::vector<uint8_t>& out)
{
    out.clear();
    HANDLE file = CreateFileW(longPath(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) return FileRead::Failed;
    FileRead result = FileRead::Failed;
    LARGE_INTEGER size{};
    if (GetFileType(file) == FILE_TYPE_DISK && GetFileSizeEx(file, &size) && size.QuadPart >= 0) {
        if (whole && (uint64_t)size.QuadPart > count) {
            result = FileRead::TooBig;
        } else {
            out.resize((size_t)std::min<uint64_t>(count, (uint64_t)size.QuadPart));
            size_t done = 0;
            DWORD got = 1;
            result = FileRead::Ok;
            while (done < out.size() && got) {
                if (!ReadFile(file, out.data() + done, (DWORD)std::min<size_t>(out.size() - done, 1u << 20), &got, nullptr)) {
                    result = FileRead::Failed;
                    break;
                }
                done += got;
            }
            out.resize(done);       // shorter when it was cut while being read
        }
    }
    CloseHandle(file);
    if (result != FileRead::Ok) out.clear();
    return result;
}

} // namespace

FileRead readWhole(const std::wstring& path, size_t max, std::vector<uint8_t>& out)
{
    return readFrom(path, max, true, out);
}

FileRead readStart(const std::wstring& path, size_t count, std::vector<uint8_t>& out)
{
    return readFrom(path, count, false, out);
}

std::wstring longPath(const std::wstring& path)
{
    if (path.starts_with(L"\\\\?\\") || path.starts_with(L"\\\\.\\")) return path;
    std::wstring out = path;
    std::replace(out.begin(), out.end(), L'/', L'\\');
    if (out.starts_with(L"\\\\")) return L"\\\\?\\UNC" + out.substr(1);
    if (out.size() > 2 && out[1] == L':' && out[2] == L'\\') return L"\\\\?\\" + out;
    return out;
}

} // namespace cunductor::presets
