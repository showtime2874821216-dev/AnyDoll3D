/* vmd_loader.c: Pure-C11 zero-dependency MMD Vocaloid Motion Data (.vmd) parser + Shift-JIS bone mapper. */
#include "vmd_loader.h"
#include "uni_math.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_err(char *err, size_t n, const char *msg) {
    if (err && n) snprintf(err, n, "%s", msg ? msg : "");
}

/* Exact Shift-JIS byte sequences for standard MMD Japanese bone names (zero external encoding lib needed!) */
typedef struct SjisBoneMap {
    UniHumanBone slot;
    const uint8_t bytes[16];
    uint8_t len;
} SjisBoneMap;

static const SjisBoneMap SJIS_BONES[] = {
    { UNI_H_HIPS,        {0x83,0x5A,0x83,0x93,0x83,0x5E,0x81,0x5B}, 8 }, /* センター */
    { UNI_H_HIPS,        {0x83,0x4F,0x83,0x8B,0x81,0x5B,0x83,0x75}, 8 }, /* グルーブ */
    { UNI_H_HIPS,        {0x8D,0x98}, 2 },                               /* 腰 */
    { UNI_H_SPINE,       {0x8F,0xE3,0x94,0xBC,0x90,0x67}, 6 },           /* 上半身 */
    { UNI_H_CHEST,       {0x8F,0xE3,0x94,0xBC,0x90,0x67,0x32}, 7 },      /* 上半身2 */
    { UNI_H_NECK,        {0x8E,0xF1}, 2 },                               /* 首 */
    { UNI_H_HEAD,        {0x93,0xAA}, 2 },                               /* 頭 */
    { UNI_H_LEFT_EYE,    {0x8D,0xB6,0x96,0xDA}, 4 },                     /* 左目 */
    { UNI_H_RIGHT_EYE,   {0x89,0x45,0x96,0xDA}, 4 },                     /* 右目 */
    { UNI_H_L_SHOULDER,  {0x8D,0xB6,0x8C,0xA8}, 4 },                     /* 左肩 */
    { UNI_H_L_UPPER_ARM, {0x8D,0xB6,0x98,0x72}, 4 },                     /* 左腕 */
    { UNI_H_L_LOWER_ARM, {0x8D,0xB6,0x82,0xD0,0x82,0xB6}, 6 },           /* 左ひじ */
    { UNI_H_L_HAND,      {0x8D,0xB6,0x8E,0xE8,0x8E,0xF1}, 6 },           /* 左手首 */
    { UNI_H_R_SHOULDER,  {0x89,0x45,0x8C,0xA8}, 4 },                     /* 右肩 */
    { UNI_H_R_UPPER_ARM, {0x89,0x45,0x98,0x72}, 4 },                     /* 右腕 */
    { UNI_H_R_LOWER_ARM, {0x89,0x45,0x82,0xD0,0x82,0xB6}, 6 },           /* 右ひじ */
    { UNI_H_R_HAND,      {0x89,0x45,0x8E,0xE8,0x8E,0xF1}, 6 },           /* 右手首 */
    { UNI_H_L_UPPER_LEG, {0x8D,0xB6,0x91,0xAB}, 4 },                     /* 左足 */
    { UNI_H_L_LOWER_LEG, {0x8D,0xB6,0x82,0xD0,0x82,0xB4}, 6 },           /* 左ひざ */
    { UNI_H_L_FOOT,      {0x8D,0xB6,0x91,0xAB,0x8E,0xF1}, 6 },           /* 左足首 */
    { UNI_H_R_UPPER_LEG, {0x89,0x45,0x91,0xAB}, 4 },                     /* 右足 */
    { UNI_H_R_LOWER_LEG, {0x89,0x45,0x82,0xD0,0x82,0xB4}, 6 },           /* 右ひざ */
    { UNI_H_R_FOOT,      {0x89,0x45,0x91,0xAB,0x8E,0xF1}, 6 },           /* 右足首 */
};

typedef struct SjisMorphMap {
    UniExprSlot slot;
    const uint8_t bytes[16];
    uint8_t len;
} SjisMorphMap;

static const SjisMorphMap SJIS_MORPHS[] = {
    { UNI_E_BLINK,     {0x82,0xDC,0x82,0xCE,0x82,0xBD,0x82,0xAB}, 8 }, /* まばたき */
    { UNI_E_HAPPY,     {0x8F,0xCE,0x82,0xA2}, 4 },                     /* 笑い */
    { UNI_E_HAPPY,     {0x82,0xC9,0x82,0xB1,0x82,0xE8}, 6 },           /* にこり */
    { UNI_E_BLINK_L,   {0x83,0x45,0x83,0x42,0x83,0x93,0x83,0x4E}, 8 }, /* ウィンク */
    { UNI_E_ANGRY,     {0x93,0x7B,0x82,0xE8}, 4 },                     /* 怒り */
    { UNI_E_SAD,       {0x8D,0xA2,0x82,0xE9}, 4 },                     /* 困る */
    { UNI_E_SURPRISED, {0x82,0xD1,0x82,0xC1,0x82,0xAD,0x82,0xE8}, 8 }, /* びっくり */
    { UNI_E_AA,        {0x82,0xA0}, 2 },                               /* あ */
    { UNI_E_IH,        {0x82,0xA2}, 2 },                               /* い */
    { UNI_E_OU,        {0x82,0xA4}, 2 },                               /* う */
    { UNI_E_EE,        {0x82,0xA6}, 2 },                               /* え */
    { UNI_E_OH,        {0x82,0xA8}, 2 },                               /* お */
};

static int match_sjis_bone(const uint8_t raw[15]) {
    size_t n = 0;
    while (n < 15 && raw[n] != 0) n++;
    for (size_t i = 0; i < sizeof(SJIS_BONES) / sizeof(SJIS_BONES[0]); i++) {
        if (n == SJIS_BONES[i].len && memcmp(raw, SJIS_BONES[i].bytes, n) == 0)
            return (int)SJIS_BONES[i].slot;
    }
    /* Also allow ASCII/UTF-8 bone names inside custom VMD files */
    char s[16]; memcpy(s, raw, n); s[n] = '\0';
    if (strcmp(s, "hips") == 0 || strcmp(s, "center") == 0) return UNI_H_HIPS;
    if (strcmp(s, "spine") == 0 || strcmp(s, "upperBody") == 0) return UNI_H_SPINE;
    if (strcmp(s, "chest") == 0 || strcmp(s, "upperBody2") == 0) return UNI_H_CHEST;
    if (strcmp(s, "neck") == 0) return UNI_H_NECK;
    if (strcmp(s, "head") == 0) return UNI_H_HEAD;
    return -1;
}

static int match_sjis_morph(const uint8_t raw[15]) {
    size_t n = 0;
    while (n < 15 && raw[n] != 0) n++;
    for (size_t i = 0; i < sizeof(SJIS_MORPHS) / sizeof(SJIS_MORPHS[0]); i++) {
        if (n == SJIS_MORPHS[i].len && memcmp(raw, SJIS_MORPHS[i].bytes, n) == 0)
            return (int)SJIS_MORPHS[i].slot;
    }
    return -1;
}

static int cmp_bkey(const void *a, const void *b) {
    uint32_t fa = ((const VmdBoneKey *)a)->frame;
    uint32_t fb = ((const VmdBoneKey *)b)->frame;
    return (fa > fb) - (fa < fb);
}

static int cmp_mkey(const void *a, const void *b) {
    uint32_t fa = ((const VmdMorphKey *)a)->frame;
    uint32_t fb = ((const VmdMorphKey *)b)->frame;
    return (fa > fb) - (fa < fb);
}

void vmd_free(VmdMotion *v) {
    if (!v) return;
    for (int i = 0; i < UNI_H_COUNT; i++) free(v->bones[i].keys);
    for (int i = 0; i < UNI_E_COUNT; i++) free(v->morphs[i].keys);
    memset(v, 0, sizeof *v);
}

int vmd_load_mem(VmdMotion *v, const uint8_t *buf, size_t len, char *err, size_t errlen) {
    memset(v, 0, sizeof *v);
    if (!buf || len < 54) { set_err(err, errlen, "VMD file too small"); return -1; }
    if (memcmp(buf, "Vocaloid Motion Data 0002", 25) != 0 &&
        memcmp(buf, "Vocaloid Motion Data file", 25) != 0) {
        set_err(err, errlen, "not a valid MMD .vmd motion file");
        return -1;
    }
    int is_v2 = (buf[21] == '0');
    size_t pos = is_v2 ? 50 : 40; /* 30B header + 20B (v2) or 10B (v1) model name */
    snprintf(v->name, sizeof v->name, "VMD Motion");

    if (pos + 4 > len) { set_err(err, errlen, "truncated VMD bone count"); return -1; }
    uint32_t nb = 0; memcpy(&nb, buf + pos, 4); pos += 4;
    if (nb > 2000000u || (uint64_t)nb * 111ull > len - pos) {
        set_err(err, errlen, "corrupt VMD bone keyframe section");
        return -1;
    }

    for (uint32_t i = 0; i < nb; i++, pos += 111) {
        const uint8_t *rec = buf + pos;
        int slot = match_sjis_bone(rec);
        if (slot < 0) continue;
        uint32_t frame = 0;
        float px, py, pz, qx, qy, qz, qw;
        memcpy(&frame, rec + 15, 4);
        memcpy(&px, rec + 19, 4); memcpy(&py, rec + 23, 4); memcpy(&pz, rec + 27, 4);
        memcpy(&qx, rec + 31, 4); memcpy(&qy, rec + 35, 4); memcpy(&qz, rec + 39, 4); memcpy(&qw, rec + 43, 4);
        if (frame > v->max_frame) v->max_frame = frame;

        VmdBoneTrack *tr = &v->bones[slot];
        if (tr->count >= tr->cap) {
            uint32_t nc = tr->cap ? tr->cap * 2 : 64;
            VmdBoneKey *nk = realloc(tr->keys, nc * sizeof(VmdBoneKey));
            if (!nk) { vmd_free(v); set_err(err, errlen, "OOM VMD bones"); return -1; }
            tr->keys = nk; tr->cap = nc;
        }
        VmdBoneKey *k = &tr->keys[tr->count++];
        k->frame = frame;
        /* MMD unit -> ~0.08m, left-handed (-Z front) -> right-handed (+Z front) */
        k->pos[0] =  px * 0.08f;
        k->pos[1] =  py * 0.08f;
        k->pos[2] = -pz * 0.08f;
        /* Left-handed Z-flip quaternion conversion: (w, x, y, z) -> (w, -x, -y, z) */
        k->quat[0] =  qw;
        k->quat[1] = -qx;
        k->quat[2] = -qy;
        k->quat[3] =  qz;
        um_q_norm(k->quat);
        /* Parse native MMD 4x4 cubic Bezier interpolation block (first 16 of 64 bytes at rec+47) */
        memcpy(k->interp, rec + 47, 16);
        if (slot == UNI_H_HIPS && (fabsf(px) + fabsf(py) + fabsf(pz) > 1e-4f)) v->has_hips_pos = 1;
    }

    /* Optional morph keyframes */
    if (pos + 4 <= len) {
        uint32_t nm = 0; memcpy(&nm, buf + pos, 4); pos += 4;
        if (nm <= 1000000u && (uint64_t)nm * 23ull <= len - pos) {
            for (uint32_t i = 0; i < nm; i++, pos += 23) {
                const uint8_t *rec = buf + pos;
                int slot = match_sjis_morph(rec);
                if (slot < 0) continue;
                uint32_t frame = 0; float w = 0.0f;
                memcpy(&frame, rec + 15, 4);
                memcpy(&w, rec + 19, 4);
                if (frame > v->max_frame) v->max_frame = frame;
                VmdMorphTrack *tr = &v->morphs[slot];
                if (tr->count >= tr->cap) {
                    uint32_t nc = tr->cap ? tr->cap * 2 : 32;
                    VmdMorphKey *nk = realloc(tr->keys, nc * sizeof(VmdMorphKey));
                    if (!nk) break;
                    tr->keys = nk; tr->cap = nc;
                }
                tr->keys[tr->count].frame = frame;
                tr->keys[tr->count].weight = um_clampf(w, 0.0f, 1.0f);
                tr->count++;
            }
        }
    }

    int any = 0;
    for (int i = 0; i < UNI_H_COUNT; i++) {
        if (v->bones[i].count > 1) qsort(v->bones[i].keys, v->bones[i].count, sizeof(VmdBoneKey), cmp_bkey);
        if (v->bones[i].count > 0) any = 1;
    }
    for (int i = 0; i < UNI_E_COUNT; i++) {
        if (v->morphs[i].count > 1) qsort(v->morphs[i].keys, v->morphs[i].count, sizeof(VmdMorphKey), cmp_mkey);
        if (v->morphs[i].count > 0) any = 1;
    }
    if (!any) {
        vmd_free(v);
        set_err(err, errlen, "VMD file contains no recognizable humanoid bone/morph tracks");
        return -1;
    }
    return 0;
}

int vmd_load_file(VmdMotion *v, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { set_err(err, errlen, "cannot open VMD file"); return -1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 54) { fclose(f); set_err(err, errlen, "VMD file too small"); return -1; }
    uint8_t *buf = malloc((size_t)sz);
    if (!buf) { fclose(f); set_err(err, errlen, "OOM reading VMD"); return -1; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) { free(buf); set_err(err, errlen, "short read VMD"); return -1; }
    int rc = vmd_load_mem(v, buf, (size_t)sz, err, errlen);
    free(buf);
    return rc;
}

float vmd_eval_bezier(float t, uint8_t bx1, uint8_t by1, uint8_t bx2, uint8_t by2) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    /* All-zero (synthetic VMD) or diagonal (linear) fast path */
    if ((bx1 == 0 && by1 == 0 && bx2 == 0 && by2 == 0) || (bx1 == by1 && bx2 == by2)) return t;
    float x1 = (float)bx1 / 127.0f, y1 = (float)by1 / 127.0f;
    float x2 = (float)bx2 / 127.0f, y2 = (float)by2 / 127.0f;
    float lo = 0.0f, hi = 1.0f, u = t;
    for (int it = 0; it < 8; it++) {
        float iu = 1.0f - u;
        float bx = (3.0f * iu * iu * x1 + 3.0f * iu * u * x2 + u * u) * u;
        float err = bx - t;
        if (fabsf(err) < 1e-5f) break;
        if (err < 0.0f) lo = u; else hi = u;
        float dbx = 3.0f * iu * iu * x1 + 6.0f * iu * u * (x2 - x1) + 3.0f * u * u * (1.0f - x2);
        float nu = (fabsf(dbx) > 1e-5f) ? (u - err / dbx) : (0.5f * (lo + hi));
        u = (nu > lo && nu < hi) ? nu : (0.5f * (lo + hi));
    }
    float iu = 1.0f - u;
    float by = (3.0f * iu * iu * y1 + 3.0f * iu * u * y2 + u * u) * u;
    return um_clampf(by, 0.0f, 1.0f);
}

static void q_slerp(float o[4], const float a[4], const float b[4], float t) {
    float dot = a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];
    float sg = dot < 0.0f ? -1.0f : 1.0f;
    float ad = dot * sg;
    if (ad < 0.9995f) {
        float th = acosf(ad < 1.0f ? ad : 1.0f);
        float inv_s = 1.0f / fmaxf(sinf(th), 1e-6f);
        float wa = sinf((1.0f - t) * th) * inv_s;
        float wb = sinf(t * th) * inv_s * sg;
        for (int i = 0; i < 4; i++) o[i] = a[i] * wa + b[i] * wb;
    } else {
        for (int i = 0; i < 4; i++) o[i] = a[i] + (sg * b[i] - a[i]) * t;
    }
    um_q_norm(o);
}

int vmd_sample_bone(const VmdMotion *v, UniHumanBone slot, double time_sec, int loop, float out_q[4], float out_pos[3]) {
    um_q_id(out_q);
    if (out_pos) { out_pos[0] = out_pos[1] = out_pos[2] = 0.0f; }
    if (!v || slot < 0 || slot >= UNI_H_COUNT) return 0;
    const VmdBoneTrack *tr = &v->bones[slot];
    if (tr->count == 0) return 0;

    double f = time_sec * 30.0; /* MMD VMD native timeline is 30 FPS */
    if (v->max_frame > 0) {
        if (loop) f = fmod(f, (double)v->max_frame + 1.0);
        else if (f > (double)v->max_frame) f = (double)v->max_frame;
    }
    if (f <= (double)tr->keys[0].frame) {
        memcpy(out_q, tr->keys[0].quat, 16);
        if (out_pos) memcpy(out_pos, tr->keys[0].pos, 12);
        return 1;
    }
    if (f >= (double)tr->keys[tr->count - 1].frame) {
        memcpy(out_q, tr->keys[tr->count - 1].quat, 16);
        if (out_pos) memcpy(out_pos, tr->keys[tr->count - 1].pos, 12);
        return 1;
    }
    /* Binary search upper bound */
    uint32_t lo = 0, hi = tr->count - 1;
    while (lo + 1 < hi) {
        uint32_t mid = (lo + hi) >> 1;
        if ((double)tr->keys[mid].frame <= f) lo = mid;
        else hi = mid;
    }
    const VmdBoneKey *a = &tr->keys[lo], *b = &tr->keys[hi];
    float span = (float)(b->frame - a->frame);
    float t = span > 0.0f ? um_clampf((float)(f - (double)a->frame) / span, 0.0f, 1.0f) : 0.0f;
    /* MMD stores segment interpolation curve on the destination keyframe b */
    float tr_b = vmd_eval_bezier(t, b->interp[3], b->interp[7], b->interp[11], b->interp[15]);
    q_slerp(out_q, a->quat, b->quat, tr_b);
    if (out_pos) {
        float tx = vmd_eval_bezier(t, b->interp[0], b->interp[4], b->interp[8],  b->interp[12]);
        float ty = vmd_eval_bezier(t, b->interp[1], b->interp[5], b->interp[9],  b->interp[13]);
        float tz = vmd_eval_bezier(t, b->interp[2], b->interp[6], b->interp[10], b->interp[14]);
        out_pos[0] = a->pos[0] + (b->pos[0] - a->pos[0]) * tx;
        out_pos[1] = a->pos[1] + (b->pos[1] - a->pos[1]) * ty;
        out_pos[2] = a->pos[2] + (b->pos[2] - a->pos[2]) * tz;
    }
    return 1;
}

float vmd_sample_morph(const VmdMotion *v, UniExprSlot slot, double time_sec, int loop) {
    if (!v || slot < 0 || slot >= UNI_E_COUNT) return 0.0f;
    const VmdMorphTrack *tr = &v->morphs[slot];
    if (tr->count == 0) return 0.0f;
    double f = time_sec * 30.0;
    if (v->max_frame > 0) {
        if (loop) f = fmod(f, (double)v->max_frame + 1.0);
        else if (f > (double)v->max_frame) f = (double)v->max_frame;
    }
    if (f <= (double)tr->keys[0].frame) return tr->keys[0].weight;
    if (f >= (double)tr->keys[tr->count - 1].frame) return tr->keys[tr->count - 1].weight;
    uint32_t lo = 0, hi = tr->count - 1;
    while (lo + 1 < hi) {
        uint32_t mid = (lo + hi) >> 1;
        if ((double)tr->keys[mid].frame <= f) lo = mid;
        else hi = mid;
    }
    const VmdMorphKey *a = &tr->keys[lo], *b = &tr->keys[hi];
    float span = (float)(b->frame - a->frame);
    float t = span > 0.0f ? um_clampf((float)(f - (double)a->frame) / span, 0.0f, 1.0f) : 0.0f;
    return a->weight + (b->weight - a->weight) * t;
}
