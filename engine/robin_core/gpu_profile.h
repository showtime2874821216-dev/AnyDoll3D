/* gpu_profile.h: Runtime GPU capability probing & adaptive quality tiers (2K/4K flagship crisp mode). */
#ifndef ROBIN_GPU_PROFILE_H
#define ROBIN_GPU_PROFILE_H

#include <ctype.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum RobinGpuTier {
    ROBIN_GPU_AUTO = 0, ROBIN_GPU_ULTRA = 1, ROBIN_GPU_HIGH = 2,
    ROBIN_GPU_MEDIUM = 3, ROBIN_GPU_LOW = 4
} RobinGpuTier;

typedef struct RobinGpuCaps {
    char vendor[128], renderer[256];
    int max_samples, max_tex_size;
    int has_r11f_rt;
    int has_rgba16f_rt;
    int has_aniso;
    float max_aniso;
    int is_mobile, is_integrated, is_software;
} RobinGpuCaps;

typedef struct RobinGpuProfile {
    RobinGpuTier tier;
    int msaa_samples, use_hdr_f16, shadow_size, shadow_taps, film_radius_px;
    float max_dpr;
} RobinGpuProfile;

static inline int robin_stristr(const char *h, const char *n)
{
    if (!h || !n || !n[0]) return 0;
    size_t nl = strlen(n);
    for (; *h; h++) {
        size_t i = 0;
        while (i < nl && h[i] && tolower((unsigned char)h[i]) == tolower((unsigned char)n[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static inline int robin_has_any(const char *s, const char *const *k)
{
    for (int i = 0; k[i]; i++) if (robin_stristr(s, k[i])) return 1;
    return 0;
}

static inline void robin_gpu_classify(RobinGpuCaps *c)
{
    static const char *const SW[]   = { "swiftshader", "llvmpipe", "software", "basic render", "softpipe", NULL };
    static const char *const MOBR[] = { "adreno", "mali", "immortalis", "maleoon", "powervr", "apple a", "apple gpu", "xclipse", NULL };
    static const char *const MOBV[] = { "huawei", "qualcomm", "arm", NULL };
    static const char *const IGPU[] = { "intel", "uhd", "iris", "vega", "radeon(tm) graphics", "radeon graphics",
                                        "780m", "680m", "890m", "760m", "660m", "880m", "apple m", NULL };
    c->is_software   = robin_has_any(c->renderer, SW);
    c->is_mobile     = robin_has_any(c->renderer, MOBR) || robin_has_any(c->vendor, MOBV);
    c->is_integrated = robin_has_any(c->renderer, IGPU) || robin_stristr(c->vendor, "intel");
}

static inline RobinGpuTier robin_gpu_auto_tier(const RobinGpuCaps *c)
{
    static const char *const FAST[] = { "apple m", "iris", "arc", "780m", "680m", "890m", "760m", "660m", "880m", NULL };
    static const char *const FLAGSHIP_MOB[] = { "adreno (tm) 8", "adreno (tm) 7", "adreno 8", "adreno 7", "immortalis", "xclipse", "apple gpu", NULL };
    static const char *const DGPU[] = { "nvidia", "geforce", "rtx", "gtx", "quadro", "radeon rx", "radeon pro",
                                        "firepro", "arc(tm) a", "arc(tm) b", "arc a", "arc b", NULL };
    int hdr = c->has_r11f_rt || c->has_rgba16f_rt;
    if (c->is_software) return ROBIN_GPU_LOW;
    if (c->is_mobile) {
        if (hdr && c->max_samples >= 4 && c->max_tex_size >= 4096)
            return robin_has_any(c->renderer, FLAGSHIP_MOB) ? ROBIN_GPU_HIGH : ROBIN_GPU_MEDIUM;
        return ROBIN_GPU_LOW;
    }
    if (robin_has_any(c->renderer, DGPU))
        return (hdr && c->max_samples >= 4 && c->max_tex_size >= 4096) ? ROBIN_GPU_ULTRA : ROBIN_GPU_HIGH;
    if (c->is_integrated)
        return robin_has_any(c->renderer, FAST) ? ROBIN_GPU_HIGH : ROBIN_GPU_MEDIUM;
    return ROBIN_GPU_MEDIUM;
}

static inline RobinGpuProfile robin_gpu_build_profile(const RobinGpuCaps *c, RobinGpuTier req)
{
    /* film_radius_px = 0 avoids post-MSAA Gaussian blur; CAS sharpening in resolve delivers crisp 2K/4K detail */
    static const RobinGpuProfile TIER_PRESETS[5] = {
        { ROBIN_GPU_AUTO,   0, 0, 1024,  8, 0, 1.0f },
        { ROBIN_GPU_ULTRA,  4, 1, 4096, 16, 0, 2.0f },
        { ROBIN_GPU_HIGH,   4, 1, 2048, 16, 0, 1.5f },
        { ROBIN_GPU_MEDIUM, 2, 1, 2048,  8, 0, 1.25f },
        { ROBIN_GPU_LOW,    0, 0, 1024,  4, 0, 1.0f }
    };
    RobinGpuTier t = (req == ROBIN_GPU_AUTO) ? robin_gpu_auto_tier(c) : req;
    if (t < ROBIN_GPU_ULTRA || t > ROBIN_GPU_LOW) t = ROBIN_GPU_LOW;
    RobinGpuProfile p = TIER_PRESETS[t];
    if (t == ROBIN_GPU_ULTRA && c->max_samples >= 8 && !c->is_mobile) p.msaa_samples = 8;
    if (c->is_mobile && p.shadow_taps > 8) p.shadow_taps = 8;
    if (!c->has_r11f_rt && !c->has_rgba16f_rt) p.use_hdr_f16 = 0;
    if (p.msaa_samples > c->max_samples) p.msaa_samples = c->max_samples;
    if (p.msaa_samples == 1) p.msaa_samples = 0;
    if (p.shadow_size > c->max_tex_size) p.shadow_size = c->max_tex_size;
    if (p.shadow_size < 512) p.shadow_size = 512;
    return p;
}

static inline const char *robin_gpu_tier_name(RobinGpuTier t)
{
    static const char *const N[5] = { "Auto", "Ultra", "High", "Medium", "Low" };
    return (t >= ROBIN_GPU_AUTO && t <= ROBIN_GPU_LOW) ? N[t] : "Auto";
}

#ifdef __cplusplus
}
#endif
#endif /* ROBIN_GPU_PROFILE_H */
