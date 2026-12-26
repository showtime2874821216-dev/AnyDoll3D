/* test_engine.c: End-to-end C11 verification of Demo mascot, synthetic VRM 0.x, synthetic PMX 2.0, and real Robin pack. */
#include "../bridge/anydoll_engine.h"
#include "../universal/anydoll_types.h"
#include "../robin_core/body.h"
#include "../robin_core/live_app.h"
#include "../robin_core/modular_layers.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int build_synthetic_vrm(const char *path) {
    /* Minimal valid VRM 0.x GLB with 2 bones (Hips, Head), 3 verts, 1 triangle, 1 morph target (blink) */
    const char *json =
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"buffers\":[{\"byteLength\":188}],"
        "\"bufferViews\":["
        "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"   /* 0: pos 3*vec3 */
        "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":36},"  /* 1: nrm 3*vec3 */
        "{\"buffer\":0,\"byteOffset\":72,\"byteLength\":24},"  /* 2: uv  3*vec2 */
        "{\"buffer\":0,\"byteOffset\":96,\"byteLength\":12},"  /* 3: joints 3*u8x4 */
        "{\"buffer\":0,\"byteOffset\":108,\"byteLength\":48}," /* 4: weights 3*f32x4 */
        "{\"buffer\":0,\"byteOffset\":156,\"byteLength\":6},"  /* 5: indices 3*u16 */
        "{\"buffer\":0,\"byteOffset\":164,\"byteLength\":24}"  /* 6: morph delta? actually pad to 36 below */
        "],"
        "\"accessors\":["
        "{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":1,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC2\"},"
        "{\"bufferView\":3,\"componentType\":5121,\"count\":3,\"type\":\"VEC4\"},"
        "{\"bufferView\":4,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
        "{\"bufferView\":5,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}"
        "],"
        "\"materials\":[{\"name\":\"Face\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[1,0.9,0.85,1]}}],"
        "\"meshes\":[{\"name\":\"Body\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2,\"JOINTS_0\":3,\"WEIGHTS_0\":4},\"indices\":5,\"material\":0}]}],"
        "\"nodes\":["
        "{\"name\":\"Hips\",\"translation\":[0,0.9,0],\"children\":[1]},"
        "{\"name\":\"Head\",\"translation\":[0,0.6,0],\"children\":[2]},"
        "{\"name\":\"Hair_Back\",\"translation\":[0,-0.1,-0.1]},"
        "{\"name\":\"MeshNode\",\"mesh\":0,\"skin\":0}"
        "],"
        "\"skins\":[{\"joints\":[0,1,2]}],"
        "\"extensions\":{\"VRM\":{\"meta\":{\"title\":\"UnitTestVRM\"},"
        "\"humanoid\":{\"humanBones\":[{\"bone\":\"hips\",\"node\":0},{\"bone\":\"head\",\"node\":1}]},"
        "\"secondaryAnimation\":{\"boneGroups\":[{\"stiffiness\":0.8,\"dragForce\":0.4,\"gravityPower\":0.3,\"hitRadius\":0.02,\"bones\":[2]}]}"
        "}}}";

    size_t jlen = strlen(json);
    size_t jpad = (jlen + 3u) & ~3u;
    uint8_t bin[192];
    memset(bin, 0, sizeof bin);
    float pos[9] = {0.0f, 0.0f, 0.0f,  0.5f, 1.6f, 0.0f,  -0.5f, 1.6f, 0.0f};
    float nrm[9] = {0,0,-1, 0,0,-1, 0,0,-1};
    float uv[6]  = {0.5f,0.0f, 1.0f,1.0f, 0.0f,1.0f};
    uint8_t jnt[12] = {0,0,0,0, 1,0,0,0, 1,0,0,0};
    float wgt[12] = {1,0,0,0, 1,0,0,0, 1,0,0,0};
    uint16_t idx[3] = {0, 1, 2};
    memcpy(bin + 0, pos, 36);
    memcpy(bin + 36, nrm, 36);
    memcpy(bin + 72, uv, 24);
    memcpy(bin + 96, jnt, 12);
    memcpy(bin + 108, wgt, 48);
    memcpy(bin + 156, idx, 6);

    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    uint32_t total = (uint32_t)(12 + 8 + jpad + 8 + sizeof bin);
    uint32_t hdr[3] = {0x46546C67u, 2u, total};
    fwrite(hdr, 4, 3, f);
    uint32_t jh[2] = {(uint32_t)jpad, 0x4E4F534Au};
    fwrite(jh, 4, 2, f);
    fwrite(json, 1, jlen, f);
    for (size_t i = jlen; i < jpad; i++) fputc(' ', f);
    uint32_t bh[2] = {(uint32_t)sizeof bin, 0x004E4942u};
    fwrite(bh, 4, 2, f);
    fwrite(bin, 1, sizeof bin, f);
    fclose(f);
    return 0;
}

static void write_pmx_utf8(FILE *f, const char *s) {
    int32_t n = (int32_t)strlen(s);
    fwrite(&n, 4, 1, f);
    if (n > 0) fwrite(s, 1, (size_t)n, f);
}

static int build_synthetic_pmx(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fwrite("PMX ", 1, 4, f);
    float ver = 2.0f; fwrite(&ver, 4, 1, f);
    uint8_t g[9] = {8, 1, 0, 2, 1, 1, 1, 1, 1}; /* UTF-8, 0 addUV, 2B vert idx, 1B others */
    fwrite(g, 1, 9, f);
    write_pmx_utf8(f, "テスト娘PMX");
    write_pmx_utf8(f, "TestPMX");
    write_pmx_utf8(f, ""); write_pmx_utf8(f, "");

    /* 3 vertices */
    int32_t nv = 3; fwrite(&nv, 4, 1, f);
    float vpos[3][3] = {{0,0,0}, {5,20,0}, {-5,20,0}};
    for (int i = 0; i < 3; i++) {
        float n[3] = {0,0,-1}, uv[2] = {0.5f, 0.5f}, edge = 1.0f;
        uint8_t wt = 0; int8_t b = (i == 0 ? 0 : 1);
        fwrite(vpos[i], 4, 3, f); fwrite(n, 4, 3, f); fwrite(uv, 4, 2, f);
        fwrite(&wt, 1, 1, f); fwrite(&b, 1, 1, f); fwrite(&edge, 4, 1, f);
    }
    /* 3 indices */
    int32_t ni = 3; fwrite(&ni, 4, 1, f);
    uint16_t idx[3] = {0, 1, 2}; fwrite(idx, 2, 3, f);
    /* 1 texture */
    int32_t nt = 1; fwrite(&nt, 4, 1, f);
    write_pmx_utf8(f, "tex\\face.png");
    /* 1 material */
    int32_t nm = 1; fwrite(&nm, 4, 1, f);
    write_pmx_utf8(f, "顔"); write_pmx_utf8(f, "Face");
    float col4[4] = {1,1,1,1}, spec4[4] = {0,0,0,5}, amb[3] = {0.8f,0.7f,0.7f}, edge4[4] = {0.1f,0.1f,0.1f,1}, esz = 1.0f;
    uint8_t fl = 0x11, sphm = 0, toonf = 1, tooni = 0; int8_t ti = 0, si = -1; int32_t fc = 3;
    fwrite(col4, 4, 4, f); fwrite(spec4, 4, 4, f); fwrite(amb, 4, 3, f);
    fwrite(&fl, 1, 1, f); fwrite(edge4, 4, 4, f); fwrite(&esz, 4, 1, f);
    fwrite(&ti, 1, 1, f); fwrite(&si, 1, 1, f); fwrite(&sphm, 1, 1, f); fwrite(&toonf, 1, 1, f); fwrite(&tooni, 1, 1, f);
    write_pmx_utf8(f, "");
    fwrite(&fc, 4, 1, f);

    /* 3 bones (deliberately out of order: child before parent to verify topological sort!) */
    int32_t nb = 3; fwrite(&nb, 4, 1, f);
    const char *bnames[3] = {"頭", "センター", "髪1"};
    float bpos[3][3] = {{0,18,0}, {0,10,0}, {0,17,2}};
    int8_t bpar[3] = {1, -1, 0};
    for (int b = 0; b < 3; b++) {
        write_pmx_utf8(f, bnames[b]); write_pmx_utf8(f, "");
        fwrite(bpos[b], 4, 3, f);
        fwrite(&bpar[b], 1, 1, f);
        int32_t lay = 0; uint16_t bf = 0; float tail[3] = {0,1,0};
        fwrite(&lay, 4, 1, f); fwrite(&bf, 2, 1, f); fwrite(tail, 4, 3, f);
    }
    /* 1 vertex morph ("まばたき") */
    int32_t nmo = 1; fwrite(&nmo, 4, 1, f);
    write_pmx_utf8(f, "まばたき"); write_pmx_utf8(f, "blink");
    uint8_t pan = 2, mty = 1; int32_t oc = 1; uint16_t vi = 1; float dv[3] = {0,-0.2f,0};
    fwrite(&pan, 1, 1, f); fwrite(&mty, 1, 1, f); fwrite(&oc, 4, 1, f);
    fwrite(&vi, 2, 1, f); fwrite(dv, 4, 3, f);

    fclose(f);
    return 0;
}

int main(void) {
    char err[256] = "", sum[320] = "";

    /* 1. Test Built-in Procedural Demo Mascot */
    printf("[1/4] Testing Built-in Demo Mascot...\n");
    AnyDollEngine *e = anydoll_create();
    assert(e != NULL);
    assert(anydoll_load_demo(e, err, sizeof err) == 0);
    anydoll_summary(e, sum, sizeof sum);
    printf("  OK: %s\n", sum);
    assert(anydoll_texture_count(e) == 1);
    anydoll_trigger_mood(e, 2);
    anydoll_set_gyro(e, 0.3f, -0.2f);
    /* Step universal animation directly via UniModel too */
    UniModel dm;
    assert(uni_build_demo_mascot(&dm, err, sizeof err) == 0);
    assert(dm.human_bone[UNI_H_HEAD] >= 0);
    assert(dm.human_bone[UNI_H_R_UPPER_ARM] >= 0);
    assert(dm.n_springs >= 4);
    UniAnimState dst;
    assert(uni_anim_init(&dst, &dm) == 0);
    uni_anim_trigger_mood(&dst, UNI_MOOD_CHEERFUL, 2.0);
    for (int f = 0; f < 120; f++) {
        uni_anim_step(&dst, &dm, 1.0 / 60.0);
    }
    for (uint32_t v = 0; v < dm.n_verts * 3; v++) {
        assert(isfinite(dst.skinned_pos[v]) && isfinite(dst.skinned_nrm[v]));
    }
    uni_anim_free(&dst);
    uni_model_free(&dm);

    /* 2. Test Synthetic VRM 0.x */
    printf("[2/4] Testing Synthetic VRM 0.x Loader & Retargeter...\n");
    const char *vrm_path = "/tmp/test_anydoll.vrm";
    assert(build_synthetic_vrm(vrm_path) == 0);
    assert(anydoll_load_glb_vrm(e, vrm_path, err, sizeof err) == 0);
    anydoll_summary(e, sum, sizeof sum);
    printf("  OK: %s\n", sum);
    assert(strstr(sum, "UnitTestVRM") != NULL);
    assert(strstr(sum, "VRM 0.x") != NULL);

    /* 3. Test Synthetic PMX 2.0 (Out-of-Order Bones + UTF-8 Japanese + Morph + Auto-Spring) */
    printf("[3/4] Testing Synthetic MMD PMX 2.0 Loader...\n");
    const char *pmx_path = "/tmp/test_anydoll.pmx";
    assert(build_synthetic_pmx(pmx_path) == 0);
    UniModel pm;
    assert(uni_load_pmx_file(&pm, pmx_path, err, sizeof err) == 0);
    assert(pm.human_bone[UNI_H_HIPS] >= 0 && pm.human_bone[UNI_H_HEAD] >= 0);
    assert(pm.bones[pm.human_bone[UNI_H_HEAD]].parent < pm.human_bone[UNI_H_HEAD]);
    assert(pm.expr_morph[UNI_E_BLINK] >= 0);
    assert(pm.n_springs >= 1);
    assert(strcmp(pm.textures[0].name, "tex/face.png") == 0);
    uni_model_free(&pm);
    assert(anydoll_load_pmx(e, pmx_path, err, sizeof err) == 0);
    anydoll_summary(e, sum, sizeof sum);
    printf("  OK: %s\n", sum);

    /* 4. Test v2.0.0 VMD Loader, 3D Hit-Zone Touch, Pose Studio, 12 Presets & Camera Sync */
    printf("[4/5] Testing v2.0.0 VMD Motion, 3D Hit-Zone Touch, Pose Studio & Camera Sync...\n");
    assert(anydoll_load_demo(e, err, sizeof err) == 0);
    /* Build minimal valid binary VMD ("Vocaloid Motion Data 0002") with Shift-JIS Head bone & Blink morph */
    {
        const char *vmd_path = "/tmp/test_anydoll.vmd";
        FILE *vf = fopen(vmd_path, "wb");
        assert(vf != NULL);
        char hdr[30] = {0};
        memcpy(hdr, "Vocaloid Motion Data 0002", 25);
        fwrite(hdr, 1, 30, vf);
        char mname[20] = "TestModel";
        fwrite(mname, 1, 20, vf);
        uint32_t nb = 2; fwrite(&nb, 4, 1, vf);
        /* 2 bone keyframes for "頭" (Shift-JIS: 0x93, 0xAA) at frame 0 and frame 30 */
        for (int k = 0; k < 2; k++) {
            uint8_t bname[15] = {0x93, 0xAA, 0};
            uint32_t fr = (uint32_t)(k * 30);
            float p[3] = {0, 0, 0};
            float q[4] = {0, k == 0 ? 0.0f : 0.25f, 0, k == 0 ? 1.0f : 0.9682f}; /* x,y,z,w in VMD */
            uint8_t interp[64] = {0};
            fwrite(bname, 1, 15, vf);
            fwrite(&fr, 4, 1, vf);
            fwrite(p, 4, 3, vf);
            fwrite(q, 4, 4, vf);
            fwrite(interp, 1, 64, vf);
        }
        uint32_t nm = 1; fwrite(&nm, 4, 1, vf);
        /* 1 morph keyframe for "まばたき" (Shift-JIS: 82 DC 82 CE 82 BD 82 AB) */
        {
            uint8_t mkn[15] = {0x82, 0xDC, 0x82, 0xCE, 0x82, 0xBD, 0x82, 0xAB, 0};
            uint32_t fr = 15;
            float w = 0.85f;
            fwrite(mkn, 1, 15, vf);
            fwrite(&fr, 4, 1, vf);
            fwrite(&w, 4, 1, vf);
        }
        fclose(vf);
        assert(anydoll_load_vmd(e, vmd_path, err, sizeof err) == 0);
        assert(anydoll_has_vmd(e) == 1);
        anydoll_stop_vmd(e);
        assert(anydoll_has_vmd(e) == 0);
    }
    /* Test baked Robin authored motion library + Pose Studio manual sliders + 3D hit-zone touch + swipe impulse */
    assert(anydoll_load_motion_lib(e, "android/app/src/main/assets/robin_motions.umo") == 0);
    int nclips = anydoll_clip_count(e);
    assert(nclips >= 20);
    assert(anydoll_face_count(e) == 7);
    for (int p = 0; p < nclips; p++) anydoll_set_action_preset(e, p, p == 8 ? 1 : 0);
    anydoll_set_manual_bone(e, UNI_H_HEAD, 0.25f, -0.15f, 0.10f);
    anydoll_set_manual_expr(e, UNI_E_HAPPY, 0.75f);
    anydoll_set_manual_hips_y(e, -0.05f);
    anydoll_set_pose_lock(e, 1);
    anydoll_swipe_impulse(e, 45.0f, -12.0f);
    int z = anydoll_touch_at(e, 0.5f, 0.28f);
    printf("  OK: VMD + %d Real Robin Clips + Pose Studio + HitZone(0.5,0.28)=%d\n", nclips, z);
    anydoll_set_camera(e, 0.42f, -0.15f, 0.35f, 0.08f, -0.04f);
    float cam[5] = {0};
    anydoll_get_camera(e, cam);
    assert(fabsf(cam[0] - 0.42f) < 1e-4f && fabsf(cam[2] - 0.35f) < 1e-4f);
    /* Test v3.0 Direct On-Model 13-Handle IK Drag, Cloth Grab & Part Toggles (Universal) */
    {
        float hxyv[ANYDOLL_HANDLE_COUNT * 3];
        assert(anydoll_get_pose_handles(e, hxyv, ANYDOLL_HANDLE_COUNT) == ANYDOLL_HANDLE_COUNT);
        anydoll_drag_handle(e, 5, 0.35f, 0.40f, -20.0f, -35.0f); /* L Hand 2-Bone CCD IK */
        anydoll_drag_handle(e, 0, 0.50f, 0.25f, 18.0f, 10.0f);   /* Head FK drag */
        anydoll_twist_handle(e, 0, 0.2f);
        anydoll_grab_drag(e, 0.50f, 0.55f, 25.0f, -15.0f);
        assert(anydoll_part_count(e) > 0);
        anydoll_clear_direct_pose(e);
    }
    anydoll_reset_manual(e);

    /* 5. Test REAL 67.7MB Robin-in-C Pack if present */
    const char *robin_pack = getenv("ANYDOLL_ROBIN_PACK");
    const char *robin_look = getenv("ANYDOLL_ROBIN_LOOK");
    if (!robin_pack) robin_pack = "/tmp/robin_assets/robin.pack";
    if (!robin_look) robin_look = "/tmp/robin_assets/look.side";
    FILE *chk = fopen(robin_pack, "rb");
    if (!chk) {
        robin_pack = "/home/antigravity/robin-in-c/web/assets/robin.pack";
        robin_look = "/home/antigravity/robin-in-c/web/assets/look.side";
        chk = fopen(robin_pack, "rb");
    }
    if (chk) {
        fclose(chk);
        printf("[5/5] Testing REAL 67.7MB Robin-in-C Native Pack...\n");
        if (anydoll_load_robin_pack(e, robin_pack, robin_look, err, sizeof err) != 0) {
            fprintf(stderr, "FAIL Robin pack: %s\n", err);
            return 1;
        }
        anydoll_summary(e, sum, sizeof sum);
        printf("  OK: %s (textures=%d, actions=%d, faces=%d, parts=%d)\n",
               sum, anydoll_texture_count(e), anydoll_clip_count(e), anydoll_face_count(e), anydoll_part_count(e));
        assert(anydoll_texture_count(e) == 17);
        assert(anydoll_clip_count(e) >= 12);
        for (int i = 0; i < anydoll_clip_count(e); i++) {
            assert(strstr(anydoll_clip_name(e, i), "Authored_Wave") == NULL);
        }
        /* Verify Direct 13-Handle 2-Bone IK + Cloth Grab + Unlimited Zoom on REAL Robin! */
        float rxyv[ANYDOLL_HANDLE_COUNT * 3];
        assert(anydoll_get_pose_handles(e, rxyv, ANYDOLL_HANDLE_COUNT) == ANYDOLL_HANDLE_COUNT);
        anydoll_drag_handle(e, 8, 0.62f, 0.42f, 24.0f, -30.0f); /* Robin R Hand 2-Bone IK! */
        anydoll_drag_handle(e, 0, 0.50f, 0.25f, 15.0f, -8.0f);  /* Robin Head direct drag! */
        anydoll_grab_drag(e, 0.50f, 0.65f, 35.0f, -20.0f);      /* Robin Skirt/Hair direct grab! */
        anydoll_clear_direct_pose(e);
        anydoll_set_action_preset(e, 4, 1); /* Raw full-body clip playback! */
        anydoll_play_face(e, 0);
        anydoll_set_camera(e, 0.25f, -1.40f, 2.10f, 0.35f, -0.45f); /* Unlimited close-up zoom! */
        anydoll_get_camera(e, cam);
        assert(fabsf(cam[2] - 2.10f) < 1e-4f);

        /* Modular layer manifest + component masking + stocking state */
        {
            BodyPack pk; char perr[128] = {0};
            assert(body_load(&pk, robin_pack, perr, sizeof perr) == 0);
            ModularManifest man;
            assert(modular_manifest_build(&man, &pk) == 0);
            assert(man.n_layers >= 9);
            int shoes = modular_layer_index_by_id(&man, MODULAR_ID_SHOES);
            int halo = modular_layer_index_by_id(&man, MODULAR_ID_HALO);
            int wings = modular_layer_index_by_id(&man, MODULAR_ID_WINGS);
            int bracelet = modular_layer_index_by_id(&man, MODULAR_ID_BRACELET);
            assert(shoes >= 0 && halo >= 0 && wings >= 0 && bracelet >= 0);
            assert(man.layers[shoes].n_verts > 100);
            assert(man.layers[halo].n_verts > 20);
            assert(man.layers[wings].n_verts > 20);
            assert(man.layers[bracelet].n_verts > 20);
            assert(modular_visible(&man, shoes) == 1);
            modular_set_visible(&man, shoes, 0);
            assert(modular_shoes_hidden(&man) == 1);
            uint32_t nidx = pk.n_tris * 3;
            uint32_t *ib = (uint32_t *)malloc((size_t)nidx * sizeof(uint32_t));
            assert(ib);
            for (uint32_t m = 0; m < pk.n_meshes; m++) {
                const BodyMesh *me = &pk.meshes[m];
                for (uint32_t k = 0; k < me->n_tris * 3; k++)
                    ib[me->tri0 * 3 + k] = pk.tris[me->tri0 * 3 + k] + me->vert0;
            }
            modular_mask_indices(&man, ib, nidx);
            uint32_t hidden_tris = 0;
            for (uint32_t t = 0; t < pk.n_tris; t++)
                if (ib[3*t] == ib[3*t+1] && ib[3*t] == ib[3*t+2]) hidden_tris++;
            assert(hidden_tris > 50);
            free(ib);
            modular_stocking_apply_preset(&man.stockings, STOCKING_PRESET_SHEER_BLACK);
            assert(man.stockings.enabled == 1);
            assert(fabsf(man.stockings.denier - 20.0f) < 1e-4f);
            assert(fabsf(man.stockings.height_l - man.stockings.height_r) < 1e-5f);
            modular_stocking_set_leg_height(&man.stockings, STOCKING_LEG_LEFT, 0.28f);
            modular_stocking_set_leg_height(&man.stockings, STOCKING_LEG_RIGHT, 0.54f);
            assert(fabsf(man.stockings.height_l - 0.28f) < 1e-5f);
            assert(fabsf(man.stockings.height_r - 0.54f) < 1e-5f);
            assert(modular_stocking_bunch(&man.stockings, STOCKING_LEG_LEFT) >
                   modular_stocking_bunch(&man.stockings, STOCKING_LEG_RIGHT));
            assert(modular_stocking_bunch(&man.stockings, STOCKING_LEG_LEFT) > 0.40f);
            modular_stocking_set_shared_height(&man.stockings, 0.42f);
            assert(fabsf(man.stockings.height_l - 0.42f) < 1e-5f);
            assert(fabsf(man.stockings.height_r - 0.42f) < 1e-5f);
            assert(modular_stocking_bunch(&man.stockings, STOCKING_LEG_LEFT) < 1e-5f);
            modular_stocking_apply_preset(&man.stockings, STOCKING_PRESET_OVERKNEE_WHT);
            assert(man.stockings.height_mode == STOCKING_HEIGHT_OVERKNEE);
            modular_stocking_apply_preset(&man.stockings, STOCKING_PRESET_BARE);
            assert(man.stockings.enabled == 0);
            modular_manifest_reset(&man);
            assert(modular_visible(&man, shoes) == 1);
            modular_manifest_free(&man);
            body_free(&pk);
            printf("  OK: modular manifest + shoe mask + stocking presets\n");
        }
    } else {
        printf("[5/5] Skipping real Robin pack (not present).\n");
        /* Host-side stocking defaults still have to stay deterministic without the pack. */
        StockingState st;
        modular_stocking_defaults(&st);
        assert(st.enabled == 0 && fabsf(st.denier - 20.0f) < 1e-4f);
        modular_stocking_apply_preset(&st, STOCKING_PRESET_OPAQUE_BLACK);
        assert(st.enabled == 1 && fabsf(st.denier - 80.0f) < 1e-4f);
        modular_stocking_set_leg_height(&st, STOCKING_LEG_LEFT, 0.22f);
        modular_stocking_set_leg_height(&st, STOCKING_LEG_RIGHT, 0.70f);
        assert(fabsf(st.height_l - 0.22f) < 1e-5f && fabsf(st.height_r - 0.70f) < 1e-5f);
        assert(modular_stocking_bunch(&st, STOCKING_LEG_LEFT) > modular_stocking_bunch(&st, STOCKING_LEG_RIGHT));
    }

    anydoll_destroy(e);
    printf("ALL C11 ENGINE TESTS PASSED!\n");
    return 0;
}
