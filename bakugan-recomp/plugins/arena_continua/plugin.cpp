#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>

#include "arena_overlay.h"
#include "arena_runtime.h"
#include "plugin_abi.h"

namespace {

namespace fs = std::filesystem;

struct SessionArgs {
    uint8_t *vm_base = nullptr;
    size_t vm_size = 0;
    bool is_ntscu = false;
    uint32_t mask = 0;
    void (*log)(int level, const char *message) = nullptr;
};

uint32_t port_va_eu(uint32_t eu) { return eu; }

uint32_t port_va_us(uint32_t eu) {
    if (eu < 0x2B412Cu)
        return eu;
    if (eu < 0x2B47E0u)
        return eu;
    if (eu < 0x64C400u)
        return eu - 0x70u;
    if (eu < 0x67A3C0u)
        return eu - 0x80u;
    return eu;
}

void fallback_log(int level, const char *message) {
    if (!message)
        return;
    std::fprintf(stderr, "[arena][%d] %s\n", level, message);
    std::fflush(stderr);
}

std::string wide_to_utf8(const std::wstring &text) {
    if (text.empty())
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                      nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        out.data(), n, nullptr, nullptr);
    return out;
}

DWORD WINAPI runtime_worker(LPVOID parameter) {
    std::unique_ptr<SessionArgs> args(static_cast<SessionArgs *>(parameter));
    if (!args || !args->vm_base || args->vm_size == 0)
        return 0;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    arena31::runtime::RuntimeHost host{};
    host.vm_base = args->vm_base;
    host.vm_size = args->vm_size;
    host.port_va = args->is_ntscu ? &port_va_us : &port_va_eu;
    host.log = args->log ? args->log : &fallback_log;
    arena31::runtime::run_session(&host, args->mask);
    return 0;
}

} // namespace

extern "C" __declspec(dllexport) int bakugan_game_plugin_v1(
    const BakuganGameHostApi *host, const wchar_t *mod_dir) {
    if (!host || host->api_version != BAKUGAN_GAME_PLUGIN_API_VERSION ||
        host->struct_size < sizeof(BakuganGameHostApi)) {
        return -1;
    }

    auto log = host->log ? host->log : &fallback_log;
    // Write generated D00 overlay under writable data_root\mods\arena_continua
    // so bundled_mods\arena_continua works even from read-only install directories.
    fs::path work_dir;
    if (host->data_root && *host->data_root)
        work_dir = fs::path(host->data_root) / L"mods" / L"arena_continua";
    else if (mod_dir && *mod_dir)
        work_dir = fs::path(mod_dir);

    uint32_t mask = 0;
    if (!work_dir.empty() && host->vfs_root && *host->vfs_root) {
        std::string err;
        if (arena31::overlay::prepare(work_dir, host->vfs_root, fs::path{}, mask, err)) {
            const std::string overlay_utf8 = wide_to_utf8((work_dir / L"overlay").wstring());
            if (host->set_d00_overlay_dir && !overlay_utf8.empty())
                host->set_d00_overlay_dir(overlay_utf8.c_str());
            log(0, "Arena Enhancement: in-process overlay ready");
        } else {
            const std::string msg = "Arena Enhancement: overlay skipped (" + err + ")";
            log(1, msg.c_str());
        }
    }

    if (host->vm_base && host->vm_size > 0) {
        auto args = std::make_unique<SessionArgs>();
        args->vm_base = host->vm_base;
        args->vm_size = host->vm_size;
        args->is_ntscu = host->is_ntscu != 0;
        args->mask = mask;
        args->log = log;
        HANDLE thread = CreateThread(nullptr, 0, &runtime_worker, args.get(), 0, nullptr);
        if (!thread)
            return -2;
        args.release();
        CloseHandle(thread);
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(module);
    return TRUE;
}
