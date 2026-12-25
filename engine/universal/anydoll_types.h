/* anydoll_types.h: Unified C11 data structures for VRM 0.x/1.0, GLB 2.0, PMX 2.0/2.1, and procedural models. */
#ifndef ANYDOLL_TYPES_H
#define ANYDOLL_TYPES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum UniModelFormat {
    UNI_FMT_UNKNOWN = 0,
    UNI_FMT_DEMO    = 1,
    UNI_FMT_GLB     = 2,
    UNI_FMT_VRM0    = 3,
    UNI_FMT_VRM1    = 4,
    UNI_FMT_PMX     = 5
} UniModelFormat;

typedef enum UniHumanBone {
    UNI_H_HIPS = 0,
    UNI_H_SPINE,
    UNI_H_CHEST,
    UNI_H_UPPER_CHEST,
    UNI_H_NECK,
    UNI_H_HEAD,
    UNI_H_LEFT_EYE,
    UNI_H_RIGHT_EYE,
    UNI_H_L_SHOULDER,
    UNI_H_L_UPPER_ARM,
    UNI_H_L_LOWER_ARM,
    UNI_H_L_HAND,
    UNI_H_R_SHOULDER,
    UNI_H_R_UPPER_ARM,
    UNI_H_R_LOWER_ARM,
    UNI_H_R_HAND,
    UNI_H_L_UPPER_LEG,
    UNI_H_L_LOWER_LEG,
    UNI_H_L_FOOT,
    UNI_H_L_TOES,
    UNI_H_R_UPPER_LEG,
    UNI_H_R_LOWER_LEG,
    UNI_H_R_FOOT,
    UNI_H_R_TOES,
    UNI_H_COUNT
} UniHumanBone;

typedef enum UniExprSlot {
    UNI_E_BLINK = 0,
    UNI_E_BLINK_L,
    UNI_E_BLINK_R,
    UNI_E_HAPPY,
    UNI_E_ANGRY,
    UNI_E_SAD,
    UNI_E_RELAXED,
    UNI_E_SURPRISED,
    UNI_E_AA,
    UNI_E_IH,
    UNI_E_OU,
    UNI_E_EE,
    UNI_E_OH,
    UNI_E_COUNT
} UniExprSlot;

typedef enum UniAlphaMode {
    UNI_ALPHA_OPAQUE = 0,
    UNI_ALPHA_MASK   = 1,
    UNI_ALPHA_BLEND  = 2
} UniAlphaMode;

typedef enum UniMood {
    UNI_MOOD_CALM = 0,
    UNI_MOOD_WARM = 1,
    UNI_MOOD_CHEERFUL = 2,
    UNI_MOOD_SERIOUS = 3,
    UNI_MOOD_URGENT = 4,
    UNI_MOOD_CONCERNED = 5,
    UNI_MOOD_SURPRISED = 6,
    UNI_MOOD_COUNT = 7
} UniMood;

typedef struct UniBone {
    char name[96];
    int32_t parent;            /* -1 for root; always < own index after topological sort */
    int32_t orig_node;         /* source node/bone index before topological sorting */
    float rest_t[3];
    float rest_q[4];           /* (w, x, y, z) */
    float rest_s[3];
    float rest_world[16];      /* column-major rest world matrix in normalized model space */
    float rest_world_q[4];     /* world-space rest orientation quaternion (w, x, y, z) */
    float inv_bind[16];        /* inverse bind matrix (or inverse of rest_world) */
    uint8_t has_inv_bind;
    uint8_t is_spring;
    uint8_t pad[2];
} UniBone;

typedef struct UniMorphDelta {
    uint32_t vert;
    float dx, dy, dz;
} UniMorphDelta;

typedef struct UniMorph {
    char name[96];
    uint32_t delta0;
    uint32_t n_deltas;
} UniMorph;

typedef struct UniMaterial {
    char name[96];
    float base_color[4];
    float shade_color[4];
    float emission[3];
    float rim_color[3];
    float rim_power;
    float rim_strength;
    float shading_shift;
    float shading_toony;
    float outline_width;
    float outline_color[3];
    float alpha_cutoff;
    int32_t alpha_mode;
    int32_t double_sided;
    int32_t base_tex;
    int32_t shade_tex;
    int32_t normal_tex;
    int32_t matcap_tex;
    uint8_t is_face;
    uint8_t is_hair;
    uint8_t is_eye;
    uint8_t is_mtoon;
} UniMaterial;

typedef struct UniPrim {
    uint32_t index_start;
    uint32_t index_count;
    int32_t material;
} UniPrim;

typedef struct UniTextureRef {
    char name[256];            /* external relative filename (PMX) or logical label */
    char mime[32];             /* "image/png", "image/jpeg", "image/webp" */
    uint8_t *embedded;         /* owned encoded bytes (from GLB/VRM) */
    size_t embedded_size;
    uint8_t *rgba;             /* optional owned decoded RGBA8 pixels */
    uint32_t width;
    uint32_t height;
    uint8_t is_srgb;
    uint8_t pad[3];
} UniTextureRef;

typedef struct UniSpringNode {
    int32_t bone;
    int32_t child_bone;        /* -1 if leaf */
    float tail_local[3];       /* tail direction in bone local space, length = bone_len */
    float bone_len;
    float stiffness;
    float drag;
    float gravity_power;
    float hit_radius;
    float cur_tail[3];
    float prev_tail[3];
    uint8_t initialized;
    uint8_t pad[3];
} UniSpringNode;

typedef struct UniCollider {
    int32_t bone;
    float offset[3];           /* in bone local space */
    float radius;
} UniCollider;

typedef struct UniModel {
    UniModelFormat format;
    char title[128];

    uint32_t n_verts;
    float *rest_pos;           /* n_verts * 3 */
    float *rest_nrm;           /* n_verts * 3 */
    float *uv;                 /* n_verts * 2 */
    uint16_t *joints;          /* n_verts * 4 */
    float *weights;            /* n_verts * 4 */

    uint32_t n_indices;
    uint32_t *indices;

    uint32_t n_bones;
    UniBone *bones;

    uint32_t n_morphs;
    UniMorph *morphs;
    uint32_t n_morph_deltas;
    UniMorphDelta *morph_deltas;

    uint32_t n_materials;
    UniMaterial *materials;

    uint32_t n_prims;
    UniPrim *prims;

    uint32_t n_textures;
    UniTextureRef *textures;

    /* Humanoid & expression auto-mapping tables (-1 if unmapped). */
    int32_t human_bone[UNI_H_COUNT];
    int32_t expr_morph[UNI_E_COUNT];
    float   expr_weight_scale[UNI_E_COUNT];

    /* Secondary spring-bone dynamics */
    uint32_t n_springs;
    UniSpringNode *springs;
    uint32_t n_colliders;
    UniCollider *colliders;

    /* Normalized bounding info (always +Y up, +Z front, feet at Y=0, height ~1.65m) */
    float norm_scale;
    float norm_offset[3];
    float norm_yaw_rad;
    float bounds_min[3];
    float bounds_max[3];
    float head_y;
    float arm_rest_drop_l;     /* measured rest angle of left arm below horizontal (radians) */
    float arm_rest_drop_r;     /* measured rest angle of right arm below horizontal (radians) */
} UniModel;

typedef struct UniAnimState {
    double time;
    double blink_timer;
    double blink_phase;
    int blink_active;
    int auto_blink;
    int look_enabled;
    int physics_enabled;

    UniMood mood;
    double mood_timer;
    double mood_duration;
    int gesture_kind;          /* 0=none, 1=wave, 2=nod, 3=cheer, 4=shy, 5=think */
    double gesture_timer;
    double gesture_duration;

    float target_look_yaw;     /* radians, [-0.65, 0.65] */
    float target_look_pitch;   /* radians, [-0.40, 0.40] */
    float cur_look_yaw;
    float cur_look_pitch;
    float gyro_x;              /* smoothed phone tilt X */
    float gyro_y;              /* smoothed phone tilt Y */

    uint32_t rng;

    /* Per-frame runtime arrays (sized to model) */
    float *bone_t;             /* n_bones * 3 */
    float *bone_q;             /* n_bones * 4 */
    float *bone_s;             /* n_bones * 3 */
    float *bone_world;         /* n_bones * 16 */
    float *bone_skin;          /* n_bones * 16 */
    float *morph_weights;      /* n_morphs */
    float *morphed_pos;        /* n_verts * 3 */
    float *skinned_pos;        /* n_verts * 3 */
    float *skinned_nrm;        /* n_verts * 3 */
} UniAnimState;

/* Lifecycle & model loaders */
void uni_model_free(UniModel *m);
int  uni_model_finalize(UniModel *m, char *err, size_t errlen);
int  uni_load_glb_vrm_mem(UniModel *m, const uint8_t *buf, size_t len, char *err, size_t errlen);
int  uni_load_glb_vrm_file(UniModel *m, const char *path, char *err, size_t errlen);
int  uni_load_pmx_mem(UniModel *m, const uint8_t *buf, size_t len, char *err, size_t errlen);
int  uni_load_pmx_file(UniModel *m, const char *path, char *err, size_t errlen);
int  uni_build_demo_mascot(UniModel *m, char *err, size_t errlen);

/* Animation, retargeting, skinning & spring physics */
int  uni_anim_init(UniAnimState *st, const UniModel *m);
void uni_anim_free(UniAnimState *st);
void uni_anim_reset_springs(UniModel *m, const UniAnimState *st);
void uni_anim_trigger_mood(UniAnimState *st, UniMood mood, double duration_s);
void uni_anim_trigger_gesture(UniAnimState *st, int gesture_kind, double duration_s);
void uni_anim_set_look(UniAnimState *st, float yaw_rad, float pitch_rad);
void uni_anim_set_gyro(UniAnimState *st, float gx, float gy);
void uni_anim_step(UniAnimState *st, UniModel *m, double dt);

void uni_spring_autodetect(UniModel *m);
void uni_spring_step(UniModel *m, UniAnimState *st, double dt);

#ifdef __cplusplus
}
#endif
#endif /* ANYDOLL_TYPES_H */
