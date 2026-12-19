#pragma once
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <sddl.h>
#include <openssl/ssl.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include "online_lobby.h"
#include "online_lan.h"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace lobby::detail {
namespace fs = std::filesystem;
constexpr uint16_t ADMISSION = 49040, STREAM = 49060;
inline std::jthread worker;
inline std::atomic<bool> authorized{};
inline uint64_t now() { return static_cast<uint64_t>(std::time(nullptr)); }
inline void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
struct Handle {
    HANDLE h{};
    explicit Handle(HANDLE h = nullptr): h(h) {}
    Handle(const Handle &) = delete;
    ~Handle() { close(); }
    void close() {
        if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
        h = nullptr;
    }
};
struct Console {
    Handle in, out;
    Console() {
        if (!GetConsoleWindow()) AllocConsole();
        in.h = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
        out.h = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, 0, nullptr);
        SetConsoleTitleW(L"Bakugan LAN - control privado");
    }
    void print(std::string text) {
        DWORD wrote;
        text += "\r\n";
        WriteConsoleA(out.h, text.data(), DWORD(text.size()), &wrote, nullptr);
    }
    std::string line(bool secret = false) {
        char data[256]{};
        DWORD n = 0, mode = 0;
        GetConsoleMode(in.h, &mode);
        if (secret) SetConsoleMode(in.h, mode & ~ENABLE_ECHO_INPUT);
        ReadConsoleA(in.h, data, 255, &n, nullptr);
        SetConsoleMode(in.h, mode);
        while (n && (data[n-1] == '\n' || data[n-1] == '\r')) --n;
        std::string value(data, n);
        SecureZeroMemory(data, sizeof(data));
        return value;
    }
    char key() {
        INPUT_RECORD record;
        DWORD count;
        while (PeekConsoleInputW(in.h, &record, 1, &count) && count) {
            if (!ReadConsoleInputW(in.h, &record, 1, &count)) break;
            if (record.EventType == KEY_EVENT && record.Event.KeyEvent.bKeyDown)
                return char(record.Event.KeyEvent.wVirtualKeyCode);
        }
        return 0;
    }
};
inline std::string hex(const Digest &value) {
    std::string result;
    for (uint8_t byte : value) {
        result += "0123456789ABCDEF"[byte >> 4];
        result += "0123456789ABCDEF"[byte & 15];
    }
    return result;
}
inline std::string id() {
    Digest entropy{};
    require(RAND_bytes(entropy.data(), int(entropy.size())) == 1, "RNG");
    auto s = hex(entropy);
    return s.substr(0,8)+"-"+s.substr(8,4)+"-4"+s.substr(13,3)+"-8"+s.substr(17,3)+"-"+s.substr(20,12);
}
struct Cache {
    fs::path root;
    explicit Cache(const fs::path &data) {
        require(data.is_absolute(), "Ruta de datos invalida");
        auto parent = data / "cache" / "online";
        fs::create_directories(parent);
        root = parent / id();
        PSECURITY_DESCRIPTOR sd{};
        require(ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;OICI;FA;;;OW)(A;OICI;FA;;;SY)", SDDL_REVISION_1, &sd, nullptr), "ACL");
        SECURITY_ATTRIBUTES sa{sizeof(sa), sd, FALSE};
        auto created = CreateDirectoryW(root.c_str(), &sa);
        LocalFree(sd);
        require(created, "Cache privado");
    }
    void write(const char *name, const std::string &value) const {
        std::ofstream file(root / name, std::ios::binary);
        file << value;
        file.close();
        require(file.good(), "Escritura de perfil temporal");
    }
    ~Cache() {
        std::error_code error;
        fs::remove_all(root, error);
    }
};
template<class T, auto Destroy>
using Owner = std::unique_ptr<T, decltype(Destroy)>;
inline std::string pem(X509 *cert, EVP_PKEY *key = nullptr) {
    Owner<BIO, BIO_free> bio(BIO_new(BIO_s_mem()), BIO_free);
    require(bio && (key ? PEM_write_bio_PrivateKey(bio.get(), key, nullptr, nullptr, 0, nullptr, nullptr)
                        : PEM_write_bio_X509(bio.get(), cert)) == 1, "PEM");
    char *ptr = nullptr;
    auto size = BIO_get_mem_data(bio.get(), &ptr);
    return std::string(ptr, size);
}
inline Digest fingerprint(X509 *cert) {
    Digest digest{};
    unsigned n = 0;
    require(cert && X509_digest(cert, EVP_sha256(), digest.data(), &n) == 1 && n == 32, "Huella TLS");
    return digest;
}
struct Identity {
    Owner<SSL_CTX, SSL_CTX_free> ctx{SSL_CTX_new(TLS_method()), SSL_CTX_free};
    Owner<EVP_PKEY, EVP_PKEY_free> key{EVP_RSA_gen(2048), EVP_PKEY_free};
    Owner<X509, X509_free> cert{X509_new(), X509_free};
    Digest pin;
    Identity() {
        require(ctx && key && cert, "OpenSSL");
        auto *x = cert.get();
        auto *name = X509_get_subject_name(x);
        require(X509_set_version(x, 2) && ASN1_INTEGER_set(X509_get_serialNumber(x), 1) &&
                X509_gmtime_adj(X509_getm_notBefore(x), -300) &&
                X509_gmtime_adj(X509_getm_notAfter(x), 86400) &&
                X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
                    reinterpret_cast<const unsigned char *>("Bakugan LAN"), -1, -1, 0) &&
                X509_set_issuer_name(x, name) && X509_set_pubkey(x, key.get()) &&
                X509_sign(x, key.get(), EVP_sha256()) > 0, "Certificado");
        pin = fingerprint(x);
        require(SSL_CTX_set_min_proto_version(ctx.get(), TLS1_3_VERSION) &&
                SSL_CTX_use_certificate(ctx.get(), x) && SSL_CTX_use_PrivateKey(ctx.get(), key.get()),
                "Identidad TLS");
        SSL_CTX_set_session_cache_mode(ctx.get(), SSL_SESS_CACHE_OFF);
        SSL_CTX_set_num_tickets(ctx.get(), 0);
        // TLS proves possession. Trust is granted by the host pin or explicit operator decision.
        SSL_CTX_set_verify(ctx.get(), SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT,
            [](int ok, X509_STORE_CTX *store) -> int {
                return X509_STORE_CTX_get_error_depth(store) == 0 &&
                    (ok || X509_STORE_CTX_get_error(store) == X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT);
            });
    }
};
struct Network {
    Network() {
        WSADATA data{};
        require(WSAStartup(MAKEWORD(2,2), &data) == 0, "Winsock");
    }
    ~Network() { WSACleanup(); }
};
struct Socket {
    SOCKET s;
    explicit Socket(SOCKET v = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)) : s(v) {
        require(s != INVALID_SOCKET, "Socket");
        DWORD timeout = 3000;
        for (int opt : {SO_RCVTIMEO, SO_SNDTIMEO})
            setsockopt(s, SOL_SOCKET, opt, reinterpret_cast<char *>(&timeout), sizeof(timeout));
    }
    Socket(const Socket &) = delete;
    ~Socket() { if (s != INVALID_SOCKET) closesocket(s); }
    bool wait(bool writing, long millis) const {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(s, &set);
        timeval tv{millis / 1000, (millis % 1000) * 1000};
        return select(0, writing ? nullptr : &set, writing ? &set : nullptr, nullptr, &tv) == 1;
    }
};
inline sockaddr_in address(Address ip, uint16_t port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    memcpy(&a.sin_addr, ip.data(), 4);
    return a;
}
inline std::string format(Address ip) {
    char buf[16]{};
    inet_ntop(AF_INET, ip.data(), buf, sizeof(buf));
    return buf;
}
inline bool dial(Socket &socket, Address ip, uint16_t port, long millis) {
    auto dest = address(ip, port);
    u_long mode = 1;
    ioctlsocket(socket.s, FIONBIO, &mode);
    bool ok = connect(socket.s, reinterpret_cast<sockaddr *>(&dest), sizeof(dest)) == 0 ||
              (WSAGetLastError() == WSAEWOULDBLOCK && socket.wait(true, millis));
    mode = 0;
    ioctlsocket(socket.s, FIONBIO, &mode);
    return ok;
}
struct Channel {
    Owner<SSL, SSL_free> ssl;
    Digest peer;
    X509 *cert;
    Channel(Identity &identity, const Socket &socket, const Digest *pin = nullptr)
        : ssl(SSL_new(identity.ctx.get()), SSL_free) {
        require(ssl && SSL_set_fd(ssl.get(), int(socket.s)) &&
                (pin ? SSL_connect(ssl.get()) : SSL_accept(ssl.get())) == 1, "TLS LAN");
        cert = SSL_get0_peer_certificate(ssl.get());
        peer = fingerprint(cert);
        require(!pin || *pin == peer, "Huella de host incorrecta");
    }
    void send(const void *data, int length) {
        require(SSL_write(ssl.get(), data, length) == length, "Canal cerrado");
    }
    void receive(void *data, int length) {
        int offset = 0;
        while (offset < length) {
            int n = SSL_read(ssl.get(), static_cast<char *>(data) + offset, length - offset);
            require(n > 0, "Canal cerrado");
            offset += n;
        }
    }
    void status(char code) { send(&code, 1); }
    char status() { char c; receive(&c, 1); return c; }
};
} // namespace lobby::detail
