// Standalone ETW (.etl) + PDB CPU profile analyzer for BakuganRecomp.
// Reads SampledProfile + StackWalk + ImageLoad + Thread events from a WPR CPU trace
// and symbolizes BakuganRecomp.exe addresses against BakuganRecomp.pdb via dbghelp.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <evntrace.h>
#include <evntcons.h>
#include <dbghelp.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "dbghelp.lib")

namespace {

// Standard NT Kernel Logger provider GUIDs
static const GUID kPerfInfoGuid = {0xce1dbfb4, 0x137e, 0x4da6, {0x87, 0xb0, 0x3f, 0x59, 0xaa, 0x10, 0x2c, 0xbc}};
static const GUID kStackWalkGuid = {0xdef2fe46, 0x7bd6, 0x4b80, {0xbd, 0x94, 0xf5, 0x7f, 0xe2, 0x0d, 0x0c, 0xe3}};
static const GUID kImageLoadGuid = {0x2cb15d1d, 0x5fc1, 0x11d2, {0xab, 0xe1, 0x00, 0xa0, 0xc9, 0x11, 0xf5, 0x18}};
static const GUID kThreadGuid    = {0x3d6fa8d1, 0xfe05, 0x11d0, {0x9d, 0xda, 0x00, 0xc0, 0x4f, 0xd7, 0xba, 0x7c}};

struct ImageEntry {
    uint64_t base;
    uint64_t size;
    std::string name;
    bool is_target_exe;
};

struct AnalyzerState {
    uint32_t target_pid = 0;
    uint32_t main_ppu_tid = 0;
    uint32_t frame_clock_tid = 0;
    std::string exe_path_utf8;
    std::wstring exe_path_w;
    std::wstring pdb_dir_w;

    uint64_t target_exe_base = 0;
    uint64_t target_exe_size = 0;

    std::unordered_map<uint32_t, uint32_t> tid_to_pid;
    std::vector<ImageEntry> user_images;
    std::vector<ImageEntry> kernel_images;

    // Per-thread sample timestamp ring to match StackWalk to SampledProfile
    struct RecentTs {
        int64_t ts[16] = {};
        uint32_t pos = 0;
        void push(int64_t v) { ts[pos++ & 15u] = v; }
        bool contains(int64_t v) const {
            for (int i = 0; i < 16; ++i) if (ts[i] == v) return true;
            return false;
        }
    };
    std::unordered_map<uint32_t, RecentTs> recent_sample_ts;

    // tid -> (ip -> sample count)
    std::unordered_map<uint32_t, std::unordered_map<uint64_t, uint64_t>> self_ips;
    std::unordered_map<uint32_t, uint64_t> thread_samples;

    // tid -> list of matched SampledProfile stacks (vector of IPs)
    std::unordered_map<uint32_t, std::vector<std::vector<uint64_t>>> matched_stacks;

    uint64_t total_events = 0;
    uint64_t total_sampled_profile = 0;
    uint64_t matched_sampled_profile = 0;
    uint64_t matched_stack_count = 0;
    int64_t first_ts = 0;
    int64_t last_ts = 0;
    int64_t perf_freq = 10000000;
};

static AnalyzerState g_st;

static std::string wide_to_utf8(const wchar_t* s, size_t max_chars) {
    if (!s || max_chars == 0) return {};
    size_t len = wcsnlen(s, max_chars);
    if (len == 0) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, s, (int)len, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out((size_t)needed, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s, (int)len, &out[0], needed, nullptr, nullptr);
    return out;
}

static std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out((size_t)needed, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], needed);
    return out;
}

static std::string basename_of(const std::string& path) {
    size_t p = path.find_last_of("\\/");
    return (p == std::string::npos) ? path : path.substr(p + 1);
}

static bool iequals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        char ca = (a[i] >= 'A' && a[i] <= 'Z') ? (char)(a[i] + 32) : a[i];
        char cb = (b[i] >= 'A' && b[i] <= 'Z') ? (char)(b[i] + 32) : b[i];
        if (ca != cb) return false;
    }
    return true;
}

// Extract null-terminated UTF-16 filename from ImageLoad UserData safely.
static std::string extract_image_filename(const uint8_t* data, uint32_t len) {
    // On Win10/11 x64 Image_V2/V3, FileName is a UTF-16LE string starting after fixed fields
    // (offset 44..60 depending on version) and running to the end of UserData.
    if (len < 36) return {};
    // Scan backwards from the last null UTF-16 char to find the start of the path
    const wchar_t* wbuf = reinterpret_cast<const wchar_t*>(data);
    size_t wlen = len / 2;
    size_t end = wlen;
    while (end > 0 && wbuf[end - 1] == L'\0') --end;
    if (end == 0) return {};
    size_t start = end;
    while (start > 16) {
        wchar_t c = wbuf[start - 1];
        if (c == L'\0' || c < 0x20 || c > 0x7E) break;
        --start;
    }
    if (end <= start) return {};
    return wide_to_utf8(wbuf + start, end - start);
}

static void add_image(uint32_t pid, uint64_t base, uint64_t size, const std::string& full_path) {
    if (!base || !size) return;
    std::string bname = basename_of(full_path);
    if (bname.empty()) bname = "unknown";
    bool is_exe = iequals(bname, "BakuganRecomp.exe");

    if (is_exe && g_st.target_pid == 0 && pid != 0) {
        g_st.target_pid = pid;
    }
    if (is_exe && pid == g_st.target_pid) {
        g_st.target_exe_base = base;
        g_st.target_exe_size = size;
    }

    auto& vec = (base >= 0xFFFF000000000000ULL || pid == 0) ? g_st.kernel_images : g_st.user_images;
    if (base < 0xFFFF000000000000ULL && pid != g_st.target_pid && g_st.target_pid != 0) {
        return;
    }
    for (const auto& img : vec) {
        if (img.base == base && img.size == size) return;
    }
    vec.push_back(ImageEntry{base, size, bname, is_exe});
}

static void WINAPI on_event(PEVENT_RECORD ev) {
    g_st.total_events++;
    const GUID& g = ev->EventHeader.ProviderId;
    const uint8_t opcode = ev->EventHeader.EventDescriptor.Opcode;
    const uint8_t* data = static_cast<const uint8_t*>(ev->UserData);
    const uint32_t len = ev->UserDataLength;

    if (IsEqualGUID(g, kThreadGuid)) {
        // Thread Start (1), DCStart (3), DCEnd (4): ProcessId (u32 @ 0), TThreadId (u32 @ 4)
        if ((opcode == 1 || opcode == 3 || opcode == 4) && len >= 8) {
            uint32_t pid = 0, tid = 0;
            std::memcpy(&pid, data + 0, 4);
            std::memcpy(&tid, data + 4, 4);
            if (tid != 0 && pid != 0xFFFFFFFFu) {
                g_st.tid_to_pid[tid] = pid;
            }
        }
        return;
    }

    if (IsEqualGUID(g, kImageLoadGuid)) {
        // Image Load (10), DCStart (3), DCEnd (4): ImageBase (u64 @ 0), ImageSize (u64 @ 8), ProcessId (u32 @ 16)
        if ((opcode == 10 || opcode == 3 || opcode == 4) && len >= 20) {
            uint64_t base = 0, size = 0;
            uint32_t pid = 0;
            std::memcpy(&base, data + 0, 8);
            std::memcpy(&size, data + 8, 8);
            std::memcpy(&pid, data + 16, 4);
            std::string path = extract_image_filename(data, len);
            add_image(pid, base, size, path);
        }
        return;
    }

    if (IsEqualGUID(g, kPerfInfoGuid) && opcode == 46) {
        // SampledProfile (x64): InstructionPointer (u64 @ 0), ThreadId (u32 @ 8), Count (u32 @ 12)
        g_st.total_sampled_profile++;
        if (len < 12) return;
        uint64_t ip = 0;
        uint32_t tid = 0;
        std::memcpy(&ip, data + 0, 8);
        std::memcpy(&tid, data + 8, 4);

        uint32_t pid = ev->EventHeader.ProcessId;
        if (pid == 0xFFFFFFFFu || pid == 0) {
            auto it = g_st.tid_to_pid.find(tid);
            if (it != g_st.tid_to_pid.end()) pid = it->second;
        }
        if (g_st.target_pid == 0 || pid != g_st.target_pid) return;

        int64_t ts = ev->EventHeader.TimeStamp.QuadPart;
        if (g_st.first_ts == 0 || ts < g_st.first_ts) g_st.first_ts = ts;
        if (ts > g_st.last_ts) g_st.last_ts = ts;

        g_st.matched_sampled_profile++;
        g_st.thread_samples[tid]++;
        g_st.self_ips[tid][ip]++;
        g_st.recent_sample_ts[tid].push(ts);
        return;
    }

    if (IsEqualGUID(g, kStackWalkGuid) && opcode == 32) {
        // StackWalk (x64): EventTimeStamp (i64 @ 0), StackProcess (u32 @ 8), StackThread (u32 @ 12), Stack[] (u64 @ 16..)
        if (len < 24) return;
        int64_t ev_ts = 0;
        uint32_t pid = 0, tid = 0;
        std::memcpy(&ev_ts, data + 0, 8);
        std::memcpy(&pid, data + 8, 4);
        std::memcpy(&tid, data + 12, 4);

        if (g_st.target_pid == 0 || pid != g_st.target_pid) return;
        auto it = g_st.recent_sample_ts.find(tid);
        if (it == g_st.recent_sample_ts.end() || !it->second.contains(ev_ts)) return;

        size_t nframes = (len - 16) / 8;
        std::vector<uint64_t> frames;
        frames.reserve(nframes);
        for (size_t i = 0; i < nframes; ++i) {
            uint64_t addr = 0;
            std::memcpy(&addr, data + 16 + i * 8, 8);
            if (addr) frames.push_back(addr);
        }
        if (!frames.empty()) {
            g_st.matched_stacks[tid].push_back(std::move(frames));
            g_st.matched_stack_count++;
        }
        return;
    }
}

class SymbolResolver {
public:
    bool init(const std::wstring& exe_path, const std::wstring& pdb_dir, uint64_t exe_base, uint64_t exe_size) {
        exe_base_ = exe_base;
        exe_size_ = exe_size;
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS);
        if (!SymInitializeW(hproc_, pdb_dir.empty() ? nullptr : pdb_dir.c_str(), FALSE)) {
            return false;
        }
        initialized_ = true;
        if (exe_base_ && exe_size_) {
            DWORD64 loaded = SymLoadModuleExW(hproc_, nullptr, exe_path.c_str(), nullptr,
                                              exe_base_, (DWORD)exe_size_, nullptr, 0);
            exe_loaded_ = (loaded != 0);
        }
        return exe_loaded_;
    }

    ~SymbolResolver() {
        if (initialized_) SymCleanup(hproc_);
    }

    std::string resolve(uint64_t ip) {
        auto it = cache_.find(ip);
        if (it != cache_.end()) return it->second;

        std::string result;
        if (exe_loaded_ && ip >= exe_base_ && ip < exe_base_ + exe_size_) {
            alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 512];
            auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
            std::memset(sym, 0, sizeof(SYMBOL_INFO));
            sym->SizeOfStruct = sizeof(SYMBOL_INFO);
            sym->MaxNameLen = 511;
            DWORD64 disp = 0;
            if (SymFromAddr(hproc_, ip, &disp, sym)) {
                result = sym->Name;
            } else {
                char tmp[64];
                std::snprintf(tmp, sizeof(tmp), "BakuganRecomp.exe+0x%llX",
                              (unsigned long long)(ip - exe_base_));
                result = tmp;
            }
        } else {
            const auto& vec = (ip >= 0xFFFF000000000000ULL) ? g_st.kernel_images : g_st.user_images;
            for (const auto& img : vec) {
                if (ip >= img.base && ip < img.base + img.size) {
                    result = "[" + img.name + "]";
                    break;
                }
            }
            if (result.empty()) {
                result = (ip >= 0xFFFF000000000000ULL) ? "[kernel]" : "[unknown_module]";
            }
        }
        cache_[ip] = result;
        return result;
    }

private:
    HANDLE hproc_ = reinterpret_cast<HANDLE>(static_cast<uintptr_t>(0x12345));
    uint64_t exe_base_ = 0;
    uint64_t exe_size_ = 0;
    bool initialized_ = false;
    bool exe_loaded_ = false;
    std::unordered_map<uint64_t, std::string> cache_;
};

static std::string classify_symbol(const std::string& sym) {
    if (!sym.empty() && sym[0] == '[') return "Host/OS/Kernel";
    if (sym.rfind("func_", 0) == 0) return "PPU Lifted (func_*)";
    if (sym.rfind("cellSpurs", 0) == 0 || sym.rfind("spu_", 0) == 0 ||
        sym.rfind("spurs_", 0) == 0 || sym.find("Spurs") != std::string::npos)
        return "SPU/SPURS";
    if (sym.rfind("cell", 0) == 0 || sym.rfind("sce", 0) == 0) return "PS3 HLE (cell*/sce*)";
    if (sym.rfind("sys_", 0) == 0 || sym.rfind("lv2_", 0) == 0) return "Syscalls/Sync (sys_*/lv2_*)";
    if (sym.rfind("d3d12_", 0) == 0 || sym.rfind("vp_", 0) == 0 ||
        sym.rfind("rsx_", 0) == 0 || sym.rfind("gcm_", 0) == 0 || sym.rfind("nv3089_", 0) == 0)
        return "RSX/D3D12/GCM";
    if (sym.rfind("ppu_", 0) == 0 || sym.rfind("vm_", 0) == 0) return "PPU Runtime/VM";
    return "Other BakuganRecomp";
}

static void print_top_map(const char* title,
                          const std::unordered_map<std::string, uint64_t>& counts,
                          uint64_t denom,
                          double duration_s,
                          size_t top_n) {
    std::vector<std::pair<std::string, uint64_t>> items(counts.begin(), counts.end());
    std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) {
        return a.second > b.second;
    });
    std::printf("\n--- %s (denom=%llu samples) ---\n", title, (unsigned long long)denom);
    std::printf("%-8s %8s %9s  %s\n", "Samples", "%Thread", "EstMs/s", "Function / Module");
    size_t lim = std::min(top_n, items.size());
    for (size_t i = 0; i < lim; ++i) {
        double pct = denom ? (100.0 * (double)items[i].second / (double)denom) : 0.0;
        double ms_per_s = (duration_s > 0.0) ? ((double)items[i].second / duration_s) : 0.0;
        std::printf("%-8llu %7.2f%% %8.1f   %s\n",
                    (unsigned long long)items[i].second, pct, ms_per_s, items[i].first.c_str());
    }
}

} // namespace

int main(int argc, char** argv) {
    std::string etl_path;
    std::string exe_path;
    size_t top_n = 35;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--etl" && i + 1 < argc) etl_path = argv[++i];
        else if (arg == "--exe" && i + 1 < argc) exe_path = argv[++i];
        else if (arg == "--pid" && i + 1 < argc) g_st.target_pid = (uint32_t)std::strtoul(argv[++i], nullptr, 10);
        else if (arg == "--main-ppu" && i + 1 < argc) g_st.main_ppu_tid = (uint32_t)std::strtoul(argv[++i], nullptr, 10);
        else if (arg == "--frame-clock" && i + 1 < argc) g_st.frame_clock_tid = (uint32_t)std::strtoul(argv[++i], nullptr, 10);
        else if (arg == "--top" && i + 1 < argc) top_n = (size_t)std::strtoul(argv[++i], nullptr, 10);
    }

    if (etl_path.empty() || exe_path.empty()) {
        std::fprintf(stderr, "Usage: analyze_etw_ppu --etl <trace.etl> --exe <BakuganRecomp.exe> [--pid N] [--main-ppu TID] [--frame-clock TID] [--top N]\n");
        return 1;
    }

    g_st.exe_path_utf8 = exe_path;
    g_st.exe_path_w = utf8_to_wide(exe_path);
    size_t slash = exe_path.find_last_of("\\/");
    if (slash != std::string::npos) {
        g_st.pdb_dir_w = utf8_to_wide(exe_path.substr(0, slash));
    }

    std::wstring etl_w = utf8_to_wide(etl_path);
    EVENT_TRACE_LOGFILEW logfile{};
    logfile.LogFileName = const_cast<LPWSTR>(etl_w.c_str());
    logfile.ProcessTraceMode = PROCESS_TRACE_MODE_EVENT_RECORD;
    logfile.EventRecordCallback = on_event;

    TRACEHANDLE htrace = OpenTraceW(&logfile);
    if (htrace == INVALID_PROCESSTRACE_HANDLE) {
        std::fprintf(stderr, "OpenTraceW failed: err=%lu for %s\n", GetLastError(), etl_path.c_str());
        return 2;
    }

    if (logfile.LogfileHeader.PerfFreq.QuadPart > 0) {
        g_st.perf_freq = logfile.LogfileHeader.PerfFreq.QuadPart;
    }

    ULONG status = ProcessTrace(&htrace, 1, nullptr, nullptr);
    CloseTrace(htrace);
    if (status != ERROR_SUCCESS && status != ERROR_CANCELLED) {
        std::fprintf(stderr, "ProcessTrace failed: status=%lu\n", status);
        return 3;
    }

    double duration_s = 0.0;
    if (g_st.last_ts > g_st.first_ts && g_st.perf_freq > 0) {
        duration_s = (double)(g_st.last_ts - g_st.first_ts) / (double)g_st.perf_freq;
    }

    std::printf("=== ETW / WPR CPU PROFILE REPORT (BakuganRecomp) ===\n");
    std::printf("ETL: %s\n", etl_path.c_str());
    std::printf("Target PID: %u | BakuganRecomp.exe base=0x%llX size=0x%llX\n",
                g_st.target_pid, (unsigned long long)g_st.target_exe_base,
                (unsigned long long)g_st.target_exe_size);
    std::printf("Total ETW events: %llu | Total SampledProfile: %llu | Target PID samples: %llu | Matched StackWalks: %llu\n",
                (unsigned long long)g_st.total_events,
                (unsigned long long)g_st.total_sampled_profile,
                (unsigned long long)g_st.matched_sampled_profile,
                (unsigned long long)g_st.matched_stack_count);
    std::printf("Sampled window duration: %.2f s\n", duration_s);

    SymbolResolver resolver;
    bool pdb_ok = resolver.init(g_st.exe_path_w, g_st.pdb_dir_w, g_st.target_exe_base, g_st.target_exe_size);
    std::printf("PDB symbolization: %s\n", pdb_ok ? "OK" : "FAILED (showing offsets/modules)");

    // Sort threads by sample count
    std::vector<std::pair<uint32_t, uint64_t>> threads(g_st.thread_samples.begin(), g_st.thread_samples.end());
    std::sort(threads.begin(), threads.end(), [](const auto& a, const auto& b) {
        return a.second > b.second;
    });

    std::printf("\n--- THREAD CPU SUMMARY (Target PID=%u) ---\n", g_st.target_pid);
    std::printf("%-10s %-10s %8s  %s\n", "TID", "Samples", "%Process", "Role");
    for (const auto& kv : threads) {
        const char* role = "";
        if (kv.first == g_st.main_ppu_tid) role = "main_ppu";
        else if (kv.first == g_st.frame_clock_tid) role = "frame_clock";
        double pct = g_st.matched_sampled_profile
            ? (100.0 * (double)kv.second / (double)g_st.matched_sampled_profile) : 0.0;
        std::printf("%-10u %-10llu %7.2f%%  %s\n",
                    kv.first, (unsigned long long)kv.second, pct, role);
    }

    // If main_ppu_tid wasn't provided, pick the hottest thread that isn't frame_clock
    if (g_st.main_ppu_tid == 0) {
        for (const auto& kv : threads) {
            if (kv.first != g_st.frame_clock_tid) {
                g_st.main_ppu_tid = kv.first;
                break;
            }
        }
    }

    auto analyze_thread = [&](uint32_t tid, const char* label, size_t n_self, size_t n_incl, bool show_cats) {
        auto it = g_st.self_ips.find(tid);
        if (it == g_st.self_ips.end()) {
            std::printf("\n[WARN] No samples found for %s (TID=%u)\n", label, tid);
            return;
        }
        uint64_t t_total = g_st.thread_samples[tid];
        std::unordered_map<std::string, uint64_t> self_syms;
        std::unordered_map<std::string, uint64_t> cat_counts;
        for (const auto& ip_kv : it->second) {
            std::string sym = resolver.resolve(ip_kv.first);
            self_syms[sym] += ip_kv.second;
            if (show_cats) cat_counts[classify_symbol(sym)] += ip_kv.second;
        }

        if (show_cats) {
            std::string title = std::string(label) + " CATEGORY BREAKDOWN (self)";
            print_top_map(title.c_str(), cat_counts, t_total, duration_s, 16);
        }

        std::string self_title = std::string(label) + " TOP SELF (EXCLUSIVE) [TID=" + std::to_string(tid) + "]";
        print_top_map(self_title.c_str(), self_syms, t_total, duration_s, n_self);

        if (n_incl > 0) {
            auto sit = g_st.matched_stacks.find(tid);
            if (sit != g_st.matched_stacks.end() && !sit->second.empty()) {
                std::unordered_map<std::string, uint64_t> incl_syms;
                for (const auto& st : sit->second) {
                    std::unordered_set<std::string> seen;
                    for (uint64_t addr : st) {
                        std::string sym = resolver.resolve(addr);
                        if (seen.insert(sym).second) {
                            incl_syms[sym]++;
                        }
                    }
                }
                std::string incl_title = std::string(label) + " TOP INCLUSIVE (CALLSTACK) [TID=" + std::to_string(tid) + "]";
                print_top_map(incl_title.c_str(), incl_syms, (uint64_t)sit->second.size(), duration_s, n_incl);
            }
        }
    };

    if (g_st.main_ppu_tid) {
        analyze_thread(g_st.main_ppu_tid, "MAIN_PPU", top_n, top_n, true);
    }
    if (g_st.frame_clock_tid) {
        analyze_thread(g_st.frame_clock_tid, "FRAME_CLOCK", 25, 20, true);
    }

    // Also inspect top 2 hottest other threads (typically spu_exec / pack workers)
    int extra = 0;
    for (const auto& kv : threads) {
        if (kv.first == g_st.main_ppu_tid || kv.first == g_st.frame_clock_tid) continue;
        if (kv.second < 100 || extra >= 2) break;
        std::string lbl = "WORKER_THREAD_" + std::to_string(++extra);
        analyze_thread(kv.first, lbl.c_str(), 15, 0, false);
    }

    return 0;
}
