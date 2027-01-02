/* anydoll_engine.c: Unified dual-engine orchestrator v3.0.0.
 * Features:
 *  - Unrestricted 6-DOF Free Camera (0.05m close-up, ±89.5° pitch, free pan)
 *  - Direct On-Model 13-Handle 3D Pose & 2-Bone CCD IK (works on BOTH Robin .pack AND VRM/GLB/PMX!)
 *  - Real-Time Finger-Grab Cloth/Hair/Skirt/Body Spring Physics & Accurate Hit-Zone Touch (zero empty-bg triggers)
 *  - Full Curated Robin Animation Browser (stiff Authored_Wave removed, 15+ full-body animations unlocked)
 *  - Standard 3D Material / Sub-Mesh Layer Visibility Inspector
 */
#include "anydoll_engine.h"
#include "../robin_core/body.h"
#include "../robin_core/live_app.h"
#include "../robin_core/draw_gl.h"
#include "../robin_core/stocking_lab.h"
#include "../universal/anydoll_types.h"
#include "../universal/uni_gl.h"
#include "../universal/uni_math.h"
#include "../universal/vmd_loader.h"

#include <ctype.h>
#include <math.h>
#include "uni_motion_lib.h"
#define CUSTOM_ANIM_IMPLEMENTATION
#include "custom_anim.h"
#include "hand_toe_pose.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *const UNI_FACE_NAMES[7] = {
    "自然", "开心", "温柔", "生气", "委屈", "惊讶", "嘟嘴/张口"
};

/* 21 full-body anatomical control handles (0..20): every node supports BOTH Move (IK/Translate) & Rotate (FK) + 3D XYZ Gizmo */
static const int UNI_HANDLE_SLOTS[ANYDOLL_HANDLE_COUNT] = {
    UNI_H_HEAD,        /*  0: 头部 */
    UNI_H_NECK,        /*  1: 颈部 */
    UNI_H_CHEST,       /*  2: 胸部 */
    UNI_H_SPINE,       /*  3: 腰部 */
    UNI_H_HIPS,        /*  4: 重心/骨盆 */
    UNI_H_L_SHOULDER,  /*  5: 左锁骨 */
    UNI_H_L_UPPER_ARM, /*  6: 左大臂 */
    UNI_H_L_LOWER_ARM, /*  7: 左肘 */
    UNI_H_L_HAND,      /*  8: 左手 */
    UNI_H_R_SHOULDER,  /*  9: 右锁骨 */
    UNI_H_R_UPPER_ARM, /* 10: 右大臂 */
    UNI_H_R_LOWER_ARM, /* 11: 右肘 */
    UNI_H_R_HAND,      /* 12: 右手 */
    UNI_H_L_UPPER_LEG, /* 13: 左大腿 */
    UNI_H_L_LOWER_LEG, /* 14: 左膝 */
    UNI_H_L_FOOT,      /* 15: 左脚 */
    UNI_H_L_TOES,      /* 16: 左脚尖 */
    UNI_H_R_UPPER_LEG, /* 17: 右大腿 */
    UNI_H_R_LOWER_LEG, /* 18: 右膝 */
    UNI_H_R_FOOT,      /* 19: 右脚 */
    UNI_H_R_TOES       /* 20: 右脚尖 */
};

static const char *const ROBIN_HANDLE_BONES[ANYDOLL_HANDLE_COUNT] = {
    "Bip001 Head",       "Bip001 Neck",       "Bip001 Spine2",    "Bip001 Spine1",   "Bip001 Pelvis",
    "Bip001 L Clavicle", "Bip001 L UpperArm", "Bip001 L Forearm", "Bip001 L Hand",
    "Bip001 R Clavicle", "Bip001 R UpperArm", "Bip001 R Forearm", "Bip001 R Hand",
    "Bip001 L Thigh",    "Bip001 L Calf",     "Bip001 L Foot",    "Bip001 L Toe0",
    "Bip001 R Thigh",    "Bip001 R Calf",     "Bip001 R Foot",    "Bip001 R Toe0"
};

/* Parent handle index for multi-bone CCD IK chains in Move mode (-1 = root) */
static const int HANDLE_PARENT[ANYDOLL_HANDLE_COUNT] = {
    1,  2,  3,  4, -1,
    2,  5,  6,  7,
    2,  9, 10, 11,
    4, 13, 14, 15,
    4, 17, 18, 19
};

typedef struct RobinActionItem {
    char label[64];
    int  is_raw_clip;   /* 0 = motion set index, 1 = raw pk->clips index */
    int  index;
} RobinActionItem;

#define MAX_ROBIN_ACTIONS 32

struct AnyDollEngine {
    AnyDollMode mode;
    int width, height;
    int gpu_tier;
    int gl_ready;

    /* Options & Quality */
    int   bg_theme;
    int   show_floor;
    int   show_outline;
    int   physics_on;
    int   auto_blink;
    int   look_on;
    int   quality_level; /* 0=Standard(1.0x/1K), 1=2K Crisp(1.2x/2K/4xMSAA), 2=Ultra(1.45x/4K) */
    float sharpen;       /* [0..1] CAS + micro-detail crispness */
    float light_azim, light_elev, light_temp, bloom, dof;
    int   custom_light;
    int   paused;
    int   tap_counter;

    /* Mode A: Robin-in-C native pack */
    BodyPack robin_pk;
    uint8_t *robin_look_side;
    size_t   robin_look_len;
    LiveApp  robin_app;
    int      robin_app_ready;
    float    robin_expr[UNI_E_COUNT];
    HandPoseState hand_pose[2]; /* 0=Left, 1=Right */
    ToePoseState  toe_pose[2];  /* 0=Left, 1=Right */
    DrawGL  *robin_gl;
    int      robin_shoes_hidden;
    int      robin_clothes_hidden;
    int      robin_outer_hidden;
    int      robin_skirt_hidden;
    int      robin_inner_bare;
    int      stocking_on;
    float    stocking_rgb[3];
    float    stocking_denier;
    int      stocking_style;
    float    stocking_l;
    float    stocking_r;
    int      stocking_tear_count;
    float    stocking_tear_pos[12 * 4];
    float    stocking_tear_cfg[12 * 4];
    float    stocking_tear_nrm[12 * 4];
    float    stocking_stiffness;
    float    stocking_toughness;
    float    stocking_run_tendency;
    float    stocking_tension;
    float    stocking_adhesion;
    int      stocking_pull_wrinkles;
    StockingLab stocking_lab;
    uint32_t stocking_lab_uploaded_ver;
    uint32_t stocking_lab_ubo_ver;
    int      sp_grabbing;
    int      sp_active;
    int      sp_tear_idx;
    float    sp_anchor_world[3];
    float    sp_anchor_wnrm[3];
    float    sp_anchor_rest[3];
    float    sp_anchor_rnrm[3];
    float    sp_grab_depth;
    float    sp_tent_r;
    float    sp_target_disp[3];
    float    sp_disp[3];
    float    sp_vel[3];
    float    sp_strain;
    float    sp_cooldown;
    int      hold_active;
    int      hold_zone;
    int      hold_is_stocking;
    int      hold_soft_idx;
    int      hold_bone_idx;
    float    hold_depth;
    float    hold_anchor_world[3];
    float    hold_anchor_wnrm[3];
    float    hold_anchor_arm[3];
    float    hold_target_world[3];
    float    outer_peel;
    float    skirt_peel;
    float    shoe_pull_acc;
    int      peel_active_zone;
    RobinActionItem robin_actions[MAX_ROBIN_ACTIONS];
    int      n_robin_actions;

    /* Custom Looping Keyframe Animation Studio */
    CustomAnimClip custom_anim;

    /* Mode B: Universal model + optional VMD dance + baked Robin motion library */
    UniModel     uni_model;
    UniAnimState uni_anim;
    UniCamera    uni_cam;
    UniGL       *uni_gl;
    VmdMotion    vmd;
    int          has_vmd;
    UniMotionLib motion_lib;
    int          has_motion_lib;
};

static void set_err(char *err, size_t n, const char *msg) {
    if (err && n) snprintf(err, n, "%s", msg ? msg : "");
}

static int ci_has(const char *hay, const char *ndl) {
    if (!hay || !ndl || !ndl[0]) return 0;
    size_t nl = strlen(ndl);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)ndl[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static void build_robin_action_list(AnyDollEngine *e) {
    e->n_robin_actions = 0;
    if (!e->robin_app_ready) return;

    /* 1. Add smooth curated motion sets (explicitly skipping stiff Authored_Wave!) */
    int nsets = live_app_gesture_count(&e->robin_app);
    for (int i = 0; i < nsets && e->n_robin_actions < MAX_ROBIN_ACTIONS; i++) {
        const char *sn = live_app_gesture_name(&e->robin_app, i);
        if (!sn || !sn[0]) continue;
        if (ci_has(sn, "Authored_Wave")) continue; /* Removed per user feedback */
        if (ci_has(sn, "MC_Heart")) continue;      /* Removed: lacks transition frames */
        RobinActionItem *it = &e->robin_actions[e->n_robin_actions++];
        it->is_raw_clip = 0;
        it->index = i;
        if (ci_has(sn, "Happy"))         snprintf(it->label, sizeof it->label, "开心微笑 (交互动作)");
        else if (ci_has(sn, "Shy"))      snprintf(it->label, sizeof it->label, "害羞低头 (交互动作)");
        else if (ci_has(sn, "Surprise")) snprintf(it->label, sizeof it->label, "惊讶回应 (交互动作)");
        else if (ci_has(sn, "Think"))    snprintf(it->label, sizeof it->label, "托腮思考 (交互动作)");
        else                             snprintf(it->label, sizeof it->label, "%s", sn);
    }

    /* 2. Unlock rich full-body Honkai/ZZZ raw animations inside robin.pack! */
    static const struct { const char *key; const char *label; } RAW_PICKS[] = {
        { "Gacha_Start",           "抽卡优雅登场" },
        { "Gacha_Loop_02",         "舞台歌唱律动" },
        { "HSRTactic_SpecialSkill","终结技华丽演出" },
        { "Idle_AFK",              "休闲轻舞待机" },
        { "UI_CharSel_Start",      "角色亮相转身" },
        { "UI_Skill",              "技能展示姿态" },
        { "UI_Detail",             "细节欣赏姿态" },
        { "UI_Equipment",          "装备展示姿态" },
        { "UI_MainPage_01",        "主页优雅站姿" },
        { "QuestStart",            "出发致意动作" },
        { "SwitchIn_Normal",       "轻盈切入登场" }
    };
    for (size_t k = 0; k < sizeof(RAW_PICKS) / sizeof(RAW_PICKS[0]) && e->n_robin_actions < MAX_ROBIN_ACTIONS; k++) {
        for (uint32_t c = 0; c < e->robin_pk.n_clips; c++) {
            const char *cn = body_str(&e->robin_pk, e->robin_pk.clips[c].name);
            if (cn && strstr(cn, RAW_PICKS[k].key) != NULL) {
                RobinActionItem *it = &e->robin_actions[e->n_robin_actions++];
                it->is_raw_clip = 1;
                it->index = (int)c;
                snprintf(it->label, sizeof it->label, "%s", RAW_PICKS[k].label);
                break;
            }
        }
    }
}

static void apply_quality_internal(AnyDollEngine *e) {
    if (!e) return;
    int q = e->quality_level;
    if (q < 0) q = 0;
    if (q > 2) q = 2;
    /* Tuned for crisp cloth/lace detail without thermal throttling on mobile flagships */
    float scale = (q == 0) ? 1.0f : (q == 1 ? 1.20f : 1.45f);
    int sh_sz   = (q == 0) ? 1024 : (q == 1 ? 2048  : 4096);
    float sharp = um_clampf(e->sharpen, 0.0f, 1.0f);

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_gl) {
        RobinGpuTier tier = (q == 0) ? ROBIN_GPU_MEDIUM : (q == 1 ? ROBIN_GPU_HIGH : ROBIN_GPU_ULTRA);
        draw_gl_set_tier(e->robin_gl, tier);
        draw_gl_set_crispness(e->robin_gl, scale, sharp);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_gl) {
        uni_gl_set_quality(e->uni_gl, scale, sharp, sh_sz);
    }
}

static void unload_current(AnyDollEngine *e) {
    anydoll_gl_release(e);
    if (e->has_vmd) {
        vmd_free(&e->vmd);
        e->has_vmd = 0;
    }
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        if (e->robin_app_ready) { live_app_free(&e->robin_app); e->robin_app_ready = 0; }
        body_free(&e->robin_pk);
        free(e->robin_look_side); e->robin_look_side = NULL; e->robin_look_len = 0;
        e->n_robin_actions = 0;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_free(&e->uni_anim);
        uni_model_free(&e->uni_model);
    }
    custom_anim_clear(&e->custom_anim);
    htp_hand_reset(&e->hand_pose[0]);
    htp_hand_reset(&e->hand_pose[1]);
    htp_toe_reset(&e->toe_pose[0]);
    htp_toe_reset(&e->toe_pose[1]);
    memset(e->robin_expr, 0, sizeof e->robin_expr);
    e->mode = ANYDOLL_MODE_NONE;
}

AnyDollEngine *anydoll_create(void) {
    AnyDollEngine *e = calloc(1, sizeof(AnyDollEngine));
    if (!e) return NULL;
    e->width = 1080; e->height = 1920;
    e->gpu_tier = ROBIN_GPU_AUTO;
    e->bg_theme = 0;
    e->show_floor = 1;
    e->show_outline = 1;
    e->physics_on = 1;
    e->auto_blink = 1;
    e->look_on = 1;
    e->stocking_on = 0;
    e->stocking_rgb[0] = 0.05f; e->stocking_rgb[1] = 0.045f; e->stocking_rgb[2] = 0.055f;
    e->stocking_denier = 0.35f;
    e->stocking_style = 0;
    e->stocking_l = 0.82f;
    e->stocking_r = 0.82f;
    e->stocking_stiffness = 0.50f;
    e->stocking_toughness = 0.50f;
    e->stocking_run_tendency = 1.00f;
    e->stocking_tension = 1.00f;
    e->stocking_adhesion = 0.12f;
    e->stocking_pull_wrinkles = 1;
    stocking_lab_init(&e->stocking_lab);
    e->stocking_lab_uploaded_ver = 0;
    e->sp_tear_idx = -1;
    e->outer_peel = 0.0f;
    e->skirt_peel = 0.0f;
    e->shoe_pull_acc = 0.0f;
    e->peel_active_zone = 0;
    e->quality_level = 1; /* Default 2K Crisp (1.20x SSAA + 2K shadow + 4x MSAA + CAS, sharp & cool!) */
    e->sharpen = 0.72f;
    e->light_azim = 28.0f;
    e->light_elev = 32.0f;
    e->light_temp = 0.0f;
    e->bloom = 0.18f;
    e->dof = 0.0f;
    e->custom_light = 0;
    custom_anim_init(&e->custom_anim);
    return e;
}

void anydoll_destroy(AnyDollEngine *e) {
    if (!e) return;
    custom_anim_free(&e->custom_anim);
    unload_current(e);
    if (e->has_motion_lib) {
        uni_motion_lib_free(&e->motion_lib);
        e->has_motion_lib = 0;
    }
    free(e);
}

static void apply_robin_bg(AnyDollEngine *e) {
    if (!e->robin_gl) return;
    static const float BG[4][4] = {
        {0.035f, 0.052f, 0.105f, 1.0f},
        {0.945f, 0.948f, 0.962f, 1.0f},
        {0.090f, 0.045f, 0.130f, 1.0f},
        {0.000f, 0.000f, 0.000f, 0.0f}
    };
    int t = (e->bg_theme >= 0 && e->bg_theme < 4) ? e->bg_theme : 0;
    draw_gl_set_background(e->robin_gl, BG[t][0], BG[t][1], BG[t][2], BG[t][3], e->show_floor);
}

static void sync_universal_liquid_bounds(AnyDollEngine *e) {
    if (!e || e->mode != ANYDOLL_MODE_UNIVERSAL) return;
    const UniModel *m = &e->uni_model;
    float yf = m->bounds_min[1];
    float yt = m->bounds_max[1];
    float h = yt - yf;
    if (h < 0.40f) { yf = 0.0f; yt = 1.65f; h = 1.65f; }
    float yh = yf + h * 0.55f;
    float lx_hi = h * 0.055f, lx_lo = h * 0.062f;
    float lz_hi = 0.0f, lz_lo = 0.0f;
    int got_hi = 0, got_lo = 0;
    if (e->uni_anim.bone_world) {
        int b_hip = m->human_bone[UNI_H_HIPS];
        int b_lu  = m->human_bone[UNI_H_L_UPPER_LEG];
        int b_ru  = m->human_bone[UNI_H_R_UPPER_LEG];
        int b_lf  = m->human_bone[UNI_H_L_FOOT];
        int b_rf  = m->human_bone[UNI_H_R_FOOT];
        if (b_hip >= 0) {
            float hy = e->uni_anim.bone_world[(size_t)b_hip * 16 + 13];
            if (hy > yf + h * 0.35f && hy < yf + h * 0.72f) yh = hy + h * 0.04f;
        }
        if (b_lu >= 0 && b_ru >= 0) {
            float dx = fabsf(e->uni_anim.bone_world[(size_t)b_lu * 16 + 12] -
                             e->uni_anim.bone_world[(size_t)b_ru * 16 + 12]) * 0.5f;
            float dz = 0.5f * (e->uni_anim.bone_world[(size_t)b_lu * 16 + 14] +
                               e->uni_anim.bone_world[(size_t)b_ru * 16 + 14]);
            if (dx > 0.025f && dx < 0.28f) { lx_hi = dx; lz_hi = dz; got_hi = 1; }
        }
        if (b_lf >= 0 && b_rf >= 0) {
            float dx = fabsf(e->uni_anim.bone_world[(size_t)b_lf * 16 + 12] -
                             e->uni_anim.bone_world[(size_t)b_rf * 16 + 12]) * 0.5f;
            float dz = 0.5f * (e->uni_anim.bone_world[(size_t)b_lf * 16 + 14] +
                               e->uni_anim.bone_world[(size_t)b_rf * 16 + 14]);
            if (dx > 0.025f && dx < 0.28f) { lx_lo = dx; lz_lo = dz; got_lo = 1; }
        }
    }
    /* Automatic rest-mesh leg-centroid fallback for custom-rigged PMX/VRM models without standard leg bone names */
    if ((!got_hi || !got_lo) && m->rest_pos && m->n_verts >= 16) {
        float lh = fmaxf(yh - yf, 0.25f);
        double sx_lo = 0.0, sz_lo = 0.0, sx_hi = 0.0, sz_hi = 0.0;
        int n_lo = 0, n_hi = 0;
        for (uint32_t i = 0; i < m->n_verts; i++) {
            float vx = m->rest_pos[i * 3 + 0];
            float vy = m->rest_pos[i * 3 + 1];
            float vz = m->rest_pos[i * 3 + 2];
            float ax = fabsf(vx);
            if (ax < 0.015f || ax > h * 0.22f) continue;
            float t = (vy - yf) / lh;
            if (t >= 0.08f && t <= 0.32f) { sx_lo += ax; sz_lo += vz; n_lo++; }
            else if (t >= 0.58f && t <= 0.86f) { sx_hi += ax; sz_hi += vz; n_hi++; }
        }
        if (!got_lo && n_lo >= 12) {
            lx_lo = (float)(sx_lo / (double)n_lo);
            lz_lo = (float)(sz_lo / (double)n_lo);
        }
        if (!got_hi && n_hi >= 12) {
            lx_hi = (float)(sx_hi / (double)n_hi);
            lz_hi = (float)(sz_hi / (double)n_hi);
        }
    }
    if (lz_hi < -0.15f) lz_hi = -0.15f; else if (lz_hi > 0.15f) lz_hi = 0.15f;
    if (lz_lo < -0.15f) lz_lo = -0.15f; else if (lz_lo > 0.15f) lz_lo = 0.15f;
    float tr = fmaxf(0.08f, fminf(0.22f, (m->bounds_max[0] - m->bounds_min[0]) * 0.24f));
    stocking_lab_set_bounds(&e->stocking_lab, yf, yh, yt, lx_hi, lx_lo, tr, 0);
    stocking_lab_set_leg_z(&e->stocking_lab, lz_hi, lz_lo);
    if (m->rest_pos && m->n_verts >= 16) {
        stocking_lab_build_profile(&e->stocking_lab, m->rest_pos, m->n_verts, 0);
    }
    if (e->uni_gl) {
        uni_gl_set_liquid_bounds(e->uni_gl,
                                 e->stocking_lab.bounds.y_foot,
                                 e->stocking_lab.bounds.y_hip,
                                 e->stocking_lab.bounds.y_top,
                                 e->stocking_lab.bounds.leg_x_hi,
                                 e->stocking_lab.bounds.leg_x_lo);
        uni_gl_set_leg_z(e->uni_gl,
                         e->stocking_lab.bounds.leg_z_hi,
                         e->stocking_lab.bounds.leg_z_lo);
    }
}

static int pack_liquid_air_particles(const StockingLab *lab, float out_8f[SLAB_MAX_AIR * 8]) {
    if (!lab || !out_8f) return 0;
    int cnt = 0;
    for (int i = 0; i < SLAB_MAX_AIR && cnt < 96; i++) {
        const SlabAirDrop *a = &lab->air[i];
        if (!a->active || a->life <= 0.0f) continue;
        float *o = out_8f + cnt * 8;
        o[0] = a->pos[0]; o[1] = a->pos[1]; o[2] = a->pos[2];
        o[3] = a->vel[0]; o[4] = a->vel[1]; o[5] = a->vel[2];
        o[6] = a->radius;
        float lr = a->max_life > 1e-4f ? (a->life / a->max_life) : 1.0f;
        o[7] = lr > 1.0f ? 1.0f : (lr < 0.0f ? 0.0f : lr);
        cnt++;
    }
    cnt = stocking_lab_pack_strands(lab, out_8f, cnt, 96);
    return cnt;
}

static int finalize_universal(AnyDollEngine *e, char *err, size_t errlen) {
    if (uni_anim_init(&e->uni_anim, &e->uni_model) != 0) {
        uni_model_free(&e->uni_model);
        set_err(err, errlen, "OOM universal anim state");
        return -1;
    }
    e->uni_anim.motion_lib = e->has_motion_lib ? &e->motion_lib : NULL;
    e->uni_anim.physics_enabled = e->physics_on;
    e->uni_anim.auto_blink = e->auto_blink;
    e->uni_anim.look_enabled = e->look_on;
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;
    uni_cam_fit(&e->uni_cam, &e->uni_model, asp);
    uni_anim_step(&e->uni_anim, &e->uni_model, 0.016);
    e->mode = ANYDOLL_MODE_UNIVERSAL;
    stocking_lab_dry(&e->stocking_lab);
    sync_universal_liquid_bounds(e);
    e->stocking_lab_uploaded_ver = 0;
    if (e->gl_ready) {
        return anydoll_gl_init(e, e->width, e->height, e->gpu_tier, err, errlen);
    }
    return 0;
}

int anydoll_load_demo(AnyDollEngine *e, char *err, size_t errlen) {
    if (!e) return -1;
    int was_gl = e->gl_ready;
    unload_current(e);
    e->gl_ready = was_gl;
    if (uni_build_demo_mascot(&e->uni_model, err, errlen) != 0) return -1;
    return finalize_universal(e, err, errlen);
}

int anydoll_load_glb_vrm(AnyDollEngine *e, const char *path, char *err, size_t errlen) {
    if (!e || !path) return -1;
    int was_gl = e->gl_ready;
    unload_current(e);
    e->gl_ready = was_gl;
    if (uni_load_glb_vrm_file(&e->uni_model, path, err, errlen) != 0) return -1;
    return finalize_universal(e, err, errlen);
}

int anydoll_load_pmx(AnyDollEngine *e, const char *path, char *err, size_t errlen) {
    if (!e || !path) return -1;
    int was_gl = e->gl_ready;
    unload_current(e);
    e->gl_ready = was_gl;
    if (uni_load_pmx_file(&e->uni_model, path, err, errlen) != 0) return -1;
    return finalize_universal(e, err, errlen);
}

int anydoll_load_robin_pack(AnyDollEngine *e, const char *pack_path, const char *look_side_path, char *err, size_t errlen) {
    if (!e || !pack_path) return -1;
    int was_gl = e->gl_ready;
    unload_current(e);
    e->gl_ready = was_gl;

    if (body_load(&e->robin_pk, pack_path, err, errlen) != 0) return -1;
    if (look_side_path && look_side_path[0]) {
        FILE *f = fopen(look_side_path, "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            long sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (sz > 64) {
                e->robin_look_side = malloc((size_t)sz);
                if (e->robin_look_side && fread(e->robin_look_side, 1, (size_t)sz, f) == (size_t)sz) {
                    e->robin_look_len = (size_t)sz;
                } else {
                    free(e->robin_look_side); e->robin_look_side = NULL; e->robin_look_len = 0;
                }
            }
            fclose(f);
        }
    }

    double asp = (e->width > 0 && e->height > 0) ? (double)e->width / (double)e->height : 0.5625;
    if (live_app_init(&e->robin_app, &e->robin_pk, 1, e->auto_blink, asp, err, errlen) != 0) {
        body_free(&e->robin_pk);
        free(e->robin_look_side); e->robin_look_side = NULL; e->robin_look_len = 0;
        return -1;
    }
    e->robin_app.look_cam = e->look_on;
    e->robin_app.paused = e->paused;
    live_app_set_physics(&e->robin_app, e->physics_on);
    e->robin_app_ready = 1;
    e->mode = ANYDOLL_MODE_ROBIN_PACK;
    stocking_lab_set_bounds(&e->stocking_lab, 0.0f, 0.96f, 1.64f, 0.080f, 0.115f, 0.125f, 1);
    stocking_lab_set_leg_z(&e->stocking_lab, -0.010f, 0.016f);
    if (e->robin_pk.pt_pos && e->robin_pk.n_points >= 16) {
        stocking_lab_build_profile(&e->stocking_lab, e->robin_pk.pt_pos, e->robin_pk.n_points, 1);
    }
    build_robin_action_list(e);
    if (e->gl_ready) {
        return anydoll_gl_init(e, e->width, e->height, e->gpu_tier, err, errlen);
    }
    return 0;
}

int anydoll_load_vmd(AnyDollEngine *e, const char *vmd_path, char *err, size_t errlen) {
    if (!e || !vmd_path) { set_err(err, errlen, "invalid VMD path"); return -1; }
    if (e->mode != ANYDOLL_MODE_UNIVERSAL) {
        set_err(err, errlen, "VMD 舞蹈仅支持 VRM / GLB / PMX 模型");
        return -1;
    }
    VmdMotion next;
    memset(&next, 0, sizeof next);
    if (vmd_load_file(&next, vmd_path, err, errlen) != 0) return -1;
    if (e->has_vmd) vmd_free(&e->vmd);
    e->vmd = next;
    e->has_vmd = 1;
    e->uni_anim.vmd = &e->vmd;
    e->uni_anim.vmd_time = 0.0;
    e->uni_anim.vmd_playing = 1;
    e->uni_anim.vmd_loop = 1;
    e->uni_anim.manual_pose_lock = 0;
    return 0;
}

void anydoll_stop_vmd(AnyDollEngine *e) {
    if (!e) return;
    e->uni_anim.vmd = NULL;
    e->uni_anim.vmd_playing = 0;
    e->uni_anim.vmd_time = 0.0;
    if (e->has_vmd) {
        vmd_free(&e->vmd);
        e->has_vmd = 0;
    }
}

int anydoll_has_vmd(const AnyDollEngine *e) {
    return (e && e->has_vmd && e->uni_anim.vmd_playing) ? 1 : 0;
}

int anydoll_load_motion_lib(AnyDollEngine *e, const char *umo_path) {
    if (!e || !umo_path || !umo_path[0]) return -1;
    UniMotionLib next;
    memset(&next, 0, sizeof next);
    if (uni_motion_lib_load_file(&next, umo_path) != 0) return -1;
    if (e->has_motion_lib) uni_motion_lib_free(&e->motion_lib);
    e->motion_lib = next;
    e->has_motion_lib = 1;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        e->uni_anim.motion_lib = &e->motion_lib;
    }
    return 0;
}

int anydoll_gl_init(AnyDollEngine *e, int width, int height, int gpu_tier, char *err, size_t errlen) {
    if (!e) return -1;
    anydoll_gl_release(e);
    e->width = width > 0 ? width : 1;
    e->height = height > 0 ? height : 1;
    e->gpu_tier = gpu_tier;
    e->gl_ready = 1;

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        RobinGpuTier init_tier = (e->quality_level == 0) ? ROBIN_GPU_MEDIUM
                               : (e->quality_level == 1 ? ROBIN_GPU_HIGH : ROBIN_GPU_ULTRA);
        e->robin_gl = draw_gl_create(&e->robin_pk, e->robin_look_side, e->robin_look_len,
                                     e->width, e->height, init_tier, NULL, err, errlen);
        if (!e->robin_gl) return -1;
        stocking_lab_set_bounds(&e->stocking_lab, 0.0f, 0.96f, 1.64f, 0.086f, 0.120f, 0.128f, 1);
        e->stocking_lab_uploaded_ver = 0;
        draw_gl_set_outfit(e->robin_gl, e->robin_shoes_hidden, e->robin_outer_hidden, e->robin_skirt_hidden);
        draw_gl_set_inner_bare(e->robin_gl, e->robin_inner_bare);
        apply_robin_bg(e);
        apply_quality_internal(e);
        live_app_resize(&e->robin_app, (double)e->width / (double)e->height);
        return 0;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        e->uni_gl = uni_gl_create(&e->uni_model, e->width, e->height, err, errlen);
        if (!e->uni_gl) return -1;
        e->stocking_lab_uploaded_ver = 0;
        sync_universal_liquid_bounds(e);
        uni_gl_set_background(e->uni_gl, e->bg_theme, e->show_floor, e->show_outline);
        apply_quality_internal(e);
        uni_cam_fit(&e->uni_cam, &e->uni_model, (float)e->width / (float)e->height);
        return 0;
    }
    return 0;
}

void anydoll_gl_resize(AnyDollEngine *e, int width, int height) {
    if (!e || width <= 0 || height <= 0) return;
    e->width = width; e->height = height;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_gl) {
        draw_gl_resize(e->robin_gl, width, height);
        live_app_resize(&e->robin_app, (double)width / (double)height);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_gl) {
        uni_gl_resize(e->uni_gl, width, height);
        float asp = (float)width / (float)height;
        float old_yaw = e->uni_cam.yaw, old_pitch = e->uni_cam.pitch, old_zoom = e->uni_cam.zoom;
        float old_px = e->uni_cam.pan[0], old_py = e->uni_cam.pan[1];
        uni_cam_fit(&e->uni_cam, &e->uni_model, asp);
        e->uni_cam.yaw = old_yaw; e->uni_cam.pitch = old_pitch; e->uni_cam.zoom = old_zoom;
        e->uni_cam.pan[0] = old_px; e->uni_cam.pan[1] = old_py;
    }
}

void anydoll_gl_release(AnyDollEngine *e) {
    if (!e) return;
    if (e->robin_gl) { draw_gl_destroy(e->robin_gl); e->robin_gl = NULL; }
    if (e->uni_gl)   { uni_gl_destroy(e->uni_gl); e->uni_gl = NULL; }
    e->gl_ready = 0;
}

static void sync_robin_manual_expr(AnyDollEngine *e);

static void apply_custom_anim_frame(AnyDollEngine *e, double dt) {
    if (!e || !e->custom_anim.active || e->custom_anim.count <= 0) return;
    if (e->custom_anim.playing && !e->paused && dt > 0.0) {
        float fdt = (float)(dt < 0.05 ? dt : 0.05);
        custom_anim_step(&e->custom_anim, fdt);
    }
    float hips[3] = { 0.0f, 0.0f, 0.0f };
    int ids[CUSTOM_ANIM_MAX_BONES];
    float qs[CUSTOM_ANIM_MAX_BONES * 4];
    int nb = custom_anim_eval(&e->custom_anim, e->custom_anim.cur_time, hips, ids, qs, CUSTOM_ANIM_MAX_BONES);
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.bone_q_ov && e->robin_app.bone_ov_used) {
        live_app_clear_bone_overrides(&e->robin_app);
        e->robin_app.hips_pos_ov[0] = hips[0];
        e->robin_app.hips_pos_ov[1] = hips[1];
        e->robin_app.hips_pos_ov[2] = hips[2];
        for (int i = 0; i < nb; i++) {
            int b = ids[i];
            if (b >= 0 && (uint32_t)b < e->robin_pk.n_bones) {
                e->robin_app.bone_q_ov[4 * b + 0] = qs[4 * i + 0];
                e->robin_app.bone_q_ov[4 * b + 1] = qs[4 * i + 1];
                e->robin_app.bone_q_ov[4 * b + 2] = qs[4 * i + 2];
                e->robin_app.bone_q_ov[4 * b + 3] = qs[4 * i + 3];
                e->robin_app.bone_ov_used[b] = 1;
            }
        }
        e->robin_app.has_bone_ov = 1;
        e->robin_app.repose = 1;
        e->robin_app.dirty = 1;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_reset_manual(&e->uni_anim);
        e->uni_anim.manual_hips_pos[0] = hips[0];
        e->uni_anim.manual_hips_pos[1] = hips[1];
        e->uni_anim.manual_hips_pos[2] = hips[2];
        for (int i = 0; i < nb; i++) {
            int s = ids[i];
            if (s >= 0 && s < UNI_H_COUNT) {
                e->uni_anim.manual_q[s][0] = qs[4 * i + 0];
                e->uni_anim.manual_q[s][1] = qs[4 * i + 1];
                e->uni_anim.manual_q[s][2] = qs[4 * i + 2];
                e->uni_anim.manual_q[s][3] = qs[4 * i + 3];
                e->uni_anim.manual_q_used[s] = 1;
            }
        }
        e->uni_anim.manual_pose_lock = 1;
    }

    /* Evaluate & apply facial expression + eye gaze keyframe track if present in clip */
    if (custom_anim_has_face_track(&e->custom_anim)) {
        int eslots[CUSTOM_ANIM_MAX_EXPRS];
        float ewgts[CUSTOM_ANIM_MAX_EXPRS];
        int has_gaze = 0;
        float gz[4] = { 0.0f, 0.0f, 0.35f, 0.0f };
        int ne = custom_anim_eval_face(&e->custom_anim, e->custom_anim.cur_time,
                                       eslots, ewgts, CUSTOM_ANIM_MAX_EXPRS, &has_gaze, gz);
        if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
            memset(e->robin_expr, 0, sizeof e->robin_expr);
            int any_expr = 0;
            for (int i = 0; i < ne; i++) {
                if (eslots[i] >= 0 && eslots[i] < UNI_E_COUNT && ewgts[i] > 1e-4f) {
                    e->robin_expr[eslots[i]] = ewgts[i];
                    any_expr = 1;
                }
            }
            if (!any_expr) {
                live_app_clear_shape_overrides(&e->robin_app);
            } else {
                sync_robin_manual_expr(e);
            }
            if (has_gaze) live_app_set_eye_gaze(&e->robin_app, 1, gz[0], gz[1], gz[2], gz[3]);
            else live_app_set_eye_gaze(&e->robin_app, 0, 0.0f, 0.0f, 0.35f, 0.0f);
        } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
            memset(e->uni_anim.manual_expr, 0, sizeof e->uni_anim.manual_expr);
            for (int i = 0; i < ne; i++) {
                if (eslots[i] >= 0 && eslots[i] < UNI_E_COUNT) e->uni_anim.manual_expr[eslots[i]] = ewgts[i];
            }
            if (has_gaze) uni_anim_set_eye_gaze(&e->uni_anim, 1, gz[0], gz[1], gz[2], gz[3]);
            else uni_anim_set_eye_gaze(&e->uni_anim, 0, 0.0f, 0.0f, 0.35f, 0.0f);
        }
    }
}

static void mat4_identity(float m[16]) {
    memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static void extract_orthonormal_axes(const float M[16], float axes[9]) {
    for (int c = 0; c < 3; c++) {
        float x = M[c * 4 + 0], y = M[c * 4 + 1], z = M[c * 4 + 2];
        float l = sqrtf(x * x + y * y + z * z);
        if (l > 1e-6f) {
            axes[c * 3 + 0] = x / l;
            axes[c * 3 + 1] = y / l;
            axes[c * 3 + 2] = z / l;
        } else {
            axes[c * 3 + 0] = (c == 0) ? 1.0f : 0.0f;
            axes[c * 3 + 1] = (c == 1) ? 1.0f : 0.0f;
            axes[c * 3 + 2] = (c == 2) ? 1.0f : 0.0f;
        }
    }
}

static void sync_fluid_scene_state(AnyDollEngine *e) {
    if (!e) return;
    int skirt_on = 0;
    float mouth_open = 0.0f;
    /* v3.9.103: mouth_rest stays strictly in REST space (matches v_rest in fragment shaders & SlabDrop3D);
     * mouth_posed + head_axes + zone_xform map REST -> POSED space for 3D strands & airborne drips. */
    float mouth_rest[3]  = { 0.0f, 1.349f, 0.0645f };
    float mouth_posed[3] = { 0.0f, 1.349f, 0.0645f };
    float head_axes[9]   = { 1.0f, 0.0f, 0.0f,  0.0f, 1.0f, 0.0f,  0.0f, 0.0f, 1.0f };
    float zx[SLAB_NUM_ZONES][16];
    for (int z = 0; z < SLAB_NUM_ZONES; z++) mat4_identity(zx[z]);

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        skirt_on = (!e->robin_skirt_hidden && !e->robin_clothes_hidden) ? 1 : 0;
        const float *ex = e->robin_expr;
        float mo = ex[UNI_E_AA];
        if (ex[UNI_E_OH] > mo) mo = ex[UNI_E_OH];
        if (ex[UNI_E_OU] > mo) mo = ex[UNI_E_OU];
        if (ex[UNI_E_MTH_SHOUT] > mo) mo = ex[UNI_E_MTH_SHOUT];
        if (ex[UNI_E_MTH_LAUGH] * 0.72f > mo) mo = ex[UNI_E_MTH_LAUGH] * 0.72f;
        if (ex[UNI_E_SURPRISED] * 0.85f > mo) mo = ex[UNI_E_SURPRISED] * 0.85f;
        if (e->robin_app.mouth_on) mo = fmaxf(mo, 0.55f);
        mouth_open = um_clampf(mo, 0.0f, 1.0f);
        /* Exact measured Robin lip surface center (Skn_M_Mouth head = 0,1.3537,0.0614; front lip = z 0.0655) */
        mouth_rest[0] = 0.0f; mouth_rest[1] = 1.349f; mouth_rest[2] = 0.0645f;
        memcpy(mouth_posed, mouth_rest, 12);
        int hb = e->robin_app.phys.head.head_bone;
        if (hb >= 0 && (uint32_t)hb < e->robin_pk.n_bones && e->robin_app.fr.deform) {
            const float *M = e->robin_app.fr.deform + (size_t)hb * 16;
            mouth_posed[0] = M[0]*mouth_rest[0] + M[4]*mouth_rest[1] + M[8]*mouth_rest[2]  + M[12];
            mouth_posed[1] = M[1]*mouth_rest[0] + M[5]*mouth_rest[1] + M[9]*mouth_rest[2]  + M[13];
            mouth_posed[2] = M[2]*mouth_rest[0] + M[6]*mouth_rest[1] + M[10]*mouth_rest[2] + M[14];
            extract_orthonormal_axes(M, head_axes);
        }
        if (e->robin_app.fr.deform) {
            static const char *const ZB7[SLAB_NUM_ZONES] = {
                "Bip001 Pelvis", "Bip001 Spine2", "Bip001 Head",
                "Bip001 L Thigh", "Bip001 R Thigh", "Bip001 L Calf", "Bip001 R Calf"
            };
            for (int z = 0; z < SLAB_NUM_ZONES; z++) {
                int bi = body_find_bone(&e->robin_pk, ZB7[z]);
                if (bi < 0 && z == 0) bi = body_find_bone(&e->robin_pk, "Bip001 Spine");
                if (bi >= 0 && (uint32_t)bi < e->robin_pk.n_bones) {
                    memcpy(zx[z], e->robin_app.fr.deform + (size_t)bi * 16, 16 * sizeof(float));
                }
            }
        }
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        const float *me = e->uni_anim.manual_expr;
        float mo = me[UNI_E_AA];
        if (me[UNI_E_OH] > mo) mo = me[UNI_E_OH];
        if (me[UNI_E_OU] > mo) mo = me[UNI_E_OU];
        if (me[UNI_E_MTH_SHOUT] > mo) mo = me[UNI_E_MTH_SHOUT];
        if (me[UNI_E_MTH_LAUGH] * 0.72f > mo) mo = me[UNI_E_MTH_LAUGH] * 0.72f;
        if (me[UNI_E_SURPRISED] * 0.85f > mo) mo = me[UNI_E_SURPRISED] * 0.85f;
        mouth_open = um_clampf(mo, 0.0f, 1.0f);
        float hy = e->uni_model.head_y > 0.1f ? e->uni_model.head_y : (e->stocking_lab.bounds.y_top - 0.14f);
        mouth_rest[0] = 0.0f;
        mouth_rest[1] = hy - 0.055f;
        mouth_rest[2] = 0.072f;
        if (e->stocking_lab.has_profile) {
            /* Clamp mouth_rest.z directly onto the real head front surface profile */
            float y_chin = e->stocking_lab.y_chin > 0.1f ? e->stocking_lab.y_chin : (e->stocking_lab.bounds.y_top - 0.32f);
            float h_span = fmaxf(e->stocking_lab.bounds.y_top - y_chin, 0.12f);
            float ty = slab_clampf((mouth_rest[1] - y_chin) / h_span, 0.0f, 1.0f);
            float hz = e->stocking_lab.head_center[2] +
                       slab_sample_profile(&e->stocking_lab.r_head[0][0], SLAB_PROF_HY, SLAB_PROF_NT,
                                           ty, 1.5707963f, NULL, NULL);
            if (isfinite(hz) && hz > 0.03f && hz < 0.16f) mouth_rest[2] = hz;
        }
        memcpy(mouth_posed, mouth_rest, 12);
        int hbi = e->uni_model.human_bone[UNI_H_HEAD];
        if (e->uni_anim.bone_skin && hbi >= 0 && (uint32_t)hbi < e->uni_model.n_bones) {
            const float *M = e->uni_anim.bone_skin + (size_t)hbi * 16;
            float wx = M[0]*mouth_rest[0] + M[4]*mouth_rest[1] + M[8]*mouth_rest[2]  + M[12];
            float wy = M[1]*mouth_rest[0] + M[5]*mouth_rest[1] + M[9]*mouth_rest[2]  + M[13];
            float wz = M[2]*mouth_rest[0] + M[6]*mouth_rest[1] + M[10]*mouth_rest[2] + M[14];
            if (isfinite(wx) && isfinite(wy) && isfinite(wz)) {
                mouth_posed[0] = wx; mouth_posed[1] = wy; mouth_posed[2] = wz;
                extract_orthonormal_axes(M, head_axes);
            }
        }
        if (e->uni_anim.bone_skin) {
            static const int ZU7[SLAB_NUM_ZONES] = {
                UNI_H_HIPS, UNI_H_CHEST, UNI_H_HEAD,
                UNI_H_L_UPPER_LEG, UNI_H_R_UPPER_LEG, UNI_H_L_LOWER_LEG, UNI_H_R_LOWER_LEG
            };
            for (int z = 0; z < SLAB_NUM_ZONES; z++) {
                int bi = e->uni_model.human_bone[ZU7[z]];
                if (bi >= 0 && (uint32_t)bi < e->uni_model.n_bones) {
                    memcpy(zx[z], e->uni_anim.bone_skin + (size_t)bi * 16, 16 * sizeof(float));
                }
            }
        }
    }
    stocking_lab_set_scene_state_ex(&e->stocking_lab, skirt_on, mouth_open, mouth_rest, mouth_posed, head_axes);
    stocking_lab_set_zone_xforms(&e->stocking_lab, zx);

    /* Fluid 2.0: Bone-bound pose-coupled gravity vector for Torso, Head, L Thigh, R Thigh */
    float zg[4][3];
    for (int z = 0; z < 4; z++) {
        zg[z][0] = e->stocking_lab.grav_dir[0];
        zg[z][1] = e->stocking_lab.grav_dir[1];
        zg[z][2] = e->stocking_lab.grav_dir[2];
    }
    const float *g = e->stocking_lab.grav_dir;
    static const int Z4_MAP[4] = { 1, 2, 3, 4 }; /* Chest, Head, L_Thigh, R_Thigh */
    for (int z = 0; z < 4; z++) {
        const float *M = zx[Z4_MAP[z]];
        /* Inverse rotation = transpose of upper 3x3 (maps world gravity -> rest-space bone gravity) */
        zg[z][0] = M[0]*g[0] + M[1]*g[1] + M[2]*g[2];
        zg[z][1] = M[4]*g[0] + M[5]*g[1] + M[6]*g[2];
        zg[z][2] = M[8]*g[0] + M[9]*g[1] + M[10]*g[2];
    }
    stocking_lab_set_zone_gravity(&e->stocking_lab, zg);
}

void anydoll_step_and_render(AnyDollEngine *e, double dt) {
    if (!e) return;
    if (!e->gl_ready) {
#if defined(ANYDOLL_HEADLESS) || !defined(__ANDROID__)
        if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
            uni_cam_step(&e->uni_cam, (float)dt);
            uni_anim_step(&e->uni_anim, &e->uni_model, e->paused ? 0.0 : dt);
        }
        sync_fluid_scene_state(e);
        if (!e->paused && (e->stocking_lab.active || e->stocking_lab.rain_enabled)) {
            stocking_lab_step(&e->stocking_lab, (float)(dt > 0.0 ? dt : (1.0 / 60.0)));
        }
#endif
        return;
    }
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_gl && e->robin_app_ready) {
        /* Apply continuous finger-hold pinning forces before stepping physics */
        if (e->hold_active && dt > 0.0) {
            float fdt = (float)(dt < 0.033 ? dt : 0.033);
            float d[3] = {
                e->hold_target_world[0] - e->hold_anchor_world[0],
                e->hold_target_world[1] - e->hold_anchor_world[1],
                e->hold_target_world[2] - e->hold_anchor_world[2]
            };
            float dlen = sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
            if (dlen > 0.22f) {
                float sc = 0.22f / dlen;
                d[0] *= sc; d[1] *= sc; d[2] *= sc;
            }
            if (e->hold_bone_idx >= 0) {
                float imp[3] = { d[0] * 14.0f * fdt, d[1] * 14.0f * fdt, d[2] * 14.0f * fdt };
                live_app_phys_impulse_chain(&e->robin_app, e->hold_bone_idx, imp);
            }
            if (e->hold_soft_idx >= 0) {
                float imp[3] = { d[0] * 16.0f * fdt, d[1] * 16.0f * fdt, d[2] * 16.0f * fdt };
                live_app_phys_impulse_soft(&e->robin_app, e->hold_soft_idx, imp);
            }
            if (e->hold_zone == 1 && dlen > 0.005f) {
                float up[3] = { 0.0f, 0.0f, 1.0f }, ax[3];
                rphys_v3cross(ax, up, d);
                live_app_phys_impulse_head(&e->robin_app, ax, 8.0f * fdt);
            }
            e->robin_app.repose = 1;
            e->robin_app.dirty = 1;
        }
        if (e->custom_anim.active && e->custom_anim.playing && !e->paused) {
            apply_custom_anim_frame(e, dt);
        }
        double asp = (double)e->width / (double)(e->height > 0 ? e->height : 1);
        live_app_step(&e->robin_app, dt, asp);
        draw_gl_set_soft_body(e->robin_gl, &e->robin_app.phys.state);
        draw_gl_set_stocking(e->robin_gl, e->stocking_on,
                             e->stocking_rgb[0], e->stocking_rgb[1], e->stocking_rgb[2],
                             e->stocking_denier, e->stocking_style, e->stocking_l, e->stocking_r);
        /* Step v2 elastic pull-tent spring-damper solver */
        if (e->sp_cooldown > 0.0f) {
            e->sp_cooldown -= (float)(dt > 0.0 ? (dt < 0.05 ? dt : 0.05) : 0.0);
            if (e->sp_cooldown < 0.0f) e->sp_cooldown = 0.0f;
        }
        if (e->sp_active) {
            float sdt = (float)(dt > 0.001 ? (dt < 0.033 ? dt : 0.033) : 0.016);
            float omega = 13.0f + 22.0f * e->stocking_stiffness;
            float zeta  = e->sp_grabbing ? 0.90f : (0.44f + 0.30f * e->stocking_adhesion);
            float k = omega * omega;
            float c = 2.0f * zeta * omega;
            for (int ax = 0; ax < 3; ax++) {
                float acc = k * (e->sp_target_disp[ax] - e->sp_disp[ax]) - c * e->sp_vel[ax];
                e->sp_vel[ax]  += acc * sdt;
                e->sp_disp[ax] += e->sp_vel[ax] * sdt;
            }
            float d2 = e->sp_disp[0]*e->sp_disp[0] + e->sp_disp[1]*e->sp_disp[1] + e->sp_disp[2]*e->sp_disp[2];
            float v2 = e->sp_vel[0]*e->sp_vel[0] + e->sp_vel[1]*e->sp_vel[1] + e->sp_vel[2]*e->sp_vel[2];
            float tear_th = (0.022f + 0.056f * e->stocking_toughness) / (0.75f + 0.25f * e->stocking_tension);
            e->sp_strain = sqrtf(d2) / (tear_th > 0.008f ? tear_th : 0.008f);
            if (!e->sp_grabbing && d2 < 6e-8f && v2 < 4e-6f) {
                e->sp_active = 0;
                memset(e->sp_disp, 0, sizeof(e->sp_disp));
                memset(e->sp_vel, 0, sizeof(e->sp_vel));
                e->sp_strain = 0.0f;
            } else {
                e->robin_app.dirty = 1;
            }
        }
        draw_gl_set_stocking_physics(e->robin_gl, e->stocking_stiffness, e->stocking_toughness,
                                     e->stocking_run_tendency, e->stocking_tension,
                                     e->stocking_adhesion, e->stocking_pull_wrinkles);
        draw_gl_set_stocking_tears(e->robin_gl, e->stocking_tear_count,
                                   e->stocking_tear_pos, e->stocking_tear_cfg);
        draw_gl_set_stocking_tear_normals(e->robin_gl, e->stocking_tear_count, e->stocking_tear_nrm);
        if (e->sp_active) {
            draw_gl_set_stocking_pull(e->robin_gl, e->sp_anchor_rest, e->sp_tent_r,
                                      e->sp_disp, e->sp_strain, e->sp_anchor_rnrm);
        } else {
            draw_gl_set_stocking_pull(e->robin_gl, NULL, 0.0f, NULL, 0.0f, NULL);
        }
        sync_fluid_scene_state(e);
        if (!e->paused && (e->stocking_lab.active || e->stocking_lab.rain_enabled)) {
            if (stocking_lab_step(&e->stocking_lab, (float)(dt > 0.0 ? dt : (1.0 / 60.0)))) {
                e->robin_app.dirty = 1;
            }
        }
        draw_gl_set_stocking_liquid(e->robin_gl,
                                    e->stocking_lab.params.color[0],
                                    e->stocking_lab.params.color[1],
                                    e->stocking_lab.params.color[2],
                                    e->stocking_lab.params.opacity);
        if (e->stocking_lab_uploaded_ver != e->stocking_lab.tex_version) {
            draw_gl_set_stocking_wet_tex(e->robin_gl, SLAB_W, SLAB_H,
                                         e->stocking_lab.rgba_tex, e->stocking_lab.active);
            e->stocking_lab_uploaded_ver = e->stocking_lab.tex_version;
        }
        if (e->stocking_lab_ubo_ver != e->stocking_lab.ubo_version) {
            float ubo_buf[SLAB_UBO_FLOATS];
            stocking_lab_pack_gpu_ubo(&e->stocking_lab, ubo_buf);
            draw_gl_set_fluid_ubo(e->robin_gl, ubo_buf);
            e->stocking_lab_ubo_ver = e->stocking_lab.ubo_version;
        }
        {
            float air_buf[SLAB_MAX_AIR * 8];
            int n_air = pack_liquid_air_particles(&e->stocking_lab, air_buf);
            const float *A = e->robin_app.fr.arm_world;
            for (int k = 0; k < n_air; k++) {
                float *p = air_buf + k * 8;
                float px = p[0], py = p[1], pz = p[2];
                float vx = p[3], vy = p[4], vz = p[5];
                p[0] = A[0]*px + A[4]*py + A[8]*pz  + A[12];
                p[1] = A[1]*px + A[5]*py + A[9]*pz  + A[13];
                p[2] = A[2]*px + A[6]*py + A[10]*pz + A[14];
                p[3] = A[0]*vx + A[4]*vy + A[8]*vz;
                p[4] = A[1]*vx + A[5]*vy + A[9]*vz;
                p[5] = A[2]*vx + A[6]*vy + A[10]*vz;
            }
            draw_gl_set_liquid_particles(e->robin_gl, n_air, air_buf);
        }
        draw_gl_set_garment_peel(e->robin_gl, e->outer_peel, e->skirt_peel);
        if (e->custom_light) {
            draw_gl_set_studio_lighting(e->robin_gl, e->light_azim, e->light_elev, e->light_temp, e->bloom, e->dof);
        }
        draw_gl_frame(e->robin_gl, &e->robin_pk, &e->robin_app.fr, &e->robin_app.view, e->robin_app.pose_dirty);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_cam_step(&e->uni_cam, (float)dt);
        if (e->custom_anim.active && e->custom_anim.playing && !e->paused) {
            apply_custom_anim_frame(e, dt);
        }
        e->uni_anim.defer_cpu_skin = (e->uni_gl && e->uni_model.n_bones > 0 && e->uni_model.n_bones <= 256) ? 1 : 0;
        uni_anim_step(&e->uni_anim, &e->uni_model, e->paused ? 0.0 : dt);
        sync_fluid_scene_state(e);
        if (!e->paused && (e->stocking_lab.active || e->stocking_lab.rain_enabled)) {
            stocking_lab_step(&e->stocking_lab, (float)(dt > 0.0 ? dt : (1.0 / 60.0)));
        }
        if (e->uni_gl) {
            uni_gl_set_stocking(e->uni_gl, e->stocking_on,
                                e->stocking_rgb[0], e->stocking_rgb[1], e->stocking_rgb[2],
                                e->stocking_denier, e->stocking_style, e->stocking_l, e->stocking_r);
            if (e->custom_light) {
                uni_gl_set_studio_lighting(e->uni_gl, e->light_azim, e->light_elev, e->light_temp, e->bloom, e->dof);
            }
            uni_gl_set_liquid_params(e->uni_gl,
                                     e->stocking_lab.params.color[0],
                                     e->stocking_lab.params.color[1],
                                     e->stocking_lab.params.color[2],
                                     e->stocking_lab.params.opacity);
            if (e->stocking_lab_uploaded_ver != e->stocking_lab.tex_version) {
                uni_gl_set_liquid_wet_tex(e->uni_gl, SLAB_W, SLAB_H,
                                          e->stocking_lab.rgba_tex, e->stocking_lab.active);
                e->stocking_lab_uploaded_ver = e->stocking_lab.tex_version;
            }
            if (e->stocking_lab_ubo_ver != e->stocking_lab.ubo_version) {
                float ubo_buf[SLAB_UBO_FLOATS];
                stocking_lab_pack_gpu_ubo(&e->stocking_lab, ubo_buf);
                uni_gl_set_fluid_ubo(e->uni_gl, ubo_buf);
                e->stocking_lab_ubo_ver = e->stocking_lab.ubo_version;
            }
            {
                float air_buf[SLAB_MAX_AIR * 8];
                int n_air = pack_liquid_air_particles(&e->stocking_lab, air_buf);
                uni_gl_set_liquid_particles(e->uni_gl, n_air, air_buf);
            }
            uni_gl_render(e->uni_gl, &e->uni_model, &e->uni_anim, &e->uni_cam);
        }
    } else if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && !e->robin_gl) {
        sync_fluid_scene_state(e);
        if (!e->paused && (e->stocking_lab.active || e->stocking_lab.rain_enabled)) {
            stocking_lab_step(&e->stocking_lab, (float)(dt > 0.0 ? dt : (1.0 / 60.0)));
        }
    }
}

int anydoll_texture_count(const AnyDollEngine *e) {
    if (!e) return 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) return (int)e->robin_pk.n_textures;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL)  return (int)e->uni_model.n_textures;
    return 0;
}

const char *anydoll_texture_name(const AnyDollEngine *e, int idx) {
    if (!e || idx < 0) return "";
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && (uint32_t)idx < e->robin_pk.n_textures)
        return body_str(&e->robin_pk, e->robin_pk.textures[idx].file);
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && (uint32_t)idx < e->uni_model.n_textures)
        return e->uni_model.textures[idx].name;
    return "";
}

int anydoll_texture_is_srgb(const AnyDollEngine *e, int idx) {
    if (!e || idx < 0) return 1;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && (uint32_t)idx < e->robin_pk.n_textures)
        return (e->robin_pk.textures[idx].flags & BODY_TEX_SRGB) != 0;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && (uint32_t)idx < e->uni_model.n_textures)
        return e->uni_model.textures[idx].is_srgb != 0;
    return 1;
}

const uint8_t *anydoll_texture_embedded(const AnyDollEngine *e, int idx, size_t *out_len) {
    if (out_len) *out_len = 0;
    if (!e || idx < 0) return NULL;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && (uint32_t)idx < e->uni_model.n_textures) {
        if (out_len) *out_len = e->uni_model.textures[idx].embedded_size;
        return e->uni_model.textures[idx].embedded;
    }
    return NULL;
}

void anydoll_upload_texture_rgba(AnyDollEngine *e, int idx, int w, int h, int is_srgb, const uint8_t *rgba) {
    if (!e || !rgba || w <= 0 || h <= 0) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_gl) {
        draw_gl_set_texture_rgba(e->robin_gl, idx, w, h, is_srgb, rgba);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_gl) {
        uni_gl_set_texture_rgba(e->uni_gl, idx, w, h, is_srgb, rgba);
    }
}

/* -------------------------------------------------------------------------- */
/* Unrestricted 6-DOF Free Camera & 1:1 Wallpaper Sync                        */
/* -------------------------------------------------------------------------- */

void anydoll_orbit(AnyDollEngine *e, float dx_px, float dy_px) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_orbit_delta(&e->robin_app, dx_px, dy_px);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        float h_sign = (cosf(e->uni_cam.pitch) >= 0.0f) ? 1.0f : -1.0f;
        float dyaw = -h_sign * dx_px * 0.0065f;
        float dpit = dy_px * 0.0055f;
        e->uni_cam.yaw   = remainderf(e->uni_cam.yaw + dyaw * 0.55f, 2.0f * (float)M_PI);
        e->uni_cam.pitch = remainderf(e->uni_cam.pitch + dpit * 0.55f, 2.0f * (float)M_PI);
        e->uni_cam.sp_rem[0] = um_clampf(e->uni_cam.sp_rem[0] + dyaw * 0.45f, -3.14f, 3.14f);
        e->uni_cam.sp_rem[1] = um_clampf(e->uni_cam.sp_rem[1] + dpit * 0.45f, -3.14f, 3.14f);
    }
}

void anydoll_pan(AnyDollEngine *e, float dx_px, float dy_px) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_pan_delta(&e->robin_app, dx_px, dy_px, e->height);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        float z = um_clampf(e->uni_cam.zoom, -2.2f, 4.0f);
        float dist = e->uni_cam.dist_full * powf(fmaxf(e->uni_cam.dist_face / fmaxf(e->uni_cam.dist_full, 0.2f), 0.04f), z);
        if (dist < 0.025f) dist = 0.025f;
        float scale = (dist * 0.62f) / (float)(e->height > 0 ? e->height : 1000);
        float cp = cosf(e->uni_cam.pitch), sp = sinf(e->uni_cam.pitch);
        float sy = sinf(e->uni_cam.yaw), cy = cosf(e->uni_cam.yaw);
        float rt[3] = { cy, 0.0f, -sy };
        float up[3] = { -sy * sp, cp, -cy * sp };
        if (!e->uni_cam.pan_world_active) {
            float pan_mag = sqrtf(e->uni_cam.pan[0]*e->uni_cam.pan[0] + e->uni_cam.pan[1]*e->uni_cam.pan[1]);
            float face_w = um_clampf(z, 0.0f, 1.0f) * um_clampf(1.0f - pan_mag * 2.5f, 0.0f, 1.0f);
            e->uni_cam.pan_world[0] = e->uni_cam.pan[0];
            e->uni_cam.pan_world[1] = (e->uni_cam.face_y - e->uni_cam.center_y) * face_w + e->uni_cam.pan[1];
            e->uni_cam.pan_world[2] = 0.0f;
            e->uni_cam.pan_world_active = 1;
        }
        float sx = -dx_px * scale, sy_p = dy_px * scale;
        for (int k = 0; k < 3; k++) {
            e->uni_cam.pan_world[k] = um_clampf(e->uni_cam.pan_world[k] + rt[k] * sx + up[k] * sy_p, -20.0f, 20.0f);
        }
        e->uni_cam.pan[0] = um_clampf(e->uni_cam.pan[0] + sx, -20.0f, 20.0f);
        e->uni_cam.pan[1] = um_clampf(e->uni_cam.pan[1] + sy_p, -20.0f, 20.0f);
    }
}

void anydoll_zoom(AnyDollEngine *e, float delta) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_zoom_delta(&e->robin_app, delta);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        float dz = delta * 0.08f;
        e->uni_cam.zoom = um_clampf(e->uni_cam.zoom + dz * 0.55f, -2.2f, 4.0f);
        e->uni_cam.sp_rem[2] = um_clampf(e->uni_cam.sp_rem[2] + dz * 0.45f, -2.0f, 2.0f);
    }
}

void anydoll_preset(AnyDollEngine *e, int p) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_preset(&e->robin_app, p);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_cam_preset(&e->uni_cam, p);
    }
}

void anydoll_reset_cam(AnyDollEngine *e) { anydoll_preset(e, 0); }

void anydoll_get_camera(const AnyDollEngine *e, float out5[5]) {
    if (!out5) return;
    memset(out5, 0, 5 * sizeof(float));
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        const DrawOrbit *o = &e->robin_app.cam.o;
        out5[0] = o->yaw; out5[1] = o->pitch; out5[2] = o->zoom;
        out5[3] = o->pan[0]; out5[4] = o->pan[1];
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        out5[0] = e->uni_cam.yaw; out5[1] = e->uni_cam.pitch; out5[2] = e->uni_cam.zoom;
        out5[3] = e->uni_cam.pan[0]; out5[4] = e->uni_cam.pan[1];
    }
}

void anydoll_set_camera(AnyDollEngine *e, float yaw, float pitch, float zoom, float pan_x, float pan_y) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_app.cam.easing = 0;
        e->robin_app.cam.sp_rem[0] = e->robin_app.cam.sp_rem[1] = e->robin_app.cam.sp_rem[2] = 0.0f;
        e->robin_app.cam.sp_vel[0] = e->robin_app.cam.sp_vel[1] = e->robin_app.cam.sp_vel[2] = 0.0f;
        e->robin_app.cam.o.yaw    = yaw;
        e->robin_app.cam.o.pitch  = pitch;
        e->robin_app.cam.o.zoom   = um_clampf(zoom, -2.2f, 4.0f);
        e->robin_app.cam.o.pan[0] = um_clampf(pan_x, -20.0f, 20.0f);
        e->robin_app.cam.o.pan[1] = um_clampf(pan_y, -20.0f, 20.0f);
        e->robin_app.cam.o.pan_world_active = 0;
        e->robin_app.dirty = 1;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        e->uni_cam.sp_rem[0] = e->uni_cam.sp_rem[1] = e->uni_cam.sp_rem[2] = 0.0f;
        e->uni_cam.sp_vel[0] = e->uni_cam.sp_vel[1] = e->uni_cam.sp_vel[2] = 0.0f;
        e->uni_cam.yaw    = yaw;
        e->uni_cam.pitch  = pitch;
        e->uni_cam.zoom   = um_clampf(zoom, -2.2f, 4.0f);
        e->uni_cam.pan[0] = um_clampf(pan_x, -20.0f, 20.0f);
        e->uni_cam.pan[1] = um_clampf(pan_y, -20.0f, 20.0f);
        e->uni_cam.pan_world_active = 0;
    }
}

/* -------------------------------------------------------------------------- */
/* Projection & Unprojection Helpers                                          */
/* -------------------------------------------------------------------------- */

static int project_uni_point(const float vp[16], const float p[3], float *out_sx, float *out_sy) {
    float cx = vp[0]*p[0] + vp[4]*p[1] + vp[8]*p[2]  + vp[12];
    float cy = vp[1]*p[0] + vp[5]*p[1] + vp[9]*p[2]  + vp[13];
    float cw = vp[3]*p[0] + vp[7]*p[1] + vp[11]*p[2] + vp[15];
    if (cw <= 0.02f) return 0;
    *out_sx = 0.5f * (cx / cw + 1.0f);
    *out_sy = 0.5f * (1.0f - cy / cw);
    return 1;
}

static int project_robin_point(const DrawView *v, float aspect, const float p[3], float *out_sx, float *out_sy) {
    const float *M = v->cam;
    float dx = p[0] - M[12], dy = p[1] - M[13], dz = p[2] - M[14];
    float cx = dx*M[0] + dy*M[1] + dz*M[2];
    float cy = dx*M[4] + dy*M[5] + dz*M[6];
    float cz = -(dx*M[8] + dy*M[9] + dz*M[10]);
    if (cz <= 0.02f || v->tan_half_y <= 1e-5f || aspect <= 1e-5f) return 0;
    float ndc_x = cx / (cz * v->tan_half_y * aspect);
    float ndc_y = cy / (cz * v->tan_half_y);
    *out_sx = 0.5f * (ndc_x + 1.0f);
    *out_sy = 0.5f * (1.0f - ndc_y);
    return 1;
}

/* Unproject normalized screen (nx, ny) onto the camera-facing plane at depth `cz` in front of camera */
static void unproject_robin_at_depth(const DrawView *v, float aspect, float nx, float ny, float cz, float out_w[3]) {
    const float *M = v->cam;
    float ndc_x = nx * 2.0f - 1.0f;
    float ndc_y = 1.0f - ny * 2.0f;
    float cx = ndc_x * cz * v->tan_half_y * aspect;
    float cy = ndc_y * cz * v->tan_half_y;
    for (int k = 0; k < 3; k++) {
        out_w[k] = M[12 + k] + M[k] * cx + M[4 + k] * cy - M[8 + k] * cz;
    }
}

static void unproject_uni_at_depth(const float eye[3], const float view[16], float fov_deg, float aspect,
                                   float nx, float ny, float cz, float out_w[3]) {
    float th = tanf((fov_deg > 10.0f ? fov_deg : 34.0f) * 0.5f * (float)M_PI / 180.0f);
    float ndc_x = nx * 2.0f - 1.0f;
    float ndc_y = 1.0f - ny * 2.0f;
    float cx = ndc_x * cz * th * aspect;
    float cy = ndc_y * cz * th;
    /* Camera basis vectors from column-major view matrix rows */
    float rt[3]  = { view[0], view[4], view[8] };
    float up[3]  = { view[1], view[5], view[9] };
    float fwd[3] = { -view[2], -view[6], -view[10] };
    for (int k = 0; k < 3; k++) {
        out_w[k] = eye[k] + rt[k] * cx + up[k] * cy + fwd[k] * cz;
    }
}

/* -------------------------------------------------------------------------- */
/* Direct On-Model 13-Handle 3D Drag-to-Pose & 2-Bone CCD IK                  */
/* -------------------------------------------------------------------------- */

int anydoll_get_pose_handles(const AnyDollEngine *e, float *out_xyv, int max_handles) {
    if (!e || !out_xyv || max_handles <= 0) return 0;
    int count = max_handles < ANYDOLL_HANDLE_COUNT ? max_handles : ANYDOLL_HANDLE_COUNT;
    memset(out_xyv, 0, (size_t)count * 3 * sizeof(float));
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.fr.pose) {
        for (int i = 0; i < count; i++) {
            int bi = body_find_bone(&e->robin_pk, ROBIN_HANDLE_BONES[i]);
            if (bi < 0) continue;
            float bw[16];
            body_bone_world(&e->robin_pk, &e->robin_app.fr, bi, bw);
            float wp[3] = { bw[12], bw[13], bw[14] };
            float sx, sy;
            if (project_robin_point(&e->robin_app.view, asp, wp, &sx, &sy)) {
                out_xyv[3*i + 0] = sx;
                out_xyv[3*i + 1] = sy;
                out_xyv[3*i + 2] = 1.0f;
            }
        }
        return count;
    }

    if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_anim.bone_world) {
        float eye[3], view[16], vp[16];
        uni_cam_compute_vp(&e->uni_cam, asp, eye, view, vp);
        for (int i = 0; i < count; i++) {
            int bi = e->uni_model.human_bone[UNI_HANDLE_SLOTS[i]];
            if (bi < 0) continue;
            const float *bw = e->uni_anim.bone_world + (size_t)bi * 16;
            float wp[3] = { bw[12], bw[13], bw[14] };
            float sx, sy;
            if (project_uni_point(vp, wp, &sx, &sy)) {
                out_xyv[3*i + 0] = sx;
                out_xyv[3*i + 1] = sy;
                out_xyv[3*i + 2] = 1.0f;
            }
        }
        return count;
    }
    return 0;
}


int anydoll_get_detail_handles(const AnyDollEngine *e, int group, float *out_xyv, int max_handles) {
    if (!e || !out_xyv || max_handles <= 0) return 0;
    int count = max_handles < 10 ? max_handles : 10;
    memset(out_xyv, 0, (size_t)count * 3 * sizeof(float));
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;

    if (group == ANYDOLL_DETAIL_FINGERS) {
        static const char *ROBIN_FINGERS[10] = {
            "Bip001 L Finger01", "Bip001 L Finger11", "Bip001 L Finger21", "Bip001 L Finger31", "Bip001 L Finger41",
            "Bip001 R Finger01", "Bip001 R Finger11", "Bip001 R Finger21", "Bip001 R Finger31", "Bip001 R Finger41"
        };
        static const int UNI_FINGERS_2[10] = {
            UNI_H_L_THUMB_2, UNI_H_L_INDEX_2, UNI_H_L_MIDDLE_2, UNI_H_L_RING_2, UNI_H_L_PINKY_2,
            UNI_H_R_THUMB_2, UNI_H_R_INDEX_2, UNI_H_R_MIDDLE_2, UNI_H_R_RING_2, UNI_H_R_PINKY_2
        };
        static const int UNI_FINGERS_1[10] = {
            UNI_H_L_THUMB_1, UNI_H_L_INDEX_1, UNI_H_L_MIDDLE_1, UNI_H_L_RING_1, UNI_H_L_PINKY_1,
            UNI_H_R_THUMB_1, UNI_H_R_INDEX_1, UNI_H_R_MIDDLE_1, UNI_H_R_RING_1, UNI_H_R_PINKY_1
        };
        if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.fr.pose) {
            for (int i = 0; i < count; i++) {
                int bi = body_find_bone(&e->robin_pk, ROBIN_FINGERS[i]);
                if (bi < 0) continue;
                float bw[16];
                body_bone_world(&e->robin_pk, &e->robin_app.fr, bi, bw);
                float wp[3] = { bw[12], bw[13], bw[14] };
                float sx, sy;
                if (project_robin_point(&e->robin_app.view, asp, wp, &sx, &sy)) {
                    out_xyv[3*i + 0] = sx;
                    out_xyv[3*i + 1] = sy;
                    out_xyv[3*i + 2] = 1.0f;
                }
            }
            return count;
        }
        if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_anim.bone_world) {
            float eye[3], view[16], vp[16];
            uni_cam_compute_vp(&e->uni_cam, asp, eye, view, vp);
            for (int i = 0; i < count; i++) {
                int bi = e->uni_model.human_bone[UNI_FINGERS_2[i]];
                if (bi < 0) bi = e->uni_model.human_bone[UNI_FINGERS_1[i]];
                float wp[3];
                if (bi >= 0) {
                    const float *bw = e->uni_anim.bone_world + (size_t)bi * 16;
                    wp[0] = bw[12]; wp[1] = bw[13]; wp[2] = bw[14];
                } else {
                    int hslot = (i < 5) ? UNI_H_L_HAND : UNI_H_R_HAND;
                    int hb = e->uni_model.human_bone[hslot];
                    if (hb < 0) continue;
                    const float *bw = e->uni_anim.bone_world + (size_t)hb * 16;
                    int f = i % 5;
                    float sgn = (i < 5) ? 1.0f : -1.0f;
                    wp[0] = bw[12] + sgn * (0.045f + 0.008f * (f == 2 ? 1.0f : 0.0f));
                    wp[1] = bw[13] + (2 - f) * 0.014f;
                    wp[2] = bw[14] + (f == 0 ? 0.018f : 0.0f);
                }
                float sx, sy;
                if (project_uni_point(vp, wp, &sx, &sy)) {
                    out_xyv[3*i + 0] = sx;
                    out_xyv[3*i + 1] = sy;
                    out_xyv[3*i + 2] = 1.0f;
                }
            }
            return count;
        }
        return 0;
    }

    if (group == ANYDOLL_DETAIL_TOES) {
        static const float TOE_LAT[5] = { -0.022f, -0.010f, 0.002f, 0.013f, 0.024f };
        static const float TOE_FWD[5] = {  0.032f,  0.034f, 0.030f, 0.024f, 0.017f };
        if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.fr.pose) {
            for (int side = 0; side < 2; side++) {
                int bt = body_find_bone(&e->robin_pk, side == 0 ? "Bip001 L Toe0" : "Bip001 R Toe0");
                int bf = body_find_bone(&e->robin_pk, side == 0 ? "Bip001 L Foot" : "Bip001 R Foot");
                if (bt < 0) continue;
                float bwt[16], bwf[16];
                body_bone_world(&e->robin_pk, &e->robin_app.fr, bt, bwt);
                float fwd[3] = { 0.0f, -1.0f, 0.0f };
                if (bf >= 0) {
                    body_bone_world(&e->robin_pk, &e->robin_app.fr, bf, bwf);
                    fwd[0] = bwt[12] - bwf[12];
                    fwd[1] = bwt[13] - bwf[13];
                    fwd[2] = 0.0f;
                    float fl = sqrtf(fwd[0]*fwd[0] + fwd[1]*fwd[1]);
                    if (fl > 1e-4f) { fwd[0] /= fl; fwd[1] /= fl; }
                    else { fwd[0] = 0.0f; fwd[1] = -1.0f; }
                }
                float lat[3] = { -fwd[1], fwd[0], 0.0f };
                if (side == 1) { lat[0] = -lat[0]; lat[1] = -lat[1]; }
                for (int t = 0; t < 5; t++) {
                    int idx = side * 5 + t;
                    if (idx >= count) break;
                    float wp[3] = {
                        bwt[12] + fwd[0] * TOE_FWD[t] + lat[0] * TOE_LAT[t],
                        bwt[13] + fwd[1] * TOE_FWD[t] + lat[1] * TOE_LAT[t],
                        bwt[14] - 0.008f
                    };
                    float sx, sy;
                    if (project_robin_point(&e->robin_app.view, asp, wp, &sx, &sy)) {
                        out_xyv[3*idx + 0] = sx;
                        out_xyv[3*idx + 1] = sy;
                        out_xyv[3*idx + 2] = 1.0f;
                    }
                }
            }
            return count;
        }
        if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_anim.bone_world) {
            float eye[3], view[16], vp[16];
            uni_cam_compute_vp(&e->uni_cam, asp, eye, view, vp);
            for (int side = 0; side < 2; side++) {
                int bt = e->uni_model.human_bone[side == 0 ? UNI_H_L_TOES : UNI_H_R_TOES];
                int bf = e->uni_model.human_bone[side == 0 ? UNI_H_L_FOOT : UNI_H_R_FOOT];
                if (bt < 0) bt = bf;
                if (bt < 0) continue;
                const float *bwt = e->uni_anim.bone_world + (size_t)bt * 16;
                float fwd[3] = { 0.0f, 0.0f, 1.0f };
                if (bf >= 0 && bf != bt) {
                    const float *bwf = e->uni_anim.bone_world + (size_t)bf * 16;
                    fwd[0] = bwt[12] - bwf[12];
                    fwd[1] = 0.0f;
                    fwd[2] = bwt[14] - bwf[14];
                } else {
                    fwd[0] = bwt[8];
                    fwd[1] = 0.0f;
                    fwd[2] = bwt[10];
                }
                float fl = sqrtf(fwd[0]*fwd[0] + fwd[2]*fwd[2]);
                if (fl > 1e-4f) { fwd[0] /= fl; fwd[2] /= fl; }
                else { fwd[0] = 0.0f; fwd[2] = 1.0f; }
                /* Universal world is Y-up, +Z front, +X Left => cross((0,1,0), fwd) = (fwd[2], 0, -fwd[0]) = Left */
                float sgn = (side == 0) ? 1.0f : -1.0f;
                float lat[3] = { sgn * fwd[2], 0.0f, -sgn * fwd[0] };
                for (int t = 0; t < 5; t++) {
                    int idx = side * 5 + t;
                    if (idx >= count) break;
                    float wp[3] = {
                        bwt[12] + fwd[0] * TOE_FWD[t] + lat[0] * TOE_LAT[t],
                        bwt[13],
                        bwt[14] + fwd[2] * TOE_FWD[t] + lat[2] * TOE_LAT[t]
                    };
                    float sx, sy;
                    if (project_uni_point(vp, wp, &sx, &sy)) {
                        out_xyv[3*idx + 0] = sx;
                        out_xyv[3*idx + 1] = sy;
                        out_xyv[3*idx + 2] = 1.0f;
                    }
                }
            }
            return count;
        }
        return 0;
    }
    return 0;
}

static void ccd_step_vec(const float jpos[3], const float epos[3], const float tgt[3],
                         float out_axis[3], float *out_ang) {
    float vc[3] = { epos[0] - jpos[0], epos[1] - jpos[1], epos[2] - jpos[2] };
    float vt[3] = { tgt[0] - jpos[0],  tgt[1] - jpos[1],  tgt[2] - jpos[2] };
    float lc = sqrtf(vc[0]*vc[0] + vc[1]*vc[1] + vc[2]*vc[2]);
    float lt = sqrtf(vt[0]*vt[0] + vt[1]*vt[1] + vt[2]*vt[2]);
    *out_ang = 0.0f;
    if (lc < 1e-4f || lt < 1e-4f) return;
    for (int k = 0; k < 3; k++) { vc[k] /= lc; vt[k] /= lt; }
    out_axis[0] = vc[1]*vt[2] - vc[2]*vt[1];
    out_axis[1] = vc[2]*vt[0] - vc[0]*vt[2];
    out_axis[2] = vc[0]*vt[1] - vc[1]*vt[0];
    float al = sqrtf(out_axis[0]*out_axis[0] + out_axis[1]*out_axis[1] + out_axis[2]*out_axis[2]);
    if (al < 1e-5f) return;
    float d = um_clampf(vc[0]*vt[0] + vc[1]*vt[1] + vc[2]*vt[2], -1.0f, 1.0f);
    *out_ang = um_clampf(acosf(d), -0.35f, 0.35f) * 0.72f;
}

/* Helper: world-space intuitive X (Right), Y (Up), Z (Forward) unit axis vectors */
static void get_world_axis_vec(AnyDollMode mode, int axis, float out_v[3]) {
    if (mode == ANYDOLL_MODE_ROBIN_PACK) {
        /* Robin world is Z-up, front = -Y */
        if (axis == ANYDOLL_AXIS_X)      { out_v[0] = 1.0f; out_v[1] =  0.0f; out_v[2] = 0.0f; }
        else if (axis == ANYDOLL_AXIS_Y) { out_v[0] = 0.0f; out_v[1] =  0.0f; out_v[2] = 1.0f; }
        else                             { out_v[0] = 0.0f; out_v[1] = -1.0f; out_v[2] = 0.0f; }
    } else {
        /* Universal world is Y-up, front = +Z */
        if (axis == ANYDOLL_AXIS_X)      { out_v[0] = 1.0f; out_v[1] = 0.0f; out_v[2] = 0.0f; }
        else if (axis == ANYDOLL_AXIS_Y) { out_v[0] = 0.0f; out_v[1] = 1.0f; out_v[2] = 0.0f; }
        else                             { out_v[0] = 0.0f; out_v[1] = 0.0f; out_v[2] = 1.0f; }
    }
}

/* Project selected handle's 3D origin + X/Y/Z axis endpoints to normalized screen space [ox,oy, xx,xy, yx,yy, zx,zy, valid, cz] */
int anydoll_get_gizmo_axes(const AnyDollEngine *e, int handle_id, float out_10[10]) {
    if (!e || !out_10 || handle_id < 0 || handle_id >= ANYDOLL_HANDLE_COUNT) return 0;
    memset(out_10, 0, 10 * sizeof(float));
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;

    float wp[3] = {0, 0, 0};
    float cz = 1.2f;
    float ax_x[3], ax_y[3], ax_z[3];
    get_world_axis_vec(e->mode, ANYDOLL_AXIS_X, ax_x);
    get_world_axis_vec(e->mode, ANYDOLL_AXIS_Y, ax_y);
    get_world_axis_vec(e->mode, ANYDOLL_AXIS_Z, ax_z);

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.fr.pose) {
        int bi = body_find_bone(&e->robin_pk, ROBIN_HANDLE_BONES[handle_id]);
        if (bi < 0) return 0;
        float bw[16];
        body_bone_world(&e->robin_pk, &e->robin_app.fr, bi, bw);
        wp[0] = bw[12]; wp[1] = bw[13]; wp[2] = bw[14];
        const float *M = e->robin_app.view.cam;
        float dcam[3] = { wp[0] - M[12], wp[1] - M[13], wp[2] - M[14] };
        cz = -(dcam[0]*M[8] + dcam[1]*M[9] + dcam[2]*M[10]);
        if (cz < 0.08f) cz = 0.5f;
        float len = um_clampf(cz * 0.115f, 0.045f, 0.24f);

        float p_x[3] = { wp[0] + ax_x[0]*len, wp[1] + ax_x[1]*len, wp[2] + ax_x[2]*len };
        float p_y[3] = { wp[0] + ax_y[0]*len, wp[1] + ax_y[1]*len, wp[2] + ax_y[2]*len };
        float p_z[3] = { wp[0] + ax_z[0]*len, wp[1] + ax_z[1]*len, wp[2] + ax_z[2]*len };

        if (!project_robin_point(&e->robin_app.view, asp, wp,  &out_10[0], &out_10[1])) return 0;
        if (!project_robin_point(&e->robin_app.view, asp, p_x, &out_10[2], &out_10[3])) { out_10[2] = out_10[0] + 0.08f; out_10[3] = out_10[1]; }
        if (!project_robin_point(&e->robin_app.view, asp, p_y, &out_10[4], &out_10[5])) { out_10[4] = out_10[0]; out_10[5] = out_10[1] - 0.08f; }
        if (!project_robin_point(&e->robin_app.view, asp, p_z, &out_10[6], &out_10[7])) { out_10[6] = out_10[0] - 0.05f; out_10[7] = out_10[1] + 0.05f; }
        out_10[8] = 1.0f;
        out_10[9] = cz;
        return 1;
    }

    if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_anim.bone_world) {
        int bi = e->uni_model.human_bone[UNI_HANDLE_SLOTS[handle_id]];
        if (bi < 0) return 0;
        float eye[3], view[16], vp[16];
        uni_cam_compute_vp(&e->uni_cam, asp, eye, view, vp);
        const float *bw = e->uni_anim.bone_world + (size_t)bi * 16;
        wp[0] = bw[12]; wp[1] = bw[13]; wp[2] = bw[14];
        float cam_f[3] = { -view[2], -view[6], -view[10] };
        float dcam[3] = { wp[0] - eye[0], wp[1] - eye[1], wp[2] - eye[2] };
        cz = dcam[0]*cam_f[0] + dcam[1]*cam_f[1] + dcam[2]*cam_f[2];
        if (cz < 0.08f) cz = 0.5f;
        float len = um_clampf(cz * 0.115f, 0.045f, 0.24f);

        float p_x[3] = { wp[0] + ax_x[0]*len, wp[1] + ax_x[1]*len, wp[2] + ax_x[2]*len };
        float p_y[3] = { wp[0] + ax_y[0]*len, wp[1] + ax_y[1]*len, wp[2] + ax_y[2]*len };
        float p_z[3] = { wp[0] + ax_z[0]*len, wp[1] + ax_z[1]*len, wp[2] + ax_z[2]*len };

        if (!project_uni_point(vp, wp,  &out_10[0], &out_10[1])) return 0;
        if (!project_uni_point(vp, p_x, &out_10[2], &out_10[3])) { out_10[2] = out_10[0] + 0.08f; out_10[3] = out_10[1]; }
        if (!project_uni_point(vp, p_y, &out_10[4], &out_10[5])) { out_10[4] = out_10[0]; out_10[5] = out_10[1] - 0.08f; }
        if (!project_uni_point(vp, p_z, &out_10[6], &out_10[7])) { out_10[6] = out_10[0] - 0.05f; out_10[7] = out_10[1] + 0.05f; }
        out_10[8] = 1.0f;
        out_10[9] = cz;
        return 1;
    }
    return 0;
}

/* Compute signed pixel projection of screen drag (dx_px, dy_px) along a projected gizmo axis */
static float project_drag_onto_axis(const AnyDollEngine *e, int handle_id, int axis,
                                    float dx_px, float dy_px) {
    float g[10];
    if (!anydoll_get_gizmo_axes(e, handle_id, g) || g[8] < 0.5f) return dx_px;
    float w = (float)(e->width > 0 ? e->width : 1080);
    float h = (float)(e->height > 0 ? e->height : 1920);
    int idx = (axis == ANYDOLL_AXIS_X) ? 2 : (axis == ANYDOLL_AXIS_Y ? 4 : 6);
    float adx = (g[idx]     - g[0]) * w;
    float ady = (g[idx + 1] - g[1]) * h;
    float alen = sqrtf(adx * adx + ady * ady);
    if (alen < 4.0f) return (axis == ANYDOLL_AXIS_Y) ? -dy_px : dx_px;
    return (dx_px * adx + dy_px * ady) / alen;
}

void anydoll_transform_handle(AnyDollEngine *e, int handle_id, int tool_mode, int axis,
                              float norm_x, float norm_y, float dx_px, float dy_px) {
    if (!e || handle_id < 0 || handle_id >= ANYDOLL_HANDLE_COUNT) return;
    e->custom_anim.playing = 0;
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.fr.pose) {
        const float *M = e->robin_app.view.cam;
        float cam_r[3] = { M[0], M[1], M[2] };
        float cam_u[3] = { M[4], M[5], M[6] };

        /* --- ROTATE MODE (every single node, including Pelvis, Hands, Feet, Toes!) --- */
        if (tool_mode == ANYDOLL_TOOL_ROTATE) {
            int bi = body_find_bone(&e->robin_pk, ROBIN_HANDLE_BONES[handle_id]);
            if (bi < 0) return;
            float sens = 0.0090f;
            if (axis >= ANYDOLL_AXIS_X && axis <= ANYDOLL_AXIS_Z) {
                float ax[3];
                get_world_axis_vec(e->mode, axis, ax);
                float signed_px = (axis == ANYDOLL_AXIS_X) ? dy_px : (axis == ANYDOLL_AXIS_Y ? dx_px : (dx_px - dy_px) * 0.7f);
                if (fabsf(signed_px) > 0.05f) {
                    live_app_add_bone_world_rot(&e->robin_app, bi, ax, signed_px * sens);
                }
            } else {
                if (fabsf(dx_px) > 0.05f) live_app_add_bone_world_rot(&e->robin_app, bi, cam_u, dx_px * sens);
                if (fabsf(dy_px) > 0.05f) live_app_add_bone_world_rot(&e->robin_app, bi, cam_r, dy_px * sens);
            }
            return;
        }

        /* --- MOVE MODE --- */
        /* 1. Pelvis (handle 4): direct 3D whole-body translation along X/Y/Z or camera plane */
        if (handle_id == 4) {
            float mpp = 0.0018f;
            if (axis >= ANYDOLL_AXIS_X && axis <= ANYDOLL_AXIS_Z) {
                float ax[3];
                get_world_axis_vec(e->mode, axis, ax);
                float signed_px = project_drag_onto_axis(e, handle_id, axis, dx_px, dy_px);
                for (int k = 0; k < 3; k++) {
                    e->robin_app.hips_pos_ov[k] = um_clampf(
                        e->robin_app.hips_pos_ov[k] + ax[k] * signed_px * mpp, -0.85f, 0.85f);
                }
            } else {
                for (int k = 0; k < 3; k++) {
                    e->robin_app.hips_pos_ov[k] = um_clampf(
                        e->robin_app.hips_pos_ov[k] + (cam_r[k] * dx_px - cam_u[k] * dy_px) * mpp, -0.85f, 0.85f);
                }
            }
            e->robin_app.has_bone_ov = 1;
            e->robin_app.repose = 1;
            e->robin_app.dirty = 1;
            return;
        }

        /* 2. Any other joint in MOVE mode: multi-bone CCD IK along X/Y/Z axis or free camera plane */
        int ie = body_find_bone(&e->robin_pk, ROBIN_HANDLE_BONES[handle_id]);
        if (ie < 0) return;

        /* Build ancestor chain (up to 3 parent handles, stopping before Pelvis and stopping arm limbs before Chest/Spine) */
        int is_arm_limb = ((handle_id >= 6 && handle_id <= 8) || (handle_id >= 10 && handle_id <= 12));
        int chain[3];
        int n_chain = 0;
        int cur = HANDLE_PARENT[handle_id];
        while (cur >= 0 && cur != 4 && n_chain < 3) {
            if (is_arm_limb && (cur == 2 || cur == 3)) break;
            int cb = body_find_bone(&e->robin_pk, ROBIN_HANDLE_BONES[cur]);
            if (cb >= 0) chain[n_chain++] = cb;
            cur = HANDLE_PARENT[cur];
        }
        /* If direct child of Pelvis (e.g. Spine1 / Thighs), allow rotating self + parent */
        if (n_chain == 0) {
            int pb = body_find_bone(&e->robin_pk, ROBIN_HANDLE_BONES[4]);
            if (pb >= 0) chain[n_chain++] = pb;
        }
        if (n_chain == 0) return;

        float bew[16];
        body_bone_world(&e->robin_pk, &e->robin_app.fr, ie, bew);
        float dcam[3] = { bew[12] - M[12], bew[13] - M[13], bew[14] - M[14] };
        float cz = -(dcam[0]*M[8] + dcam[1]*M[9] + dcam[2]*M[10]);
        if (cz < 0.05f) cz = 0.5f;

        float tgt[3];
        if (axis >= ANYDOLL_AXIS_X && axis <= ANYDOLL_AXIS_Z) {
            float ax[3];
            get_world_axis_vec(e->mode, axis, ax);
            float signed_px = project_drag_onto_axis(e, handle_id, axis, dx_px, dy_px);
            float step_m = um_clampf(signed_px * 0.0018f * fmaxf(cz, 0.35f), -0.12f, 0.12f);
            tgt[0] = bew[12] + ax[0] * step_m;
            tgt[1] = bew[13] + ax[1] * step_m;
            tgt[2] = bew[14] + ax[2] * step_m;
        } else {
            unproject_robin_at_depth(&e->robin_app.view, asp, norm_x, norm_y, cz, tgt);
        }

        for (int iter = 0; iter < 5; iter++) {
            for (int c = 0; c < n_chain; c++) {
                float jw[16], ew[16];
                body_bone_world(&e->robin_pk, &e->robin_app.fr, chain[c], jw);
                body_bone_world(&e->robin_pk, &e->robin_app.fr, ie, ew);
                float ax[3], ang = 0.0f;
                ccd_step_vec(jw + 12, ew + 12, tgt, ax, &ang);
                if (fabsf(ang) > 1e-4f) {
                    live_app_add_bone_world_rot(&e->robin_app, chain[c], ax, ang);
                    live_app_repose_now(&e->robin_app);
                }
            }
        }
        return;
    }

    if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_anim.bone_world) {
        float eye[3], view[16], vp[16];
        uni_cam_compute_vp(&e->uni_cam, asp, eye, view, vp);
        float cam_r[3] = { view[0], view[4], view[8] };
        float cam_u[3] = { view[1], view[5], view[9] };
        float cam_f[3] = { -view[2], -view[6], -view[10] };

        if (tool_mode == ANYDOLL_TOOL_ROTATE) {
            int slot = UNI_HANDLE_SLOTS[handle_id];
            float sens = 0.0090f;
            if (axis >= ANYDOLL_AXIS_X && axis <= ANYDOLL_AXIS_Z) {
                float ax[3];
                get_world_axis_vec(e->mode, axis, ax);
                float signed_px = (axis == ANYDOLL_AXIS_X) ? dy_px : (axis == ANYDOLL_AXIS_Y ? dx_px : (dx_px - dy_px) * 0.7f);
                if (fabsf(signed_px) > 0.05f) uni_anim_add_world_rot(&e->uni_anim, slot, ax, signed_px * sens);
            } else {
                if (fabsf(dx_px) > 0.05f) uni_anim_add_world_rot(&e->uni_anim, slot, cam_u, dx_px * sens);
                if (fabsf(dy_px) > 0.05f) uni_anim_add_world_rot(&e->uni_anim, slot, cam_r, dy_px * sens);
            }
            return;
        }

        if (handle_id == 4) {
            float mpp = 0.0018f;
            if (axis >= ANYDOLL_AXIS_X && axis <= ANYDOLL_AXIS_Z) {
                float ax[3];
                get_world_axis_vec(e->mode, axis, ax);
                float signed_px = project_drag_onto_axis(e, handle_id, axis, dx_px, dy_px);
                for (int k = 0; k < 3; k++) {
                    e->uni_anim.manual_hips_pos[k] = um_clampf(
                        e->uni_anim.manual_hips_pos[k] + ax[k] * signed_px * mpp, -0.85f, 0.85f);
                }
            } else {
                for (int k = 0; k < 3; k++) {
                    e->uni_anim.manual_hips_pos[k] = um_clampf(
                        e->uni_anim.manual_hips_pos[k] + (cam_r[k] * dx_px - cam_u[k] * dy_px) * mpp, -0.85f, 0.85f);
                }
            }
            return;
        }

        int s_eff = UNI_HANDLE_SLOTS[handle_id];
        int ie = e->uni_model.human_bone[s_eff];
        if (ie < 0) return;

        int is_arm_limb = ((handle_id >= 6 && handle_id <= 8) || (handle_id >= 10 && handle_id <= 12));
        int slots[3], bones[3];
        int n_chain = 0;
        int cur = HANDLE_PARENT[handle_id];
        while (cur >= 0 && cur != 4 && n_chain < 3) {
            if (is_arm_limb && (cur == 2 || cur == 3)) break;
            int cs = UNI_HANDLE_SLOTS[cur];
            int cb = e->uni_model.human_bone[cs];
            if (cb >= 0) { slots[n_chain] = cs; bones[n_chain] = cb; n_chain++; }
            cur = HANDLE_PARENT[cur];
        }
        if (n_chain == 0) {
            int pb = e->uni_model.human_bone[UNI_H_HIPS];
            if (pb >= 0) { slots[0] = UNI_H_HIPS; bones[0] = pb; n_chain = 1; }
        }
        if (n_chain == 0) return;

        const float *bew = e->uni_anim.bone_world + (size_t)ie * 16;
        float dcam[3] = { bew[12] - eye[0], bew[13] - eye[1], bew[14] - eye[2] };
        float cz = dcam[0]*cam_f[0] + dcam[1]*cam_f[1] + dcam[2]*cam_f[2];
        if (cz < 0.05f) cz = 0.5f;

        float tgt[3];
        if (axis >= ANYDOLL_AXIS_X && axis <= ANYDOLL_AXIS_Z) {
            float ax[3];
            get_world_axis_vec(e->mode, axis, ax);
            float signed_px = project_drag_onto_axis(e, handle_id, axis, dx_px, dy_px);
            float step_m = um_clampf(signed_px * 0.0018f * fmaxf(cz, 0.35f), -0.12f, 0.12f);
            tgt[0] = bew[12] + ax[0] * step_m;
            tgt[1] = bew[13] + ax[1] * step_m;
            tgt[2] = bew[14] + ax[2] * step_m;
        } else {
            unproject_uni_at_depth(eye, view, e->uni_cam.fov_deg, asp, norm_x, norm_y, cz, tgt);
        }

        for (int iter = 0; iter < 5; iter++) {
            for (int c = 0; c < n_chain; c++) {
                const float *jw = e->uni_anim.bone_world + (size_t)bones[c] * 16;
                const float *ew = e->uni_anim.bone_world + (size_t)ie * 16;
                float ax[3], ang = 0.0f;
                ccd_step_vec(jw + 12, ew + 12, tgt, ax, &ang);
                if (fabsf(ang) > 1e-4f) {
                    uni_anim_add_world_rot(&e->uni_anim, slots[c], ax, ang);
                    uni_anim_step(&e->uni_anim, &e->uni_model, 0.0);
                }
            }
        }
    }
}

void anydoll_drag_handle(AnyDollEngine *e, int handle_id, float norm_x, float norm_y, float dx_px, float dy_px) {
    int default_move = (handle_id == 4 || handle_id == 8 || handle_id == 12 || handle_id == 15 || handle_id == 19);
    anydoll_transform_handle(e, handle_id, default_move ? ANYDOLL_TOOL_MOVE : ANYDOLL_TOOL_ROTATE,
                             ANYDOLL_AXIS_FREE, norm_x, norm_y, dx_px, dy_px);
}

void anydoll_twist_handle(AnyDollEngine *e, int handle_id, float roll_rad) {
    if (!e || handle_id < 0 || handle_id >= ANYDOLL_HANDLE_COUNT) return;
    e->custom_anim.playing = 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        int bi = body_find_bone(&e->robin_pk, ROBIN_HANDLE_BONES[handle_id]);
        if (bi < 0) return;
        const float *M = e->robin_app.view.cam;
        float fwd[3] = { -M[8], -M[9], -M[10] };
        live_app_add_bone_world_rot(&e->robin_app, bi, fwd, roll_rad);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;
        float eye[3], view[16], vp[16];
        uni_cam_compute_vp(&e->uni_cam, asp, eye, view, vp);
        float fwd[3] = { -view[2], -view[6], -view[10] };
        uni_anim_add_world_rot(&e->uni_anim, UNI_HANDLE_SLOTS[handle_id], fwd, roll_rad);
    }
}

void anydoll_clear_direct_pose(AnyDollEngine *e) {
    if (!e) return;
    htp_hand_reset(&e->hand_pose[0]);
    htp_hand_reset(&e->hand_pose[1]);
    htp_toe_reset(&e->toe_pose[0]);
    htp_toe_reset(&e->toe_pose[1]);
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_clear_bone_overrides(&e->robin_app);
        live_app_repose_now(&e->robin_app);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_reset_manual(&e->uni_anim);
        uni_anim_step(&e->uni_anim, &e->uni_model, 0.0);
    }
}

int anydoll_export_pose(const AnyDollEngine *e, float *out_buf, int max_floats) {
    if (!e || !out_buf || max_floats < 5) return 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.bone_q_ov && e->robin_app.bone_ov_used) {
        int n = 0;
        out_buf[0] = 1.0f; /* format 1 = Robin */
        out_buf[1] = 0.0f;
        out_buf[2] = e->robin_app.hips_pos_ov[0];
        out_buf[3] = e->robin_app.hips_pos_ov[1];
        out_buf[4] = e->robin_app.hips_pos_ov[2];
        int pos = 5;
        for (uint32_t b = 0; b < e->robin_pk.n_bones && pos + 5 <= max_floats; b++) {
            if (!e->robin_app.bone_ov_used[b]) continue;
            out_buf[pos++] = (float)b;
            out_buf[pos++] = e->robin_app.bone_q_ov[4 * b + 0];
            out_buf[pos++] = e->robin_app.bone_q_ov[4 * b + 1];
            out_buf[pos++] = e->robin_app.bone_q_ov[4 * b + 2];
            out_buf[pos++] = e->robin_app.bone_q_ov[4 * b + 3];
            n++;
        }
        out_buf[1] = (float)n;
        return pos;
    }
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        int n = 0;
        out_buf[0] = 2.0f; /* format 2 = Universal */
        out_buf[1] = 0.0f;
        out_buf[2] = e->uni_anim.manual_hips_pos[0];
        out_buf[3] = e->uni_anim.manual_hips_pos[1];
        out_buf[4] = e->uni_anim.manual_hips_pos[2];
        int pos = 5;
        for (int s = 0; s < UNI_H_COUNT && pos + 8 <= max_floats; s++) {
            int used_q = e->uni_anim.manual_q_used[s];
            int used_r = (fabsf(e->uni_anim.manual_rot[s][0]) > 1e-4f ||
                          fabsf(e->uni_anim.manual_rot[s][1]) > 1e-4f ||
                          fabsf(e->uni_anim.manual_rot[s][2]) > 1e-4f);
            if (!used_q && !used_r) continue;
            out_buf[pos++] = (float)s;
            out_buf[pos++] = used_q ? e->uni_anim.manual_q[s][0] : 1.0f;
            out_buf[pos++] = used_q ? e->uni_anim.manual_q[s][1] : 0.0f;
            out_buf[pos++] = used_q ? e->uni_anim.manual_q[s][2] : 0.0f;
            out_buf[pos++] = used_q ? e->uni_anim.manual_q[s][3] : 0.0f;
            out_buf[pos++] = e->uni_anim.manual_rot[s][0];
            out_buf[pos++] = e->uni_anim.manual_rot[s][1];
            out_buf[pos++] = e->uni_anim.manual_rot[s][2];
            n++;
        }
        out_buf[1] = (float)n;
        return pos;
    }
    return 0;
}

int anydoll_import_pose(AnyDollEngine *e, const float *buf, int count) {
    if (!e || !buf || count < 5) return 0;
    int fmt = (int)(buf[0] + 0.5f);
    int n   = (int)(buf[1] + 0.5f);
    if (fmt == 1 && e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_clear_bone_overrides(&e->robin_app);
        e->robin_app.hips_pos_ov[0] = buf[2];
        e->robin_app.hips_pos_ov[1] = buf[3];
        e->robin_app.hips_pos_ov[2] = buf[4];
        int pos = 5;
        for (int i = 0; i < n && pos + 5 <= count; i++) {
            int b = (int)(buf[pos++] + 0.5f);
            float qw = buf[pos++], qx = buf[pos++], qy = buf[pos++], qz = buf[pos++];
            if (b >= 0 && (uint32_t)b < e->robin_pk.n_bones) {
                e->robin_app.bone_q_ov[4 * b + 0] = qw;
                e->robin_app.bone_q_ov[4 * b + 1] = qx;
                e->robin_app.bone_q_ov[4 * b + 2] = qy;
                e->robin_app.bone_q_ov[4 * b + 3] = qz;
                e->robin_app.bone_ov_used[b] = 1;
            }
        }
        e->robin_app.has_bone_ov = 1;
        e->robin_app.repose = 1;
        e->robin_app.dirty = 1;
        live_app_repose_now(&e->robin_app);
        return 1;
    }
    if (fmt == 2 && e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_reset_manual(&e->uni_anim);
        e->uni_anim.manual_hips_pos[0] = buf[2];
        e->uni_anim.manual_hips_pos[1] = buf[3];
        e->uni_anim.manual_hips_pos[2] = buf[4];
        int pos = 5;
        for (int i = 0; i < n && pos + 8 <= count; i++) {
            int s = (int)(buf[pos++] + 0.5f);
            float qw = buf[pos++], qx = buf[pos++], qy = buf[pos++], qz = buf[pos++];
            float rx = buf[pos++], ry = buf[pos++], rz = buf[pos++];
            if (s >= 0 && s < UNI_H_COUNT) {
                e->uni_anim.manual_q[s][0] = qw;
                e->uni_anim.manual_q[s][1] = qx;
                e->uni_anim.manual_q[s][2] = qy;
                e->uni_anim.manual_q[s][3] = qz;
                e->uni_anim.manual_q_used[s] = (fabsf(1.0f - qw) > 1e-4f || fabsf(qx) > 1e-4f ||
                                                fabsf(qy) > 1e-4f || fabsf(qz) > 1e-4f) ? 1 : 0;
                e->uni_anim.manual_rot[s][0] = rx;
                e->uni_anim.manual_rot[s][1] = ry;
                e->uni_anim.manual_rot[s][2] = rz;
            }
        }
        return 1;
    }
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Custom Looping Keyframe Animation Studio (.adanim JSON save/load)          */
/* -------------------------------------------------------------------------- */

void anydoll_anim_clear(AnyDollEngine *e) {
    if (!e) return;
    custom_anim_clear(&e->custom_anim);
}

int anydoll_anim_capture_key(AnyDollEngine *e, float time_sec, int easing) {
    if (!e) return -1;
    float hips[3] = { 0.0f, 0.0f, 0.0f };
    int ids[CUSTOM_ANIM_MAX_BONES];
    float qs[CUSTOM_ANIM_MAX_BONES * 4];
    int nb = 0;

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.bone_q_ov && e->robin_app.bone_ov_used) {
        e->custom_anim.rig_format = 1;
        hips[0] = e->robin_app.hips_pos_ov[0];
        hips[1] = e->robin_app.hips_pos_ov[1];
        hips[2] = e->robin_app.hips_pos_ov[2];
        for (uint32_t b = 0; b < e->robin_pk.n_bones && nb < CUSTOM_ANIM_MAX_BONES; b++) {
            if (!e->robin_app.bone_ov_used[b]) continue;
            ids[nb] = (int)b;
            qs[4 * nb + 0] = e->robin_app.bone_q_ov[4 * b + 0];
            qs[4 * nb + 1] = e->robin_app.bone_q_ov[4 * b + 1];
            qs[4 * nb + 2] = e->robin_app.bone_q_ov[4 * b + 2];
            qs[4 * nb + 3] = e->robin_app.bone_q_ov[4 * b + 3];
            nb++;
        }
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        e->custom_anim.rig_format = 2;
        hips[0] = e->uni_anim.manual_hips_pos[0];
        hips[1] = e->uni_anim.manual_hips_pos[1];
        hips[2] = e->uni_anim.manual_hips_pos[2];
        for (int s = 0; s < UNI_H_COUNT && nb < CUSTOM_ANIM_MAX_BONES; s++) {
            const float *mr = e->uni_anim.manual_rot[s];
            int has_rot = (fabsf(mr[0]) + fabsf(mr[1]) + fabsf(mr[2]) > 1e-4f);
            if (!e->uni_anim.manual_q_used[s] && !has_rot) continue;
            float q_comb[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
            if (has_rot) {
                float qy[4], qp[4], qr[4], qt[4];
                htp_q_axis(qy, 0.0f, 1.0f, 0.0f, mr[0]);
                htp_q_axis(qp, 1.0f, 0.0f, 0.0f, mr[1]);
                htp_q_axis(qr, 0.0f, 0.0f, 1.0f, mr[2]);
                htp_q_mul(qt, qy, qp);
                htp_q_mul(q_comb, qt, qr);
            }
            if (e->uni_anim.manual_q_used[s]) {
                float qm[4];
                htp_q_mul(qm, e->uni_anim.manual_q[s], q_comb);
                memcpy(q_comb, qm, 16);
            }
            ids[nb] = s;
            memcpy(&qs[4 * nb], q_comb, 16);
            nb++;
        }
    } else {
        return -1;
    }
    int idx = custom_anim_set_key(&e->custom_anim, time_sec, easing, NULL, hips, ids, qs, nb);
    if (idx >= 0) {
        /* Capture active facial expression channels & eye gaze lock into the keyframe */
        int eslots[CUSTOM_ANIM_MAX_EXPRS];
        float ewgts[CUSTOM_ANIM_MAX_EXPRS];
        int ne = 0;
        for (int s = 0; s < UNI_E_COUNT && ne < CUSTOM_ANIM_MAX_EXPRS; s++) {
            float w = anydoll_get_manual_expr(e, s);
            if (w > 1e-3f) { eslots[ne] = s; ewgts[ne] = w; ne++; }
        }
        float gz5[5];
        anydoll_get_eye_gaze(e, gz5);
        int hg = (gz5[0] > 0.5f) ? 1 : 0;
        if (ne > 0 || hg) {
            custom_anim_set_key_face(&e->custom_anim, idx, eslots, ewgts, ne, hg, gz5 + 1);
        }
        e->custom_anim.cur_time = time_sec;
    }
    return idx;
}

int anydoll_anim_delete_key(AnyDollEngine *e, int key_idx) {
    if (!e) return 0;
    return custom_anim_delete_key(&e->custom_anim, key_idx);
}

int anydoll_anim_dup_key(AnyDollEngine *e, int src_idx, float dst_time_sec) {
    if (!e) return -1;
    return custom_anim_dup_key(&e->custom_anim, src_idx, dst_time_sec);
}

int anydoll_anim_key_count(const AnyDollEngine *e) {
    return e ? e->custom_anim.count : 0;
}

int anydoll_anim_get_keys(const AnyDollEngine *e, float *out_times, int *out_easings, int max_keys) {
    if (!e || max_keys <= 0) return 0;
    int n = e->custom_anim.count < max_keys ? e->custom_anim.count : max_keys;
    for (int i = 0; i < n; i++) {
        if (out_times) out_times[i] = e->custom_anim.keys[i].time_sec;
        if (out_easings) out_easings[i] = e->custom_anim.keys[i].easing;
    }
    return n;
}

void anydoll_anim_seek(AnyDollEngine *e, float time_sec) {
    if (!e) return;
    if (time_sec < 0.0f) time_sec = 0.0f;
    if (time_sec > e->custom_anim.duration_sec) time_sec = e->custom_anim.duration_sec;
    e->custom_anim.cur_time = time_sec;
    e->custom_anim.playing = 0;
    if (e->custom_anim.count > 0) {
        e->custom_anim.active = 1;
        apply_custom_anim_frame(e, 0.0);
        if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
            live_app_repose_now(&e->robin_app);
        } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
            uni_anim_step(&e->uni_anim, &e->uni_model, 0.0);
        }
    }
}

void anydoll_anim_set_playback(AnyDollEngine *e, int active, int playing, int loop_mode, float duration_sec, float speed) {
    if (!e) return;
    if (duration_sec >= 0.2f && duration_sec <= 120.0f) e->custom_anim.duration_sec = duration_sec;
    if (loop_mode >= CUSTOM_LOOP_CLAMP && loop_mode <= CUSTOM_LOOP_PINGPONG) e->custom_anim.loop_mode = loop_mode;
    if (speed >= 0.1f && speed <= 4.0f) e->custom_anim.speed = speed;
    e->custom_anim.active = (active && e->custom_anim.count > 0) ? 1 : 0;
    e->custom_anim.playing = (playing && e->custom_anim.active) ? 1 : 0;
    if (e->custom_anim.playing && e->custom_anim.loop_mode == CUSTOM_LOOP_CLAMP &&
        e->custom_anim.cur_time >= e->custom_anim.duration_sec - 1e-3f) {
        e->custom_anim.cur_time = 0.0f;
    }
    if (e->custom_anim.playing) {
        apply_custom_anim_frame(e, 0.0);
    }
}

void anydoll_anim_get_state(const AnyDollEngine *e, float out6[6]) {
    if (!out6) return;
    if (!e) { memset(out6, 0, 6 * sizeof(float)); return; }
    out6[0] = (float)e->custom_anim.active;
    out6[1] = (float)e->custom_anim.playing;
    out6[2] = e->custom_anim.cur_time;
    out6[3] = e->custom_anim.duration_sec;
    out6[4] = (float)e->custom_anim.loop_mode;
    out6[5] = e->custom_anim.speed;
}

int anydoll_anim_save_json(AnyDollEngine *e, const char *name, char *out_buf, size_t cap) {
    if (!e || !out_buf || cap < 128) return -1;
    if (name && name[0]) {
        snprintf(e->custom_anim.name, sizeof e->custom_anim.name, "%s", name);
    }
    return custom_anim_serialize_json(&e->custom_anim, out_buf, cap);
}

int anydoll_anim_load_json(AnyDollEngine *e, const char *json_str) {
    if (!e || !json_str) return 0;
    int ok = custom_anim_deserialize_json(&e->custom_anim, json_str);
    if (ok) {
        e->custom_anim.cur_time = 0.0f;
        e->custom_anim.active = 1;
        e->custom_anim.playing = 1;
        apply_custom_anim_frame(e, 0.0);
    }
    return ok;
}


static void preset_norm_q(float out[4], float w, float x, float y, float z) {
    float l = sqrtf(w*w + x*x + y*y + z*z);
    if (l < 1e-6f) { out[0] = 1.0f; out[1] = out[2] = out[3] = 0.0f; return; }
    out[0] = w / l; out[1] = x / l; out[2] = y / l; out[3] = z / l;
}

static int robin_find_bone_exact(const BodyPack *pk, const char *name);

static int preset_resolve_bone(const AnyDollEngine *e, int uni_slot, const char *robin_name) {
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        return robin_find_bone_exact(&e->robin_pk, robin_name);
    }
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        return uni_slot;
    }
    return -1;
}

static void preset_add_bone(const AnyDollEngine *e, int *ids, float *qs, int *nb,
                            int uni_slot, const char *robin_name,
                            float w, float x, float y, float z) {
    if (*nb >= CUSTOM_ANIM_MAX_BONES) return;
    int id = preset_resolve_bone(e, uni_slot, robin_name);
    if (id < 0) return;
    ids[*nb] = id;
    preset_norm_q(&qs[4 * (*nb)], w, x, y, z);
    (*nb)++;
}

int anydoll_anim_load_preset(AnyDollEngine *e, int preset_id) {
    if (!e) return 0;
    if (e->mode != ANYDOLL_MODE_ROBIN_PACK && e->mode != ANYDOLL_MODE_UNIVERSAL) return 0;

    custom_anim_clear(&e->custom_anim);
    e->custom_anim.rig_format = (e->mode == ANYDOLL_MODE_ROBIN_PACK) ? 1 : 2;
    e->custom_anim.speed = 1.0f;

    float h0[3] = { 0.0f, 0.0f, 0.0f };
    int ids[CUSTOM_ANIM_MAX_BONES];
    float qs[CUSTOM_ANIM_MAX_BONES * 4];
    int nb = 0;

    if (preset_id == 0) {
        /* 0: 挥手打招呼循环 (3.0s 无缝 Wrap) */
        snprintf(e->custom_anim.name, sizeof e->custom_anim.name, "Wave Loop");
        e->custom_anim.duration_sec = 3.0f;
        e->custom_anim.loop_mode = CUSTOM_LOOP_WRAP;

        custom_anim_set_key(&e->custom_anim, 0.0f, 2, NULL, h0, NULL, NULL, 0);

        nb = 0;
        preset_add_bone(e, ids, qs, &nb, UNI_H_HEAD,       "Bip001 Head",       0.990f,  0.03f,  0.08f,  0.10f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_SPINE,      "Bip001 Spine1",     0.997f,  0.00f,  0.03f, -0.05f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_UPPER_ARM,"Bip001 R UpperArm", 0.820f, -0.16f,  0.20f, -0.50f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_LOWER_ARM,"Bip001 R Forearm",  0.880f,  0.04f,  0.22f, -0.40f);
        custom_anim_set_key(&e->custom_anim, 0.9f, 2, NULL, h0, ids, qs, nb);

        nb = 0;
        preset_add_bone(e, ids, qs, &nb, UNI_H_HEAD,       "Bip001 Head",       0.990f,  0.04f, -0.06f, -0.08f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_SPINE,      "Bip001 Spine1",     0.997f,  0.00f, -0.03f,  0.04f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_UPPER_ARM,"Bip001 R UpperArm", 0.830f, -0.14f,  0.16f, -0.51f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_LOWER_ARM,"Bip001 R Forearm",  0.940f,  0.02f,  0.14f, -0.22f);
        custom_anim_set_key(&e->custom_anim, 1.8f, 2, NULL, h0, ids, qs, nb);

        custom_anim_dup_key(&e->custom_anim, 0, 3.0f);
    } else if (preset_id == 1) {
        /* 1: 柔美呼吸摇摆循环 (4.0s 无缝 Wrap) */
        snprintf(e->custom_anim.name, sizeof e->custom_anim.name, "Gentle Sway Loop");
        e->custom_anim.duration_sec = 4.0f;
        e->custom_anim.loop_mode = CUSTOM_LOOP_WRAP;

        custom_anim_set_key(&e->custom_anim, 0.0f, 2, NULL, h0, NULL, NULL, 0);

        nb = 0;
        preset_add_bone(e, ids, qs, &nb, UNI_H_SPINE,      "Bip001 Spine1",     0.996f,  0.03f,  0.04f,  0.06f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_CHEST,      "Bip001 Spine2",     0.996f,  0.04f,  0.03f,  0.04f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_HEAD,       "Bip001 Head",       0.994f, -0.02f, -0.06f, -0.08f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_L_UPPER_ARM,"Bip001 L UpperArm", 0.992f,  0.00f,  0.04f,  0.10f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_UPPER_ARM,"Bip001 R UpperArm", 0.992f,  0.00f, -0.04f, -0.10f);
        custom_anim_set_key(&e->custom_anim, 1.3f, 2, NULL, h0, ids, qs, nb);

        nb = 0;
        preset_add_bone(e, ids, qs, &nb, UNI_H_SPINE,      "Bip001 Spine1",     0.996f, -0.02f, -0.04f, -0.06f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_CHEST,      "Bip001 Spine2",     0.996f, -0.02f, -0.03f, -0.04f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_HEAD,       "Bip001 Head",       0.994f,  0.03f,  0.06f,  0.08f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_L_UPPER_ARM,"Bip001 L UpperArm", 0.995f,  0.00f, -0.03f,  0.06f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_UPPER_ARM,"Bip001 R UpperArm", 0.995f,  0.00f,  0.03f, -0.06f);
        custom_anim_set_key(&e->custom_anim, 2.7f, 2, NULL, h0, ids, qs, nb);

        custom_anim_dup_key(&e->custom_anim, 0, 4.0f);
    } else if (preset_id == 2) {
        /* 2: 可爱歪头互动循环 (2.4s 往返 Ping-Pong) */
        snprintf(e->custom_anim.name, sizeof e->custom_anim.name, "Cute Tilt PingPong");
        e->custom_anim.duration_sec = 2.4f;
        e->custom_anim.loop_mode = CUSTOM_LOOP_PINGPONG;

        nb = 0;
        preset_add_bone(e, ids, qs, &nb, UNI_H_HEAD,       "Bip001 Head",       0.985f,  0.05f,  0.08f,  0.14f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_L_UPPER_ARM,"Bip001 L UpperArm", 0.960f,  0.10f, -0.12f, -0.22f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_L_LOWER_ARM,"Bip001 L Forearm",  0.940f, -0.06f, -0.16f, -0.26f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_UPPER_ARM,"Bip001 R UpperArm", 0.960f, -0.10f,  0.10f, -0.22f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_LOWER_ARM,"Bip001 R Forearm",  0.940f,  0.06f,  0.15f, -0.28f);
        custom_anim_set_key(&e->custom_anim, 0.0f, 2, NULL, h0, ids, qs, nb);

        custom_anim_set_key(&e->custom_anim, 1.2f, 2, NULL, h0, NULL, NULL, 0);

        nb = 0;
        preset_add_bone(e, ids, qs, &nb, UNI_H_HEAD,       "Bip001 Head",       0.985f,  0.05f, -0.08f, -0.14f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_L_UPPER_ARM,"Bip001 L UpperArm", 0.955f,  0.12f, -0.14f, -0.25f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_L_LOWER_ARM,"Bip001 L Forearm",  0.935f, -0.06f, -0.18f, -0.28f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_UPPER_ARM,"Bip001 R UpperArm", 0.955f, -0.12f,  0.12f, -0.25f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_LOWER_ARM,"Bip001 R Forearm",  0.935f,  0.06f,  0.18f, -0.30f);
        custom_anim_set_key(&e->custom_anim, 2.4f, 2, NULL, h0, ids, qs, nb);
    } else {
        /* 3: 优雅抬腿展姿循环 (3.6s 无缝 Wrap) */
        snprintf(e->custom_anim.name, sizeof e->custom_anim.name, "Graceful Pose Loop");
        e->custom_anim.duration_sec = 3.6f;
        e->custom_anim.loop_mode = CUSTOM_LOOP_WRAP;

        custom_anim_set_key(&e->custom_anim, 0.0f, 2, NULL, h0, NULL, NULL, 0);

        nb = 0;
        preset_add_bone(e, ids, qs, &nb, UNI_H_HEAD,       "Bip001 Head",       0.986f,  0.04f,  0.10f,  0.11f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_SPINE,      "Bip001 Spine1",     0.996f, -0.02f,  0.06f, -0.05f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_UPPER_ARM,"Bip001 R UpperArm", 0.850f, -0.16f,  0.18f, -0.46f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_LOWER_ARM,"Bip001 R Forearm",  0.900f,  0.04f,  0.20f, -0.36f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_L_UPPER_LEG,"Bip001 L Thigh",    0.920f, -0.05f,  0.04f,  0.38f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_L_LOWER_LEG,"Bip001 L Calf",     0.925f,  0.00f,  0.00f, -0.37f);
        custom_anim_set_key(&e->custom_anim, 1.3f, 2, NULL, h0, ids, qs, nb);

        nb = 0;
        preset_add_bone(e, ids, qs, &nb, UNI_H_HEAD,       "Bip001 Head",       0.988f,  0.03f,  0.06f,  0.08f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_SPINE,      "Bip001 Spine1",     0.997f, -0.02f,  0.04f, -0.04f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_UPPER_ARM,"Bip001 R UpperArm", 0.870f, -0.14f,  0.16f, -0.43f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_R_LOWER_ARM,"Bip001 R Forearm",  0.935f,  0.02f,  0.14f, -0.25f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_L_UPPER_LEG,"Bip001 L Thigh",    0.935f, -0.04f,  0.04f,  0.34f);
        preset_add_bone(e, ids, qs, &nb, UNI_H_L_LOWER_LEG,"Bip001 L Calf",     0.940f,  0.00f,  0.00f, -0.33f);
        custom_anim_set_key(&e->custom_anim, 2.2f, 2, NULL, h0, ids, qs, nb);

        custom_anim_dup_key(&e->custom_anim, 0, 3.6f);
    }

    e->custom_anim.cur_time = 0.0f;
    e->custom_anim.active = 1;
    e->custom_anim.playing = 1;
    apply_custom_anim_frame(e, 0.0);
    return e->custom_anim.count > 0 ? 1 : 0;
}

/* -------------------------------------------------------------------------- */
/* Real-Time Tactile Touch & Cloth/Hair/Skirt Finger-Grab Physics             */
/* -------------------------------------------------------------------------- */

static void build_robin_ray(const AnyDollEngine *e, float nx, float ny, float ro[3], float rd[3]);
static void world_vec_to_arm(const float arm[16], const float vw[3], float out_a[3]);

int anydoll_grab_drag(AnyDollEngine *e, float norm_x, float norm_y, float dx_px, float dy_px) {
    if (!e) return 0;
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.fr.pose) {
        const float *M = e->robin_app.view.cam;
        float drag_w[3];
        for (int k = 0; k < 3; k++) drag_w[k] = M[k] * dx_px - M[4 + k] * dy_px;
        float dmag = sqrtf(drag_w[0]*drag_w[0] + drag_w[1]*drag_w[1] + drag_w[2]*drag_w[2]);
        if (dmag < 0.3f) return 0;
        for (int k = 0; k < 3; k++) drag_w[k] /= dmag;
        float strength = um_clampf(dmag * 0.0045f, 0.003f, 0.060f);

        /* Global exact 3D Möller-Trumbore surface raycast: empty space returns 0 cleanly */
        if (e->robin_gl) {
            float ro[3], rd[3], world[3], wnrm[3], arm_pt[3], rest[3], rnrm[3];
            int zone = 0, is_stock = 0;
            build_robin_ray(e, norm_x, norm_y, ro, rd);
            if (!draw_gl_pick_model_surface(e->robin_gl, ro, rd, world, wnrm, arm_pt, rest, rnrm, &zone, &is_stock)) {
                return 0;
            }
            /* Inject exact localized 3D impulse around hit surface point */
            if (zone == 3 && !e->robin_skirt_hidden) {
                float pull_w[3] = { drag_w[0] * strength * 1.4f, drag_w[1] * strength * 1.4f, drag_w[2] * strength * 1.4f };
                float pull_arm[3];
                world_vec_to_arm(e->robin_app.fr.arm_world, pull_w, pull_arm);
                live_app_set_skirt_hold(&e->robin_app, 1, arm_pt, pull_arm, 0.13f);
                live_app_set_skirt_hold(&e->robin_app, 0, NULL, NULL, 0.0f);
            }
        }
        float zoom_boost = 1.0f + um_clampf(e->robin_app.cam.o.zoom, 0.0f, 1.5f) * 0.40f;
        float rad = 0.135f * zoom_boost;
        float r2 = rad * rad;
        float inv2s2 = 1.0f / (2.0f * (rad * 0.42f) * (rad * 0.42f));

        /* Pass 1: Check 11 anatomical soft-body/muscle centers first for direct tactile push/jiggle */
        int best_soft = -1;
        float best_soft_d2 = r2 * 0.72f;
        for (int si = 0; si < ROBIN_PHYS_SOFT_COUNT; si++) {
            const RobinSoftNode *sn = &e->robin_app.phys.soft[si];
            if (sn->anchor_bone < 0) continue;
            float p_arm[3], p_w[3];
            const float *D = e->robin_app.fr.deform + 16 * (size_t)sn->anchor_bone;
            rphys_xform_pt(p_arm, D, sn->rest_center);
            rphys_xform_pt(p_w, e->robin_app.fr.arm_world, p_arm);
            float sx, sy;
            if (!project_robin_point(&e->robin_app.view, asp, p_w, &sx, &sy)) continue;
            float ddx = (norm_x - sx) * asp, ddy = (norm_y - sy);
            float d2 = ddx*ddx + ddy*ddy;
            if (d2 < best_soft_d2) {
                best_soft_d2 = d2;
                best_soft = si;
            }
        }

        /* Pass 2: Check XPBD chains (Hair/Wings, Skirt/Cloth) & Head (exclude Elbow/Shake/Twist!) */
        int best_grp = 0;
        float best_d2 = r2;
        for (uint32_t b = 0; b < e->robin_pk.n_bones; b++) {
            const char *bn = body_str(&e->robin_pk, e->robin_pk.bones[b].name);
            int grp = 0;
            if (ci_has(bn, "Hair") || ci_has(bn, "Wing") || ci_has(bn, "Bang") || ci_has(bn, "Halo")) grp = 1;
            else if (!e->robin_skirt_hidden && !ci_has(bn, "Elbow") && !ci_has(bn, "Shake") && !ci_has(bn, "Twist") &&
                     (ci_has(bn, "Skirt") || ci_has(bn, "Ribbon") || ci_has(bn, "Sleeve") ||
                      ci_has(bn, "Dress") || ci_has(bn, "Cloth") || ci_has(bn, "Tail") ||
                      ci_has(bn, "Bow") || ci_has(bn, "Belt"))) grp = 2;
            else if (strcmp(bn, "Bip001 Head") == 0) grp = 3;
            if (grp == 0) continue;

            float bw[16];
            body_bone_world(&e->robin_pk, &e->robin_app.fr, (int)b, bw);
            float sx, sy;
            if (!project_robin_point(&e->robin_app.view, asp, bw + 12, &sx, &sy)) continue;
            float ddx = (norm_x - sx) * asp, ddy = (norm_y - sy);
            float d2 = ddx*ddx + ddy*ddy;
            float score = (grp == 3) ? (d2 + 0.0015f) : d2;
            if (d2 < r2 && score < best_d2) {
                best_d2 = score;
                best_grp = grp;
            }
        }

        /* If touching a soft-body/muscle region directly (breasts, glutes, belly, thighs, calves, arms) */
        if (best_soft >= 0 && (best_grp == 0 || best_soft_d2 < best_d2 * 1.15f)) {
            float imp[3] = {
                drag_w[0] * strength * 11.0f,
                drag_w[1] * strength * 11.0f,
                drag_w[2] * strength * 11.0f
            };
            live_app_phys_impulse_soft(&e->robin_app, best_soft, imp);
            return 1;
        }
        if (best_grp == 0) return 0;

        /* Pass 3: Inject realistic localized 3D velocity/torque impulse into XPBD chains or Head */
        int hit = 0;
        if (best_grp == 3) {
            float up[3] = { 0.0f, 0.0f, 1.0f }, ax[3];
            rphys_v3cross(ax, up, drag_w);
            live_app_phys_impulse_head(&e->robin_app, ax, strength * 14.0f);
            return 1;
        }
        float gain = (best_grp == 2) ? 6.5f : 11.5f;
        for (uint32_t b = 0; b < e->robin_pk.n_bones; b++) {
            const char *bn = body_str(&e->robin_pk, e->robin_pk.bones[b].name);
            int grp = 0;
            if (ci_has(bn, "Hair") || ci_has(bn, "Wing") || ci_has(bn, "Bang") || ci_has(bn, "Halo")) grp = 1;
            else if (!e->robin_skirt_hidden && !ci_has(bn, "Elbow") && !ci_has(bn, "Shake") && !ci_has(bn, "Twist") &&
                     (ci_has(bn, "Skirt") || ci_has(bn, "Ribbon") || ci_has(bn, "Sleeve") ||
                      ci_has(bn, "Dress") || ci_has(bn, "Cloth") || ci_has(bn, "Tail") ||
                      ci_has(bn, "Bow") || ci_has(bn, "Belt"))) grp = 2;
            if (grp != best_grp) continue;

            float bw[16];
            body_bone_world(&e->robin_pk, &e->robin_app.fr, (int)b, bw);
            float sx, sy;
            if (!project_robin_point(&e->robin_app.view, asp, bw + 12, &sx, &sy)) continue;
            float ddx = (norm_x - sx) * asp, ddy = (norm_y - sy);
            float d2 = ddx*ddx + ddy*ddy;
            if (d2 < r2) {
                float w = expf(-d2 * inv2s2);
                float imp[3] = {
                    drag_w[0] * strength * w * gain,
                    drag_w[1] * strength * w * gain,
                    drag_w[2] * strength * w * gain
                };
                live_app_phys_impulse_chain(&e->robin_app, (int)b, imp);
                hit = 1;
            }
        }
        return hit;
    }

    if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_anim.bone_world) {
        float eye[3], view[16], vp[16];
        uni_cam_compute_vp(&e->uni_cam, asp, eye, view, vp);
        float cam_r[3] = { view[0], view[4], view[8] };
        float cam_u[3] = { view[1], view[5], view[9] };
        float cam_f[3] = { -view[2], -view[6], -view[10] };

        int ref_b = e->uni_model.human_bone[UNI_H_CHEST];
        if (ref_b < 0) ref_b = e->uni_model.human_bone[UNI_H_HIPS];
        float cz = 1.6f;
        if (ref_b >= 0) {
            const float *bw = e->uni_anim.bone_world + (size_t)ref_b * 16;
            float d[3] = { bw[12] - eye[0], bw[13] - eye[1], bw[14] - eye[2] };
            cz = d[0]*cam_f[0] + d[1]*cam_f[1] + d[2]*cam_f[2];
            if (cz < 0.08f) cz = 0.6f;
        }
        float wp[3];
        unproject_uni_at_depth(eye, view, e->uni_cam.fov_deg, asp, norm_x, norm_y, cz, wp);
        float scale = 0.0022f * fmaxf(cz, 0.35f);
        float wdelta[3] = {
            (cam_r[0]*dx_px - cam_u[0]*dy_px) * scale,
            (cam_r[1]*dx_px - cam_u[1]*dy_px) * scale,
            (cam_r[2]*dx_px - cam_u[2]*dy_px) * scale
        };
        /* Strictly group-isolated local spring grab (HAIR vs CLOTH) — no global wind blow! */
        uni_spring_grab_world(&e->uni_model, wp, wdelta, 0.24f);
        return 1;
    }
    return 0;
}

int anydoll_touch_at(AnyDollEngine *e, float norm_x, float norm_y) {
    if (!e) return UNI_ZONE_NONE;
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;

    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        float eye[3], view[16], vp[16];
        uni_cam_compute_vp(&e->uni_cam, asp, eye, view, vp);

        typedef struct { int slot; float y_off; UniTouchZone zone; float radius; } Probe;
        static const Probe PROBES[] = {
            { UNI_H_HEAD,        0.13f, UNI_ZONE_HEAD,  0.11f },
            { UNI_H_HEAD,        0.02f, UNI_ZONE_FACE,  0.10f },
            { UNI_H_NECK,        0.02f, UNI_ZONE_FACE,  0.08f },
            { UNI_H_L_HAND,      0.00f, UNI_ZONE_HAND,  0.11f },
            { UNI_H_R_HAND,      0.00f, UNI_ZONE_HAND,  0.11f },
            { UNI_H_L_LOWER_ARM, 0.00f, UNI_ZONE_HAND,  0.09f },
            { UNI_H_R_LOWER_ARM, 0.00f, UNI_ZONE_HAND,  0.09f },
            { UNI_H_UPPER_CHEST, 0.00f, UNI_ZONE_TORSO, 0.12f },
            { UNI_H_CHEST,       0.00f, UNI_ZONE_TORSO, 0.12f },
            { UNI_H_SPINE,       0.00f, UNI_ZONE_TORSO, 0.11f },
            { UNI_H_HIPS,       -0.05f, UNI_ZONE_LEGS,  0.13f },
            { UNI_H_L_UPPER_LEG, 0.00f, UNI_ZONE_LEGS,  0.12f },
            { UNI_H_R_UPPER_LEG, 0.00f, UNI_ZONE_LEGS,  0.12f },
            { UNI_H_L_LOWER_LEG, 0.00f, UNI_ZONE_LEGS,  0.11f },
            { UNI_H_R_LOWER_LEG, 0.00f, UNI_ZONE_LEGS,  0.11f },
        };

        UniTouchZone best_zone = UNI_ZONE_NONE;
        float best_score = 1e9f;
        float best_dx = 0.0f, best_dy = 0.0f;
        float zoom_boost = 1.0f + um_clampf(e->uni_cam.zoom, 0.0f, 1.5f) * 0.65f;

        for (size_t i = 0; i < sizeof(PROBES) / sizeof(PROBES[0]); i++) {
            int bi = e->uni_model.human_bone[PROBES[i].slot];
            if (bi < 0 || !e->uni_anim.bone_world) continue;
            const float *bw = e->uni_anim.bone_world + (size_t)bi * 16;
            float wp[3] = { bw[12], bw[13] + PROBES[i].y_off, bw[14] };
            float sx, sy;
            if (!project_uni_point(vp, wp, &sx, &sy)) continue;
            float dx = (norm_x - sx) * asp;
            float dy = (norm_y - sy);
            float dist = sqrtf(dx*dx + dy*dy);
            float rad = PROBES[i].radius * zoom_boost;
            if (dist < rad) {
                float score = dist / rad;
                if (score < best_score) {
                    best_score = score;
                    best_zone = PROBES[i].zone;
                    best_dx = norm_x - sx;
                    best_dy = norm_y - sy;
                }
            }
        }

        if (best_zone != UNI_ZONE_NONE) {
            float rel_x = um_clampf(best_dx * 6.0f, -1.0f, 1.0f);
            float rel_y = um_clampf(best_dy * 6.0f, -1.0f, 1.0f);
            uni_anim_touch_zone(&e->uni_anim, best_zone, rel_x, rel_y);
        }
        return (int)best_zone;
    }

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.fr.pose) {
        typedef struct { const char *bone; float z_off; UniTouchZone zone; float radius; } RProbe;
        static const RProbe RPROBES[] = {
            { "Bip001 Head",     0.15f, UNI_ZONE_HEAD,  0.11f },
            { "Bip001 Head",     0.03f, UNI_ZONE_FACE,  0.10f },
            { "Head",            0.15f, UNI_ZONE_HEAD,  0.11f },
            { "Head",            0.03f, UNI_ZONE_FACE,  0.10f },
            { "Bip001 L Hand",   0.00f, UNI_ZONE_HAND,  0.11f },
            { "Bip001 R Hand",   0.00f, UNI_ZONE_HAND,  0.11f },
            { "Bip001 Spine2",   0.00f, UNI_ZONE_TORSO, 0.12f },
            { "Bip001 Spine1",   0.00f, UNI_ZONE_TORSO, 0.12f },
            { "Bip001 Pelvis",  -0.06f, UNI_ZONE_LEGS,  0.14f },
            { "Bip001 L Thigh",  0.00f, UNI_ZONE_LEGS,  0.13f },
            { "Bip001 R Thigh",  0.00f, UNI_ZONE_LEGS,  0.13f },
            { "Bip001 L Calf",   0.00f, UNI_ZONE_LEGS,  0.12f },
            { "Bip001 R Calf",   0.00f, UNI_ZONE_LEGS,  0.12f },
        };

        UniTouchZone best_zone = UNI_ZONE_NONE;
        float best_score = 1e9f;
        float best_dx = 0.0f;
        float zoom_boost = 1.0f + um_clampf(e->robin_app.cam.o.zoom, 0.0f, 1.5f) * 0.65f;

        for (size_t i = 0; i < sizeof(RPROBES) / sizeof(RPROBES[0]); i++) {
            int bi = body_find_bone(&e->robin_pk, RPROBES[i].bone);
            if (bi < 0) continue;
            float bw[16];
            body_bone_world(&e->robin_pk, &e->robin_app.fr, bi, bw);
            float wp[3] = { bw[12], bw[13], bw[14] + RPROBES[i].z_off };
            float sx, sy;
            if (!project_robin_point(&e->robin_app.view, asp, wp, &sx, &sy)) continue;
            float dx = (norm_x - sx) * asp;
            float dy = (norm_y - sy);
            float dist = sqrtf(dx*dx + dy*dy);
            float rad = RPROBES[i].radius * zoom_boost;
            if (dist < rad) {
                float score = dist / rad;
                if (score < best_score) {
                    best_score = score;
                    best_zone = RPROBES[i].zone;
                    best_dx = norm_x - sx;
                }
            }
        }

        /* Apply REAL physical spring recoil on the exact touched bone + gentle expression (NO stiff canned wave!) */
        if (best_zone != UNI_ZONE_NONE && e->robin_app.m) {
            const float *M = e->robin_app.view.cam;
            float cam_r[3] = { M[0], M[1], M[2] };
            float cam_u[3] = { M[4], M[5], M[6] };
            float cam_f[3] = { -M[8], -M[9], -M[10] };
            float sign = best_dx >= 0.0f ? 1.0f : -1.0f;

            /* Also find closest soft-body / muscle node so tapping breasts, glutes, belly, thighs or calves gives exact 3D poke recoil */
            int hit_soft = -1;
            float hit_soft_d2 = 0.025f * zoom_boost * zoom_boost;
            for (int si = 0; si < ROBIN_PHYS_SOFT_COUNT; si++) {
                const RobinSoftNode *sn = &e->robin_app.phys.soft[si];
                if (sn->anchor_bone < 0) continue;
                float p_arm[3], p_w[3], sx, sy;
                rphys_xform_pt(p_arm, e->robin_app.fr.deform + 16 * (size_t)sn->anchor_bone, sn->rest_center);
                rphys_xform_pt(p_w, e->robin_app.fr.arm_world, p_arm);
                if (!project_robin_point(&e->robin_app.view, asp, p_w, &sx, &sy)) continue;
                float ddx = (norm_x - sx) * asp, ddy = (norm_y - sy);
                float d2 = ddx*ddx + ddy*ddy;
                if (d2 < hit_soft_d2) { hit_soft_d2 = d2; hit_soft = si; }
            }
            if (hit_soft >= 0) {
                float poke_w[3] = {
                    cam_f[0] * 0.95f + cam_r[0] * sign * 0.25f + cam_u[0] * 0.18f,
                    cam_f[1] * 0.95f + cam_r[1] * sign * 0.25f + cam_u[1] * 0.18f,
                    cam_f[2] * 0.95f + cam_r[2] * sign * 0.25f + cam_u[2] * 0.18f
                };
                live_app_phys_impulse_soft(&e->robin_app, hit_soft, poke_w);
            }

            switch (best_zone) {
            case UNI_ZONE_HEAD:
                live_app_phys_impulse_head(&e->robin_app, cam_f, sign * 2.2f);
                live_app_phys_impulse_head(&e->robin_app, cam_r, 1.6f);
                anydoll_grab_drag(e, norm_x, norm_y, sign * 8.0f, 6.0f);
                live_app_mood(&e->robin_app, 1); /* warm happy */
                motion_blink(e->robin_app.m);
                break;
            case UNI_ZONE_FACE:
                live_app_phys_impulse_head(&e->robin_app, cam_u, -sign * 2.8f);
                live_app_mood(&e->robin_app, 2); /* shy/cheerful */
                motion_blink(e->robin_app.m);
                break;
            case UNI_ZONE_HAND: {
                float arm_imp[3] = { cam_f[0] * 0.55f, cam_f[1] * 0.55f, cam_f[2] * 0.55f + 0.25f };
                live_app_phys_impulse_soft(&e->robin_app, sign > 0 ? RPHYS_ARM_L : RPHYS_ARM_R, arm_imp);
                live_app_mood(&e->robin_app, 1);
                break;
            }
            case UNI_ZONE_TORSO: {
                if (hit_soft < 0) {
                    float chest_imp[3] = { cam_f[0] * 0.85f, cam_f[1] * 0.85f, cam_f[2] * 0.85f + 0.18f };
                    live_app_phys_impulse_soft(&e->robin_app, RPHYS_BREAST_L, chest_imp);
                    live_app_phys_impulse_soft(&e->robin_app, RPHYS_BREAST_R, chest_imp);
                }
                live_app_mood(&e->robin_app, 6); /* surprised */
                break;
            }
            case UNI_ZONE_LEGS: {
                if (hit_soft < 0) {
                    float glute_imp[3] = { cam_f[0] * 0.72f, cam_f[1] * 0.72f, cam_f[2] * 0.72f + 0.14f };
                    live_app_phys_impulse_soft(&e->robin_app, sign > 0 ? RPHYS_GLUTE_L : RPHYS_GLUTE_R, glute_imp);
                    live_app_phys_impulse_soft(&e->robin_app, sign > 0 ? RPHYS_THIGH_L : RPHYS_THIGH_R, glute_imp);
                }
                /* Real physical finger-poke on dress: localized inward normal press into body capsule,
                 * NOT a wide sideways tsunami drag! Settles smoothly under gravity & weft tension. */
                if (!e->robin_skirt_hidden) {
                    float poke_r = 0.085f * zoom_boost;
                    float poke_r2 = poke_r * poke_r;
                    float poke_inv2s2 = 1.0f / (2.0f * (poke_r * 0.48f) * (poke_r * 0.48f));
                    for (uint32_t b = 0; b < e->robin_pk.n_bones; b++) {
                        const char *bn = body_str(&e->robin_pk, e->robin_pk.bones[b].name);
                        if (ci_has(bn, "Elbow") || ci_has(bn, "Shake") || ci_has(bn, "Twist")) continue;
                        if (!(ci_has(bn, "Skirt") || ci_has(bn, "Ribbon") || ci_has(bn, "Sleeve") ||
                              ci_has(bn, "Dress") || ci_has(bn, "Cloth") || ci_has(bn, "Tail") ||
                              ci_has(bn, "Bow") || ci_has(bn, "Belt"))) continue;
                        float bw[16], sx, sy;
                        body_bone_world(&e->robin_pk, &e->robin_app.fr, (int)b, bw);
                        if (!project_robin_point(&e->robin_app.view, asp, bw + 12, &sx, &sy)) continue;
                        float ddx = (norm_x - sx) * asp, ddy = (norm_y - sy);
                        float d2 = ddx*ddx + ddy*ddy;
                        if (d2 < poke_r2) {
                            float w = expf(-d2 * poke_inv2s2);
                            float poke[3] = {
                                (cam_f[0] * 0.45f + cam_r[0] * sign * 0.06f - cam_u[0] * 0.05f) * w,
                                (cam_f[1] * 0.45f + cam_r[1] * sign * 0.06f - cam_u[1] * 0.05f) * w,
                                (cam_f[2] * 0.45f + cam_r[2] * sign * 0.06f - cam_u[2] * 0.05f) * w
                            };
                            live_app_phys_impulse_chain(&e->robin_app, (int)b, poke);
                        }
                    }
                }
                live_app_mood(&e->robin_app, 5);
                break;
            }
            default: break;
            }
            e->robin_app.dirty = 1;
        }
        return (int)best_zone;
    }

    return UNI_ZONE_NONE;
}


void anydoll_set_stocking(AnyDollEngine *e, int enabled, float r, float g, float b,
                          float denier, int style, float left_lvl, float right_lvl) {
    if (!e) return;
    e->stocking_on = enabled ? 1 : 0;
    e->stocking_rgb[0] = um_clampf(r, 0.0f, 1.0f);
    e->stocking_rgb[1] = um_clampf(g, 0.0f, 1.0f);
    e->stocking_rgb[2] = um_clampf(b, 0.0f, 1.0f);
    e->stocking_denier = um_clampf(denier, 0.0f, 1.0f);
    e->stocking_style = (style < 0) ? 0 : (style > 7 ? 7 : style);
    e->stocking_l = um_clampf(left_lvl, 0.0f, 1.0f);
    e->stocking_r = um_clampf(right_lvl, 0.0f, 1.0f);
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_app.dirty = 1;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_gl) {
        uni_gl_set_stocking(e->uni_gl, e->stocking_on,
                            e->stocking_rgb[0], e->stocking_rgb[1], e->stocking_rgb[2],
                            e->stocking_denier, e->stocking_style, e->stocking_l, e->stocking_r);
    }
}

void anydoll_get_stocking(const AnyDollEngine *e, float out8[8]) {
    if (!out8) return;
    if (!e) { memset(out8, 0, 8 * sizeof(float)); return; }
    out8[0] = (float)e->stocking_on;
    out8[1] = e->stocking_rgb[0];
    out8[2] = e->stocking_rgb[1];
    out8[3] = e->stocking_rgb[2];
    out8[4] = e->stocking_denier;
    out8[5] = (float)e->stocking_style;
    out8[6] = e->stocking_l;
    out8[7] = e->stocking_r;
}

void anydoll_set_garment_peel(AnyDollEngine *e, float outer_peel, float skirt_peel) {
    (void)outer_peel; (void)skirt_peel;
    if (!e) return;
    /* Manual pinch-to-peel applies ONLY to stockings; garments stay cleanly intact */
    e->outer_peel = 0.0f;
    e->skirt_peel = 0.0f;
}

void anydoll_get_garment_peel(const AnyDollEngine *e, float out2[2]) {
    if (!out2) return;
    if (!e) { out2[0] = 0.0f; out2[1] = 0.0f; return; }
    out2[0] = e->outer_peel;
    out2[1] = e->skirt_peel;
}

static int robin_find_bone_exact(const BodyPack *pk, const char *name) {
    for (uint32_t b = 0; b < pk->n_bones; b++) {
        if (strcmp(body_str(pk, pk->bones[b].name), name) == 0) return (int)b;
    }
    return -1;
}

int anydoll_peel_drag(AnyDollEngine *e, float norm_x, float norm_y, float dx_px, float dy_px) {
    if (!e) return 0;
    if (e->mode != ANYDOLL_MODE_ROBIN_PACK || !e->robin_app_ready || !e->robin_app.fr.pose) return 0;
    float dmag = sqrtf(dx_px * dx_px + dy_px * dy_px);
    if (dmag < 0.5f) return 0;

    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;
    float h_px = (e->height > 0) ? (float)e->height : 1600.0f;
    float zoom_boost = 1.0f + um_clampf(e->robin_app.cam.o.zoom, 0.0f, 1.5f) * 0.45f;
    float rad = 0.19f * zoom_boost;
    float r2 = rad * rad;

    /* Manual pinch-to-peel applies STRICTLY to Left (zone 3) & Right (zone 4) leg stockings */
    static const struct { const char *bone; int zone; } SAMPLES[] = {
        { "Bip001 L Thigh", 3 },
        { "Bip001 L Calf",  3 },
        { "Bip001 L Foot",  3 },
        { "Bip001 L Toe0",  3 },
        { "Bip001 R Thigh", 4 },
        { "Bip001 R Calf",  4 },
        { "Bip001 R Foot",  4 },
        { "Bip001 R Toe0",  4 },
    };

    int best_zone = 0;
    float best_score = r2;
    float bone_pos[8][3];
    int bone_ok[8];
    memset(bone_ok, 0, sizeof(bone_ok));

    for (int i = 0; i < 8; i++) {
        int bi = robin_find_bone_exact(&e->robin_pk, SAMPLES[i].bone);
        if (bi < 0) continue;
        float bw[16];
        body_bone_world(&e->robin_pk, &e->robin_app.fr, bi, bw);
        bone_pos[i][0] = bw[12]; bone_pos[i][1] = bw[13]; bone_pos[i][2] = bw[14];
        bone_ok[i] = 1;
        float sx, sy;
        if (!project_robin_point(&e->robin_app.view, asp, bone_pos[i], &sx, &sy)) continue;
        float ddx = (norm_x - sx) * asp, ddy = (norm_y - sy);
        float d2 = ddx * ddx + ddy * ddy;
        if (d2 < r2 && d2 < best_score) {
            best_score = d2;
            best_zone = SAMPLES[i].zone;
        }
    }

    const int leg_pairs[4][3] = {
        { 0, 1, 3 }, { 1, 2, 3 },
        { 4, 5, 4 }, { 5, 6, 4 },
    };
    for (int p = 0; p < 4; p++) {
        int a = leg_pairs[p][0], b = leg_pairs[p][1], z = leg_pairs[p][2];
        if (!bone_ok[a] || !bone_ok[b]) continue;
        for (int k = 1; k <= 2; k++) {
            float t = (float)k / 3.0f;
            float mp[3] = {
                bone_pos[a][0] + (bone_pos[b][0] - bone_pos[a][0]) * t,
                bone_pos[a][1] + (bone_pos[b][1] - bone_pos[a][1]) * t,
                bone_pos[a][2] + (bone_pos[b][2] - bone_pos[a][2]) * t
            };
            float sx, sy;
            if (!project_robin_point(&e->robin_app.view, asp, mp, &sx, &sy)) continue;
            float ddx = (norm_x - sx) * asp, ddy = (norm_y - sy);
            float d2 = ddx * ddx + ddy * ddy;
            if (d2 < r2 && d2 < best_score) {
                best_score = d2;
                best_zone = z;
            }
        }
    }

    if (best_zone != 3 && best_zone != 4) return 0;

    float dy_norm = dy_px / (0.36f * h_px);
    if (best_zone == 3) {
        if (!e->stocking_on && dy_px < -2.0f) {
            e->stocking_on = 1;
            if (e->stocking_l < 0.04f) e->stocking_l = 0.04f;
        }
        if (e->stocking_on) {
            e->stocking_l = um_clampf(e->stocking_l - dy_norm * 0.92f, 0.0f, 1.0f);
        }
    } else if (best_zone == 4) {
        if (!e->stocking_on && dy_px < -2.0f) {
            e->stocking_on = 1;
            if (e->stocking_r < 0.04f) e->stocking_r = 0.04f;
        }
        if (e->stocking_on) {
            e->stocking_r = um_clampf(e->stocking_r - dy_norm * 0.92f, 0.0f, 1.0f);
        }
    }
    e->outer_peel = 0.0f;
    e->skirt_peel = 0.0f;
    e->peel_active_zone = best_zone;
    e->robin_app.dirty = 1;
    return best_zone;
}

void anydoll_clear_stocking_tears(AnyDollEngine *e) {
    if (!e) return;
    e->stocking_tear_count = 0;
    memset(e->stocking_tear_nrm, 0, sizeof(e->stocking_tear_nrm));
    e->sp_grabbing = 0;
    e->sp_active = 0;
    e->sp_tear_idx = -1;
    memset(e->sp_disp, 0, sizeof(e->sp_disp));
    memset(e->sp_vel, 0, sizeof(e->sp_vel));
    memset(e->sp_target_disp, 0, sizeof(e->sp_target_disp));
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) e->robin_app.dirty = 1;
}

int anydoll_stocking_tear_count(const AnyDollEngine *e) {
    return e ? e->stocking_tear_count : 0;
}

void anydoll_preset_stocking_tears(AnyDollEngine *e, int preset) {
    if (!e) return;
    if (preset <= 0) {
        anydoll_clear_stocking_tears(e);
        return;
    }
    e->stocking_on = 1;
    if (preset == 1) {
        /* Light artistic tears: left thigh front + right knee/calf run */
        static const float P[3][4] = {
            {  0.088f, 0.64f,  0.045f, 0.016f },
            { -0.088f, 0.46f,  0.042f, 0.014f },
            {  0.092f, 0.34f,  0.036f, 0.011f }
        };
        static const float C[3][4] = {
            { 0.028f,  0.22f, 0.14f, 1.3f },
            { 0.024f, -0.18f, 0.16f, 2.7f },
            { 0.018f,  0.10f, 0.10f, 4.1f }
        };
        e->stocking_tear_count = 3;
        memcpy(e->stocking_tear_pos, P, sizeof(P));
        memcpy(e->stocking_tear_cfg, C, sizeof(C));
        memset(e->stocking_tear_nrm, 0, sizeof(e->stocking_tear_nrm));
    } else {
        /* Heavy battle-damaged multi-tear & long ladders on both legs */
        static const float P[6][4] = {
            {  0.090f, 0.67f,  0.048f, 0.024f },
            {  0.084f, 0.45f,  0.044f, 0.020f },
            {  0.088f, 0.28f,  0.035f, 0.015f },
            { -0.090f, 0.62f,  0.048f, 0.022f },
            { -0.086f, 0.42f,  0.042f, 0.019f },
            { -0.082f, 0.25f,  0.034f, 0.014f }
        };
        static const float C[6][4] = {
            { 0.042f,  0.28f, 0.22f, 1.1f },
            { 0.034f, -0.15f, 0.20f, 2.4f },
            { 0.026f,  0.18f, 0.14f, 3.8f },
            { 0.038f, -0.25f, 0.24f, 5.2f },
            { 0.032f,  0.12f, 0.18f, 6.7f },
            { 0.022f, -0.10f, 0.12f, 8.1f }
        };
        e->stocking_tear_count = 6;
        memcpy(e->stocking_tear_pos, P, sizeof(P));
        memcpy(e->stocking_tear_cfg, C, sizeof(C));
        memset(e->stocking_tear_nrm, 0, sizeof(e->stocking_tear_nrm));
    }
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) e->robin_app.dirty = 1;
}

static void build_robin_ray(const AnyDollEngine *e, float nx, float ny, float ro[3], float rd[3]) {
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;
    const float *M = e->robin_app.view.cam;
    ro[0] = M[12]; ro[1] = M[13]; ro[2] = M[14];
    float p1[3];
    unproject_robin_at_depth(&e->robin_app.view, asp, nx, ny, 1.0f, p1);
    rd[0] = p1[0] - ro[0]; rd[1] = p1[1] - ro[1]; rd[2] = p1[2] - ro[2];
    float l = sqrtf(rd[0]*rd[0] + rd[1]*rd[1] + rd[2]*rd[2]);
    if (l > 1e-6f) { rd[0] /= l; rd[1] /= l; rd[2] /= l; }
}

static int spawn_or_widen_stocking_tear(AnyDollEngine *e, const float rest[3], const float rnrm[3],
                                        float ang, float grow_scale, int force_idx) {
    float t_mul = 0.72f + 0.34f * e->stocking_tension;
    float r_mul = 0.35f + 0.65f * e->stocking_run_tendency;
    if (force_idx >= 0 && force_idx < e->stocking_tear_count) {
        float *tp = e->stocking_tear_pos + 4 * force_idx;
        float *tc = e->stocking_tear_cfg + 4 * force_idx;
        float g = um_clampf(grow_scale, 0.0020f, 0.012f);
        tp[3] = um_clampf(tp[3] + g * 0.68f * t_mul, 0.010f, 0.052f);
        tc[0] = um_clampf(tc[0] + g * 1.15f * t_mul, 0.016f, 0.088f);
        tc[2] = um_clampf(tc[2] + g * 4.20f * r_mul, 0.045f, 0.340f);
        e->robin_app.dirty = 1;
        return force_idx;
    }
    for (int i = 0; i < e->stocking_tear_count; i++) {
        float *tp = e->stocking_tear_pos + 4 * i;
        float *tc = e->stocking_tear_cfg + 4 * i;
        float ex = tp[0] - rest[0], ey = tp[1] - rest[1], ez = tp[2] - rest[2];
        if (ex*ex + ey*ey + ez*ez < 0.042f * 0.042f) {
            float g = um_clampf(grow_scale, 0.0020f, 0.010f);
            tp[3] = um_clampf(tp[3] + g * 0.65f * t_mul, 0.010f, 0.052f);
            tc[0] = um_clampf(tc[0] + g * 1.10f * t_mul, 0.016f, 0.088f);
            tc[2] = um_clampf(tc[2] + g * 3.80f * r_mul, 0.045f, 0.340f);
            e->robin_app.dirty = 1;
            return i;
        }
    }
    int idx = e->stocking_tear_count;
    if (idx >= 12) {
        memmove(e->stocking_tear_pos, e->stocking_tear_pos + 4, 11 * 4 * sizeof(float));
        memmove(e->stocking_tear_cfg, e->stocking_tear_cfg + 4, 11 * 4 * sizeof(float));
        memmove(e->stocking_tear_nrm, e->stocking_tear_nrm + 4, 11 * 4 * sizeof(float));
        idx = 11;
    } else {
        e->stocking_tear_count++;
    }
    e->stocking_tear_pos[4 * idx + 0] = rest[0];
    e->stocking_tear_pos[4 * idx + 1] = rest[1];
    e->stocking_tear_pos[4 * idx + 2] = rest[2];
    e->stocking_tear_pos[4 * idx + 3] = um_clampf(0.0115f * t_mul, 0.007f, 0.024f);
    e->stocking_tear_cfg[4 * idx + 0] = um_clampf(0.0205f * t_mul, 0.012f, 0.040f);
    e->stocking_tear_cfg[4 * idx + 1] = ang;
    e->stocking_tear_cfg[4 * idx + 2] = um_clampf(0.082f * r_mul, 0.020f, 0.220f);
    e->stocking_tear_cfg[4 * idx + 3] = (float)(idx + 1) * 1.73f + rest[1] * 13.0f;
    if (rnrm) {
        e->stocking_tear_nrm[4 * idx + 0] = rnrm[0];
        e->stocking_tear_nrm[4 * idx + 1] = rnrm[1];
        e->stocking_tear_nrm[4 * idx + 2] = rnrm[2];
        e->stocking_tear_nrm[4 * idx + 3] = 1.0f;
    } else {
        e->stocking_tear_nrm[4 * idx + 0] = 0.0f;
        e->stocking_tear_nrm[4 * idx + 1] = 0.0f;
        e->stocking_tear_nrm[4 * idx + 2] = 0.0f;
        e->stocking_tear_nrm[4 * idx + 3] = 0.0f;
    }
    e->robin_app.dirty = 1;
    return idx;
}

void anydoll_set_stocking_physics(AnyDollEngine *e, float stiffness, float toughness,
                                  float run_tendency, float tension, float adhesion, int pull_wrinkles) {
    if (!e) return;
    e->stocking_stiffness    = um_clampf(stiffness, 0.0f, 1.0f);
    e->stocking_toughness    = um_clampf(toughness, 0.0f, 1.0f);
    e->stocking_run_tendency = um_clampf(run_tendency, 0.0f, 2.0f);
    e->stocking_tension      = um_clampf(tension, 0.0f, 2.0f);
    e->stocking_adhesion     = um_clampf(adhesion, 0.0f, 1.0f);
    e->stocking_pull_wrinkles = pull_wrinkles ? 1 : 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) e->robin_app.dirty = 1;
}

void anydoll_get_stocking_physics(const AnyDollEngine *e, float out6[6]) {
    if (!e || !out6) return;
    out6[0] = e->stocking_stiffness;
    out6[1] = e->stocking_toughness;
    out6[2] = e->stocking_run_tendency;
    out6[3] = e->stocking_tension;
    out6[4] = e->stocking_adhesion;
    out6[5] = e->stocking_pull_wrinkles ? 1.0f : 0.0f;
}

int anydoll_stocking_grab_begin(AnyDollEngine *e, float norm_x, float norm_y) {
    if (!e || e->mode != ANYDOLL_MODE_ROBIN_PACK || !e->robin_app_ready || !e->robin_gl) return 0;
    if (!e->stocking_on) return 0;

    float ro[3], rd[3], world[3], wnrm[3], rest[3], rnrm[3];
    build_robin_ray(e, norm_x, norm_y, ro, rd);
    if (!draw_gl_pick_stocking_surface(e->robin_gl, ro, rd, world, wnrm, rest, rnrm)) {
        return 0;
    }

    const float *M = e->robin_app.view.cam;
    float d[3] = { world[0] - ro[0], world[1] - ro[1], world[2] - ro[2] };
    float cz = -(d[0]*M[8] + d[1]*M[9] + d[2]*M[10]);
    if (cz < 0.05f) cz = 0.05f;

    e->sp_grabbing = 1;
    e->sp_active   = 1;
    e->sp_tear_idx = -1;
    memcpy(e->sp_anchor_world, world, sizeof(world));
    memcpy(e->sp_anchor_wnrm,  wnrm,  sizeof(wnrm));
    memcpy(e->sp_anchor_rest,  rest,  sizeof(rest));
    memcpy(e->sp_anchor_rnrm,  rnrm,  sizeof(rnrm));
    e->sp_grab_depth = cz;
    e->sp_tent_r     = 0.048f + 0.046f * (1.0f - e->stocking_adhesion);
    memset(e->sp_target_disp, 0, sizeof(e->sp_target_disp));
    e->sp_cooldown   = 0.0f;

    /* Check if finger grabbed the rim of an existing tear */
    for (int i = 0; i < e->stocking_tear_count; i++) {
        const float *tp = e->stocking_tear_pos + 4 * i;
        const float *tc = e->stocking_tear_cfg + 4 * i;
        float dx = tp[0] - rest[0], dy = tp[1] - rest[1], dz = tp[2] - rest[2];
        float rim_r = (tp[3] > tc[0] ? tp[3] : tc[0]) + 0.028f;
        if (dx*dx + dy*dy + dz*dz < rim_r * rim_r) {
            e->sp_tear_idx = i;
            break;
        }
    }
    e->robin_app.dirty = 1;
    return (rest[0] >= 0.0f) ? 1 : 2;
}

int anydoll_stocking_grab_move(AnyDollEngine *e, float norm_x, float norm_y) {
    if (!e || !e->sp_grabbing || e->mode != ANYDOLL_MODE_ROBIN_PACK || !e->robin_app_ready) return 0;
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;
    float finger_w[3];
    unproject_robin_at_depth(&e->robin_app.view, asp, norm_x, norm_y, e->sp_grab_depth, finger_w);

    float raw_d[3] = {
        finger_w[0] - e->sp_anchor_world[0],
        finger_w[1] - e->sp_anchor_world[1],
        finger_w[2] - e->sp_anchor_world[2]
    };
    const float *wn = e->sp_anchor_wnrm;
    float n_comp = raw_d[0]*wn[0] + raw_d[1]*wn[1] + raw_d[2]*wn[2];
    float tan_d[3] = {
        raw_d[0] - wn[0] * n_comp,
        raw_d[1] - wn[1] * n_comp,
        raw_d[2] - wn[2] * n_comp
    };
    float tan_len = sqrtf(tan_d[0]*tan_d[0] + tan_d[1]*tan_d[1] + tan_d[2]*tan_d[2]);
    float adh = e->stocking_adhesion;
    /* Pull tent always lifts outward from skin + follows tangential finger drag */
    float lift = (n_comp > 0.0f ? n_comp : 0.0f) + tan_len * (0.52f - 0.22f * adh);
    float tan_gain = 0.72f - 0.26f * adh;
    float tgt[3] = {
        wn[0] * lift + tan_d[0] * tan_gain,
        wn[1] * lift + tan_d[1] * tan_gain,
        wn[2] * lift + tan_d[2] * tan_gain
    };
    float tlen = sqrtf(tgt[0]*tgt[0] + tgt[1]*tgt[1] + tgt[2]*tgt[2]);
    float tear_th = (0.022f + 0.056f * e->stocking_toughness) / (0.75f + 0.25f * e->stocking_tension);
    float max_pull = tear_th * 1.35f;
    if (tlen > max_pull && tlen > 1e-6f) {
        float sc = max_pull / tlen;
        tgt[0] *= sc; tgt[1] *= sc; tgt[2] *= sc;
        tlen = max_pull;
    }
    memcpy(e->sp_target_disp, tgt, sizeof(tgt));
    e->sp_active = 1;
    e->robin_app.dirty = 1;

    float strain = tlen / (tear_th > 0.008f ? tear_th : 0.008f);
    e->sp_strain = strain;

    if (strain >= 1.0f && e->sp_cooldown <= 0.0f) {
        float ang = (tan_len > 0.002f) ? atan2f(tan_d[0], -tan_d[1]) * 0.40f : 0.12f;
        int ti = spawn_or_widen_stocking_tear(e, e->sp_anchor_rest, e->sp_anchor_rnrm,
                                              ang, 0.0065f, e->sp_tear_idx);
        e->sp_tear_idx = ti;
        /* Crisp elastic snap-back recoil upon nylon rupture */
        float recoil = 10.0f + 10.0f * e->stocking_tension;
        for (int ax = 0; ax < 3; ax++) {
            e->sp_vel[ax] -= e->sp_disp[ax] * recoil;
            e->sp_disp[ax] *= 0.42f;
            e->sp_target_disp[ax] *= 0.45f;
        }
        e->sp_cooldown = 0.16f;
        return 2;
    }
    return 1;
}

void anydoll_stocking_grab_end(AnyDollEngine *e) {
    if (!e) return;
    e->sp_grabbing = 0;
    e->sp_tear_idx = -1;
    memset(e->sp_target_disp, 0, sizeof(e->sp_target_disp));
    if (e->sp_active && e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_app.dirty = 1;
    }
}

static void world_vec_to_arm(const float arm[16], const float vw[3], float out_a[3]) {
    /* arm_world upper-3x3 is orthonormal rotation (with optional uniform scale) */
    for (int c = 0; c < 3; c++) {
        float c0 = arm[4 * c + 0], c1 = arm[4 * c + 1], c2 = arm[4 * c + 2];
        float s2 = c0*c0 + c1*c1 + c2*c2;
        float inv = s2 > 1e-6f ? (1.0f / s2) : 1.0f;
        out_a[c] = (c0 * vw[0] + c1 * vw[1] + c2 * vw[2]) * inv;
    }
}

int anydoll_hold_begin(AnyDollEngine *e, float norm_x, float norm_y) {
    if (!e || e->mode != ANYDOLL_MODE_ROBIN_PACK || !e->robin_app_ready || !e->robin_gl) return 0;
    float ro[3], rd[3], world[3], wnrm[3], arm_pt[3], rest[3], rnrm[3];
    int zone = 0, is_stock = 0;
    build_robin_ray(e, norm_x, norm_y, ro, rd);
    if (!draw_gl_pick_model_surface(e->robin_gl, ro, rd, world, wnrm, arm_pt, rest, rnrm, &zone, &is_stock)) {
        return 0;
    }

    const float *M = e->robin_app.view.cam;
    float d[3] = { world[0] - ro[0], world[1] - ro[1], world[2] - ro[2] };
    float cz = -(d[0]*M[8] + d[1]*M[9] + d[2]*M[10]);
    if (cz < 0.05f) cz = 0.05f;

    e->hold_active      = 1;
    e->hold_zone        = zone;
    e->hold_is_stocking = is_stock;
    e->hold_depth       = cz;
    e->hold_soft_idx    = -1;
    e->hold_bone_idx    = -1;
    memcpy(e->hold_anchor_world, world,  sizeof(world));
    memcpy(e->hold_anchor_wnrm,  wnrm,   sizeof(wnrm));
    memcpy(e->hold_anchor_arm,   arm_pt, sizeof(arm_pt));
    memcpy(e->hold_target_world, world,  sizeof(world));

    /* Find nearest soft-body node in 3D world space */
    float best_sd2 = 0.19f * 0.19f;
    for (int si = 0; si < ROBIN_PHYS_SOFT_COUNT; si++) {
        const RobinSoftNode *sn = &e->robin_app.phys.soft[si];
        if (sn->anchor_bone < 0) continue;
        float p_arm[3], p_w[3];
        const float *D = e->robin_app.fr.deform + 16 * (size_t)sn->anchor_bone;
        rphys_xform_pt(p_arm, D, sn->rest_center);
        rphys_xform_pt(p_w, e->robin_app.fr.arm_world, p_arm);
        float dx = p_w[0] - world[0], dy = p_w[1] - world[1], dz = p_w[2] - world[2];
        float d2 = dx*dx + dy*dy + dz*dz;
        if (d2 < best_sd2) { best_sd2 = d2; e->hold_soft_idx = si; }
    }

    /* Find nearest XPBD chain bone in 3D world space (hair/wings/ribbons/skirt) */
    float best_bd2 = 0.25f * 0.25f;
    for (uint32_t b = 0; b < e->robin_pk.n_bones; b++) {
        if (!e->robin_app.phys.bone_to_node || e->robin_app.phys.bone_to_node[b] < 0) continue;
        const char *bn = body_str(&e->robin_pk, e->robin_pk.bones[b].name);
        if (zone == 3 && !(ci_has(bn, "Skirt") || ci_has(bn, "Ribbon") || ci_has(bn, "Dress") || ci_has(bn, "Cloth"))) continue;
        if (zone == 1 && !(ci_has(bn, "Hair") || ci_has(bn, "Wing") || ci_has(bn, "Bang") || ci_has(bn, "Halo"))) continue;
        float bw[16];
        body_bone_world(&e->robin_pk, &e->robin_app.fr, (int)b, bw);
        float dx = bw[12] - world[0], dy = bw[13] - world[1], dz = bw[14] - world[2];
        float d2 = dx*dx + dy*dy + dz*dz;
        if (d2 < best_bd2) { best_bd2 = d2; e->hold_bone_idx = (int)b; }
    }

    /* If grabbing skirt directly, engage per-vertex skirt hold-pinning */
    if (zone == 3 && !e->robin_skirt_hidden) {
        float z3[3] = { 0.0f, 0.0f, 0.0f };
        live_app_set_skirt_hold(&e->robin_app, 1, arm_pt, z3, 0.155f);
    }

    /* If grabbing worn stocking, engage elastic pull tent (no auto-tear in Hold mode) */
    if (is_stock && e->stocking_on) {
        e->sp_grabbing = 1;
        e->sp_active   = 1;
        e->sp_tear_idx = -1;
        memcpy(e->sp_anchor_world, world, sizeof(world));
        memcpy(e->sp_anchor_wnrm,  wnrm,  sizeof(wnrm));
        memcpy(e->sp_anchor_rest,  rest,  sizeof(rest));
        memcpy(e->sp_anchor_rnrm,  rnrm,  sizeof(rnrm));
        e->sp_grab_depth = cz;
        e->sp_tent_r     = 0.052f + 0.046f * (1.0f - e->stocking_adhesion);
        memset(e->sp_target_disp, 0, sizeof(e->sp_target_disp));
    }

    /* Subtle eye & head glance toward held finger position */
    live_app_set_look(&e->robin_app, (norm_x - 0.5f) * 0.92f, (0.40f - norm_y) * 0.65f);
    e->robin_app.repose = 1;
    e->robin_app.dirty = 1;
    return zone > 0 ? zone : 1;
}

int anydoll_hold_move(AnyDollEngine *e, float norm_x, float norm_y) {
    if (!e || !e->hold_active || e->mode != ANYDOLL_MODE_ROBIN_PACK || !e->robin_app_ready) return 0;
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;
    float finger_w[3];
    unproject_robin_at_depth(&e->robin_app.view, asp, norm_x, norm_y, e->hold_depth, finger_w);
    memcpy(e->hold_target_world, finger_w, sizeof(finger_w));

    float raw_d[3] = {
        finger_w[0] - e->hold_anchor_world[0],
        finger_w[1] - e->hold_anchor_world[1],
        finger_w[2] - e->hold_anchor_world[2]
    };

    /* 1. Elastic stocking tent pull (capped safely below tear threshold in Hold mode) */
    if (e->hold_is_stocking && e->sp_grabbing) {
        const float *wn = e->sp_anchor_wnrm;
        float n_comp = raw_d[0]*wn[0] + raw_d[1]*wn[1] + raw_d[2]*wn[2];
        float tan_d[3] = {
            raw_d[0] - wn[0] * n_comp,
            raw_d[1] - wn[1] * n_comp,
            raw_d[2] - wn[2] * n_comp
        };
        float tan_len = sqrtf(tan_d[0]*tan_d[0] + tan_d[1]*tan_d[1] + tan_d[2]*tan_d[2]);
        float adh = e->stocking_adhesion;
        float lift = (n_comp > 0.0f ? n_comp : 0.0f) + tan_len * (0.48f - 0.20f * adh);
        float tan_gain = 0.68f - 0.24f * adh;
        float tgt[3] = {
            wn[0] * lift + tan_d[0] * tan_gain,
            wn[1] * lift + tan_d[1] * tan_gain,
            wn[2] * lift + tan_d[2] * tan_gain
        };
        float tlen = sqrtf(tgt[0]*tgt[0] + tgt[1]*tgt[1] + tgt[2]*tgt[2]);
        float tear_th = (0.022f + 0.056f * e->stocking_toughness) / (0.75f + 0.25f * e->stocking_tension);
        float max_safe = tear_th * 0.85f;
        if (tlen > max_safe && tlen > 1e-6f) {
            float sc = max_safe / tlen;
            tgt[0] *= sc; tgt[1] *= sc; tgt[2] *= sc;
            tlen = max_safe;
        }
        memcpy(e->sp_target_disp, tgt, sizeof(tgt));
        e->sp_strain = tlen / (tear_th > 0.008f ? tear_th : 0.008f);
        e->sp_active = 1;
    }

    /* 2. Skirt per-vertex hold-pinning (converted to armature space, clamped to physical cloth stretch) */
    if (e->hold_zone == 3 && !e->robin_skirt_hidden) {
        float pull_w[3] = { raw_d[0], raw_d[1], raw_d[2] };
        float plen = sqrtf(pull_w[0]*pull_w[0] + pull_w[1]*pull_w[1] + pull_w[2]*pull_w[2]);
        if (plen > 0.14f && plen > 1e-6f) {
            float sc = 0.14f / plen;
            pull_w[0] *= sc; pull_w[1] *= sc; pull_w[2] *= sc;
        }
        float pull_arm[3];
        world_vec_to_arm(e->robin_app.fr.arm_world, pull_w, pull_arm);
        live_app_set_skirt_hold(&e->robin_app, 1, e->hold_anchor_arm, pull_arm, 0.155f);
    }

    /* Smooth gaze tracking while dragging */
    live_app_set_look(&e->robin_app, (norm_x - 0.5f) * 0.92f, (0.40f - norm_y) * 0.65f);
    e->robin_app.repose = 1;
    e->robin_app.dirty = 1;
    return e->hold_zone > 0 ? e->hold_zone : 1;
}

void anydoll_hold_end(AnyDollEngine *e) {
    if (!e) return;
    if (e->hold_zone == 3 && e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_set_skirt_hold(&e->robin_app, 0, NULL, NULL, 0.0f);
    }
    if (e->hold_is_stocking) {
        anydoll_stocking_grab_end(e);
    }
    e->hold_active      = 0;
    e->hold_zone        = 0;
    e->hold_is_stocking = 0;
    e->hold_soft_idx    = -1;
    e->hold_bone_idx    = -1;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_app.repose = 1;
        e->robin_app.dirty = 1;
    }
}

int anydoll_tear_stocking(AnyDollEngine *e, float norm_x, float norm_y, float dx_px, float dy_px) {
    if (!e || e->mode != ANYDOLL_MODE_ROBIN_PACK || !e->robin_app_ready || !e->robin_gl) return 0;
    if (!e->stocking_on) return 0;

    float ro[3], rd[3], world[3], wnrm[3], rest[3], rnrm[3];
    build_robin_ray(e, norm_x, norm_y, ro, rd);
    if (!draw_gl_pick_stocking_surface(e->robin_gl, ro, rd, world, wnrm, rest, rnrm)) {
        return 0;
    }
    float dmag = sqrtf(dx_px * dx_px + dy_px * dy_px);
    float ang = (dmag > 1.0f) ? atan2f(dx_px, -dy_px) * 0.45f : 0.12f;
    float grow = um_clampf(dmag * 0.00055f, 0.0020f, 0.009f);
    spawn_or_widen_stocking_tear(e, rest, rnrm, ang, grow, -1);
    return (rest[0] >= 0.0f) ? 1 : 2;
}

void anydoll_set_stocking_liquid(AnyDollEngine *e,
                                 float flow, float spread, float viscosity,
                                 float surface_tension, float absorption, float evaporation,
                                 float r, float g, float b, float opacity) {
    if (!e) return;
    stocking_lab_set_liquid(&e->stocking_lab, flow, spread, viscosity,
                            surface_tension, absorption, evaporation, r, g, b, opacity);
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) e->robin_app.dirty = 1;
}

void anydoll_get_stocking_liquid(const AnyDollEngine *e, float out10[10]) {
    if (!out10) return;
    if (!e) { memset(out10, 0, 10 * sizeof(float)); return; }
    out10[0] = e->stocking_lab.params.flow;
    out10[1] = e->stocking_lab.params.spread;
    out10[2] = e->stocking_lab.params.viscosity;
    out10[3] = e->stocking_lab.params.surface_tension;
    out10[4] = e->stocking_lab.params.absorption;
    out10[5] = e->stocking_lab.params.evaporation;
    out10[6] = e->stocking_lab.params.color[0];
    out10[7] = e->stocking_lab.params.color[1];
    out10[8] = e->stocking_lab.params.color[2];
    out10[9] = e->stocking_lab.params.opacity;
}

static int pick_universal_surface(const AnyDollEngine *e, float norm_x, float norm_y,
                                  float out_world[3], float out_wnrm[3],
                                  float out_rest[3], float out_rnrm[3]) {
    if (!e || e->mode != ANYDOLL_MODE_UNIVERSAL || !e->uni_anim.skinned_pos || !e->uni_model.indices) return 0;
    uni_anim_ensure_cpu_skin(&e->uni_model, (UniAnimState *)&e->uni_anim);
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;
    float eye[3], view[16], vp[16];
    uni_cam_compute_vp(&e->uni_cam, asp, eye, view, vp);
    float far_w[3];
    unproject_uni_at_depth(eye, view, e->uni_cam.fov_deg, asp, norm_x, norm_y, 1.0f, far_w);
    float rd[3] = { far_w[0] - eye[0], far_w[1] - eye[1], far_w[2] - eye[2] };
    float rdl = sqrtf(rd[0] * rd[0] + rd[1] * rd[1] + rd[2] * rd[2]);
    if (rdl < 1e-6f) return 0;
    rd[0] /= rdl; rd[1] /= rdl; rd[2] /= rdl;

    const UniModel *m = &e->uni_model;
    const float *sp = e->uni_anim.skinned_pos;
    const float *rp = m->rest_pos;
    float best_t = 1e9f;
    int hit = 0;
    for (uint32_t pi = 0; pi < m->n_prims; pi++) {
        const UniPrim *pr = &m->prims[pi];
        if (pr->index_count < 3) continue;
        if (e->uni_gl && !uni_gl_mat_visible(e->uni_gl, (int)pr->material)) continue;
        for (uint32_t k = 0; k + 2 < pr->index_count; k += 3) {
            uint32_t i0 = m->indices[pr->index_start + k];
            uint32_t i1 = m->indices[pr->index_start + k + 1];
            uint32_t i2 = m->indices[pr->index_start + k + 2];
            if (i0 >= m->n_verts || i1 >= m->n_verts || i2 >= m->n_verts) continue;
            const float *v0 = sp + 3 * (size_t)i0;
            const float *v1 = sp + 3 * (size_t)i1;
            const float *v2 = sp + 3 * (size_t)i2;
            float e1[3] = { v1[0] - v0[0], v1[1] - v0[1], v1[2] - v0[2] };
            float e2[3] = { v2[0] - v0[0], v2[1] - v0[1], v2[2] - v0[2] };
            float h[3] = { rd[1] * e2[2] - rd[2] * e2[1], rd[2] * e2[0] - rd[0] * e2[2], rd[0] * e2[1] - rd[1] * e2[0] };
            float a = e1[0] * h[0] + e1[1] * h[1] + e1[2] * h[2];
            if (fabsf(a) < 1e-7f) continue;
            float f = 1.0f / a;
            float s[3] = { eye[0] - v0[0], eye[1] - v0[1], eye[2] - v0[2] };
            float u = f * (s[0] * h[0] + s[1] * h[1] + s[2] * h[2]);
            if (u < 0.0f || u > 1.0f) continue;
            float q[3] = { s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0] };
            float v = f * (rd[0] * q[0] + rd[1] * q[1] + rd[2] * q[2]);
            if (v < 0.0f || u + v > 1.0f) continue;
            float t = f * (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]);
            if (t > 0.02f && t < best_t) {
                best_t = t;
                hit = 1;
                float w0 = 1.0f - u - v;
                out_world[0] = eye[0] + rd[0] * t;
                out_world[1] = eye[1] + rd[1] * t;
                out_world[2] = eye[2] + rd[2] * t;
                float fn[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
                float fnl = sqrtf(fn[0] * fn[0] + fn[1] * fn[1] + fn[2] * fn[2]);
                if (fnl > 1e-6f) { fn[0] /= fnl; fn[1] /= fnl; fn[2] /= fnl; }
                else { fn[0] = -rd[0]; fn[1] = -rd[1]; fn[2] = -rd[2]; }
                if (fn[0] * rd[0] + fn[1] * rd[1] + fn[2] * rd[2] > 0.0f) { fn[0] = -fn[0]; fn[1] = -fn[1]; fn[2] = -fn[2]; }
                out_wnrm[0] = fn[0]; out_wnrm[1] = fn[1]; out_wnrm[2] = fn[2];
                const float *r0 = rp + 3 * (size_t)i0;
                const float *r1 = rp + 3 * (size_t)i1;
                const float *r2 = rp + 3 * (size_t)i2;
                out_rest[0] = w0 * r0[0] + u * r1[0] + v * r2[0];
                out_rest[1] = w0 * r0[1] + u * r1[1] + v * r2[1];
                out_rest[2] = w0 * r0[2] + u * r1[2] + v * r2[2];
                if (out_rnrm) {
                    if (m->rest_nrm) {
                        const float *n0 = m->rest_nrm + 3 * (size_t)i0;
                        const float *n1 = m->rest_nrm + 3 * (size_t)i1;
                        const float *n2 = m->rest_nrm + 3 * (size_t)i2;
                        float rx = w0 * n0[0] + u * n1[0] + v * n2[0];
                        float ry = w0 * n0[1] + u * n1[1] + v * n2[1];
                        float rz = w0 * n0[2] + u * n1[2] + v * n2[2];
                        float rl = sqrtf(rx * rx + ry * ry + rz * rz);
                        if (rl > 1e-6f) { out_rnrm[0] = rx / rl; out_rnrm[1] = ry / rl; out_rnrm[2] = rz / rl; }
                        else { out_rnrm[0] = fn[0]; out_rnrm[1] = fn[1]; out_rnrm[2] = fn[2]; }
                    } else {
                        float re1[3] = { r1[0] - r0[0], r1[1] - r0[1], r1[2] - r0[2] };
                        float re2[3] = { r2[0] - r0[0], r2[1] - r0[1], r2[2] - r0[2] };
                        float rfn[3] = { re1[1]*re2[2] - re1[2]*re2[1], re1[2]*re2[0] - re1[0]*re2[2], re1[0]*re2[1] - re1[1]*re2[0] };
                        float rfl = sqrtf(rfn[0]*rfn[0] + rfn[1]*rfn[1] + rfn[2]*rfn[2]);
                        if (rfl > 1e-6f) { out_rnrm[0] = rfn[0]/rfl; out_rnrm[1] = rfn[1]/rfl; out_rnrm[2] = rfn[2]/rfl; }
                        else { out_rnrm[0] = fn[0]; out_rnrm[1] = fn[1]; out_rnrm[2] = fn[2]; }
                    }
                }
            }
        }
    }
    return hit;
}

int anydoll_stocking_splash_at(AnyDollEngine *e, float norm_x, float norm_y) {
    if (!e) return 0;
    sync_fluid_scene_state(e);
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        float ro[3], rd[3], world[3], wnrm[3], arm[3], rest[3], rnrm[3];
        build_robin_ray(e, norm_x, norm_y, ro, rd);
        int picked = 0, hit_stock = 0, hit_zone = 0;
        if (e->robin_gl) {
            if (e->stocking_on && draw_gl_pick_stocking_surface(e->robin_gl, ro, rd, world, wnrm, rest, rnrm)) {
                picked = 1;
                hit_stock = 1;
            } else {
                int is_st = 0;
                if (draw_gl_pick_model_surface(e->robin_gl, ro, rd, world, wnrm, arm, rest, rnrm, &hit_zone, &is_st)) {
                    picked = 1;
                    hit_stock = is_st;
                }
            }
        } else {
            /* Headless fallback for unit tests */
            rest[0] = (norm_x >= 0.5f ? 0.088f : -0.088f);
            rest[1] = um_clampf(1.45f * (1.0f - norm_y), 0.12f, 1.48f);
            rest[2] = 0.068f;
            memcpy(world, rest, 12);
            wnrm[0] = 0.0f; wnrm[1] = 0.1f; wnrm[2] = 1.0f;
            rnrm[0] = 0.0f; rnrm[1] = 0.1f; rnrm[2] = 1.0f;
            picked = 1;
        }
        if (!picked) return 0;
        const float *A = e->robin_app.fr.arm_world;
        float dxw = world[0] - A[12], dyw = world[1] - A[13], dzw = world[2] - A[14];
        float arm_p[3] = {
            A[0]*dxw + A[1]*dyw + A[2]*dzw,
            A[4]*dxw + A[5]*dyw + A[6]*dzw,
            A[8]*dxw + A[9]*dyw + A[10]*dzw
        };
        float arm_n[3] = {
            A[0]*wnrm[0] + A[1]*wnrm[1] + A[2]*wnrm[2],
            A[4]*wnrm[0] + A[5]*wnrm[1] + A[6]*wnrm[2],
            A[8]*wnrm[0] + A[9]*wnrm[1] + A[10]*wnrm[2]
        };
        if (!e->robin_gl) { memcpy(arm_p, rest, 12); arm_n[0] = 0.0f; arm_n[1] = 0.1f; arm_n[2] = 1.0f; }
        /* Classify exact surface layer in pose-invariant REST space:
         * 0 = stocking/bare leg, 1 = outer dress/skirt/torso, 2 = head/face/mouth */
        int layer = 1;
        if (hit_zone == 1 || rest[1] >= 1.31f) {
            layer = 2;
        } else if (hit_stock) {
            layer = 0;
        } else if (rest[1] < 0.96f) {
            float y_hem = (e->stocking_lab.has_profile && e->stocking_lab.y_skirt_hem > 0.40f)
                          ? e->stocking_lab.y_skirt_hem : 0.62f;
            if (!e->stocking_lab.skirt_on || rest[1] < y_hem - 0.02f) layer = 0;
            else layer = 1; /* Outer flared skirt panel */
        }
        /* v3.9.103: ALL surface layers store & evaluate strictly in REST space (rest, rnrm),
         * while airborne splash-crown bursts launch from posed space (arm_p, arm_n). */
        const float *surf_p = rest;
        if (stocking_lab_splash_surface_ex(&e->stocking_lab, rest, rnrm, arm_p, arm_n, layer, 1.0f) > 0.0f) {
            /* Subtle soft-body micro-tremor impulse where liquid impacts Robin (Z-up world) */
            float imp[3] = { -wnrm[0] * 0.24f, -wnrm[1] * 0.24f, -wnrm[2] * 0.24f - 0.14f };
            int sidx;
            if (rest[1] > 1.05f) sidx = (rest[0] >= 0.0f) ? RPHYS_BREAST_L : RPHYS_BREAST_R;
            else if (rest[1] > 0.78f && rest[2] < 0.0f) sidx = (rest[0] >= 0.0f) ? RPHYS_GLUTE_L : RPHYS_GLUTE_R;
            else if (rest[1] > 0.82f) sidx = RPHYS_ABDOMEN;
            else if (rest[1] > 0.44f) sidx = (rest[0] >= 0.0f) ? RPHYS_THIGH_L : RPHYS_THIGH_R;
            else sidx = (rest[0] >= 0.0f) ? RPHYS_CALF_L : RPHYS_CALF_R;
            robin_phys_impulse_soft_world(&e->robin_app.phys, &e->robin_app.fr, sidx, imp);
            live_app_set_look(&e->robin_app, (norm_x - 0.5f) * 0.85f, (0.42f - norm_y) * 0.60f);
            e->robin_app.dirty = 1;
            return (surf_p[0] >= 0.0f) ? 1 : 2;
        }
        return 0;
    }

    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        float world[3], wnrm[3], rest[3], rnrm[3];
        if (!pick_universal_surface(e, norm_x, norm_y, world, wnrm, rest, rnrm)) return 0;
        if (stocking_lab_splash_world_ex(&e->stocking_lab, rest, rnrm, world, wnrm, 1.0f) > 0.0f) {
            uni_anim_set_look(&e->uni_anim,
                              um_clampf((norm_x - 0.5f) * 0.90f, -0.55f, 0.55f),
                              um_clampf((0.40f - norm_y) * 0.65f, -0.35f, 0.35f));
            return (rest[0] >= 0.0f) ? 1 : 2;
        }
        return 0;
    }
    return 0;
}

void anydoll_stocking_splash_demo(AnyDollEngine *e) {
    if (!e) return;
    sync_fluid_scene_state(e);
    stocking_lab_splash_demo(&e->stocking_lab);
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) e->robin_app.dirty = 1;
}

void anydoll_stocking_dry_all(AnyDollEngine *e) {
    if (!e) return;
    stocking_lab_dry(&e->stocking_lab);
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) e->robin_app.dirty = 1;
}

float anydoll_stocking_wet_ml(const AnyDollEngine *e) {
    return e ? e->stocking_lab.retained_ml : 0.0f;
}

void anydoll_set_stocking_liquid_modes(AnyDollEngine *e, int rain_enabled, int slow_mo) {
    if (!e) return;
    stocking_lab_set_sim_modes(&e->stocking_lab, rain_enabled, slow_mo);
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) e->robin_app.dirty = 1;
}

int anydoll_stocking_active_drops(const AnyDollEngine *e) {
    return e ? (e->stocking_lab.n_active_drops + e->stocking_lab.n_active_drops3d + e->stocking_lab.n_active_air) : 0;
}

void anydoll_swipe_impulse(AnyDollEngine *e, float dx_px, float dy_px) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        const float *M = e->robin_app.view.cam;
        float sc = 0.011f;
        float sx = um_clampf(dx_px * sc, -1.35f, 1.35f);
        float sy = um_clampf(-dy_px * sc, -1.35f, 1.35f);
        float vel_w[3] = {
            M[0] * sx + M[4] * sy,
            M[1] * sx + M[5] * sy,
            M[2] * sx + M[6] * sy
        };
        live_app_phys_swipe(&e->robin_app, vel_w);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        float scale = 0.032f;
        uni_anim_add_spring_impulse(&e->uni_anim,
                                    um_clampf(dx_px * scale, -3.5f, 3.5f),
                                    um_clampf(-dy_px * scale * 0.55f, -2.0f, 2.0f),
                                    um_clampf(fabsf(dx_px) * 0.008f, 0.0f, 1.5f));
    }
}

/* -------------------------------------------------------------------------- */
/* Moods, Gestures, Clips, Faces & Pose Studio                                */
/* -------------------------------------------------------------------------- */

void anydoll_trigger_mood(AnyDollEngine *e, int m) {
    if (!e || m < 0 || m > 6) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_mood(&e->robin_app, m);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_trigger_mood(&e->uni_anim, (UniMood)m, 3.2);
    }
}

void anydoll_trigger_gesture(AnyDollEngine *e, int g) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->n_robin_actions > 0) {
        anydoll_set_action_preset(e, ((g % e->n_robin_actions) + e->n_robin_actions) % e->n_robin_actions, 0);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->has_motion_lib) {
        int nc = uni_motion_lib_count(&e->motion_lib);
        if (nc > 0) uni_anim_set_action_preset(&e->uni_anim, ((g % nc) + nc) % nc, 0);
    }
}

void anydoll_tap_react(AnyDollEngine *e) {
    if (!e) return;
    static const int TAP_MOODS[4] = {UNI_MOOD_CHEERFUL, UNI_MOOD_WARM, UNI_MOOD_SURPRISED, UNI_MOOD_CONCERNED};
    int m = TAP_MOODS[e->tap_counter++ % 4];
    anydoll_trigger_mood(e, m);
}

void anydoll_set_action_preset(AnyDollEngine *e, int preset_idx, int hold_loop) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.m) {
        if (preset_idx < 0 || e->n_robin_actions <= 0) {
            live_app_play_raw_clip(&e->robin_app, -1, 0);
            motion_idle(e->robin_app.m);
        } else {
            const RobinActionItem *it = &e->robin_actions[preset_idx % e->n_robin_actions];
            if (it->is_raw_clip) {
                live_app_play_raw_clip(&e->robin_app, it->index, hold_loop);
            } else {
                live_app_play_raw_clip(&e->robin_app, -1, 0);
                live_app_select_gesture(&e->robin_app, it->index);
                live_app_gesture_play(&e->robin_app, hold_loop ? 1 : 0);
            }
        }
        e->robin_app.dirty = 1;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        if (preset_idx >= 0) {
            e->uni_anim.vmd_playing = 0;
            uni_anim_set_action_preset(&e->uni_anim, preset_idx, hold_loop);
        }
    }
}

int anydoll_clip_count(const AnyDollEngine *e) {
    if (!e) return 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) return e->n_robin_actions;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->has_motion_lib) return uni_motion_lib_count(&e->motion_lib);
    return 0;
}

const char *anydoll_clip_name(const AnyDollEngine *e, int idx) {
    if (!e || idx < 0) return "";
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && idx < e->n_robin_actions)
        return e->robin_actions[idx].label;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->has_motion_lib)
        return uni_motion_lib_label(&e->motion_lib, idx);
    return "";
}

int anydoll_face_count(const AnyDollEngine *e) {
    if (!e) return 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) return e->robin_app.n_face;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) return 7;
    return 0;
}

const char *anydoll_face_name(const AnyDollEngine *e, int idx) {
    if (!e || idx < 0) return "";
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        if (idx >= e->robin_app.n_face) return "";
        const char *raw = body_str(&e->robin_pk, e->robin_pk.clips[e->robin_app.face[idx]].name);
        const char *tag = strstr(raw, "_Facial_");
        return tag ? (tag + 8) : raw;
    }
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && idx < 7) return UNI_FACE_NAMES[idx];
    return "";
}

void anydoll_play_face(AnyDollEngine *e, int idx) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.m) {
        if (idx < 0 || idx >= e->robin_app.n_face) {
            e->robin_app.face_cur = e->robin_app.n_face;
            motion_face(e->robin_app.m, NULL, -1, -1);
        } else {
            e->robin_app.face_cur = idx;
            const char *raw = body_str(&e->robin_pk, e->robin_pk.clips[e->robin_app.face[idx]].name);
            motion_face(e->robin_app.m, raw, -1, -1);
        }
        e->robin_app.dirty = 1;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        if (idx < 0) uni_anim_trigger_mood(&e->uni_anim, UNI_MOOD_CALM, 0.1);
        else uni_anim_trigger_mood(&e->uni_anim, (UniMood)(idx % 7), 8.0);
    }
}

void anydoll_set_paused(AnyDollEngine *e, int paused) {
    if (!e) return;
    e->paused = paused ? 1 : 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_app.paused = e->paused;
        e->robin_app.dirty = 1;
    }
}

/* -------------------------------------------------------------------------- */
/* Standard 3D Material / Sub-Mesh Layer Visibility Inspector                 */
/* -------------------------------------------------------------------------- */

int anydoll_part_count(const AnyDollEngine *e) {
    if (!e) return 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) return (int)e->robin_pk.n_materials + 5;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL)  return (int)e->uni_model.n_materials;
    return 0;
}

const char *anydoll_part_name(const AnyDollEngine *e, int idx) {
    if (!e || idx < 0) return "";
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        if ((uint32_t)idx < e->robin_pk.n_materials)
            return body_str(&e->robin_pk, e->robin_pk.materials[idx].name);
        if ((uint32_t)idx == e->robin_pk.n_materials)
            return "鞋子 (关闭可脱鞋露双足)";
        if ((uint32_t)idx == e->robin_pk.n_materials + 1)
            return "服装 (关闭可脱衣露全身素体)";
        if ((uint32_t)idx == e->robin_pk.n_materials + 2)
            return "外套 (关闭可脱外套露上身素体)";
        if ((uint32_t)idx == e->robin_pk.n_materials + 3)
            return "裙子 (关闭可脱裙露腰腹与大腿)";
        if ((uint32_t)idx == e->robin_pk.n_materials + 4)
            return "内搭打底 (关闭仅内部裸体)";
    }
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && (uint32_t)idx < e->uni_model.n_materials)
        return e->uni_model.materials[idx].name;
    return "";
}

int anydoll_part_visible(const AnyDollEngine *e, int idx) {
    if (!e || idx < 0) return 1;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        if ((uint32_t)idx == e->robin_pk.n_materials)
            return e->robin_gl ? draw_gl_shoes_visible(e->robin_gl) : (e->robin_shoes_hidden || e->robin_clothes_hidden ? 0 : 1);
        if ((uint32_t)idx == e->robin_pk.n_materials + 1)
            return e->robin_gl ? draw_gl_clothes_visible(e->robin_gl) : (e->robin_clothes_hidden ? 0 : 1);
        if ((uint32_t)idx == e->robin_pk.n_materials + 2)
            return e->robin_gl ? draw_gl_outer_visible(e->robin_gl) : (e->robin_outer_hidden ? 0 : 1);
        if ((uint32_t)idx == e->robin_pk.n_materials + 3)
            return e->robin_gl ? draw_gl_skirt_visible(e->robin_gl) : (e->robin_skirt_hidden ? 0 : 1);
        if ((uint32_t)idx == e->robin_pk.n_materials + 4)
            return e->robin_gl ? (draw_gl_inner_bare(e->robin_gl) ? 0 : 1) : (e->robin_inner_bare ? 0 : 1);
        if (e->robin_gl) return draw_gl_mat_visible(e->robin_gl, idx);
        return 1;
    }
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_gl) return uni_gl_mat_visible(e->uni_gl, idx);
    return 1;
}

void anydoll_set_part_visible(AnyDollEngine *e, int idx, int visible) {
    if (!e || idx < 0) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        if ((uint32_t)idx == e->robin_pk.n_materials) {
            e->robin_shoes_hidden = visible ? 0 : 1;
            if (e->robin_gl) draw_gl_set_shoes_visible(e->robin_gl, visible);
            e->robin_app.dirty = 1;
            return;
        }
        if ((uint32_t)idx == e->robin_pk.n_materials + 1) {
            e->robin_clothes_hidden = visible ? 0 : 1;
            e->robin_outer_hidden = visible ? 0 : 1;
            e->robin_skirt_hidden = visible ? 0 : 1;
            if (!visible) e->robin_shoes_hidden = 1;
            else e->robin_inner_bare = 0;
            if (e->robin_gl) {
                draw_gl_set_outfit(e->robin_gl, e->robin_shoes_hidden, e->robin_outer_hidden, e->robin_skirt_hidden);
                draw_gl_set_inner_bare(e->robin_gl, e->robin_inner_bare);
            }
            e->robin_app.dirty = 1;
            return;
        }
        if ((uint32_t)idx == e->robin_pk.n_materials + 2) {
            e->robin_outer_hidden = visible ? 0 : 1;
            e->robin_clothes_hidden = (e->robin_outer_hidden && e->robin_skirt_hidden) ? 1 : 0;
            if (e->robin_clothes_hidden) e->robin_shoes_hidden = 1;
            if (e->robin_gl) draw_gl_set_outfit(e->robin_gl, e->robin_shoes_hidden, e->robin_outer_hidden, e->robin_skirt_hidden);
            e->robin_app.dirty = 1;
            return;
        }
        if ((uint32_t)idx == e->robin_pk.n_materials + 3) {
            e->robin_skirt_hidden = visible ? 0 : 1;
            e->robin_clothes_hidden = (e->robin_outer_hidden && e->robin_skirt_hidden) ? 1 : 0;
            if (e->robin_clothes_hidden) e->robin_shoes_hidden = 1;
            if (e->robin_gl) draw_gl_set_outfit(e->robin_gl, e->robin_shoes_hidden, e->robin_outer_hidden, e->robin_skirt_hidden);
            e->robin_app.dirty = 1;
            return;
        }
        if ((uint32_t)idx == e->robin_pk.n_materials + 4) {
            e->robin_inner_bare = visible ? 0 : 1;
            if (e->robin_inner_bare) {
                e->robin_shoes_hidden = 1;
                e->robin_outer_hidden = 0;
                e->robin_skirt_hidden = 0;
                e->robin_clothes_hidden = 0;
            }
            if (e->robin_gl) {
                draw_gl_set_outfit(e->robin_gl, e->robin_shoes_hidden, e->robin_outer_hidden, e->robin_skirt_hidden);
                draw_gl_set_inner_bare(e->robin_gl, e->robin_inner_bare);
            }
            e->robin_app.dirty = 1;
            return;
        }
        if (e->robin_gl) {
            draw_gl_set_mat_visible(e->robin_gl, idx, visible);
            e->robin_app.dirty = 1;
        }
    }
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_gl) uni_gl_set_mat_visible(e->uni_gl, idx, visible);
}

void anydoll_reset_parts(AnyDollEngine *e) {
    if (!e) return;
    int n = anydoll_part_count(e);
    for (int i = 0; i < n; i++) anydoll_set_part_visible(e, i, 1);
    e->outer_peel = 0.0f;
    e->skirt_peel = 0.0f;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_app.dirty = 1;
    }
}

/* -------------------------------------------------------------------------- */
/* Pose Studio Sliders, Quality & Diagnostics                                 */
/* -------------------------------------------------------------------------- */

void anydoll_set_manual_bone(AnyDollEngine *e, int human_slot, float yaw_rad, float pitch_rad, float roll_rad) {
    if (!e || e->mode != ANYDOLL_MODE_UNIVERSAL) return;
    uni_anim_set_manual_bone(&e->uni_anim, human_slot, yaw_rad, pitch_rad, roll_rad);
}

static int find_robin_shape(const BodyPack *pk, const char *name) {
    if (!pk || !name) return -1;
    for (uint32_t s = 0; s < pk->n_shapes; s++) {
        if (strcmp(body_str(pk, pk->shapes[s].name), name) == 0) return (int)s;
    }
    return -1;
}

static void add_robin_shape(const BodyPack *pk, float *buf, const char *name, float w) {
    if (w <= 1e-4f) return;
    int idx = find_robin_shape(pk, name);
    if (idx >= 0 && w > buf[idx]) buf[idx] = w;
}

static void sync_robin_manual_expr(AnyDollEngine *e) {
    if (!e || e->mode != ANYDOLL_MODE_ROBIN_PACK || !e->robin_app_ready) return;
    const BodyPack *pk = e->robin_app.pk;
    if (!pk || pk->n_shapes == 0) return;
    float *tmp = calloc(pk->n_shapes, sizeof(float));
    if (!tmp) return;

    const float *ex = e->robin_expr;
    /* Legacy 0..12 macros & vowels */
    add_robin_shape(pk, tmp, "Fac_Eye_Close",     ex[UNI_E_BLINK]);
    add_robin_shape(pk, tmp, "Fac_Eye_L_Wink",    ex[UNI_E_BLINK_L]);
    add_robin_shape(pk, tmp, "Fac_Eye_R_Wink",    ex[UNI_E_BLINK_R]);
    if (ex[UNI_E_HAPPY] > 1e-4f) {
        float w = ex[UNI_E_HAPPY];
        add_robin_shape(pk, tmp, "Fac_Eye_LowlidUp", w * 0.85f);
        add_robin_shape(pk, tmp, "Fac_Mth_L_Up",     w * 0.90f);
        add_robin_shape(pk, tmp, "Fac_Mth_R_Up",     w * 0.90f);
        add_robin_shape(pk, tmp, "Fac_Mth_Laugh1",   w * 0.45f);
        add_robin_shape(pk, tmp, "Fac_Ebr_L_Relax",  w * 0.65f);
        add_robin_shape(pk, tmp, "Fac_Ebr_R_Relax",  w * 0.65f);
    }
    if (ex[UNI_E_ANGRY] > 1e-4f) {
        float w = ex[UNI_E_ANGRY];
        add_robin_shape(pk, tmp, "Fac_Ebr_L_Angry",  w);
        add_robin_shape(pk, tmp, "Fac_Ebr_R_Angry",  w);
        add_robin_shape(pk, tmp, "Fac_Eye_Angry",    w * 0.85f);
        add_robin_shape(pk, tmp, "Fac_Mth_L_Down",   w * 0.65f);
        add_robin_shape(pk, tmp, "Fac_Mth_R_Down",   w * 0.65f);
    }
    if (ex[UNI_E_SAD] > 1e-4f) {
        float w = ex[UNI_E_SAD];
        add_robin_shape(pk, tmp, "Fac_Ebr_L_Sad",    w);
        add_robin_shape(pk, tmp, "Fac_Ebr_R_Sad",    w);
        add_robin_shape(pk, tmp, "Fac_Eye_Sad",      w * 0.85f);
        add_robin_shape(pk, tmp, "Fac_Mth_L_Down",   w * 0.75f);
        add_robin_shape(pk, tmp, "Fac_Mth_R_Down",   w * 0.75f);
    }
    if (ex[UNI_E_RELAXED] > 1e-4f) {
        float w = ex[UNI_E_RELAXED];
        add_robin_shape(pk, tmp, "Fac_Ebr_L_Relax",  w * 0.85f);
        add_robin_shape(pk, tmp, "Fac_Ebr_R_Relax",  w * 0.85f);
        add_robin_shape(pk, tmp, "Fac_Eye_HalfClose",w * 0.35f);
        add_robin_shape(pk, tmp, "Fac_Mth_L_Up",     w * 0.55f);
        add_robin_shape(pk, tmp, "Fac_Mth_R_Up",     w * 0.55f);
    }
    if (ex[UNI_E_SURPRISED] > 1e-4f) {
        float w = ex[UNI_E_SURPRISED];
        add_robin_shape(pk, tmp, "Fac_Ebr_L_Up",     w * 0.90f);
        add_robin_shape(pk, tmp, "Fac_Ebr_R_Up",     w * 0.90f);
        add_robin_shape(pk, tmp, "Fac_Eye_L_Open",   w * 0.75f);
        add_robin_shape(pk, tmp, "Fac_Eye_R_Open",   w * 0.75f);
        add_robin_shape(pk, tmp, "Fac_Mth_UuOo",     w * 0.55f);
    }
    add_robin_shape(pk, tmp, "Fac_Mth_AaTalk",    ex[UNI_E_AA]);
    add_robin_shape(pk, tmp, "Fac_Mth_Ii",        ex[UNI_E_IH]);
    add_robin_shape(pk, tmp, "Fac_Mth_Uu",        ex[UNI_E_OU]);
    add_robin_shape(pk, tmp, "Fac_Mth_Ee",        ex[UNI_E_EE]);
    add_robin_shape(pk, tmp, "Fac_Mth_UuOo",      ex[UNI_E_OH]);

    /* Granular Eyebrow Controls (Left/Right Independent) */
    add_robin_shape(pk, tmp, "Fac_Ebr_L_Up",      ex[UNI_E_BROW_L_UP]);
    add_robin_shape(pk, tmp, "Fac_Ebr_R_Up",      ex[UNI_E_BROW_R_UP]);
    add_robin_shape(pk, tmp, "Fac_Ebr_L_Down",    ex[UNI_E_BROW_L_DOWN]);
    add_robin_shape(pk, tmp, "Fac_Ebr_R_Down",    ex[UNI_E_BROW_R_DOWN]);
    add_robin_shape(pk, tmp, "Fac_Ebr_L_Angry",   ex[UNI_E_BROW_L_ANGRY]);
    add_robin_shape(pk, tmp, "Fac_Ebr_R_Angry",   ex[UNI_E_BROW_R_ANGRY]);
    add_robin_shape(pk, tmp, "Fac_Ebr_L_Sad",     ex[UNI_E_BROW_L_SAD]);
    add_robin_shape(pk, tmp, "Fac_Ebr_R_Sad",     ex[UNI_E_BROW_R_SAD]);
    add_robin_shape(pk, tmp, "Fac_Ebr_L_Relax",   ex[UNI_E_BROW_L_RELAX]);
    add_robin_shape(pk, tmp, "Fac_Ebr_R_Relax",   ex[UNI_E_BROW_R_RELAX]);

    /* Granular Eye Controls */
    add_robin_shape(pk, tmp, "Fac_Eye_L_Open",    ex[UNI_E_EYE_L_WIDE]);
    add_robin_shape(pk, tmp, "Fac_Eye_R_Open",    ex[UNI_E_EYE_R_WIDE]);
    add_robin_shape(pk, tmp, "Fac_Eye_HalfClose", ex[UNI_E_EYE_HALF_CLOSE]);
    add_robin_shape(pk, tmp, "Fac_Eye_Angry",     ex[UNI_E_EYE_ANGRY]);
    add_robin_shape(pk, tmp, "Fac_Eye_Sad",       ex[UNI_E_EYE_SAD]);
    add_robin_shape(pk, tmp, "Fac_Eye_LowlidUp",  ex[UNI_E_EYE_SMILE]);

    /* Granular Mouth / Lip / Mouth Corner / Teeth Controls */
    add_robin_shape(pk, tmp, "Fac_Mth_AaShout",   ex[UNI_E_MTH_SHOUT]);
    add_robin_shape(pk, tmp, "Fac_Mth_Laugh1",    ex[UNI_E_MTH_LAUGH]);
    add_robin_shape(pk, tmp, "Fac_Mth_L_Up",      ex[UNI_E_MTH_L_UP]);
    add_robin_shape(pk, tmp, "Fac_Mth_R_Up",      ex[UNI_E_MTH_R_UP]);
    add_robin_shape(pk, tmp, "Fac_Mth_L_Down",    ex[UNI_E_MTH_L_DOWN]);
    add_robin_shape(pk, tmp, "Fac_Mth_R_Down",    ex[UNI_E_MTH_R_DOWN]);
    add_robin_shape(pk, tmp, "Fac_Mth_L_Out",     ex[UNI_E_MTH_L_OUT]);
    add_robin_shape(pk, tmp, "Fac_Mth_R_Out",     ex[UNI_E_MTH_R_OUT]);
    add_robin_shape(pk, tmp, "Fac_Mth_L_In",      ex[UNI_E_MTH_L_IN]);
    add_robin_shape(pk, tmp, "Fac_Mth_R_In",      ex[UNI_E_MTH_R_IN]);
    add_robin_shape(pk, tmp, "Fac_Mth_Up",        ex[UNI_E_MTH_UP]);
    add_robin_shape(pk, tmp, "Fac_Mth_Down",      ex[UNI_E_MTH_DOWN]);
    add_robin_shape(pk, tmp, "Fac_Mth_Left",      ex[UNI_E_MTH_LEFT]);
    add_robin_shape(pk, tmp, "Fac_Mth_Right",     ex[UNI_E_MTH_RIGHT]);
    if (ex[UNI_E_TOOTH_SHOW] > 1e-4f) {
        add_robin_shape(pk, tmp, "Fac_Tooth_Up",   ex[UNI_E_TOOTH_SHOW]);
        add_robin_shape(pk, tmp, "Fac_Tooth_Down", ex[UNI_E_TOOTH_SHOW] * 0.5f);
    }

    for (uint32_t s = 0; s < pk->n_shapes; s++) {
        live_app_set_shape_override(&e->robin_app, (int)s, tmp[s]);
    }
    e->robin_app.manual_eye_shape_active =
        (ex[UNI_E_BLINK] > 0.05f || ex[UNI_E_BLINK_L] > 0.05f ||
         ex[UNI_E_BLINK_R] > 0.05f || ex[UNI_E_EYE_HALF_CLOSE] > 0.05f) ? 1 : 0;
    free(tmp);
}

void anydoll_set_manual_expr(AnyDollEngine *e, int expr_slot, float weight) {
    if (!e || expr_slot < 0 || expr_slot >= UNI_E_COUNT) return;
    float w = um_clampf(weight, 0.0f, 1.0f);
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_set_manual_expr(&e->uni_anim, expr_slot, w);
    } else if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_expr[expr_slot] = w;
        sync_robin_manual_expr(e);
    }
}

float anydoll_get_manual_expr(const AnyDollEngine *e, int expr_slot) {
    if (!e || expr_slot < 0 || expr_slot >= UNI_E_COUNT) return 0.0f;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) return e->uni_anim.manual_expr[expr_slot];
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) return e->robin_expr[expr_slot];
    return 0.0f;
}

void anydoll_reset_manual_expr(AnyDollEngine *e) {
    if (!e) return;
    memset(e->robin_expr, 0, sizeof e->robin_expr);
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_reset_manual_expr(&e->uni_anim);
    } else if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_clear_shape_overrides(&e->robin_app);
        live_app_set_eye_gaze(&e->robin_app, 0, 0.0f, 0.0f, 0.35f, 0.0f);
    }
}

void anydoll_set_eye_gaze(AnyDollEngine *e, int lock, float yaw_rad, float pitch_rad,
                          float head_follow, float converge) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_set_eye_gaze(&e->robin_app, lock, yaw_rad, pitch_rad, head_follow, converge);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_set_eye_gaze(&e->uni_anim, lock, yaw_rad, pitch_rad, head_follow, converge);
    }
}

void anydoll_get_eye_gaze(const AnyDollEngine *e, float out5[5]) {
    if (!out5) return;
    out5[0] = out5[1] = out5[2] = 0.0f; out5[3] = 0.35f; out5[4] = 0.0f;
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        out5[0] = (float)e->robin_app.eye_gaze_lock;
        out5[1] = e->robin_app.manual_eye_yaw;
        out5[2] = e->robin_app.manual_eye_pitch;
        out5[3] = e->robin_app.manual_eye_head_follow;
        out5[4] = e->robin_app.manual_eye_converge;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        out5[0] = (float)e->uni_anim.eye_gaze_lock;
        out5[1] = e->uni_anim.manual_eye_yaw;
        out5[2] = e->uni_anim.manual_eye_pitch;
        out5[3] = e->uni_anim.manual_eye_head_follow;
        out5[4] = e->uni_anim.manual_eye_converge;
    }
}

void anydoll_set_manual_hips_y(AnyDollEngine *e, float y_meters) {
    if (!e || e->mode != ANYDOLL_MODE_UNIVERSAL) return;
    e->uni_anim.manual_hips_y = um_clampf(y_meters, -0.8f, 0.8f);
}

void anydoll_set_pose_lock(AnyDollEngine *e, int lock) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        e->uni_anim.manual_pose_lock = lock ? 1 : 0;
    } else if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_app.paused = lock ? 1 : 0;
        e->robin_app.dirty = 1;
    }
}

void anydoll_reset_manual(AnyDollEngine *e) {
    if (!e) return;
    htp_hand_reset(&e->hand_pose[0]); htp_hand_reset(&e->hand_pose[1]);
    htp_toe_reset(&e->toe_pose[0]);   htp_toe_reset(&e->toe_pose[1]);
    anydoll_reset_manual_expr(e);
    anydoll_clear_direct_pose(e);
}

/* -------------------------------------------------------------------------- */
/* Full Palm, 30-Finger & Foot/Toe Control (Robin + Universal)                */
/* -------------------------------------------------------------------------- */

static const char *const ROBIN_FINGER_BONES[2][5][3] = {
    {
        { "Bip001 L Finger0", "Bip001 L Finger01", "Bip001 L Finger02" },
        { "Bip001 L Finger1", "Bip001 L Finger11", "Bip001 L Finger12" },
        { "Bip001 L Finger2", "Bip001 L Finger21", "Bip001 L Finger22" },
        { "Bip001 L Finger3", "Bip001 L Finger31", "Bip001 L Finger32" },
        { "Bip001 L Finger4", "Bip001 L Finger41", "Bip001 L Finger42" }
    },
    {
        { "Bip001 R Finger0", "Bip001 R Finger01", "Bip001 R Finger02" },
        { "Bip001 R Finger1", "Bip001 R Finger11", "Bip001 R Finger12" },
        { "Bip001 R Finger2", "Bip001 R Finger21", "Bip001 R Finger22" },
        { "Bip001 R Finger3", "Bip001 R Finger31", "Bip001 R Finger32" },
        { "Bip001 R Finger4", "Bip001 R Finger41", "Bip001 R Finger42" }
    }
};

static const int UNI_FINGER_SLOTS[2][5][3] = {
    {
        { UNI_H_L_THUMB_1,  UNI_H_L_THUMB_2,  UNI_H_L_THUMB_3  },
        { UNI_H_L_INDEX_1,  UNI_H_L_INDEX_2,  UNI_H_L_INDEX_3  },
        { UNI_H_L_MIDDLE_1, UNI_H_L_MIDDLE_2, UNI_H_L_MIDDLE_3 },
        { UNI_H_L_RING_1,   UNI_H_L_RING_2,   UNI_H_L_RING_3   },
        { UNI_H_L_PINKY_1,  UNI_H_L_PINKY_2,  UNI_H_L_PINKY_3  }
    },
    {
        { UNI_H_R_THUMB_1,  UNI_H_R_THUMB_2,  UNI_H_R_THUMB_3  },
        { UNI_H_R_INDEX_1,  UNI_H_R_INDEX_2,  UNI_H_R_INDEX_3  },
        { UNI_H_R_MIDDLE_1, UNI_H_R_MIDDLE_2, UNI_H_R_MIDDLE_3 },
        { UNI_H_R_RING_1,   UNI_H_R_RING_2,   UNI_H_R_RING_3   },
        { UNI_H_R_PINKY_1,  UNI_H_R_PINKY_2,  UNI_H_R_PINKY_3  }
    }
};

static void robin_set_bone_ov_q(LiveApp *a, int bi, const float q[4], int used) {
    if (!a || !a->pk || !a->bone_q_ov || !a->bone_ov_used) return;
    if (bi < 0 || (uint32_t)bi >= a->pk->n_bones) return;
    if (!used) {
        a->bone_q_ov[4 * bi + 0] = 1.0f;
        a->bone_q_ov[4 * bi + 1] = a->bone_q_ov[4 * bi + 2] = a->bone_q_ov[4 * bi + 3] = 0.0f;
        a->bone_ov_used[bi] = 0;
    } else {
        memcpy(a->bone_q_ov + 4 * bi, q, 16);
        a->bone_ov_used[bi] = 1;
        a->has_bone_ov = 1;
    }
    a->repose = 1;
    a->dirty = 1;
}

static void sync_hand_pose_side(AnyDollEngine *e, int is_right) {
    if (!e || is_right < 0 || is_right > 1) return;
    const HandPoseState *hp = &e->hand_pose[is_right];
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        const BodyPack *pk = e->robin_app.pk;
        for (int f = 0; f < 5; f++) {
            for (int ph = 0; ph < 3; ph++) {
                int bi = body_find_bone(pk, ROBIN_FINGER_BONES[is_right][f][ph]);
                if (bi < 0) continue;
                if (!hp->active) {
                    robin_set_bone_ov_q(&e->robin_app, bi, NULL, 0);
                } else {
                    float q[4];
                    htp_robin_finger_quat(is_right, f, ph, hp->finger_curl[f], hp->finger_spread[f], q);
                    robin_set_bone_ov_q(&e->robin_app, bi, q, 1);
                }
            }
        }
        int wb = body_find_bone(pk, is_right ? "Bip001 R Hand" : "Bip001 L Hand");
        if (wb >= 0) {
            float we = fabsf(hp->wrist_euler[0]) + fabsf(hp->wrist_euler[1]) + fabsf(hp->wrist_euler[2]);
            if (hp->active && hp->wrist_active) {
                if (we > 1e-4f) {
                    float qw[4];
                    htp_robin_wrist_quat(is_right, hp, qw);
                    robin_set_bone_ov_q(&e->robin_app, wb, qw, 1);
                } else {
                    robin_set_bone_ov_q(&e->robin_app, wb, NULL, 0);
                }
            } else if (!hp->active) {
                robin_set_bone_ov_q(&e->robin_app, wb, NULL, 0);
            }
        }
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        static const float PH_SCALE[5][3] = {
            { 0.55f, 0.72f, 0.80f }, { 0.95f, 1.12f, 0.78f },
            { 1.00f, 1.15f, 0.80f }, { 0.98f, 1.14f, 0.78f }, { 0.92f, 1.08f, 0.75f }
        };
        float z_sign = is_right ? 1.0f : -1.0f;
        for (int f = 0; f < 5; f++) {
            for (int ph = 0; ph < 3; ph++) {
                int slot = UNI_FINGER_SLOTS[is_right][f][ph];
                if (!hp->active) {
                    uni_anim_set_manual_bone(&e->uni_anim, slot, 0.0f, 0.0f, 0.0f);
                } else {
                    float c = htp_clampf(hp->finger_curl[f], -0.35f, 1.0f);
                    float sp = htp_clampf(hp->finger_spread[f], -1.0f, 1.0f);
                    float roll = z_sign * c * 1.15f * PH_SCALE[f][ph];
                    float yaw  = (ph == 0) ? ((is_right ? -1.0f : 1.0f) * sp * (f == 0 ? 0.50f : 0.32f)) : 0.0f;
                    float pit  = (ph == 0 && f == 0) ? (c * 0.38f) : 0.0f;
                    uni_anim_set_manual_bone(&e->uni_anim, slot, yaw, pit, roll);
                }
            }
        }
        int wslot = is_right ? UNI_H_R_HAND : UNI_H_L_HAND;
        float we = fabsf(hp->wrist_euler[0]) + fabsf(hp->wrist_euler[1]) + fabsf(hp->wrist_euler[2]);
        if (hp->active && hp->wrist_active) {
            if (we > 1e-4f) {
                uni_anim_set_manual_bone(&e->uni_anim, wslot,
                                         (is_right ? -1.0f : 1.0f) * hp->wrist_euler[1],
                                         hp->wrist_euler[0],
                                         (is_right ? 1.0f : -1.0f) * hp->wrist_euler[2]);
            } else {
                uni_anim_set_manual_bone(&e->uni_anim, wslot, 0.0f, 0.0f, 0.0f);
            }
        } else if (!hp->active) {
            uni_anim_set_manual_bone(&e->uni_anim, wslot, 0.0f, 0.0f, 0.0f);
        }
    }
}

static void sync_toe_pose_side(AnyDollEngine *e, int is_right) {
    if (!e || is_right < 0 || is_right > 1) return;
    const ToePoseState *tp = &e->toe_pose[is_right];
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        const BodyPack *pk = e->robin_app.pk;
        int tb = body_find_bone(pk, is_right ? "Bip001 R Toe0" : "Bip001 L Toe0");
        if (tb >= 0) {
            if (!tp->active) {
                robin_set_bone_ov_q(&e->robin_app, tb, NULL, 0);
            } else {
                float qt[4];
                htp_robin_toe_quat(is_right, tp, qt);
                robin_set_bone_ov_q(&e->robin_app, tb, qt, 1);
            }
        }
        int fb = body_find_bone(pk, is_right ? "Bip001 R Foot" : "Bip001 L Foot");
        if (fb >= 0) {
            if (tp->active && tp->ball_active) {
                if (fabsf(tp->ball_pitch) > 1e-4f) {
                    float qf[4];
                    htp_q_axis(qf, 0.0f, 0.0f, 1.0f, -htp_clampf(tp->ball_pitch, -1.0f, 1.0f) * 0.50f);
                    robin_set_bone_ov_q(&e->robin_app, fb, qf, 1);
                } else {
                    robin_set_bone_ov_q(&e->robin_app, fb, NULL, 0);
                }
            } else if (!tp->active) {
                robin_set_bone_ov_q(&e->robin_app, fb, NULL, 0);
            }
        }
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        int tslot = is_right ? UNI_H_R_TOES : UNI_H_L_TOES;
        int fslot = is_right ? UNI_H_R_FOOT : UNI_H_L_FOOT;
        if (!tp->active) {
            uni_anim_set_manual_bone(&e->uni_anim, tslot, 0.0f, 0.0f, 0.0f);
            uni_anim_set_manual_bone(&e->uni_anim, fslot, 0.0f, 0.0f, 0.0f);
        } else {
            float c = htp_clampf(tp->curl * 0.72f + tp->big_toe_curl * 0.28f, -1.0f, 1.0f);
            uni_anim_set_manual_bone(&e->uni_anim, tslot,
                                     0.0f, c * 0.75f, tp->spread * 0.22f * (is_right ? -1.0f : 1.0f));
            if (tp->ball_active) {
                if (fabsf(tp->ball_pitch) > 1e-4f) {
                    uni_anim_set_manual_bone(&e->uni_anim, fslot, 0.0f, tp->ball_pitch * 0.62f, 0.0f);
                } else {
                    uni_anim_set_manual_bone(&e->uni_anim, fslot, 0.0f, 0.0f, 0.0f);
                }
            }
        }
    }
}

void anydoll_set_hand_preset(AnyDollEngine *e, int side, int preset_id) {
    if (!e) return;
    e->custom_anim.playing = 0;
    int s0 = (side == ANYDOLL_SIDE_RIGHT) ? 1 : 0;
    int s1 = (side == ANYDOLL_SIDE_LEFT)  ? 0 : 1;
    for (int s = s0; s <= s1; s++) {
        htp_hand_apply_preset(&e->hand_pose[s], preset_id);
        sync_hand_pose_side(e, s);
    }
}

void anydoll_set_hand_grip(AnyDollEngine *e, int side, float curl, float spread) {
    if (!e) return;
    e->custom_anim.playing = 0;
    int s0 = (side == ANYDOLL_SIDE_RIGHT) ? 1 : 0;
    int s1 = (side == ANYDOLL_SIDE_LEFT)  ? 0 : 1;
    static const float SP_BIAS[5] = { 1.0f, 0.7f, 0.0f, -0.55f, -1.0f };
    for (int s = s0; s <= s1; s++) {
        HandPoseState *hp = &e->hand_pose[s];
        for (int f = 0; f < 5; f++) {
            hp->finger_curl[f] = htp_clampf(curl, -0.35f, 1.0f);
            hp->finger_spread[f] = htp_clampf(spread * SP_BIAS[f], -1.0f, 1.0f);
        }
        hp->preset_id = 0;
        hp->active = 1;
        sync_hand_pose_side(e, s);
    }
}

void anydoll_set_finger(AnyDollEngine *e, int side, int finger_0_to_4, float curl, float spread) {
    if (!e || finger_0_to_4 < 0 || finger_0_to_4 > 4) return;
    e->custom_anim.playing = 0;
    int s0 = (side == ANYDOLL_SIDE_RIGHT) ? 1 : 0;
    int s1 = (side == ANYDOLL_SIDE_LEFT)  ? 0 : 1;
    for (int s = s0; s <= s1; s++) {
        HandPoseState *hp = &e->hand_pose[s];
        hp->finger_curl[finger_0_to_4] = htp_clampf(curl, -0.35f, 1.0f);
        hp->finger_spread[finger_0_to_4] = htp_clampf(spread, -1.0f, 1.0f);
        hp->preset_id = 0;
        hp->active = 1;
        sync_hand_pose_side(e, s);
    }
}

void anydoll_set_wrist(AnyDollEngine *e, int side, float pitch_rad, float yaw_rad, float roll_rad) {
    if (!e) return;
    e->custom_anim.playing = 0;
    int s0 = (side == ANYDOLL_SIDE_RIGHT) ? 1 : 0;
    int s1 = (side == ANYDOLL_SIDE_LEFT)  ? 0 : 1;
    for (int s = s0; s <= s1; s++) {
        HandPoseState *hp = &e->hand_pose[s];
        hp->wrist_euler[0] = htp_clampf(pitch_rad, -1.25f, 1.25f);
        hp->wrist_euler[1] = htp_clampf(yaw_rad, -0.95f, 0.95f);
        hp->wrist_euler[2] = htp_clampf(roll_rad, -1.45f, 1.45f);
        hp->active = 1;
        hp->wrist_active = 1;
        sync_hand_pose_side(e, s);
    }
}

void anydoll_get_hand_state(const AnyDollEngine *e, int side, float out14[14]) {
    if (!out14) return;
    memset(out14, 0, sizeof(float) * 14);
    if (!e) return;
    int s = (side == ANYDOLL_SIDE_RIGHT) ? 1 : 0;
    const HandPoseState *hp = &e->hand_pose[s];
    for (int f = 0; f < 5; f++) out14[f] = hp->finger_curl[f];
    for (int f = 0; f < 5; f++) out14[5 + f] = hp->finger_spread[f];
    out14[10] = hp->wrist_euler[0];
    out14[11] = hp->wrist_euler[1];
    out14[12] = hp->wrist_euler[2];
    out14[13] = (float)hp->preset_id;
}

void anydoll_reset_hand(AnyDollEngine *e, int side) {
    if (!e) return;
    e->custom_anim.playing = 0;
    int s0 = (side == ANYDOLL_SIDE_RIGHT) ? 1 : 0;
    int s1 = (side == ANYDOLL_SIDE_LEFT)  ? 0 : 1;
    for (int s = s0; s <= s1; s++) {
        htp_hand_reset(&e->hand_pose[s]);
        sync_hand_pose_side(e, s);
    }
}

void anydoll_set_toe_preset(AnyDollEngine *e, int side, int preset_id) {
    if (!e) return;
    e->custom_anim.playing = 0;
    int s0 = (side == ANYDOLL_SIDE_RIGHT) ? 1 : 0;
    int s1 = (side == ANYDOLL_SIDE_LEFT)  ? 0 : 1;
    for (int s = s0; s <= s1; s++) {
        htp_toe_apply_preset(&e->toe_pose[s], preset_id);
        sync_toe_pose_side(e, s);
    }
}

void anydoll_set_toe(AnyDollEngine *e, int side, float curl, float spread, float big_toe_curl, float ball_pitch) {
    if (!e) return;
    e->custom_anim.playing = 0;
    int s0 = (side == ANYDOLL_SIDE_RIGHT) ? 1 : 0;
    int s1 = (side == ANYDOLL_SIDE_LEFT)  ? 0 : 1;
    for (int s = s0; s <= s1; s++) {
        ToePoseState *tp = &e->toe_pose[s];
        tp->curl = htp_clampf(curl, -1.0f, 1.0f);
        tp->spread = htp_clampf(spread, -1.0f, 1.0f);
        tp->big_toe_curl = htp_clampf(big_toe_curl, -1.0f, 1.0f);
        tp->ball_pitch = htp_clampf(ball_pitch, -1.0f, 1.0f);
        tp->preset_id = 0;
        tp->active = 1;
        tp->ball_active = 1;
        sync_toe_pose_side(e, s);
    }
}

void anydoll_get_toe_state(const AnyDollEngine *e, int side, float out5[5]) {
    if (!out5) return;
    memset(out5, 0, sizeof(float) * 5);
    if (!e) return;
    int s = (side == ANYDOLL_SIDE_RIGHT) ? 1 : 0;
    const ToePoseState *tp = &e->toe_pose[s];
    out5[0] = tp->curl;
    out5[1] = tp->spread;
    out5[2] = tp->big_toe_curl;
    out5[3] = tp->ball_pitch;
    out5[4] = (float)tp->preset_id;
}

void anydoll_reset_toe(AnyDollEngine *e, int side) {
    if (!e) return;
    e->custom_anim.playing = 0;
    int s0 = (side == ANYDOLL_SIDE_RIGHT) ? 1 : 0;
    int s1 = (side == ANYDOLL_SIDE_LEFT)  ? 0 : 1;
    for (int s = s0; s <= s1; s++) {
        htp_toe_reset(&e->toe_pose[s]);
        sync_toe_pose_side(e, s);
    }
}

/* -------------------------------------------------------------------------- */
/* One-Click Left-Right Pose Mirroring (Exact Armature/World X-Plane Reflect) */
/* -------------------------------------------------------------------------- */

static void m3_from_quat(float M[9], const float q[4]) {
    float w = q[0], x = q[1], y = q[2], z = q[3];
    float xx = x*x, yy = y*y, zz = z*z, xy = x*y, xz = x*z, yz = y*z, wx = w*x, wy = w*y, wz = w*z;
    /* Row-major 3x3 */
    M[0] = 1.0f - 2.0f*(yy + zz); M[1] = 2.0f*(xy - wz);        M[2] = 2.0f*(xz + wy);
    M[3] = 2.0f*(xy + wz);        M[4] = 1.0f - 2.0f*(xx + zz); M[5] = 2.0f*(yz - wx);
    M[6] = 2.0f*(xz - wy);        M[7] = 2.0f*(yz + wx);        M[8] = 1.0f - 2.0f*(xx + yy);
}

static void quat_from_m3(float q[4], const float M[9]) {
    float tr = M[0] + M[4] + M[8];
    if (tr > 0.0f) {
        float s = sqrtf(tr + 1.0f) * 2.0f;
        q[0] = 0.25f * s;
        q[1] = (M[7] - M[5]) / s;
        q[2] = (M[2] - M[6]) / s;
        q[3] = (M[3] - M[1]) / s;
    } else if (M[0] > M[4] && M[0] > M[8]) {
        float s = sqrtf(1.0f + M[0] - M[4] - M[8]) * 2.0f;
        q[0] = (M[7] - M[5]) / s;
        q[1] = 0.25f * s;
        q[2] = (M[1] + M[3]) / s;
        q[3] = (M[2] + M[6]) / s;
    } else if (M[4] > M[8]) {
        float s = sqrtf(1.0f + M[4] - M[0] - M[8]) * 2.0f;
        q[0] = (M[2] - M[6]) / s;
        q[1] = (M[1] + M[3]) / s;
        q[2] = 0.25f * s;
        q[3] = (M[5] + M[7]) / s;
    } else {
        float s = sqrtf(1.0f + M[8] - M[0] - M[4]) * 2.0f;
        q[0] = (M[3] - M[1]) / s;
        q[1] = (M[2] + M[6]) / s;
        q[2] = (M[5] + M[7]) / s;
        q[3] = 0.25f * s;
    }
    float n = sqrtf(q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3]);
    if (n > 1e-6f) { float inv = 1.0f / n; for (int i = 0; i < 4; i++) q[i] *= inv; }
    else { q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f; }
    if (q[0] < 0.0f) { for (int i = 0; i < 4; i++) q[i] = -q[i]; }
}

static void m3_mul(float out[9], const float A[9], const float B[9]) {
    float R[9];
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            R[r*3 + c] = A[r*3 + 0]*B[0*3 + c] + A[r*3 + 1]*B[1*3 + c] + A[r*3 + 2]*B[2*3 + c];
        }
    }
    memcpy(out, R, sizeof R);
}

static void m3_transpose(float out[9], const float A[9]) {
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            out[r*3 + c] = A[c*3 + r];
}

/* Extract orthonormal 3x3 rotation (row-major) from column-major 4x4 rest matrix */
static void m3_from_rest4(float R[9], const float m4[16]) {
    for (int c = 0; c < 3; c++) {
        float vx = m4[c*4 + 0], vy = m4[c*4 + 1], vz = m4[c*4 + 2];
        float l = sqrtf(vx*vx + vy*vy + vz*vz);
        if (l > 1e-6f) { vx /= l; vy /= l; vz /= l; }
        R[0*3 + c] = vx; R[1*3 + c] = vy; R[2*3 + c] = vz;
    }
}

/* Compute exact mirrored local delta quaternion from src bone to dst bone across armature X=0 plane */
static void mirror_robin_local_q(const BodyPack *pk, int src_b, int dst_b, const float q_src[4], float q_dst[4]) {
    float Rs[9], Rd[9], RsT[9], RdT[9], Ds[9], T[9], Ws[9], Dd[9];
    m3_from_rest4(Rs, pk->bones[src_b].rest);
    m3_from_rest4(Rd, pk->bones[dst_b].rest);
    m3_transpose(RsT, Rs);
    m3_transpose(RdT, Rd);
    m3_from_quat(Ds, q_src);
    /* Ws = Rs * Ds * Rs^T */
    m3_mul(T, Rs, Ds);
    m3_mul(Ws, T, RsT);
    /* Reflect across X=0 plane: Wm = Mx * Ws * Mx (flip signs of (0,1),(0,2),(1,0),(2,0)) */
    Ws[1] = -Ws[1]; Ws[2] = -Ws[2];
    Ws[3] = -Ws[3]; Ws[6] = -Ws[6];
    /* Dd = Rd^T * Wm * Rd */
    m3_mul(T, RdT, Ws);
    m3_mul(Dd, T, Rd);
    quat_from_m3(q_dst, Dd);
}

static void swap_f(float *a, float *b) { float t = *a; *a = *b; *b = t; }

static void mirror_expr_array(float ex[UNI_E_COUNT]) {
    static const int PAIRS[][2] = {
        { UNI_E_BLINK_L,      UNI_E_BLINK_R      },
        { UNI_E_BROW_L_UP,    UNI_E_BROW_R_UP    },
        { UNI_E_BROW_L_DOWN,  UNI_E_BROW_R_DOWN  },
        { UNI_E_BROW_L_ANGRY, UNI_E_BROW_R_ANGRY },
        { UNI_E_BROW_L_SAD,   UNI_E_BROW_R_SAD   },
        { UNI_E_BROW_L_RELAX, UNI_E_BROW_R_RELAX },
        { UNI_E_EYE_L_WIDE,   UNI_E_EYE_R_WIDE   },
        { UNI_E_MTH_L_UP,     UNI_E_MTH_R_UP     },
        { UNI_E_MTH_L_DOWN,   UNI_E_MTH_R_DOWN   },
        { UNI_E_MTH_L_OUT,    UNI_E_MTH_R_OUT    },
        { UNI_E_MTH_L_IN,     UNI_E_MTH_R_IN     },
        { UNI_E_MTH_LEFT,     UNI_E_MTH_RIGHT    }
    };
    for (size_t i = 0; i < sizeof(PAIRS) / sizeof(PAIRS[0]); i++) {
        swap_f(&ex[PAIRS[i][0]], &ex[PAIRS[i][1]]);
    }
}

void anydoll_mirror_pose(AnyDollEngine *e, int scope_mask) {
    if (!e) return;
    e->custom_anim.playing = 0;
    if (scope_mask <= 0) scope_mask = ANYDOLL_MIRROR_ALL;

    /* 1. Mirror Body Bones */
    if (scope_mask & ANYDOLL_MIRROR_BODY) {
        if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
            LiveApp *a = &e->robin_app;
            const BodyPack *pk = a->pk;
            static const char *const CENTER_BONES[] = {
                "Bip001 Pelvis", "Bip001 Spine", "Bip001 Spine1", "Bip001 Spine2", "Bip001 Neck", "Bip001 Head"
            };
            static const char *const PAIR_BONES[][2] = {
                { "Bip001 L Clavicle", "Bip001 R Clavicle" },
                { "Bip001 L UpperArm", "Bip001 R UpperArm" },
                { "Bip001 L Forearm",  "Bip001 R Forearm"  },
                { "Bip001 L Hand",     "Bip001 R Hand"     },
                { "Bip001 L Thigh",    "Bip001 R Thigh"    },
                { "Bip001 L Calf",     "Bip001 R Calf"     },
                { "Bip001 L Foot",     "Bip001 R Foot"     },
                { "Bip001 L Toe0",     "Bip001 R Toe0"     }
            };
            for (size_t i = 0; i < sizeof(CENTER_BONES) / sizeof(CENTER_BONES[0]); i++) {
                int b = body_find_bone(pk, CENTER_BONES[i]);
                if (b < 0 || !a->bone_ov_used[b]) continue;
                float qm[4];
                mirror_robin_local_q(pk, b, b, a->bone_q_ov + 4 * b, qm);
                memcpy(a->bone_q_ov + 4 * b, qm, 16);
            }
            for (size_t i = 0; i < sizeof(PAIR_BONES) / sizeof(PAIR_BONES[0]); i++) {
                int bl = body_find_bone(pk, PAIR_BONES[i][0]);
                int br = body_find_bone(pk, PAIR_BONES[i][1]);
                if (bl < 0 || br < 0) continue;
                uint8_t ul = a->bone_ov_used[bl], ur = a->bone_ov_used[br];
                if (!ul && !ur) continue;
                float ql[4] = {1,0,0,0}, qr[4] = {1,0,0,0}, nql[4] = {1,0,0,0}, nqr[4] = {1,0,0,0};
                if (ul) memcpy(ql, a->bone_q_ov + 4 * bl, 16);
                if (ur) memcpy(qr, a->bone_q_ov + 4 * br, 16);
                if (ur) mirror_robin_local_q(pk, br, bl, qr, nql);
                if (ul) mirror_robin_local_q(pk, bl, br, ql, nqr);
                memcpy(a->bone_q_ov + 4 * bl, nql, 16);
                memcpy(a->bone_q_ov + 4 * br, nqr, 16);
                a->bone_ov_used[bl] = ur;
                a->bone_ov_used[br] = ul;
            }
            a->hips_pos_ov[0] = -a->hips_pos_ov[0];
            a->repose = 1; a->dirty = 1;
        } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
            UniAnimState *st = &e->uni_anim;
            static const int UNI_CENTER[] = {
                UNI_H_HIPS, UNI_H_SPINE, UNI_H_CHEST, UNI_H_UPPER_CHEST, UNI_H_NECK, UNI_H_HEAD
            };
            static const int UNI_PAIRS[][2] = {
                { UNI_H_L_SHOULDER,  UNI_H_R_SHOULDER  },
                { UNI_H_L_UPPER_ARM, UNI_H_R_UPPER_ARM },
                { UNI_H_L_LOWER_ARM, UNI_H_R_LOWER_ARM },
                { UNI_H_L_HAND,      UNI_H_R_HAND      },
                { UNI_H_L_UPPER_LEG, UNI_H_R_UPPER_LEG },
                { UNI_H_L_LOWER_LEG, UNI_H_R_LOWER_LEG },
                { UNI_H_L_FOOT,      UNI_H_R_FOOT      },
                { UNI_H_L_TOES,      UNI_H_R_TOES      }
            };
            for (size_t i = 0; i < sizeof(UNI_CENTER) / sizeof(UNI_CENTER[0]); i++) {
                int s = UNI_CENTER[i];
                st->manual_rot[s][0] = -st->manual_rot[s][0];
                st->manual_rot[s][2] = -st->manual_rot[s][2];
                if (st->manual_q_used[s]) {
                    st->manual_q[s][2] = -st->manual_q[s][2];
                    st->manual_q[s][3] = -st->manual_q[s][3];
                }
            }
            for (size_t i = 0; i < sizeof(UNI_PAIRS) / sizeof(UNI_PAIRS[0]); i++) {
                int l = UNI_PAIRS[i][0], r = UNI_PAIRS[i][1];
                float rl[3], rr[3];
                memcpy(rl, st->manual_rot[l], 12); memcpy(rr, st->manual_rot[r], 12);
                st->manual_rot[l][0] = -rr[0]; st->manual_rot[l][1] = rr[1]; st->manual_rot[l][2] = -rr[2];
                st->manual_rot[r][0] = -rl[0]; st->manual_rot[r][1] = rl[1]; st->manual_rot[r][2] = -rl[2];
                uint8_t ul = st->manual_q_used[l], ur = st->manual_q_used[r];
                float ql[4], qr[4];
                memcpy(ql, st->manual_q[l], 16); memcpy(qr, st->manual_q[r], 16);
                st->manual_q_used[l] = ur; st->manual_q_used[r] = ul;
                st->manual_q[l][0] = qr[0]; st->manual_q[l][1] = qr[1]; st->manual_q[l][2] = -qr[2]; st->manual_q[l][3] = -qr[3];
                st->manual_q[r][0] = ql[0]; st->manual_q[r][1] = ql[1]; st->manual_q[r][2] = -ql[2]; st->manual_q[r][3] = -ql[3];
            }
            st->manual_hips_pos[0] = -st->manual_hips_pos[0];
        }
    }

    /* 2. Mirror Hands & 30 Fingers (only sync if hand studio was actually active, preserving direct-posed wrists) */
    if ((scope_mask & ANYDOLL_MIRROR_HANDS) && (e->hand_pose[0].active || e->hand_pose[1].active)) {
        HandPoseState tmp = e->hand_pose[0];
        e->hand_pose[0] = e->hand_pose[1];
        e->hand_pose[1] = tmp;
        sync_hand_pose_side(e, 0);
        sync_hand_pose_side(e, 1);
    }

    /* 3. Mirror Feet / Toes (only sync if toe studio was actually active, preserving direct-posed feet) */
    if ((scope_mask & ANYDOLL_MIRROR_TOES) && (e->toe_pose[0].active || e->toe_pose[1].active)) {
        ToePoseState tmp = e->toe_pose[0];
        e->toe_pose[0] = e->toe_pose[1];
        e->toe_pose[1] = tmp;
        sync_toe_pose_side(e, 0);
        sync_toe_pose_side(e, 1);
    }

    /* 4. Mirror Facial Expressions & Eye Gaze Yaw */
    if (scope_mask & ANYDOLL_MIRROR_FACE) {
        if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
            mirror_expr_array(e->robin_expr);
            sync_robin_manual_expr(e);
            if (e->robin_app.eye_gaze_lock) {
                e->robin_app.manual_eye_yaw = -e->robin_app.manual_eye_yaw;
                e->robin_app.repose = 1; e->robin_app.dirty = 1;
            }
        } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
            mirror_expr_array(e->uni_anim.manual_expr);
            if (e->uni_anim.eye_gaze_lock) {
                e->uni_anim.manual_eye_yaw = -e->uni_anim.manual_eye_yaw;
            }
        }
    }
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_repose_now(&e->robin_app);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_step(&e->uni_anim, &e->uni_model, 0.0);
    }
}



void anydoll_set_quality(AnyDollEngine *e, int quality_level, float sharpen) {
    if (!e) return;
    e->quality_level = quality_level < 0 ? 0 : (quality_level > 2 ? 2 : quality_level);
    if (sharpen >= 0.0f) e->sharpen = um_clampf(sharpen, 0.0f, 1.0f);
    apply_quality_internal(e);
}

void anydoll_set_studio_lighting(AnyDollEngine *e, float azim_deg, float elev_deg,
                                 float temp, float bloom, float dof) {
    if (!e) return;
    e->light_azim = azim_deg;
    e->light_elev = um_clampf(elev_deg, -20.0f, 85.0f);
    e->light_temp = (temp > 1.5f) ? 2.0f : um_clampf(temp, -1.0f, 1.0f);
    e->bloom = um_clampf(bloom, 0.0f, 1.0f);
    e->dof = um_clampf(dof, 0.0f, 1.0f);
    e->custom_light = 1;
    if (e->robin_gl) {
        draw_gl_set_studio_lighting(e->robin_gl, e->light_azim, e->light_elev, e->light_temp, e->bloom, e->dof);
    }
    if (e->uni_gl) {
        uni_gl_set_studio_lighting(e->uni_gl, e->light_azim, e->light_elev, e->light_temp, e->bloom, e->dof);
    }
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_app.dirty = 1;
    }
}

void anydoll_get_studio_lighting(const AnyDollEngine *e, float out5[5]) {
    if (!out5) return;
    if (!e) {
        out5[0] = 28.0f; out5[1] = 32.0f; out5[2] = 0.0f; out5[3] = 0.18f; out5[4] = 0.0f;
        return;
    }
    out5[0] = e->light_azim;
    out5[1] = e->light_elev;
    out5[2] = e->light_temp;
    out5[3] = e->bloom;
    out5[4] = e->dof;
}

void anydoll_set_gyro(AnyDollEngine *e, float gx, float gy) {
    if (!e) return;
    stocking_lab_set_gravity(&e->stocking_lab, gx, gy);
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_set_gyro(&e->robin_app, gx, gy);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_set_gyro(&e->uni_anim, gx, gy);
    }
}

void anydoll_set_look(AnyDollEngine *e, float yaw_rad, float pitch_rad) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_set_look(&e->robin_app, yaw_rad, pitch_rad);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_set_look(&e->uni_anim, yaw_rad, pitch_rad);
    }
}

void anydoll_set_options(AnyDollEngine *e, int bg_theme, int show_floor, int show_outline,
                         int physics_on, int auto_blink, int look_on) {
    if (!e) return;
    e->bg_theme = bg_theme;
    e->show_floor = show_floor ? 1 : 0;
    e->show_outline = show_outline ? 1 : 0;
    e->physics_on = physics_on ? 1 : 0;
    e->auto_blink = auto_blink ? 1 : 0;
    e->look_on = look_on ? 1 : 0;

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        apply_robin_bg(e);
        if (e->robin_app_ready) {
            e->robin_app.blinks = e->auto_blink;
            e->robin_app.look_cam = e->look_on;
            live_app_set_physics(&e->robin_app, e->physics_on);
            if (!e->look_on && e->robin_app.m) motion_look_at(e->robin_app.m, NULL);
        }
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        if (e->uni_gl) uni_gl_set_background(e->uni_gl, e->bg_theme, e->show_floor, e->show_outline);
        e->uni_anim.physics_enabled = e->physics_on;
        e->uni_anim.auto_blink = e->auto_blink;
        e->uni_anim.look_enabled = e->look_on;
    }
}

AnyDollMode anydoll_mode(const AnyDollEngine *e) {
    return e ? e->mode : ANYDOLL_MODE_NONE;
}

void anydoll_summary(const AnyDollEngine *e, char *buf, size_t cap) {
    if (!buf || !cap) return;
    if (!e || e->mode == ANYDOLL_MODE_NONE) { snprintf(buf, cap, "未加载模型"); return; }
    static const char *const QN[3] = {"1080P", "2K锐清", "极致4K影"};
    const char *qn = QN[(e->quality_level >= 0 && e->quality_level <= 2) ? e->quality_level : 1];
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        snprintf(buf, cap, "ZZZ 原生 (%s) | %d动作 · %u图层",
                 qn, e->n_robin_actions, e->robin_pk.n_materials);
    } else {
        static const char *const FMT[] = {"3D", "Demo", "GLB", "VRM 0.x", "VRM 1.0", "PMX"};
        int f = (int)e->uni_model.format;
        const char *fn = (f >= 0 && f <= 5) ? FMT[f] : "3D";
        if (e->has_vmd && e->uni_anim.vmd_playing) {
            snprintf(buf, cap, "%s (%s · VMD舞蹈)", e->uni_model.title, qn);
        } else {
            snprintf(buf, cap, "%s (%s · %s) | %u图层",
                     e->uni_model.title, fn, qn, e->uni_model.n_materials);
        }
    }
}
