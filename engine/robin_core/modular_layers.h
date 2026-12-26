/* modular_layers.h: Data-driven modular avatar layers for Robin CharPack.
 * Category A — additive accessories identified by Union-Find + bone/mesh tags.
 * Category B — occluding fitted gear (footwear) + replacement anatomy.
 * Category C — shader overlay state (stockings / hosiery).
 */
#ifndef ROBIN_MODULAR_LAYERS_H
#define ROBIN_MODULAR_LAYERS_H

#include "body.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MODULAR_MAX_LAYERS 16
#define MODULAR_LAYER_NONE 0xFFu

enum {
    MODULAR_CAT_ACCESSORY = 0, /* A: hide components, no replacement mesh */
    MODULAR_CAT_FITTED    = 1, /* B: hide gear + draw replacement anatomy */
    MODULAR_CAT_OVERLAY   = 2  /* C: shader overlay, geometry stays */
};

enum {
    MODULAR_ID_SHOES     = 0,
    MODULAR_ID_HALO      = 1,
    MODULAR_ID_NOTES     = 2,
    MODULAR_ID_WINGS     = 3,
    MODULAR_ID_EARRINGS  = 4,
    MODULAR_ID_BRACELET  = 5,
    MODULAR_ID_BOWTIE    = 6,
    MODULAR_ID_RIBBONS   = 7,
    MODULAR_ID_STOCKINGS = 8
};

enum {
    STOCKING_PRESET_BARE         = 0,
    STOCKING_PRESET_SHEER_BLACK  = 1, /* 20D */
    STOCKING_PRESET_OPAQUE_BLACK = 2, /* 80D */
    STOCKING_PRESET_SHEER_WHITE  = 3, /* 30D */
    STOCKING_PRESET_OVERKNEE_BLK = 4,
    STOCKING_PRESET_OVERKNEE_WHT = 5
};

enum {
    STOCKING_HEIGHT_KNEE      = 0,
    STOCKING_HEIGHT_OVERKNEE  = 1,
    STOCKING_HEIGHT_THIGH     = 2,
    STOCKING_HEIGHT_PANTYHOSE = 3
};

#define STOCKING_Y_MIN  0.05f
#define STOCKING_Y_MAX  0.86f
#define STOCKING_LEG_LEFT  1
#define STOCKING_LEG_RIGHT 2

typedef struct StockingState {
    int   enabled;
    int   style;          /* preset id 0..5, or 6 = custom */
    float denier;         /* 15..120 */
    float height;         /* shared / slider cutoff (max of L/R) */
    int   height_mode;    /* STOCKING_HEIGHT_* */
    float fresnel_power;
    float fresnel_edge;
    float transmission;   /* skin_transmission_blend */
    float sheen;
    float tint[3];
    float height_l;       /* left leg (+X) continuous cuff Y */
    float height_r;       /* right leg (-X) continuous cuff Y */
    float rest_height;    /* last fully-worn height; bunching grows as legs pull below this */
} StockingState;

typedef struct ModularLayerDesc {
    int         id;
    int         category;
    const char *name;
    int         default_visible;
    uint32_t    n_verts;
    uint32_t    n_tris;
} ModularLayerDesc;

typedef struct ModularManifest {
    int               n_layers;
    ModularLayerDesc  layers[MODULAR_MAX_LAYERS];
    uint8_t          *vert_layer;   /* pk->n_verts, MODULAR_LAYER_NONE if body */
    uint8_t           visible[MODULAR_MAX_LAYERS];
    StockingState     stockings;
    uint32_t          n_verts;
} ModularManifest;

void modular_stocking_defaults(StockingState *s);
void modular_stocking_apply_preset(StockingState *s, int preset);
float modular_stocking_height_y(int height_mode);
float modular_stocking_clamp_y(float y);
void modular_stocking_set_shared_height(StockingState *s, float y);
void modular_stocking_set_leg_height(StockingState *s, int leg, float y);
void modular_stocking_sync_shared(StockingState *s);
float modular_stocking_bunch(const StockingState *s, int leg);
void modular_stocking_normalize(StockingState *s);

int  modular_manifest_build(ModularManifest *m, const BodyPack *pk);
void modular_manifest_free(ModularManifest *m);
void modular_manifest_reset(ModularManifest *m);

int  modular_layer_index_by_id(const ModularManifest *m, int id);
int  modular_set_visible(ModularManifest *m, int idx, int visible);
int  modular_visible(const ModularManifest *m, int idx);

/* Degenerate triangles whose any vertex belongs to a hidden layer.
 * ib_inout is a dense triangle index buffer of length n_indices. */
void modular_mask_indices(const ModularManifest *m, uint32_t *ib_inout, uint32_t n_indices);

int  modular_shoes_hidden(const ModularManifest *m);

#ifdef __cplusplus
}
#endif
#endif /* ROBIN_MODULAR_LAYERS_H */
