/* uni_spring.c: Universal Verlet spring-bone physics (hair, skirt, ribbon, cape, tail) + auto-detection. */
#include "anydoll_types.h"
#include "uni_math.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int ci_has(const char *h, const char *n) {
    if (!h || !n || !n[0]) return 0;
    size_t nl = strlen(n);
    for (; *h; h++) {
        size_t i = 0;
        while (i < nl && h[i] && tolower((unsigned char)h[i]) == tolower((unsigned char)n[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static int is_human_bone(const UniModel *m, int b) {
    for (int i = 0; i < UNI_H_COUNT; i++) if (m->human_bone[i] == b) return 1;
    return 0;
}

static int name_looks_dynamic(const char *n) {
    static const char *const KW[] = {
        "hair", "bang", "ponytail", "twin", "braid", "ahoge", "skirt", "dress", "ribbon",
        "cape", "cloak", "mantle", "tail", "sleeve", "tie", "scarf", "wing", "ear", "cloth",
        "bust", "breast", "coat", "frill", "bow", "tassel", "cord",
        "髪", "ヘア", "前髪", "後ろ髪", "ツイン", "もみあげ", "スカート", "リボン",
        "マント", "尻尾", "しっぽ", "袖", "ネクタイ", "マフラー", "耳", "羽", "翼", "裙", "发", "飘",
        NULL
    };
    for (int i = 0; KW[i]; i++) if (ci_has(n, KW[i]) || strstr(n, KW[i])) return 1;
    return 0;
}

static void add_default_collider(UniModel *m, uint32_t *cap, int bone, float ox, float oy, float oz, float rad) {
    if (bone < 0) return;
    if (m->n_colliders >= *cap) {
        uint32_t nc = *cap ? (*cap * 2) : 16;
        UniCollider *p = realloc(m->colliders, nc * sizeof(UniCollider));
        if (!p) return;
        m->colliders = p; *cap = nc;
    }
    UniCollider *c = &m->colliders[m->n_colliders++];
    c->bone = bone;
    c->offset[0] = ox; c->offset[1] = oy; c->offset[2] = oz;
    c->radius = rad;
}

void uni_spring_autodetect(UniModel *m) {
    if (!m || m->n_bones == 0) return;

    /* 1. If model didn't provide explicit VRM/PMX spring chains, heuristically detect hair/skirt/ribbon chains */
    if (m->n_springs == 0) {
        uint32_t cap = 0;
        for (uint32_t b = 0; b < m->n_bones; b++) {
            if (is_human_bone(m, (int)b)) continue;
            int dyn = name_looks_dynamic(m->bones[b].name);
            /* Also propagate to children of already-marked spring bones */
            if (!dyn && m->bones[b].parent >= 0 && m->bones[m->bones[b].parent].is_spring) dyn = 1;
            if (!dyn) continue;
            if (m->n_springs >= cap) {
                uint32_t nc = cap ? cap * 2 : 32;
                UniSpringNode *p = realloc(m->springs, nc * sizeof(UniSpringNode));
                if (!p) break;
                m->springs = p; cap = nc;
            }
            m->bones[b].is_spring = 1;
            UniSpringNode *sn = &m->springs[m->n_springs++];
            memset(sn, 0, sizeof *sn);
            sn->bone = (int32_t)b;
            sn->child_bone = -1;
            int is_skirt = ci_has(m->bones[b].name, "skirt") || strstr(m->bones[b].name, "スカート") || strstr(m->bones[b].name, "裙");
            sn->stiffness     = is_skirt ? 1.15f : 0.72f;
            sn->drag          = is_skirt ? 0.35f : 0.28f;
            sn->gravity_power = is_skirt ? 0.35f : 0.28f;
            sn->hit_radius    = is_skirt ? 0.025f : 0.018f;
        }
    }

    /* 2. Compute local tail vector & WORLD-SPACE bone_len (in meters!) for every spring node */
    for (uint32_t i = 0; i < m->n_springs; i++) {
        UniSpringNode *sn = &m->springs[i];
        int b = sn->bone;
        if (b < 0 || (uint32_t)b >= m->n_bones) continue;
        m->bones[b].is_spring = 1;
        int child = -1;
        for (uint32_t c = (uint32_t)b + 1; c < m->n_bones; c++) {
            if (m->bones[c].parent == b) { child = (int)c; break; }
        }
        sn->child_bone = child;
        const float *rw = m->bones[b].rest_world;
        float head_w[3] = { rw[12], rw[13], rw[14] };
        float binv[16];
        um_m4_inv(binv, rw);

        float world_len = 0.0f;
        if (child >= 0) {
            const float *cw = m->bones[child].rest_world;
            float dw[3] = { cw[12] - head_w[0], cw[13] - head_w[1], cw[14] - head_w[2] };
            world_len = um_v3_len(dw);
            if (world_len >= 0.008f) {
                um_m4_vec(sn->tail_local, binv, dw);
                sn->bone_len = world_len;
            }
        }
        if (world_len < 0.008f) {
            /* Leaf or zero-length bone: extend 0.06m downward in world space mapped into bone local space */
            float down_w[3] = { 0.0f, -0.06f, 0.0f };
            um_m4_vec(sn->tail_local, binv, down_w);
            sn->bone_len = 0.06f;
        }
        sn->initialized = 0;
    }

    /* 3. Add sensible body & limb capsule-approximated colliders if none were provided by VRM
     *    (inspired by three-vrm VRMSpringBoneCollider & KawaiiPhysics CapsuleLimits) */
    if (m->n_colliders == 0 && m->n_springs > 0) {
        uint32_t cap = 0;
        add_default_collider(m, &cap, m->human_bone[UNI_H_HEAD],  0.0f, 0.07f, 0.0f, 0.105f);
        add_default_collider(m, &cap, m->human_bone[UNI_H_NECK],  0.0f, 0.02f, 0.0f, 0.065f);
        add_default_collider(m, &cap, m->human_bone[UNI_H_CHEST], 0.0f, 0.04f, 0.0f, 0.125f);
        add_default_collider(m, &cap, m->human_bone[UNI_H_SPINE], 0.0f, 0.02f, 0.0f, 0.110f);
        add_default_collider(m, &cap, m->human_bone[UNI_H_HIPS],  0.0f, 0.00f, 0.0f, 0.125f);
        /* Multi-sphere capsule approximation along both thighs for skirt anti-clipping */
        int legs[2][2] = {
            { m->human_bone[UNI_H_L_UPPER_LEG], m->human_bone[UNI_H_L_LOWER_LEG] },
            { m->human_bone[UNI_H_R_UPPER_LEG], m->human_bone[UNI_H_R_LOWER_LEG] }
        };
        for (int s = 0; s < 2; s++) {
            int bu = legs[s][0], bl = legs[s][1];
            if (bu < 0) continue;
            if (bl >= 0) {
                float uinv[16];
                um_m4_inv(uinv, m->bones[bu].rest_world);
                float kw[3] = { m->bones[bl].rest_world[12], m->bones[bl].rest_world[13], m->bones[bl].rest_world[14] };
                float kl[3];
                um_m4_pt(kl, uinv, kw);
                static const float FRAC[3] = { 0.25f, 0.55f, 0.85f };
                static const float RAD[3]  = { 0.078f, 0.070f, 0.060f };
                for (int k = 0; k < 3; k++) {
                    add_default_collider(m, &cap, bu, kl[0]*FRAC[k], kl[1]*FRAC[k], kl[2]*FRAC[k], RAD[k]);
                }
            } else {
                add_default_collider(m, &cap, bu, 0.0f, -0.10f, 0.0f, 0.075f);
                add_default_collider(m, &cap, bu, 0.0f, -0.24f, 0.0f, 0.066f);
            }
        }
    }
    /* 4. Sort spring nodes by ascending topological bone index so parents always update before children */
    if (m->n_springs > 1) {
        for (uint32_t i = 1; i < m->n_springs; i++) {
            UniSpringNode key = m->springs[i];
            int32_t j = (int32_t)i - 1;
            while (j >= 0 && m->springs[j].bone > key.bone) {
                m->springs[j + 1] = m->springs[j];
                j--;
            }
            m->springs[j + 1] = key;
        }
    }

    /* 5. Classify each spring bone into isolated HAIR (1) vs CLOTH (2) groups, propagating down chains */
    uint8_t *bgrp = calloc(m->n_bones, 1);
    if (bgrp) {
        for (uint32_t i = 0; i < m->n_springs; i++) {
            UniSpringNode *sn = &m->springs[i];
            int b = sn->bone;
            if (b < 0 || (uint32_t)b >= m->n_bones) continue;
            const char *nm = m->bones[b].name;
            uint8_t g = 0;
            if (ci_has(nm, "hair") || ci_has(nm, "bang") || ci_has(nm, "pony") || ci_has(nm, "twin") ||
                ci_has(nm, "braid") || ci_has(nm, "ahoge") || ci_has(nm, "wing") || ci_has(nm, "ear") ||
                strstr(nm, "髪") || strstr(nm, "髮") || strstr(nm, "发") || strstr(nm, "ヘア") ||
                strstr(nm, "前髪") || strstr(nm, "後髪") || strstr(nm, "後ろ髪") || strstr(nm, "ツイン") ||
                strstr(nm, "もみあげ") || strstr(nm, "耳") || strstr(nm, "羽") || strstr(nm, "翼")) {
                g = 1;
            } else if (ci_has(nm, "skirt") || ci_has(nm, "dress") || ci_has(nm, "ribbon") || ci_has(nm, "sleeve") ||
                       ci_has(nm, "cape") || ci_has(nm, "cloak") || ci_has(nm, "cloth") || ci_has(nm, "coat") ||
                       ci_has(nm, "frill") || ci_has(nm, "bow") || ci_has(nm, "belt") || ci_has(nm, "tie") ||
                       ci_has(nm, "scarf") || ci_has(nm, "tassel") || ci_has(nm, "tail") ||
                       strstr(nm, "スカート") || strstr(nm, "リボン") || strstr(nm, "袖") || strstr(nm, "裙") ||
                       strstr(nm, "衣") || strstr(nm, "带") || strstr(nm, "帶") || strstr(nm, "飘") || strstr(nm, "尾")) {
                g = 2;
            }
            if (g == 0) {
                int p = m->bones[b].parent;
                if (p >= 0 && (uint32_t)p < m->n_bones && bgrp[p] != 0) g = bgrp[p];
            }
            if (g == 0) {
                /* Fallback by vertical height: above chest = hair, below chest = cloth/skirt */
                float hy = m->bones[b].rest_world[13];
                float chest_y = m->head_y > 0.2f ? (m->head_y - 0.22f) : 1.25f;
                g = (hy >= chest_y) ? 1 : 2;
            }
            bgrp[b] = g;
            sn->group = g;
        }
        free(bgrp);
    }
}

void uni_anim_reset_springs(UniModel *m, const UniAnimState *st) {
    if (!m || !st) return;
    for (uint32_t i = 0; i < m->n_springs; i++) {
        m->springs[i].initialized = 0;
    }
}

void uni_spring_step(UniModel *m, UniAnimState *st, double dt) {
    if (!m || !st || m->n_springs == 0) return;
    float fdt = (float)(dt > 0.033 ? 0.033 : (dt < 0.001 ? 0.001 : dt));

    /* Gentle ambient breeze + phone gyro gravity deflection + interactive touch swipe impulse! */
    float t = (float)st->time;
    float wind_x = sinf(t * 1.45f) * 0.16f + cosf(t * 2.9f) * 0.05f + st->gyro_x * 1.2f + st->spring_impulse[0];
    float wind_y = st->spring_impulse[1];
    float wind_z = cosf(t * 1.10f) * 0.09f + st->gyro_y * 0.7f + st->spring_impulse[2];
    float imp_decay = expf(-fdt * 6.5f);
    st->spring_impulse[0] *= imp_decay;
    st->spring_impulse[1] *= imp_decay;
    st->spring_impulse[2] *= imp_decay;

    /* Precompute collider world positions */
    float col_pos[64][3];
    float col_rad[64];
    uint32_t nc = m->n_colliders < 64 ? m->n_colliders : 64;
    for (uint32_t c = 0; c < nc; c++) {
        int cb = m->colliders[c].bone;
        if (cb >= 0 && (uint32_t)cb < m->n_bones) {
            um_m4_pt(col_pos[c], st->bone_world + 16*cb, m->colliders[c].offset);
            col_rad[c] = m->colliders[c].radius;
        } else {
            col_rad[c] = 0.0f;
        }
    }

    for (uint32_t i = 0; i < m->n_springs; i++) {
        UniSpringNode *sn = &m->springs[i];
        int b = sn->bone;
        if (b < 0 || (uint32_t)b >= m->n_bones) continue;

        /* Parent world matrix (guaranteed already updated because springs are topologically sorted!) */
        int p = m->bones[b].parent;
        float rest_mat[16];
        float loc_rest[16];
        um_m4_trs(loc_rest, m->bones[b].rest_t, m->bones[b].rest_q, m->bones[b].rest_s);
        if (p >= 0 && (uint32_t)p < m->n_bones) {
            um_m4_mul(rest_mat, st->bone_world + 16*p, loc_rest);
        } else {
            memcpy(rest_mat, loc_rest, 64);
        }

        float head[3] = {rest_mat[12], rest_mat[13], rest_mat[14]};
        float rest_tail[3];
        um_m4_pt(rest_tail, rest_mat, sn->tail_local);

        if (!sn->initialized) {
            memcpy(sn->cur_tail, rest_tail, 12);
            memcpy(sn->prev_tail, rest_tail, 12);
            sn->initialized = 1;
            memcpy(st->bone_world + 16*b, rest_mat, 64);
            continue;
        }

        /* Verlet integration: inertia + clamped spring pull toward rest tail + gravity/wind */
        float drag = um_clampf(sn->drag, 0.18f, 0.92f);
        float stiff = um_clampf(sn->stiffness, 0.15f, 3.0f);
        float stiff_k = um_clampf(stiff * fdt * 12.0f, 0.01f, 0.45f);
        float vx = (sn->cur_tail[0] - sn->prev_tail[0]) * (1.0f - drag);
        float vy = (sn->cur_tail[1] - sn->prev_tail[1]) * (1.0f - drag);
        float vz = (sn->cur_tail[2] - sn->prev_tail[2]) * (1.0f - drag);

        float next[3];
        next[0] = sn->cur_tail[0] + vx + (rest_tail[0] - sn->cur_tail[0]) * stiff_k + wind_x * sn->gravity_power * fdt * fdt;
        next[1] = sn->cur_tail[1] + vy + (rest_tail[1] - sn->cur_tail[1]) * stiff_k + (wind_y - 2.2f) * sn->gravity_power * fdt * fdt;
        next[2] = sn->cur_tail[2] + vz + (rest_tail[2] - sn->cur_tail[2]) * stiff_k + wind_z * sn->gravity_power * fdt * fdt;

        /* Distance constraint to bone head */
        float rest_dir[3] = {rest_tail[0]-head[0], rest_tail[1]-head[1], rest_tail[2]-head[2]};
        float rlen = um_v3_norm(rest_dir);
        if (rlen < 1e-6f) { rest_dir[0] = 0.0f; rest_dir[1] = -1.0f; rest_dir[2] = 0.0f; }

        float dir[3] = {next[0]-head[0], next[1]-head[1], next[2]-head[2]};
        if (um_v3_norm(dir) < 1e-6f) {
            memcpy(dir, rest_dir, 12);
        }
        next[0] = head[0] + dir[0] * sn->bone_len;
        next[1] = head[1] + dir[1] * sn->bone_len;
        next[2] = head[2] + dir[2] * sn->bone_len;

        /* Push out of body sphere colliders */
        for (uint32_t c = 0; c < nc; c++) {
            if (col_rad[c] <= 0.0f) continue;
            float r = col_rad[c] + sn->hit_radius;
            float diff[3] = {next[0]-col_pos[c][0], next[1]-col_pos[c][1], next[2]-col_pos[c][2]};
            float d2 = um_v3_dot(diff, diff);
            if (d2 < r * r && d2 > 1e-10f) {
                float d = sqrtf(d2);
                float push = r / d;
                next[0] = col_pos[c][0] + diff[0] * push;
                next[1] = col_pos[c][1] + diff[1] * push;
                next[2] = col_pos[c][2] + diff[2] * push;
                dir[0] = next[0]-head[0]; dir[1] = next[1]-head[1]; dir[2] = next[2]-head[2];
                if (um_v3_norm(dir) > 1e-6f) {
                    next[0] = head[0] + dir[0] * sn->bone_len;
                    next[1] = head[1] + dir[1] * sn->bone_len;
                    next[2] = head[2] + dir[2] * sn->bone_len;
                }
            }
        }

        /* Cone-angle clamp (~22 deg max deflection from rest_dir) prevents skirt/hair folding or spikes */
        float cur_dir[3] = {next[0]-head[0], next[1]-head[1], next[2]-head[2]};
        if (um_v3_norm(cur_dir) > 1e-6f) {
            const float max_cos = 0.927f; /* cos(22 deg) */
            const float max_sin = 0.375f; /* sin(22 deg) */
            float dot = um_v3_dot(rest_dir, cur_dir);
            if (dot < max_cos) {
                float perp[3] = {
                    cur_dir[0] - rest_dir[0] * dot,
                    cur_dir[1] - rest_dir[1] * dot,
                    cur_dir[2] - rest_dir[2] * dot
                };
                if (um_v3_norm(perp) > 1e-6f) {
                    cur_dir[0] = rest_dir[0] * max_cos + perp[0] * max_sin;
                    cur_dir[1] = rest_dir[1] * max_cos + perp[1] * max_sin;
                    cur_dir[2] = rest_dir[2] * max_cos + perp[2] * max_sin;
                    um_v3_norm(cur_dir);
                } else {
                    memcpy(cur_dir, rest_dir, 12);
                }
                next[0] = head[0] + cur_dir[0] * sn->bone_len;
                next[1] = head[1] + cur_dir[1] * sn->bone_len;
                next[2] = head[2] + cur_dir[2] * sn->bone_len;
            }
        } else {
            memcpy(cur_dir, rest_dir, 12);
        }

        memcpy(sn->prev_tail, sn->cur_tail, 12);
        memcpy(sn->cur_tail, next, 12);

        /* Rotate bone from rest_dir -> cur_dir while preserving exact world scale of rest_mat (critical for PMX!) */
        float q_delta_w[4];
        um_q_from_to(q_delta_w, rest_dir, cur_dir);

        float q_rest_w[4], q_new_w[4], rot_m[16];
        um_m4_to_quat(q_rest_w, rest_mat);
        um_q_mul(q_new_w, q_delta_w, q_rest_w);
        um_q_norm(q_new_w);

        float ws[3] = {
            um_v3_len(rest_mat + 0),
            um_v3_len(rest_mat + 4),
            um_v3_len(rest_mat + 8)
        };
        if (ws[0] < 1e-6f) ws[0] = 1.0f;
        if (ws[1] < 1e-6f) ws[1] = 1.0f;
        if (ws[2] < 1e-6f) ws[2] = 1.0f;
        um_m4_trs(rot_m, head, q_new_w, ws);
        memcpy(st->bone_world + 16*b, rot_m, 64);

        /* Recompute any non-spring descendant bones of this spring bone */
        for (uint32_t d = (uint32_t)b + 1; d < m->n_bones; d++) {
            if (m->bones[d].parent == b && !m->bones[d].is_spring) {
                float dloc[16];
                um_m4_trs(dloc, st->bone_t + 3*d, st->bone_q + 4*d, st->bone_s + 3*d);
                um_m4_mul(st->bone_world + 16*d, st->bone_world + 16*b, dloc);
            }
        }
    }
}

void uni_spring_grab_world(UniModel *m, const float world_pt[3], const float world_delta[3], float radius) {
    if (!m || !world_pt || !world_delta || m->n_springs == 0) return;
    float r = radius > 0.05f ? radius : 0.24f;
    float r2 = r * r;
    float inv2s2 = 1.0f / (2.0f * (r * 0.45f) * (r * 0.45f));
    float dmag = sqrtf(world_delta[0]*world_delta[0] + world_delta[1]*world_delta[1] + world_delta[2]*world_delta[2]);
    if (dmag < 1e-5f) return;

    /* Pass 1: Lock onto the single closest physics group (HAIR=1 vs CLOTH=2) under the finger */
    uint8_t target_grp = 0;
    float best_d2 = r2;
    for (uint32_t i = 0; i < m->n_springs; i++) {
        const UniSpringNode *sn = &m->springs[i];
        if (!sn->initialized) continue;
        float dx = sn->cur_tail[0] - world_pt[0];
        float dy = sn->cur_tail[1] - world_pt[1];
        float dz = sn->cur_tail[2] - world_pt[2];
        float d2 = dx*dx + dy*dy + dz*dz;
        if (d2 < best_d2) {
            best_d2 = d2;
            target_grp = sn->group;
        }
    }
    if (target_grp == 0) return;

    /* Pass 2: Pull ONLY springs belonging to target_grp (zero cross-talk between hair, cloth & body) */
    for (uint32_t i = 0; i < m->n_springs; i++) {
        UniSpringNode *sn = &m->springs[i];
        if (!sn->initialized || sn->group != target_grp) continue;
        float dx = sn->cur_tail[0] - world_pt[0];
        float dy = sn->cur_tail[1] - world_pt[1];
        float dz = sn->cur_tail[2] - world_pt[2];
        float d2 = dx*dx + dy*dy + dz*dz;
        if (d2 < r2) {
            float w = expf(-d2 * inv2s2);
            float max_step = fmaxf(sn->bone_len * 0.30f, 0.012f);
            float sc = (dmag * w > max_step) ? (max_step / dmag) : w;
            sn->cur_tail[0] += world_delta[0] * sc;
            sn->cur_tail[1] += world_delta[1] * sc;
            sn->cur_tail[2] += world_delta[2] * sc;
            sn->prev_tail[0] += world_delta[0] * sc * 0.45f;
            sn->prev_tail[1] += world_delta[1] * sc * 0.45f;
            sn->prev_tail[2] += world_delta[2] * sc * 0.45f;
        }
    }
}
