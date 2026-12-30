/* uni_motion_lib.c: Pure-C11 loader & sampler for baked Robin authored motions ("UMO1"). */
#include "uni_motion_lib.h"
#include "uni_math.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void assign_label(const char *name, char *dst, size_t cap) {
    static const struct { const char *key; const char *label; } LABELS[] = {
        { "Gal_Idle",               "灵动自然待机" },
        { "Idle_Loop",              "日常呼吸待机" },
        { "MC_Stand_Idle01_Loop",   "优雅站姿待机" },
        { "Idle_AFK_Loop",          "休闲轻舞待机" },
        { "UI_MainPage_01",         "主页优雅站姿" },
        { "UI_CharSel_Loop",        "展示台站姿" },
        { "Gal_Happy_Loop",         "开心微笑回应" },
        { "Gal_Shy_Loop",           "害羞低头轻晃" },
        { "Gal_Surprise_Loop",      "惊讶可爱回应" },
        { "Gal_Think_Loop",         "托腮思考姿态" },
        { "MC_Stand_Think_Loop",    "静思优雅站姿" },
        { "Gacha_Loop_02",          "舞台歌唱律动" },
        { "Gacha_Loop",             "星光舞台待机" },
        { "UI_Skill",               "技能展示姿态" },
        { "UI_Detail",              "细节欣赏姿态" },
        { "UI_Equipment",           "装备展示姿态" },
        { "Idle_AFK",               "轻盈舒展动作" },
        { "QuestStart",             "出发致意动作" },
        { "SwitchIn_Normal",        "轻盈切入登场" },
        { "HSRTactic_SpecialSkill", "终结技华丽演出" },
        { "Gacha_Start",            "抽卡优雅登场" },
        { "UI_CharSel_Start",       "角色亮相转身" },
    };
    for (size_t i = 0; i < sizeof(LABELS) / sizeof(LABELS[0]); i++) {
        if (strcmp(name, LABELS[i].key) == 0) {
            snprintf(dst, cap, "%s", LABELS[i].label);
            return;
        }
    }
    snprintf(dst, cap, "%s", name);
}

void uni_motion_lib_free(UniMotionLib *lib) {
    if (!lib) return;
    free(lib->raw);
    free(lib->clips);
    memset(lib, 0, sizeof *lib);
}

int uni_motion_lib_load_mem(UniMotionLib *lib, const uint8_t *buf, size_t len) {
    if (!lib || !buf || len < 8 || memcmp(buf, "UMO1", 4) != 0) return -1;
    uni_motion_lib_free(lib);

    lib->raw = malloc(len);
    if (!lib->raw) return -1;
    memcpy(lib->raw, buf, len);
    lib->raw_size = len;

    uint32_t nc = 0;
    memcpy(&nc, lib->raw + 4, 4);
    if (nc == 0 || nc > 128) { uni_motion_lib_free(lib); return -1; }

    lib->clips = calloc(nc, sizeof(UniMotionClip));
    if (!lib->clips) { uni_motion_lib_free(lib); return -1; }

    size_t pos = 8;
    for (uint32_t i = 0; i < nc; i++) {
        if (pos + 60 > len) { uni_motion_lib_free(lib); return -1; }
        UniMotionClip *c = &lib->clips[i];
        memcpy(c->name, lib->raw + pos, 48);
        c->name[47] = '\0';
        assign_label(c->name, c->label, sizeof c->label);
        pos += 48;
        memcpy(&c->flags, lib->raw + pos, 4); pos += 4;
        memcpy(&c->n_frames, lib->raw + pos, 4); pos += 4;
        memcpy(&c->slot_mask, lib->raw + pos, 4); pos += 4;
        if (c->n_frames < 2 || c->n_frames > 100000) { uni_motion_lib_free(lib); return -1; }

        for (int s = 0; s < UNI_H_COUNT && s < 32; s++) {
            if (c->slot_mask & (1u << s)) {
                size_t bytes = (size_t)c->n_frames * 4 * sizeof(float);
                if (pos + bytes > len) { uni_motion_lib_free(lib); return -1; }
                c->slot_q[s] = (const float *)(lib->raw + pos);
                pos += bytes;
            }
        }
        size_t pbytes = (size_t)c->n_frames * 3 * sizeof(float);
        if (pos + pbytes > len) { uni_motion_lib_free(lib); return -1; }
        c->hips_pos = (const float *)(lib->raw + pos);
        pos += pbytes;
    }
    lib->n_clips = nc;
    return 0;
}

int uni_motion_lib_load_file(UniMotionLib *lib, const char *path) {
    if (!lib || !path || !path[0]) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 8 || sz > 32 * 1024 * 1024) { fclose(f); return -1; }
    uint8_t *buf = malloc((size_t)sz);
    if (!buf) { fclose(f); return -1; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) { free(buf); return -1; }
    int rc = uni_motion_lib_load_mem(lib, buf, (size_t)sz);
    free(buf);
    return rc;
}

int uni_motion_lib_count(const UniMotionLib *lib) {
    return lib ? (int)lib->n_clips : 0;
}

const char *uni_motion_lib_label(const UniMotionLib *lib, int idx) {
    if (!lib || idx < 0 || (uint32_t)idx >= lib->n_clips) return "";
    return lib->clips[idx].label;
}

int uni_motion_lib_find(const UniMotionLib *lib, const char *substr) {
    if (!lib || !substr || !substr[0]) return -1;
    for (uint32_t i = 0; i < lib->n_clips; i++) {
        if (strstr(lib->clips[i].name, substr)) return (int)i;
    }
    return -1;
}

double uni_motion_lib_duration(const UniMotionLib *lib, int idx) {
    if (!lib || idx < 0 || (uint32_t)idx >= lib->n_clips) return 0.0;
    return (double)(lib->clips[idx].n_frames - 1) / 30.0;
}

int uni_motion_lib_is_loop(const UniMotionLib *lib, int idx) {
    if (!lib || idx < 0 || (uint32_t)idx >= lib->n_clips) return 0;
    return (lib->clips[idx].flags & 1u) != 0;
}

int uni_motion_lib_sample(const UniMotionLib *lib, int clip_idx, double time_sec, int force_loop,
                          float out_q[UNI_H_COUNT][4], uint8_t out_has[UNI_H_COUNT], float out_hips_pos[3]) {
    if (!lib || clip_idx < 0 || (uint32_t)clip_idx >= lib->n_clips) return 0;
    const UniMotionClip *c = &lib->clips[clip_idx];
    uint32_t nf = c->n_frames;
    double dur = (double)(nf - 1) / 30.0;
    if (dur <= 1e-6) return 0;

    int loop = force_loop || ((c->flags & 1u) != 0);
    double t = time_sec;
    if (t < 0.0) t = 0.0;
    if (loop) t = fmod(t, dur);
    else if (t > dur) t = dur;

    double fpos = t * 30.0;
    uint32_t f0 = (uint32_t)fpos;
    if (f0 >= nf - 1) f0 = nf - 2;
    uint32_t f1 = f0 + 1;
    float frac = (float)(fpos - (double)f0);
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;

    for (int s = 0; s < UNI_H_COUNT; s++) {
        if (c->slot_q[s]) {
            const float *q0 = c->slot_q[s] + 4 * (size_t)f0;
            const float *q1 = c->slot_q[s] + 4 * (size_t)f1;
            float dot = q0[0]*q1[0] + q0[1]*q1[1] + q0[2]*q1[2] + q0[3]*q1[3];
            float sgn = dot < 0.0f ? -1.0f : 1.0f;
            float r[4] = {
                q0[0] + (q1[0] * sgn - q0[0]) * frac,
                q0[1] + (q1[1] * sgn - q0[1]) * frac,
                q0[2] + (q1[2] * sgn - q0[2]) * frac,
                q0[3] + (q1[3] * sgn - q0[3]) * frac
            };
            um_q_norm(r);
            memcpy(out_q[s], r, 16);
            out_has[s] = 1;
        } else {
            um_q_id(out_q[s]);
            out_has[s] = 0;
        }
    }
    if (c->hips_pos) {
        const float *p0 = c->hips_pos + 3 * (size_t)f0;
        const float *p1 = c->hips_pos + 3 * (size_t)f1;
        out_hips_pos[0] = p0[0] + (p1[0] - p0[0]) * frac;
        out_hips_pos[1] = p0[1] + (p1[1] - p0[1]) * frac;
        out_hips_pos[2] = p0[2] + (p1[2] - p0[2]) * frac;
    } else {
        out_hips_pos[0] = out_hips_pos[1] = out_hips_pos[2] = 0.0f;
    }
    return 1;
}
