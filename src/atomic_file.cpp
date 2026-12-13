#include "atomic_file.h"

#include <fstream>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#endif

namespace bankomatix {
namespace {

namespace fs = std::filesystem;

bool writeStagedFile(const fs::path& path, const std::string& contents) {
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        return false;
    }
    output << contents;
    output.flush();
    output.close();
    return static_cast<bool>(output);
}

bool publishStagedFile(const fs::path& staged, const fs::path& target) {
    std::error_code error;
#ifdef _WIN32
    const fs::path absoluteTarget = fs::absolute(target, error);
    if (error) {
        return false;
    }
    const std::wstring& name = absoluteTarget.native();
    constexpr std::size_t nameOffset = offsetof(FILE_RENAME_INFO, FileName);
    if (name.size() >= (std::numeric_limits<DWORD>::max() - nameOffset) / sizeof(wchar_t)) {
        return false;
    }
    const std::size_t nameBytes = name.size() * sizeof(wchar_t);
    const std::size_t size = std::max(sizeof(FILE_RENAME_INFO), nameOffset + nameBytes + sizeof(wchar_t));
    const std::unique_ptr<unsigned char[]> buffer = std::make_unique<unsigned char[]>(size);
    FILE_RENAME_INFO* rename = new (buffer.get()) FILE_RENAME_INFO{};
    rename->ReplaceIfExists = TRUE;
    rename->FileNameLength = static_cast<DWORD>(nameBytes);
    std::memcpy(buffer.get() + nameOffset, name.data(), nameBytes);

    HANDLE file = CreateFileW(staged.c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    const bool published = SetFileInformationByHandle(file, FileRenameInfo, rename, static_cast<DWORD>(size)) != 0;
    CloseHandle(file);
    file = INVALID_HANDLE_VALUE;
    return published;
#else
    fs::rename(staged, target, error);
    return !error;
#endif
}

} // namespace

bool replaceFileAtomically(const fs::path& target, const std::string& contents) {
    for (int attempt = 0; attempt < 256; ++attempt) {
        fs::path stagingDirectory = target;
        stagingDirectory += ".tmp." + std::to_string(attempt);
        std::error_code error;
        if (!fs::create_directory(stagingDirectory, error)) {
            if (error && error != std::errc::file_exists) {
                return false;
            }
            continue;
        }

        const fs::path staged = stagingDirectory / "pending";
        const bool published = writeStagedFile(staged, contents) && publishStagedFile(staged, target);
        fs::remove(staged, error);
        fs::remove(stagingDirectory, error);
        return published;
    }
    return false;
}

} // namespace bankomatix
