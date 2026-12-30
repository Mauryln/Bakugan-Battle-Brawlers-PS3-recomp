#include "arena_runtime.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_set>
#include <vector>

#include "arena_field_idle.hpp"
#include "arena_profiles.hpp"

namespace arena31::runtime {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr uint32_t kApp = 0x6e7280u;
constexpr uint32_t kScheduler = 0x6f16b4u;
constexpr uint32_t kModel = 0x683638u;
constexpr uint32_t kPost = 0x6efb90u;
constexpr uint32_t kPostVt = 0x68f2b0u;
constexpr uint32_t kDofVt = 0x68f370u;
constexpr uint32_t kModelVtable = 0x68fa20u;
constexpr uint32_t kScreenBlurHandle = 0x6ef858u;
constexpr uint32_t kScreenBlurVt = 0x68f718u;
constexpr uint32_t kPlayerFieldOffset = 0x57Cu;
constexpr uint32_t kPostMotionBlurOffset = 0x344u;
constexpr uint32_t kPostDofIterationsOffset = 0xC70u;
constexpr uint32_t kPostDofRadiusOffset = 0xC74u;

const uint8_t kZeroF32[4] = {0, 0, 0, 0};
const uint8_t kHalfF32[4] = {0x3f, 0x00, 0x00, 0x00};

struct StageInfo {
    int principal = -1;
    int controle = -1;
    int forca = -1;
    int mira = -1;
    int animacao = -1;
    int turno = -1;
};

StageInfo parse_stages(const std::string& ph) {
    StageInfo out;
    size_t pos = 0;
    while (pos < ph.size()) {
        size_t end = ph.find(',', pos);
        if (end == std::string::npos)
            end = ph.size();
        const size_t colon = ph.find(':', pos);
        if (colon != std::string::npos && colon < end) {
            int value = 0;
            bool digits = colon + 1 < end;
            for (size_t i = colon + 1; i < end; ++i) {
                if (ph[i] < '0' || ph[i] > '9') {
                    digits = false;
                    break;
                }
                value = value * 10 + (ph[i] - '0');
            }
            if (digits) {
                const std::string name = ph.substr(pos, colon - pos);
                if (name == "principal") out.principal = value;
                else if (name == "controle") out.controle = value;
                else if (name == "forca") out.forca = value;
                else if (name == "mira") out.mira = value;
                else if (name == "animacao") out.animacao = value;
                else if (name == "turno") out.turno = value;
            }
        }
        pos = end + 1;
    }
    return out;
}

bool is_start(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    if (s.turno != 26)
        return false;
    return s.principal == 3 || s.principal == 9 || s.principal == 15 || s.principal == 16;
}
bool is_start0(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    return s.turno == 26 && s.principal == 3 && s.controle == 16;
}
bool is_early(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    return s.turno == 26 && (s.principal == 9 || s.principal == 15);
}
bool is_early1(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    return s.turno == 26 && s.principal == 15;
}
bool is_flight(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    return s.turno == 26 && (s.principal == 16 || s.principal == 17);
}
bool is_flight0(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    return s.turno == 26 && s.principal == 16;
}
bool is_flight1(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    return s.turno == 26 && s.principal == 17;
}
bool is_bridge(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    return s.turno == 26 && s.principal == 3;
}
bool is_principal2_turno26(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    return s.turno == 26 && s.principal == 2;
}
bool is_land(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    if (s.turno == 26) {
        if (s.principal < 0)
            return true;
        return s.principal == 20 || s.principal == 22 || s.principal == 23;
    }
    return s.principal < 0 && s.turno >= 41 && s.turno <= 44;
}
bool is_end(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    return s.turno == 74 || s.turno == 75;
}
bool is_start_or_later(const std::string& ph) {
    return is_start(ph) || is_flight(ph) || is_land(ph) || is_end(ph);
}
bool normally_hidden(const std::string& ph) {
    return is_early(ph) || is_flight(ph) || is_land(ph) || is_end(ph);
}
double lead_for(const std::string& ph) {
    const StageInfo s = parse_stages(ph);
    if (s.turno != 26)
        return 0.0;
    if (s.principal == 16) return 6.0;
    if (s.principal == 15) return 4.5;
    if (s.principal == 9) return 3.0;
    if (s.principal == 3) return s.controle == 16 ? 0.0 : 1.5;
    return 0.0;
}
bool scope_phase(const std::string& phase) {
    const StageInfo s = parse_stages(phase);
    return s.turno == 26 && s.principal == 3 &&
           (s.controle == 10 || s.controle == 11 || s.controle == 12);
}
bool has_controle15(const std::string& phase) {
    return parse_stages(phase).controle == 15;
}
uint32_t be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}
uint16_t be16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}
float f32be(const uint8_t* p) {
    const uint32_t raw = be32(p);
    float value;
    std::memcpy(&value, &raw, sizeof(value));
    return value;
}
void put_be32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v >> 24);
    p[1] = static_cast<uint8_t>(v >> 16);
    p[2] = static_cast<uint8_t>(v >> 8);
    p[3] = static_cast<uint8_t>(v);
}
void put_f32be(uint8_t* p, double value) {
    const float f = static_cast<float>(value);
    uint32_t raw;
    std::memcpy(&raw, &f, sizeof(raw));
    put_be32(p, raw);
}
std::array<uint8_t, 4> f32bytes(double value) {
    std::array<uint8_t, 4> out{};
    put_f32be(out.data(), value);
    return out;
}

struct HostState {
    uint8_t* vm = nullptr;
    size_t vm_size = 0;
    uint32_t (*port_va)(uint32_t) = nullptr;
    void (*log)(int level, const char* message) = nullptr;

    bool read(uint32_t addr, void* dst, size_t n) const {
        if (!vm || !dst || n == 0 || n > 512 || addr == 0 || addr >= 0x30000000u ||
            n > 0x30000000u - addr || static_cast<size_t>(addr) + n > vm_size)
            return false;
        std::memcpy(dst, vm + addr, n);
        return true;
    }
    bool write(uint32_t addr, const void* src, size_t n) const {
        if (!vm || !src || n == 0 || n > 512 || addr == 0 || addr >= 0x30000000u ||
            n > 0x30000000u - addr || static_cast<size_t>(addr) + n > vm_size)
            return false;
        std::memcpy(vm + addr, src, n);
        return true;
    }
    bool read_vec(uint32_t addr, size_t n, std::vector<uint8_t>& out) const {
        if (n > 512)
            return false;
        out.resize(n);
        return read(addr, out.data(), n);
    }
    uint32_t word(uint32_t addr) const {
        uint8_t b[4];
        if (!read(addr, b, 4))
            return 0;
        return be32(b);
    }
    uint8_t byte(uint32_t addr) const {
        uint8_t b = 0;
        if (!read(addr, &b, 1))
            return 0;
        return b;
    }
    bool write_byte(uint32_t addr, uint8_t value) const { return write(addr, &value, 1); }
    bool write_word(uint32_t addr, const uint8_t bytes[4]) const { return write(addr, bytes, 4); }
    uint32_t mapped(uint32_t eu) const { return port_va ? port_va(eu) : eu; }
};

HostState g;

void arena_log(int level, const std::string& message) {
    if (g.log)
        g.log(level, message.c_str());
    else
        std::fprintf(stderr, "[arena] %s\n", message.c_str());
}

[[noreturn]] void throw_arena(const std::string& message) {
    throw std::runtime_error(message);
}

bool valid_guest_aligned(uint32_t p) {
    return p >= 0x7da248u && p < 0x30000000u && (p % 4u) == 0;
}

struct Marker {
    uint32_t eu;
    std::vector<uint8_t> bytes;
};

std::vector<Marker> make_markers() {
    return {
        {0x62cc90u, std::vector<uint8_t>{'N','3','A','p','p','4','C','o','m','n','1','2','C',
                                          'P','l','a','y','e','r','M','o','d','e','l','E',0}},
        {0x634d50u, std::vector<uint8_t>{'N','3','A','p','p','4','G','a','m','e','1','4','C',
                                          'S','h','o','o','t','M','a','i','n','T','a','s','k','E',0}},
        {0x685bc0u, std::vector<uint8_t>{0x00,0x69,0xb5,0x20,0x00,0x69,0xb5,0x18,0x00,0x69,0x7b,
                                          0xb8,0x00,0x69,0x7a,0xd8,0x00,0x69,0x7a,0xc8,0x00,0x69,
                                          0xb5,0xd0}},
        {0x683638u, std::vector<uint8_t>{0x00,0x69,0x56,0x68,0x00,0x69,0x56,0xa8,0x00,0x69,0x5c,
                                          0x80,0x00,0x69,0x5a,0x80,0x00,0x69,0x5a,0x58,0x00,0x69,
                                          0x4a,0xe8}},
    };
}

bool markers_valid() {
    static const std::vector<Marker> markers = make_markers();
    for (const auto& marker : markers) {
        uint8_t buf[64];
        const size_t n = marker.bytes.size();
        if (n > sizeof(buf) || !g.read(g.mapped(marker.eu), buf, n) ||
            std::memcmp(buf, marker.bytes.data(), n) != 0)
            return false;
    }
    return true;
}

struct TaskName {
    uint32_t va;
    const char* name;
};

const char* task_name(uint32_t va) {
    static const std::array<TaskName, 6> tasks{{
        {0x685bc0u, "principal"}, {0x685568u, "controle"}, {0x6855b8u, "forca"},
        {0x685a40u, "mira"}, {0x686b70u, "animacao"}, {0x6861d0u, "turno"}}};
    for (const auto& task : tasks)
        if (task.va == va)
            return task.name;
    return nullptr;
}

struct Identity {
    uint32_t app = 0;
    std::vector<uint32_t> ptrs;
    uint32_t actor = 0;
    bool operator==(const Identity& o) const {
        return app == o.app && actor == o.actor && ptrs == o.ptrs;
    }
    bool operator!=(const Identity& o) const { return !(*this == o); }
};

struct Sample {
    bool valid = false;
    uint32_t n = 0;
    uint32_t actor = 0;
    std::array<uint32_t, 6> vals{};
    bool all_models = false;
    bool all_models_plus = false;
    bool unique_ptrs = false;
    Identity id;
};

Sample sample() {
    Sample out;
    const uint32_t app = g.word(kApp);
    if (!valid_guest_aligned(app))
        return out;
    const uint32_t world = app + 32u;
    uint8_t flags[34];
    if (!g.read(world + 8893u, flags, sizeof(flags)))
        return out;
    const uint32_t n = flags[0];
    if (n != 2 && n != 3 && n != 4)
        return out;
    uint8_t ptr_bytes[16]{};
    if (!g.read(world + 384u, ptr_bytes, n * 4u))
        return out;
    uint32_t ptrs[4]{};
    for (uint32_t i = 0; i < n; ++i)
        ptrs[i] = be32(ptr_bytes + i * 4u);
    int model_ok = 0, part_ok = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t p = ptrs[i];
        if (!valid_guest_aligned(p))
            continue;
        uint8_t m[192];
        if (!g.read(p, m, sizeof(m)) || be32(m) != kModel)
            continue;
        ++model_ok;
        const uint32_t part = be32(m + (m[191] ? 92 : 104));
        if (valid_guest_aligned(part)) {
            uint8_t f[400];
            if (g.read(part, f, sizeof(f)) && be32(f) == 0x68fa20u)
                ++part_ok;
        }
    }
    const uint32_t actor = flags[2] < n ? flags[2] + 1u : 0u;
    const std::array<uint32_t, 6> vals{
        flags[8916 - 8893], flags[8920 - 8893], flags[8921 - 8893],
        flags[8923 - 8893], flags[8924 - 8893], flags[8926 - 8893]};
    if (vals[0] > 1 || vals[1] > 1 || vals[2] > 1 || g.word(kApp) != app)
        return out;
    out.valid = true;
    out.n = n;
    out.actor = actor;
    out.vals = vals;
    out.all_models = model_ok == static_cast<int>(n);
    out.all_models_plus = part_ok == static_cast<int>(n);
    out.unique_ptrs = true;
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t j = i + 1; j < n; ++j)
            if (ptrs[i] == ptrs[j])
                out.unique_ptrs = false;
    out.id.app = app;
    out.id.ptrs.assign(ptrs, ptrs + n);
    out.id.actor = actor;
    return out;
}

bool same(const Sample& s, const Identity& id) {
    return s.valid && s.id == id && s.actor != 0 && s.all_models_plus && s.unique_ptrs;
}
bool valid_world(const Sample& s) {
    return s.valid && s.all_models && s.unique_ptrs;
}
bool same_world(const Sample& s, const Identity& id) {
    return valid_world(s) && s.id.app == id.app && s.id.ptrs == id.ptrs;
}
bool usable(const Sample& s, const std::string& ph) {
    return s.valid && s.vals[0] == 1 && s.vals[2] == 0 &&
           (!is_flight0(ph) || s.vals[1] == 1);
}
bool recognized(const Sample& s, const std::string& ph) {
    return valid_world(s) &&
           (ph.find("turno:") != std::string::npos || s.all_models_plus);
}

std::string stages(std::vector<uint32_t>* shots = nullptr) {
    const uint32_t mgr = g.word(kScheduler);
    if (!valid_guest_aligned(mgr))
        return "-";
    const uint32_t head = g.word(mgr + 68u);
    if (!valid_guest_aligned(head))
        return "-";
    std::vector<std::string> found;
    std::unordered_set<uint32_t> seen;
    seen.insert(head);
    uint32_t node = g.word(head + 8u);
    for (int i = 0; i < 96; ++i) {
        if (!valid_guest_aligned(node) || seen.count(node))
            break;
        seen.insert(node);
        uint8_t v[16];
        if (!g.read(node, v, sizeof(v)))
            break;
        const uint32_t obj = be32(v);
        node = be32(v + 8);
        if (!valid_guest_aligned(obj))
            continue;
        uint8_t z[24];
        if (!g.read(obj, z, sizeof(z)))
            continue;
        const char* name = task_name(be32(z));
        if (shots && name && std::strcmp(name, "principal") == 0)
            shots->push_back(obj);
        if (name && be32(z + 20) < 128)
            found.push_back(std::string(name) + ":" + std::to_string(be32(z + 20)));
    }
    if (found.empty())
        return "-";
    std::sort(found.begin(), found.end());
    std::string out;
    for (size_t i = 0; i < found.size(); ++i) {
        if (i)
            out.push_back(',');
        out += found[i];
    }
    return out;
}

struct Fx {
    bool valid = false;
    uint32_t post = 0;
    uint32_t dof = 0;
    uint8_t option = 0;
};

Fx read_fx() {
    const uint32_t post = g.word(kPost);
    if (!valid_guest_aligned(post) || g.word(post) != kPostVt)
        return {};
    const uint32_t dof = g.word(post + 4u);
    if (!valid_guest_aligned(dof) || g.word(dof) != kDofVt)
        return {};
    const uint8_t option = g.byte(post + 29u);
    if (g.word(kPost) != post)
        return {};
    return {true, post, dof, option};
}

std::optional<std::pair<int, int>> interval(const uint8_t raw[12]) {
    if (be32(raw) != 8u)
        return std::nullopt;
    const float fa = f32be(raw + 4);
    const float fb = f32be(raw + 8);
    if (!std::isfinite(fa) || !std::isfinite(fb) || fa < 0 || fb < 0 || fa >= 20 || fb >= 20)
        return std::nullopt;
    const double da = static_cast<double>(fa) * 30.0;
    const double db = static_cast<double>(fb) * 30.0;
    if (std::abs(da - std::nearbyint(da)) >= 0.001 ||
        std::abs(db - std::nearbyint(db)) >= 0.001)
        return std::nullopt;
    return std::pair{static_cast<int>(std::nearbyint(da)),
                     static_cast<int>(std::nearbyint(db))};
}

struct Body {
    uint32_t model = 0;
    uint32_t table = 0;
    const Profile* profile = nullptr;
    bool valid() const { return profile != nullptr; }
    bool operator==(const Body& o) const {
        return model == o.model && table == o.table && profile == o.profile;
    }
    bool operator!=(const Body& o) const { return !(*this == o); }
};

struct ActorClip {
    bool valid = false;
    Body body{};
    int clip = -1;
    double frame = 0.0;
    int loop = 0;
    int field = -1;
    bool operator==(const ActorClip& o) const {
        return valid && o.valid && body == o.body && clip == o.clip &&
               frame == o.frame && loop == o.loop && field == o.field;
    }
};

std::optional<std::pair<int, int>> track_range(const Body& body, int slot) {
    const Profile* p = body.profile;
    if (!p || slot < 0 || slot >= p->count)
        return std::nullopt;
    uint8_t raw[12];
    if (!g.read(body.table + 56u * static_cast<uint32_t>(slot) + 4u, raw, sizeof(raw)))
        return std::nullopt;
    return interval(raw);
}

std::optional<std::pair<int, int>> rest_range(const Body& body, int clip) {
    const Profile* p = body.profile;
    if (!p)
        return std::nullopt;
    if (clip == 3)
        return std::pair{p->idle0, p->idle1};
    if (p->index == kHeroIndex && clip >= 0 && clip <= 5) {
        const auto real = track_range(body, clip);
        if (!real)
            return std::nullopt;
        const std::pair<int, int> expected = clip <= 2 ? std::pair{20, 124} : std::pair{20, 72};
        if (*real == expected)
            return real;
    }
    return std::nullopt;
}

std::optional<idle::Metadata> alternate_metadata(const ActorClip& d) {
    if (!d.valid || d.field < 0)
        return std::nullopt;
    if (d.clip != 4 && d.clip != 5)
        return std::nullopt;
    if (d.clip != idle::remap(d.field))
        return std::nullopt;
    const auto range = track_range(d.body, d.clip);
    if (!range)
        return std::nullopt;
    const idle::Metadata m{d.field, d.clip, range->first, range->second};
    if (m.first < 0 || m.last <= m.first || m.last > 600)
        return std::nullopt;
    return m;
}

std::optional<ActorClip> actor_clip(const Sample& s) {
    if (!same(s, s.id))
        return std::nullopt;
    const size_t index = static_cast<size_t>(s.actor - 1);
    if (index >= s.id.ptrs.size())
        return std::nullopt;
    const uint32_t player = s.id.ptrs[index];
    uint8_t m[192];
    if (!g.read(player, m, sizeof(m)) || be32(m) != kModel || be32(m + 148) != 0 ||
        (m[191] != 0 && m[191] != 1))
        return std::nullopt;
    const uint32_t model = be32(m + (m[191] ? 92 : 104));
    if (!valid_guest_aligned(model))
        return std::nullopt;
    for (size_t i = 0; i < s.id.ptrs.size(); ++i) {
        if (i == index)
            continue;
        const uint32_t other = s.id.ptrs[i];
        if (model == g.word(other + 92u) || model == g.word(other + 104u))
            return std::nullopt;
    }
    uint8_t b[304];
    if (!g.read(model, b, sizeof(b)))
        return std::nullopt;
    const uint32_t table = be32(b + 272);
    if (be32(b) != kModelVtable || !valid_guest_aligned(table))
        return std::nullopt;
    if (b[288] || b[280] > 1 || std::memcmp(b + 284, "\x3f\x80\x00\x00", 4) != 0)
        return std::nullopt;
    const double frame = f32be(b + 292);
    std::array<std::optional<std::pair<int, int>>, 3> times;
    for (size_t k = 0; k < 3; ++k) {
        const uint32_t idx = k == 0 ? 3 : k == 1 ? 8 : 9;
        uint8_t raw[12];
        if (!g.read(table + idx * 56u + 4u, raw, sizeof(raw))) {
            times[k] = std::nullopt;
            continue;
        }
        times[k] = interval(raw);
    }
    const int count = static_cast<int>(be32(b + 276));
    const Profile* found = nullptr;
    int matches = 0;
    for (const auto& p : profiles) {
        if (p.count != count || !times[0] || !times[1] || !times[2])
            continue;
        if (*times[0] == std::pair{p.idle0, p.idle1} &&
            *times[1] == std::pair{p.charge0, p.charge1} &&
            *times[2] == std::pair{p.gesture0, p.gesture1}) {
            found = &p;
            ++matches;
        }
    }
    if (matches != 1)
        return std::nullopt;
    if (m[191] && found->index != kHeroIndex)
        return std::nullopt;
    const int clip = static_cast<int>(be32(b + 196));
    const Body body{model, table, found};
    double max_frame =
        static_cast<double>(std::max({found->gesture1, found->idle1, found->charge1})) + 1.0;
    if (const auto real = track_range(body, clip))
        max_frame = std::max(max_frame, static_cast<double>(real->second) + 1.0);
    if (!(frame >= 0.0 && frame <= max_frame))
        return std::nullopt;
    uint8_t field_byte = 0;
    const int field = g.read(player + kPlayerFieldOffset, &field_byte, 1) && field_byte <= 7u
                          ? static_cast<int>(field_byte)
                          : -1;
    ActorClip out;
    out.valid = true;
    out.body = body;
    out.clip = clip;
    out.frame = frame;
    out.loop = b[280];
    out.field = field;
    return out;
}

bool legacy_waiting(const ActorClip& d) {
    if (!d.valid || d.loop != 1)
        return false;
    const Profile* p = d.body.profile;
    if (!p)
        return false;
    if (d.clip == 3)
        return d.frame >= p->idle0 && d.frame <= p->idle1;
    if (p->index == kHeroIndex && d.clip >= 0 && d.clip <= 5) {
        const auto real = track_range(d.body, d.clip);
        if (!real)
            return false;
        const std::pair<int, int> expected = d.clip <= 2 ? std::pair{20, 124} : std::pair{20, 72};
        return *real == expected && d.frame >= real->first && d.frame <= real->second;
    }
    return false;
}

bool alternate_waiting(const ActorClip& d) {
    if (!d.valid || d.loop != 1)
        return false;
    const auto meta = alternate_metadata(d);
    return meta && idle::alternate(*meta, d.clip, d.frame, true);
}

bool waiting(const ActorClip& d) {
    if (!d.valid || d.loop != 1)
        return false;
    if (legacy_waiting(d))
        return true;
    return alternate_waiting(d);
}

std::string describe_actor(const Sample& s) {
    std::ostringstream out;
    out << "actor=" << s.actor << " n=" << s.n
        << " vals=" << s.vals[0] << "/" << s.vals[1] << "/" << s.vals[2];
    if (!s.valid) {
        out << " sample=invalido";
        return out.str();
    }
    if (!same(s, s.id)) {
        out << " same=0";
        return out.str();
    }
    const auto d = actor_clip(s);
    if (!d) {
        out << " clip=ninguno";
        return out.str();
    }
    out << " perfil=" << (d->body.profile ? d->body.profile->name : "?")
        << " field=" << d->field
        << " clip=" << d->clip << " frame=" << d->frame << " loop=" << d->loop;
    if (const auto meta = alternate_metadata(*d)) {
        out << " alt=" << meta->first << "-" << meta->last;
    }
    out << " waiting=" << (waiting(*d) ? 1 : 0);
    return out.str();
}

std::optional<double> heading(const std::vector<uint8_t>& raw, double scale, bool flight) {
    if (raw.size() != 64)
        return std::nullopt;
    float a[16];
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite((a[i] = f32be(raw.data() + i * 4))))
            return std::nullopt;
    }
    if (std::max({std::abs(a[3]), std::abs(a[7]), std::abs(a[11]),
                  std::abs(a[15] - 1.0f)}) > 0.001)
        return std::nullopt;
    double x[3], y[3], z[3];
    for (int i = 0; i < 3; ++i) {
        x[i] = static_cast<double>(a[i]) / scale;
        y[i] = static_cast<double>(a[4 + i]) / scale;
        z[i] = static_cast<double>(a[8 + i]) / scale;
    }
    auto hypot3 = [](const double v[3]) {
        return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    };
    if (std::max({std::abs(hypot3(x) - 1.0), std::abs(hypot3(y) - 1.0),
                  std::abs(hypot3(z) - 1.0)}) > 0.003)
        return std::nullopt;
    if (std::abs(x[1]) > 0.003 || std::abs(x[0] * y[0] + x[1] * y[1] + x[2] * y[2]) > 0.003)
        return std::nullopt;
    const double cross[3] = {x[1] * y[2] - x[2] * y[1],
                             x[2] * y[0] - x[0] * y[2],
                             x[0] * y[1] - x[1] * y[0]};
    const double dx = cross[0] - z[0], dy = cross[1] - z[1], dz = cross[2] - z[2];
    if (std::sqrt(dx * dx + dy * dy + dz * dz) > 0.004)
        return std::nullopt;
    if (!flight) {
        const double vy = y[1] - 1.0;
        if (std::sqrt(y[0] * y[0] + vy * vy + y[2] * y[2]) > 0.003)
            return std::nullopt;
    }
    return std::atan2(-x[2], x[0]);
}

std::optional<double> launch_angle(const std::string& ph) {
    if (!is_early1(ph) && !is_flight0(ph))
        return std::nullopt;
    std::vector<uint32_t> shots;
    if (stages(&shots) != ph || shots.size() != 1)
        return std::nullopt;
    const uint32_t obj = shots[0];
    const uint32_t track = g.word(obj + 144u);
    const uint32_t prep = g.word(obj + 140u);
    if (!valid_guest_aligned(track) || (track % 16u) != 0 || !valid_guest_aligned(prep))
        return std::nullopt;
    std::vector<uint8_t> raw;
    if (!g.read_vec(track, 64, raw))
        return std::nullopt;
    const auto angle = heading(raw, 1.0, true);
    if (!angle)
        return std::nullopt;
    std::vector<uint8_t> a, b;
    if (!g.read_vec(track + 64u, 12, a) || !g.read_vec(prep + 48u, 12, b))
        return std::nullopt;
    const double p[3] = {f32be(a.data()), f32be(a.data() + 4), f32be(a.data() + 8)};
    const double q[3] = {f32be(b.data()), f32be(b.data() + 4), f32be(b.data() + 8)};
    const double hyp = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    const double dist = std::sqrt((p[0] - q[0]) * (p[0] - q[0]) +
                                  (p[1] - q[1]) * (p[1] - q[1]) +
                                  (p[2] - q[2]) * (p[2] - q[2]));
    if (!(hyp > 0.1 && hyp < 500.0 && dist < 0.04))
        return std::nullopt;
    std::vector<uint8_t> first;
    if (g.word(obj + 144u) != track || g.word(obj + 140u) != prep ||
        !g.read_vec(track, 12, first) ||
        std::memcmp(first.data(), raw.data(), 12) != 0)
        return std::nullopt;
    return angle;
}

std::vector<uint8_t> oriented(const std::vector<uint8_t>& raw, double delta) {
    if (raw.size() < 44)
        return {};
    std::vector<uint8_t> out(raw.begin(), raw.begin() + 44);
    const double c = std::cos(delta), s = std::sin(delta);
    for (int i : {0, 32}) {
        const double x = f32be(raw.data() + i);
        const double y = f32be(raw.data() + i + 4);
        const double z = f32be(raw.data() + i + 8);
        put_f32be(out.data() + i, c * x + s * z);
        put_f32be(out.data() + i + 4, y);
        put_f32be(out.data() + i + 8, c * z - s * x);
    }
    return out;
}

enum class FollowResult { Failed, Ok, Expired };

struct Game {
    int saved_clip = -1;
    double saved_pose = 0.0;
    bool saved_loop = false;
    idle::Metadata saved_idle{};
    bool saved_has_idle = false;

    bool ptrs_match(const Identity& id) const {
        std::vector<uint8_t> bytes;
        if (!g.read_vec(id.app + 416u, id.ptrs.size() * 4u, bytes))
            return false;
        for (size_t i = 0; i < id.ptrs.size(); ++i)
            if (be32(bytes.data() + i * 4) != id.ptrs[i])
                return false;
        return true;
    }

    bool in_world(const Identity& id) const {
        const Sample s = sample();
        return same_world(s, id);
    }

    int visibility(const Identity& id, bool restore) const {
        if (!markers_valid() || !valid_guest_aligned(id.app) ||
            !(id.ptrs.size() == 2 || id.ptrs.size() == 3 || id.ptrs.size() == 4))
            return 0;
        const uint32_t world = id.app + 32u;
        const uint32_t loc = world + 8916u;
        const Sample s = sample();
        if (!valid_world(s) || s.id != id || !s.actor)
            return 0;
        if (!restore && s.vals[2] != 0)
            return 0;
        if (s.vals[0] != (restore ? 1u : 0u))
            return 0;
        if (g.word(kApp) != id.app || !ptrs_match(id))
            return 0;
        if (g.byte(world + 8893u) != id.ptrs.size() || g.byte(world + 8895u) != id.actor - 1)
            return 0;
        if (g.byte(world + 8916u) != (restore ? 1u : 0u))
            return 0;
        if (restore && !normally_hidden(stages()))
            return 0;
        return g.write_byte(loc, restore ? 0u : 1u) ? 1 : 0;
    }

    int depth(const Identity& id, const Fx& fxid, bool restore) const {
        if (!markers_valid())
            return 0;
        const Fx current = read_fx();
        if (!current.valid || current.post != fxid.post || current.dof != fxid.dof)
            return 0;
        if (restore) {
            if (current.option != 0)
                return 0;
        } else if (current.option == 0) {
            return 0;
        }
        if (!restore && !in_world(id))
            return 0;
        const Fx again = read_fx();
        if (!again.valid || again.post != current.post || again.dof != current.dof ||
            again.option != current.option || g.word(kApp) != id.app)
            return 0;
        return g.write_byte(fxid.post + 29u, restore ? 1u : 0u) ? 1 : 0;
    }

    int radius(const Identity& id, const Fx& fxid, bool restore) const {
        if (!markers_valid())
            return 0;
        const Fx fx = read_fx();
        if (!fx.valid || fx.post != fxid.post || fx.dof != fxid.dof)
            return 0;
        if (!restore && !in_world(id))
            return 0;
        uint8_t bytes[4];
        if (!g.read(fxid.dof + 56u, bytes, 4))
            return 0;
        if (restore && std::memcmp(bytes, kZeroF32, 4) != 0)
            return 0;
        const Fx again = read_fx();
        if (!again.valid || again.post != fx.post || again.dof != fx.dof ||
            again.option != fx.option || g.word(kApp) != id.app)
            return 0;
        return g.write(fxid.dof + 56u, restore ? kHalfF32 : kZeroF32, 4) ? 1 : 0;
    }

    int blur_word(const Identity& id, const Fx& fxid, uint32_t offset,
                  const uint8_t saved[4], bool restore) const {
        if (!markers_valid())
            return 0;
        const Fx fx = read_fx();
        if (!fx.valid || fx.post != fxid.post || fx.dof != fxid.dof)
            return 0;
        if (!restore && !in_world(id))
            return 0;
        uint8_t bytes[4];
        if (!g.read(fxid.post + offset, bytes, 4))
            return 0;
        if (restore && std::memcmp(bytes, kZeroF32, 4) != 0)
            return 0;
        const Fx again = read_fx();
        if (!again.valid || again.post != fx.post || again.dof != fx.dof ||
            again.option != fx.option || g.word(kApp) != id.app)
            return 0;
        return g.write(fxid.post + offset, restore ? saved : kZeroF32, 4) ? 1 : 0;
    }

    int blur_flag(const Identity& id, const Fx& fxid, uint32_t offset,
                  uint8_t saved, bool restore) const {
        if (!markers_valid())
            return 0;
        const Fx fx = read_fx();
        if (!fx.valid || fx.post != fxid.post || fx.dof != fxid.dof)
            return 0;
        if (!restore && !in_world(id))
            return 0;
        uint8_t value = 0;
        if (!g.read(fxid.post + offset, &value, 1))
            return 0;
        if (restore && value != 0)
            return 0;
        const Fx again = read_fx();
        if (!again.valid || again.post != fx.post || again.dof != fx.dof ||
            again.option != fx.option || g.word(kApp) != id.app)
            return 0;
        return g.write_byte(fxid.post + offset, restore ? saved : 0u) ? 1 : 0;
    }

    FollowResult follow(const Identity& id, const Body& body, bool restore,
                        const std::optional<std::string>& expected) {
        if (!markers_valid())
            return FollowResult::Failed;
        const Sample s = sample();
        const std::string phase = stages();
        if (!same(s, id) || !body.valid())
            return FollowResult::Failed;
        if (restore) {
            if (!is_start_or_later(phase))
                return FollowResult::Failed;
        } else {
            if (!expected || phase != *expected || !is_start(phase) || !usable(s, phase))
                return FollowResult::Failed;
        }
        const auto data = actor_clip(s);
        if (!data || data->body != body)
            return FollowResult::Failed;
        const int clip = data->clip;
        const double frame = data->frame;
        const Profile* p = body.profile;
        if (!p)
            return FollowResult::Failed;
        if (!restore && !waiting(*data))
            return FollowResult::Failed;
        const int home = restore ? saved_clip : clip;
        if (home < 0)
            return FollowResult::Failed;
        std::optional<std::pair<int, int>> bounds;
        std::optional<idle::Metadata> meta;
        if (!restore) {
            meta = alternate_metadata(*data);
            if (meta && !idle::alternate(*meta, clip, frame, data->loop == 1))
                meta.reset();
            if (meta)
                bounds = std::pair{meta->first, meta->last};
            else
                bounds = rest_range(body, home);
        } else {
            if (saved_has_idle && saved_idle.slot == home)
                bounds = std::pair{saved_idle.first, saved_idle.last};
            if (!bounds)
                bounds = rest_range(body, home);
        }
        if (!bounds)
            return FollowResult::Failed;
        if (restore && waiting(*data))
            return FollowResult::Ok;
        const bool alternate_restore = restore && saved_has_idle && saved_idle.slot == home &&
                                       saved_idle.field == data->field;
        if (restore && clip != home && clip != 9)
            return alternate_restore ? FollowResult::Expired : FollowResult::Failed;
        const uint32_t model = body.model;
        for (uint32_t index : {199u, 280u, 292u}) {
            const size_t n = index == 292u ? 4u : 1u;
            if (static_cast<uint64_t>(model) + index + n > g.vm_size)
                return FollowResult::Failed;
        }
        if (!restore && static_cast<int>(g.word(model + 196u)) != home)
            return FollowResult::Failed;
        if (!same(sample(), id) || g.word(model) != kModelVtable ||
            g.word(model + 272u) != body.table)
            return FollowResult::Failed;
        if (stages() != phase)
            return FollowResult::Failed;
        if (!restore) {
            saved_pose = frame;
            saved_clip = home;
            saved_loop = data->loop == 1;
            saved_has_idle = meta.has_value();
            if (saved_has_idle)
                saved_idle = *meta;
            else
                saved_idle = {};
        }
        int restore_clip = home;
        double restore_target = saved_pose;
        if (alternate_restore) {
            const bool same_owner_model_shot =
                same(s, id) && data->body == body && data->field == saved_idle.field &&
                g.word(model) == kModelVtable && g.word(model + 272u) == body.table;
            const bool still_owns_private_pose = clip == 9 && data->loop == 0;
            const auto pose = idle::restore_alternate(
                saved_idle, saved_clip, saved_pose, saved_loop,
                same_owner_model_shot, still_owns_private_pose);
            if (!pose)
                return FollowResult::Expired;
            restore_clip = pose->clip;
            restore_target = pose->frame;
        }
        if (!restore) {
            if (!g.write_byte(model + 280u, 0))
                return FollowResult::Failed;
        }
        if ((restore && clip == 9) || !restore) {
            const uint8_t value = restore ? static_cast<uint8_t>(restore_clip) : 9u;
            if (!g.write_byte(model + 199u, value)) {
                if (!restore && static_cast<int>(g.word(model + 196u)) == home)
                    g.write_byte(model + 280u, 1);
                return FollowResult::Failed;
            }
        }
        const auto current = actor_clip(s);
        if (!current || current->body != body)
            return FollowResult::Failed;
        if (!restore && (current->clip != 9 || current->loop != 0))
            return FollowResult::Failed;
        if (restore && current->clip != home)
            return FollowResult::Failed;
        const std::string phase_now = stages();
        if (!restore) {
            if (!is_start(phase_now))
                return FollowResult::Failed;
        } else if (!is_start_or_later(phase_now)) {
            return FollowResult::Failed;
        }
        if (g.word(kApp) != id.app || !ptrs_match(id))
            return FollowResult::Failed;
        if (g.word(model + 272u) != body.table ||
            static_cast<int>(g.word(model + 196u)) != current->clip)
            return FollowResult::Failed;
        double target;
        if (restore) {
            if (alternate_restore)
                target = restore_target;
            else
                target = (clip == 9 && frame >= p->finish) ? static_cast<double>(p->rest)
                                                           : saved_pose;
        } else {
            target = static_cast<double>(p->start) + lead_for(phase);
        }
        const double restore_limit =
            saved_has_idle
                ? std::max(static_cast<double>(std::max(p->gesture1, p->idle1)) + 1.0,
                           static_cast<double>(saved_idle.last) + 1.0)
                : static_cast<double>(std::max(p->gesture1, p->idle1)) + 1.0;
        const bool write_frame =
            (!restore && bounds->first <= current->frame && current->frame <= bounds->second) ||
            (restore && current->frame >= 0.0 && current->frame <= restore_limit);
        if (write_frame) {
            uint8_t cur_bytes[4];
            if (g.read(model + 292u, cur_bytes, 4) &&
                std::memcmp(cur_bytes, f32bytes(current->frame).data(), 4) == 0) {
                if (!g.write(model + 292u, f32bytes(target).data(), 4)) {
                    if (!restore)
                        return FollowResult::Failed;
                }
            }
        }
        if (restore && static_cast<int>(g.word(model + 196u)) == home) {
            if (!g.write_byte(model + 280u, 1))
                return FollowResult::Failed;
        }
        return FollowResult::Ok;
    }

    bool impulse(const Identity& id, const ActorClip& data, double target_frame,
                 const std::string& ph) {
        if (!data.valid || data.clip != 9 || data.loop != 0)
            return false;
        const Profile* p = data.body.profile;
        if (!p)
            return false;
        if (!(p->start <= data.frame && data.frame < target_frame &&
              target_frame <= p->start + 11))
            return false;
        if (!markers_valid())
            return false;
        const uint32_t model = data.body.model;
        if (static_cast<uint64_t>(model) + 296u > g.vm_size)
            return false;
        if (!is_start(ph) || stages() != ph)
            return false;
        const Sample s = sample();
        const auto current = actor_clip(s);
        if (!same(s, id) || !current || !(*current == data))
            return false;
        if (g.word(model + 272u) != data.body.table || g.word(model + 196u) != 9u)
            return false;
        uint8_t cur[4];
        if (!g.read(model + 292u, cur, 4) ||
            std::memcmp(cur, f32bytes(data.frame).data(), 4) != 0)
            return false;
        return g.write(model + 292u, f32bytes(target_frame).data(), 4);
    }
};

struct Follow {
    bool live = false;
    std::optional<bool> restored;
    bool expired = false;
    bool progress = false;
    std::optional<double> start;
    std::optional<double> last;
    Body body{};
    int advances = 0;
    bool released = false;
    std::string note = "Aguardando lanzamiento.";

    void begin(Game& game, const Identity& id, double t, uint32_t bank_mask,
               const std::string& ph) {
        const Sample s = sample();
        if (!same(s, id) || !usable(s, ph))
            return;
        const auto d = actor_clip(s);
        if (!d || !waiting(*d))
            return;
        const Profile* p = d->body.profile;
        if (!p || (bank_mask & (1u << p->index)) == 0)
            return;
        body = d->body;
        start = t;
        live = true;
        const auto result = game.follow(id, body, false, ph);
        const bool ok = result == FollowResult::Ok;
        const auto after = actor_clip(s);
        if (!after || after->body != body || after->clip != 9) {
            if (after && after->body == body && waiting(*after)) {
                live = false;
                start.reset();
            } else {
                close(game, id);
            }
            return;
        }
        if (live) {
            note = "Arremesso acionado: 9.";
            last = after->frame;
            if (!ok || !(p->start <= after->frame && after->frame <= p->start + 8)) {
                close(game, id);
                note = "Reloj de arremesso nao confirmado. " + note;
            }
        }
    }

    void update(Game& game, const Identity& id, const Sample& s, double t,
                const std::string& ph) {
        if (!live)
            return;
        const auto d = actor_clip(s);
        if (d && d->body == body && d->clip == 9 && d->loop == 0) {
            const Profile* p = body.profile;
            if (!last)
                last = d->frame;
            if (d->frame > *last && *last <= p->start + 6 && d->frame >= p->start + 7)
                progress = true;
            if (is_start(ph) && !released) {
                const double target = p->start + lead_for(ph);
                if (d->frame < target) {
                    if (game.impulse(id, *d, target, ph)) {
                        last = target;
                        released = is_flight0(ph);
                    }
                    return;
                }
                if (is_flight0(ph))
                    released = true;
            }
            if (released && is_flight0(ph) && advances < 4 &&
                d->frame >= *last + 0.95 && d->frame < p->start + 11) {
                const double target = std::min(static_cast<double>(p->start + 11),
                                               d->frame + 0.25);
                if (game.impulse(id, *d, target, ph))
                    ++advances;
            }
            last = d->frame;
            if (d->frame >= p->finish)
                close(game, id);
        }
        if (live && (start && t - *start > 4.0 || (d && d->clip != 9)))
            close(game, id);
    }

    void close(Game& game, const Identity& id) {
        if (!live)
            return;
        live = false;
        restored = false;
        expired = false;
        note = "Retorno da pose nao confirmado.";
        const auto result = game.follow(id, body, true, std::nullopt);
        if (result == FollowResult::Expired) {
            restored.reset();
            expired = true;
            note = "Pose temporal expirada.";
            return;
        }
        if (result == FollowResult::Ok) {
            const Sample s = sample();
            if (same(s, id)) {
                const auto d = actor_clip(s);
                if (d && waiting(*d) && d->body == body) {
                    restored = true;
                    note = (progress ? "Relogio passou por impulso." : "Passagem impulso nao confirmada.") +
                           std::string(" Pose de espera restaurada.");
                }
            }
        }
    }
};

struct Facing {
    Identity id;
    uint32_t addr = 0;
    std::vector<uint8_t> base;
    std::vector<uint8_t> last;
    Body body{};
    double delta = 0.0;
    bool done = false;
    bool turned = false;

    explicit Facing(const Identity& identity) : id(identity) {
        addr = identity.app + 32u + 128u + 64u * (identity.actor - 1u);
    }

    bool put(Game&, const std::vector<uint8_t>& old_bytes,
             const std::vector<uint8_t>& new_bytes, bool restore) {
        if (old_bytes.size() != 44 || new_bytes.size() != 44 || !body.valid())
            return false;
        if (base.size() != 64)
            return false;
        if (!markers_valid())
            return false;
        const Sample s = sample();
        if (!same(s, id) || !s.actor || s.actor > s.n)
            return false;
        const auto d = actor_clip(s);
        if (!d || d->body != body)
            return false;
        if (!restore && (d->clip != 9 || d->loop != 0))
            return false;
        const std::string ph = stages();
        if (restore) {
            if (!is_start_or_later(ph))
                return false;
        } else if (!is_early1(ph) && !is_flight0(ph) && !is_flight1(ph)) {
            return false;
        }
        if (!g.vm || addr == 0 || static_cast<uint64_t>(addr) + 64u > g.vm_size ||
            (addr % 16u) != 0)
            return false;
        if (g.word(kApp) != id.app || !id.actor || !ptrs_match(id) ||
            g.byte(id.app + 8927u) != id.actor - 1u)
            return false;
        std::vector<uint8_t> tail;
        if (!g.read_vec(addr + 44u, 20, tail) ||
            std::memcmp(tail.data(), base.data() + 44, 20) != 0)
            return false;
        std::vector<uint8_t> current;
        if (!g.read_vec(addr, 44, current) || current != old_bytes)
            return false;
        return g.write(addr, new_bytes.data(), 44);
    }

    bool ptrs_match(const Identity& other) const {
        std::vector<uint8_t> bytes;
        if (!g.read_vec(other.app + 416u, other.ptrs.size() * 4u, bytes))
            return false;
        for (size_t i = 0; i < other.ptrs.size(); ++i)
            if (be32(bytes.data() + i * 4) != other.ptrs[i])
                return false;
        return true;
    }

    void update(Game& game, const std::string& ph, Follow& f) {
        if (done || !f.live || (!is_early1(ph) && !is_flight0(ph) && !is_flight1(ph)))
            return;
        if (!f.last || !f.body.profile)
            return;
        const double j = *f.last - f.body.profile->start;
        if (base.empty()) {
            if (j > 10)
                return;
            const auto aim = launch_angle(ph);
            if (!aim)
                return;
            std::vector<uint8_t> raw;
            if (!g.read_vec(addr, 64, raw))
                return;
            const auto real_base = heading(raw, 1.0 / 30.0, false);
            std::vector<uint8_t> model_raw;
            if (!g.read_vec(f.body.model + 32u, 64, model_raw))
                return;
            const auto model = heading(model_raw, 1.0 / 30.0, false);
            if (!real_base || !model ||
                std::abs(std::remainder(*real_base - *model, 2.0 * kPi)) > 0.035)
                return;
            for (int k = 0; k < 3; ++k) {
                if (std::abs(f32be(raw.data() + 48 + k * 4)) > 0.001)
                    return;
            }
            const double d = std::remainder(*aim - *real_base, 2.0 * kPi);
            if (std::abs(d) > kPi / 2.0)
                return;
            if (std::abs(d) < 0.15 * kPi / 180.0) {
                if (is_flight0(ph))
                    done = true;
                return;
            }
            base = raw;
            last.assign(raw.begin(), raw.begin() + 44);
            body = f.body;
            delta = d;
        }
        if (f.body != body || j >= 26) {
            close(game);
            return;
        }
        const double u = std::max(0.0, std::min(1.0, (j - 11.0) / 15.0));
        const std::vector<uint8_t> desired =
            oriented(base, delta * (1.0 - u * u * (3.0 - 2.0 * u)));
        std::vector<uint8_t> current;
        if (!g.read_vec(addr, 44, current)) {
            close(game);
            return;
        }
        std::vector<uint8_t> base44(base.begin(), base.begin() + 44);
        if (current != base44 && current != last) {
            done = true;
            return;
        }
        if (current != desired && put(game, current, desired, false)) {
            last = desired;
            turned = true;
        }
    }

    void close(Game& game) {
        if (done)
            return;
        done = true;
        if (!turned)
            return;
        for (int attempt = 0; attempt < 3; ++attempt) {
            std::vector<uint8_t> current;
            if (!g.read_vec(addr, 44, current))
                return;
            std::vector<uint8_t> base44(base.begin(), base.begin() + 44);
            if (current != last || current == base44)
                return;
            if (put(game, current, base44, true))
                return;
        }
        if (same(sample(), id)) {
            std::vector<uint8_t> current;
            if (g.read_vec(addr, 44, current) && current == last)
                arena_log(1, "Retorno da orientacao nao confirmado.");
        }
    }
};

struct Shot {
    Identity id;
    Follow f;
    std::optional<double> begin;
    bool done = false;
    Facing facing;
    bool armed = false;
    std::set<std::string> tried;

    explicit Shot(const Identity& identity) : id(identity), facing(identity) {}

    void step(Game& game, const Sample& s, const std::string& ph, double t,
              uint32_t bank_mask) {
        if (is_start0(ph) || is_early(ph))
            armed = true;
        if (is_flight0(ph) && !begin)
            begin = t;
        if (f.live && is_start(ph) && !tried.count(ph)) {
            const auto d = actor_clip(s);
            if (d && waiting(*d) && d->body == f.body) {
                f.live = false;
                f = Follow();
            }
        }
        if (is_start(ph) && !done && (armed || is_flight0(ph))) {
            if (!f.live && !f.start && bank_mask && (!begin || t - *begin <= 0.35))
                f.begin(game, id, t, bank_mask, ph);
            if (f.live)
                tried.insert(ph);
        }
        if (f.live && is_start_or_later(ph)) {
            f.update(game, id, s, t, ph);
            if (f.live)
                facing.update(game, ph, f);
            else
                facing.close(game);
        }
        if (is_flight0(ph) && !done && (f.live || (begin && t - *begin > 0.35) || !bank_mask)) {
            done = true;
            std::string msg = f.live && f.body.profile ? f.body.profile->name : "gesto nativo";
            if (facing.turned)
                msg += " - direccion de mira";
            if (!f.live)
                msg += " (" + describe_actor(s) + ")";
            arena_log(2, "Voo - P" + std::to_string(s.actor) + " - " + msg);
        }
        if (is_flight1(ph) || is_land(ph) || is_end(ph))
            done = true;
        if (f.expired) {
            arena_log(2, "Pose temporal expirada.");
            f.expired = false;
        } else if (f.restored && !*f.restored) {
            arena_log(1, "Retorno da pose nao confirmado.");
        }
    }

    void close(Game& game) {
        facing.close(game);
        if (f.live) {
            f.close(game, id);
            if (f.expired) {
                arena_log(2, "Pose temporal expirada.");
                f.expired = false;
            } else if (f.restored && !*f.restored) {
                arena_log(1, "Retorno da pose nao confirmado.");
            }
        }
    }
};

std::optional<float> read_f32(uint32_t addr) {
    uint8_t raw[4];
    if (!g.read(addr, raw, sizeof(raw)))
        return std::nullopt;
    const uint32_t bits = be32(raw);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    if (!std::isfinite(value))
        return std::nullopt;
    return value;
}

std::string f32_text(const std::optional<float>& value) {
    if (!value)
        return "?";
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "%.4g", static_cast<double>(*value));
    return buffer;
}

struct ScreenBlurState {
    bool valid = false;
    uint32_t wrapper = 0;
    uint32_t impl = 0;
    uint8_t active = 0;
    uint8_t fading = 0;
    uint8_t reserved = 0;
    std::array<uint8_t, 72> raw{};
};

ScreenBlurState read_screen_blur() {
    ScreenBlurState out;
    const uint32_t wrapper = g.word(kScreenBlurHandle);
    if (!valid_guest_aligned(wrapper))
        return out;
    const uint32_t impl = g.word(wrapper);
    if (!valid_guest_aligned(impl) || g.word(impl) != kScreenBlurVt)
        return out;
    if (!g.read(impl, out.raw.data(), out.raw.size()))
        return out;
    out.valid = true;
    out.wrapper = wrapper;
    out.impl = impl;
    out.active = out.raw[0x44];
    out.fading = out.raw[0x45];
    out.reserved = out.raw[0x46];
    return out;
}

bool stop_screen_blur(const ScreenBlurState& sb) {
    if (!sb.valid || !markers_valid())
        return false;
    if (g.word(kScreenBlurHandle) != sb.wrapper ||
        g.word(sb.wrapper) != sb.impl ||
        g.word(sb.impl) != kScreenBlurVt)
        return false;
    // Mirror CScreenBlur::Stop(): clear active first so UpdateAndDraw exits
    // immediately, then reset interpolation state and mark finished=1 so
    // cutscene scripts polling IsFinished() (+0x45) do not stall.
    if (!g.write_byte(sb.impl + 0x44u, 0u))
        return false;
    static constexpr uint8_t kStoppedParams[36] = {
        0x00, 0x00, 0x00, 0x00, // +0x1C current_alpha = 0.0f
        0x3F, 0x80, 0x00, 0x00, // +0x20 current_scale = 1.0f
        0x00, 0x00, 0x00, 0x00, // +0x24 elapsed = 0.0f
        0x3F, 0x80, 0x00, 0x00, // +0x28 start_alpha = 1.0f
        0x3F, 0x80, 0x00, 0x00, // +0x2C start_scale = 1.0f
        0x00, 0x00, 0x00, 0x00, // +0x30 start_elapsed = 0.0f
        0x3F, 0x80, 0x00, 0x00, // +0x34 target_alpha = 1.0f
        0x3F, 0x80, 0x00, 0x00, // +0x38 target_scale = 1.0f
        0x00, 0x00, 0x00, 0x00, // +0x3C duration = 0.0f
    };
    g.write(sb.impl + 0x1Cu, kStoppedParams, sizeof(kStoppedParams));
    g.write_byte(sb.impl + 0x46u, 0u);
    g.write_byte(sb.impl + 0x45u, 1u);
    return true;
}

std::string post_state_text(const Fx& fx) {
    std::ostringstream out;
    if (!fx.valid) {
        out << "post=invalido";
        return out.str();
    }
    char buffer[256]{};
    std::snprintf(buffer, sizeof(buffer),
                  "post=0x%X dof=0x%X opt=%u mblur=%u",
                  fx.post, fx.dof, static_cast<unsigned>(g.byte(fx.post + 29u)),
                  static_cast<unsigned>(g.byte(fx.post + kPostMotionBlurOffset)));
    out << buffer;
    static constexpr uint32_t kFlagOffsets[] = {
        0x1Cu, 0x1Du, 0x22u, 0x23u, 0x24u, 0x25u,
        0x26u, 0x27u, 0x28u, 0x29u, 0x2Au};
    out << " flags=";
    for (uint32_t offset : kFlagOffsets)
        out << static_cast<unsigned>(g.byte(fx.post + offset));
    out << " dyn=";
    for (uint32_t k = 0; k < 12; ++k) {
        std::snprintf(buffer, sizeof(buffer), "%02X",
                      static_cast<unsigned>(g.byte(fx.post + 0x340u + k)));
        out << buffer;
    }
    out << " cdof[r=" << f32_text(read_f32(fx.dof + 0x38u))
        << " state=" << f32_text(read_f32(fx.dof + 0x0Cu))
        << " focus=" << f32_text(read_f32(fx.dof + 0x1Cu))
        << " a=" << f32_text(read_f32(fx.dof + 0x24u))
        << " b=" << f32_text(read_f32(fx.dof + 0x28u))
        << " c=" << f32_text(read_f32(fx.dof + 0x2Cu))
        << " d=" << f32_text(read_f32(fx.dof + 0x30u))
        << " e=" << f32_text(read_f32(fx.dof + 0x34u))
        << " mode=" << f32_text(read_f32(fx.dof + 0x3Cu)) << "]";
    out << " postdof[c70=" << f32_text(read_f32(fx.post + kPostDofIterationsOffset))
        << " c74=" << f32_text(read_f32(fx.post + kPostDofRadiusOffset))
        << " c60=" << f32_text(read_f32(fx.post + 0xC60u))
        << " c64=" << f32_text(read_f32(fx.post + 0xC64u))
        << " c68=" << f32_text(read_f32(fx.post + 0xC68u))
        << " c6c=" << f32_text(read_f32(fx.post + 0xC6Cu)) << "]";
    const uint32_t orig = g.word(fx.post + 8u);
    const uint32_t fluct = g.word(fx.post + 12u);
    std::snprintf(buffer, sizeof(buffer), " sub[orig=0x%X:0x%X fluct=0x%X:0x%X]",
                  orig, valid_guest_aligned(orig) ? g.word(orig) : 0u, fluct,
                  valid_guest_aligned(fluct) ? g.word(fluct) : 0u);
    out << buffer;
    const ScreenBlurState sb = read_screen_blur();
    if (sb.valid) {
        out << " sb[act=" << static_cast<unsigned>(sb.active)
            << " f45=" << static_cast<unsigned>(sb.fading)
            << " f46=" << static_cast<unsigned>(sb.reserved)
            << " p1=" << f32_text(read_f32(sb.impl + 0x1Cu))
            << " p2=" << f32_text(read_f32(sb.impl + 0x20u))
            << " p3=" << f32_text(read_f32(sb.impl + 0x24u))
            << " p4=" << f32_text(read_f32(sb.impl + 0x28u))
            << " p5=" << f32_text(read_f32(sb.impl + 0x2Cu))
            << " p6=" << f32_text(read_f32(sb.impl + 0x30u))
            << " p7=" << f32_text(read_f32(sb.impl + 0x34u))
            << " p8=" << f32_text(read_f32(sb.impl + 0x38u))
            << " p9=" << f32_text(read_f32(sb.impl + 0x3Cu)) << "]";
    } else {
        out << " sb=none";
    }
    return out.str();
}

struct Arena {
    uint32_t key_app = 0;
    std::vector<uint32_t> key_ptrs;
    Identity id;
    Fx fx{};
    bool radius = false;
    bool depth = false;
    bool visible = false;
    bool motion_blur = false;
    bool dof_iterations = false;
    bool dof_radius_target = false;
    bool screen_blur_suppressed = false;
    bool screen_blur_active = false;
    uint8_t saved_motion = 0;
    uint8_t saved_iterations[4]{};
    uint8_t saved_radius_target[4]{};
    bool saved_motion_set = false;
    bool saved_iterations_set = false;
    bool saved_radius_target_set = false;
    double next_depth = -1.0;
    double next_vis = -1.0;
    double next_radius = -1.0;
    double next_motion = -1.0;
    double next_iterations = -1.0;
    double next_radius_target = -1.0;
    double next_screen_blur = -1.0;
    double last_diag_time = -1.0;
    std::set<uint32_t> logged_radius;
    std::set<uint32_t> logged_motion;
    std::set<uint32_t> logged_iterations;
    std::set<uint32_t> logged_radius_target;
    std::string last_diag;
    uint8_t last_option = 255;

    explicit Arena(const Sample& s) {
        key_app = s.id.app;
        key_ptrs = s.id.ptrs;
        id = s.id;
    }

    void show(Game& game, const Sample& s, double t) {
        if (id.actor != s.actor)
            visible = false;
        id = s.id;
        if (s.actor && !s.vals[0] && !s.vals[2] && t >= next_vis) {
            if (game.visibility(id, false))
                visible = true;
            else
                next_vis = t + 0.01;
        }
    }

    void focus(Game& game, const std::string& ph, double t) {
        const Fx current = read_fx();
        if (!current.valid)
            return;
        if (!fx.valid || current.post != fx.post || current.dof != fx.dof) {
            fx = current;
            radius = false;
            depth = false;
            motion_blur = false;
            dof_iterations = false;
            dof_radius_target = false;
            screen_blur_suppressed = false;
            saved_motion_set = false;
            saved_iterations_set = false;
            saved_radius_target_set = false;
            next_depth = -1.0;
            next_radius = -1.0;
            next_motion = -1.0;
            next_iterations = -1.0;
            next_radius_target = -1.0;
            next_screen_blur = -1.0;
            last_diag.clear();
        }
        uint8_t radius_bytes[4]{};
        const bool have_radius = g.read(fx.dof + 56u, radius_bytes, 4);
        if (have_radius) {
            const uint32_t raw = be32(radius_bytes);
            if (raw != 0) {
                if (logged_radius.size() < 8 && logged_radius.insert(raw).second) {
                    char buffer[96]{};
                    std::snprintf(buffer, sizeof(buffer), "DOF radio observado=0x%08X", raw);
                    arena_log(2, buffer);
                }
                if (t >= next_radius) {
                    if (game.radius(id, fx, false)) {
                        radius = true;
                        std::memcpy(radius_bytes, kZeroF32, 4);
                    } else {
                        next_radius = t + 0.002;
                    }
                }
            }
        }
        if (current.option && t >= next_depth) {
            if (game.depth(id, fx, false))
                depth = true;
            next_depth = t + 0.002;
        }
        if (current.option != last_option) {
            arena_log(2, "DOF option=" + std::to_string(static_cast<unsigned>(current.option)));
            last_option = current.option;
        }
        uint8_t motion = 0;
        if (g.read(fx.post + kPostMotionBlurOffset, &motion, 1) && motion != 0) {
            if (logged_motion.size() < 8 && logged_motion.insert(motion).second) {
                char buffer[96]{};
                std::snprintf(buffer, sizeof(buffer), "Motion blur flag observado=%u", motion);
                arena_log(2, buffer);
            }
            if (t >= next_motion) {
                if (game.blur_flag(id, fx, kPostMotionBlurOffset, saved_motion, false)) {
                    if (!saved_motion_set) {
                        saved_motion = motion;
                        saved_motion_set = true;
                    }
                    motion_blur = true;
                } else {
                    next_motion = t + 0.002;
                }
            }
        }
        for (auto [offset, changed, set, saved, next, logged, label] :
             std::array<std::tuple<uint32_t, bool*, bool*, uint8_t*, double*, std::set<uint32_t>*, const char*>, 2>{{
                 {kPostDofIterationsOffset, &dof_iterations, &saved_iterations_set,
                  saved_iterations, &next_iterations, &logged_iterations, "DOF iteraciones"},
                 {kPostDofRadiusOffset, &dof_radius_target, &saved_radius_target_set,
                  saved_radius_target, &next_radius_target, &logged_radius_target,
                  "DOF radio destino"}}}) {
            uint8_t bytes[4]{};
            if (!g.read(fx.post + offset, bytes, 4) ||
                std::memcmp(bytes, kZeroF32, 4) == 0)
                continue;
            const uint32_t raw = be32(bytes);
            if (logged->size() < 8 && logged->insert(raw).second) {
                char buffer[112]{};
                std::snprintf(buffer, sizeof(buffer), "%s observado=0x%08X", label, raw);
                arena_log(2, buffer);
            }
            if (t < *next)
                continue;
            if (game.blur_word(id, fx, offset, saved, false)) {
                if (!*set) {
                    std::memcpy(saved, bytes, 4);
                    *set = true;
                }
                *changed = true;
            } else {
                *next = t + 0.002;
            }
        }
        if (t >= next_screen_blur) {
            const ScreenBlurState sb = read_screen_blur();
            const bool active = sb.valid && sb.active != 0;
            if (active && !screen_blur_active) {
                arena_log(2, "CScreenBlur activo etapa='" + ph + "' " +
                                 post_state_text(current));
            } else if (!active && screen_blur_active) {
                arena_log(2, "CScreenBlur inactivo etapa='" + ph + "'.");
            }
            screen_blur_active = active;
            if (active) {
                if (stop_screen_blur(sb)) {
                    screen_blur_active = false;
                    if (!screen_blur_suppressed) {
                        arena_log(2, "CScreenBlur desactivado en etapa='" + ph + "'.");
                        screen_blur_suppressed = true;
                    }
                } else {
                    next_screen_blur = t + 0.002;
                }
            } else {
                screen_blur_suppressed = false;
            }
        }
    }

    void diagnose(const std::string& ph, double t, bool force) {
        if (!force && t - last_diag_time < 0.25)
            return;
        const std::string state = post_state_text(read_fx());
        if (!force && state == last_diag) {
            last_diag_time = t;
            return;
        }
        last_diag = state;
        last_diag_time = t;
        arena_log(2, "Blur etapa='" + ph + "' " + state);
    }

    void close(Game& game) {
        std::vector<std::string> failed;
        const auto restore_one = [&](bool changed, int kind) {
            if (!changed)
                return;
            bool broke = false;
            for (int attempt = 0; attempt < 3; ++attempt) {
                if (g.word(kApp) != id.app) {
                    broke = true;
                    break;
                }
                if (kind == 0) {
                    const Sample s = sample();
                    if (!valid_world(s) || s.id != id || s.vals[0] == 0 ||
                        !normally_hidden(stages())) {
                        broke = true;
                        break;
                    }
                    if (game.visibility(id, true)) {
                        broke = true;
                        break;
                    }
                } else {
                    const Fx current = read_fx();
                    if (!current.valid || current.post != fx.post || current.dof != fx.dof) {
                        broke = true;
                        break;
                    }
                    if (kind == 1) {
                        if (current.option || game.depth(id, current, true)) {
                            broke = true;
                            break;
                        }
                    } else {
                        uint8_t bytes[4];
                        const bool read_ok = g.read(current.dof + 56u, bytes, 4);
                        if (!read_ok || std::memcmp(bytes, kZeroF32, 4) != 0 ||
                            game.radius(id, current, true)) {
                            broke = true;
                            break;
                        }
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            if (!broke)
                failed.push_back(kind == 0 ? "modelos" : kind == 1 ? "foco" : "raio");
        };
        const auto restore_word = [&](bool changed, uint32_t offset, const uint8_t saved[4],
                                      const char* name) {
            if (!changed)
                return;
            bool broke = false;
            for (int attempt = 0; attempt < 3; ++attempt) {
                if (g.word(kApp) != id.app) {
                    broke = true;
                    break;
                }
                const Fx current = read_fx();
                if (!current.valid || current.post != fx.post || current.dof != fx.dof) {
                    broke = true;
                    break;
                }
                uint8_t bytes[4]{};
                if (!g.read(current.post + offset, bytes, 4) ||
                    std::memcmp(bytes, kZeroF32, 4) != 0 ||
                    !game.blur_word(id, current, offset, saved, true)) {
                    broke = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            if (!broke)
                failed.push_back(name);
        };
        const auto restore_flag = [&](bool changed, uint32_t offset, uint8_t saved,
                                      const char* name) {
            if (!changed)
                return;
            bool broke = false;
            for (int attempt = 0; attempt < 3; ++attempt) {
                if (g.word(kApp) != id.app) {
                    broke = true;
                    break;
                }
                const Fx current = read_fx();
                if (!current.valid || current.post != fx.post || current.dof != fx.dof) {
                    broke = true;
                    break;
                }
                if (g.byte(current.post + offset) != 0 ||
                    !game.blur_flag(id, current, offset, saved, true)) {
                    broke = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            if (!broke)
                failed.push_back(name);
        };
        restore_one(visible, 0);
        restore_one(radius, 2);
        restore_word(dof_iterations, kPostDofIterationsOffset, saved_iterations, "dof_iter");
        restore_word(dof_radius_target, kPostDofRadiusOffset, saved_radius_target, "dof_dest");
        restore_flag(motion_blur, kPostMotionBlurOffset, saved_motion, "motion_blur");
        restore_one(depth, 1);
        if (!failed.empty()) {
            std::string msg = "Restauracion nao confirmada:";
            for (size_t i = 0; i < failed.size(); ++i) {
                if (i)
                    msg += ",";
                msg += " " + failed[i];
            }
            arena_log(1, msg);
        }
    }
};

void run_session_impl(const RuntimeHost* host, uint32_t bank_mask) {
    g.vm = host->vm_base;
    g.vm_size = host->vm_size;
    g.port_va = host->port_va;
    g.log = host->log;
    Game game;
    std::unique_ptr<Arena> arena;
    std::unique_ptr<Shot> shot;
    std::optional<double> seen;
    bool wait_announced = false;
    std::string last_stage;

    auto release = [&]() {
        if (shot) {
            shot->close(game);
            shot.reset();
        }
        if (arena) {
            arena->close(game);
            arena.reset();
        }
        last_stage.clear();
    };

    auto sleep_ms = [](int ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    };

    for (;;) {
        const double t = std::chrono::duration<double>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count();
        const Sample s = sample();
        if (!valid_world(s)) {
            if (arena && seen && t - *seen > 0.35) {
                release();
                wait_announced = false;
            }
            if (!arena && !wait_announced) {
                wait_announced = true;
                arena_log(2, "Sesion activa - aguardando la arena");
            }
            sleep_ms(arena ? 2 : 8);
            continue;
        }
        if (arena && (arena->key_app != s.id.app || arena->key_ptrs != s.id.ptrs)) {
            if (arena->key_app != s.id.app) {
                release();
            } else {
                if (shot) {
                    shot->close(game);
                    shot.reset();
                }
                arena->key_app = s.id.app;
                arena->key_ptrs = s.id.ptrs;
                arena->visible = false;
            }
        }
        if (arena)
            arena->show(game, s, t);
        const std::string ph = stages();
        if (!arena) {
            if (!recognized(s, ph)) {
                sleep_ms(6);
                continue;
            }
            arena = std::make_unique<Arena>(s);
            arena->show(game, s, t);
            arena_log(2, "Arena activa");
        }
        seen = t;
        const bool stage_changed = ph != last_stage;
        if (stage_changed) {
            last_stage = ph;
            arena_log(2, "Etapa \x27" + ph + "\x27 " + describe_actor(s));
        }
        arena->focus(game, ph, t);
        arena->diagnose(ph, t, stage_changed);
        if (shot && ((s.actor && shot->id != s.id) || is_end(ph) ||
                     (shot->done && (is_early(ph) || is_bridge(ph))))) {
            shot->close(game);
            shot.reset();
        }
        if (s.actor && !shot &&
            (is_early(ph) || is_bridge(ph) || is_principal2_turno26(ph))) {
            shot = std::make_unique<Shot>(s.id);
            arena_log(2, "Preparacion - P" + std::to_string(s.actor) + " etapa=" + ph);
        }
        if (shot && s.id == shot->id && is_flight0(ph) && !shot->begin)
            shot->begin = t;
        if (shot && same(s, shot->id))
            shot->step(game, s, ph, t, bank_mask);
        const bool critical = is_start(ph) || is_early(ph) || is_flight(ph) ||
                              is_bridge(ph) || scope_phase(ph) || has_controle15(ph);
        if (critical)
            std::this_thread::yield();
        else
            sleep_ms(1);
    }
}

} // namespace

void run_session(const RuntimeHost* host, uint32_t bank_mask) {
    run_session_impl(host, bank_mask);
}

} // namespace arena31::runtime