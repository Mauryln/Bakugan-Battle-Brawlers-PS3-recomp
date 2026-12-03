#include "movie_audio.h"
#include "movie_video.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cwchar>
#include <thread>

namespace {
using namespace std::chrono_literals;
std::atomic<unsigned> delivered{0};
std::atomic<bool> holding_audio{false};
unsigned hold_at=0;
MovieAudio* audio_to_hold=nullptr;

void receive_frame()
{
    if (++delivered == hold_at) {
        audio_to_hold->pause(true);
        holding_audio.store(true,std::memory_order_release);
    }
}
}

// Drive the real Media Foundation and WaveOut workers without booting the game.
extern "C" void rsx_d3d12_backend_video_frame(const uint8_t*, uint32_t, uint32_t)
{
    receive_frame();
}

extern "C" void rsx_d3d12_backend_video_frame_timed(const uint8_t*, uint32_t, uint32_t, uint64_t)
{
    receive_frame();
}

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3 || argc > 4)
        return 2;
    const bool skip = std::wcscmp(argv[2], L"skip") == 0;
    const bool hold = std::wcscmp(argv[2], L"hold") == 0;
    if (hold) {
        if (argc != 4)
            return 2;
        hold_at = static_cast<unsigned>(std::wcstoul(argv[3], nullptr, 10));
        if (!hold_at)
            return 2;
    } else if (argc != 3 || (!skip && std::wcscmp(argv[2], L"natural") != 0)) {
        return 2;
    }
    MovieAudio audio;
    audio_to_hold = &audio;
    MovieVideo video;
    VideoFrame format;
    if (video.open(argv[1], format) != 0)
        return 2;
    audio.start(argv[1]);
    video.start(&audio);

    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + 180s;
    bool exercised_hold = false;
    while (Clock::now() < deadline) {
        if (!exercised_hold && holding_audio.load(std::memory_order_acquire)) {
            const auto stats = audio.sync_stats();
            if (stats.finished || stats.played_sec >= stats.submitted_sec)
                return 1;
            const auto release_at = Clock::now() + 150ms;
            do {
                if (video.take_finished()) {
                    std::fprintf(stderr, "premature completion with %.1f ms queued\n",
                                 (stats.submitted_sec - stats.played_sec) * 1000);
                    return 1;
                }
                std::this_thread::sleep_for(2ms);
            } while (Clock::now() < release_at);
            audio.pause(false);
            exercised_hold = true;
            std::puts("natural completion held while audio was paused");
        }
        if (skip && delivered >= 5 && audio.sync_stats().started_output) {
            const auto start = Clock::now();
            video.pause(true);
            audio.stop();
            video.close();
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
            std::printf("skip frames=%u elapsed_ms=%lld\n", delivered.load(), static_cast<long long>(ms.count()));
            return ms < 500ms ? 0 : 1;
        }
        if (video.take_finished()) {
            const auto stats = audio.sync_stats();
            std::printf("natural frames=%u audio_finished=%d played_ms=%.1f submitted_ms=%.1f queued_ms=%.1f\n",
                        delivered.load(), stats.finished, stats.played_sec * 1000, stats.submitted_sec * 1000,
                        (stats.submitted_sec - stats.played_sec) * 1000);
            audio.stop();
            return delivered > 0 && stats.finished && stats.started_output && (!hold || exercised_hold) ? 0 : 1;
        }
        std::this_thread::sleep_for(2ms);
    }
    return 1;
}
