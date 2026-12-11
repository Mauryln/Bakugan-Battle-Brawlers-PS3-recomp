#include "movie_video.h"
#include "movie_audio.h"
#include <windows.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <string_view>
#include <thread>

extern "C" void rsx_d3d12_backend_video_frame(const uint8_t*, uint32_t, uint32_t);
extern "C" void rsx_d3d12_backend_video_frame_timed(const uint8_t*, uint32_t, uint32_t, uint64_t);

namespace {
bool av_sync_debug()
{
    static const bool enabled=[] {
        const char* e=std::getenv("BAKUGAN_AV_SYNC_DEBUG");
        const std::string_view mode=e ? e : "";
        return !mode.empty() && mode!="0" && mode!="3d";
    }();
    return enabled;
}

std::atomic<uint64_t> next_frame_tag{0};

double qpc_ms()
{
    static const double scale=[] {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        return 1000.0 / double(frequency.QuadPart);
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return double(now.QuadPart) * scale;
}

void trace_movie(const char* event, uint64_t tag, unsigned frame, double event_ms,
                 int64_t video_start, int64_t video_pts, const MovieAudio* probe)
{
    const auto a=probe ? probe->sync_stats() : MovieAudio::SyncStats{};
    const double audio_qpc_ms=qpc_ms();
    const double v_ms=double(video_pts-video_start)*1e-4;
    const double audio_ms=a.started_output && a.first_pts_100ns
        ? a.video_clock_sec(video_start)*1000.0 : std::numeric_limits<double>::quiet_NaN();
    fprintf(stderr,
            "[AVSYNC][MOVIE-%s] tag=%llu frame=%u qpc_ms=%.3f qpc_audio_ms=%.3f "
            "v_start_ms=%.3f v_ms=%.3f a_offset_ms=%.3f a_ms=%.3f drift_a_minus_v_ms=%.3f "
            "a_played_ms=%.3f a_submitted_ms=%.3f a_queued_ms=%.3f a_finished=%d\n",
            event, static_cast<unsigned long long>(tag), frame, event_ms, audio_qpc_ms,
            video_start*1e-4, v_ms, a.track_offset_sec(video_start)*1000.0, audio_ms, audio_ms-v_ms,
            a.played_sec*1000.0, a.submitted_sec*1000.0,
            (a.submitted_sec-a.played_sec)*1000.0, a.finished);
}
} // namespace

struct MovieVideo::Impl {
    using Clock = std::chrono::steady_clock;
    mutable std::mutex mutex;
    std::condition_variable changed;
    std::thread thread;
    bool stop=false, ready=false, playing=false, paused=false, finished=false;
    int32_t error=0;
    uint32_t width=0, height=0;
    unsigned delivered=0;
    Clock::time_point started, paused_at;
    const MovieAudio* audio_probe=nullptr;

    void run(std::wstring path)
    {
        // Construct, use and release MF/COM on this single worker thread.
        VideoDecoder decoder;
        VideoFrame frame;
        bool eof=false;
        int32_t rc=decoder.open(path.c_str());
        if (!rc) rc=decoder.read(frame,eof);
        {
            std::lock_guard lock(mutex);
            error=rc ? rc : eof ? (int32_t)0x80610702u : 0;
            width=frame.width; height=frame.height;
            ready=true;
        }
        changed.notify_all();
        if (rc || eof) return;
        const int64_t first_pts=frame.pts_100ns;
        const bool trace=av_sync_debug();
        for (;;) {
            if (delivered == 0) {
                const MovieAudio* startup_probe=nullptr;
                {
                    std::unique_lock lock(mutex);
                    changed.wait(lock,[&]{ return stop || (playing && !paused); });
                    if (stop) return;
                    startup_probe=audio_probe;
                }
                if (startup_probe) {
                    const auto wait_deadline=Clock::now()+std::chrono::milliseconds(200);
                    for (;;) {
                        const MovieAudio::SyncStats a=startup_probe->sync_stats();
                        if (a.started_output || a.finished || Clock::now()>=wait_deadline)
                            break;
                        std::unique_lock lock(mutex);
                        changed.wait_for(lock,std::chrono::milliseconds(2),[&]{ return stop || paused || !playing; });
                        if (stop) return;
                        if (paused || !playing) {
                            changed.wait(lock,[&]{ return stop || (playing && !paused); });
                            if (stop) return;
                        }
                        startup_probe=audio_probe;
                        if (!startup_probe) break;
                    }
                }
            } else {
                const double v_pts_sec=double(frame.pts_100ns-first_pts)*1e-7;
                for (;;) {
                    const MovieAudio* sync_probe=nullptr;
                    Clock::time_point base_started{};
                    {
                        std::unique_lock lock(mutex);
                        changed.wait(lock,[&]{ return stop || (playing && !paused); });
                        if (stop) return;
                        sync_probe=audio_probe;
                        base_started=started;
                    }
                    MovieAudio::SyncStats a{};
                    if (sync_probe) a=sync_probe->sync_stats();
                    if (sync_probe && a.output_open && a.played_sec>0.0) {
                        const double audio_sec=a.video_clock_sec(first_pts);
                        {
                            std::lock_guard lock(mutex);
                            if (!paused && playing) {
                                started=Clock::now()-std::chrono::duration_cast<Clock::duration>(
                                    std::chrono::duration<double>(audio_sec));
                            }
                        }
                        const double remain_sec=v_pts_sec-audio_sec;
                        if (remain_sec<=0.002) break;
                        const double slice_sec=remain_sec<0.010 ? remain_sec : 0.010;
                        const auto wait_dur=std::chrono::duration_cast<Clock::duration>(
                            std::chrono::duration<double>(slice_sec));
                        std::unique_lock lock(mutex);
                        changed.wait_for(lock,wait_dur,[&]{ return stop || paused || !playing; });
                        if (stop) return;
                    } else {
                        // Fall back to steady_clock when audio is absent, paused, or finished.
                        const auto due=base_started+std::chrono::nanoseconds((frame.pts_100ns-first_pts)*100);
                        const auto now=Clock::now();
                        if (now>=due) break;
                        const bool wait_audio=(sync_probe!=nullptr && !a.finished);
                        const auto slice_end=now+std::chrono::milliseconds(10);
                        const auto target=(wait_audio && slice_end<due) ? slice_end : due;
                        std::unique_lock lock(mutex);
                        changed.wait_until(lock,target,[&]{ return stop || paused || !playing; });
                        if (stop) return;
                    }
                }
            }
            const auto pts=frame.pts_100ns;
            const uint64_t tag=trace ? ++next_frame_tag : 0;
            double submit_ms=0.0;
            const MovieAudio* probe=nullptr;
            {
                std::unique_lock lock(mutex);
                changed.wait(lock,[&]{ return stop || (playing && !paused); });
                if (stop) return;
                if (delivered==0) started=Clock::now();
                if (trace) {
                    probe=audio_probe;
                    submit_ms=qpc_ms();
                    rsx_d3d12_backend_video_frame_timed(frame.pixels.data(),frame.width,frame.height,tag);
                } else {
                    rsx_d3d12_backend_video_frame(frame.pixels.data(),frame.width,frame.height);
                }
                ++delivered;
            }
            if (trace)
                trace_movie("SUBMIT",tag,delivered,submit_ms,first_pts,pts,probe);
            rc=decoder.read(frame,eof);
            if (rc || eof) {
                if (trace)
                    trace_movie(rc ? "DECODE-ERROR" : "VIDEO-EOF",tag,delivered,qpc_ms(),first_pts,pts,probe);
                std::lock_guard lock(mutex);
                if (!stop) {
                    error=rc; finished=true; playing=false;
                    fprintf(stderr,"[video] end frames=%u error=%08X (native clock)\n",delivered,(uint32_t)rc);
                }
                return;
            }
        }
    }
};

MovieVideo::MovieVideo() : impl_(std::make_unique<Impl>()) {}
MovieVideo::~MovieVideo() { close(); }
int32_t MovieVideo::open(const std::wstring& path, VideoFrame& format)
{
    close();
    {
        std::lock_guard lock(impl_->mutex);
        impl_->stop=impl_->ready=impl_->playing=impl_->paused=impl_->finished=false;
        impl_->error=0; impl_->delivered=0;
    }
    impl_->thread=std::thread([this,path]{ impl_->run(path); });
    std::unique_lock lock(impl_->mutex);
    impl_->changed.wait(lock,[&]{ return impl_->ready; });
    format={}; format.width=impl_->width; format.height=impl_->height;
    return impl_->error;
}
void MovieVideo::start(const MovieAudio* audio_probe)
{
    std::lock_guard lock(impl_->mutex);
    impl_->started=Impl::Clock::now();
    impl_->audio_probe=audio_probe;
    impl_->playing=true; impl_->paused=false;
    impl_->changed.notify_all();
}
void MovieVideo::pause(bool value)
{
    std::lock_guard lock(impl_->mutex);
    if (value && !impl_->paused) impl_->paused_at=Impl::Clock::now();
    if (!value && impl_->paused) impl_->started+=Impl::Clock::now()-impl_->paused_at;
    impl_->paused=value;
    impl_->changed.notify_all();
}
void MovieVideo::close()
{
    {
        std::lock_guard lock(impl_->mutex);
        impl_->stop=true;
        impl_->changed.notify_all();
    }
    if (impl_->thread.joinable()) impl_->thread.join();
    impl_->audio_probe=nullptr;
}
bool MovieVideo::take_finished()
{
    std::lock_guard lock(impl_->mutex);
    if (!impl_->finished)
        return false;
    // The SAIL completion callback releases the video plane and stops audio.
    // Keep the last frame available until WaveOut returns its queued buffers.
    if (!impl_->error && impl_->audio_probe && !impl_->audio_probe->finished())
        return false;
    impl_->finished=false;
    return true;
}
unsigned MovieVideo::frames() const
{
    std::lock_guard lock(impl_->mutex);
    return impl_->delivered;
}
