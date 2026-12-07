#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "FAIL: %s (line %d)\n", #expr, __LINE__); exit(1); } } while (0)

#include "audio_host_stall.inc"

int main(void)
{
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    const LONGLONG qf = freq.QuadPart;

    /* Idle: never holds. */
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    CHECK(!audio_host_stall_holding(now.QuadPart, qf));

    /* Short stall (< 33.3 ms): does not hold. */
    cellAudioHostStallBegin();
    const LONGLONG start = InterlockedCompareExchange64(&s_host_stall_start_qpc, 0, 0);
    CHECK(start > 0);
    CHECK(!audio_host_stall_holding(start + qf / 100, qf)); /* 10 ms */

    /* Long stall (>= 33.3 ms): holds guest audio progression. */
    CHECK(audio_host_stall_holding(start + qf / 30, qf));       /* 33.3 ms */
    CHECK(audio_host_stall_holding(start + qf / 2, qf));        /* 500 ms */

    /* Safety cap (>= 10 s): releases hold so audio cannot freeze forever. */
    CHECK(!audio_host_stall_holding(start + qf * 10, qf));

    /* Nested stalls stay held until the outermost End. */
    cellAudioHostStallBegin();
    cellAudioHostStallEnd();
    CHECK(audio_host_stall_holding(start + qf / 2, qf));

    /* Outermost End releases hold immediately. */
    cellAudioHostStallEnd();
    CHECK(!audio_host_stall_holding(start + qf / 2, qf));

    puts("PASS: cellAudio host-stall guard holds >= 33.3 ms stalls, nests safely, and caps at 10 s");
    return 0;
}
