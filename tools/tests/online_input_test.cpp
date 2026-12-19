#include "../../bakugan-recomp/online_input_ipc.h"
#include <process.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <limits>

using namespace online;
using namespace std::chrono_literals;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "IPC %d: %s\n", __LINE__, #x); return 1; } } while (0)

static bool eventually(auto check) {
    auto end = std::chrono::steady_clock::now() + 1s;
    do {
        if (check()) return true;
        std::this_thread::sleep_for(2ms);
    } while (std::chrono::steady_clock::now() < end);
    return false;
}

int main() {
    Route r{1234, 7, 1, 2};
    wire::Frame frame{};
    uint8_t arrival[]{1, Sensors | Vibration};
    Snapshot s;
    uint64_t last = 0;
    size_t n = wire::encode(frame, r, Kind::ControllerAttached, 1, arrival);
    CHECK(n == 34);
    auto accept = [&](size_t count) {
        return wire::receive_input(std::span(frame).first(count), r, last, s);
    };
    for (size_t i = 0; i < n; ++i) CHECK(!accept(i));
    CHECK(!accept(n + 1));
    for (int offset : {0, 4, 5, 6, 7, 8, 16, 20, 28, 32, 33}) {
        auto save = frame[offset];
        frame[offset] = offset == 16 ? 6 : 255;
        CHECK(!accept(n));
        frame[offset] = save;
    }
    CHECK(!last && !s.attached && accept(n) && !accept(n));
    CHECK(s.family == Family::Xbox);
    uint8_t data[24]{};
    CHECK(!wire::encode(frame, r, Kind::ControllerState, 2, frame));
    data[1] = 64;
    for (float value : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                        -1.f, 1024.f, 512.f}) {
        std::memcpy(data + 20, &value, 4);
        n = wire::encode(frame, r, Kind::ControllerState, 2, data);
        CHECK(n == 56 && !accept(n - 1));
        CHECK(accept(n) == (value == 512.f));
    }
    CHECK(last == 2 && s.report.buttons == 0x4000 && s.report.sensors[3] == 512);
    n = wire::encode(frame, r, Kind::ControllerDetached, 3, {});
    CHECK(accept(n) && !s.attached && !s.report.buttons && s.report.lx == 128);
    Server server;
    Ticket ticket;
    for (int fail = 0; fail < 3; ++fail) {
        CHECK(server.start(1, 1, 1, _getpid() + (fail == 1), ticket));
        if (!fail) ticket.key[1] ^= 1;
        if (fail == 2) ++ticket.host_pid;
        Client bad;
        CHECK(!bad.connect(ticket));
        server.stop();
    }
    for (auto family : {Family::PlayStation, Family::Xbox, Family::Nintendo, Family::Generic}) {
        CHECK(server.start(1, 2, 2, _getpid(), ticket));
        {
            Client client;
            CHECK(client.connect(ticket));
            CHECK(client.attach(family, Sensors | Vibration));
            auto pad = Snapshot{}.report;
            pad.buttons = 1;
            pad.rx = 7;
            pad.r2 = 90;
            pad.sensors[2] = 1000;
            CHECK(client.update(pad));
            CHECK(eventually([&] {
                auto v = server.snapshot();
                return v.attached && v.family == family && v.report.buttons == 1 &&
                       v.report.rx == 7 && v.report.r2 == 90 && v.report.sensors[2] == 1000;
            }));
            pad.buttons = 0;
            CHECK(client.update(pad));
            CHECK(eventually([&] { return !server.snapshot().report.buttons; }));
            CHECK(server.sample().report.buttons == 1 && !server.sample().report.buttons);
            Motors motors;
            server.rumble(701, 420);
            CHECK(eventually([&] { return client.feedback(motors) && motors == Motors{701, 420}; }));
            if (family != Family::Generic) {
                if (family == Family::PlayStation) CHECK(client.detach());
                if (family == Family::Xbox) server.stop();
                // Nintendo sends no further states, so the host must expire it.
                CHECK(eventually([&] { return !server.snapshot().attached; }));
                CHECK(eventually([&] { return client.feedback(motors) && motors == Motors{}; }));
            }
        }
        CHECK(eventually([&] { return !server.snapshot().attached; }));
        auto neutral = server.snapshot().report;
        CHECK(!neutral.buttons && neutral.rx == 128 && neutral.r2 == 0);
        server.stop();
    }
    Room room;
    CHECK(start_simulator(room, Family::Nintendo, Source::Probe));
    CHECK(eventually([&] { return room.servers[1].snapshot().report.buttons == 0x4000; }));
    CHECK(!room.actuator_sink(0, 123, 456) && room.actuator_sink(1, 123, 456));
    CHECK(eventually([&] { return room.servers[1].snapshot().report.buttons == 0x6000; }));
    room.stop();
    puts("OnlineInputTest OK");
}
