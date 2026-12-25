/* pmx_loader.c: Pure-C11 zero-dependency MMD PMX 2.0 / 2.1 binary loader (UTF-16LE & UTF-8). */
#include "anydoll_types.h"
#include "uni_math.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_err(char *err, size_t n, const char *msg) {
    if (err && n) snprintf(err, n, "%s", msg ? msg : "");
}

typedef struct PmxReader {
    const uint8_t *p;
    size_t len;
    size_t pos;
    int err;
    uint8_t encoding; /* 0 = UTF-16LE, 1 = UTF-8 */
    uint8_t add_uv;
    uint8_t v_sz, t_sz, m_sz, b_sz, mo_sz, r_sz;
} PmxReader;

static int r_ok(const PmxReader *r, size_t n) { return !r->err && n <= r->len - r->pos; }

static uint8_t r_u8(PmxReader *r) {
    if (!r_ok(r, 1)) { r->err = 1; return 0; }
    return r->p[r->pos++];
}

static uint16_t r_u16(PmxReader *r) {
    if (!r_ok(r, 2)) { r->err = 1; return 0; }
    uint16_t v; memcpy(&v, r->p + r->pos, 2); r->pos += 2; return v;
}

static int32_t r_i32(PmxReader *r) {
    if (!r_ok(r, 4)) { r->err = 1; return 0; }
    int32_t v; memcpy(&v, r->p + r->pos, 4); r->pos += 4; return v;
}

static uint32_t r_u32(PmxReader *r) {
    if (!r_ok(r, 4)) { r->err = 1; return 0; }
    uint32_t v; memcpy(&v, r->p + r->pos, 4); r->pos += 4; return v;
}

static float r_f32(PmxReader *r) {
    if (!r_ok(r, 4)) { r->err = 1; return 0.0f; }
    float v; memcpy(&v, r->p + r->pos, 4); r->pos += 4; return v;
}

static void r_skip(PmxReader *r, size_t n) {
    if (!r_ok(r, n)) { r->err = 1; return; }
    r->pos += n;
}

static uint32_t r_vidx(PmxReader *r) {
    if (r->v_sz == 1) return r_u8(r);
    if (r->v_sz == 2) return r_u16(r);
    if (r->v_sz == 4) return r_u32(r);
    r->err = 1; return 0;
}

static int32_t r_sidx(PmxReader *r, uint8_t sz) {
    if (sz == 1) { int8_t v = (int8_t)r_u8(r); return (int32_t)v; }
    if (sz == 2) { int16_t v = (int16_t)r_u16(r); return (int32_t)v; }
    if (sz == 4) return r_i32(r);
    r->err = 1; return -1;
}

/* Read PMX text buffer (UTF-16LE or UTF-8) and convert cleanly into UTF-8 C string */
static void r_text(PmxReader *r, char *dst, size_t cap) {
    if (dst && cap) dst[0] = '\0';
    int32_t blen = r_i32(r);
    if (blen < 0 || !r_ok(r, (size_t)blen)) { r->err = 1; return; }
    const uint8_t *src = r->p + r->pos;
    r->pos += (size_t)blen;
    if (!dst || cap == 0 || blen == 0) return;

    if (r->encoding == 1) {
        size_t cp = (size_t)blen < cap - 1 ? (size_t)blen : cap - 1;
        memcpy(dst, src, cp);
        dst[cp] = '\0';
    } else {
        /* UTF-16LE -> UTF-8 */
        size_t o = 0;
        for (size_t i = 0; i + 1 < (size_t)blen && o + 4 < cap; i += 2) {
            uint32_t u = (uint32_t)src[i] | ((uint32_t)src[i + 1] << 8);
            if (u >= 0xD800 && u <= 0xDBFF && i + 3 < (size_t)blen) {
                uint32_t lo = (uint32_t)src[i + 2] | ((uint32_t)src[i + 3] << 8);
                if (lo >= 0xDC00 && lo <= 0xDFFF) {
                    u = 0x10000u + (((u - 0xD800u) << 10) | (lo - 0xDC00u));
                    i += 2;
                }
            }
            if (u < 0x80) {
                dst[o++] = (char)u;
            } else if (u < 0x800) {
                dst[o++] = (char)(0xC0 | (u >> 6));
                dst[o++] = (char)(0x80 | (u & 0x3F));
            } else if (u < 0x10000) {
                dst[o++] = (char)(0xE0 | (u >> 12));
                dst[o++] = (char)(0x80 | ((u >> 6) & 0x3F));
                dst[o++] = (char)(0x80 | (u & 0x3F));
            } else {
                dst[o++] = (char)(0xF0 | (u >> 18));
                dst[o++] = (char)(0x80 | ((u >> 12) & 0x3F));
                dst[o++] = (char)(0x80 | ((u >> 6) & 0x3F));
                dst[o++] = (char)(0x80 | (u & 0x3F));
            }
        }
        dst[o] = '\0';
    }
}

static void normalize_slashes(char *s) {
    for (; *s; s++) if (*s == '\\') *s = '/';
}

int uni_load_pmx_mem(UniModel *m, const uint8_t *buf, size_t len, char *err, size_t errlen) {
    memset(m, 0, sizeof *m);
    for (int i = 0; i < UNI_H_COUNT; i++) m->human_bone[i] = -1;
    for (int i = 0; i < UNI_E_COUNT; i++) { m->expr_morph[i] = -1; m->expr_weight_scale[i] = 1.0f; }

    if (!buf || len < 16 || memcmp(buf, "PMX ", 4) != 0) {
        set_err(err, errlen, "not a valid MMD PMX file");
        return -1;
    }

    PmxReader r;
    memset(&r, 0, sizeof r);
    r.p = buf; r.len = len; r.pos = 4;
    float ver = r_f32(&r);
    if (ver < 1.99f || ver > 2.2f) {
        set_err(err, errlen, "unsupported PMX version");
        return -1;
    }
    uint8_t gcnt = r_u8(&r);
    if (gcnt < 8 || !r_ok(&r, gcnt)) { set_err(err, errlen, "invalid PMX globals"); return -1; }
    r.encoding = r_u8(&r);
    r.add_uv   = r_u8(&r);
    r.v_sz     = r_u8(&r);
    r.t_sz     = r_u8(&r);
    r.m_sz     = r_u8(&r);
    r.b_sz     = r_u8(&r);
    r.mo_sz    = r_u8(&r);
    r.r_sz     = r_u8(&r);
    if (gcnt > 8) r_skip(&r, gcnt - 8);

    m->format = UNI_FMT_PMX;
    char name_jp[128] = "", name_en[128] = "", tmp_txt[16];
    r_text(&r, name_jp, sizeof name_jp);
    r_text(&r, name_en, sizeof name_en);
    r_text(&r, tmp_txt, sizeof tmp_txt); /* comment JP */
    r_text(&r, tmp_txt, sizeof tmp_txt); /* comment EN */
    snprintf(m->title, sizeof m->title, "%s", name_jp[0] ? name_jp : (name_en[0] ? name_en : "PMX Avatar"));

    /* 1. Vertices (convert PMX left-handed +X,-Z front to right-handed +X,+Z front via Z = -Z) */
    int32_t nv = r_i32(&r);
    if (r.err || nv <= 0 || nv > 2000000) { set_err(err, errlen, "invalid PMX vertex count"); return -1; }
    m->n_verts  = (uint32_t)nv;
    m->rest_pos = calloc((size_t)nv * 3, sizeof(float));
    m->rest_nrm = calloc((size_t)nv * 3, sizeof(float));
    m->uv       = calloc((size_t)nv * 2, sizeof(float));
    m->joints   = calloc((size_t)nv * 4, sizeof(uint16_t));
    m->weights  = calloc((size_t)nv * 4, sizeof(float));
    /* Store raw signed PMX bone indices before topological remap */
    int32_t *raw_joints = malloc((size_t)nv * 4 * sizeof(int32_t));
    if (!m->rest_pos || !m->rest_nrm || !m->uv || !m->joints || !m->weights || !raw_joints) {
        free(raw_joints); uni_model_free(m); set_err(err, errlen, "OOM PMX vertices"); return -1;
    }

    for (int32_t v = 0; v < nv && !r.err; v++) {
        float px = r_f32(&r), py = r_f32(&r), pz = r_f32(&r);
        float nx = r_f32(&r), ny = r_f32(&r), nz = r_f32(&r);
        float u0 = r_f32(&r), v0 = r_f32(&r);
        m->rest_pos[3*(size_t)v]     =  px;
        m->rest_pos[3*(size_t)v + 1] =  py;
        m->rest_pos[3*(size_t)v + 2] = -pz; /* Z-flip to right-handed +Z front */
        m->rest_nrm[3*(size_t)v]     =  nx;
        m->rest_nrm[3*(size_t)v + 1] =  ny;
        m->rest_nrm[3*(size_t)v + 2] = -nz;
        m->uv[2*(size_t)v]           =  u0;
        m->uv[2*(size_t)v + 1]       =  v0;
        if (r.add_uv > 0) r_skip(&r, (size_t)r.add_uv * 16);

        uint8_t wtype = r_u8(&r);
        int32_t *rj = raw_joints + 4*(size_t)v;
        float   *rw = m->weights + 4*(size_t)v;
        rj[0] = rj[1] = rj[2] = rj[3] = -1;
        rw[0] = rw[1] = rw[2] = rw[3] = 0.0f;

        if (wtype == 0) { /* BDEF1 */
            rj[0] = r_sidx(&r, r.b_sz);
            rw[0] = 1.0f;
        } else if (wtype == 1) { /* BDEF2 */
            rj[0] = r_sidx(&r, r.b_sz);
            rj[1] = r_sidx(&r, r.b_sz);
            float w0 = um_clampf(r_f32(&r), 0.0f, 1.0f);
            rw[0] = w0; rw[1] = 1.0f - w0;
        } else if (wtype == 2 || wtype == 4) { /* BDEF4 or QDEF */
            for (int k = 0; k < 4; k++) rj[k] = r_sidx(&r, r.b_sz);
            for (int k = 0; k < 4; k++) rw[k] = r_f32(&r);
        } else if (wtype == 3) { /* SDEF */
            rj[0] = r_sidx(&r, r.b_sz);
            rj[1] = r_sidx(&r, r.b_sz);
            float w0 = um_clampf(r_f32(&r), 0.0f, 1.0f);
            rw[0] = w0; rw[1] = 1.0f - w0;
            r_skip(&r, 36); /* C, R0, R1 */
        } else {
            r.err = 1; break;
        }
        (void)r_f32(&r); /* edge scale */
    }
    if (r.err) { free(raw_joints); uni_model_free(m); set_err(err, errlen, "PMX vertex parse error"); return -1; }

    /* 2. Indices (swap winding (i0, i2, i1) because of Z flip!) */
    int32_t ni = r_i32(&r);
    if (r.err || ni <= 0 || (ni % 3) != 0 || ni > 12000000) {
        free(raw_joints); uni_model_free(m); set_err(err, errlen, "invalid PMX index count"); return -1;
    }
    m->n_indices = (uint32_t)ni;
    m->indices = malloc((size_t)ni * sizeof(uint32_t));
    if (!m->indices) { free(raw_joints); uni_model_free(m); set_err(err, errlen, "OOM PMX indices"); return -1; }
    for (int32_t i = 0; i < ni && !r.err; i += 3) {
        uint32_t a = r_vidx(&r), b = r_vidx(&r), c = r_vidx(&r);
        m->indices[i]     = a < (uint32_t)nv ? a : 0;
        m->indices[i + 1] = c < (uint32_t)nv ? c : 0;
        m->indices[i + 2] = b < (uint32_t)nv ? b : 0;
    }

    /* 3. Texture List */
    int32_t nt = r_i32(&r);
    if (r.err || nt < 0 || nt > 4096) { free(raw_joints); uni_model_free(m); set_err(err, errlen, "invalid PMX textures"); return -1; }
    if (nt > 0) {
        m->textures = calloc((size_t)nt, sizeof(UniTextureRef));
        if (!m->textures) { free(raw_joints); uni_model_free(m); set_err(err, errlen, "OOM PMX textures"); return -1; }
        m->n_textures = (uint32_t)nt;
        for (int32_t i = 0; i < nt && !r.err; i++) {
            r_text(&r, m->textures[i].name, sizeof m->textures[i].name);
            normalize_slashes(m->textures[i].name);
            m->textures[i].is_srgb = 1;
        }
    }

    /* 4. Materials & Submesh Primitives */
    int32_t nm = r_i32(&r);
    if (r.err || nm <= 0 || nm > 2048) { free(raw_joints); uni_model_free(m); set_err(err, errlen, "invalid PMX materials"); return -1; }
    m->materials = calloc((size_t)nm, sizeof(UniMaterial));
    m->prims     = calloc((size_t)nm, sizeof(UniPrim));
    if (!m->materials || !m->prims) { free(raw_joints); uni_model_free(m); set_err(err, errlen, "OOM PMX materials"); return -1; }
    m->n_materials = (uint32_t)nm;
    m->n_prims = (uint32_t)nm;

    uint32_t cur_idx = 0;
    for (int32_t i = 0; i < nm && !r.err; i++) {
        UniMaterial *mt = &m->materials[i];
        char mjp[96] = "", men[96] = "", mmemo[16] = "";
        r_text(&r, mjp, sizeof mjp);
        r_text(&r, men, sizeof men);
        snprintf(mt->name, sizeof mt->name, "%s", mjp[0] ? mjp : (men[0] ? men : "Mat"));

        for (int k = 0; k < 4; k++) mt->base_color[k] = r_f32(&r);
        r_skip(&r, 16); /* specular RGB + power */
        float amb[3];
        for (int k = 0; k < 3; k++) amb[k] = r_f32(&r);
        mt->shade_color[0] = um_clampf(mt->base_color[0] * (0.55f + 0.45f * amb[0]), 0.0f, 1.0f);
        mt->shade_color[1] = um_clampf(mt->base_color[1] * (0.55f + 0.45f * amb[1]), 0.0f, 1.0f);
        mt->shade_color[2] = um_clampf(mt->base_color[2] * (0.55f + 0.45f * amb[2]), 0.0f, 1.0f);
        mt->shade_color[3] = mt->base_color[3];

        uint8_t flags = r_u8(&r);
        mt->double_sided = (flags & 0x01) != 0;
        float ec[4];
        for (int k = 0; k < 4; k++) ec[k] = r_f32(&r);
        float esize = r_f32(&r);
        if ((flags & 0x10) && esize > 0.0f) {
            mt->outline_width = um_clampf(esize * 0.0020f, 0.0005f, 0.0045f);
            mt->outline_color[0] = ec[0]; mt->outline_color[1] = ec[1]; mt->outline_color[2] = ec[2];
        }
        int32_t tex_i = r_sidx(&r, r.t_sz);
        int32_t sph_i = r_sidx(&r, r.t_sz);
        uint8_t sph_m = r_u8(&r);
        uint8_t toon_f = r_u8(&r);
        if (toon_f == 0) (void)r_sidx(&r, r.t_sz);
        else (void)r_u8(&r);
        r_text(&r, mmemo, sizeof mmemo);
        int32_t fcnt = r_i32(&r);
        if (fcnt < 0) fcnt = 0;
        fcnt -= (fcnt % 3);

        mt->base_tex   = (tex_i >= 0 && tex_i < nt) ? tex_i : -1;
        mt->shade_tex  = -1;
        mt->normal_tex = -1;
        mt->matcap_tex = (sph_m > 0 && sph_i >= 0 && sph_i < nt) ? sph_i : -1;
        mt->alpha_cutoff = 0.35f;
        if (mt->base_color[3] < 0.99f) mt->alpha_mode = UNI_ALPHA_BLEND;
        else mt->alpha_mode = UNI_ALPHA_MASK; /* PMX often stores cutouts in diffuse alpha (hair/eyelashes/lace) */

        uint32_t rem = (cur_idx < m->n_indices) ? (m->n_indices - cur_idx) : 0;
        uint32_t cnt = ((uint32_t)fcnt <= rem) ? (uint32_t)fcnt : (rem - (rem % 3));
        m->prims[i].index_start = cur_idx;
        m->prims[i].index_count = cnt;
        m->prims[i].material = i;
        cur_idx += cnt;
    }

    /* 5. Bones (PMX allows parent_idx > bone_idx, so we topologically sort into UniModel.bones!) */
    int32_t nb = r_i32(&r);
    if (r.err || nb <= 0 || nb > 8192) { free(raw_joints); uni_model_free(m); set_err(err, errlen, "invalid PMX bone count"); return -1; }
    typedef struct PmxBoneRaw {
        char name[96];
        float pos[3];
        int32_t parent;
        int32_t grant_parent;
        float grant_ratio;
        uint8_t grant_flags;
    } PmxBoneRaw;
    PmxBoneRaw *rbones = calloc((size_t)nb, sizeof(PmxBoneRaw));
    int32_t *old_to_new = malloc((size_t)nb * sizeof(int32_t));
    uint32_t *order = malloc((size_t)nb * sizeof(uint32_t));
    uint8_t *vis = calloc((size_t)nb, 1);
    if (!rbones || !old_to_new || !order || !vis) {
        free(rbones); free(old_to_new); free(order); free(vis); free(raw_joints);
        uni_model_free(m); set_err(err, errlen, "OOM PMX bones"); return -1;
    }

    for (int32_t b = 0; b < nb && !r.err; b++) {
        char bjp[96] = "", ben[96] = "";
        r_text(&r, bjp, sizeof bjp);
        r_text(&r, ben, sizeof ben);
        snprintf(rbones[b].name, sizeof rbones[b].name, "%s", bjp[0] ? bjp : (ben[0] ? ben : "Bone"));
        rbones[b].pos[0] =  r_f32(&r);
        rbones[b].pos[1] =  r_f32(&r);
        rbones[b].pos[2] = -r_f32(&r); /* Z-flip */
        rbones[b].parent = r_sidx(&r, r.b_sz);
        if (rbones[b].parent < 0 || rbones[b].parent >= nb || rbones[b].parent == b) rbones[b].parent = -1;
        rbones[b].grant_parent = -1;
        rbones[b].grant_ratio = 0.0f;
        rbones[b].grant_flags = 0;
        (void)r_i32(&r); /* deform layer */
        uint16_t bflags = r_u16(&r);
        if (bflags & 0x0001) (void)r_sidx(&r, r.b_sz); else r_skip(&r, 12); /* tail */
        if (bflags & (0x0100 | 0x0200)) {
            int32_t gp = r_sidx(&r, r.b_sz);
            float gr = r_f32(&r);
            if (gp >= 0 && gp < nb && gp != b && fabsf(gr) > 1e-4f) {
                rbones[b].grant_parent = gp;
                rbones[b].grant_ratio = um_clampf(gr, -1.0f, 1.0f);
                rbones[b].grant_flags = (uint8_t)(((bflags & 0x0100) ? 1 : 0) | ((bflags & 0x0200) ? 2 : 0));
            }
        }
        if (bflags & 0x0400) r_skip(&r, 12); /* fixed axis */
        if (bflags & 0x0800) r_skip(&r, 24); /* local axis */
        if (bflags & 0x2000) (void)r_i32(&r); /* external parent */
        if (bflags & 0x0020) { /* IK */
            (void)r_sidx(&r, r.b_sz);
            (void)r_i32(&r);
            (void)r_f32(&r);
            int32_t nlk = r_i32(&r);
            for (int32_t k = 0; k < nlk && !r.err; k++) {
                (void)r_sidx(&r, r.b_sz);
                uint8_t lim = r_u8(&r);
                if (lim) r_skip(&r, 24);
            }
        }
    }

    /* Topological sort (iterative parent-before-child) */
    uint32_t out_n = 0;
    for (int32_t pass = 0; pass < nb && out_n < (uint32_t)nb; pass++) {
        int progressed = 0;
        for (int32_t b = 0; b < nb; b++) {
            if (vis[b]) continue;
            int32_t p = rbones[b].parent;
            if (p < 0 || vis[p]) {
                vis[b] = 1;
                old_to_new[b] = (int32_t)out_n;
                order[out_n++] = (uint32_t)b;
                progressed = 1;
            }
        }
        if (!progressed) break;
    }
    for (int32_t b = 0; b < nb; b++) {
        if (!vis[b]) {
            rbones[b].parent = -1;
            vis[b] = 1;
            old_to_new[b] = (int32_t)out_n;
            order[out_n++] = (uint32_t)b;
        }
    }

    m->bones = calloc((size_t)nb, sizeof(UniBone));
    if (!m->bones) {
        free(rbones); free(old_to_new); free(order); free(vis); free(raw_joints);
        uni_model_free(m); set_err(err, errlen, "OOM UniBone"); return -1;
    }
    m->n_bones = (uint32_t)nb;
    for (uint32_t i = 0; i < (uint32_t)nb; i++) {
        uint32_t ob = order[i];
        UniBone *bn = &m->bones[i];
        snprintf(bn->name, sizeof bn->name, "%s", rbones[ob].name);
        bn->orig_node = (int32_t)ob;
        int32_t op = rbones[ob].parent;
        bn->parent = (op >= 0) ? old_to_new[op] : -1;
        bn->grant_parent = (rbones[ob].grant_parent >= 0) ? old_to_new[rbones[ob].grant_parent] : -1;
        bn->grant_ratio  = rbones[ob].grant_ratio;
        bn->grant_flags  = rbones[ob].grant_flags;
        um_q_id(bn->rest_q);
        bn->rest_s[0] = bn->rest_s[1] = bn->rest_s[2] = 1.0f;
        if (op >= 0) {
            bn->rest_t[0] = rbones[ob].pos[0] - rbones[op].pos[0];
            bn->rest_t[1] = rbones[ob].pos[1] - rbones[op].pos[1];
            bn->rest_t[2] = rbones[ob].pos[2] - rbones[op].pos[2];
        } else {
            memcpy(bn->rest_t, rbones[ob].pos, 12);
        }
    }

    /* Remap vertex bone indices to topological order & strictly normalize weights */
    for (int32_t v = 0; v < nv; v++) {
        float wsum = 0.0f;
        for (int k = 0; k < 4; k++) {
            size_t idx = (size_t)v * 4 + (size_t)k;
            int32_t ob = raw_joints[idx];
            float w = m->weights[idx];
            if (ob >= 0 && ob < nb && isfinite(w) && w > 1e-5f) {
                m->joints[idx] = (uint16_t)old_to_new[ob];
                wsum += w;
            } else {
                m->joints[idx] = 0;
                m->weights[idx] = 0.0f;
            }
        }
        if (wsum > 1e-5f) {
            float inv = 1.0f / wsum;
            for (int k = 0; k < 4; k++) m->weights[(size_t)v * 4 + (size_t)k] *= inv;
        } else {
            m->joints[(size_t)v * 4] = 0;
            m->weights[(size_t)v * 4] = 1.0f;
        }
    }
    free(raw_joints);
    free(rbones);
    free(order);
    free(vis);

    /* 6. Morphs (Vertex morphs type == 1, plus skip other morph types cleanly) */
    if (!r.err && r_ok(&r, 4)) {
        int32_t nmo = r_i32(&r);
        if (!r.err && nmo > 0 && nmo <= 2048) {
            UniMorph *tm = calloc((size_t)nmo, sizeof(UniMorph));
            uint32_t nm_out = 0;
            UniMorphDelta *d_all = NULL;
            uint32_t d_n = 0, d_cap = 0;

            for (int32_t mo = 0; mo < nmo && !r.err; mo++) {
                char mjp[96] = "", men[96] = "";
                r_text(&r, mjp, sizeof mjp);
                r_text(&r, men, sizeof men);
                (void)r_u8(&r); /* panel */
                uint8_t mtype = r_u8(&r);
                int32_t ocnt = r_i32(&r);
                if (ocnt < 0 || ocnt > 500000) { r.err = 1; break; }

                if (mtype == 1) { /* Vertex morph */
                    uint32_t d0 = d_n;
                    for (int32_t k = 0; k < ocnt && !r.err; k++) {
                        uint32_t vi = r_vidx(&r);
                        float dx = r_f32(&r), dy = r_f32(&r), dz = -r_f32(&r); /* Z-flip */
                        if (vi < m->n_verts && (dx*dx + dy*dy + dz*dz > 1e-10f)) {
                            if (d_n >= d_cap) {
                                d_cap = d_cap ? d_cap * 2 : 1024;
                                UniMorphDelta *nd = realloc(d_all, d_cap * sizeof(UniMorphDelta));
                                if (!nd) { r.err = 1; break; }
                                d_all = nd;
                            }
                            d_all[d_n].vert = vi;
                            d_all[d_n].dx = dx; d_all[d_n].dy = dy; d_all[d_n].dz = dz;
                            d_n++;
                        }
                    }
                    if (tm && d_n > d0) {
                        snprintf(tm[nm_out].name, sizeof tm[nm_out].name, "%s", mjp[0] ? mjp : (men[0] ? men : "Morph"));
                        tm[nm_out].delta0 = d0;
                        tm[nm_out].n_deltas = d_n - d0;
                        nm_out++;
                    }
                } else {
                    /* Skip Group(0), Bone(2), UV(3..7), Material(8), Flip(9), Impulse(10) */
                    size_t stride = 0;
                    switch (mtype) {
                    case 0: stride = (size_t)r.mo_sz + 4; break;
                    case 2: stride = (size_t)r.b_sz + 28; break;
                    case 3: case 4: case 5: case 6: case 7: stride = (size_t)r.v_sz + 16; break;
                    case 8: stride = (size_t)r.m_sz + 113; break;
                    case 9: stride = (size_t)r.mo_sz + 4; break;
                    case 10: stride = (size_t)r.r_sz + 25; break;
                    default: r.err = 1; break;
                    }
                    if (!r.err) r_skip(&r, (size_t)ocnt * stride);
                }
            }
            if (nm_out > 0 && d_all) {
                m->morphs = tm; m->n_morphs = nm_out;
                m->morph_deltas = d_all; m->n_morph_deltas = d_n;
            } else {
                free(tm); free(d_all);
            }
        }
    }

    /* 7. Skip Display Frames, then read Rigid Bodies for dynamic hair/skirt spring chains! */
    if (!r.err && r_ok(&r, 4)) {
        int32_t ndf = r_i32(&r);
        for (int32_t df = 0; df < ndf && !r.err; df++) {
            char tmp[16];
            r_text(&r, tmp, sizeof tmp); r_text(&r, tmp, sizeof tmp);
            (void)r_u8(&r);
            int32_t ecnt = r_i32(&r);
            for (int32_t k = 0; k < ecnt && !r.err; k++) {
                uint8_t et = r_u8(&r);
                (void)r_sidx(&r, et == 0 ? r.b_sz : r.mo_sz);
            }
        }
    }
    if (!r.err && r_ok(&r, 4)) {
        int32_t nrb = r_i32(&r);
        if (!r.err && nrb > 0 && nrb <= 4096) {
            uint32_t scap = 0;
            for (int32_t ri = 0; ri < nrb && !r.err; ri++) {
                char rjp[64] = "", ren[64] = "";
                r_text(&r, rjp, sizeof rjp); r_text(&r, ren, sizeof ren);
                int32_t ob = r_sidx(&r, r.b_sz);
                r_skip(&r, 1 + 2); /* group, mask */
                uint8_t shape = r_u8(&r); (void)shape;
                float sz[3]; sz[0] = r_f32(&r); sz[1] = r_f32(&r); sz[2] = r_f32(&r);
                r_skip(&r, 12 + 12); /* pos, rot */
                float mass = r_f32(&r); (void)mass;
                float move_d = r_f32(&r), rot_d = r_f32(&r);
                r_skip(&r, 8); /* restitution, friction */
                uint8_t pmode = r_u8(&r); /* 0=static/bone, 1=dynamic, 2=dynamic+bone */
                if ((pmode == 1 || pmode == 2) && ob >= 0 && ob < nb) {
                    int32_t bi = old_to_new[ob];
                    if (bi >= 0 && !m->bones[bi].is_spring) {
                        const char *bn = m->bones[bi].name;
                        /* Keep artist-sculpted chest/bust anatomy intact (do not let chest collider push bust outward);
                         * still allow decorative chest ribbons/bows (胸結/胸帶/ribbon). */
                        int is_bust = (strstr(bn, "胸") || strstr(bn, "乳") ||
                                       strstr(bn, "Bust") || strstr(bn, "bust") ||
                                       strstr(bn, "Breast") || strstr(bn, "breast") ||
                                       strstr(bn, "Boob") || strstr(bn, "boob") ||
                                       strstr(bn, "Oppa") || strstr(bn, "oppa")) &&
                                      !(strstr(bn, "結") || strstr(bn, "结") || strstr(bn, "帶") || strstr(bn, "带") ||
                                        strstr(bn, "リボン") || strstr(bn, "Ribbon") || strstr(bn, "ribbon") ||
                                        strstr(bn, "Bow") || strstr(bn, "bow") || strstr(bn, "飾") || strstr(bn, "饰"));
                        if (is_bust) continue;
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
                        sn->stiffness = pmode == 2 ? 1.15f : 0.75f;
                        sn->drag = um_clampf(0.25f + 0.35f * (move_d + rot_d) * 0.5f, 0.2f, 0.75f);
                        sn->gravity_power = 0.32f;
                        sn->hit_radius = um_clampf(sz[0] * 0.08f, 0.01f, 0.08f);
                    }
                }
            }
        }
    }

    free(old_to_new);
    return uni_model_finalize(m, err, errlen);
}

int uni_load_pmx_file(UniModel *m, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { set_err(err, errlen, "cannot open PMX file"); return -1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 16) { fclose(f); set_err(err, errlen, "PMX file empty or too small"); return -1; }
    uint8_t *buf = malloc((size_t)sz);
    if (!buf) { fclose(f); set_err(err, errlen, "OOM reading PMX"); return -1; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) { free(buf); set_err(err, errlen, "short read PMX"); return -1; }
    int rc = uni_load_pmx_mem(m, buf, (size_t)sz, err, errlen);
    free(buf);
    return rc;
}
