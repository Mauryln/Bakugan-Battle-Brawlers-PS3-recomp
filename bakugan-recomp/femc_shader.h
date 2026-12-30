#pragma once

#include <windows.h>
#include <filesystem>
#include <string>

namespace bakugan::mods {

// A FemC data ZIP must never gain native code execution. Read RCDATA only.
inline std::string femc_resource(const std::filesystem::path &path, WORD id) {
    const auto absolute = std::filesystem::absolute(path);
    HMODULE mod = LoadLibraryExW(absolute.c_str(), nullptr,
                                 LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!mod) return {};
    HRSRC res = FindResourceW(mod, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    DWORD size = res ? SizeofResource(mod, res) : 0;
    std::string source;
    if (size && size <= 512 * 1024) {
        if (auto data = LoadResource(mod, res))
            if (auto bytes = static_cast<const char *>(LockResource(data)))
                source.assign(bytes, size);
    }
    FreeLibrary(mod);
    return source;
}

inline bool femc_native_abi(const std::filesystem::path &path) {
    return femc_resource(path, 102) == "BakuganFemC/1";
}

inline std::string femc_shader_source(const std::filesystem::path &path) {
    auto source = femc_resource(path, 101);
    if ((!source.starts_with("// BakuganFemC shader ABI 1\n") &&
         !source.starts_with("// BakuganFemC shader ABI 1\r\n")) || source.find('\0') != std::string::npos)
        return {};
    return source;
}

} // namespace bakugan::mods
