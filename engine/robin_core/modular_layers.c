/* modular_layers.c: Union-Find modular layer classification for Robin CharPack. */
#include "modular_layers.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint32_t uf_find(uint32_t *p, uint32_t x)
{
    while (p[x] != x) {
        p[x] = p[p[x]];
        x = p[x];
    }
    return x;
}

static int name_has(const char *s, const char *tok)
{
    return s && tok && strstr(s, tok) != NULL;
}

float modular_stocking_clamp_y(float y)
{
    if (y < STOCKING_Y_MIN) return STOCKING_Y_MIN;
    if (y > STOCKING_Y_MAX) return STOCKING_Y_MAX;
    return y;
}

void modular_stocking_sync_shared(StockingState *s)
{
    if (!s) return;
    s->height_l = modular_stocking_clamp_y(s->height_l);
    s->height_r = modular_stocking_clamp_y(s->height_r);
    s->height = s->height_l > s->height_r ? s->height_l : s->height_r;
}

void modular_stocking_normalize(StockingState *s)
{
    if (!s) return;
    if (s->height_l <= 0.0f && s->height_r <= 0.0f && s->height > 0.10f) {
        s->height_l = s->height;
        s->height_r = s->height;
    }
    if (s->rest_height <= 0.10f)
        s->rest_height = s->height > 0.10f ? s->height : modular_stocking_height_y(STOCKING_HEIGHT_PANTYHOSE);
    modular_stocking_sync_shared(s);
}

void modular_stocking_set_shared_height(StockingState *s, float y)
{
    if (!s) return;
    y = modular_stocking_clamp_y(y);
    s->height_l = y;
    s->height_r = y;
    s->height = y;
    s->rest_height = y;
}

void modular_stocking_set_leg_height(StockingState *s, int leg, float y)
{
    if (!s) return;
    y = modular_stocking_clamp_y(y);
    if (leg == STOCKING_LEG_LEFT) s->height_l = y;
    else if (leg == STOCKING_LEG_RIGHT) s->height_r = y;
    else {
        s->height_l = y;
        s->height_r = y;
    }
    modular_stocking_sync_shared(s);
}

float modular_stocking_bunch(const StockingState *s, int leg)
{
    if (!s) return 0.0f;
    float rest = s->rest_height > 0.10f ? s->rest_height : s->height;
    float h = (leg == STOCKING_LEG_RIGHT) ? s->height_r : s->height_l;
    float span = rest - STOCKING_Y_MIN;
    if (span < 0.04f) span = 0.04f;
    float pull = (rest - h) / span;
    if (pull < 0.0f) pull = 0.0f;
    if (pull > 1.0f) pull = 1.0f;
    return pull;
}

void modular_stocking_defaults(StockingState *s)
{
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->enabled = 0;
    s->style = STOCKING_PRESET_BARE;
    s->denier = 20.0f;
    s->height_mode = STOCKING_HEIGHT_PANTYHOSE;
    s->height = modular_stocking_height_y(s->height_mode);
    s->height_l = s->height;
    s->height_r = s->height;
    s->rest_height = s->height;
    s->fresnel_power = 2.4f;
    s->fresnel_edge = 0.55f;
    s->transmission = 0.72f;
    s->sheen = 0.35f;
    s->tint[0] = 0.045f;
    s->tint[1] = 0.045f;
    s->tint[2] = 0.055f;
}

float modular_stocking_height_y(int height_mode)
{
    switch (height_mode) {
    case STOCKING_HEIGHT_KNEE:      return 0.42f;
    case STOCKING_HEIGHT_OVERKNEE:  return 0.54f;
    case STOCKING_HEIGHT_THIGH:     return 0.68f;
    default:                        return 0.82f; /* pantyhose / full leg under skirt */
    }
}

void modular_stocking_apply_preset(StockingState *s, int preset)
{
    if (!s) return;
    modular_stocking_defaults(s);
    s->style = preset;
    switch (preset) {
    case STOCKING_PRESET_SHEER_BLACK:
        s->enabled = 1;
        s->denier = 20.0f;
        s->height_mode = STOCKING_HEIGHT_PANTYHOSE;
        s->tint[0] = 0.04f; s->tint[1] = 0.04f; s->tint[2] = 0.05f;
        s->transmission = 0.78f;
        break;
    case STOCKING_PRESET_OPAQUE_BLACK:
        s->enabled = 1;
        s->denier = 80.0f;
        s->height_mode = STOCKING_HEIGHT_PANTYHOSE;
        s->tint[0] = 0.03f; s->tint[1] = 0.03f; s->tint[2] = 0.04f;
        s->transmission = 0.28f;
        break;
    case STOCKING_PRESET_SHEER_WHITE:
        s->enabled = 1;
        s->denier = 30.0f;
        s->height_mode = STOCKING_HEIGHT_PANTYHOSE;
        s->tint[0] = 0.93f; s->tint[1] = 0.93f; s->tint[2] = 0.95f;
        s->transmission = 0.70f;
        break;
    case STOCKING_PRESET_OVERKNEE_BLK:
        s->enabled = 1;
        s->denier = 40.0f;
        s->height_mode = STOCKING_HEIGHT_OVERKNEE;
        s->tint[0] = 0.04f; s->tint[1] = 0.04f; s->tint[2] = 0.05f;
        s->transmission = 0.55f;
        break;
    case STOCKING_PRESET_OVERKNEE_WHT:
        s->enabled = 1;
        s->denier = 40.0f;
        s->height_mode = STOCKING_HEIGHT_OVERKNEE;
        s->tint[0] = 0.93f; s->tint[1] = 0.93f; s->tint[2] = 0.95f;
        s->transmission = 0.55f;
        break;
    default:
        s->enabled = 0;
        s->style = STOCKING_PRESET_BARE;
        break;
    }
    s->height = modular_stocking_height_y(s->height_mode);
    s->height_l = s->height;
    s->height_r = s->height;
    s->rest_height = s->height;
}

static int classify_point(const BodyPack *pk, const BodyMesh *me, uint32_t mesh_idx,
                          uint32_t local_point, float c_maxy)
{
    const char *mesh_name = body_str(pk, me->name);
    uint32_t gp = me->point0 + local_point;
    uint32_t maxinf = pk->max_infl ? pk->max_infl : 4;
    if (maxinf > 8) maxinf = 8;
    float bestw = -1.0f;
    uint32_t bestb = 0;
    for (uint32_t inf = 0; inf < maxinf; inf++) {
        float w = pk->pt_wgt[gp * maxinf + inf];
        uint16_t b = pk->pt_bone[gp * maxinf + inf];
        if (w > bestw) {
            bestw = w;
            bestb = b;
        }
    }
    const char *bn = (bestb < pk->n_bones) ? body_str(pk, pk->bones[bestb].name) : "";

    /* Category B: footwear + integrated ankle ornaments. Verified max_y <= 0.205. */
    if (mesh_idx == 0 && c_maxy < 0.220f)
        return MODULAR_ID_SHOES;

    if (name_has(bn, "Crown"))
        return MODULAR_ID_HALO;
    if (name_has(bn, "Note"))
        return MODULAR_ID_NOTES;
    if (name_has(bn, "Earrings"))
        return MODULAR_ID_EARRINGS;
    if (name_has(mesh_name, "Wing") && !name_has(bn, "Earrings"))
        return MODULAR_ID_WINGS;
    if (name_has(bn, "Wings"))
        return MODULAR_ID_WINGS;
    if (name_has(bn, "ShouHuan"))
        return MODULAR_ID_BRACELET;
    if (name_has(bn, "BowTie"))
        return MODULAR_ID_BOWTIE;
    if (name_has(bn, "Tape"))
        return MODULAR_ID_RIBBONS;
    return -1;
}

static void add_layer(ModularManifest *m, int id, int cat, const char *name)
{
    if (m->n_layers >= MODULAR_MAX_LAYERS) return;
    ModularLayerDesc *d = &m->layers[m->n_layers];
    d->id = id;
    d->category = cat;
    d->name = name;
    d->default_visible = (id == MODULAR_ID_STOCKINGS) ? 0 : 1;
    d->n_verts = 0;
    d->n_tris = 0;
    m->visible[m->n_layers] = (uint8_t)d->default_visible;
    m->n_layers++;
}

int modular_manifest_build(ModularManifest *m, const BodyPack *pk)
{
    if (!m || !pk) return -1;
    memset(m, 0, sizeof *m);
    modular_stocking_defaults(&m->stockings);
    m->n_verts = pk->n_verts;
    m->vert_layer = (uint8_t *)malloc(pk->n_verts ? pk->n_verts : 1);
    if (!m->vert_layer) return -1;
    memset(m->vert_layer, MODULAR_LAYER_NONE, pk->n_verts);

    add_layer(m, MODULAR_ID_SHOES,     MODULAR_CAT_FITTED,    "鞋子 (关闭可脱鞋露双足)");
    add_layer(m, MODULAR_ID_HALO,      MODULAR_CAT_ACCESSORY, "光环 / 头冠");
    add_layer(m, MODULAR_ID_NOTES,     MODULAR_CAT_ACCESSORY, "音符饰品");
    add_layer(m, MODULAR_ID_WINGS,     MODULAR_CAT_ACCESSORY, "头翼");
    add_layer(m, MODULAR_ID_EARRINGS,  MODULAR_CAT_ACCESSORY, "耳环");
    add_layer(m, MODULAR_ID_BRACELET,  MODULAR_CAT_ACCESSORY, "右手环");
    add_layer(m, MODULAR_ID_BOWTIE,    MODULAR_CAT_ACCESSORY, "领结");
    add_layer(m, MODULAR_ID_RIBBONS,   MODULAR_CAT_ACCESSORY, "飘带");
    add_layer(m, MODULAR_ID_STOCKINGS, MODULAR_CAT_OVERLAY,   "丝袜 / 裤袜");

    for (uint32_t mesh = 0; mesh < pk->n_meshes; mesh++) {
        const BodyMesh *me = &pk->meshes[mesh];
        uint32_t np = me->n_points;
        if (!np) continue;
        uint32_t *par = (uint32_t *)malloc((size_t)np * sizeof(uint32_t));
        float *c_maxy = (float *)malloc((size_t)np * sizeof(float));
        if (!par || !c_maxy) {
            free(par); free(c_maxy);
            modular_manifest_free(m);
            return -1;
        }
        for (uint32_t i = 0; i < np; i++) {
            par[i] = i;
            c_maxy[i] = -1e9f;
        }
        for (uint32_t t = 0; t < me->n_tris; t++) {
            uint32_t p0 = pk->vt_point[me->vert0 + pk->tris[(me->tri0 + t) * 3 + 0]];
            uint32_t p1 = pk->vt_point[me->vert0 + pk->tris[(me->tri0 + t) * 3 + 1]];
            uint32_t p2 = pk->vt_point[me->vert0 + pk->tris[(me->tri0 + t) * 3 + 2]];
            if (p0 >= np || p1 >= np || p2 >= np) continue;
            uint32_t r0 = uf_find(par, p0), r1 = uf_find(par, p1), r2 = uf_find(par, p2);
            if (r0 != r1) par[r1] = r0;
            r0 = uf_find(par, p0);
            r2 = uf_find(par, p2);
            if (r0 != r2) par[r2] = r0;
        }
        for (uint32_t p = 0; p < np; p++) {
            uint32_t r = uf_find(par, p);
            float y = pk->pt_pos[(me->point0 + p) * 3 + 1];
            if (y > c_maxy[r]) c_maxy[r] = y;
        }
        for (uint32_t v = 0; v < me->n_verts; v++) {
            uint32_t gv = me->vert0 + v;
            uint32_t p = pk->vt_point[gv];
            if (p >= np || gv >= pk->n_verts) continue;
            uint32_t r = uf_find(par, p);
            int id = classify_point(pk, me, mesh, p, c_maxy[r]);
            if (id < 0) continue;
            int li = modular_layer_index_by_id(m, id);
            if (li < 0) continue;
            m->vert_layer[gv] = (uint8_t)li;
            m->layers[li].n_verts++;
        }
        for (uint32_t t = 0; t < me->n_tris; t++) {
            uint32_t gv = me->vert0 + pk->tris[(me->tri0 + t) * 3];
            if (gv < pk->n_verts && m->vert_layer[gv] != MODULAR_LAYER_NONE)
                m->layers[m->vert_layer[gv]].n_tris++;
        }
        free(par);
        free(c_maxy);
    }
    return 0;
}

void modular_manifest_free(ModularManifest *m)
{
    if (!m) return;
    free(m->vert_layer);
    m->vert_layer = NULL;
    m->n_layers = 0;
    m->n_verts = 0;
}

void modular_manifest_reset(ModularManifest *m)
{
    if (!m) return;
    for (int i = 0; i < m->n_layers; i++)
        m->visible[i] = (uint8_t)m->layers[i].default_visible;
    modular_stocking_defaults(&m->stockings);
}

int modular_layer_index_by_id(const ModularManifest *m, int id)
{
    if (!m) return -1;
    for (int i = 0; i < m->n_layers; i++)
        if (m->layers[i].id == id) return i;
    return -1;
}

int modular_set_visible(ModularManifest *m, int idx, int visible)
{
    if (!m || idx < 0 || idx >= m->n_layers) return -1;
    if (m->layers[idx].id == MODULAR_ID_STOCKINGS) {
        m->stockings.enabled = visible ? 1 : 0;
        m->visible[idx] = visible ? 1 : 0;
        return 0;
    }
    m->visible[idx] = visible ? 1 : 0;
    return 0;
}

int modular_visible(const ModularManifest *m, int idx)
{
    if (!m || idx < 0 || idx >= m->n_layers) return 1;
    if (m->layers[idx].id == MODULAR_ID_STOCKINGS)
        return m->stockings.enabled ? 1 : 0;
    return m->visible[idx] ? 1 : 0;
}

void modular_mask_indices(const ModularManifest *m, uint32_t *ib_inout, uint32_t n_indices)
{
    if (!m || !m->vert_layer || !ib_inout) return;
    for (uint32_t t = 0; t + 2 < n_indices; t += 3) {
        uint32_t i0 = ib_inout[t], i1 = ib_inout[t + 1], i2 = ib_inout[t + 2];
        int hide = 0;
        uint32_t ids[3] = { i0, i1, i2 };
        for (int k = 0; k < 3; k++) {
            uint32_t v = ids[k];
            if (v >= m->n_verts) continue;
            uint8_t li = m->vert_layer[v];
            if (li == MODULAR_LAYER_NONE || li >= (uint8_t)m->n_layers) continue;
            if (m->layers[li].category == MODULAR_CAT_OVERLAY) continue;
            if (!m->visible[li]) hide = 1;
        }
        if (hide) {
            ib_inout[t + 1] = i0;
            ib_inout[t + 2] = i0;
        }
    }
}

int modular_shoes_hidden(const ModularManifest *m)
{
    int li = modular_layer_index_by_id(m, MODULAR_ID_SHOES);
    if (li < 0) return 0;
    return m->visible[li] ? 0 : 1;
}
