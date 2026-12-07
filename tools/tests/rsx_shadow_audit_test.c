#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef uint32_t u32;

#include "shadow_bias_clamp.inc"

static void require(int cond, const char* msg)
{
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", msg);
        exit(1);
    }
}

static int nearf(float a, float b, float eps)
{
    return fabsf(a - b) <= eps;
}

int main(void)
{
    /* Color passes (cmask != 0) or zero slope bias must remain unclamped. */
    require(rsx_shadow_depth_bias_clamp(0xFu, 6000, 4.0f, 300u, 100u) == 0.0f,
            "color pass must not clamp depth bias");
    require(rsx_shadow_depth_bias_clamp(0u, 6000, 0.0f, 300u, 100u) == 0.0f,
            "zero slope bias must stay unclamped");

    /* Depth-only shadow passes scale clamp inversely with shadow map width so
     * normal curved slopes stay acne-free across 720p..4K while grazing spikes
     * are bounded. */
    const float c720  = rsx_shadow_depth_bias_clamp(0u, 6000, 4.0f, 100u, 100u);
    const float c1080 = rsx_shadow_depth_bias_clamp(0u, 6000, 4.0f, 150u, 100u);
    const float c1440 = rsx_shadow_depth_bias_clamp(0u, 6000, 4.0f, 200u, 100u);
    const float c4k   = rsx_shadow_depth_bias_clamp(0u, 6000, 4.0f, 300u, 100u);

    require(c720 > c1080 && c1080 > c1440 && c1440 > c4k,
            "clamp must scale down as shadow map resolution increases");
    require(nearf(c720,  6000.0f / 16777215.0f + 12.0f / 1024.0f, 1e-6f),
            "720p clamp preserves normal 1024x1024 slopes");
    require(nearf(c1080, 6000.0f / 16777215.0f + 12.0f / 1536.0f, 1e-6f),
            "1080p clamp matches 1536x1536 shadow map");
    require(nearf(c1440, 6000.0f / 16777215.0f + 12.0f / 2048.0f, 1e-6f),
            "1440p clamp matches 2048x2048 shadow map");
    require(nearf(c4k,   6000.0f / 16777215.0f + 12.0f / 4096.0f, 1e-6f),
            "4K clamp matches 4096x4096 shadow map");

    /* Slope-only shadow passes (depth_bias == 0) must still clamp grazing spikes. */
    const float slope_only = rsx_shadow_depth_bias_clamp(0u, 0, 4.0f, 300u, 100u);
    require(nearf(slope_only, 12.0f / 4096.0f, 1e-6f),
            "slope-only shadow pass must still be clamped");

    /* Negative slope bias produces a matching negative D3D12 clamp. */
    const float neg = rsx_shadow_depth_bias_clamp(0u, -6000, -4.0f, 300u, 100u);
    require(nearf(neg, -c4k, 1e-6f), "negative slope bias uses negative clamp");

    /* Extreme guest slope values stay bounded at <= 0.02. */
    require(nearf(rsx_shadow_depth_bias_clamp(0u, 6000, 100.0f, 100u, 100u), 0.02f, 1e-6f),
            "extreme slope bias hits safety ceiling");

    puts("PASS: shadow depth bias clamp scales cleanly across 720p..4K and slope-only passes");
    return 0;
}
