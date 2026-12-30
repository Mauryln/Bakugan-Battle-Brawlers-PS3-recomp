#pragma once

#include "savedata_validation.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace bakugan::flow {

constexpr size_t kPlayerBinSize = 0x3670u;
constexpr size_t kPlayerBinHeaderSize = 0x10u;
constexpr size_t kPlayerBinBodySize = 0x3660u;
constexpr size_t kPlayerBinCharValidOffset = 0x362Eu;
constexpr uint32_t kSavePtrStoryOffset = 0x458u;
constexpr size_t kPlayerBinStoryBodyOffset = 0xB4u;
constexpr size_t kPlayerBinStoryBlockSize = 0x29F0u; // covers roster (+0xD0), cards (+0x27B8), 6 decks (+0x28F8), BP (+0x2AA0)

enum class Trigger : uint32_t {
    None = 0,
    CutsceneEnter,
    CutsceneExit,
    BattleWinBp,
    ShopSpendBp,
    DeckChanged,
};

inline const char* trigger_name(Trigger t) {
    switch (t) {
    case Trigger::CutsceneEnter: return "cutscene_enter";
    case Trigger::CutsceneExit:  return "cutscene_exit";
    case Trigger::BattleWinBp:   return "battle_win_bp";
    case Trigger::ShopSpendBp:   return "shop_spend_bp";
    case Trigger::DeckChanged:   return "deck_changed";
    default:                     return "none";
    }
}

// 64-bit FNV-1a hash of the 6-deck block (save + 0x2C9C, 6 * 0x4C = 0x1C8 bytes).
inline uint64_t compute_deck_hash(const uint8_t* data, size_t len) {
    uint64_t h = 14695981039346656037ull;
    for (size_t i = 0; i < len; ++i) {
        h ^= static_cast<uint64_t>(data[i]);
        h *= 1099511628211ull;
    }
    return h;
}

// Common coalescing queue for event-driven autosave:
// - At most one pending request at a time (merges nearby events).
// - Never starts two overlapping saves (in_flight guard).
// - Supports a small frame settle delay (e.g. 1-2 frames after cutscene exit).
struct AutosaveQueue {
    Trigger pending = Trigger::None;
    uint32_t pending_mask = 0;
    uint32_t settle_until_flip = 0;
    uint64_t last_queued_ms = 0;
    bool in_flight = false;

    bool enqueue(Trigger t, uint32_t current_flip, uint32_t settle_flips, uint64_t now_ms) {
        if (t == Trigger::None)
            return false;
        const uint32_t bit = 1u << static_cast<uint32_t>(t);
        const bool newly_queued = (pending == Trigger::None);
        pending = t;
        pending_mask |= bit;
        last_queued_ms = now_ms;
        const uint32_t target_flip = current_flip + settle_flips;
        if (newly_queued || static_cast<int32_t>(target_flip - settle_until_flip) > 0)
            settle_until_flip = target_flip;
        return newly_queued;
    }

    Trigger try_take(uint32_t current_flip, bool video_active, bool overlay_open,
                     uint32_t* out_merged_mask = nullptr) {
        if (in_flight || pending == Trigger::None || video_active || overlay_open)
            return Trigger::None;
        if (static_cast<int32_t>(current_flip - settle_until_flip) < 0)
            return Trigger::None;
        const Trigger taken = pending;
        if (out_merged_mask)
            *out_merged_mask = pending_mask;
        pending = Trigger::None;
        pending_mask = 0;
        in_flight = true;
        return taken;
    }

    void finish() { in_flight = false; }

    void clear() {
        pending = Trigger::None;
        pending_mask = 0;
        settle_until_flip = 0;
        in_flight = false;
    }
};

struct FlowRing {
    static constexpr size_t kCapacity = 64;
    std::mutex mu;
    std::array<std::string, kCapacity> lines{};
    size_t head = 0;
    size_t count = 0;

    void push(const std::string& line) {
        std::lock_guard<std::mutex> lock(mu);
        lines[head] = line;
        head = (head + 1) % kCapacity;
        if (count < kCapacity)
            ++count;
    }

    std::string dump() {
        std::lock_guard<std::mutex> lock(mu);
        std::string out;
        const size_t start = (count < kCapacity) ? 0 : head;
        for (size_t i = 0; i < count; ++i) {
            out += lines[(start + i) % kCapacity];
            out += '\n';
        }
        return out;
    }
};

struct FlowState {
    FlowRing ring;
    AutosaveQueue queue;
    std::mutex state_mu;
    std::atomic<bool> prev_crash{false};
    std::wstring marker_path;
    std::wstring crash_log_path;

    // Cutscene tracking (deduplicated per task, no bounce on state=3 fade frames)
    uint32_t last_cutscene_task = 0;
    bool cutscene_exited = true;

    // Battle BP tracking (armed on 0x00118034, rewarded on post-battle results)
    bool in_battle = false;
    uint32_t battle_baseline_bp = 0;
    uint32_t last_observed_bp = 0;
    bool have_bp = false;

    // Deck hash tracking with settle debounce so edit+cancel never saves
    uint64_t last_saved_deck_hash = 0;
    uint64_t pending_deck_hash = 0;
    uint32_t pending_deck_since_flip = 0;
    bool have_deck_hash = false;

    // Active profile slot on disk
    std::wstring active_slot_path;
    std::string active_slot_dir;
    bool logged_unloaded_skip = false;
};

inline FlowState& state() {
    static FlowState s;
    return s;
}

inline uint64_t now_ms() {
#ifdef _WIN32
    return static_cast<uint64_t>(GetTickCount64());
#else
    return 0;
#endif
}

inline void log_event(const char* event_name, const char* details = nullptr) {
    char buf[512];
    const unsigned long long ts = static_cast<unsigned long long>(now_ms());
    if (details && details[0]) {
        std::snprintf(buf, sizeof(buf), "[flow] t=%llu event=%s %s", ts, event_name, details);
    } else {
        std::snprintf(buf, sizeof(buf), "[flow] t=%llu event=%s", ts, event_name);
    }
    state().ring.push(buf);
    static int flow_stderr = -1;
    if (flow_stderr < 0) {
        const char* fl = std::getenv("PS3_FLOW_LOG");
        const char* vb = std::getenv("PS3_VERBOSE");
        flow_stderr = ((fl && std::atoi(fl) != 0) || (vb && std::atoi(vb) != 0)) ? 1 : 0;
    }
    if (flow_stderr) {
        std::fprintf(stderr, "%s\n", buf);
        std::fflush(stderr);
    }
}

enum class FlowLang : uint8_t {
    En = 0,
    Es,
    Fr,
    De,
    It,
    Nl,
    Sv,
    PtBr,
};

inline const char* flow_lang_code(FlowLang lang) {
    switch (lang) {
    case FlowLang::Es:   return "es";
    case FlowLang::Fr:   return "fr";
    case FlowLang::De:   return "de";
    case FlowLang::It:   return "it";
    case FlowLang::Nl:   return "nl";
    case FlowLang::Sv:   return "sv";
    case FlowLang::PtBr: return "pt-br";
    default:             return "en";
    }
}

inline FlowLang resolve_flow_lang(const char* ps3_lang_env, uint16_t win_primary_lang = 0) {
    auto eq_ci = [](const char* a, const char* b) {
        if (!a || !b) return false;
        while (*a && *b) {
            char ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a - 'A' + 'a') : *a;
            char cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b - 'A' + 'a') : *b;
            if (ca != cb) return false;
            ++a;
            ++b;
        }
        return *a == '\0' && *b == '\0';
    };
    if (ps3_lang_env && ps3_lang_env[0]) {
        if (eq_ci(ps3_lang_env, "pt-br") || eq_ci(ps3_lang_env, "pt") || std::strcmp(ps3_lang_env, "17") == 0)
            return FlowLang::PtBr;
        if (eq_ci(ps3_lang_env, "es") || std::strcmp(ps3_lang_env, "3") == 0)
            return FlowLang::Es;
        if (eq_ci(ps3_lang_env, "fr") || std::strcmp(ps3_lang_env, "2") == 0)
            return FlowLang::Fr;
        if (eq_ci(ps3_lang_env, "de") || std::strcmp(ps3_lang_env, "4") == 0)
            return FlowLang::De;
        if (eq_ci(ps3_lang_env, "it") || std::strcmp(ps3_lang_env, "5") == 0)
            return FlowLang::It;
        if (eq_ci(ps3_lang_env, "nl") || std::strcmp(ps3_lang_env, "6") == 0)
            return FlowLang::Nl;
        if (eq_ci(ps3_lang_env, "sv") || std::strcmp(ps3_lang_env, "14") == 0)
            return FlowLang::Sv;
        if (eq_ci(ps3_lang_env, "en") || eq_ci(ps3_lang_env, "en-us") ||
            eq_ci(ps3_lang_env, "en-gb") || std::strcmp(ps3_lang_env, "1") == 0 ||
            std::strcmp(ps3_lang_env, "18") == 0)
            return FlowLang::En;
    }
#ifdef _WIN32
    switch (win_primary_lang) {
    case LANG_SPANISH:    return FlowLang::Es;
    case LANG_FRENCH:     return FlowLang::Fr;
    case LANG_GERMAN:     return FlowLang::De;
    case LANG_ITALIAN:    return FlowLang::It;
    case LANG_DUTCH:      return FlowLang::Nl;
    case LANG_SWEDISH:    return FlowLang::Sv;
    case LANG_PORTUGUESE: return FlowLang::PtBr;
    default:              return FlowLang::En;
    }
#else
    (void)win_primary_lang;
    return FlowLang::En;
#endif
}

inline FlowLang active_flow_lang() {
#ifdef _WIN32
    char env_buf[32]{};
    const DWORD n = GetEnvironmentVariableA("PS3_LANG", env_buf, sizeof(env_buf));
    const char* env = (n > 0 && n < sizeof(env_buf)) ? env_buf : nullptr;
    const uint16_t win_lang = static_cast<uint16_t>(PRIMARYLANGID(GetUserDefaultUILanguage()));
    return resolve_flow_lang(env, win_lang);
#else
    return resolve_flow_lang(std::getenv("PS3_LANG"), 0);
#endif
}

// Native CPopupOK 0xE47 crash-recovery text (<= 120 chars to fit orig_len in all PAL tables).
inline const char16_t* crash_recovery_popup_text(FlowLang lang) {
    switch (lang) {
    case FlowLang::Es:
        return u"Aviso: Se detect\u00F3 un cierre inesperado.\n"
               u"Tu partida fue restaurada con \u00E9xito\n"
               u"desde el \u00FAltimo autoguardado.";
    case FlowLang::Fr:
        return u"Attention : Arr\u00EAt inattendu d\u00E9tect\u00E9.\n"
               u"Votre sauvegarde a \u00E9t\u00E9 restaur\u00E9e\n"
               u"\u00E0 partir de la derni\u00E8re sauvegarde auto.";
    case FlowLang::De:
        return u"Warnung: Unerwarteter Absturz erkannt.\n"
               u"Dein Spielstand wurde erfolgreich\n"
               u"aus dem letzten Autosave geladen.";
    case FlowLang::It:
        return u"Attenzione: Chiusura imprevista rilevata.\n"
               u"I tuoi dati di salvataggio sono stati\n"
               u"ripristinati dall'ultimo autosave.";
    case FlowLang::Nl:
        return u"Waarschuwing: Onverwachte afsluiting.\n"
               u"Je opgeslagen gegevens zijn hersteld\n"
               u"vanuit de laatste autosave.";
    case FlowLang::Sv:
        return u"Varning: Ov\u00E4ntad avst\u00E4ngning uppt\u00E4ckt.\n"
               u"Din sparfil har \u00E5terst\u00E4llts\n"
               u"fr\u00E5n den senaste autosparningen.";
    case FlowLang::PtBr:
        return u"Aviso: Fechamento inesperado detectado.\n"
               u"Seus dados salvos foram restaurados\n"
               u"do \u00FAltimo salvamento autom\u00E1tico.";
    default:
        return u"Warning: Unexpected shutdown detected.\n"
               u"Your save data was successfully restored\n"
               u"from the latest autosave.";
    }
}

inline const wchar_t* crash_recovery_banner_text(FlowLang lang) {
    switch (lang) {
    case FlowLang::Es:
        return L"Cierre inesperado detectado \u2014 restaurando tu \u00FAltimo autoguardado.";
    case FlowLang::Fr:
        return L"Arr\u00EAt inattendu d\u00E9tect\u00E9 \u2014 restauration de votre derni\u00E8re sauvegarde.";
    case FlowLang::De:
        return L"Unerwarteter Absturz erkannt \u2014 letzter Spielstand wird geladen.";
    case FlowLang::It:
        return L"Chiusura imprevista rilevata \u2014 ripristino dell'ultimo salvataggio.";
    case FlowLang::Nl:
        return L"Onverwachte afsluiting \u2014 laatste autosave wordt hersteld.";
    case FlowLang::Sv:
        return L"Ov\u00E4ntad avst\u00E4ngning \u2014 \u00E5terst\u00E4ller din senaste autosparning.";
    case FlowLang::PtBr:
        return L"Fechamento inesperado detectado \u2014 restaurando seu \u00FAltimo salvamento.";
    default:
        return L"Unexpected shutdown detected \u2014 restoring your last autosave.";
    }
}

inline bool previous_session_crashed() {
    return state().prev_crash.load(std::memory_order_relaxed);
}

inline std::wstring default_flow_dir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
        return std::wstring(buf, n) + L"\\BakuganRecomp";
#endif
    return L".";
}

inline bool init_session_marker(const std::wstring& dir_override = {}) {
    auto& st = state();
    const std::filesystem::path dir = dir_override.empty()
                                          ? std::filesystem::path(default_flow_dir())
                                          : std::filesystem::path(dir_override);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    st.marker_path = (dir / L"session_active.marker").wstring();
    st.crash_log_path = (dir / L"last_crash_flow.log").wstring();

    const bool existed = std::filesystem::is_regular_file(st.marker_path, ec);
    st.prev_crash.store(existed, std::memory_order_relaxed);

    {
        std::ofstream out(st.marker_path, std::ios::binary | std::ios::trunc);
        if (out) {
#ifdef _WIN32
            out << "pid=" << GetCurrentProcessId() << " t=" << now_ms() << "\n";
#else
            out << "t=" << now_ms() << "\n";
#endif
        }
    }

    char det[128];
    std::snprintf(det, sizeof(det), "previous_crash=%d", existed ? 1 : 0);
    log_event("session_start", det);
    return existed;
}

inline void mark_clean_shutdown() {
    auto& st = state();
    std::error_code ec;
    if (!st.marker_path.empty())
        std::filesystem::remove(st.marker_path, ec);
    log_event("session_clean_shutdown");
}

#ifdef _WIN32
inline LPTOP_LEVEL_EXCEPTION_FILTER g_prev_exception_filter = nullptr;

inline LONG WINAPI flow_unhandled_exception_filter(EXCEPTION_POINTERS* ep) {
    char header[512]{};
    const DWORD code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
    const void* addr = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr;
#if defined(_M_X64) || defined(__x86_64__)
    const unsigned long long rip = ep && ep->ContextRecord ? ep->ContextRecord->Rip : 0;
    const unsigned long long rsp = ep && ep->ContextRecord ? ep->ContextRecord->Rsp : 0;
    std::snprintf(header, sizeof(header),
                  "[flow] CRASH code=0x%08lX addr=%p rip=0x%016llX rsp=0x%016llX",
                  static_cast<unsigned long>(code), addr, rip, rsp);
#else
    std::snprintf(header, sizeof(header), "[flow] CRASH code=0x%08lX addr=%p",
                  static_cast<unsigned long>(code), addr);
#endif
    std::fprintf(stderr, "%s\n", header);

    void* frames[32]{};
    const USHORT captured = CaptureStackBackTrace(0, 32, frames, nullptr);
    std::string trace = std::string(header) + "\n";
    for (USHORT i = 0; i < captured; ++i) {
        char fbuf[64];
        std::snprintf(fbuf, sizeof(fbuf), "  #%02u %p\n", static_cast<unsigned>(i), frames[i]);
        trace += fbuf;
        std::fprintf(stderr, "%s", fbuf);
    }
    const std::string recent = state().ring.dump();
    std::fprintf(stderr, "[flow] recent_events:\n%s", recent.c_str());
    std::fflush(stderr);

    if (!state().crash_log_path.empty()) {
        std::ofstream out(state().crash_log_path, std::ios::binary | std::ios::trunc);
        if (out) {
            out << trace << "[flow] recent_events:\n" << recent;
        }
    }
    if (g_prev_exception_filter)
        return g_prev_exception_filter(ep);
    return EXCEPTION_CONTINUE_SEARCH;
}

inline void install_crash_handler() {
    static std::atomic<bool> installed{false};
    if (!installed.exchange(true))
        g_prev_exception_filter = SetUnhandledExceptionFilter(flow_unhandled_exception_filter);
}
#else
inline void install_crash_handler() {}
#endif

inline bool atomic_replace_file(const std::filesystem::path& tmp,
                                const std::filesystem::path& dst) {
    std::error_code ec;
#ifdef _WIN32
    if (!MoveFileExW(tmp.c_str(), dst.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
#else
    std::filesystem::rename(tmp, dst, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
#endif
}

inline bool write_file_atomic(const std::filesystem::path& dst,
                              const std::filesystem::path& tmp,
                              const uint8_t* data,
                              size_t size,
                              const char** out_reason = nullptr) {
    std::error_code ec;
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (out_reason) *out_reason = "open_tmp_failed";
            return false;
        }
        out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
        out.flush();
        if (!out.good()) {
            out.close();
            std::filesystem::remove(tmp, ec);
            if (out_reason) *out_reason = "write_tmp_failed";
            return false;
        }
    }
    if (!atomic_replace_file(tmp, dst)) {
        if (out_reason) *out_reason = "atomic_replace_failed";
        return false;
    }
    return true;
}

inline bool file_has_valid_story_progress(const std::filesystem::path& p) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec) ||
        std::filesystem::file_size(p, ec) != kPlayerBinSize || ec)
        return false;
    std::vector<uint8_t> buf(kPlayerBinSize);
    std::ifstream in(p, std::ios::binary);
    if (!in || !in.read(reinterpret_cast<char*>(buf.data()),
                        static_cast<std::streamsize>(buf.size())))
        return false;
    static constexpr uint8_t kMagic[6] = {'B', 'K', 'N', 0x00, 0x00, 0x05};
    if (std::memcmp(buf.data(), kMagic, sizeof(kMagic)) != 0)
        return false;
    const uint32_t declared = (static_cast<uint32_t>(buf[8]) << 24) |
                              (static_cast<uint32_t>(buf[9]) << 16) |
                              (static_cast<uint32_t>(buf[10]) << 8) |
                              static_cast<uint32_t>(buf[11]);
    if (declared != kPlayerBinSize)
        return false;
    return bakugan::story_block_has_progress(buf.data() + kPlayerBinHeaderSize + kPlayerBinStoryBodyOffset);
}

// Atomic background write of PLAYER.BIN directly to the active profile slot:
// - Preserves the exact 16-byte BKN header, metadata header (body[0x00..0xB3]),
//   and character/trailer flags (body[0x2AA4..0x365F], including body[0x362E]).
// - Overlays the live Story block (save_ptr + 0x458, 0x29F0 bytes: roster, cards,
//   6 decks, and BP) at body + 0xB4..0x2AA4.
// - Creates PLAYER.BIN.bak of the last good profile before atomic replacement.
// - Zero scene transition, zero fade, zero popup, zero D3D12 hitch.
inline bool write_silent_player_bin(const std::wstring& slot_dir,
                                    const std::string& slot_name,
                                    const uint8_t* live_story_29f0,
                                    uint32_t bp,
                                    uint64_t deck_hash,
                                    Trigger trigger,
                                    uint32_t merged_mask) {
    const uint64_t t0 = now_ms();
    char det[320];
    std::snprintf(det, sizeof(det),
                  "trigger=%s mask=0x%X dir=%s bp=%u deck=0x%016llX",
                  trigger_name(trigger), merged_mask,
                  slot_name.empty() ? "(none)" : slot_name.c_str(),
                  bp, static_cast<unsigned long long>(deck_hash));
    log_event("autosave_start", det);

    if (slot_dir.empty() || !live_story_29f0) {
        log_event("autosave_fail", "reason=no_active_slot_or_story_block");
        return false;
    }

    // Snapshot the live Story block once so validation and write see the same bytes.
    std::array<uint8_t, kPlayerBinStoryBlockSize> snapshot{};
    std::memcpy(snapshot.data(), live_story_29f0, snapshot.size());

    bool any_nonzero = false;
    for (uint8_t b : snapshot) {
        if (b != 0u) {
            any_nonzero = true;
            break;
        }
    }
    if (!any_nonzero) {
        log_event("autosave_fail", "reason=live_story_block_zeroed");
        return false;
    }
    if (!bakugan::story_block_has_progress(snapshot.data())) {
        log_event("autosave_fail", "reason=live_story_block_unloaded_template");
        return false;
    }

    constexpr size_t kBpOff = bakugan::kPlayerBinStoryBpOffset;
    const uint32_t snapshot_bp =
        (static_cast<uint32_t>(snapshot[kBpOff + 0]) << 24) |
        (static_cast<uint32_t>(snapshot[kBpOff + 1]) << 16) |
        (static_cast<uint32_t>(snapshot[kBpOff + 2]) << 8) |
        static_cast<uint32_t>(snapshot[kBpOff + 3]);
    if (snapshot_bp != bp) {
        log_event("autosave_fail", "reason=snapshot_bp_mismatch");
        return false;
    }

    namespace fs = std::filesystem;
    const fs::path dir(slot_dir);
    const fs::path dst = dir / L"PLAYER.BIN";
    const fs::path bak = dir / L"PLAYER.BIN.bak";
    const fs::path bak_tmp = dir / L"PLAYER.BIN.bak.tmp";
    const fs::path tmp = dir / L"PLAYER.BIN.tmp";

    std::error_code ec;
    if (!fs::is_regular_file(dst, ec) || fs::file_size(dst, ec) != kPlayerBinSize || ec) {
        log_event("autosave_fail", "reason=missing_or_invalid_existing_player_bin");
        return false;
    }

    std::vector<uint8_t> existing(kPlayerBinSize);
    {
        std::ifstream in(dst, std::ios::binary);
        if (!in || !in.read(reinterpret_cast<char*>(existing.data()),
                            static_cast<std::streamsize>(existing.size()))) {
            log_event("autosave_fail", "reason=read_existing_failed");
            return false;
        }
    }

    static constexpr uint8_t kMagic[6] = {'B', 'K', 'N', 0x00, 0x00, 0x05};
    if (std::memcmp(existing.data(), kMagic, sizeof(kMagic)) != 0) {
        log_event("autosave_fail", "reason=existing_bad_magic");
        return false;
    }
    const uint32_t declared = (static_cast<uint32_t>(existing[8]) << 24) |
                              (static_cast<uint32_t>(existing[9]) << 16) |
                              (static_cast<uint32_t>(existing[10]) << 8) |
                              static_cast<uint32_t>(existing[11]);
    if (declared != kPlayerBinSize) {
        log_event("autosave_fail", "reason=existing_bad_declared_size");
        return false;
    }

    // Backup last good profile atomically before touching dst; never replace a
    // healthy .bak with a template that lacks Story progress.
    const bool existing_has_progress = bakugan::story_block_has_progress(
        existing.data() + kPlayerBinHeaderSize + kPlayerBinStoryBodyOffset);
    if (existing_has_progress || !file_has_valid_story_progress(bak)) {
        if (!write_file_atomic(bak, bak_tmp, existing.data(), existing.size())) {
            log_event("autosave_fail", "reason=backup_failed");
            return false;
        }
    }

    std::vector<uint8_t> out_buf = existing;
    std::memcpy(out_buf.data() + kPlayerBinHeaderSize + kPlayerBinStoryBodyOffset,
                snapshot.data(), snapshot.size());

    const char* write_err = nullptr;
    if (!write_file_atomic(dst, tmp, out_buf.data(), out_buf.size(), &write_err)) {
        char err_det[64];
        std::snprintf(err_det, sizeof(err_det), "reason=%s", write_err ? write_err : "write_failed");
        log_event("autosave_fail", err_det);
        return false;
    }

    const uint64_t dur_ms = now_ms() - t0;
    std::snprintf(det, sizeof(det),
                  "trigger=%s dir=%s bp=%u deck=0x%016llX ms=%llu",
                  trigger_name(trigger),
                  slot_name.empty() ? "(none)" : slot_name.c_str(),
                  bp, static_cast<unsigned long long>(deck_hash),
                  static_cast<unsigned long long>(dur_ms));
    log_event("autosave_ok", det);
    return true;
}

inline void discard_pending_for_transition(bool unbind_slot) {
    auto& st = state();
    std::lock_guard<std::mutex> lock(st.state_mu);
    if (unbind_slot) {
        st.active_slot_path.clear();
        st.active_slot_dir.clear();
    }
    st.in_battle = false;
    st.have_bp = false;
    st.have_deck_hash = false;
    st.pending_deck_hash = 0;
    st.last_cutscene_task = 0;
    st.cutscene_exited = true;
    st.logged_unloaded_skip = false;
    st.queue.clear();
}

inline void bind_active_slot(const std::wstring& slot_path, const char* dir_name, bool is_load) {
    auto& st = state();
    std::lock_guard<std::mutex> lock(st.state_mu);
    const bool slot_changed = !slot_path.empty() && slot_path != st.active_slot_path;
    if (!slot_path.empty())
        st.active_slot_path = slot_path;
    if (dir_name && dir_name[0])
        st.active_slot_dir = dir_name;
    if (is_load || slot_changed) {
        st.in_battle = false;
        st.have_bp = false;
        st.have_deck_hash = false;
        st.pending_deck_hash = 0;
        st.last_cutscene_task = 0;
        st.cutscene_exited = true;
        st.logged_unloaded_skip = false;
        st.queue.clear();
    }
}

inline void on_cutscene_begin(uint32_t task, uint32_t state_before, bool video_active,
                              uint32_t current_flip, uint32_t bp, uint64_t deck_hash,
                              const uint8_t* live_body_3660, bool overlay_open) {
    if (video_active || state_before >= 3u)
        return;
    const bool valid_story = bakugan::story_block_has_progress(live_body_3660);
    std::wstring slot_path;
    std::string slot_dir;
    bool should_save_now = false;
    uint32_t merged_mask = 0;
    {
        auto& st = state();
        std::lock_guard<std::mutex> lock(st.state_mu);
        if (st.last_cutscene_task == task)
            return;
        st.last_cutscene_task = task;
        st.cutscene_exited = false;
        if (!valid_story)
            return;
        st.queue.enqueue(Trigger::CutsceneEnter, current_flip, 0u, now_ms());
        char det[256];
        std::snprintf(det, sizeof(det),
                      "task=0x%08X state=%u video=0 bp=%u deck=0x%016llX queued=1",
                      task, state_before, bp, static_cast<unsigned long long>(deck_hash));
        log_event("cutscene_enter", det);
        if (!st.active_slot_path.empty()) {
            const Trigger taken = st.queue.try_take(current_flip, video_active, overlay_open, &merged_mask);
            if (taken != Trigger::None) {
                should_save_now = true;
                slot_path = st.active_slot_path;
                slot_dir = st.active_slot_dir;
            }
        }
    }
    if (should_save_now) {
        const bool ok = write_silent_player_bin(slot_path, slot_dir, live_body_3660, bp, deck_hash,
                                                Trigger::CutsceneEnter, merged_mask);
        auto& st = state();
        std::lock_guard<std::mutex> lock(st.state_mu);
        if (ok) {
            st.last_saved_deck_hash = deck_hash;
            st.have_deck_hash = true;
        }
        st.queue.finish();
    }
}

inline void on_cutscene_end(uint32_t task, uint32_t state_after, bool video_active,
                            uint32_t current_flip, uint32_t bp, uint64_t deck_hash) {
    if (video_active)
        return;
    auto& st = state();
    std::lock_guard<std::mutex> lock(st.state_mu);
    if (st.last_cutscene_task != task || st.cutscene_exited)
        return;
    st.cutscene_exited = true;
    // Wait 2 flips of settle after cutscene exit before silent save.
    st.queue.enqueue(Trigger::CutsceneExit, current_flip, 2u, now_ms());
    char det[256];
    std::snprintf(det, sizeof(det),
                  "task=0x%08X state=%u video=0 bp=%u deck=0x%016llX queued=1",
                  task, state_after, bp, static_cast<unsigned long long>(deck_hash));
    log_event("cutscene_exit", det);
}

inline void on_battle_tick(uint32_t battle_self, uint32_t battle_state,
                           uint32_t current_flip, uint32_t bp, uint64_t deck_hash) {
    auto& st = state();
    std::lock_guard<std::mutex> lock(st.state_mu);
    if (!st.in_battle) {
        st.in_battle = true;
        st.battle_baseline_bp = bp;
        st.last_observed_bp = bp;
        st.have_bp = true;
        char det[256];
        std::snprintf(det, sizeof(det),
                      "self=0x%08X state=0x%X bp=%u deck=0x%016llX",
                      battle_self, battle_state, bp,
                      static_cast<unsigned long long>(deck_hash));
        log_event("battle_enter", det);
        return;
    }
    if (bp > st.battle_baseline_bp) {
        const uint32_t prev = st.battle_baseline_bp;
        st.in_battle = false;
        st.last_observed_bp = bp;
        st.last_saved_deck_hash = deck_hash;
        st.have_deck_hash = true;
        st.queue.enqueue(Trigger::BattleWinBp, current_flip, 1u, now_ms());
        char det[256];
        std::snprintf(det, sizeof(det),
                      "self=0x%08X state=0x%X bp_before=%u bp_after=%u delta=%u deck=0x%016llX queued=1",
                      battle_self, battle_state, prev, bp, bp - prev,
                      static_cast<unsigned long long>(deck_hash));
        log_event("battle_win_bp", det);
    }
}

inline void on_shop_tx(const char* hook_name, uint32_t tx_type, uint32_t item_id,
                       uint32_t current_flip, uint32_t bp_before, uint32_t bp_after,
                       uint64_t deck_hash) {
    const int64_t delta = static_cast<int64_t>(bp_after) - static_cast<int64_t>(bp_before);
    char det[256];
    std::snprintf(det, sizeof(det),
                  "hook=%s tx_type=%u item=%u bp_before=%u bp_after=%u delta=%lld deck=0x%016llX",
                  hook_name, tx_type, item_id, bp_before, bp_after,
                  static_cast<long long>(delta),
                  static_cast<unsigned long long>(deck_hash));
    if (delta < 0) {
        auto& st = state();
        std::lock_guard<std::mutex> lock(st.state_mu);
        st.in_battle = false;
        st.last_observed_bp = bp_after;
        st.have_bp = true;
        st.last_saved_deck_hash = deck_hash;
        st.have_deck_hash = true;
        st.pending_deck_hash = 0;
        st.queue.enqueue(Trigger::ShopSpendBp, current_flip, 1u, now_ms());
        log_event("shop_spend_bp", det);
    } else {
        log_event("shop_tx_noop", det);
    }
}

// Periodic poll (called every ~15 flips from stubs.cpp):
// 1. Detects post-battle BP reward (awarded on the results screen after 0x00118034 exits).
// 2. Detects real deck changes with settle debounce (opening + reverting never saves).
// 3. Drains the common AutosaveQueue at a safe point (never while video/overlay/in_flight).
inline void on_live_poll(uint32_t current_flip, bool video_active, bool overlay_open,
                         uint32_t bp, uint64_t deck_hash, const uint8_t* live_body_3660) {
    // Snapshot once so validation and any subsequent write inspect identical bytes.
    std::array<uint8_t, kPlayerBinStoryBlockSize> snapshot{};
    bool valid_story = false;
    if (live_body_3660) {
        std::memcpy(snapshot.data(), live_body_3660, snapshot.size());
        valid_story = bakugan::story_block_has_progress(snapshot.data());
    }

    Trigger taken = Trigger::None;
    uint32_t merged_mask = 0;
    std::wstring slot_path;
    std::string slot_dir;

    {
        auto& st = state();
        std::lock_guard<std::mutex> lock(st.state_mu);

        if (!valid_story) {
            st.pending_deck_hash = 0;
            if (!st.active_slot_path.empty() && !st.logged_unloaded_skip) {
                st.logged_unloaded_skip = true;
                log_event("autosave_skip", "reason=live_story_unloaded");
            }
            return;
        }
        st.logged_unloaded_skip = false;

        // 1. Post-battle BP increase (once per battle, never on defeat/tie/rematch with 0 BP)
        if (st.in_battle && bp > st.battle_baseline_bp) {
            const uint32_t prev = st.battle_baseline_bp;
            st.in_battle = false;
            st.last_observed_bp = bp;
            st.have_bp = true;
            st.last_saved_deck_hash = deck_hash;
            st.have_deck_hash = true;
            st.pending_deck_hash = 0;
            st.queue.enqueue(Trigger::BattleWinBp, current_flip, 1u, now_ms());
            char det[256];
            std::snprintf(det, sizeof(det),
                          "post_battle bp_before=%u bp_after=%u delta=%u deck=0x%016llX queued=1",
                          prev, bp, bp - prev, static_cast<unsigned long long>(deck_hash));
            log_event("battle_win_bp", det);
        } else if (!st.have_bp) {
            st.have_bp = true;
            st.last_observed_bp = bp;
        } else {
            st.last_observed_bp = bp;
        }

        // 2. Deck edit detection with 60-flip settle debounce (revert/cancel won't save)
        if (!st.have_deck_hash) {
            st.have_deck_hash = true;
            st.last_saved_deck_hash = deck_hash;
            st.pending_deck_hash = 0;
        } else if (deck_hash == st.last_saved_deck_hash) {
            st.pending_deck_hash = 0;
        } else if (deck_hash != st.pending_deck_hash) {
            st.pending_deck_hash = deck_hash;
            st.pending_deck_since_flip = current_flip;
        } else if (current_flip - st.pending_deck_since_flip >= 60u) {
            const uint64_t prev = st.last_saved_deck_hash;
            st.last_saved_deck_hash = deck_hash;
            st.pending_deck_hash = 0;
            st.queue.enqueue(Trigger::DeckChanged, current_flip, 0u, now_ms());
            char det[256];
            std::snprintf(det, sizeof(det),
                          "deck_before=0x%016llX deck_after=0x%016llX bp=%u queued=1",
                          static_cast<unsigned long long>(prev),
                          static_cast<unsigned long long>(deck_hash), bp);
            log_event("deck_changed", det);
        }

        // 3. Drain coalesced autosave queue if ready
        if (!st.active_slot_path.empty()) {
            taken = st.queue.try_take(current_flip, video_active, overlay_open, &merged_mask);
            if (taken != Trigger::None) {
                slot_path = st.active_slot_path;
                slot_dir = st.active_slot_dir;
            }
        }
    }

    if (taken != Trigger::None) {
        write_silent_player_bin(slot_path, slot_dir, snapshot.data(), bp, deck_hash,
                                taken, merged_mask);
        auto& st = state();
        std::lock_guard<std::mutex> lock(st.state_mu);
        st.queue.finish();
    }
}

inline void on_savedata_event(const char* kind, bool is_save, const char* dir_name,
                              int result, uint32_t bp = 0, uint64_t deck_hash = 0) {
    char det[256];
    std::snprintf(det, sizeof(det),
                  "is_save=%d dir=%s result=%d bp=%u deck=0x%016llX",
                  is_save ? 1 : 0, (dir_name && dir_name[0]) ? dir_name : "(none)",
                  result, bp, static_cast<unsigned long long>(deck_hash));
    log_event(kind, det);
}

} // namespace bakugan::flow
