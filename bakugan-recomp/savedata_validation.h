#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace bakugan {

enum class SaveSlotValidity {
    Valid = 0,
    MissingPlayerBin,
    InvalidHeader,
    NoCharacter,
};

struct SaveSlotCheck {
    SaveSlotValidity status = SaveSlotValidity::Valid;

    bool valid() const { return status == SaveSlotValidity::Valid; }

    const char* code() const {
        switch (status) {
        case SaveSlotValidity::Valid:            return "valid";
        case SaveSlotValidity::MissingPlayerBin: return "missing_player_bin";
        case SaveSlotValidity::InvalidHeader:    return "invalid_header";
        case SaveSlotValidity::NoCharacter:      return "no_character";
        }
        return "unknown";
    }

    const wchar_t* badge() const {
        switch (status) {
        case SaveSlotValidity::Valid:            return L"";
        case SaveSlotValidity::MissingPlayerBin: return L"EMPTY";
        case SaveSlotValidity::InvalidHeader:    return L"CORRUPT";
        case SaveSlotValidity::NoCharacter:      return L"NO CHAR";
        }
        return L"INVALID";
    }

    const wchar_t* message() const {
        switch (status) {
        case SaveSlotValidity::Valid:
            return L"";
        case SaveSlotValidity::MissingPlayerBin:
            return L"Slot has no PLAYER.BIN \u2014 cannot load.";
        case SaveSlotValidity::InvalidHeader:
            return L"Corrupted save file \u2014 cannot load.";
        case SaveSlotValidity::NoCharacter:
            return L"No Story character in this slot \u2014 cannot import to Battle Arena.";
        }
        return L"Invalid save slot \u2014 cannot load.";
    }
};

// Bakugan PLAYER.BIN format:
//   0x00..0x05 : "BKN\0\0\x05"
//   0x08..0x0B : big-endian declared size (0x00003670)
//   0x10..end  : 0x3660-byte player bank; body[0x362E] != 0 once a Story character exists.
//
// Important: Normal title/menu load MUST allow body[0x362E] == 0 so players can
// enter the game and play Battle Arena without creating a Story character.
// Only Battle Arena's custom character import (CBACharacterLoadTask) requires
// a Story character (require_story_character = true).
constexpr size_t kPlayerBinStoryBodyOffset = 0xB4u;
constexpr size_t kPlayerBinStoryBlockSize = 0x29F0u;
constexpr size_t kPlayerBinStoryDecksOffset = 0x2844u; // save + 0x2C9C - 0x458
constexpr size_t kPlayerBinStoryDeckStride = 0x4Cu;
constexpr size_t kPlayerBinStoryDeckCount = 6u;
constexpr size_t kPlayerBinStoryDeckSentinelLen = 0x24u; // 36 bytes of 0xFF per empty deck
constexpr size_t kPlayerBinStoryBpOffset = 0x29ECu;      // save + 0x2E44 - 0x458

// Returns false for all-zero blocks and unloaded/characterless templates where
// name, roster, cards and BP are all zero and the 6 deck blocks contain only
// 0x00 or default 0xFF empty-slot sentinels.
inline bool story_block_has_progress(const uint8_t* story_29f0) {
    if (!story_29f0)
        return false;
    for (size_t i = 0; i < kPlayerBinStoryDecksOffset; ++i) {
        if (story_29f0[i] != 0u)
            return true;
    }
    for (size_t i = kPlayerBinStoryBpOffset; i < kPlayerBinStoryBlockSize; ++i) {
        if (story_29f0[i] != 0u)
            return true;
    }
    for (size_t i = kPlayerBinStoryDecksOffset; i < kPlayerBinStoryBpOffset; ++i) {
        const uint8_t b = story_29f0[i];
        if (b == 0u)
            continue;
        if (b == 0xFFu) {
            const size_t rel = i - kPlayerBinStoryDecksOffset;
            const size_t deck_idx = rel / kPlayerBinStoryDeckStride;
            const size_t deck_off = rel % kPlayerBinStoryDeckStride;
            if (deck_idx < kPlayerBinStoryDeckCount &&
                deck_off < kPlayerBinStoryDeckSentinelLen) {
                continue;
            }
        }
        return true;
    }
    return false;
}

inline SaveSlotCheck validate_bakugan_save_slot(const std::wstring& slot_dir_path,
                                                const char* dir_name = nullptr,
                                                bool require_story_character = false) {
    if (dir_name && std::strstr(dir_name, "SYSTEM-DATA") != nullptr)
        return {SaveSlotValidity::Valid};

    constexpr size_t kPlayerBinSize = 0x3670u;
    constexpr size_t kHeaderSize = 0x10u;
    constexpr size_t kCharacterValidOffset = 0x362Eu;

    const std::filesystem::path player_bin = std::filesystem::path(slot_dir_path) / L"PLAYER.BIN";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(player_bin, ec))
        return {SaveSlotValidity::MissingPlayerBin};

    const auto file_size = std::filesystem::file_size(player_bin, ec);
    if (ec || file_size != kPlayerBinSize)
        return {SaveSlotValidity::InvalidHeader};

    std::ifstream in(player_bin, std::ios::binary);
    if (!in)
        return {SaveSlotValidity::InvalidHeader};

    std::vector<uint8_t> data(kPlayerBinSize);
    if (!in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
        return {SaveSlotValidity::InvalidHeader};

    static constexpr uint8_t kMagic[6] = {'B', 'K', 'N', 0x00, 0x00, 0x05};
    if (std::memcmp(data.data(), kMagic, sizeof(kMagic)) != 0)
        return {SaveSlotValidity::InvalidHeader};

    const uint32_t declared = (static_cast<uint32_t>(data[8]) << 24) |
                              (static_cast<uint32_t>(data[9]) << 16) |
                              (static_cast<uint32_t>(data[10]) << 8) |
                              static_cast<uint32_t>(data[11]);
    if (declared != kPlayerBinSize)
        return {SaveSlotValidity::InvalidHeader};

    if (require_story_character &&
        (data[kHeaderSize + kCharacterValidOffset] == 0u ||
         !story_block_has_progress(data.data() + kHeaderSize + kPlayerBinStoryBodyOffset)))
        return {SaveSlotValidity::NoCharacter};

    return {SaveSlotValidity::Valid};
}

} // namespace bakugan
