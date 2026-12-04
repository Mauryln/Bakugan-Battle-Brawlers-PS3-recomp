#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>

// Host audio sink for MP4 AAC tracks. All COM/decoder work stays on its worker.
class MovieAudio {
public:
    struct SyncStats {
        double played_sec = 0.0;
        double submitted_sec = 0.0;
        std::optional<int64_t> first_pts_100ns;
        double start_delay_ms = -1.0;
        bool output_open = false;
        bool started_output = false;
        bool finished = false;

        double track_offset_sec(int64_t video_start_100ns) const {
            return first_pts_100ns ? double(*first_pts_100ns - video_start_100ns) * 1e-7 : 0.0;
        }

        double video_clock_sec(int64_t video_start_100ns) const {
            return played_sec + track_offset_sec(video_start_100ns);
        }
    };

    MovieAudio();
    ~MovieAudio();
    void start(const std::wstring& path);
    void pause(bool value);
    void stop();
    bool finished() const;
    SyncStats sync_stats() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
