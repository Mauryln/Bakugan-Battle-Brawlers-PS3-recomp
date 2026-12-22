#include "lan_tls.h"
#include "online_firebase.h"
#include "online_mod.h"
#include <mutex>

namespace lobby {
bool desktop_mode() {
    const char *mode = getenv("BAKUGAN_LAN_DESKTOP");
    return mode && !strcmp(mode, "1");
}
namespace {
std::atomic<DWORD> moon_pid{};
std::atomic<HWND> shared_game{};
using namespace detail;

struct UiBridge {
    std::mutex mtx;
    UiSnapshot snap;
    uint64_t decision_id = 0;
    int decision = 0; // 0=none, 1=approve, -1=reject
    bool kick_j2 = false;

    void reset() {
        std::lock_guard<std::mutex> lk(mtx);
        snap = {};
        decision_id = 0;
        decision = 0;
        kick_j2 = false;
    }
    void update(auto &&fn) {
        std::lock_guard<std::mutex> lk(mtx);
        fn(snap);
    }
    int take_decision(uint64_t id) {
        std::lock_guard<std::mutex> lk(mtx);
        if (decision != 0 && decision_id == id) {
            int d = decision;
            decision = 0;
            decision_id = 0;
            return d;
        }
        return 0;
    }
    bool take_kick() {
        std::lock_guard<std::mutex> lk(mtx);
        if (!kick_j2) return false;
        kick_j2 = false;
        return true;
    }
} g_ui;

std::string short_room_code(const Digest &pin) {
    static constexpr char kAlpha[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    std::string out(6, 'A');
    for (size_t i = 0; i < 6; ++i) out[i] = kAlpha[pin[i] % (sizeof(kAlpha) - 1)];
    return out;
}

Address pick_host_address(const std::string &requested) {
    if (!requested.empty()) {
        Address ip{};
        if (inet_pton(AF_INET, requested.c_str(), ip.data()) == 1) return ip;
    }
    if (desktop_mode()) return LOOPBACK;
    // Winsock must be initialized before socket/gethostname/getaddrinfo on the caller thread.
    WSADATA wsa{};
    const bool wsa_ok = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    struct WsaCleanup {
        bool ok;
        ~WsaCleanup() { if (ok) WSACleanup(); }
    } guard{wsa_ok};
    if (wsa_ok) {
        // Prefer the OS default-route LAN interface over virtual/disconnected adapters.
        SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s != INVALID_SOCKET) {
            sockaddr_in dst{};
            dst.sin_family = AF_INET;
            dst.sin_port = htons(53);
            inet_pton(AF_INET, "8.8.8.8", &dst.sin_addr);
            if (connect(s, reinterpret_cast<sockaddr *>(&dst), sizeof dst) == 0) {
                sockaddr_in local{};
                int len = sizeof local;
                if (getsockname(s, reinterpret_cast<sockaddr *>(&local), &len) == 0) {
                    Address cand{};
                    memcpy(cand.data(), &local.sin_addr, 4);
                    if (private_address(cand)) {
                        closesocket(s);
                        return cand;
                    }
                }
            }
            closesocket(s);
        }
        char host_name[256]{};
        if (gethostname(host_name, sizeof(host_name)) == 0) {
            addrinfo hints{};
            hints.ai_family = AF_INET;
            addrinfo *res = nullptr;
            if (getaddrinfo(host_name, nullptr, &hints, &res) == 0) {
                for (addrinfo *p = res; p; p = p->ai_next) {
                    auto *sa = reinterpret_cast<sockaddr_in *>(p->ai_addr);
                    Address cand{};
                    memcpy(cand.data(), &sa->sin_addr, 4);
                    if (private_address(cand)) {
                        freeaddrinfo(res);
                        return cand;
                    }
                }
                freeaddrinfo(res);
            }
        }
    }
    return LOOPBACK;
}

fs::path binary_dir() {
    wchar_t path[32768];
    const auto n = GetModuleFileNameW(nullptr, path, 32768);
    require(n && n < 32768, "Directorio de ejecucion");
    return fs::path(path).parent_path();
}
fs::path upstream() {
    if (auto p = _wgetenv(L"BAKUGAN_FORK_ROOT"); p && *p) return fs::absolute(p);
    std::error_code ec;
    const auto mod = bakugan::online_mod::inspect_mod();
    if (mod.api_compatible && !mod.runtime_dir.empty() && fs::is_directory(mod.runtime_dir, ec)) {
        return fs::path(mod.runtime_dir);
    }
    const fs::path portable = binary_dir() / "lan-runtime";
    if (fs::is_directory(portable, ec)) return portable;
    return binary_dir().parent_path().parent_path().parent_path() / "bakugan-ipc-upstream";
}

fs::path input_dll_path() {
    std::error_code ec;
    const fs::path mod_dll = upstream() / "BakuganInput.dll";
    if (fs::is_regular_file(mod_dll, ec)) return mod_dll;
    return binary_dir() / "BakuganInput.dll";
}
fs::path executable(bool host) {
    return upstream() / (host ? L"Sunshine/cmake-build-bakugan/sunshine.exe"
                              : L"moonbuild/app/release/Moonlight.exe");
}
enum class LaunchMode { Session, Verify, ListApps };
const char *input_stage(const fs::path &root) {
    int code = 0;
    Handle file(CreateFileW((root / "input.status").c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
    DWORD bytes{};
    if (file.h == INVALID_HANDLE_VALUE || !ReadFile(file.h, &code, sizeof(code), &bytes, nullptr) ||
        bytes != sizeof(code)) return nullptr;
    switch (code) {
        case 1: return "Configuracion o ventana de J2 invalida";
        case 2: return "Fallo SDL3";
        case 3: return "No se detecto Switch Pro";
        case 4: return "Mando desconectado";
        case 5: return "Fallo el envio de InputProfile";
        case 10: return "Inicializando SDL3";
        case 11: return "Esperando Switch Pro. Activa el mando de J2";
        case 12: return "Mando de J2 abierto";
        case 13: return "Primer InputProfile enviado";
        default: return nullptr;
    }
}

// Persist only fixed stage labels and numeric exit codes. In particular, never
// copy Qt/Sunshine log lines, command lines, host addresses or pairing material.
struct SessionTrace {
    fs::path root;
    std::ofstream out;
    void open(const Cache &cache, bool host) {
        root = cache.root;
        out.open(root.parent_path() / (host ? "last-host.log" : "last-guest.log"));
        event(host ? "Sunshine launch" : "Moonlight launch");
    }
    void event(const char *stage) {
        if (out.is_open()) out << stage << std::endl;
    }
    void finish(bool supervised, HANDLE process) {
        if (!out.is_open()) return;
        if (!process) { event("launch failed"); return; }
        event(supervised ? "supervisor shutdown" : "child exited");
        DWORD code{};
        if (process && GetExitCodeProcess(process, &code))
            out << "exit=0x" << std::hex << code << std::endl;
        if (auto stage = input_stage(root)) event(stage);
        for (auto file : {"child.log", "sunshine.log"}) {
            std::ifstream log(root / file);
            for (std::string line; std::getline(log, line); ) {
                for (const char *label : {"Bakugan: launch", "Bakugan: resume", "CLIENT CONNECTED",
                        "Starting video stream", "Starting audio stream", "Starting input stream",
                        "RTSP handshake", "Failed to initialize video", "Failed to initialize audio",
                        "Rejecting client", "Failed to create", "Failed to connect",
                        "Failed to find application", "Host returned error", "Connection terminated",
                        "QQmlApplicationEngine failed", "is not installed", "plugin cannot be loaded",
                        "Missing private input backend", "Room certificate mismatch"}) {
                    if (line.find(label) != std::string::npos) {
                        event(label);
                        break;
                    }
                }
                if (out.tellp() > 8192) break;
            }
        }
    }
};
struct Child {
    SessionTrace trace;
    Handle process, job, stop;
    fs::path stop_file;
    bool alive() const { return process.h && WaitForSingleObject(process.h, 0) == WAIT_TIMEOUT; }
    ~Child() {
        const bool supervised = alive();
        if (supervised) {
            SetEvent(stop.h);
            if (!stop_file.empty()) { std::ofstream signal(stop_file); }
            WaitForSingleObject(process.h, 4000);
        }
        // A job only owns the process we created and its descendants.
        job.close();
        if (process.h) WaitForSingleObject(process.h, 1000);
        trace.finish(supervised, process.h);
    }
    void launch(const Cache &cache, Address ip, HWND window = nullptr,
                online::Server *server = nullptr, Lease lease = {}, LaunchMode mode = LaunchMode::Session,
                HWND embed_hwnd = nullptr) {
        bool host = server != nullptr;
        if (mode == LaunchMode::Session && ip == LOOPBACK) trace.open(cache, host);
        const auto exe = executable(host);
        const auto dll = input_dll_path();
        require(fs::is_regular_file(exe) && fs::is_regular_file(dll), "Falta el mod online o BakuganInput.dll");
        job.h = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        require(job.h && SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &limits,
                                                 sizeof(limits)), "Job de sala");
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        Handle reader, writer;
        require(CreatePipe(&reader.h, &writer.h, &sa, 0) &&
                SetHandleInformation(writer.h, HANDLE_FLAG_INHERIT, 0), "Pipe privada");
        stop.h = CreateEventW(&sa, TRUE, FALSE, nullptr);
        Handle log(CreateFileW((cache.root / "child.log").c_str(), GENERIC_WRITE,
            FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        require(stop.h && log.h != INVALID_HANDLE_VALUE, "Eventos privados");
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        startup.StartupInfo.wShowWindow = SW_HIDE;
        startup.StartupInfo.hStdInput = reader.h;
        startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = log.h;
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 2, 0, &bytes);
        std::vector<uint8_t> storage(bytes);
        startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        require(InitializeProcThreadAttributeList(startup.lpAttributeList, 2, 0, &bytes), "Lista de handles");
        struct FreeList {
            LPPROC_THREAD_ATTRIBUTE_LIST list;
            ~FreeList() { DeleteProcThreadAttributeList(list); }
        } cleanup{startup.lpAttributeList};
        HANDLE inherited[]{reader.h, log.h, stop.h};
        require(UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                    inherited, sizeof(inherited), nullptr, nullptr) &&
                UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                    &job.h, sizeof(HANDLE), nullptr, nullptr), "Aislamiento del proceso");
        // Build a private environment without mutating the game's process environment.
        std::vector<std::wstring> env;
        for (auto key : {L"SystemRoot", L"WINDIR", L"USERPROFILE", L"LOCALAPPDATA", L"APPDATA",
                         L"PROGRAMDATA", L"TEMP", L"TMP", L"SystemDrive", L"RECOMPLAUNCHER_DATA"}) {
            if (auto v = _wgetenv(key)) env.emplace_back(std::wstring(key) + L"=" + v);
        }
        auto dir = upstream();
        auto qt = dir / L"Qt/6.12.1/msvc2022_64";
        std::wstring path = L"PATH=";
        if (!host) {
            path += (dir / L"moonlight-qt/libs/windows/lib/x64").wstring() + L";" +
                    (dir / L"moonbuild/AntiHooking/release").wstring() + L";" + (qt / L"bin").wstring() + L";";
            env.emplace_back(L"QT_PLUGIN_PATH=" + (qt / L"plugins").wstring());
            env.emplace_back(L"QML_IMPORT_PATH=" + (qt / L"qml").wstring());
            stop_file = cache.root / "stop";
        }
        if (mode != LaunchMode::Session) {
            require(ip == LOOPBACK, "Verificacion exclusivamente local");
            if (mode == LaunchMode::Verify) env.emplace_back(L"BK_VERIFY=1");
            else require(!host, "La lista requiere Moonlight");
        } else if (ip == LOOPBACK) {
            require(desktop_mode() && window, "Falta el escritorio local");
            env.emplace_back(L"BK_DESKTOP=1");
            if (!host) {
                auto guest = _wgetenv(L"BAKUGAN_GUEST_DATA");
                require(guest && *guest, "Falta perfil J2");
                env.emplace_back(std::wstring(L"BAKUGAN_GUEST_DATA=") + guest);
            }
        }
        if (!host && embed_hwnd && mode == LaunchMode::Session) {
            env.emplace_back(L"BK_EMBED_HWND=" + std::to_wstring(uintptr_t(embed_hwnd)));
        }
        auto ip_text = format(ip);
        env.emplace_back(path + std::wstring(_wgetenv(L"SystemRoot")) + L"\\System32");
        env.emplace_back(L"BK_DLL=" + dll.wstring());
        env.emplace_back(L"BK_PRIVATE=" + cache.root.wstring());
        env.emplace_back(L"BK_HWND=" + std::to_wstring(uintptr_t(window)));
        env.emplace_back(L"BK_STOP=" + std::to_wstring(uintptr_t(stop.h)));
        env.emplace_back(L"BK_ADDRESS=" + std::wstring(ip_text.begin(), ip_text.end()));
        std::sort(env.begin(), env.end(), [](const auto &a, const auto &b) {
            return _wcsicmp(a.c_str(), b.c_str()) < 0;
        });
        std::wstring block;
        for (auto &v : env) { block += v; block += wchar_t(0); }
        std::wstring args = L"\"" + exe.wstring() + L"\" ";
        args += host ? L"\"" + (cache.root / "sunshine.conf").wstring() + L"\"" :
            L"stream " + std::wstring(ip_text.begin(), ip_text.end()) + L":" +
            std::to_wstring(STREAM) + L" Bakugan --audio-on-host";
        if (mode == LaunchMode::ListApps)
            args = L"\"" + exe.wstring() + L"\" list 127.0.0.1:" + std::to_wstring(STREAM) + L" --verbose";
        if (!host && (ip == LOOPBACK || embed_hwnd) && mode == LaunchMode::Session)
            args += L" --display-mode windowed --720 --no-mute-on-focus-loss --video-decoder auto --vsync";
        PROCESS_INFORMATION pi{};
        require(CreateProcessW(exe.c_str(), args.data(), nullptr, nullptr, TRUE,
            EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW, block.data(),
            cache.root.c_str(), &startup.StartupInfo, &pi), "No arranco el fork privado");
        process.h = pi.hProcess;
        static HANDLE s_child_job = []() -> HANDLE {
            HANDLE j = CreateJobObjectW(nullptr, nullptr);
            if (!j) return nullptr;
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
            info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            if (!SetInformationJobObject(j, JobObjectExtendedLimitInformation, &info, sizeof info)) {
                CloseHandle(j);
                return nullptr;
            }
            return j;
        }();
        if (s_child_job) AssignProcessToJobObject(s_child_job, pi.hProcess);
        trace.event("process created");
        Handle thread(pi.hThread);
        if (host) {
            online::Ticket ticket;
            require(server->start(lease.port, lease.port, lease.generation, pi.dwProcessId,
                                  ticket, true, lease.session) &&
                    online::write_ticket(uintptr_t(writer.h), ticket), "Ticket de Sunshine");
        }
    }
};
void configure_sunshine(const Cache &cache, Identity &identity, Channel &channel, Address ip) {
    cache.write("host.crt", pem(identity.cert.get()));
    cache.write("host.key", pem(nullptr, identity.key.get()));
    cache.write("apps.json", R"({"env":{},"apps":[{"name":"Bakugan"}]})");
    std::string cert;
    for (char c : pem(channel.cert)) {
        if (c == '\n') cert += "\\n";
        else cert += c;
    }
    cache.write("state.json", "{\"root\":{\"uniqueid\":\"" + id() +
        "\",\"named_devices\":[{\"name\":\"Bakugan\",\"enabled\":true,\"uuid\":\"" + id() +
        "\",\"cert\":\"" + cert + "\"}]}}");
    cache.write("sunshine.conf",
        "system_tray = disabled\nupnp = disabled\norigin_web_ui_allowed = pc\n"
        "notify_pre_releases = disabled\nmin_log_level = error\n"
        "lan_encryption_mode = 2\nwan_encryption_mode = 2\n"
        "keyboard = disabled\nmouse = disabled\ncontroller = disabled\n"
        "pkey = host.key\ncert = host.crt\nfile_state = state.json\nfile_apps = apps.json\n"
        "capture = wgc\naddress_family = ipv4\nbind_address = " + format(ip) +
        "\nport = " + std::to_string(STREAM) + "\n");
}
HWND game_window() {
    HWND result{};
    EnumWindows([](HWND w, LPARAM context) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        wchar_t name[100]{};
        if (pid == GetCurrentProcessId() && IsWindowVisible(w) && GetClassNameW(w, name, 100) &&
            !wcscmp(name, L"ps3recomp_d3d12")) {
            *reinterpret_cast<HWND *>(context) = w;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&result));
    return result;
}
bool available(Address ip, uint16_t port, bool udp = false) {
    Socket check(socket(AF_INET, udp ? SOCK_DGRAM : SOCK_STREAM, udp ? IPPROTO_UDP : IPPROTO_TCP));
    BOOL yes = TRUE;
    setsockopt(check.s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<char *>(&yes), sizeof(yes));
    auto dest = address(ip, port);
    return bind(check.s, reinterpret_cast<sockaddr *>(&dest), sizeof(dest)) == 0;
}
bool host_stream(Console *console, Host &room, Channel &channel, Address ip, Lease lease,
                 Digest &resume_key,
                 online::Server &server, const fs::path &data, Identity &identity, std::stop_token stop) {
    auto log_msg = [&](const std::string &msg) {
        if (console) console->print(msg);
        g_ui.update([&](UiSnapshot &s) { s.status = msg; });
    };
    Cache cache(data);
    configure_sunshine(cache, identity, channel, ip);
    HWND game = game_window();
    require(game != nullptr, "No hay una ventana de juego visible");
    for (int offset : {-5, 0, 21, 9, 10, 11})
        require(available(ip, STREAM + offset, offset >= 9 && offset <= 11), "Puerto de streaming ocupado");
    Child child;
    // Keep the verified client process object alive until focus is revoked.
    Handle local_client;
    struct Revoke {
        online::Server &server;
        ~Revoke() {
            authorized = false;
            moon_pid = 0;
            shared_game = nullptr;
            server.stop();
        }
    } revoke{server};
    // Also revoke a partially issued pipe ticket if launching the child throws.
    child.launch(cache, ip, game, &server, lease);
    fprintf(stderr, "[LAN] Sunshine started, waiting for encoder and HTTPS\n");
    log_msg("J2 aprobado. Iniciando Sunshine privado...");
    bool ready = false, active = false;
    const auto deadline = GetTickCount64() + 55000;
    while (!stop.stop_requested() && child.alive() && game_window() == game) {
        if (!active && GetTickCount64() >= deadline) {
            child.trace.event("stream startup timeout");
            throw std::runtime_error("Timeout de streaming");
        }
        if (!ready) {
            Socket probe;
            if (dial(probe, ip, STREAM, 100)) {
                ready = true;
                child.trace.event("encoder ready");
                fprintf(stderr, "[LAN] Sunshine ready, requesting Moonlight stream\n");
                channel.status('S');
                if (ip == LOOPBACK) {
                    channel.send(&game, sizeof(game));
                    DWORD pid{};
                    channel.receive(&pid, sizeof(pid));
                    local_client.h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
                    wchar_t path[32768];
                    DWORD size = 32768;
                    require(local_client.h && QueryFullProcessImageNameW(local_client.h, 0, path, &size) &&
                            fs::equivalent(path, executable(false)), "Cliente de escritorio desconocido");
                    shared_game = game;
                    moon_pid = pid;
                    child.trace.event("Moonlight PID verified");
                }
            }
        }
        if (ready && !active && server.connected()) {
            const auto sample = server.snapshot();
            require(sample.ready && sample.route.session == lease.session &&
                    sample.route.generation == lease.generation && room.activate(lease, now()),
                    "Sesion caducada");
            authorized = active = true;
            child.trace.event("J2 active");
            fprintf(stderr, "[LAN] Authenticated J2 InputProfile active\n");
            require(RAND_bytes(resume_key.data(), int(resume_key.size())) == 1, "Credencial temporal");
            channel.status('J');
            channel.send(resume_key.data(), int(resume_key.size()));
            g_ui.update([&](UiSnapshot &s) {
                s.seats[1].occupied = true;
                s.seats[1].active = true;
                s.status = "J2 conectado";
            });
            if (console) {
                console->print("J2 activo. S seleccion, P partida, R revancha, X expulsar y cerrar.");
                if (ip == LOOPBACK) console->print("T prueba la reconexion de J2.");
            }
        }
        if (local_client.h && WaitForSingleObject(local_client.h, 0) != WAIT_TIMEOUT) {
            DWORD code{};
            GetExitCodeProcess(local_client.h, &code);
            fprintf(stderr, "[LAN] Moonlight exit=0x%08lX active=%d\n", code, int(active));
            child.trace.event("Moonlight exited");
            log_msg("Moonlight termino (" + std::to_string(code) + ").");
            break;
        }
        if (active && !server.connected()) {
            child.trace.event("input disconnected");
            break;
        }
        const char key = console ? console->key() : 0;
        if (key == 'X' || g_ui.take_kick()) {
            child.trace.event("host requested close");
            room.kick(lease);
            authorized = false;
            g_ui.update([](UiSnapshot &s) { s.seats[1] = {}; s.status = "J2 expulsado"; });
            channel.status('X');
            return false;
        }
        if (active && ip == LOOPBACK && key == 'T') break;
        if (active && (key == 'S' || key == 'R')) room.transition(HostState::Seleccion);
        if (active && key == 'P') room.transition(HostState::Partida);
        channel.status('.');
        const char heartbeat = channel.status();
        if (heartbeat != '.') {
            if (heartbeat == 'M') {
                child.trace.event("Moonlight exited");
                log_msg("Moonlight termino.");
            } else child.trace.event("guest requested close");
            room.kick(lease);
            g_ui.update([](UiSnapshot &s) { s.seats[1] = {}; s.status = "J2 desconectado"; });
            return false;
        }
        Sleep(180);
    }
    authorized = false;
    g_ui.update([](UiSnapshot &s) { s.seats[1].active = false; });
    if (!child.alive()) {
        DWORD code{};
        GetExitCodeProcess(child.process.h, &code);
        fprintf(stderr, "[LAN] Sunshine exit=0x%08lX ready=%d active=%d\n", code, int(ready), int(active));
        if (code == 20) log_msg("Sunshine: fallo la carga de shaders DirectX.");
        else if (code == 21) log_msg("Sunshine: no se pudo iniciar el encoder de video.");
        else log_msg("Sunshine finalizo (" + std::to_string(code) + ").");
    }
    const bool retry = active && !stop.stop_requested() && game_window() == game;
    channel.status(retry ? 'R' : 'X');
    return retry;
}

using Hello = std::array<uint8_t, 57>;
void serve(std::stop_token stop, online::Server &server, const fs::path &data, Address ip, bool use_console = true) {
    std::optional<Console> console_storage;
    if (use_console) console_storage.emplace();
    Console *console = console_storage ? &*console_storage : nullptr;
    auto log_msg = [&](const std::string &msg) {
        if (console) console->print(msg);
        g_ui.update([&](UiSnapshot &s) { s.status = msg; });
    };
    Host room;
    try {
        Network net;
        Identity identity;
        require(room.transition(HostState::Iniciando) && (ip == LOOPBACK || private_address(ip)),
                "Elige una IPv4 LAN privada");
        g_ui.update([&](UiSnapshot &s) {
            s.mode = UiMode::Host;
            s.host_state = HostState::Iniciando;
            if (s.room_code.empty()) s.room_code = bakugan::online_net::generate_room_id();
            s.host_fingerprint = hex(identity.pin).substr(0, 16);
            s.seats[0] = {true, true, "J1 (Anfitrion)", s.host_fingerprint};
            s.status = "Iniciando sala...";
        });
        require(fs::is_regular_file(executable(true)), "Falta Sunshine privado");
        while (!game_window() && !stop.stop_requested()) Sleep(100);
        if (stop.stop_requested()) return;
        room.transition(HostState::Esperando);
        g_ui.update([](UiSnapshot &s) {
            s.host_state = HostState::Esperando;
            s.status = "Esperando jugadores";
        });
        Invitation endpoint;
        endpoint.desktop = (ip == LOOPBACK && desktop_mode());
        endpoint.count = 0;
        if (!endpoint.desktop) {
            const std::string pub_str = bakugan::online_net::discover_public_ipv4();
            Address pub_ip{};
            if (!pub_str.empty() && inet_pton(AF_INET, pub_str.c_str(), pub_ip.data()) == 1 &&
                routable_address(pub_ip) && pub_ip != ip) {
                endpoint.addresses[endpoint.count++] = pub_ip;
            }
        }
        endpoint.addresses[endpoint.count++] = ip;
        endpoint.port = ADMISSION;
        endpoint.host = identity.pin;
        Digest resume_key{}, resume_peer{};
        uint64_t reserve_until = 0;
        for (;;) {
            if (stop.stop_requested() || (reserve_until && reserve_until <= now())) break;
            Socket listener;
            auto local = address(ip, ADMISSION);
            BOOL yes = TRUE;
            require(!setsockopt(listener.s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<char *>(&yes), sizeof(yes))
                    && !bind(listener.s, reinterpret_cast<sockaddr *>(&local), sizeof(local))
                    && !listen(listener.s, 3), "TCP 49040 no disponible");
            const bool retry = reserve_until != 0;
            auto invitation = room.invite(endpoint, now());
            require(invitation.has_value(), "No hay plazas");
            const std::string encoded = invitation->encode();
            g_ui.update([&](UiSnapshot &s) {
                s.invite_clipboard = encoded;
                s.pending = {};
                if (!retry) s.status = "Sala lista. Copia la invitacion para J2.";
                else s.status = "Esperando reconexion de J2 (30 s)...";
            });
            if (console) {
                if (!retry) {
                    console->print("Copia solo la linea BKL1. Caduca en 5 min. X cierra la sala.");
                    console->print(encoded);
                } else {
                    console->print("J2 reservado durante 30 s. Esperando el mismo certificado.");
                }
            }
            bool consumed = false;
            unsigned failures = 0;
            while (!consumed && !stop.stop_requested() && now() < invitation->expires &&
                   (!retry || now() < reserve_until) && failures < ATTEMPTS) {
                if (console && console->key() == 'X') return;
                if (!listener.wait(false, 120)) continue;
                sockaddr_in from{};
                int size = sizeof(from);
                Socket peer(accept(listener.s, reinterpret_cast<sockaddr *>(&from), &size));
                Address source{};
                memcpy(source.data(), &from.sin_addr, 4);
                if (endpoint.desktop ? source != LOOPBACK : (source != LOOPBACK && !routable_address(source))) {
                    ++failures;
                    continue;
                }
                try {
                    Channel channel(identity, peer);
                    Hello hello{};
                    channel.receive(hello.data(), int(hello.size()));
                    Digest secret;
                    memcpy(secret.data(), hello.data(), secret.size());
                    require(hello[32] <= 24, "Etiqueta invalida");
                    // A resume ticket is single-use and bound to the prior TLS identity.
                    if (retry) {
                        require(resume_peer == channel.peer &&
                                CRYPTO_memcmp(secret.data(), resume_key.data(), secret.size()) == 0,
                                "Credencial de reconexion incorrecta");
                        secret = invitation->secret;
                    }
                    auto request = room.request(secret, channel.peer,
                        std::string_view(reinterpret_cast<char *>(hello.data()+33), hello[32]), now());
                    SecureZeroMemory(hello.data(), hello.size());
                    SecureZeroMemory(secret.data(), secret.size());
                    require(request.has_value(), "Invitacion rechazada");
                    consumed = true;
                    const std::string fp = hex(channel.peer).substr(0, 16);
                    g_ui.update([&](UiSnapshot &s) {
                        s.pending = {true, request->id, request->label, fp};
                        s.status = "Solicitud de " + request->label;
                    });
                    if (console) {
                        FlushConsoleInputBuffer(console->in.h);
                        console->print("Solicitud de " + request->label + " [" + format(source) +
                                      "] huella " + fp +
                                      ". Compara la huella. A aprueba, N rechaza, X cierra.");
                    }
                    char key = 0;
                    while (!stop.stop_requested() && now() < request->expires) {
                        if (console) key = console->key();
                        const int ui_dec = g_ui.take_decision(request->id);
                        if (ui_dec > 0) key = 'A';
                        else if (ui_dec < 0) key = 'N';
                        if (key == 'A' || key == 'N' || key == 'X') break;
                        channel.status('?');
                        if (channel.status() != '.') break;
                        Sleep(120);
                    }
                    g_ui.update([](UiSnapshot &s) { s.pending = {}; });
                    auto lease = room.decide(request->id, key == 'A', now());
                    if (!lease) {
                        channel.status('N');
                        log_msg("Solicitud rechazada.");
                        if (key == 'X' || retry) return;
                        continue;
                    }
                    require(lease->port == 1 && lease->peer == channel.peer, "Identidad incorrecta");
                    closesocket(listener.s);
                    listener.s = INVALID_SOCKET;
                    channel.status('A');
                    g_ui.update([&](UiSnapshot &s) {
                        s.seats[1] = {true, false, request->label, fp};
                        s.status = "Aprobado. Iniciando streaming para " + request->label + "...";
                    });
                    bool reconnect = false;
                    try {
                        reconnect = host_stream(console, room, channel, ip, *lease,
                                                resume_key, server, data, identity, stop);
                    } catch (const std::exception &e) {
                        if (!room.allowed(*lease)) throw;
                        log_msg(e.what());
                        reconnect = true;
                    }
                    if (reconnect && room.disconnect(*lease, now())) {
                        resume_peer = channel.peer;
                        reserve_until = now() + RESERVE;
                        continue;
                    }
                    room.close();
                    log_msg("Sala cerrada.");
                    return;
                } catch (const std::exception &e) {
                    log_msg(e.what());
                    if (listener.s == INVALID_SOCKET) throw;
                    if (consumed) return;
                    ++failures;
                }
            }
            if (retry && failures >= ATTEMPTS) break;
        }
    } catch (const std::exception &e) {
        log_msg(std::string("Sala cerrada: ") + e.what());
    }
    room.close();
}
int join(Console &console, const fs::path &data) {
    Network net;
    require(fs::is_regular_file(executable(false)), "Falta Moonlight privado");
    console.print("Pega la invitacion BKL1 y pulsa Enter (entrada privada).");
    auto invite = Invitation::parse(console.line(true), now(), desktop_mode());
    require(invite.has_value(), "Invitacion no valida o caducada");
    console.print("Etiqueta (1 a 24 caracteres ASCII):");
    auto label = console.line();
    require(valid_label(label), "Etiqueta invalida");
    Identity identity;
    console.print("Confirma con J1 esta huella: " + hex(identity.pin).substr(0,16));
    Guest guest;
    uint64_t retry_until = 0;
    for (;;) {
        try {
            for (int i = 0; i < invite->count; ++i) {
                auto ip = invite->addresses[i];
                Socket socket;
                if (!dial(socket, ip, invite->port, 3000)) continue;
                Channel channel(identity, socket, &invite->host);
                guest.transition(GuestState::Solicitando);
                Hello hello{};
                memcpy(hello.data(), invite->secret.data(), 32);
                hello[32] = uint8_t(label.size());
                memcpy(hello.data()+33, label.data(), label.size());
                channel.send(hello.data(), int(hello.size()));
                SecureZeroMemory(hello.data(), hello.size());
                Cache cache(data);
                Child moon;
                bool running = false, audio_reported = false;
                bool unexpected_exit = false;
                const char *last_stage = nullptr;
                for (;;) {
                    char signal = channel.status();
                    if (signal == 'N') throw std::runtime_error("Solicitud rechazada o vencida");
                    if (signal == 'X' && !(running && !moon.alive())) {
                        moon.trace.event("host requested close");
                        break;
                    }
                    if (signal == 'R') throw std::runtime_error("Sesion interrumpida");
                    if (signal == 'A') {
                        require(guest.transition(GuestState::Aprobado), "Estado de aprobacion");
                        console.print("Aprobado por J1. Esperando Sunshine...");
                    } else if (signal == 'S') {
                        require(!running && guest.state() == GuestState::Aprobado, "Estado de conexion");
                        cache.write("client.crt", pem(identity.cert.get()));
                        cache.write("client.key", pem(nullptr, identity.key.get()));
                        cache.write("host.crt", pem(channel.cert));
                        cache.write("portable.dat", "");
                        HWND game{};
                        if (invite->desktop) {
                            channel.receive(&game, sizeof(game));
                            wchar_t cls[64]{};
                            require(IsWindowVisible(game) && GetClassNameW(game, cls, 64) &&
                                    !wcscmp(cls, L"ps3recomp_d3d12"), "Ventana del host no disponible");
                        }
                        moon.launch(cache, ip, game);
                        if (invite->desktop) {
                            const DWORD pid = GetProcessId(moon.process.h);
                            channel.send(&pid, sizeof(pid));
                        }
                        running = true;
                    } else if (signal == 'J') {
                        channel.receive(invite->secret.data(), int(invite->secret.size()));
                        require(running && guest.transition(GuestState::Streaming), "Estado de streaming");
                        moon.trace.event("J2 active");
                        console.print("J2 conectado.");
                    } else if (signal == '?' || signal == '.' || signal == 'X') {
                        if (running && invite->desktop && (!last_stage || !moon.alive() ||
                            guest.state() != GuestState::Streaming)) {
                            const auto stage = input_stage(cache.root);
                            if (stage && (!last_stage || strcmp(stage, last_stage))) {
                                last_stage = stage;
                                console.print(stage);
                                moon.trace.event(stage);
                            }
                        }
                        if (invite->desktop && running && !audio_reported &&
                            fs::exists(cache.root / "audio.ready")) {
                            audio_reported = true;
                            moon.trace.event("Opus decoded");
                            console.print("Audio J2: Opus decodificado con senal. Reproduccion duplicada silenciada.");
                        }
                        if (running && !moon.alive()) {
                            DWORD code{};
                            GetExitCodeProcess(moon.process.h, &code);
                            console.print("Moonlight finalizo (" + std::to_string(code) + ").");
                            unexpected_exit = true;
                            if (signal != 'X') channel.status('M');
                            break;
                        }
                        if (console.key() == 'X') {
                            channel.status('X');
                            break;
                        }
                        channel.status('.');
                    } else throw std::runtime_error("Estado desconocido");
                }
                const bool success = !unexpected_exit && guest.state() == GuestState::Streaming;
                guest.transition(GuestState::Cerrado);
                console.print(success ? "Sala cerrada." : "No se completo el streaming.");
                return success ? 0 : 2;
            }
        } catch (const std::exception &) {
            if (!guest.transition(GuestState::Reconectando)) throw;
            console.print("Enlace interrumpido. Solicitando de nuevo J2...");
            retry_until = now() + RESERVE;
        }
        if (!retry_until || now() >= retry_until || console.key() == 'X') break;
        Sleep(500);
    }
    throw std::runtime_error("Host LAN no accesible");
}
} // namespace
bool test_lan_transport(bool forks) {
    try {
        Network network;
        Identity host, guest;
        Socket socket;
        auto addr = address({127,0,0,1}, 0);
        int length = sizeof(addr);
        if (bind(socket.s, reinterpret_cast<sockaddr *>(&addr), length) || listen(socket.s, 1) ||
            getsockname(socket.s, reinterpret_cast<sockaddr *>(&addr), &length)) return false;
        Host room;
        Invitation endpoint;
        endpoint.desktop = true;
        endpoint.host = host.pin;
        endpoint.count = 1;
        endpoint.addresses[0] = LOOPBACK;
        endpoint.port = ADMISSION;
        if (!room.transition(HostState::Iniciando) || !room.transition(HostState::Esperando)) return false;
        auto invite = room.invite(endpoint, now());
        if (!invite) return false;
        auto parsed = Invitation::parse(invite->encode(), now(), true);
        if (!parsed) return false;
        std::optional<Lease> lease;
        bool ok = false;
        Cache temp(fs::temp_directory_path());
        Cache client_data(fs::temp_directory_path());
        {
            Cache probe(temp.root);
            probe.write("child.log", "Starting input stream... BKL1-private-secret\n");
            probe.write("input.status", std::string("\x03\0\0\0", 4));
            SessionTrace trace;
            trace.open(probe, false);
            trace.finish(false, GetCurrentProcess());
            trace.out.close();
            std::ifstream file(probe.root.parent_path() / "last-guest.log");
            std::string safe((std::istreambuf_iterator<char>(file)), {});
            if (safe.find("BKL1-") != safe.npos || safe.find("Starting input stream") == safe.npos ||
                safe.find("No se detecto Switch Pro") == safe.npos) return false;
        }
        std::jthread service([&] {
            try {
                if (!socket.wait(false, 3000)) return;
                Socket peer(accept(socket.s, nullptr, nullptr));
                Channel tls(host, peer);
                Hello hello{};
                tls.receive(hello.data(), int(hello.size()));
                if (tls.peer != guest.pin || hello[32] != 2) return;
                Digest secret{};
                memcpy(secret.data(), hello.data(), secret.size());
                auto request = room.request(secret, tls.peer,
                    std::string_view(reinterpret_cast<char *>(hello.data()+33), hello[32]), now());
                if (!request || request->label != "J2" || request->peer != guest.pin) return;
                lease = room.decide(request->id, true, now());
                if (!lease || lease->port != 1 || room.allowed(*lease)) return;
                configure_sunshine(temp, host, tls, LOOPBACK);
                tls.status('A');
                ok = true;
            } catch (...) {}
        });
        Socket client;
        if (!dial(client, {127,0,0,1}, ntohs(addr.sin_port), 1000)) return false;
        Channel tls(guest, client, &parsed->host);
        Hello hello{};
        memcpy(hello.data(), parsed->secret.data(), parsed->secret.size());
        hello[32] = 2;
        memcpy(hello.data()+33, "J2", 2);
        tls.send(hello.data(), int(hello.size()));
        if (tls.status() != 'A') return false;
        service.join();
        client_data.write("host.crt", pem(tls.cert));
        client_data.write("client.crt", pem(guest.cert.get()));
        client_data.write("client.key", pem(nullptr, guest.key.get()));
        client_data.write("portable.dat", "");
        if (!ok || !lease) return false;
        if (forks) {
            const Address loop{127,0,0,1};
            online::Server server;
            Child sun, moon;
            sun.launch(temp, loop, nullptr, &server, *lease, LaunchMode::Verify);
            auto report = [](const Child &child, const Cache &cache) {
                DWORD code = 0;
                GetExitCodeProcess(child.process.h, &code);
                fprintf(stderr, "Private fork check: exit %lu\n", code);
                std::ifstream file(cache.root / "child.log");
                for (std::string line; std::getline(file, line); )
                    if (line.find("Error") != line.npos || line.find("Failed") != line.npos ||
                        line.find("error") != line.npos || line.find("Fatal") != line.npos)
                        fprintf(stderr, "%.140s\n", line.c_str());
            };
            bool ready = false;
            bool input_ok = false;
            for (int i = 0; i < 300 && sun.alive(); ++i) {
                const auto sample = server.snapshot();
                if (sample.ready && sample.route.session == lease->session &&
                    sample.route.generation == lease->generation &&
                    sample.profile.actions.values[player::CROSS] == 1.f) {
                    if (!input_ok && !room.activate(*lease, now())) return false;
                    input_ok = true;
                    server.rumble(123, 456);
                }
                Socket probe;
                if (dial(probe, loop, STREAM, 80)) {
                    ready = true;
                    break;
                }
                Sleep(50);
            }
            if (!ready || !input_ok) { report(sun, temp); return false; }
            puts("Sunshine input.cpp -> InputProfile v1 -> pipe -> rumble queue OK");
            moon.launch(client_data, loop, nullptr, nullptr, {}, LaunchMode::Verify);
            WaitForSingleObject(moon.process.h, 12000);
            DWORD code = 0;
            GetExitCodeProcess(moon.process.h, &code);
            if (code) { report(moon, client_data); report(sun, temp); return false; }
            puts("Sunshine + Moonlight: TLS, PairStatus and private app OK");
            // Exercise the production CLI, address parser and host lookup without a game.
            Child list;
            list.launch(client_data, loop, nullptr, nullptr, {}, LaunchMode::ListApps);
            WaitForSingleObject(list.process.h, 18000);
            GetExitCodeProcess(list.process.h, &code);
            if (code) { report(list, client_data); return false; }
            std::ifstream log(client_data.root / "child.log");
            std::string apps((std::istreambuf_iterator<char>(log)), {});
            if (apps.find("Bakugan") == apps.npos) return false;
            puts("Moonlight CLI: private host lookup and Bakugan listing OK");
        }
        room.close();
        return !room.allowed(*lease);
    } catch (const std::exception &e) {
        fprintf(stderr, "LAN test: %s\n", e.what());
        return false;
    }
}
static std::atomic<bool> running_host{};
uintptr_t focused_game(unsigned long pid) {
    if (!pid || !authorized.load() || pid != moon_pid.load()) return 0;
    const HWND game = shared_game.load();
    return game && IsWindowVisible(game) && !IsIconic(game) ? uintptr_t(game) : 0;
}
bool hosting() { return running_host.load(); }
bool admitted() { return authorized.load(); }
bool start_host(online::Room &room, const std::wstring &data) {
    const char *host = getenv("BAKUGAN_LAN_HOST");
    if (!host || !*host) return true;
    Address ip{};
    if (hosting() || inet_pton(AF_INET, host, ip.data()) != 1 ||
        (desktop_mode() ? ip != LOOPBACK : !private_address(ip))) return false;
    running_host = true;
    worker = std::jthread([&room, data, ip](std::stop_token stop) {
        serve(stop, room.servers[1], data, ip);
        authorized = false;
        room.servers[1].stop();
        room.reserved &= ~(1u << 1);
        running_host = false;
    });
    return true;
}
void stop_host() {
    if (worker.joinable()) {
        worker.request_stop();
        worker.join();
    }
}
int join_lan(const std::wstring &data) {
    Console console;
    try { return join(console, data); }
    catch (const std::exception &e) { console.print(e.what()); return 1; }
}

namespace {
std::jthread guest_worker;
std::atomic<bool> running_guest{};
std::atomic<void (*)(bool)> g_guest_stream_cb{nullptr};

void notify_guest_streaming(bool active) {
    if (auto cb = g_guest_stream_cb.load(std::memory_order_acquire)) cb(active);
}

void run_guest_embedded(std::stop_token stop, fs::path data, std::string invite_text,
                        std::string label, HWND embed_hwnd) {
    struct StreamGuard {
        bool active = false;
        void set(bool v) {
            if (active == v) return;
            active = v;
            notify_guest_streaming(v);
        }
        ~StreamGuard() { set(false); }
    } stream_guard;
    auto set_status = [&](GuestState st, const std::string &msg, bool embedded = false) {
        g_ui.update([&](UiSnapshot &s) {
            s.mode = UiMode::Guest;
            s.guest_state = st;
            s.status = msg;
            s.embedded_stream = embedded;
        });
        stream_guard.set(embedded);
    };
    try {
        Network net;
        require(fs::is_regular_file(executable(false)), "Falta Moonlight privado");
        auto invite = Invitation::parse(invite_text, now(), desktop_mode() || invite_text.find("BKL1-") == 0);
        if (!invite) invite = Invitation::parse(invite_text, now(), false);
        require(invite.has_value(), "Invitacion no valida o caducada");
        if (!valid_label(label)) label = "Invitado";
        Identity identity;
        const std::string fp = hex(identity.pin).substr(0, 16);
        g_ui.update([&](UiSnapshot &s) {
            s.mode = UiMode::Guest;
            s.guest_state = GuestState::Buscando;
            s.host_fingerprint = fp;
            s.status = "Conectando con anfitrion...";
        });
        Guest guest;
        for (int i = 0; i < invite->count && !stop.stop_requested(); ++i) {
            auto ip = invite->addresses[i];
            Socket socket;
            if (!dial(socket, ip, invite->port, 3000)) continue;
            Channel channel(identity, socket, &invite->host);
            guest.transition(GuestState::Solicitando);
            set_status(GuestState::Solicitando, "Esperando aprobacion de J1...");
            Hello hello{};
            memcpy(hello.data(), invite->secret.data(), 32);
            hello[32] = uint8_t(label.size());
            memcpy(hello.data() + 33, label.data(), label.size());
            channel.send(hello.data(), int(hello.size()));
            SecureZeroMemory(hello.data(), hello.size());
            Cache cache(data);
            Child moon;
            bool running = false;
            while (!stop.stop_requested()) {
                char signal = channel.status();
                if (signal == 'N') throw std::runtime_error("Solicitud rechazada o vencida");
                if (signal == 'X' && !(running && !moon.alive())) break;
                if (signal == 'R') throw std::runtime_error("Sesion interrumpida");
                if (signal == 'A') {
                    require(guest.transition(GuestState::Aprobado), "Estado de aprobacion");
                    set_status(GuestState::Aprobado, "Aprobado. Iniciando video...");
                } else if (signal == 'S') {
                    require(!running && guest.state() == GuestState::Aprobado, "Estado de conexion");
                    cache.write("client.crt", pem(identity.cert.get()));
                    cache.write("client.key", pem(nullptr, identity.key.get()));
                    cache.write("host.crt", pem(channel.cert));
                    cache.write("portable.dat", "");
                    HWND game{};
                    if (invite->desktop) {
                        channel.receive(&game, sizeof(game));
                    }
                    moon.launch(cache, ip, game, nullptr, {}, LaunchMode::Session, embed_hwnd);
                    if (invite->desktop) {
                        const DWORD pid = GetProcessId(moon.process.h);
                        channel.send(&pid, sizeof(pid));
                    }
                    running = true;
                    set_status(GuestState::Aprobado, "Conectando stream embebido...", true);
                } else if (signal == 'J') {
                    channel.receive(invite->secret.data(), int(invite->secret.size()));
                    require(running && guest.transition(GuestState::Streaming), "Estado de streaming");
                    set_status(GuestState::Streaming, "Conectado a la sala", true);
                } else if (signal == '?' || signal == '.' || signal == 'X') {
                    if (running && !moon.alive()) {
                        if (signal != 'X') channel.status('M');
                        break;
                    }
                    channel.status('.');
                } else throw std::runtime_error("Estado desconocido");
            }
            if (stop.stop_requested()) {
                try { channel.status('X'); } catch (...) {}
            }
            guest.transition(GuestState::Cerrado);
            g_ui.reset();
            return;
        }
        throw std::runtime_error("No se pudo conectar al anfitrion");
    } catch (const std::exception &e) {
        g_ui.update([&](UiSnapshot &s) {
            s.mode = UiMode::Guest;
            s.guest_state = GuestState::Cerrado;
            s.embedded_stream = false;
            s.status = e.what();
        });
    }
}
std::jthread firebase_worker;
std::atomic<bool> g_fb_status_dirty{false};
std::atomic<bool> g_fw_recheck{false};

void append_host_log(const fs::path &data_dir, const std::string &line) {
    if (data_dir.empty()) return;
    std::error_code ec;
    fs::create_directories(data_dir, ec);
    std::ofstream out(data_dir / "last-host.log", std::ios::app);
    if (out.is_open()) out << line << '\n';
}

void run_firebase_host_loop(std::stop_token stop, fs::path data_dir, std::string room_id, bool is_public) {
    using namespace bakugan::online_net;
    append_host_log(data_dir, "[FIREBASE] host loop start room=" + room_id +
                    " visibility=" + (is_public ? "public" : "private"));
    const std::wstring sun_exe = sunshine_exe_path();
    const std::wstring cache_dir = data_dir.wstring();
    // Check host firewall and map temporary UPnP ports only when creating a room.
    NetCheckResult net = check_host_network(true, sun_exe, cache_dir);
    g_ui.update([&](UiSnapshot &s) {
        s.firewall_checked = net.checked;
        s.firewall_ok = net.firewall_ok;
        s.upnp_mapped = net.upnp_mapped;
        s.cgnat_suspected = net.cgnat_suspected;
        s.net_status = net.summary;
    });

    FirebaseClient fb;
    bool registered = false;
    bool warned_no_invite = false;
    std::string last_status = "selecting";
    int last_players = 1;
    int64_t next_hb = 0;
    const int64_t start_sec = unix_now_sec();

    while (!stop.stop_requested()) {
        if (g_fw_recheck.exchange(false, std::memory_order_acq_rel)) {
            NetCheckResult re = check_host_network(false, sun_exe, cache_dir);
            g_ui.update([&](UiSnapshot &s) {
                s.firewall_checked = re.checked;
                s.firewall_ok = re.firewall_ok;
                s.net_status = std::string("FW:") + (re.firewall_ok ? "OK" : "Falta") +
                               " | UPnP:" + (s.upnp_mapped ? "OK" : "No") +
                               (s.cgnat_suspected ? " | CGNAT (usa Tailscale/ZeroTier)" : "");
            });
        }

        UiSnapshot snap = ui_snapshot();
        int players = 0;
        for (const auto &seat : snap.seats) if (seat.occupied) ++players;
        if (players < 1) players = 1;
        const std::string cur_status = snap.match_status.empty() ? "selecting" : snap.match_status;
        const int64_t now = unix_now_sec();

        if (!registered && snap.invite_clipboard.empty() && !warned_no_invite && (now - start_sec) >= 3) {
            warned_no_invite = true;
            append_host_log(data_dir, "[FIREBASE] waiting for BKL1 invite (status=" + snap.status + ")");
        }

        if (!registered && !snap.invite_clipboard.empty() && now >= next_hb) {
            RoomRecord rec{};
            rec.room_id = room_id;
            rec.visibility = is_public ? "public" : "private";
            rec.status = cur_status;
            rec.players = players;
            rec.max_players = 4;
            rec.region = "AUTO";
            rec.invite_token = snap.invite_clipboard;
            rec.last_heartbeat = now;
            std::string fb_err;
            int http_code = 0;
            if (fb.put_room(rec, &fb_err, &http_code)) {
                registered = true;
                last_status = cur_status;
                last_players = players;
                next_hb = now + kRoomHeartbeatIntervalSec;
                g_ui.update([](UiSnapshot &s) { s.firebase_synced = true; });
                append_host_log(data_dir, "[FIREBASE] PUT /rooms/" + room_id + ".json -> HTTP " +
                                std::to_string(http_code));
            } else {
                // Offline fallback: direct BKL1-... still works; retry registration in 22s.
                next_hb = now + kRoomHeartbeatIntervalSec;
                g_ui.update([](UiSnapshot &s) { s.firebase_synced = false; });
                append_host_log(data_dir, "[FIREBASE] PUT /rooms/" + room_id + ".json FAILED HTTP " +
                                std::to_string(http_code) + " (" + fb_err + ")");
            }
        } else if (registered) {
            const bool dirty = g_fb_status_dirty.exchange(false, std::memory_order_acq_rel) ||
                               cur_status != last_status || players != last_players;
            if (dirty || now >= next_hb) {
                std::string fb_err;
                int http_code = 0;
                if (fb.patch_room_state(room_id, cur_status, players, now, &fb_err, &http_code)) {
                    last_status = cur_status;
                    last_players = players;
                    next_hb = now + kRoomHeartbeatIntervalSec;
                    g_ui.update([](UiSnapshot &s) { s.firebase_synced = true; });
                } else {
                    next_hb = now + kRoomHeartbeatIntervalSec;
                    g_ui.update([](UiSnapshot &s) { s.firebase_synced = false; });
                    append_host_log(data_dir, "[FIREBASE] PATCH /rooms/" + room_id + ".json FAILED HTTP " +
                                    std::to_string(http_code) + " (" + fb_err + ")");
                }
            }
        }

        for (int i = 0; i < 10 && !stop.stop_requested(); ++i) {
            if (g_fb_status_dirty.load(std::memory_order_relaxed) ||
                g_fw_recheck.load(std::memory_order_relaxed)) break;
            Sleep(100);
        }
    }

    if (registered) {
        std::string fb_err;
        int http_code = 0;
        const bool ok = fb.delete_room(room_id, &fb_err, &http_code);
        append_host_log(data_dir, "[FIREBASE] DELETE /rooms/" + room_id + ".json -> HTTP " +
                        std::to_string(http_code) + (ok ? "" : " (" + fb_err + ")"));
    }
    cleanup_upnp_mappings();
}
} // namespace

UiSnapshot ui_snapshot() {
    std::lock_guard<std::mutex> lk(g_ui.mtx);
    return g_ui.snap;
}

bool ui_start_host(online::Room &room, const std::wstring &data,
                   const std::string &bind_ip, bool is_public) {
    if (running_host.load() || running_guest.load()) return false;
    Address ip = pick_host_address(bind_ip);
    const std::string room_id = bakugan::online_net::generate_room_id();
    g_ui.reset();
    g_ui.update([&](UiSnapshot &s) {
        s.mode = UiMode::Host;
        s.room_code = room_id;
        s.is_public = is_public;
        s.match_status = "selecting";
    });
    room.reserved |= (1u << 1);
    running_host = true;
    firebase_worker = std::jthread([data_dir = fs::path(data), room_id, is_public](std::stop_token stop) {
        run_firebase_host_loop(stop, data_dir, room_id, is_public);
    });
    worker = std::jthread([&room, data, ip](std::stop_token stop) {
        serve(stop, room.servers[1], data, ip, false);
        authorized = false;
        room.servers[1].stop();
        room.reserved &= ~(1u << 1);
        running_host = false;
        g_ui.reset();
    });
    return true;
}

void ui_stop_host() {
    if (firebase_worker.joinable()) {
        firebase_worker.request_stop();
        firebase_worker.join();
    }
    stop_host();
    g_ui.reset();
}

void ui_decide_request(uint64_t request_id, bool approve) {
    std::lock_guard<std::mutex> lk(g_ui.mtx);
    g_ui.decision_id = request_id;
    g_ui.decision = approve ? 1 : -1;
}

void ui_kick_seat(int port) {
    if (port != 1) return;
    std::lock_guard<std::mutex> lk(g_ui.mtx);
    g_ui.kick_j2 = true;
}

bool ui_start_guest(const std::wstring &data, const std::string &invite,
                    const std::string &label, uintptr_t embed_hwnd) {
    if (running_host.load() || running_guest.load()) return false;
    g_ui.reset();
    running_guest = true;
    guest_worker = std::jthread([data = fs::path(data), invite, label,
                                 hwnd = reinterpret_cast<HWND>(embed_hwnd)](std::stop_token stop) {
        run_guest_embedded(stop, data, invite, label, hwnd);
        running_guest = false;
    });
    return true;
}

void ui_stop_guest() {
    if (guest_worker.joinable()) {
        guest_worker.request_stop();
        guest_worker.join();
    }
    running_guest = false;
    g_ui.reset();
}

void ui_close_all() {
    ui_stop_guest();
    ui_stop_host();
}

void ui_set_host_in_arena(bool in_arena) {
    g_ui.update([&](UiSnapshot &s) {
        if (s.mode == UiMode::Host) {
            s.host_state = in_arena ? HostState::Seleccion : HostState::Esperando;
        }
    });
}

void ui_set_host_match_status(bool in_battle) {
    bool changed = false;
    g_ui.update([&](UiSnapshot &s) {
        if (s.mode == UiMode::Host) {
            const char *next = in_battle ? "in_battle" : "selecting";
            if (s.match_status != next) {
                s.match_status = next;
                changed = true;
            }
        }
    });
    if (changed) g_fb_status_dirty.store(true, std::memory_order_release);
}

void ui_refresh_host_firewall() {
    g_fw_recheck.store(true, std::memory_order_release);
}

void ui_set_guest_streaming_callback(void (*cb)(bool active)) {
    g_guest_stream_cb.store(cb, std::memory_order_release);
}

std::wstring sunshine_exe_path() {
    try {
        return executable(true).wstring();
    } catch (...) {
        return {};
    }
}
} // namespace lobby
