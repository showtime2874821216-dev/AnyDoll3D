/* glb_vrm_loader.c: Pure-C11 zero-dependency GLB 2.0 + VRM 0.x + VRM 1.0 loader. */
#include "anydoll_types.h"
#include "uni_math.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_err(char *err, size_t n, const char *msg) {
    if (err && n) snprintf(err, n, "%s", msg ? msg : "");
}

/* ------------------------------------------------------------------------------------------ */
/* Minimal, Arena-Allocated Strict JSON DOM Parser (handles full glTF 2.0 / VRM JSON cleanly) */
/* ------------------------------------------------------------------------------------------ */

typedef enum JType { J_NULL = 0, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ } JType;

typedef struct JVal JVal;
typedef struct JPair { char *key; JVal *val; } JPair;

struct JVal {
    JType type;
    double num;
    int boolean;
    char *str;
    JVal **arr;
    JPair *obj;
    size_t count;
};

typedef struct JParser {
    const char *s;
    size_t len;
    size_t pos;
    int depth;
} JParser;

static void jfree(JVal *v) {
    if (!v) return;
    if (v->type == J_STR) free(v->str);
    else if (v->type == J_ARR) {
        for (size_t i = 0; i < v->count; i++) jfree(v->arr[i]);
        free(v->arr);
    } else if (v->type == J_OBJ) {
        for (size_t i = 0; i < v->count; i++) { free(v->obj[i].key); jfree(v->obj[i].val); }
        free(v->obj);
    }
    free(v);
}

static void jskip(JParser *p) {
    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->s[p->pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') p->pos++;
        else break;
    }
}

static char *jparse_str_raw(JParser *p) {
    jskip(p);
    if (p->pos >= p->len || p->s[p->pos] != '"') return NULL;
    p->pos++;
    size_t cap = 64, n = 0;
    char *out = malloc(cap);
    if (!out) return NULL;
    while (p->pos < p->len) {
        char c = p->s[p->pos++];
        if (c == '"') { out[n] = '\0'; return out; }
        if (n + 8 >= cap) {
            cap *= 2;
            char *np = realloc(out, cap);
            if (!np) { free(out); return NULL; }
            out = np;
        }
        if (c == '\\' && p->pos < p->len) {
            char e = p->s[p->pos++];
            switch (e) {
            case '"': case '\\': case '/': out[n++] = e; break;
            case 'b': out[n++] = '\b'; break;
            case 'f': out[n++] = '\f'; break;
            case 'n': out[n++] = '\n'; break;
            case 'r': out[n++] = '\r'; break;
            case 't': out[n++] = '\t'; break;
            case 'u': {
                if (p->pos + 4 <= p->len) {
                    unsigned cp = 0;
                    for (int k = 0; k < 4; k++) {
                        char h = p->s[p->pos++];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                    }
                    if (cp < 0x80) out[n++] = (char)cp;
                    else if (cp < 0x800) {
                        out[n++] = (char)(0xC0 | (cp >> 6));
                        out[n++] = (char)(0x80 | (cp & 0x3F));
                    } else {
                        out[n++] = (char)(0xE0 | (cp >> 12));
                        out[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                        out[n++] = (char)(0x80 | (cp & 0x3F));
                    }
                }
                break;
            }
            default: out[n++] = e; break;
            }
        } else {
            out[n++] = c;
        }
    }
    free(out);
    return NULL;
}

static JVal *jparse_val(JParser *p);

static JVal *jparse_arr(JParser *p) {
    p->pos++; /* '[' */
    JVal *v = calloc(1, sizeof(JVal));
    if (!v) return NULL;
    v->type = J_ARR;
    jskip(p);
    if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; return v; }
    size_t cap = 0;
    while (p->pos < p->len) {
        JVal *el = jparse_val(p);
        if (!el) { jfree(v); return NULL; }
        if (v->count >= cap) {
            cap = cap ? cap * 2 : 8;
            JVal **na = realloc(v->arr, cap * sizeof(JVal *));
            if (!na) { jfree(el); jfree(v); return NULL; }
            v->arr = na;
        }
        v->arr[v->count++] = el;
        jskip(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
        if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; return v; }
        jfree(v); return NULL;
    }
    jfree(v); return NULL;
}

static JVal *jparse_obj(JParser *p) {
    p->pos++; /* '{' */
    JVal *v = calloc(1, sizeof(JVal));
    if (!v) return NULL;
    v->type = J_OBJ;
    jskip(p);
    if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; return v; }
    size_t cap = 0;
    while (p->pos < p->len) {
        char *key = jparse_str_raw(p);
        if (!key) { jfree(v); return NULL; }
        jskip(p);
        if (p->pos >= p->len || p->s[p->pos] != ':') { free(key); jfree(v); return NULL; }
        p->pos++;
        JVal *el = jparse_val(p);
        if (!el) { free(key); jfree(v); return NULL; }
        if (v->count >= cap) {
            cap = cap ? cap * 2 : 8;
            JPair *no = realloc(v->obj, cap * sizeof(JPair));
            if (!no) { free(key); jfree(el); jfree(v); return NULL; }
            v->obj = no;
        }
        v->obj[v->count].key = key;
        v->obj[v->count].val = el;
        v->count++;
        jskip(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
        if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; return v; }
        jfree(v); return NULL;
    }
    jfree(v); return NULL;
}

static JVal *jparse_val(JParser *p) {
    if (p->depth > 128) return NULL;
    jskip(p);
    if (p->pos >= p->len) return NULL;
    char c = p->s[p->pos];
    if (c == '{') { p->depth++; JVal *v = jparse_obj(p); p->depth--; return v; }
    if (c == '[') { p->depth++; JVal *v = jparse_arr(p); p->depth--; return v; }
    if (c == '"') {
        char *s = jparse_str_raw(p);
        if (!s) return NULL;
        JVal *v = calloc(1, sizeof(JVal));
        if (!v) { free(s); return NULL; }
        v->type = J_STR; v->str = s; return v;
    }
    if (c == 't' && p->pos + 4 <= p->len && memcmp(p->s + p->pos, "true", 4) == 0) {
        p->pos += 4;
        JVal *v = calloc(1, sizeof(JVal));
        if (v) { v->type = J_BOOL; v->boolean = 1; }
        return v;
    }
    if (c == 'f' && p->pos + 5 <= p->len && memcmp(p->s + p->pos, "false", 5) == 0) {
        p->pos += 5;
        JVal *v = calloc(1, sizeof(JVal));
        if (v) { v->type = J_BOOL; v->boolean = 0; }
        return v;
    }
    if (c == 'n' && p->pos + 4 <= p->len && memcmp(p->s + p->pos, "null", 4) == 0) {
        p->pos += 4;
        JVal *v = calloc(1, sizeof(JVal));
        if (v) v->type = J_NULL;
        return v;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        char *end = NULL;
        /* Copy token into small stack buf so strtod cannot read past p->len */
        char tmp[64]; size_t n = 0;
        while (p->pos + n < p->len && n + 1 < sizeof tmp) {
            char ch = p->s[p->pos + n];
            if ((ch >= '0' && ch <= '9') || ch == '-' || ch == '+' || ch == '.' || ch == 'e' || ch == 'E') tmp[n++] = ch;
            else break;
        }
        tmp[n] = '\0';
        double num = strtod(tmp, &end);
        if (end == tmp) return NULL;
        p->pos += (size_t)(end - tmp);
        JVal *v = calloc(1, sizeof(JVal));
        if (v) { v->type = J_NUM; v->num = num; }
        return v;
    }
    return NULL;
}

static const JVal *jget(const JVal *o, const char *k) {
    if (!o || o->type != J_OBJ) return NULL;
    for (size_t i = 0; i < o->count; i++)
        if (strcmp(o->obj[i].key, k) == 0) return o->obj[i].val;
    return NULL;
}

static const JVal *jidx(const JVal *a, size_t i) {
    return (a && a->type == J_ARR && i < a->count) ? a->arr[i] : NULL;
}

static int jint(const JVal *v, int def) { return (v && v->type == J_NUM) ? (int)v->num : def; }
static float jflt(const JVal *v, float def) { return (v && v->type == J_NUM) ? (float)v->num : def; }
static int jbool(const JVal *v, int def) { return (v && v->type == J_BOOL) ? v->boolean : (v && v->type == J_NUM ? (v->num != 0.0) : def); }
static const char *jstr(const JVal *v, const char *def) { return (v && v->type == J_STR && v->str) ? v->str : def; }

/* ------------------------------------------------------------------------------------------ */
/* glTF Accessor Decoding Helpers                                                             */
/* ------------------------------------------------------------------------------------------ */

typedef struct AccInfo {
    const uint8_t *base;
    size_t stride;
    size_t count;
    int comp_type; /* 5120=I8, 5121=U8, 5122=I16, 5123=U16, 5125=U32, 5126=F32 */
    int comps;     /* 1, 2, 3, 4, 16 */
    int normalized;
} AccInfo;

static int acc_comp_size(int ct) {
    switch (ct) {
    case 5120: case 5121: return 1;
    case 5122: case 5123: return 2;
    case 5125: case 5126: return 4;
    default: return 0;
    }
}

static int acc_type_comps(const char *t) {
    if (!t) return 0;
    if (strcmp(t, "SCALAR") == 0) return 1;
    if (strcmp(t, "VEC2") == 0) return 2;
    if (strcmp(t, "VEC3") == 0) return 3;
    if (strcmp(t, "VEC4") == 0) return 4;
    if (strcmp(t, "MAT4") == 0) return 16;
    return 0;
}

static int get_accessor(const JVal *root, const uint8_t *bin, size_t bin_len, int idx, AccInfo *out) {
    memset(out, 0, sizeof *out);
    const JVal *accs = jget(root, "accessors");
    const JVal *bvs  = jget(root, "bufferViews");
    const JVal *a = jidx(accs, (size_t)idx);
    if (!a || idx < 0) return -1;
    int bv_idx = jint(jget(a, "bufferView"), -1);
    const JVal *bv = jidx(bvs, (size_t)bv_idx);
    if (!bv || bv_idx < 0) return -1;
    size_t bv_off = (size_t)jint(jget(bv, "byteOffset"), 0);
    size_t bv_len = (size_t)jint(jget(bv, "byteLength"), 0);
    size_t a_off  = (size_t)jint(jget(a, "byteOffset"), 0);
    size_t count  = (size_t)jint(jget(a, "count"), 0);
    int ct        = jint(jget(a, "componentType"), 0);
    int comps     = acc_type_comps(jstr(jget(a, "type"), ""));
    int csz       = acc_comp_size(ct);
    if (!csz || !comps || count == 0) return -1;
    size_t stride = (size_t)jint(jget(bv, "byteStride"), (int)(comps * csz));
    if (stride < (size_t)(comps * csz)) stride = (size_t)(comps * csz);
    size_t total_off = bv_off + a_off;
    size_t need = (count - 1) * stride + (size_t)(comps * csz);
    if (bv_off > bin_len || bv_len > bin_len - bv_off || total_off > bin_len || need > bin_len - total_off)
        return -1;
    out->base = bin + total_off;
    out->stride = stride;
    out->count = count;
    out->comp_type = ct;
    out->comps = comps;
    out->normalized = jbool(jget(a, "normalized"), 0);
    return 0;
}

static float acc_read_f(const AccInfo *a, size_t idx, int comp) {
    const uint8_t *p = a->base + idx * a->stride + (size_t)comp * (size_t)acc_comp_size(a->comp_type);
    switch (a->comp_type) {
    case 5126: { float f; memcpy(&f, p, 4); return f; }
    case 5121: return a->normalized ? (float)(*p) / 255.0f : (float)(*p);
    case 5123: { uint16_t u; memcpy(&u, p, 2); return a->normalized ? (float)u / 65535.0f : (float)u; }
    case 5120: { int8_t s = (int8_t)*p; return a->normalized ? fmaxf((float)s / 127.0f, -1.0f) : (float)s; }
    case 5122: { int16_t s; memcpy(&s, p, 2); return a->normalized ? fmaxf((float)s / 32767.0f, -1.0f) : (float)s; }
    case 5125: { uint32_t u; memcpy(&u, p, 4); return (float)u; }
    default: return 0.0f;
    }
}

static uint32_t acc_read_u(const AccInfo *a, size_t idx, int comp) {
    const uint8_t *p = a->base + idx * a->stride + (size_t)comp * (size_t)acc_comp_size(a->comp_type);
    switch (a->comp_type) {
    case 5121: return (uint32_t)(*p);
    case 5123: { uint16_t u; memcpy(&u, p, 2); return (uint32_t)u; }
    case 5125: { uint32_t u; memcpy(&u, p, 4); return u; }
    default: return 0u;
    }
}

/* ------------------------------------------------------------------------------------------ */
/* VRM Humanoid / Expression / MToon Mapping Helpers                                          */
/* ------------------------------------------------------------------------------------------ */

static int vrm_human_slot(const char *name) {
    static const struct { const char *k; UniHumanBone b; } MAP[] = {
        {"hips", UNI_H_HIPS}, {"spine", UNI_H_SPINE}, {"chest", UNI_H_CHEST},
        {"upperChest", UNI_H_UPPER_CHEST}, {"neck", UNI_H_NECK}, {"head", UNI_H_HEAD},
        {"leftEye", UNI_H_LEFT_EYE}, {"rightEye", UNI_H_RIGHT_EYE},
        {"leftShoulder", UNI_H_L_SHOULDER}, {"leftUpperArm", UNI_H_L_UPPER_ARM},
        {"leftLowerArm", UNI_H_L_LOWER_ARM}, {"leftHand", UNI_H_L_HAND},
        {"rightShoulder", UNI_H_R_SHOULDER}, {"rightUpperArm", UNI_H_R_UPPER_ARM},
        {"rightLowerArm", UNI_H_R_LOWER_ARM}, {"rightHand", UNI_H_R_HAND},
        {"leftUpperLeg", UNI_H_L_UPPER_LEG}, {"leftLowerLeg", UNI_H_L_LOWER_LEG},
        {"leftFoot", UNI_H_L_FOOT}, {"leftToes", UNI_H_L_TOES},
        {"rightUpperLeg", UNI_H_R_UPPER_LEG}, {"rightLowerLeg", UNI_H_R_LOWER_LEG},
        {"rightFoot", UNI_H_R_FOOT}, {"rightToes", UNI_H_R_TOES},
        {"leftThumbMetacarpal", UNI_H_L_THUMB_1}, {"leftThumbProximal", UNI_H_L_THUMB_1},
        {"leftThumbIntermediate", UNI_H_L_THUMB_2}, {"leftThumbDistal", UNI_H_L_THUMB_3},
        {"leftIndexProximal", UNI_H_L_INDEX_1}, {"leftIndexIntermediate", UNI_H_L_INDEX_2}, {"leftIndexDistal", UNI_H_L_INDEX_3},
        {"leftMiddleProximal", UNI_H_L_MIDDLE_1}, {"leftMiddleIntermediate", UNI_H_L_MIDDLE_2}, {"leftMiddleDistal", UNI_H_L_MIDDLE_3},
        {"leftRingProximal", UNI_H_L_RING_1}, {"leftRingIntermediate", UNI_H_L_RING_2}, {"leftRingDistal", UNI_H_L_RING_3},
        {"leftLittleProximal", UNI_H_L_PINKY_1}, {"leftLittleIntermediate", UNI_H_L_PINKY_2}, {"leftLittleDistal", UNI_H_L_PINKY_3},
        {"rightThumbMetacarpal", UNI_H_R_THUMB_1}, {"rightThumbProximal", UNI_H_R_THUMB_1},
        {"rightThumbIntermediate", UNI_H_R_THUMB_2}, {"rightThumbDistal", UNI_H_R_THUMB_3},
        {"rightIndexProximal", UNI_H_R_INDEX_1}, {"rightIndexIntermediate", UNI_H_R_INDEX_2}, {"rightIndexDistal", UNI_H_R_INDEX_3},
        {"rightMiddleProximal", UNI_H_R_MIDDLE_1}, {"rightMiddleIntermediate", UNI_H_R_MIDDLE_2}, {"rightMiddleDistal", UNI_H_R_MIDDLE_3},
        {"rightRingProximal", UNI_H_R_RING_1}, {"rightRingIntermediate", UNI_H_R_RING_2}, {"rightRingDistal", UNI_H_R_RING_3},
        {"rightLittleProximal", UNI_H_R_PINKY_1}, {"rightLittleIntermediate", UNI_H_R_PINKY_2}, {"rightLittleDistal", UNI_H_R_PINKY_3},
    };
    if (!name) return -1;
    for (size_t i = 0; i < sizeof(MAP)/sizeof(MAP[0]); i++) {
        if (strcmp(name, MAP[i].k) == 0) return (int)MAP[i].b;
    }
    return -1;
}

static int vrm_expr_slot(const char *name) {
    if (!name) return -1;
    if (strcmp(name, "blink") == 0) return UNI_E_BLINK;
    if (strcmp(name, "blink_l") == 0 || strcmp(name, "blinkLeft") == 0) return UNI_E_BLINK_L;
    if (strcmp(name, "blink_r") == 0 || strcmp(name, "blinkRight") == 0) return UNI_E_BLINK_R;
    if (strcmp(name, "joy") == 0 || strcmp(name, "happy") == 0) return UNI_E_HAPPY;
    if (strcmp(name, "angry") == 0) return UNI_E_ANGRY;
    if (strcmp(name, "sorrow") == 0 || strcmp(name, "sad") == 0) return UNI_E_SAD;
    if (strcmp(name, "fun") == 0 || strcmp(name, "relaxed") == 0) return UNI_E_RELAXED;
    if (strcmp(name, "surprised") == 0) return UNI_E_SURPRISED;
    if (strcmp(name, "a") == 0 || strcmp(name, "aa") == 0) return UNI_E_AA;
    if (strcmp(name, "i") == 0 || strcmp(name, "ih") == 0) return UNI_E_IH;
    if (strcmp(name, "u") == 0 || strcmp(name, "ou") == 0) return UNI_E_OU;
    if (strcmp(name, "e") == 0 || strcmp(name, "ee") == 0) return UNI_E_EE;
    if (strcmp(name, "o") == 0 || strcmp(name, "oh") == 0) return UNI_E_OH;
    return -1;
}

/* ------------------------------------------------------------------------------------------ */
/* Main GLB / VRM Loader                                                                      */
/* ------------------------------------------------------------------------------------------ */

int uni_load_glb_vrm_mem(UniModel *m, const uint8_t *buf, size_t len, char *err, size_t errlen) {
    memset(m, 0, sizeof *m);
    for (int i = 0; i < UNI_H_COUNT; i++) m->human_bone[i] = -1;
    for (int i = 0; i < UNI_E_COUNT; i++) { m->expr_morph[i] = -1; m->expr_weight_scale[i] = 1.0f; }

    if (!buf || len < 20) { set_err(err, errlen, "GLB/VRM file too small"); return -1; }
    uint32_t magic = 0, version = 0, total_len = 0;
    memcpy(&magic, buf, 4); memcpy(&version, buf + 4, 4); memcpy(&total_len, buf + 8, 4);
    if (magic != 0x46546C67u || version != 2) {
        set_err(err, errlen, "not a valid glTF 2.0 / VRM binary (.glb/.vrm)");
        return -1;
    }

    const char *json_ptr = NULL; size_t json_len = 0;
    const uint8_t *bin_ptr = NULL; size_t bin_len = 0;
    size_t pos = 12;
    while (pos + 8 <= len) {
        uint32_t clen = 0, ctype = 0;
        memcpy(&clen, buf + pos, 4); memcpy(&ctype, buf + pos + 4, 4);
        pos += 8;
        if (clen > len - pos) break;
        if (ctype == 0x4E4F534Au && !json_ptr) { json_ptr = (const char *)(buf + pos); json_len = clen; }
        else if (ctype == 0x004E4942u && !bin_ptr) { bin_ptr = buf + pos; bin_len = clen; }
        pos += clen;
    }
    if (!json_ptr || !bin_ptr) { set_err(err, errlen, "GLB missing JSON or BIN chunk"); return -1; }

    JParser jp = {json_ptr, json_len, 0, 0};
    JVal *root = jparse_val(&jp);
    if (!root || root->type != J_OBJ) {
        jfree(root); set_err(err, errlen, "invalid glTF JSON"); return -1;
    }

    /* Detect VRM 0.x / VRM 1.0 / plain GLB */
    const JVal *exts  = jget(root, "extensions");
    const JVal *vrm0  = jget(exts, "VRM");
    const JVal *vrm1  = jget(exts, "VRMC_vrm");
    const JVal *spb1  = jget(exts, "VRMC_springBone");
    if (vrm1) {
        m->format = UNI_FMT_VRM1;
        const JVal *meta = jget(vrm1, "meta");
        snprintf(m->title, sizeof m->title, "%s", jstr(jget(meta, "name"), "VRM 1.0 Avatar"));
    } else if (vrm0) {
        m->format = UNI_FMT_VRM0;
        const JVal *meta = jget(vrm0, "meta");
        snprintf(m->title, sizeof m->title, "%s", jstr(jget(meta, "title"), "VRM 0.x Avatar"));
    } else {
        m->format = UNI_FMT_GLB;
        snprintf(m->title, sizeof m->title, "GLB Avatar");
    }

    /* 1. Extract Textures & Embedded Images */
    const JVal *jtexs = jget(root, "textures");
    const JVal *jimgs = jget(root, "images");
    const JVal *jbvs  = jget(root, "bufferViews");
    uint32_t n_imgs = jimgs && jimgs->type == J_ARR ? (uint32_t)jimgs->count : 0;
    if (n_imgs > 0) {
        m->textures = calloc(n_imgs, sizeof(UniTextureRef));
        if (!m->textures) { jfree(root); set_err(err, errlen, "OOM textures"); return -1; }
        m->n_textures = n_imgs;
        for (uint32_t i = 0; i < n_imgs; i++) {
            const JVal *im = jidx(jimgs, i);
            UniTextureRef *tr = &m->textures[i];
            snprintf(tr->name, sizeof tr->name, "%s", jstr(jget(im, "name"), ""));
            snprintf(tr->mime, sizeof tr->mime, "%s", jstr(jget(im, "mimeType"), "image/png"));
            tr->is_srgb = 1;
            int bv_i = jint(jget(im, "bufferView"), -1);
            const JVal *bv = jidx(jbvs, (size_t)bv_i);
            if (bv && bv_i >= 0) {
                size_t bo = (size_t)jint(jget(bv, "byteOffset"), 0);
                size_t bl = (size_t)jint(jget(bv, "byteLength"), 0);
                if (bo <= bin_len && bl <= bin_len - bo && bl > 0) {
                    tr->embedded = malloc(bl);
                    if (tr->embedded) {
                        memcpy(tr->embedded, bin_ptr + bo, bl);
                        tr->embedded_size = bl;
                    }
                }
            }
        }
    }

    /* Helper: resolve glTF texture index -> image index */
    const JVal *jmats = jget(root, "materials");
    uint32_t n_mats = (jmats && jmats->type == J_ARR && jmats->count > 0) ? (uint32_t)jmats->count : 1;
    m->materials = calloc(n_mats, sizeof(UniMaterial));
    if (!m->materials) { jfree(root); uni_model_free(m); set_err(err, errlen, "OOM mats"); return -1; }
    m->n_materials = n_mats;
    for (uint32_t i = 0; i < n_mats; i++) {
        UniMaterial *mt = &m->materials[i];
        mt->base_color[0] = mt->base_color[1] = mt->base_color[2] = mt->base_color[3] = 1.0f;
        mt->shade_color[0] = 0.72f; mt->shade_color[1] = 0.73f; mt->shade_color[2] = 0.82f; mt->shade_color[3] = 1.0f;
        mt->alpha_cutoff = 0.5f;
        mt->base_tex = mt->shade_tex = mt->normal_tex = mt->matcap_tex = -1;
        const JVal *jm = jidx(jmats, i);
        if (!jm) { snprintf(mt->name, sizeof mt->name, "Default"); continue; }
        snprintf(mt->name, sizeof mt->name, "%s", jstr(jget(jm, "name"), "Material"));
        mt->double_sided = jbool(jget(jm, "doubleSided"), 0);
        const char *am = jstr(jget(jm, "alphaMode"), "OPAQUE");
        if (strcmp(am, "MASK") == 0) mt->alpha_mode = UNI_ALPHA_MASK;
        else if (strcmp(am, "BLEND") == 0) mt->alpha_mode = UNI_ALPHA_BLEND;
        else mt->alpha_mode = UNI_ALPHA_OPAQUE;
        mt->alpha_cutoff = jflt(jget(jm, "alphaCutoff"), 0.5f);

        const JVal *pbr = jget(jm, "pbrMetallicRoughness");
        if (pbr) {
            const JVal *bcf = jget(pbr, "baseColorFactor");
            if (bcf && bcf->type == J_ARR && bcf->count >= 4) {
                for (int k = 0; k < 4; k++) mt->base_color[k] = jflt(jidx(bcf, k), 1.0f);
            }
            const JVal *bct = jget(pbr, "baseColorTexture");
            int ti = bct ? jint(jget(bct, "index"), -1) : -1;
            if (ti >= 0) {
                const JVal *tx = jidx(jtexs, (size_t)ti);
                int img_i = tx ? jint(jget(tx, "source"), -1) : -1;
                if (img_i >= 0 && (uint32_t)img_i < m->n_textures) mt->base_tex = img_i;
            }
        }
        const JVal *em = jget(jm, "emissiveFactor");
        if (em && em->type == J_ARR && em->count >= 3) {
            for (int k = 0; k < 3; k++) mt->emission[k] = jflt(jidx(em, k), 0.0f);
        }

        /* VRM 1.0 MToon extension */
        const JVal *mexts = jget(jm, "extensions");
        const JVal *mtoon1 = jget(mexts, "VRMC_materials_mtoon");
        if (mtoon1) {
            mt->is_mtoon = 1;
            const JVal *scf = jget(mtoon1, "shadeColorFactor");
            if (scf && scf->type == J_ARR && scf->count >= 3) {
                mt->shade_color[0] = jflt(jidx(scf, 0), 0.75f);
                mt->shade_color[1] = jflt(jidx(scf, 1), 0.75f);
                mt->shade_color[2] = jflt(jidx(scf, 2), 0.80f);
                mt->shade_color[3] = 1.0f;
            }
            mt->shading_shift = jflt(jget(mtoon1, "shadingShiftFactor"), -0.05f);
            mt->shading_toony = jflt(jget(mtoon1, "shadingToonyFactor"), 0.85f);
            const JVal *rm = jget(mtoon1, "parametricRimColorFactor");
            if (rm && rm->type == J_ARR && rm->count >= 3) {
                for (int k = 0; k < 3; k++) mt->rim_color[k] = jflt(jidx(rm, k), 0.0f);
                mt->rim_strength = 0.6f;
            }
            mt->rim_power = jflt(jget(mtoon1, "parametricRimFresnelPowerFactor"), 3.0f);
            const char *om = jstr(jget(mtoon1, "outlineWidthMode"), "none");
            if (strcmp(om, "none") != 0) {
                mt->outline_width = um_clampf(jflt(jget(mtoon1, "outlineWidthFactor"), 0.002f), 0.0f, 0.01f);
                const JVal *oc = jget(mtoon1, "outlineColorFactor");
                if (oc && oc->type == J_ARR && oc->count >= 3) {
                    for (int k = 0; k < 3; k++) mt->outline_color[k] = jflt(jidx(oc, k), 0.12f);
                }
            }
        }
    }

    /* VRM 0.x MToon materialProperties override */
    if (vrm0) {
        const JVal *mps = jget(vrm0, "materialProperties");
        if (mps && mps->type == J_ARR) {
            for (uint32_t i = 0; i < m->n_materials && i < (uint32_t)mps->count; i++) {
                const JVal *mp = jidx(mps, i);
                const char *sh = jstr(jget(mp, "shader"), "");
                if (!strstr(sh, "MToon") && !strstr(sh, "Unlit")) continue;
                UniMaterial *mt = &m->materials[i];
                mt->is_mtoon = 1;
                const JVal *vp = jget(mp, "vectorProperties");
                const JVal *fp = jget(mp, "floatProperties");
                if (vp) {
                    const JVal *sc = jget(vp, "_ShadeColor");
                    if (sc && sc->type == J_ARR && sc->count >= 3) {
                        for (int k = 0; k < 3; k++) mt->shade_color[k] = jflt(jidx(sc, k), 0.75f);
                        mt->shade_color[3] = 1.0f;
                    }
                    const JVal *rc = jget(vp, "_RimColor");
                    if (rc && rc->type == J_ARR && rc->count >= 3) {
                        for (int k = 0; k < 3; k++) mt->rim_color[k] = jflt(jidx(rc, k), 0.0f);
                        mt->rim_strength = 0.45f;
                    }
                    const JVal *oc = jget(vp, "_OutlineColor");
                    if (oc && oc->type == J_ARR && oc->count >= 3) {
                        for (int k = 0; k < 3; k++) mt->outline_color[k] = jflt(jidx(oc, k), 0.12f);
                    }
                }
                if (fp) {
                    mt->shading_shift = jflt(jget(fp, "_ShadeShift"), -0.05f);
                    mt->shading_toony = jflt(jget(fp, "_ShadeToony"), 0.85f);
                    mt->rim_power     = jflt(jget(fp, "_RimFresnelPower"), 3.0f);
                    float owm = jflt(jget(fp, "_OutlineWidthMode"), 0.0f);
                    if (owm > 0.5f) {
                        float ow = jflt(jget(fp, "_OutlineWidth"), 0.2f);
                        mt->outline_width = um_clampf(ow * 0.005f, 0.0005f, 0.006f);
                    }
                    if (jflt(jget(fp, "_CullMode"), 2.0f) < 0.5f) mt->double_sided = 1;
                }
            }
        }
    }

    /* 2. Build Topologically Sorted Node/Bone Skeleton */
    const JVal *jnodes = jget(root, "nodes");
    uint32_t n_nodes = jnodes && jnodes->type == J_ARR ? (uint32_t)jnodes->count : 0;
    int32_t *node_parent = malloc((n_nodes > 0 ? n_nodes : 1) * sizeof(int32_t));
    int32_t *node_to_bone = malloc((n_nodes > 0 ? n_nodes : 1) * sizeof(int32_t));
    uint32_t *order = malloc((n_nodes > 0 ? n_nodes : 1) * sizeof(uint32_t));
    uint8_t *visited = calloc(n_nodes > 0 ? n_nodes : 1, 1);
    if (!node_parent || !node_to_bone || !order || !visited) {
        free(node_parent); free(node_to_bone); free(order); free(visited);
        jfree(root); uni_model_free(m); set_err(err, errlen, "OOM nodes"); return -1;
    }
    for (uint32_t i = 0; i < n_nodes; i++) { node_parent[i] = -1; node_to_bone[i] = -1; }
    for (uint32_t i = 0; i < n_nodes; i++) {
        const JVal *ch = jget(jidx(jnodes, i), "children");
        if (ch && ch->type == J_ARR) {
            for (size_t k = 0; k < ch->count; k++) {
                int ci = jint(jidx(ch, k), -1);
                if (ci >= 0 && (uint32_t)ci < n_nodes) node_parent[ci] = (int32_t)i;
            }
        }
    }
    /* BFS topological ordering from roots */
    uint32_t head = 0, tail = 0;
    for (uint32_t i = 0; i < n_nodes; i++) {
        if (node_parent[i] < 0) { order[tail++] = i; visited[i] = 1; }
    }
    while (head < tail) {
        uint32_t u = order[head++];
        const JVal *ch = jget(jidx(jnodes, u), "children");
        if (ch && ch->type == J_ARR) {
            for (size_t k = 0; k < ch->count; k++) {
                int ci = jint(jidx(ch, k), -1);
                if (ci >= 0 && (uint32_t)ci < n_nodes && !visited[ci]) {
                    visited[ci] = 1;
                    order[tail++] = (uint32_t)ci;
                }
            }
        }
    }
    for (uint32_t i = 0; i < n_nodes; i++) if (!visited[i]) order[tail++] = i;

    if (n_nodes > 0) {
        m->bones = calloc(n_nodes, sizeof(UniBone));
        if (!m->bones) {
            free(node_parent); free(node_to_bone); free(order); free(visited);
            jfree(root); uni_model_free(m); set_err(err, errlen, "OOM bones"); return -1;
        }
        m->n_bones = n_nodes;
        for (uint32_t b = 0; b < n_nodes; b++) {
            uint32_t ni = order[b];
            node_to_bone[ni] = (int32_t)b;
            const JVal *jn = jidx(jnodes, ni);
            UniBone *bn = &m->bones[b];
            snprintf(bn->name, sizeof bn->name, "%s", jstr(jget(jn, "name"), "Node"));
            bn->orig_node = (int32_t)ni;
            bn->parent = (node_parent[ni] >= 0) ? node_to_bone[node_parent[ni]] : -1;
            um_q_id(bn->rest_q);
            bn->rest_s[0] = bn->rest_s[1] = bn->rest_s[2] = 1.0f;

            const JVal *matv = jget(jn, "matrix");
            if (matv && matv->type == J_ARR && matv->count == 16) {
                float lm[16];
                for (int k = 0; k < 16; k++) lm[k] = jflt(jidx(matv, k), (k % 5 == 0) ? 1.0f : 0.0f);
                um_m4_decompose(lm, bn->rest_t, bn->rest_q, bn->rest_s);
            } else {
                const JVal *tv = jget(jn, "translation");
                const JVal *rv = jget(jn, "rotation");
                const JVal *sv = jget(jn, "scale");
                if (tv && tv->type == J_ARR && tv->count >= 3)
                    for (int k = 0; k < 3; k++) bn->rest_t[k] = jflt(jidx(tv, k), 0.0f);
                if (rv && rv->type == J_ARR && rv->count >= 4) {
                    /* glTF quaternion is (x, y, z, w); UniBone is (w, x, y, z) */
                    bn->rest_q[1] = jflt(jidx(rv, 0), 0.0f);
                    bn->rest_q[2] = jflt(jidx(rv, 1), 0.0f);
                    bn->rest_q[3] = jflt(jidx(rv, 2), 0.0f);
                    bn->rest_q[0] = jflt(jidx(rv, 3), 1.0f);
                    um_q_norm(bn->rest_q);
                }
                if (sv && sv->type == J_ARR && sv->count >= 3)
                    for (int k = 0; k < 3; k++) bn->rest_s[k] = jflt(jidx(sv, k), 1.0f);
            }
        }
    }

    /* Compute rest world matrices early so non-skinned meshes can be baked cleanly */
    for (uint32_t b = 0; b < m->n_bones; b++) {
        float loc[16];
        um_m4_trs(loc, m->bones[b].rest_t, m->bones[b].rest_q, m->bones[b].rest_s);
        if (m->bones[b].parent >= 0) um_m4_mul(m->bones[b].rest_world, m->bones[m->bones[b].parent].rest_world, loc);
        else memcpy(m->bones[b].rest_world, loc, 64);
    }

    /* 3. Read Skins & Inverse Bind Matrices */
    const JVal *jskins = jget(root, "skins");
    uint32_t n_skins = jskins && jskins->type == J_ARR ? (uint32_t)jskins->count : 0;
    /* Map (skin_idx, joint_slot) -> bone_idx */
    int32_t **skin_joint_map = calloc(n_skins > 0 ? n_skins : 1, sizeof(int32_t *));
    uint32_t *skin_joint_cnt = calloc(n_skins > 0 ? n_skins : 1, sizeof(uint32_t));
    for (uint32_t si = 0; si < n_skins; si++) {
        const JVal *sk = jidx(jskins, si);
        const JVal *jj = jget(sk, "joints");
        if (!jj || jj->type != J_ARR || jj->count == 0) continue;
        skin_joint_cnt[si] = (uint32_t)jj->count;
        skin_joint_map[si] = malloc(jj->count * sizeof(int32_t));
        AccInfo ibm;
        int has_ibm = (get_accessor(root, bin_ptr, bin_len, jint(jget(sk, "inverseBindMatrices"), -1), &ibm) == 0 && ibm.comps == 16);
        for (size_t j = 0; j < jj->count; j++) {
            int ni = jint(jidx(jj, j), -1);
            int bi = (ni >= 0 && (uint32_t)ni < n_nodes) ? node_to_bone[ni] : -1;
            skin_joint_map[si][j] = bi;
            if (bi >= 0 && has_ibm && j < ibm.count && !m->bones[bi].has_inv_bind) {
                for (int k = 0; k < 16; k++) m->bones[bi].inv_bind[k] = acc_read_f(&ibm, j, k);
                m->bones[bi].has_inv_bind = 1;
            }
        }
    }

    /* 4. Parse All Mesh Instances in Scene Nodes */
    const JVal *jmeshes = jget(root, "meshes");
    uint32_t n_meshes = jmeshes && jmeshes->type == J_ARR ? (uint32_t)jmeshes->count : 0;

    /* Count total vertices, indices, prims, and morph targets across all mesh-bearing nodes */
    uint32_t tot_v = 0, tot_i = 0, tot_p = 0;
    /* Also keep mesh_morph_base[mesh_idx] -> first UniMorph index for VRM blendShape binding */
    int32_t *mesh_morph_base = malloc((n_meshes > 0 ? n_meshes : 1) * sizeof(int32_t));
    uint32_t *mesh_morph_cnt = calloc(n_meshes > 0 ? n_meshes : 1, sizeof(uint32_t));
    for (uint32_t i = 0; i < n_meshes; i++) mesh_morph_base[i] = -1;

    typedef struct MeshInst { uint32_t mesh_idx; int32_t bone_idx; int32_t skin_idx; } MeshInst;
    MeshInst *insts = calloc(n_nodes + n_meshes + 1, sizeof(MeshInst));
    uint32_t n_insts = 0;

    for (uint32_t b = 0; b < n_nodes; b++) {
        uint32_t ni = order[b];
        const JVal *jn = jidx(jnodes, ni);
        int mi = jint(jget(jn, "mesh"), -1);
        if (mi < 0 || (uint32_t)mi >= n_meshes) continue;
        insts[n_insts].mesh_idx = (uint32_t)mi;
        insts[n_insts].bone_idx = (int32_t)b;
        insts[n_insts].skin_idx = jint(jget(jn, "skin"), -1);
        n_insts++;
    }
    if (n_insts == 0 && n_meshes > 0) {
        for (uint32_t mi = 0; mi < n_meshes; mi++) {
            insts[n_insts].mesh_idx = mi;
            insts[n_insts].bone_idx = 0;
            insts[n_insts].skin_idx = n_skins > 0 ? 0 : -1;
            n_insts++;
        }
    }

    for (uint32_t ii = 0; ii < n_insts; ii++) {
        const JVal *jm = jidx(jmeshes, insts[ii].mesh_idx);
        const JVal *prims = jget(jm, "primitives");
        if (!prims || prims->type != J_ARR) continue;
        for (size_t pi = 0; pi < prims->count; pi++) {
            const JVal *pr = jidx(prims, pi);
            int mode = jint(jget(pr, "mode"), 4);
            if (mode != 4) continue; /* TRIANGLES only */
            const JVal *att = jget(pr, "attributes");
            AccInfo pos_a;
            if (get_accessor(root, bin_ptr, bin_len, jint(jget(att, "POSITION"), -1), &pos_a) != 0) continue;
            AccInfo idx_a;
            int has_idx = (get_accessor(root, bin_ptr, bin_len, jint(jget(pr, "indices"), -1), &idx_a) == 0);
            tot_v += (uint32_t)pos_a.count;
            tot_i += has_idx ? (uint32_t)idx_a.count : (uint32_t)pos_a.count;
            tot_p++;
            const JVal *targs = jget(pr, "targets");
            if (targs && targs->type == J_ARR && (uint32_t)targs->count > mesh_morph_cnt[insts[ii].mesh_idx]) {
                mesh_morph_cnt[insts[ii].mesh_idx] = (uint32_t)targs->count;
            }
        }
    }

    if (tot_v == 0 || tot_i == 0) {
        set_err(err, errlen, "GLB/VRM contains no triangle geometry");
        goto cleanup_fail;
    }

    m->rest_pos = calloc((size_t)tot_v * 3, sizeof(float));
    m->rest_nrm = calloc((size_t)tot_v * 3, sizeof(float));
    m->uv       = calloc((size_t)tot_v * 2, sizeof(float));
    m->joints   = calloc((size_t)tot_v * 4, sizeof(uint16_t));
    m->weights  = calloc((size_t)tot_v * 4, sizeof(float));
    m->indices  = calloc((size_t)tot_i, sizeof(uint32_t));
    m->prims    = calloc((size_t)tot_p, sizeof(UniPrim));
    if (!m->rest_pos || !m->rest_nrm || !m->uv || !m->joints || !m->weights || !m->indices || !m->prims) {
        set_err(err, errlen, "OOM mesh geometry");
        goto cleanup_fail;
    }

    /* Allocate morph target headers per mesh */
    uint32_t tot_morphs = 0;
    for (uint32_t mi = 0; mi < n_meshes; mi++) {
        if (mesh_morph_cnt[mi] > 0) {
            mesh_morph_base[mi] = (int32_t)tot_morphs;
            tot_morphs += mesh_morph_cnt[mi];
        }
    }
    if (tot_morphs > 0) {
        m->morphs = calloc(tot_morphs, sizeof(UniMorph));
        m->n_morphs = tot_morphs;
        for (uint32_t mi = 0; mi < n_meshes; mi++) {
            if (mesh_morph_base[mi] < 0) continue;
            const JVal *jm = jidx(jmeshes, mi);
            const JVal *tnames = jget(jget(jm, "extras"), "targetNames");
            for (uint32_t k = 0; k < mesh_morph_cnt[mi]; k++) {
                UniMorph *mp = &m->morphs[mesh_morph_base[mi] + k];
                const char *tn = jstr(jidx(tnames, k), NULL);
                if (tn && tn[0]) snprintf(mp->name, sizeof mp->name, "%s", tn);
                else snprintf(mp->name, sizeof mp->name, "morph_%u_%u", mi, k);
            }
        }
    }

    /* Temporary per-morph dynamic delta lists */
    typedef struct DeltaVec { UniMorphDelta *d; uint32_t n, cap; } DeltaVec;
    DeltaVec *dvecs = tot_morphs > 0 ? calloc(tot_morphs, sizeof(DeltaVec)) : NULL;

    uint32_t cur_v = 0, cur_i = 0, cur_p = 0;
    for (uint32_t ii = 0; ii < n_insts; ii++) {
        uint32_t mi = insts[ii].mesh_idx;
        int32_t bi = insts[ii].bone_idx;
        int32_t si = insts[ii].skin_idx;
        const JVal *jm = jidx(jmeshes, mi);
        const JVal *prims = jget(jm, "primitives");
        if (!prims || prims->type != J_ARR) continue;

        /* Non-skinned meshes are baked into rest world space and bound 100% to their node bone! */
        int is_skinned = (si >= 0 && (uint32_t)si < n_skins && skin_joint_cnt[si] > 0);
        const float *node_wm = (bi >= 0 && (uint32_t)bi < m->n_bones) ? m->bones[bi].rest_world : NULL;

        for (size_t pi = 0; pi < prims->count; pi++) {
            const JVal *pr = jidx(prims, pi);
            if (jint(jget(pr, "mode"), 4) != 4) continue;
            const JVal *att = jget(pr, "attributes");
            AccInfo pos_a, nrm_a, uv_a, jnt_a, wgt_a, idx_a;
            if (get_accessor(root, bin_ptr, bin_len, jint(jget(att, "POSITION"), -1), &pos_a) != 0) continue;
            int has_nrm = (get_accessor(root, bin_ptr, bin_len, jint(jget(att, "NORMAL"), -1), &nrm_a) == 0);
            int has_uv  = (get_accessor(root, bin_ptr, bin_len, jint(jget(att, "TEXCOORD_0"), -1), &uv_a) == 0);
            int has_jnt = is_skinned && (get_accessor(root, bin_ptr, bin_len, jint(jget(att, "JOINTS_0"), -1), &jnt_a) == 0);
            int has_wgt = is_skinned && (get_accessor(root, bin_ptr, bin_len, jint(jget(att, "WEIGHTS_0"), -1), &wgt_a) == 0);
            int has_idx = (get_accessor(root, bin_ptr, bin_len, jint(jget(pr, "indices"), -1), &idx_a) == 0);

            uint32_t vbase = cur_v;
            for (size_t v = 0; v < pos_a.count; v++) {
                float p[3] = { acc_read_f(&pos_a, v, 0), acc_read_f(&pos_a, v, 1), acc_read_f(&pos_a, v, 2) };
                float n[3] = { 0, 1, 0 };
                if (has_nrm && v < nrm_a.count) {
                    n[0] = acc_read_f(&nrm_a, v, 0); n[1] = acc_read_f(&nrm_a, v, 1); n[2] = acc_read_f(&nrm_a, v, 2);
                }
                if (!has_jnt && node_wm) {
                    float wp[3], wn[3];
                    um_m4_pt(wp, node_wm, p); memcpy(p, wp, 12);
                    um_m4_vec(wn, node_wm, n); um_v3_norm(wn); memcpy(n, wn, 12);
                }
                memcpy(m->rest_pos + 3*(size_t)cur_v, p, 12);
                memcpy(m->rest_nrm + 3*(size_t)cur_v, n, 12);
                if (has_uv && v < uv_a.count) {
                    m->uv[2*(size_t)cur_v]     = acc_read_f(&uv_a, v, 0);
                    m->uv[2*(size_t)cur_v + 1] = acc_read_f(&uv_a, v, 1);
                }
                if (has_jnt && has_wgt && v < jnt_a.count && v < wgt_a.count) {
                    for (int k = 0; k < 4; k++) {
                        uint32_t ji = acc_read_u(&jnt_a, v, k);
                        float w = acc_read_f(&wgt_a, v, k);
                        int32_t mapped = (ji < skin_joint_cnt[si]) ? skin_joint_map[si][ji] : -1;
                        m->joints[4*(size_t)cur_v + k]  = (uint16_t)(mapped >= 0 ? mapped : 0);
                        m->weights[4*(size_t)cur_v + k] = (mapped >= 0 && w > 1e-5f) ? w : 0.0f;
                    }
                } else {
                    m->joints[4*(size_t)cur_v]  = (uint16_t)(bi >= 0 ? bi : 0);
                    m->weights[4*(size_t)cur_v] = 1.0f;
                }
                cur_v++;
            }

            /* Collect sparse morph target deltas */
            const JVal *targs = jget(pr, "targets");
            if (dvecs && targs && targs->type == J_ARR && mesh_morph_base[mi] >= 0) {
                for (size_t ti = 0; ti < targs->count && ti < mesh_morph_cnt[mi]; ti++) {
                    const JVal *tg = jidx(targs, ti);
                    AccInfo dp_a;
                    if (get_accessor(root, bin_ptr, bin_len, jint(jget(tg, "POSITION"), -1), &dp_a) != 0) continue;
                    DeltaVec *dv = &dvecs[mesh_morph_base[mi] + (int32_t)ti];
                    for (size_t v = 0; v < dp_a.count && v < pos_a.count; v++) {
                        float dx = acc_read_f(&dp_a, v, 0);
                        float dy = acc_read_f(&dp_a, v, 1);
                        float dz = acc_read_f(&dp_a, v, 2);
                        if (dx*dx + dy*dy + dz*dz < 1e-10f) continue;
                        if (!has_jnt && node_wm) {
                            float wd[3], ld[3] = {dx, dy, dz};
                            um_m4_vec(wd, node_wm, ld);
                            dx = wd[0]; dy = wd[1]; dz = wd[2];
                        }
                        if (dv->n >= dv->cap) {
                            uint32_t nc = dv->cap ? dv->cap * 2 : 128;
                            UniMorphDelta *nd = realloc(dv->d, nc * sizeof(UniMorphDelta));
                            if (!nd) break;
                            dv->d = nd; dv->cap = nc;
                        }
                        dv->d[dv->n].vert = vbase + (uint32_t)v;
                        dv->d[dv->n].dx = dx; dv->d[dv->n].dy = dy; dv->d[dv->n].dz = dz;
                        dv->n++;
                    }
                }
            }

            uint32_t ibase = cur_i;
            uint32_t icnt = has_idx ? (uint32_t)idx_a.count : (uint32_t)pos_a.count;
            for (uint32_t k = 0; k < icnt; k++) {
                uint32_t lv = has_idx ? acc_read_u(&idx_a, k, 0) : k;
                m->indices[cur_i++] = vbase + (lv < pos_a.count ? lv : 0);
            }
            int mat_i = jint(jget(pr, "material"), 0);
            if (mat_i < 0 || (uint32_t)mat_i >= m->n_materials) mat_i = 0;
            m->prims[cur_p].index_start = ibase;
            m->prims[cur_p].index_count = icnt;
            m->prims[cur_p].material    = mat_i;
            cur_p++;
        }
    }
    m->n_verts = cur_v;
    m->n_indices = cur_i;
    m->n_prims = cur_p;

    /* Flatten sparse morph deltas */
    if (dvecs) {
        uint32_t tot_d = 0;
        for (uint32_t s = 0; s < tot_morphs; s++) tot_d += dvecs[s].n;
        if (tot_d > 0) {
            m->morph_deltas = malloc((size_t)tot_d * sizeof(UniMorphDelta));
            if (m->morph_deltas) {
                uint32_t off = 0;
                for (uint32_t s = 0; s < tot_morphs; s++) {
                    m->morphs[s].delta0 = off;
                    m->morphs[s].n_deltas = dvecs[s].n;
                    if (dvecs[s].n > 0) memcpy(m->morph_deltas + off, dvecs[s].d, dvecs[s].n * sizeof(UniMorphDelta));
                    off += dvecs[s].n;
                }
                m->n_morph_deltas = off;
            }
        }
        for (uint32_t s = 0; s < tot_morphs; s++) free(dvecs[s].d);
        free(dvecs);
    }

    /* 5. Apply Explicit VRM 0.x / VRM 1.0 Humanoid, Expressions & SpringBone Metadata */
    if (vrm0) {
        const JVal *hbs = jget(jget(vrm0, "humanoid"), "humanBones");
        if (hbs && hbs->type == J_ARR) {
            for (size_t i = 0; i < hbs->count; i++) {
                const JVal *hb = jidx(hbs, i);
                int slot = vrm_human_slot(jstr(jget(hb, "bone"), NULL));
                int ni = jint(jget(hb, "node"), -1);
                if (slot >= 0 && ni >= 0 && (uint32_t)ni < n_nodes && node_to_bone[ni] >= 0) {
                    m->human_bone[slot] = node_to_bone[ni];
                }
            }
        }
        const JVal *bsg = jget(jget(vrm0, "blendShapeMaster"), "blendShapeGroups");
        if (bsg && bsg->type == J_ARR) {
            for (size_t i = 0; i < bsg->count; i++) {
                const JVal *g = jidx(bsg, i);
                int eslot = vrm_expr_slot(jstr(jget(g, "presetName"), jstr(jget(g, "name"), NULL)));
                const JVal *binds = jget(g, "binds");
                if (eslot >= 0 && binds && binds->type == J_ARR && binds->count > 0) {
                    const JVal *b0 = jidx(binds, 0);
                    int mi = jint(jget(b0, "mesh"), -1);
                    int ti = jint(jget(b0, "index"), -1);
                    float w = jflt(jget(b0, "weight"), 100.0f) * 0.01f;
                    if (mi >= 0 && (uint32_t)mi < n_meshes && mesh_morph_base[mi] >= 0 &&
                        ti >= 0 && (uint32_t)ti < mesh_morph_cnt[mi]) {
                        m->expr_morph[eslot] = mesh_morph_base[mi] + ti;
                        m->expr_weight_scale[eslot] = um_clampf(w, 0.2f, 1.0f);
                    }
                }
            }
        }
        const JVal *sec = jget(vrm0, "secondaryAnimation");
        if (sec) {
            const JVal *bgs = jget(sec, "boneGroups");
            uint32_t scap = 0;
            if (bgs && bgs->type == J_ARR) {
                for (size_t gi = 0; gi < bgs->count; gi++) {
                    const JVal *bg = jidx(bgs, gi);
                    float stiff = jflt(jget(bg, "stiffiness"), 1.0f); /* note VRM 0.x spec typo "stiffiness" */
                    float drag  = jflt(jget(bg, "dragForce"), 0.4f);
                    float grav  = jflt(jget(bg, "gravityPower"), 0.3f);
                    float hrad  = jflt(jget(bg, "hitRadius"), 0.02f);
                    const JVal *bones = jget(bg, "bones");
                    if (!bones || bones->type != J_ARR) continue;
                    /* Mark root spring bones and all their descendants in topological order */
                    uint8_t *mark = calloc(m->n_bones > 0 ? m->n_bones : 1, 1);
                    if (!mark) continue;
                    for (size_t k = 0; k < bones->count; k++) {
                        int ni = jint(jidx(bones, k), -1);
                        if (ni >= 0 && (uint32_t)ni < n_nodes && node_to_bone[ni] >= 0) mark[node_to_bone[ni]] = 1;
                    }
                    for (uint32_t b = 0; b < m->n_bones; b++) {
                        if (!mark[b] && m->bones[b].parent >= 0 && mark[m->bones[b].parent]) mark[b] = 1;
                        if (mark[b] && !m->bones[b].is_spring) {
                            if (m->n_springs >= scap) {
                                scap = scap ? scap * 2 : 32;
                                UniSpringNode *ns = realloc(m->springs, scap * sizeof(UniSpringNode));
                                if (!ns) break;
                                m->springs = ns;
                            }
                            m->bones[b].is_spring = 1;
                            UniSpringNode *sn = &m->springs[m->n_springs++];
                            memset(sn, 0, sizeof *sn);
                            sn->bone = (int32_t)b; sn->child_bone = -1;
                            sn->stiffness = um_clampf(stiff, 0.1f, 3.0f);
                            sn->drag = um_clampf(drag, 0.1f, 0.9f);
                            sn->gravity_power = um_clampf(grav, 0.05f, 1.5f);
                            sn->hit_radius = um_clampf(hrad, 0.005f, 0.15f);
                        }
                    }
                    free(mark);
                }
            }
            const JVal *cgs = jget(sec, "colliderGroups");
            uint32_t ccap = 0;
            if (cgs && cgs->type == J_ARR) {
                for (size_t ci = 0; ci < cgs->count; ci++) {
                    const JVal *cg = jidx(cgs, ci);
                    int ni = jint(jget(cg, "node"), -1);
                    int bi = (ni >= 0 && (uint32_t)ni < n_nodes) ? node_to_bone[ni] : -1;
                    const JVal *cols = jget(cg, "colliders");
                    if (bi < 0 || !cols || cols->type != J_ARR) continue;
                    for (size_t k = 0; k < cols->count; k++) {
                        const JVal *co = jidx(cols, k);
                        if (m->n_colliders >= ccap) {
                            ccap = ccap ? ccap * 2 : 16;
                            UniCollider *nc = realloc(m->colliders, ccap * sizeof(UniCollider));
                            if (!nc) break;
                            m->colliders = nc;
                        }
                        UniCollider *uc = &m->colliders[m->n_colliders++];
                        uc->bone = bi;
                        const JVal *of = jget(co, "offset");
                        uc->offset[0] = jflt(jget(of, "x"), 0.0f);
                        uc->offset[1] = jflt(jget(of, "y"), 0.0f);
                        uc->offset[2] = jflt(jget(of, "z"), 0.0f);
                        uc->radius = jflt(jget(co, "radius"), 0.06f);
                    }
                }
            }
        }
    }

    if (vrm1) {
        const JVal *hbs = jget(jget(vrm1, "humanoid"), "humanBones");
        if (hbs && hbs->type == J_OBJ) {
            for (size_t i = 0; i < hbs->count; i++) {
                int slot = vrm_human_slot(hbs->obj[i].key);
                int ni = jint(jget(hbs->obj[i].val, "node"), -1);
                if (slot >= 0 && ni >= 0 && (uint32_t)ni < n_nodes && node_to_bone[ni] >= 0) {
                    m->human_bone[slot] = node_to_bone[ni];
                }
            }
        }
        const JVal *preset = jget(jget(vrm1, "expressions"), "preset");
        if (preset && preset->type == J_OBJ) {
            for (size_t i = 0; i < preset->count; i++) {
                int eslot = vrm_expr_slot(preset->obj[i].key);
                const JVal *binds = jget(preset->obj[i].val, "morphTargetBinds");
                if (eslot >= 0 && binds && binds->type == J_ARR && binds->count > 0) {
                    const JVal *b0 = jidx(binds, 0);
                    int ni = jint(jget(b0, "node"), -1);
                    int ti = jint(jget(b0, "index"), -1);
                    float w = jflt(jget(b0, "weight"), 1.0f);
                    int mi = (ni >= 0 && (uint32_t)ni < n_nodes) ? jint(jget(jidx(jnodes, ni), "mesh"), -1) : -1;
                    if (mi >= 0 && (uint32_t)mi < n_meshes && mesh_morph_base[mi] >= 0 &&
                        ti >= 0 && (uint32_t)ti < mesh_morph_cnt[mi]) {
                        m->expr_morph[eslot] = mesh_morph_base[mi] + ti;
                        m->expr_weight_scale[eslot] = um_clampf(w, 0.2f, 1.0f);
                    }
                }
            }
        }
    }

    if (spb1) {
        const JVal *springs = jget(spb1, "springs");
        uint32_t scap = 0;
        if (springs && springs->type == J_ARR) {
            for (size_t si = 0; si < springs->count; si++) {
                const JVal *sp = jidx(springs, si);
                const JVal *joints = jget(sp, "joints");
                if (!joints || joints->type != J_ARR) continue;
                for (size_t ji = 0; ji < joints->count; ji++) {
                    const JVal *jn = jidx(joints, ji);
                    int ni = jint(jget(jn, "node"), -1);
                    int bi = (ni >= 0 && (uint32_t)ni < n_nodes) ? node_to_bone[ni] : -1;
                    if (bi < 0 || m->bones[bi].is_spring) continue;
                    if (m->n_springs >= scap) {
                        scap = scap ? scap * 2 : 32;
                        UniSpringNode *ns = realloc(m->springs, scap * sizeof(UniSpringNode));
                        if (!ns) break;
                        m->springs = ns;
                    }
                    m->bones[bi].is_spring = 1;
                    UniSpringNode *sn = &m->springs[m->n_springs++];
                    memset(sn, 0, sizeof *sn);
                    sn->bone = bi; sn->child_bone = -1;
                    sn->stiffness = um_clampf(jflt(jget(jn, "stiffness"), 1.0f), 0.1f, 3.0f);
                    sn->drag = um_clampf(jflt(jget(jn, "dragForce"), 0.4f), 0.1f, 0.9f);
                    sn->gravity_power = um_clampf(jflt(jget(jn, "gravityPower"), 0.25f), 0.05f, 1.5f);
                    sn->hit_radius = um_clampf(jflt(jget(jn, "hitRadius"), 0.02f), 0.005f, 0.15f);
                }
            }
        }
    }

    for (uint32_t si = 0; si < n_skins; si++) free(skin_joint_map[si]);
    free(skin_joint_map); free(skin_joint_cnt);
    free(mesh_morph_base); free(mesh_morph_cnt); free(insts);
    free(node_parent); free(node_to_bone); free(order); free(visited);
    jfree(root);
    return uni_model_finalize(m, err, errlen);

cleanup_fail:
    for (uint32_t si = 0; si < n_skins; si++) free(skin_joint_map[si]);
    free(skin_joint_map); free(skin_joint_cnt);
    free(mesh_morph_base); free(mesh_morph_cnt); free(insts);
    free(node_parent); free(node_to_bone); free(order); free(visited);
    jfree(root);
    uni_model_free(m);
    return -1;
}

int uni_load_glb_vrm_file(UniModel *m, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { set_err(err, errlen, "cannot open GLB/VRM file"); return -1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 20) { fclose(f); set_err(err, errlen, "GLB/VRM file empty or too small"); return -1; }
    uint8_t *buf = malloc((size_t)sz);
    if (!buf) { fclose(f); set_err(err, errlen, "OOM reading GLB/VRM"); return -1; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) { free(buf); set_err(err, errlen, "short read GLB/VRM"); return -1; }
    int rc = uni_load_glb_vrm_mem(m, buf, (size_t)sz, err, errlen);
    free(buf);
    return rc;
}
