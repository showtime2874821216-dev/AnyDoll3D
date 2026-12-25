/* uni_retarget.c: Universal humanoid bone mapper, model normalizer, 60Hz anime retargeter & CPU skinner. */
#include "anydoll_types.h"
#include "uni_math.h"
#include "vmd_loader.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_err(char *err, size_t n, const char *msg) {
    if (err && n) snprintf(err, n, "%s", msg ? msg : "");
}

static int ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    size_t nl = strlen(needle);
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < nl && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static int ci_equals(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

/* Strip common prefixes ("mixamorig:", "Bip001 ", "ValveBiped.", "J_Bip_C_", etc.) and punctuation for matching. */
static void normalize_name(const char *src, char *dst, size_t cap) {
    if (!src || !cap) return;
    const char *p = src;
    const char *colon = strrchr(p, ':');
    if (colon) p = colon + 1;
    size_t n = 0;
    for (; *p && n + 1 < cap; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == ' ' || c == '_' || c == '-' || c == '.') continue;
        dst[n++] = (char)tolower(c);
    }
    dst[n] = '\0';
}

void uni_model_free(UniModel *m) {
    if (!m) return;
    free(m->rest_pos);
    free(m->rest_nrm);
    free(m->uv);
    free(m->joints);
    free(m->weights);
    free(m->indices);
    free(m->bones);
    free(m->morphs);
    free(m->morph_deltas);
    free(m->materials);
    free(m->prims);
    if (m->textures) {
        for (uint32_t i = 0; i < m->n_textures; i++) {
            free(m->textures[i].embedded);
            free(m->textures[i].rgba);
        }
        free(m->textures);
    }
    free(m->springs);
    free(m->colliders);
    memset(m, 0, sizeof *m);
}

/* ------------------------------------------------------------------------------------------ */
/* Automatic Humanoid Bone & Expression Auto-Mapping                                          */
/* ------------------------------------------------------------------------------------------ */

typedef struct BonePattern {
    UniHumanBone slot;
    const char *exact_utf8[6];
    const char *norm_keys[10];
} BonePattern;

static const BonePattern BONE_PATTERNS[] = {
    { UNI_H_HIPS,
      {"センター", "腰", "グルーブ", "重心", NULL},
      {"hips", "pelvis", "bip001pelvis", "jbipchips", "center", "waist", "hip", NULL} },
    { UNI_H_SPINE,
      {"下半身", "上半身", NULL},
      {"spine", "spine0", "spine1", "bip001spine", "jbipcspine", "torso", NULL} },
    { UNI_H_CHEST,
      {"上半身2", "上半身1", "胸", NULL},
      {"chest", "spine2", "bip001spine1", "bip001spine2", "jbipcchest", "upperbody2", NULL} },
    { UNI_H_UPPER_CHEST,
      {"上半身3", NULL},
      {"upperchest", "spine3", "bip001spine3", "jbipcupperchest", NULL} },
    { UNI_H_NECK,
      {"首", "脖子", NULL},
      {"neck", "bip001neck", "jbipcneck", "neck1", NULL} },
    { UNI_H_HEAD,
      {"頭", "头", "头部", NULL},
      {"head", "bip001head", "jbipchead", NULL} },
    { UNI_H_LEFT_EYE,
      {"左目", "左眼", NULL},
      {"lefteye", "eyel", "leye", "sknleye", "jadjleye", "eyeballl", NULL} },
    { UNI_H_RIGHT_EYE,
      {"右目", "右眼", NULL},
      {"righteye", "eyer", "reye", "sknreye", "jadjreye", "eyeballr", NULL} },
    { UNI_H_L_SHOULDER,
      {"左肩", NULL},
      {"leftshoulder", "shoulderl", "lshoulder", "bip001lclavicle", "jbiplshoulder", "claviclel", NULL} },
    { UNI_H_L_UPPER_ARM,
      {"左腕", "左上臂", NULL},
      {"leftupperarm", "leftarm", "upperarml", "arml", "bip001lupperarm", "jbiplupperarm", "lupperarm", NULL} },
    { UNI_H_L_LOWER_ARM,
      {"左ひじ", "左肘", "左前臂", NULL},
      {"leftlowerarm", "leftforearm", "lowerarml", "forearml", "bip001lforearm", "jbipllowerarm", "elbowl", NULL} },
    { UNI_H_L_HAND,
      {"左手首", "左手", NULL},
      {"lefthand", "handl", "lhand", "bip001lhand", "jbiplhand", "wristl", NULL} },
    { UNI_H_R_SHOULDER,
      {"右肩", NULL},
      {"rightshoulder", "shoulderr", "rshoulder", "bip001rclavicle", "jbiprshoulder", "clavicler", NULL} },
    { UNI_H_R_UPPER_ARM,
      {"右腕", "右上臂", NULL},
      {"rightupperarm", "rightarm", "upperarmr", "armr", "bip001rupperarm", "jbiprupperarm", "rupperarm", NULL} },
    { UNI_H_R_LOWER_ARM,
      {"右ひじ", "右肘", "右前臂", NULL},
      {"rightlowerarm", "rightforearm", "lowerarmr", "forearmr", "bip001rforearm", "jbiprlowerarm", "elbowr", NULL} },
    { UNI_H_R_HAND,
      {"右手首", "右手", NULL},
      {"righthand", "handr", "rhand", "bip001rhand", "jbiprhand", "wristr", NULL} },
    { UNI_H_L_UPPER_LEG,
      {"左足", "左大腿", NULL},
      {"leftupperleg", "leftupleg", "leftthigh", "thighl", "bip001lthigh", "jbiplupperleg", "legl", NULL} },
    { UNI_H_L_LOWER_LEG,
      {"左ひざ", "左膝", "左小腿", NULL},
      {"leftlowerleg", "leftleg", "leftcalf", "calfl", "bip001lcalf", "jbipllowerleg", "kneel", NULL} },
    { UNI_H_L_FOOT,
      {"左足首", "左脚", NULL},
      {"leftfoot", "footl", "lfoot", "bip001lfoot", "jbiplfoot", "anklel", NULL} },
    { UNI_H_L_TOES,
      {"左つま先", "左脚尖", NULL},
      {"lefttoes", "lefttoebase", "toel", "bip001ltoe0", "jbipltoebase", NULL} },
    { UNI_H_R_UPPER_LEG,
      {"右足", "右大腿", NULL},
      {"rightupperleg", "rightupleg", "rightthigh", "thighr", "bip001rthigh", "jbiprupperleg", "legr", NULL} },
    { UNI_H_R_LOWER_LEG,
      {"右ひざ", "右膝", "右小腿", NULL},
      {"rightlowerleg", "rightleg", "rightcalf", "calfr", "bip001rcalf", "jbiprlowerleg", "kneer", NULL} },
    { UNI_H_R_FOOT,
      {"右足首", "右脚", NULL},
      {"rightfoot", "footr", "rfoot", "bip001rfoot", "jbiprfoot", "ankler", NULL} },
    { UNI_H_R_TOES,
      {"右つま先", "右脚尖", NULL},
      {"righttoes", "righttoebase", "toer", "bip001rtoe0", "jbiprtoebase", NULL} },
};

static void auto_map_humanoid_bones(UniModel *m) {
    /* Preserve any bones already explicitly mapped by VRM humanoid metadata. */
    for (size_t p = 0; p < sizeof(BONE_PATTERNS) / sizeof(BONE_PATTERNS[0]); p++) {
        UniHumanBone slot = BONE_PATTERNS[p].slot;
        if (m->human_bone[slot] >= 0) continue;

        /* Pass 1: exact UTF-8 (Japanese/Chinese MMD standard names) */
        int found = -1;
        for (int k = 0; BONE_PATTERNS[p].exact_utf8[k] && found < 0; k++) {
            for (uint32_t b = 0; b < m->n_bones; b++) {
                if (strcmp(m->bones[b].name, BONE_PATTERNS[p].exact_utf8[k]) == 0) {
                    found = (int)b; break;
                }
            }
        }
        /* Pass 2: normalized exact ASCII match */
        for (int k = 0; BONE_PATTERNS[p].norm_keys[k] && found < 0; k++) {
            for (uint32_t b = 0; b < m->n_bones; b++) {
                char nb[96]; normalize_name(m->bones[b].name, nb, sizeof nb);
                if (strcmp(nb, BONE_PATTERNS[p].norm_keys[k]) == 0) {
                    found = (int)b; break;
                }
            }
        }
        /* Pass 3: suffix/contains fallback (skip helper/twist/IK/D bones) */
        for (int k = 0; BONE_PATTERNS[p].norm_keys[k] && found < 0; k++) {
            const char *key = BONE_PATTERNS[p].norm_keys[k];
            if (strlen(key) < 4) continue;
            for (uint32_t b = 0; b < m->n_bones; b++) {
                const char *bn = m->bones[b].name;
                if (ci_contains(bn, "twist") || ci_contains(bn, "ik") || ci_contains(bn, "roll") ||
                    ci_contains(bn, "end") || ci_contains(bn, "helper") || strstr(bn, "捩") || strstr(bn, "先")) continue;
                char nb[96]; normalize_name(bn, nb, sizeof nb);
                if (strstr(nb, key)) { found = (int)b; break; }
            }
        }
        m->human_bone[slot] = found;
    }

    /* Special MMD fix: if 上半身 mapped to Spine and 上半身2 mapped to Chest, keep both;
     * if only 上半身 exists, keep it in Spine and mirror to Chest only if distinct. */
    if (m->human_bone[UNI_H_SPINE] < 0 && m->human_bone[UNI_H_CHEST] >= 0) {
        m->human_bone[UNI_H_SPINE] = m->human_bone[UNI_H_CHEST];
    }
}

typedef struct ExprPattern {
    UniExprSlot slot;
    const char *keys[10];
} ExprPattern;

static const ExprPattern EXPR_PATTERNS[] = {
    { UNI_E_BLINK,     {"blink", "まばたき", "眨眼", "eyeclose", "eyesclosed", "close", "fcl_eye_close", NULL} },
    { UNI_E_BLINK_L,   {"blink_l", "blinkleft", "ウィンク", "ウィンク左", "eyeblinkleft", "fcl_eye_close_l", NULL} },
    { UNI_E_BLINK_R,   {"blink_r", "blinkright", "ウィンク右", "ウィンク２", "eyeblinkright", "fcl_eye_close_r", NULL} },
    { UNI_E_HAPPY,     {"happy", "joy", "喜び", "にこり", "笑顔", "smile", "笑い", "fcl_all_joy", "fcl_eye_joy", NULL} },
    { UNI_E_ANGRY,     {"angry", "怒り", "怒", "anger", "fcl_all_angry", NULL} },
    { UNI_E_SAD,       {"sad", "sorrow", "困る", "悲しみ", "sadness", "fcl_all_sorrow", NULL} },
    { UNI_E_RELAXED,   {"relaxed", "fun", "なごみ", "微笑み", "fcl_all_fun", NULL} },
    { UNI_E_SURPRISED, {"surprised", "surprise", "驚かす", "びっくり", "驚き", "fcl_all_surprised", NULL} },
    { UNI_E_AA,        {"aa", "a", "あ", "fac_mth_aatalk", "fcl_mth_a", "mouthopen", NULL} },
    { UNI_E_IH,        {"ih", "i", "い", "fac_mth_ii", "fcl_mth_i", NULL} },
    { UNI_E_OU,        {"ou", "u", "う", "fac_mth_uu", "fcl_mth_u", NULL} },
    { UNI_E_EE,        {"ee", "e", "え", "fac_mth_ee", "fcl_mth_e", NULL} },
    { UNI_E_OH,        {"oh", "o", "お", "fac_mth_uuoo", "fcl_mth_o", NULL} },
};

static void auto_map_expressions(UniModel *m) {
    for (size_t p = 0; p < sizeof(EXPR_PATTERNS) / sizeof(EXPR_PATTERNS[0]); p++) {
        UniExprSlot slot = EXPR_PATTERNS[p].slot;
        if (m->expr_morph[slot] >= 0) continue;
        m->expr_weight_scale[slot] = 1.0f;
        int found = -1;
        for (int k = 0; EXPR_PATTERNS[p].keys[k] && found < 0; k++) {
            const char *key = EXPR_PATTERNS[p].keys[k];
            for (uint32_t s = 0; s < m->n_morphs; s++) {
                if (ci_equals(m->morphs[s].name, key) || strcmp(m->morphs[s].name, key) == 0) {
                    found = (int)s; break;
                }
            }
        }
        for (int k = 0; EXPR_PATTERNS[p].keys[k] && found < 0; k++) {
            const char *key = EXPR_PATTERNS[p].keys[k];
            if (strlen(key) < 3) continue;
            for (uint32_t s = 0; s < m->n_morphs; s++) {
                if (ci_contains(m->morphs[s].name, key) || strstr(m->morphs[s].name, key)) {
                    found = (int)s; break;
                }
            }
        }
        m->expr_morph[slot] = found;
    }
}

static void classify_materials(UniModel *m) {
    for (uint32_t i = 0; i < m->n_materials; i++) {
        UniMaterial *mat = &m->materials[i];
        const char *n = mat->name;
        int is_mouth = strstr(n, "口") || strstr(n, "舌") || strstr(n, "齒") || strstr(n, "歯") || strstr(n, "嘴");
        if (ci_contains(n, "face") || ci_contains(n, "skin") || ci_contains(n, "head") ||
            strstr(n, "顔") || strstr(n, "顏") || strstr(n, "颜") ||
            strstr(n, "肌") || strstr(n, "脸") || strstr(n, "皮肤") || is_mouth) {
            mat->is_face = 1;
        }
        if (ci_contains(n, "hair") || ci_contains(n, "bang") ||
            strstr(n, "髪") || strstr(n, "髮") || strstr(n, "发")) {
            mat->is_hair = 1;
        }
        if (ci_contains(n, "eye") || ci_contains(n, "iris") || ci_contains(n, "lash") ||
            ci_contains(n, "brow") || ci_contains(n, "highlight") ||
            strstr(n, "目") || strstr(n, "瞳") || strstr(n, "まつ") || strstr(n, "眉") || strstr(n, "睫") || strstr(n, "眼")) {
            mat->is_eye = 1;
        }
        /* Reasonable anime shade tint if not explicitly set by MToon */
        if (!mat->is_mtoon) {
            if (mat->is_face) {
                /* Warm peach-rose shadow for anime skin/face */
                mat->shade_color[0] = mat->base_color[0] * 0.92f;
                mat->shade_color[1] = mat->base_color[1] * 0.78f;
                mat->shade_color[2] = mat->base_color[2] * 0.78f;
                mat->shade_color[3] = mat->base_color[3];
                mat->shading_shift = -0.18f;
                mat->shading_toony = 0.55f;
                mat->rim_strength = 0.12f;
            } else if (mat->is_hair) {
                mat->shade_color[0] = mat->base_color[0] * 0.74f;
                mat->shade_color[1] = mat->base_color[1] * 0.72f;
                mat->shade_color[2] = mat->base_color[2] * 0.82f;
                mat->shade_color[3] = mat->base_color[3];
                mat->shading_shift = -0.05f;
                mat->shading_toony = 0.75f;
                mat->rim_strength = 0.26f;
            } else {
                mat->shade_color[0] = mat->base_color[0] * 0.72f;
                mat->shade_color[1] = mat->base_color[1] * 0.73f;
                mat->shade_color[2] = mat->base_color[2] * 0.83f;
                mat->shade_color[3] = mat->base_color[3];
                mat->shading_shift = -0.06f;
                mat->shading_toony = 0.78f;
                mat->rim_strength = 0.20f;
            }
            mat->rim_color[0] = 0.90f; mat->rim_color[1] = 0.94f; mat->rim_color[2] = 1.0f;
            mat->rim_power = 3.2f;
            /* Robin-style silky thin outlines: none on eyes/brows/mouth, delicate on face, crisp thin on hair/clothes */
            if (mat->alpha_mode == UNI_ALPHA_BLEND || mat->is_eye || is_mouth) {
                mat->outline_width = 0.0f;
            } else {
                mat->outline_width = mat->is_face ? 0.00075f : 0.00125f;
                mat->outline_color[0] = 0.16f; mat->outline_color[1] = 0.13f; mat->outline_color[2] = 0.20f;
            }
        }
    }
}

static void compute_rest_world_mats(UniModel *m) {
    for (uint32_t b = 0; b < m->n_bones; b++) {
        UniBone *bn = &m->bones[b];
        float local[16];
        um_m4_trs(local, bn->rest_t, bn->rest_q, bn->rest_s);
        if (bn->parent >= 0 && (uint32_t)bn->parent < b) {
            um_m4_mul(bn->rest_world, m->bones[bn->parent].rest_world, local);
        } else {
            memcpy(bn->rest_world, local, sizeof local);
        }
        um_m4_to_quat(bn->rest_world_q, bn->rest_world);
        if (!bn->has_inv_bind) {
            um_m4_inv(bn->inv_bind, bn->rest_world);
            bn->has_inv_bind = 1;
        }
    }
}

/* Recompute smooth normals if a mesh lacked valid normals. */
static void repair_normals(UniModel *m) {
    int need = 0;
    for (uint32_t v = 0; v < m->n_verts; v++) {
        float l = um_v3_len(m->rest_nrm + 3*v);
        if (l < 0.01f) { need = 1; break; }
    }
    if (!need) {
        for (uint32_t v = 0; v < m->n_verts; v++) um_v3_norm(m->rest_nrm + 3*v);
        return;
    }
    memset(m->rest_nrm, 0, sizeof(float) * 3 * m->n_verts);
    for (uint32_t i = 0; i + 2 < m->n_indices; i += 3) {
        uint32_t i0 = m->indices[i], i1 = m->indices[i+1], i2 = m->indices[i+2];
        if (i0 >= m->n_verts || i1 >= m->n_verts || i2 >= m->n_verts) continue;
        const float *p0 = m->rest_pos + 3*i0, *p1 = m->rest_pos + 3*i1, *p2 = m->rest_pos + 3*i2;
        float e1[3] = {p1[0]-p0[0], p1[1]-p0[1], p1[2]-p0[2]};
        float e2[3] = {p2[0]-p0[0], p2[1]-p0[1], p2[2]-p0[2]};
        float n[3]; um_v3_cross(n, e1, e2);
        for (int k = 0; k < 3; k++) {
            m->rest_nrm[3*i0 + k] += n[k];
            m->rest_nrm[3*i1 + k] += n[k];
            m->rest_nrm[3*i2 + k] += n[k];
        }
    }
    for (uint32_t v = 0; v < m->n_verts; v++) {
        if (um_v3_norm(m->rest_nrm + 3*v) < 1e-6f) {
            m->rest_nrm[3*v] = 0.0f; m->rest_nrm[3*v+1] = 1.0f; m->rest_nrm[3*v+2] = 0.0f;
        }
    }
}

/* Measure how far down from horizontal the rest arms already angle, so T-pose vs A-pose models relax cleanly. */
static float measure_arm_drop(const UniModel *m, UniHumanBone upper, UniHumanBone lower, float side_sign) {
    int bu = m->human_bone[upper], bl = m->human_bone[lower];
    if (bu < 0 || bl < 0) return 0.0f;
    const float *pu = m->bones[bu].rest_world + 12;
    const float *pl = m->bones[bl].rest_world + 12;
    float d[3] = {pl[0]-pu[0], pl[1]-pu[1], pl[2]-pu[2]};
    float horiz = fabsf(d[0] * side_sign);
    if (horiz < 1e-4f && fabsf(d[1]) < 1e-4f) return 0.0f;
    /* positive drop = pointing downward (-Y) */
    return atan2f(-d[1], fmaxf(horiz, 1e-4f));
}

int uni_model_finalize(UniModel *m, char *err, size_t errlen) {
    if (!m || m->n_verts == 0 || m->n_indices == 0) {
        set_err(err, errlen, "empty universal model");
        return -1;
    }
    /* Ensure at least 1 root bone so skinning always has a valid matrix */
    if (m->n_bones == 0) {
        m->bones = calloc(1, sizeof(UniBone));
        if (!m->bones) { set_err(err, errlen, "OOM root bone"); return -1; }
        m->n_bones = 1;
        snprintf(m->bones[0].name, sizeof m->bones[0].name, "Root");
        m->bones[0].parent = -1;
        um_q_id(m->bones[0].rest_q);
        m->bones[0].rest_s[0] = m->bones[0].rest_s[1] = m->bones[0].rest_s[2] = 1.0f;
        um_m4_id(m->bones[0].rest_world);
        um_m4_id(m->bones[0].inv_bind);
        m->bones[0].has_inv_bind = 1;
    }

    compute_rest_world_mats(m);
    repair_normals(m);
    auto_map_humanoid_bones(m);
    auto_map_expressions(m);
    classify_materials(m);

    /* Compute raw AABB */
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (uint32_t v = 0; v < m->n_verts; v++) {
        const float *p = m->rest_pos + 3*v;
        for (int k = 0; k < 3; k++) {
            if (p[k] < lo[k]) lo[k] = p[k];
            if (p[k] > hi[k]) hi[k] = p[k];
        }
    }
    float height = hi[1] - lo[1];
    {
        int hb0 = m->human_bone[UNI_H_HEAD];
        int lf0 = m->human_bone[UNI_H_L_FOOT];
        int rf0 = m->human_bone[UNI_H_R_FOOT];
        if (hb0 >= 0 && (lf0 >= 0 || rf0 >= 0)) {
            float fy = (lf0 >= 0 && rf0 >= 0)
                ? 0.5f * (m->bones[lf0].rest_world[13] + m->bones[rf0].rest_world[13])
                : m->bones[lf0 >= 0 ? lf0 : rf0].rest_world[13];
            float skel_h = (m->bones[hb0].rest_world[13] - fy) / 0.84f;
            if (skel_h > 1e-3f && height > skel_h * 1.18f) {
                height = skel_h;
            }
        }
    }
    float target_h = 1.65f;
    float sc = (height > 1e-4f) ? (target_h / height) : 1.0f;
    float cx = 0.5f * (lo[0] + hi[0]);
    float cz = 0.5f * (lo[2] + hi[2]);
    float cy = lo[1];

    /* Determine facing direction: VRM 0.x models face -Z; rotate 180 deg around Y to face +Z.
     * For generic GLB, check if LeftArm is at -X (facing -Z) vs +X (facing +Z, character's left is +X). */
    float yaw_flip = 0.0f;
    if (m->format == UNI_FMT_VRM0) {
        yaw_flip = (float)M_PI;
    } else if (m->format == UNI_FMT_GLB) {
        int la = m->human_bone[UNI_H_L_UPPER_ARM], ra = m->human_bone[UNI_H_R_UPPER_ARM];
        if (la >= 0 && ra >= 0) {
            float lx = m->bones[la].rest_world[12], rx = m->bones[ra].rest_world[12];
            if (lx < rx) yaw_flip = (float)M_PI;
        }
    }
    int flip180 = fabsf(yaw_flip) > 1.5f;

    m->norm_scale = sc;
    m->norm_offset[0] = -cx;
    m->norm_offset[1] = -cy;
    m->norm_offset[2] = -cz;
    m->norm_yaw_rad = yaw_flip;

    /* Transform vertices, normals, morph deltas, and bones into canonical studio space (+Y up, +Z front, Y_min=0, H=1.65m). */
    float sgn = flip180 ? -1.0f : 1.0f;
    for (uint32_t v = 0; v < m->n_verts; v++) {
        float *p = m->rest_pos + 3*v;
        p[0] = (p[0] - cx) * sc * sgn;
        p[1] = (p[1] - cy) * sc;
        p[2] = (p[2] - cz) * sc * sgn;
        if (flip180) {
            m->rest_nrm[3*v]     = -m->rest_nrm[3*v];
            m->rest_nrm[3*v + 2] = -m->rest_nrm[3*v + 2];
        }
    }
    for (uint32_t d = 0; d < m->n_morph_deltas; d++) {
        m->morph_deltas[d].dx *= sc * sgn;
        m->morph_deltas[d].dy *= sc;
        m->morph_deltas[d].dz *= sc * sgn;
    }

    /* Build normalization matrix N = FlipY180 * Scale(sc) * Translate(-cx, -cy, -cz) and apply to bones */
    float N[16], N_inv[16];
    um_m4_id(N);
    N[0] = sc * sgn; N[5] = sc; N[10] = sc * sgn;
    N[12] = -cx * sc * sgn; N[13] = -cy * sc; N[14] = -cz * sc * sgn;
    um_m4_inv(N_inv, N);

    for (uint32_t b = 0; b < m->n_bones; b++) {
        UniBone *bn = &m->bones[b];
        float nw[16];
        um_m4_mul(nw, N, bn->rest_world);
        memcpy(bn->rest_world, nw, sizeof nw);
        /* Also transform inv_bind: new_inv_bind = old_inv_bind * N_inv */
        float nib[16];
        um_m4_mul(nib, bn->inv_bind, N_inv);
        memcpy(bn->inv_bind, nib, sizeof nib);
    }
    /* Re-derive local TRS in normalized space cleanly so FK reproduces exact rest_world */
    for (uint32_t b = 0; b < m->n_bones; b++) {
        UniBone *bn = &m->bones[b];
        float loc[16];
        if (bn->parent >= 0 && (uint32_t)bn->parent < b) {
            float pinv[16];
            um_m4_inv(pinv, m->bones[bn->parent].rest_world);
            um_m4_mul(loc, pinv, bn->rest_world);
        } else {
            memcpy(loc, bn->rest_world, sizeof loc);
        }
        um_m4_decompose(loc, bn->rest_t, bn->rest_q, bn->rest_s);
        um_m4_to_quat(bn->rest_world_q, bn->rest_world);
    }

    /* Scale collider offsets & radii into normalized space */
    for (uint32_t c = 0; c < m->n_colliders; c++) {
        m->colliders[c].radius *= sc;
    }
    for (uint32_t s = 0; s < m->n_springs; s++) {
        m->springs[s].hit_radius *= sc;
    }

    /* Recompute normalized bounds */
    m->bounds_min[0] = (lo[0] - cx) * sc;
    m->bounds_min[1] = 0.0f;
    m->bounds_min[2] = (lo[2] - cz) * sc;
    m->bounds_max[0] = (hi[0] - cx) * sc;
    m->bounds_max[1] = target_h;
    m->bounds_max[2] = (hi[2] - cz) * sc;
    if (flip180) {
        float t0 = m->bounds_min[0], t2 = m->bounds_min[2];
        m->bounds_min[0] = -m->bounds_max[0]; m->bounds_max[0] = -t0;
        m->bounds_min[2] = -m->bounds_max[2]; m->bounds_max[2] = -t2;
    }

    int hb = m->human_bone[UNI_H_HEAD];
    m->head_y = (hb >= 0) ? (m->bones[hb].rest_world[13] + 0.08f) : (target_h * 0.87f);

    /* Measure actual arm rest angles (+X is character left when facing +Z) */
    m->arm_rest_drop_l = measure_arm_drop(m, UNI_H_L_UPPER_ARM, UNI_H_L_LOWER_ARM,  1.0f);
    m->arm_rest_drop_r = measure_arm_drop(m, UNI_H_R_UPPER_ARM, UNI_H_R_LOWER_ARM, -1.0f);

    /* Auto-detect spring chains & body colliders if model had none (or augment missing colliders) */
    uni_spring_autodetect(m);
    return 0;
}

/* ------------------------------------------------------------------------------------------ */
/* Real-time Animation, World-Space Conjugate Retargeting, Morphing & Skinning                */
/* ------------------------------------------------------------------------------------------ */

int uni_anim_init(UniAnimState *st, const UniModel *m) {
    memset(st, 0, sizeof *st);
    if (!m || m->n_bones == 0 || m->n_verts == 0) return -1;
    st->auto_blink = 1;
    st->look_enabled = 1;
    st->physics_enabled = 1;
    st->blink_timer = 2.0;
    st->rng = 0x51A7C0DEu;

    st->bone_t      = calloc(m->n_bones * 3, sizeof(float));
    st->bone_q      = calloc(m->n_bones * 4, sizeof(float));
    st->bone_s      = calloc(m->n_bones * 3, sizeof(float));
    st->bone_world  = calloc(m->n_bones * 16, sizeof(float));
    st->bone_skin   = calloc(m->n_bones * 16, sizeof(float));
    st->morph_weights = calloc(m->n_morphs > 0 ? m->n_morphs : 1, sizeof(float));
    st->morphed_pos = calloc(m->n_verts * 3, sizeof(float));
    st->skinned_pos = calloc(m->n_verts * 3, sizeof(float));
    st->skinned_nrm = calloc(m->n_verts * 3, sizeof(float));
    if (!st->bone_t || !st->bone_q || !st->bone_s || !st->bone_world || !st->bone_skin ||
        !st->morph_weights || !st->morphed_pos || !st->skinned_pos || !st->skinned_nrm) {
        uni_anim_free(st);
        return -1;
    }
    for (int i = 0; i < UNI_H_COUNT; i++) st->manual_q[i][0] = 1.0f;
    return 0;
}

void uni_anim_free(UniAnimState *st) {
    if (!st) return;
    free(st->bone_t); free(st->bone_q); free(st->bone_s);
    free(st->bone_world); free(st->bone_skin);
    free(st->morph_weights); free(st->morphed_pos);
    free(st->skinned_pos); free(st->skinned_nrm);
    memset(st, 0, sizeof *st);
}

void uni_anim_trigger_mood(UniAnimState *st, UniMood mood, double duration_s) {
    if (!st) return;
    st->mood = mood;
    st->mood_timer = 0.0;
    st->mood_duration = duration_s > 0.2 ? duration_s : 3.2;
    /* Also couple expressive body gestures with moods */
    if (mood == UNI_MOOD_CHEERFUL) uni_anim_trigger_gesture(st, 1, 2.6);
    else if (mood == UNI_MOOD_WARM) uni_anim_trigger_gesture(st, 2, 2.0);
    else if (mood == UNI_MOOD_SURPRISED) uni_anim_trigger_gesture(st, 3, 1.8);
    else if (mood == UNI_MOOD_CONCERNED) uni_anim_trigger_gesture(st, 5, 2.4);
}

void uni_anim_trigger_gesture(UniAnimState *st, int gesture_kind, double duration_s) {
    if (!st) return;
    st->gesture_kind = gesture_kind;
    st->gesture_timer = 0.0;
    st->gesture_duration = duration_s > 0.2 ? duration_s : 2.5;
}

void uni_anim_set_look(UniAnimState *st, float yaw_rad, float pitch_rad) {
    if (!st) return;
    st->target_look_yaw = um_clampf(yaw_rad, -0.75f, 0.75f);
    st->target_look_pitch = um_clampf(pitch_rad, -0.45f, 0.45f);
}

void uni_anim_set_gyro(UniAnimState *st, float gx, float gy) {
    if (!st) return;
    st->gyro_x = um_clampf(gx, -1.0f, 1.0f);
    st->gyro_y = um_clampf(gy, -1.0f, 1.0f);
}

/* Apply a world-space incremental rotation q_world_delta to bone `b` regardless of its local rest axes!
 * Math: R_new_local = R_rest_local * (Q_rw^-1 * Q_delta_world * Q_rw) */
static void apply_world_delta(const UniModel *m, UniAnimState *st, int b, const float q_world_delta[4]) {
    if (b < 0 || (uint32_t)b >= m->n_bones) return;
    const float *qrw = m->bones[b].rest_world_q;
    float qrw_inv[4], tmp[4], q_loc_delta[4], res[4];
    um_q_conj(qrw_inv, qrw);
    um_q_mul(tmp, qrw_inv, q_world_delta);
    um_q_mul(q_loc_delta, tmp, qrw);
    um_q_mul(res, st->bone_q + 4*b, q_loc_delta);
    um_q_norm(res);
    memcpy(st->bone_q + 4*b, res, 16);
}

static void apply_world_euler(const UniModel *m, UniAnimState *st, int b, float yaw_y, float pitch_x, float roll_z) {
    if (b < 0) return;
    float qd[4];
    um_q_euler_yxz(qd, yaw_y, pitch_x, roll_z);
    apply_world_delta(m, st, b, qd);
}

static float smooth_env(double t, double dur, double attack, double release) {
    if (t < 0.0 || t >= dur || dur <= 0.0) return 0.0f;
    float a = attack > 0.0 ? um_clampf((float)(t / attack), 0.0f, 1.0f) : 1.0f;
    float r = release > 0.0 ? um_clampf((float)((dur - t) / release), 0.0f, 1.0f) : 1.0f;
    float e = a < r ? a : r;
    return e * e * (3.0f - 2.0f * e);
}

static double urand01(uint32_t *rng) {
    *rng = (*rng) * 1664525u + 1013904223u;
    return (double)(*rng >> 8) / 16777216.0;
}

static void set_expr(const UniModel *m, UniAnimState *st, UniExprSlot slot, float weight) {
    int idx = m->expr_morph[slot];
    if (idx >= 0 && (uint32_t)idx < m->n_morphs) {
        float w = um_clampf(weight * m->expr_weight_scale[slot], 0.0f, 1.0f);
        if (w > st->morph_weights[idx]) st->morph_weights[idx] = w;
    }
}

void uni_anim_set_action_preset(UniAnimState *st, int preset_0_to_11, int hold_loop) {
    if (!st) return;
    st->vmd_playing = 0;
    st->gesture_kind = (preset_0_to_11 >= 0 && preset_0_to_11 <= 11) ? preset_0_to_11 : 0;
    st->action_loop = hold_loop ? 1 : 0;
    st->gesture_timer = 0.0;
    st->gesture_duration = hold_loop ? 999999.0 : 3.2;
}

void uni_anim_set_manual_bone(UniAnimState *st, int human_slot, float yaw, float pitch, float roll) {
    if (!st || human_slot < 0 || human_slot >= UNI_H_COUNT) return;
    st->manual_rot[human_slot][0] = um_clampf(yaw, -2.6f, 2.6f);
    st->manual_rot[human_slot][1] = um_clampf(pitch, -2.6f, 2.6f);
    st->manual_rot[human_slot][2] = um_clampf(roll, -2.6f, 2.6f);
}

void uni_anim_add_world_rot(UniAnimState *st, int human_slot, const float axis_world[3], float angle_rad) {
    if (!st || human_slot < 0 || human_slot >= UNI_H_COUNT || !axis_world) return;
    if (fabsf(angle_rad) < 1e-5f) return;
    float l = sqrtf(axis_world[0]*axis_world[0] + axis_world[1]*axis_world[1] + axis_world[2]*axis_world[2]);
    if (l < 1e-5f) return;
    float ha = 0.5f * angle_rad, s = sinf(ha) / l;
    float dq[4] = { cosf(ha), axis_world[0]*s, axis_world[1]*s, axis_world[2]*s };
    float cur[4];
    memcpy(cur, st->manual_q[human_slot], 16);
    if (!st->manual_q_used[human_slot]) { cur[0] = 1.0f; cur[1] = cur[2] = cur[3] = 0.0f; }
    float res[4];
    um_q_mul(res, dq, cur); /* left-multiply in world space! */
    um_q_norm(res);
    memcpy(st->manual_q[human_slot], res, 16);
    st->manual_q_used[human_slot] = 1;
}

void uni_anim_set_manual_expr(UniAnimState *st, int expr_slot, float weight) {
    if (!st || expr_slot < 0 || expr_slot >= UNI_E_COUNT) return;
    st->manual_expr[expr_slot] = um_clampf(weight, 0.0f, 1.0f);
}

void uni_anim_reset_manual(UniAnimState *st) {
    if (!st) return;
    memset(st->manual_rot, 0, sizeof st->manual_rot);
    memset(st->manual_q_used, 0, sizeof st->manual_q_used);
    for (int i = 0; i < UNI_H_COUNT; i++) {
        st->manual_q[i][0] = 1.0f;
        st->manual_q[i][1] = st->manual_q[i][2] = st->manual_q[i][3] = 0.0f;
    }
    memset(st->manual_expr, 0, sizeof st->manual_expr);
    st->manual_hips_pos[0] = st->manual_hips_pos[1] = st->manual_hips_pos[2] = 0.0f;
    st->manual_hips_y = 0.0f;
    st->manual_pose_lock = 0;
}

void uni_anim_fk_only(UniAnimState *st, const UniModel *m) {
    if (!st || !m) return;
    for (uint32_t b = 0; b < m->n_bones; b++) {
        float loc[16];
        um_m4_trs(loc, st->bone_t + 3*b, st->bone_q + 4*b, st->bone_s + 3*b);
        int p = m->bones[b].parent;
        if (p >= 0 && (uint32_t)p < b) {
            um_m4_mul(st->bone_world + 16*b, st->bone_world + 16*p, loc);
        } else {
            memcpy(st->bone_world + 16*b, loc, 64);
        }
    }
}

void uni_anim_add_spring_impulse(UniAnimState *st, float ix, float iy, float iz) {
    if (!st) return;
    st->spring_impulse[0] = um_clampf(st->spring_impulse[0] + ix, -8.0f, 8.0f);
    st->spring_impulse[1] = um_clampf(st->spring_impulse[1] + iy, -6.0f, 6.0f);
    st->spring_impulse[2] = um_clampf(st->spring_impulse[2] + iz, -8.0f, 8.0f);
}

void uni_anim_touch_zone(UniAnimState *st, UniTouchZone zone, float rel_x, float rel_y) {
    if (!st) return;
    st->last_zone = zone;
    st->touch_timer = 0.001;
    switch (zone) {
    case UNI_ZONE_HEAD:
        /* 摸头：开心眯眼 + 头部顺着手指轻歪 + 发丝轻弹 */
        st->touch_recoil_yaw   = um_clampf(rel_x * 0.22f, -0.28f, 0.28f);
        st->touch_recoil_pitch = 0.14f;
        st->touch_recoil_roll  = um_clampf(-rel_x * 0.25f, -0.25f, 0.25f);
        st->touch_bounce       = -0.012f;
        uni_anim_add_spring_impulse(st, rel_x * 2.2f, -1.6f, 0.6f);
        uni_anim_trigger_mood(st, UNI_MOOD_WARM, 2.8);
        break;
    case UNI_ZONE_FACE:
        /* 戳脸颊：害羞/微惊扭头 + 眼睑微动 */
        st->touch_recoil_yaw   = rel_x >= 0.0f ? -0.32f : 0.32f;
        st->touch_recoil_pitch = -0.10f + rel_y * 0.12f;
        st->touch_recoil_roll  = rel_x >= 0.0f ? -0.16f : 0.16f;
        st->touch_bounce       = 0.010f;
        uni_anim_add_spring_impulse(st, -rel_x * 3.0f, 0.8f, -1.2f);
        uni_anim_trigger_mood(st, UNI_MOOD_SURPRISED, 2.2);
        break;
    case UNI_ZONE_HAND:
        /* 牵手/手臂：开心挥手回应 */
        st->touch_recoil_yaw   = 0.12f;
        st->touch_recoil_pitch = -0.04f;
        st->touch_recoil_roll  = 0.10f;
        st->touch_bounce       = 0.016f;
        uni_anim_add_spring_impulse(st, 1.8f, 1.0f, 0.8f);
        uni_anim_trigger_mood(st, UNI_MOOD_CHEERFUL, 2.8);
        break;
    case UNI_ZONE_TORSO:
        /* 点身体/腰部：害羞后仰轻抖 + 弹簧物理抖动 */
        st->touch_recoil_yaw   = rel_x >= 0.0f ? -0.20f : 0.20f;
        st->touch_recoil_pitch = -0.16f;
        st->touch_recoil_roll  = rel_x >= 0.0f ? 0.12f : -0.12f;
        st->touch_bounce       = 0.022f;
        uni_anim_add_spring_impulse(st, rel_x * 3.5f, 1.5f, -2.2f);
        uni_anim_trigger_mood(st, UNI_MOOD_CONCERNED, 2.4);
        uni_anim_trigger_gesture(st, 4, 2.0); /* Shy */
        break;
    case UNI_ZONE_LEGS:
        /* 点裙摆/腿部：轻跳回弹 + 裙摆大风吹动效果 */
        st->touch_recoil_yaw   = 0.0f;
        st->touch_recoil_pitch = 0.08f;
        st->touch_recoil_roll  = 0.08f;
        st->touch_bounce       = 0.028f;
        uni_anim_add_spring_impulse(st, rel_x * 4.5f, 2.5f, 3.0f);
        uni_anim_trigger_mood(st, UNI_MOOD_SURPRISED, 2.0);
        break;
    default:
        uni_anim_trigger_mood(st, UNI_MOOD_CHEERFUL, 2.5);
        break;
    }
}

void uni_anim_step(UniAnimState *st, UniModel *m, double dt) {
    if (!st || !m || m->n_bones == 0) return;
    if (dt < 0.0) dt = 0.0;
    if (dt > 0.1) dt = 0.1;
    st->time += dt;

    /* Reset pose to rest */
    for (uint32_t b = 0; b < m->n_bones; b++) {
        memcpy(st->bone_t + 3*b, m->bones[b].rest_t, 12);
        memcpy(st->bone_q + 4*b, m->bones[b].rest_q, 16);
        memcpy(st->bone_s + 3*b, m->bones[b].rest_s, 12);
    }
    if (m->n_morphs > 0) memset(st->morph_weights, 0, sizeof(float) * m->n_morphs);

    float t = (float)st->time;

    /* Smooth look-at + gyroscope fusion */
    float goal_yaw = st->look_enabled ? um_clampf(st->target_look_yaw + st->gyro_x * 0.35f, -0.75f, 0.75f) : 0.0f;
    float goal_pit = st->look_enabled ? um_clampf(st->target_look_pitch + st->gyro_y * 0.25f, -0.40f, 0.40f) : 0.0f;
    float k_look = 1.0f - expf((float)(-dt * 7.5));
    st->cur_look_yaw += (goal_yaw - st->cur_look_yaw) * k_look;
    st->cur_look_pitch += (goal_pit - st->cur_look_pitch) * k_look;

    int h_hips   = m->human_bone[UNI_H_HIPS];
    int h_spine  = m->human_bone[UNI_H_SPINE];
    int h_chest  = m->human_bone[UNI_H_CHEST];
    int h_neck   = m->human_bone[UNI_H_NECK];
    int h_head   = m->human_bone[UNI_H_HEAD];
    int h_lsh    = m->human_bone[UNI_H_L_SHOULDER];
    int h_rsh    = m->human_bone[UNI_H_R_SHOULDER];
    int h_lua    = m->human_bone[UNI_H_L_UPPER_ARM];
    int h_lla    = m->human_bone[UNI_H_L_LOWER_ARM];
    int h_lh     = m->human_bone[UNI_H_L_HAND];
    int h_rua    = m->human_bone[UNI_H_R_UPPER_ARM];
    int h_rla    = m->human_bone[UNI_H_R_LOWER_ARM];
    int h_rh     = m->human_bone[UNI_H_R_HAND];
    int h_lul    = m->human_bone[UNI_H_L_UPPER_LEG];
    int h_lll    = m->human_bone[UNI_H_L_LOWER_LEG];
    int h_rul    = m->human_bone[UNI_H_R_UPPER_LEG];
    int h_rll    = m->human_bone[UNI_H_R_LOWER_LEG];
    int h_le     = m->human_bone[UNI_H_LEFT_EYE];
    int h_re     = m->human_bone[UNI_H_RIGHT_EYE];

    /* 0. VMD Dance / Motion Playback Mode (takes over base pose cleanly when active!) */
    if (st->vmd && st->vmd_playing) {
        st->vmd_time += dt;
        const float desired_drop = 0.52f; /* MMD VMD assumes A-pose (~30 deg); adjust T-pose models automatically */
        float add_l = um_clampf(desired_drop - m->arm_rest_drop_l, 0.0f, 0.85f);
        float add_r = um_clampf(desired_drop - m->arm_rest_drop_r, 0.0f, 0.85f);
        if (h_lua >= 0 && add_l > 0.01f) apply_world_euler(m, st, h_lua, 0.0f, 0.0f, -add_l);
        if (h_rua >= 0 && add_r > 0.01f) apply_world_euler(m, st, h_rua, 0.0f, 0.0f,  add_r);

        for (int slot = 0; slot < UNI_H_COUNT; slot++) {
            int bi = m->human_bone[slot];
            if (bi < 0) continue;
            float qd[4], pd[3];
            if (vmd_sample_bone(st->vmd, (UniHumanBone)slot, st->vmd_time, st->vmd_loop, qd, pd)) {
                apply_world_delta(m, st, bi, qd);
                if (slot == UNI_H_HIPS && st->vmd->has_hips_pos) {
                    st->bone_t[3*bi]     += pd[0];
                    st->bone_t[3*bi + 1] += pd[1];
                    st->bone_t[3*bi + 2] += pd[2];
                }
            }
        }
        for (int e = 0; e < UNI_E_COUNT; e++) {
            float w = vmd_sample_morph(st->vmd, (UniExprSlot)e, st->vmd_time, st->vmd_loop);
            if (w > 0.001f) set_expr(m, st, (UniExprSlot)e, w);
        }
    } else {
        /* 1. Robin-Grade Lifelike Contrapposto Anime Idol Idle (natural S-curve weight shift + soft knees + breathing) */
        float idle_k = st->manual_pose_lock ? 0.15f : 1.0f;
        float breath = sinf(t * 1.95f) * idle_k;
        float sway   = sinf(t * 0.72f) * idle_k;
        float sway2  = cosf(t * 1.08f) * idle_k;
        float shift  = (0.65f + 0.35f * sinf(t * 0.42f)) * idle_k; /* graceful weight-shift bias */

        /* Subtle contrapposto hip & leg poise so character never stands stiffly like a mannequin */
        if (h_hips >= 0) {
            st->bone_t[3*h_hips + 1] += breath * 0.0055f - 0.008f * idle_k;
            apply_world_euler(m, st, h_hips,
                              (0.055f * shift + sway * 0.032f),
                              0.015f * idle_k,
                              (-0.042f * shift + sway * 0.018f));
        }
        if (h_lul >= 0) apply_world_euler(m, st, h_lul,  0.04f * idle_k, -0.04f * shift,  0.035f * shift);
        if (h_lll >= 0) apply_world_euler(m, st, h_lll,  0.0f,            0.07f * shift,  0.0f);
        if (h_rul >= 0) apply_world_euler(m, st, h_rul, -0.05f * idle_k,  0.02f * shift, -0.020f * shift);
        if (h_rll >= 0) apply_world_euler(m, st, h_rll,  0.0f,            0.03f * idle_k, 0.0f);

        if (h_spine >= 0) {
            apply_world_euler(m, st, h_spine,
                              -0.035f * shift - sway * 0.024f + st->cur_look_yaw * 0.14f,
                              breath * 0.024f + st->cur_look_pitch * 0.10f,
                              0.038f * shift - sway * 0.018f);
        }
        if (h_chest >= 0 && h_chest != h_spine) {
            apply_world_euler(m, st, h_chest,
                              -0.025f * shift + st->cur_look_yaw * 0.16f,
                              breath * 0.028f + st->cur_look_pitch * 0.12f,
                              0.024f * shift + sway2 * 0.016f);
        }
        if (h_neck >= 0) {
            apply_world_euler(m, st, h_neck,
                              st->cur_look_yaw * 0.26f + sway2 * 0.020f,
                              st->cur_look_pitch * 0.24f - breath * 0.012f,
                              -0.022f * shift + sway * 0.016f);
        }
        if (h_head >= 0) {
            apply_world_euler(m, st, h_head,
                              st->cur_look_yaw * 0.40f + sinf(t * 0.58f) * 0.042f * idle_k,
                              st->cur_look_pitch * 0.36f + cosf(t * 0.76f) * 0.026f * idle_k - 0.015f * idle_k,
                              (-0.048f * shift + sinf(t * 0.64f) * 0.038f) * idle_k);
        }
        /* PMX flat eye planes clip behind face skin if rotated >3 deg: clamp tightly for PMX! */
        float eye_yaw = (m->format == UNI_FMT_PMX)
            ? um_clampf(st->cur_look_yaw * 0.055f, -0.045f, 0.045f)
            : um_clampf(st->cur_look_yaw * 0.15f, -0.14f, 0.14f);
        float eye_pit = (m->format == UNI_FMT_PMX)
            ? um_clampf(st->cur_look_pitch * 0.035f, -0.032f, 0.032f)
            : um_clampf(st->cur_look_pitch * 0.11f, -0.10f, 0.10f);
        if (h_le >= 0) apply_world_euler(m, st, h_le, eye_yaw, eye_pit, 0.0f);
        if (h_re >= 0) apply_world_euler(m, st, h_re, eye_yaw, eye_pit, 0.0f);

        /* 2. Graceful Feminine Arm Silhouette (relaxed shoulders, softly bent elbows & poised wrists) */
        const float desired_drop = 1.18f;
        float add_drop_l = um_clampf(desired_drop - m->arm_rest_drop_l, 0.0f, 1.28f);
        float add_drop_r = um_clampf(desired_drop - m->arm_rest_drop_r, 0.0f, 1.28f);
        float l_arm_roll  = -add_drop_l - breath * 0.032f + 0.04f * shift;
        float r_arm_roll  =  add_drop_r + breath * 0.032f + 0.03f * shift;
        float l_arm_yaw   =  0.12f + sway * 0.038f;
        float r_arm_yaw   = -0.10f + sway * 0.032f;
        float l_fore_yaw  =  0.28f + breath * 0.035f + 0.04f * shift;
        float r_fore_yaw  = -0.24f - breath * 0.030f;
        float l_fore_roll =  0.10f + sway2 * 0.025f;
        float r_fore_roll = -0.09f - sway2 * 0.025f;

        /* 3. 11 Robin-Inspired Lifelike Expressive Idol Motions */
        if (st->gesture_kind > 0) {
            st->gesture_timer += dt;
            float env = st->action_loop
                ? um_clampf((float)(st->gesture_timer / 0.40), 0.0f, 1.0f)
                : smooth_env(st->gesture_timer, st->gesture_duration, 0.35, 0.50);
            if (!st->action_loop && st->gesture_timer >= st->gesture_duration) {
                st->gesture_kind = 0;
            } else {
                float gt = (float)st->gesture_timer;
                switch (st->gesture_kind) {
                case 1: { /* 舞台轻舞律动 Stage Dance Groove */
                    float beat = sinf(gt * 4.4f);
                    float half = sinf(gt * 2.2f);
                    if (h_hips >= 0) {
                        st->bone_t[3*h_hips + 1] += fabsf(beat) * 0.022f * env;
                        apply_world_euler(m, st, h_hips, half * 0.16f * env, 0.0f, half * 0.09f * env);
                    }
                    if (h_chest >= 0) apply_world_euler(m, st, h_chest, -half * 0.14f * env, beat * 0.05f * env, -half * 0.07f * env);
                    if (h_head >= 0)  apply_world_euler(m, st, h_head, half * 0.10f * env, beat * 0.05f * env, half * 0.12f * env);
                    l_arm_roll = l_arm_roll * (1.0f - env) + (-0.52f + 0.36f * half) * env;
                    r_arm_roll = r_arm_roll * (1.0f - env) + ( 0.52f + 0.36f * half) * env;
                    l_fore_yaw += (0.58f + 0.28f * beat) * env;
                    r_fore_yaw -= (0.58f - 0.28f * beat) * env;
                    set_expr(m, st, UNI_E_HAPPY, 0.55f * env);
                    break;
                }
                case 2: { /* 开心微笑致意 Warm Idol Greeting */
                    float bob = sinf(gt * 2.4f) * env;
                    if (h_spine >= 0) apply_world_euler(m, st, h_spine, 0.0f, 0.14f * env, 0.0f);
                    if (h_chest >= 0) apply_world_euler(m, st, h_chest, 0.04f * env, 0.10f * env, 0.03f * env);
                    if (h_head >= 0)  apply_world_euler(m, st, h_head, -0.05f * env, 0.08f * env + 0.04f * bob, 0.10f * env);
                    r_arm_yaw  -= 0.38f * env;
                    r_fore_yaw -= 0.78f * env;
                    r_fore_roll -= 0.22f * env;
                    set_expr(m, st, UNI_E_HAPPY, 0.60f * env);
                    break;
                }
                case 3: { /* 害羞低头轻晃 Shy Sway */
                    float sw = sinf(gt * 2.2f) * env;
                    l_arm_yaw += 0.34f * env; r_arm_yaw -= 0.34f * env;
                    l_fore_yaw += 0.62f * env; r_fore_yaw -= 0.62f * env;
                    if (h_chest >= 0) apply_world_euler(m, st, h_chest, sw * 0.08f, 0.06f * env, sw * 0.05f);
                    if (h_head >= 0)  apply_world_euler(m, st, h_head, -0.10f * env + sw * 0.05f, 0.13f * env, -0.14f * env);
                    set_expr(m, st, UNI_E_RELAXED, 0.50f * env);
                    break;
                }
                case 4: { /* 托腮思考卖萌 Chin-Rest Think */
                    r_arm_yaw  -= 0.42f * env;
                    r_arm_roll  = r_arm_roll * (1.0f - env) + (0.48f) * env;
                    r_fore_yaw -= 0.96f * env;
                    r_fore_roll -= 0.28f * env;
                    if (h_head >= 0) apply_world_euler(m, st, h_head, 0.08f * env, 0.06f * env, 0.15f * env);
                    break;
                }
                case 5: { /* 优雅转身亮相 Graceful Turn Showcase */
                    if (h_hips >= 0)  apply_world_euler(m, st, h_hips,  0.34f * env, 0.0f, -0.06f * env);
                    if (h_chest >= 0) apply_world_euler(m, st, h_chest, 0.18f * env, -0.04f * env, 0.05f * env);
                    if (h_head >= 0)  apply_world_euler(m, st, h_head, -0.36f * env, -0.02f * env, 0.10f * env);
                    l_arm_roll = l_arm_roll * (1.0f - env) + (-0.68f) * env;
                    l_fore_yaw += 0.55f * env;
                    set_expr(m, st, UNI_E_HAPPY, 0.48f * env);
                    break;
                }
                case 6: { /* 元气轻跃欢呼 Cheerful Bounce */
                    float pop = fabsf(sinf(gt * 5.2f)) * env;
                    if (h_hips >= 0) st->bone_t[3*h_hips + 1] += pop * 0.028f;
                    l_arm_roll = l_arm_roll * (1.0f - env) + (-0.42f + 0.14f * sinf(gt * 5.2f)) * env;
                    r_arm_roll = r_arm_roll * (1.0f - env) + ( 0.42f - 0.14f * sinf(gt * 5.2f)) * env;
                    l_fore_yaw += 0.65f * env; r_fore_yaw -= 0.65f * env;
                    if (h_head >= 0) apply_world_euler(m, st, h_head, 0.0f, -0.08f * env, 0.08f * sinf(gt * 2.6f) * env);
                    set_expr(m, st, UNI_E_HAPPY, 0.65f * env);
                    break;
                }
                case 7: { /* 俏皮叉腰站姿 Sassy Hip Pose */
                    l_arm_roll = l_arm_roll * (1.0f - env) + (-0.55f) * env;
                    r_arm_roll = r_arm_roll * (1.0f - env) + ( 0.55f) * env;
                    l_fore_roll = -0.82f * env; r_fore_roll = 0.82f * env;
                    l_fore_yaw  =  0.24f * env; r_fore_yaw  = -0.24f * env;
                    if (h_hips >= 0)  apply_world_euler(m, st, h_hips, 0.15f * env, 0.0f, -0.09f * env);
                    if (h_chest >= 0) apply_world_euler(m, st, h_chest, -0.10f * env, -0.04f * env, 0.07f * env);
                    if (h_head >= 0)  apply_world_euler(m, st, h_head, -0.05f * env, -0.05f * env, 0.11f * env);
                    set_expr(m, st, UNI_E_HAPPY, 0.52f * env);
                    break;
                }
                case 8: { /* 安静聆听歪头 Gentle Listen */
                    float sw = sinf(gt * 1.8f) * env;
                    if (h_chest >= 0) apply_world_euler(m, st, h_chest, 0.05f * sw, 0.04f * env, 0.04f * env);
                    if (h_head >= 0)  apply_world_euler(m, st, h_head, 0.06f * sw, 0.04f * env, 0.18f * env);
                    l_fore_yaw += 0.42f * env; r_fore_yaw -= 0.42f * env;
                    set_expr(m, st, UNI_E_RELAXED, 0.45f * env);
                    break;
                }
                case 9: { /* 仰望星空舒展 Starlight Gaze */
                    float sw = sinf(gt * 1.6f) * env;
                    if (h_chest >= 0) apply_world_euler(m, st, h_chest, sw * 0.06f, -0.12f * env, 0.0f);
                    if (h_head >= 0)  apply_world_euler(m, st, h_head, sw * 0.08f, -0.16f * env, 0.07f * env);
                    l_arm_roll = l_arm_roll * (1.0f - env) + (-0.72f) * env;
                    r_arm_roll = r_arm_roll * (1.0f - env) + ( 0.72f) * env;
                    l_fore_yaw += 0.35f * env; r_fore_yaw -= 0.35f * env;
                    set_expr(m, st, UNI_E_RELAXED, 0.42f * env);
                    break;
                }
                case 10: { /* 乖巧坐姿展示 Seated Pose */
                    if (h_hips >= 0) st->bone_t[3*h_hips + 1] -= 0.38f * env;
                    if (h_lul >= 0) apply_world_euler(m, st, h_lul,  0.08f * env, -1.42f * env,  0.06f * env);
                    if (h_rul >= 0) apply_world_euler(m, st, h_rul, -0.08f * env, -1.42f * env, -0.06f * env);
                    if (h_lll >= 0) apply_world_euler(m, st, h_lll,  0.0f,         1.45f * env,  0.0f);
                    if (h_rll >= 0) apply_world_euler(m, st, h_rll,  0.0f,         1.45f * env,  0.0f);
                    l_arm_yaw += 0.25f * env; r_arm_yaw -= 0.25f * env;
                    l_fore_yaw += 0.42f * env; r_fore_yaw -= 0.42f * env;
                    break;
                }
                case 11: { /* 柔美挥手致意 Graceful Idol Wave (bent elbow, natural wrist) */
                    float wave = sinf(gt * 5.8f);
                    r_arm_roll  = r_arm_roll  * (1.0f - env) + ( 0.42f) * env;
                    r_arm_yaw   = r_arm_yaw   * (1.0f - env) + (-0.28f) * env;
                    r_fore_roll = r_fore_roll * (1.0f - env) + ( 0.78f + 0.18f * wave) * env;
                    r_fore_yaw  = r_fore_yaw  * (1.0f - env) + (-0.65f) * env;
                    if (h_head >= 0) apply_world_euler(m, st, h_head, 0.06f * env, -0.03f * env, 0.10f * env);
                    if (h_rh >= 0)   apply_world_euler(m, st, h_rh, 0.0f, 0.0f, 0.20f * wave * env);
                    set_expr(m, st, UNI_E_HAPPY, 0.55f * env);
                    break;
                }
                default: break;
                }
            }
        }

        if (h_lsh >= 0) apply_world_euler(m, st, h_lsh, 0.0f, 0.0f, -breath * 0.018f);
        if (h_rsh >= 0) apply_world_euler(m, st, h_rsh, 0.0f, 0.0f,  breath * 0.018f);
        if (h_lua >= 0) apply_world_euler(m, st, h_lua, l_arm_yaw, 0.0f, l_arm_roll);
        if (h_rua >= 0) apply_world_euler(m, st, h_rua, r_arm_yaw, 0.0f, r_arm_roll);
        if (h_lla >= 0) apply_world_euler(m, st, h_lla, l_fore_yaw, 0.0f, l_fore_roll);
        if (h_rla >= 0) apply_world_euler(m, st, h_rla, r_fore_yaw, 0.0f, r_fore_roll);
        if (h_lh  >= 0) apply_world_euler(m, st, h_lh,  0.0f, 0.0f, -0.08f);
        if (h_rh  >= 0) apply_world_euler(m, st, h_rh,  0.0f, 0.0f,  0.08f);
    }

    /* 3.5 Interactive 3D Touch Recoil Impulse (damped spring oscillation!) */
    if (st->touch_timer > 0.0) {
        st->touch_timer += dt;
        double tt = st->touch_timer;
        if (tt > 1.4) {
            st->touch_timer = 0.0;
        } else {
            float damp = expf((float)(-tt * 4.2)) * sinf((float)(tt * 11.5));
            float hold = expf((float)(-tt * 2.5));
            if (h_hips >= 0) st->bone_t[3*h_hips + 1] += st->touch_bounce * damp;
            if (h_head >= 0) apply_world_euler(m, st, h_head,
                                               st->touch_recoil_yaw * hold,
                                               st->touch_recoil_pitch * hold,
                                               st->touch_recoil_roll * hold);
            if (h_chest >= 0) apply_world_euler(m, st, h_chest,
                                                st->touch_recoil_yaw * 0.35f * damp,
                                                st->touch_recoil_pitch * 0.45f * damp,
                                                st->touch_recoil_roll * 0.35f * damp);
        }
    }

    /* 3.8 Manual Pose Studio & Direct On-Model 3D IK Overrides (additive world-space delta!) */
    if (h_hips >= 0) {
        st->bone_t[3*h_hips + 0] += st->manual_hips_pos[0];
        st->bone_t[3*h_hips + 1] += st->manual_hips_y + st->manual_hips_pos[1];
        st->bone_t[3*h_hips + 2] += st->manual_hips_pos[2];
    }
    for (int slot = 0; slot < UNI_H_COUNT; slot++) {
        int bi = m->human_bone[slot];
        if (bi < 0) continue;
        const float *mr = st->manual_rot[slot];
        if (fabsf(mr[0]) + fabsf(mr[1]) + fabsf(mr[2]) > 1e-4f) {
            apply_world_euler(m, st, bi, mr[0], mr[1], mr[2]);
        }
        if (st->manual_q_used[slot]) {
            apply_world_delta(m, st, bi, st->manual_q[slot]);
        }
    }

    /* 4. Facial Expressions (Suppress auto-blink during mood expressions so eyelids NEVER double-stack!) */
    if (st->auto_blink && st->mood == UNI_MOOD_CALM) {
        if (!st->blink_active) {
            st->blink_timer -= dt;
            if (st->blink_timer <= 0.0) {
                st->blink_active = 1;
                st->blink_phase = 0.0;
            }
        } else {
            st->blink_phase += dt / 0.16;
            if (st->blink_phase >= 1.0) {
                st->blink_active = 0;
                st->blink_timer = 2.8 + urand01(&st->rng) * 4.0;
            } else {
                float bw = sinf((float)(st->blink_phase * M_PI));
                bw = bw * bw;
                if (m->expr_morph[UNI_E_BLINK] >= 0) set_expr(m, st, UNI_E_BLINK, bw);
                else { set_expr(m, st, UNI_E_BLINK_L, bw); set_expr(m, st, UNI_E_BLINK_R, bw); }
            }
        }
    }

    if (st->mood != UNI_MOOD_CALM) {
        st->mood_timer += dt;
        float me = smooth_env(st->mood_timer, st->mood_duration, 0.25, 0.55);
        if (st->mood_timer >= st->mood_duration) {
            st->mood = UNI_MOOD_CALM;
        } else {
            switch (st->mood) {
            case UNI_MOOD_WARM:      set_expr(m, st, UNI_E_RELAXED,   0.52f * me); break;
            case UNI_MOOD_CHEERFUL:  set_expr(m, st, UNI_E_HAPPY,     0.62f * me); set_expr(m, st, UNI_E_AA, 0.20f * me); break;
            case UNI_MOOD_SERIOUS:   set_expr(m, st, UNI_E_ANGRY,     0.42f * me); break;
            case UNI_MOOD_URGENT:    set_expr(m, st, UNI_E_ANGRY,     0.55f * me); break;
            case UNI_MOOD_CONCERNED: set_expr(m, st, UNI_E_SAD,       0.50f * me); break;
            /* Keep anime eyes big & bright on surprised: gentle brow/mouth, NEVER squish eyelids! */
            case UNI_MOOD_SURPRISED: set_expr(m, st, UNI_E_SURPRISED, 0.24f * me); set_expr(m, st, UNI_E_OH, 0.34f * me); break;
            default: break;
            }
        }
    }
    for (int e = 0; e < UNI_E_COUNT; e++) {
        if (st->manual_expr[e] > 0.001f) set_expr(m, st, (UniExprSlot)e, st->manual_expr[e]);
    }

    /* 4.5. Apply PMX Grant/Append bone inheritance (twist bones, skirt followers, eye-aim) */
    for (uint32_t b = 0; b < m->n_bones; b++) {
        const UniBone *bn = &m->bones[b];
        if (!bn->grant_flags || bn->grant_parent < 0 || (uint32_t)bn->grant_parent >= m->n_bones) continue;
        int gp = bn->grant_parent;
        float ratio = bn->grant_ratio;
        if (bn->grant_flags & 1) {
            /* Compute grant parent's delta rotation from its rest_q: q_delta = cur_q * conj(rest_q) */
            float rq_inv[4] = { m->bones[gp].rest_q[0], -m->bones[gp].rest_q[1],
                                -m->bones[gp].rest_q[2], -m->bones[gp].rest_q[3] };
            float qd[4];
            um_q_mul(qd, st->bone_q + 4*gp, rq_inv);
            if (qd[0] < 0.0f) { qd[0] = -qd[0]; qd[1] = -qd[1]; qd[2] = -qd[2]; qd[3] = -qd[3]; }
            float w = um_clampf(fabsf(ratio), 0.0f, 1.0f);
            if (ratio < 0.0f) { qd[1] = -qd[1]; qd[2] = -qd[2]; qd[3] = -qd[3]; }
            float qpart[4] = {
                1.0f + (qd[0] - 1.0f) * w,
                qd[1] * w,
                qd[2] * w,
                qd[3] * w
            };
            um_q_norm(qpart);
            float qout[4];
            um_q_mul(qout, st->bone_q + 4*b, qpart);
            um_q_norm(qout);
            memcpy(st->bone_q + 4*b, qout, 16);
        }
        if (bn->grant_flags & 2) {
            for (int k = 0; k < 3; k++) {
                st->bone_t[3*b + k] += (st->bone_t[3*gp + k] - m->bones[gp].rest_t[k]) * ratio;
            }
        }
    }

    /* 5. Forward Kinematics (Pre-Physics) */
    for (uint32_t b = 0; b < m->n_bones; b++) {
        float loc[16];
        um_m4_trs(loc, st->bone_t + 3*b, st->bone_q + 4*b, st->bone_s + 3*b);
        int p = m->bones[b].parent;
        if (p >= 0 && (uint32_t)p < b) {
            um_m4_mul(st->bone_world + 16*b, st->bone_world + 16*p, loc);
        } else {
            memcpy(st->bone_world + 16*b, loc, 64);
        }
    }

    /* 6. Real-Time Hair / Skirt / Ribbon / Tail Spring-Bone Physics */
    if (st->physics_enabled && m->n_springs > 0) {
        uni_spring_step(m, st, dt);
    }

    /* 7. Compute Skinning Matrices (bone_world * inv_bind) */
    for (uint32_t b = 0; b < m->n_bones; b++) {
        um_m4_mul(st->bone_skin + 16*b, st->bone_world + 16*b, m->bones[b].inv_bind);
    }

    /* 8. Apply Active Morph Targets (BlendShapes) */
    const float *src_pos = m->rest_pos;
    int any_morph = 0;
    for (uint32_t s = 0; s < m->n_morphs; s++) {
        float w = st->morph_weights[s];
        if (fabsf(w) < 1e-4f) continue;
        if (!any_morph) {
            memcpy(st->morphed_pos, m->rest_pos, sizeof(float) * 3 * m->n_verts);
            any_morph = 1;
        }
        const UniMorph *mp = &m->morphs[s];
        const UniMorphDelta *dl = m->morph_deltas + mp->delta0;
        for (uint32_t i = 0; i < mp->n_deltas; i++) {
            uint32_t v = dl[i].vert;
            if (v < m->n_verts) {
                st->morphed_pos[3*v]     += w * dl[i].dx;
                st->morphed_pos[3*v + 1] += w * dl[i].dy;
                st->morphed_pos[3*v + 2] += w * dl[i].dz;
            }
        }
    }
    if (any_morph) src_pos = st->morphed_pos;

    /* 9. Tight 4-Bone Linear Blend Skinning (Position + Normal in Single Pass) */
    const uint16_t *jb = m->joints;
    const float *wb = m->weights;
    const float *rn = m->rest_nrm;
    float *op = st->skinned_pos;
    float *on = st->skinned_nrm;
    const float *S = st->bone_skin;
    uint32_t nb = m->n_bones;

    for (uint32_t v = 0; v < m->n_verts; v++, jb += 4, wb += 4) {
        float px = src_pos[3*v], py = src_pos[3*v + 1], pz = src_pos[3*v + 2];
        float nx = rn[3*v],      ny = rn[3*v + 1],      nz = rn[3*v + 2];
        float m0=0,m1=0,m2=0, m4=0,m5=0,m6=0, m8=0,m9=0,m10=0, m12=0,m13=0,m14=0;
        float wsum = 0.0f;
        for (int k = 0; k < 4; k++) {
            float w = wb[k];
            uint16_t b = jb[k];
            if (w <= 1e-6f || b >= nb) continue;
            const float *d = S + 16*(size_t)b;
            m0  += w*d[0];  m1  += w*d[1];  m2  += w*d[2];
            m4  += w*d[4];  m5  += w*d[5];  m6  += w*d[6];
            m8  += w*d[8];  m9  += w*d[9];  m10 += w*d[10];
            m12 += w*d[12]; m13 += w*d[13]; m14 += w*d[14];
            wsum += w;
        }
        if (wsum > 1e-4f) {
            float inv = 1.0f / wsum;
            op[3*v]     = (m0*px + m4*py + m8*pz  + m12) * inv;
            op[3*v + 1] = (m1*px + m5*py + m9*pz  + m13) * inv;
            op[3*v + 2] = (m2*px + m6*py + m10*pz + m14) * inv;
            float rx = m0*nx + m4*ny + m8*nz;
            float ry = m1*nx + m5*ny + m9*nz;
            float rz = m2*nx + m6*ny + m10*nz;
            float nl = sqrtf(rx*rx + ry*ry + rz*rz);
            if (nl > 1e-6f) { float rni = 1.0f / nl; on[3*v] = rx*rni; on[3*v+1] = ry*rni; on[3*v+2] = rz*rni; }
            else { on[3*v] = nx; on[3*v+1] = ny; on[3*v+2] = nz; }
        } else {
            op[3*v] = px; op[3*v + 1] = py; op[3*v + 2] = pz;
            on[3*v] = nx; on[3*v + 1] = ny; on[3*v + 2] = nz;
        }
    }
}
