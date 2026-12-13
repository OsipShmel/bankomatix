#ifndef BANKOMATIX_ATOMIC_FILE_H
#define BANKOMATIX_ATOMIC_FILE_H

#include <filesystem>
#include <string>

namespace bankomatix {

// Publishes a complete file by renaming it on the target filesystem.
[[nodiscard]] bool replaceFileAtomically(const std::filesystem::path& target, const std::string& contents);

} // namespace bankomatix

#endif
