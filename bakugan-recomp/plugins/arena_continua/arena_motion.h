#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "arena_profiles.hpp"

namespace arena31::motion {

bool unpack_segs(const std::vector<uint8_t>& input, std::vector<uint8_t>& output,
                 std::string& error);
std::string digest_sha256_hex(const std::vector<uint8_t>& data);

class D00Archive {
public:
    bool open(const std::filesystem::path& root_or_bin, std::string& error);
    bool read(uint32_t index, std::vector<uint8_t>& output, std::string& error);

private:
    std::filesystem::path arc_path_;
    std::ifstream arc_;
    uint64_t arc_size_ = 0;
    uint32_t count_ = 0;
    std::vector<uint32_t> sizes_;
    std::vector<uint32_t> offsets_;
};

bool build_profile(D00Archive& archive, const Profile& profile,
                   std::vector<uint8_t>& output, std::string& error);

} // namespace arena31::motion
