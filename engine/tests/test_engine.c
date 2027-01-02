/* test_engine.c: End-to-end C11 verification of Demo mascot, synthetic VRM 0.x, synthetic PMX 2.0, and real Robin pack. */
#include "../bridge/anydoll_engine.h"
#include "../universal/anydoll_types.h"
#include "../universal/hand_toe_pose.h"
#include "../robin_core/body.h"
#include "../robin_core/live_app.h"
#include "../robin_core/stocking_lab.h"
#include "../robin_core/gpu_profile.h"
#include "../universal/vmd_loader.h"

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
        float gax[10];
        assert(anydoll_get_gizmo_axes(e, 4, gax) == 1 && gax[8] > 0.5f);
        anydoll_transform_handle(e, 4, ANYDOLL_TOOL_MOVE, ANYDOLL_AXIS_X, 0.5f, 0.5f, 20.0f, 0.0f);
        anydoll_transform_handle(e, 8, ANYDOLL_TOOL_MOVE, ANYDOLL_AXIS_Y, 0.4f, 0.4f, 0.0f, -20.0f);
        anydoll_transform_handle(e, 8, ANYDOLL_TOOL_ROTATE, ANYDOLL_AXIS_Z, 0.4f, 0.4f, 15.0f, 0.0f);
        anydoll_grab_drag(e, 0.50f, 0.55f, 25.0f, -15.0f);
        assert(anydoll_part_count(e) > 0);
        anydoll_clear_direct_pose(e);
    }
    anydoll_reset_manual(e);

    /* 4b. Test Custom Looping Keyframe Animation Engine (.adanim JSON save/load) */
    {
        anydoll_anim_clear(e);
        anydoll_drag_handle(e, 8, 0.60f, 0.45f, 18.0f, -24.0f);
        assert(anydoll_anim_capture_key(e, 0.0f, 1) == 0);
        anydoll_drag_handle(e, 8, 0.65f, 0.30f, 30.0f, -45.0f);
        assert(anydoll_anim_capture_key(e, 1.5f, 4) == 1);
        assert(anydoll_anim_dup_key(e, 0, 3.0f) == 2);
        assert(anydoll_anim_key_count(e) == 3);
        anydoll_anim_set_playback(e, 1, 1, 1, 3.0f, 1.0f);
        anydoll_anim_seek(e, 0.75f);
        float ast[6];
        anydoll_anim_get_state(e, ast);
        assert(ast[0] > 0.5f && fabsf(ast[2] - 0.75f) < 1e-3f && fabsf(ast[3] - 3.0f) < 1e-3f);
        char json_buf[32768];
        int jlen = anydoll_anim_save_json(e, "UnitLoop", json_buf, sizeof json_buf);
        assert(jlen > 40 && strstr(json_buf, "\"adanim\"") != NULL && strstr(json_buf, "UnitLoop") != NULL);
        anydoll_anim_clear(e);
        assert(anydoll_anim_key_count(e) == 0);
        assert(anydoll_anim_load_json(e, json_buf) == 1);
        assert(anydoll_anim_key_count(e) == 3);
        anydoll_anim_clear(e);
        for (int pid = 0; pid < 4; pid++) {
        assert(anydoll_anim_load_preset(e, pid) == 1);
        assert(anydoll_anim_key_count(e) >= 3);
        char pjson[16384];
        int plen = anydoll_anim_save_json(e, "PresetTest", pjson, sizeof(pjson));
        assert(plen > 80);
        anydoll_anim_clear(e);
        assert(anydoll_anim_load_json(e, pjson) == 1);
        assert(anydoll_anim_key_count(e) >= 3);
    }
    anydoll_anim_clear(e);
    printf("  OK: Custom Loop Keyframe Engine (.adanim JSON save/load, SLERP & 4 Starter Presets) PASSED\n");
    }

    /* 4c. Test v3.9.90 Granular Face/Gaze, Single-Hand 30-Finger, Single-Foot Toe, Mirror & .adanim v2 Tracks */
    {
        /* Granular facial controls + persistent eye gaze */
        anydoll_reset_manual_expr(e);
        anydoll_set_manual_expr(e, UNI_E_BROW_L_UP, 0.85f);
        anydoll_set_manual_expr(e, UNI_E_BROW_R_ANGRY, 0.40f);
        anydoll_set_manual_expr(e, UNI_E_BLINK_L, 0.90f);
        anydoll_set_manual_expr(e, UNI_E_MTH_L_UP, 0.70f);
        anydoll_set_manual_expr(e, UNI_E_MTH_R_DOWN, 0.25f);
        anydoll_set_manual_expr(e, UNI_E_MTH_SHOUT, 0.50f);
        anydoll_set_manual_expr(e, UNI_E_TOOTH_SHOW, 0.60f);
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_BROW_L_UP) - 0.85f) < 1e-4f);
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_BLINK_L) - 0.90f) < 1e-4f);
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_MTH_L_UP) - 0.70f) < 1e-4f);
        anydoll_set_eye_gaze(e, 1, 0.55f, -0.30f, 0.40f, 0.20f);
        float gz[5] = {0};
        anydoll_get_eye_gaze(e, gz);
        assert(gz[0] > 0.5f && fabsf(gz[1] - 0.55f) < 1e-4f && fabsf(gz[2] + 0.30f) < 1e-4f);

        /* Single-hand independent control (Left Peace V, Right stays Neutral) */
        anydoll_reset_hand(e, 2);
        anydoll_set_hand_preset(e, 0, ANYDOLL_HAND_PRESET_PEACE);
        anydoll_set_finger(e, 0, 1, 0.10f, 0.35f);
        anydoll_set_wrist(e, 0, 0.20f, -0.15f, 0.10f);
        float hs_l[14] = {0}, hs_r[14] = {0};
        anydoll_get_hand_state(e, 0, hs_l);
        anydoll_get_hand_state(e, 1, hs_r);
        assert(fabsf(hs_l[1] - 0.10f) < 1e-4f && fabsf(hs_l[6] - 0.35f) < 1e-4f && fabsf(hs_l[10] - 0.20f) < 1e-4f);
        assert(fabsf(hs_r[1]) < 1e-4f && fabsf(hs_r[10]) < 1e-4f);

        /* Single-foot toe independent control (Left Curl, Right stays Neutral) */
        anydoll_reset_toe(e, 2);
        anydoll_set_toe_preset(e, 0, ANYDOLL_TOE_PRESET_CURL);
        anydoll_set_toe(e, 0, 0.75f, 0.10f, 0.60f, -0.20f);
        float ts_l[5] = {0}, ts_r[5] = {0};
        anydoll_get_toe_state(e, 0, ts_l);
        anydoll_get_toe_state(e, 1, ts_r);
        assert(fabsf(ts_l[0] - 0.75f) < 1e-4f && fabsf(ts_r[0]) < 1e-4f);

        /* One-click L/R pose mirroring + involution check */
        anydoll_mirror_pose(e, ANYDOLL_MIRROR_ALL);
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_BROW_R_UP) - 0.85f) < 1e-4f);
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_BROW_L_ANGRY) - 0.40f) < 1e-4f);
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_BLINK_R) - 0.90f) < 1e-4f);
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_MTH_R_UP) - 0.70f) < 1e-4f);
        anydoll_get_eye_gaze(e, gz);
        assert(fabsf(gz[1] + 0.55f) < 1e-4f); /* yaw flipped */
        anydoll_get_hand_state(e, 0, hs_l);
        anydoll_get_hand_state(e, 1, hs_r);
        assert(fabsf(hs_r[1] - 0.10f) < 1e-4f && fabsf(hs_r[10] - 0.20f) < 1e-4f && fabsf(hs_l[10]) < 1e-4f);
        anydoll_get_toe_state(e, 0, ts_l);
        anydoll_get_toe_state(e, 1, ts_r);
        assert(fabsf(ts_r[0] - 0.75f) < 1e-4f && fabsf(ts_l[0]) < 1e-4f);
        /* Mirror back -> involution */
        anydoll_mirror_pose(e, ANYDOLL_MIRROR_ALL);
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_BROW_L_UP) - 0.85f) < 1e-4f);
        anydoll_get_eye_gaze(e, gz);
        assert(fabsf(gz[1] - 0.55f) < 1e-4f);

        /* .adanim v2 keyframe tracks (body + hands + toes + 44 face slots + eye gaze) */
        anydoll_anim_clear(e);
        assert(anydoll_anim_capture_key(e, 0.0f, 1) == 0);
        anydoll_set_manual_expr(e, UNI_E_BROW_L_UP, 0.05f);
        anydoll_set_eye_gaze(e, 1, -0.45f, 0.30f, 0.40f, 0.20f);
        anydoll_set_hand_preset(e, 0, ANYDOLL_HAND_PRESET_FIST);
        assert(anydoll_anim_capture_key(e, 2.0f, 1) == 1);
        anydoll_anim_set_playback(e, 1, 1, 1, 2.0f, 1.0f);
        anydoll_anim_seek(e, 1.0f); /* midpoint interpolation */
        float mid_brow = anydoll_get_manual_expr(e, UNI_E_BROW_L_UP);
        assert(fabsf(mid_brow - 0.45f) < 0.05f);
        anydoll_get_eye_gaze(e, gz);
        assert(fabsf(gz[1] - 0.05f) < 0.05f);
        char v2_json[32768];
        int v2_len = anydoll_anim_save_json(e, "FaceHandLoop", v2_json, sizeof v2_json);
        assert(v2_len > 100 && strstr(v2_json, "\"adanim\"") != NULL && strstr(v2_json, "\"f\":") != NULL && strstr(v2_json, "\"g\":") != NULL);
        anydoll_anim_clear(e);
        anydoll_reset_manual_expr(e);
        anydoll_reset_hand(e, 2);
        anydoll_reset_toe(e, 2);
        assert(anydoll_anim_load_json(e, v2_json) == 1);
        assert(anydoll_anim_key_count(e) == 2);
        anydoll_anim_set_playback(e, 1, 1, 1, 2.0f, 1.0f);
        anydoll_anim_seek(e, 0.0f);
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_BROW_L_UP) - 0.85f) < 0.02f);
        anydoll_get_eye_gaze(e, gz);
        assert(fabsf(gz[1] - 0.55f) < 0.02f);
        anydoll_anim_clear(e);
        anydoll_reset_manual_expr(e);
        anydoll_reset_hand(e, 2);
        anydoll_reset_toe(e, 2);
        /* v3.9.91: Verify detail handles (10 fingers + 10 toes) & post-keyframe unlocked dragging */
        float f_xyv[30] = {0}, t_xyv[30] = {0};
        assert(anydoll_get_detail_handles(e, ANYDOLL_DETAIL_FINGERS, f_xyv, 10) == 10);
        assert(anydoll_get_detail_handles(e, ANYDOLL_DETAIL_TOES, t_xyv, 10) == 10);
        anydoll_anim_clear(e);
        anydoll_set_manual_expr(e, UNI_E_AA, 0.1f);
        assert(anydoll_anim_capture_key(e, 0.0f, 1) == 0);
        anydoll_anim_set_playback(e, 1, 0, 1, 3.0f, 1.0f); /* paused after keyframe capture! */
        anydoll_set_manual_expr(e, UNI_E_AA, 0.85f);
        anydoll_drag_handle(e, 8, 0.65f, 0.40f, 25.0f, -35.0f);
        /* Must NOT revert while paused */
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_AA) - 0.85f) < 1e-4f);
        /* Verify arm CCD IK does NOT fold Chest/Head on rigs without Clavicle (Demo mascot) */
        anydoll_clear_direct_pose(e);
        float h_before[ANYDOLL_HANDLE_COUNT * 3], h_after[ANYDOLL_HANDLE_COUNT * 3];
        assert(anydoll_get_pose_handles(e, h_before, ANYDOLL_HANDLE_COUNT) == ANYDOLL_HANDLE_COUNT);
        for (int s = 0; s < 5; s++) {
            anydoll_transform_handle(e, 12, ANYDOLL_TOOL_MOVE, ANYDOLL_AXIS_Y, 0.35f, 0.30f, 0.0f, -45.0f);
        }
        assert(anydoll_get_pose_handles(e, h_after, ANYDOLL_HANDLE_COUNT) == ANYDOLL_HANDLE_COUNT);
        /* Head (0) must stay steady while Right Hand (12) moves up */
        assert(fabsf(h_after[0] - h_before[0]) < 0.02f && fabsf(h_after[1] - h_before[1]) < 0.02f);
        assert(h_after[12 * 3 + 1] < h_before[12 * 3 + 1] - 0.02f);
        anydoll_clear_direct_pose(e);
        printf("  OK: v3.9.92 Face/Gaze, Single-Hand 30-Finger, Toe, Mirror, Arm-IK Isolation & .adanim v2 PASSED\n");
    }

    /* 5. Test REAL 67.7MB Robin-in-C Pack if present */
    const char *robin_pack = "android/app/src/main/assets/robin_builtin/robin.pack";
    const char *robin_look = "android/app/src/main/assets/robin_builtin/look.side";
    FILE *chk = fopen(robin_pack, "rb");
    if (!chk) {
        robin_pack = "/home/antigravity/robin-in-c/web/assets/robin.pack";
        robin_look = "/home/antigravity/robin-in-c/web/assets/look.side";
        chk = fopen(robin_pack, "rb");
    }
    if (chk) {
        fclose(chk);
        printf("[5/5] Testing REAL Robin-in-C Native Pack (%s)...\n", robin_pack);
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
        /* Verify Direct 21-Handle IK + 10-Finger/10-Toe Detail Handles + Cloth Grab + Unlimited Zoom on REAL Robin! */
        float rxyv[ANYDOLL_HANDLE_COUNT * 3];
        assert(anydoll_get_pose_handles(e, rxyv, ANYDOLL_HANDLE_COUNT) == ANYDOLL_HANDLE_COUNT);
        float rf_xyv[30] = {0}, rt_xyv[30] = {0};
        assert(anydoll_get_detail_handles(e, ANYDOLL_DETAIL_FINGERS, rf_xyv, 10) == 10);
        assert(anydoll_get_detail_handles(e, ANYDOLL_DETAIL_TOES, rt_xyv, 10) == 10);
        anydoll_drag_handle(e, 12, 0.35f, 0.42f, -24.0f, -30.0f); /* Robin R Hand CCD IK */
        anydoll_drag_handle(e, 0, 0.50f, 0.25f, 15.0f, -8.0f);    /* Robin Head direct drag */
        anydoll_grab_drag(e, 0.50f, 0.65f, 35.0f, -20.0f);        /* Robin Skirt/Hair direct grab */

        /* Verify BOTH Left & Right Robin Hands curl symmetrically (fixes Right Hand Fist hyperextension) */
        float ql[4], qr[4];
        htp_robin_finger_quat(0, 2, 0, 0.98f, 0.0f, ql);
        htp_robin_finger_quat(1, 2, 0, 0.98f, 0.0f, qr);
        assert(ql[3] > 0.4f && qr[3] > 0.4f && fabsf(ql[3] - qr[3]) < 1e-4f);

        /* Verify Hand/Wrist + Toe/Ball + Mirror + .adanim v2 Face/Gaze on REAL Robin */
        anydoll_set_hand_preset(e, ANYDOLL_SIDE_BOTH, ANYDOLL_HAND_PRESET_FIST);
        anydoll_set_wrist(e, ANYDOLL_SIDE_LEFT, 0.25f, 0.10f, -0.15f);
        anydoll_set_wrist(e, ANYDOLL_SIDE_LEFT, 0.0f, 0.0f, 0.0f); /* Must cleanly clear */
        anydoll_set_toe_preset(e, ANYDOLL_SIDE_BOTH, ANYDOLL_TOE_PRESET_TIPTOE);
        anydoll_set_toe(e, ANYDOLL_SIDE_LEFT, 0.0f, 0.0f, 0.0f, 0.0f);
        anydoll_set_manual_expr(e, UNI_E_BLINK_L, 0.95f);
        anydoll_set_eye_gaze(e, 1, 0.50f, -0.25f, 0.35f, 0.10f);
        anydoll_mirror_pose(e, ANYDOLL_MIRROR_ALL);
        assert(fabsf(anydoll_get_manual_expr(e, UNI_E_BLINK_R) - 0.95f) < 1e-4f);
        float rgz[5] = {0};
        anydoll_get_eye_gaze(e, rgz);
        assert(rgz[0] > 0.5f && fabsf(rgz[1] + 0.50f) < 1e-4f);
        /* .adanim v2 face track roundtrip + gaze unlock on key without gaze */
        anydoll_anim_clear(e);
        assert(anydoll_anim_capture_key(e, 0.0f, 1) == 0);
        anydoll_reset_manual_expr(e);
        assert(anydoll_anim_capture_key(e, 2.0f, 1) == 1);
        char rjson[32768];
        int rjlen = anydoll_anim_save_json(e, "RobinV2", rjson, sizeof rjson);
        assert(rjlen > 100 && strstr(rjson, "\"version\":2") != NULL);
        anydoll_anim_seek(e, 2.0f);
        assert(anydoll_get_manual_expr(e, UNI_E_BLINK_R) < 0.01f);
        anydoll_get_eye_gaze(e, rgz);
        assert(rgz[0] < 0.5f); /* Gaze lock properly released on keyframe without gaze */
        anydoll_anim_clear(e);
        anydoll_clear_direct_pose(e);

        anydoll_set_action_preset(e, 4, 1); /* Raw full-body clip playback! */
        anydoll_play_face(e, 0);
        anydoll_set_camera(e, 0.25f, -1.40f, 2.10f, 0.35f, -0.45f); /* Unlimited close-up zoom! */
        anydoll_get_camera(e, cam);
        assert(fabsf(cam[2] - 2.10f) < 1e-4f);
        printf("  OK: REAL Robin Pack Full v3.9.92 Verification PASSED\n");
    } else {
        printf("[5/5] Skipping real Robin pack (not present).\n");
    }

    /* 6. Test v3.9.97 Full-Modality Hybrid Eulerian-Lagrangian Fluid Physics */
    {
        printf("[6/6] Testing v3.9.97 Full-Modality Fluid Physics (Robin / Demo / VRM / PMX)...\n");
        float lp[10] = {0};
        anydoll_set_stocking_liquid(e, 6.5f, 0.036f, 1.3f, 1.05f, 1.2f, 0.0f, 0.88f, 0.96f, 1.0f, 0.34f);
        anydoll_get_stocking_liquid(e, lp);
        assert(fabsf(lp[0] - 6.5f) < 1e-4f && fabsf(lp[1] - 0.036f) < 1e-4f);
        assert(fabsf(lp[5] - 0.0f) < 1e-4f && fabsf(lp[9] - 0.34f) < 1e-4f);

        /* 6a. Robin (Full Outfit / Stocking OFF) */
        if (chk) {
            anydoll_set_stocking(e, 0, 0.08f, 0.07f, 0.09f, 20.0f, 0, 0.98f, 0.98f);
            anydoll_stocking_dry_all(e);
            assert(anydoll_stocking_wet_ml(e) < 1e-5f);
            assert(anydoll_stocking_active_drops(e) == 0);
            anydoll_stocking_splash_demo(e);
            for (int f = 0; f < 45; f++) anydoll_step_and_render(e, 1.0 / 60.0);
            float r_wet = anydoll_stocking_wet_ml(e);
            int r_drops = anydoll_stocking_active_drops(e);
            assert(r_wet > 0.2f && r_drops > 4);
            /* Drizzle + Slow-mo mode check */
            anydoll_stocking_dry_all(e);
            anydoll_set_stocking_liquid_modes(e, 1, 0);
            for (int f = 0; f < 45; f++) anydoll_step_and_render(e, 1.0 / 60.0);
            assert(anydoll_stocking_active_drops(e) > 0 && anydoll_stocking_wet_ml(e) > 0.0f);
            anydoll_set_stocking_liquid_modes(e, 0, 1);
            for (int f = 0; f < 15; f++) anydoll_step_and_render(e, 1.0 / 60.0);
            anydoll_set_stocking_liquid_modes(e, 0, 0);
            anydoll_stocking_dry_all(e);
            assert(anydoll_stocking_wet_ml(e) < 1e-5f && anydoll_stocking_active_drops(e) == 0);
            printf("  OK: Robin bare/full-outfit fluid + drizzle + slow-mo PASSED (wet=%.2f ml, drops=%d)\n", r_wet, r_drops);
        }

        /* 6b. Universal Built-in Demo (Aether-Chan) + screen-space Möller-Trumbore splash raycast */
        assert(anydoll_load_demo(e, err, sizeof err) == 0);
        anydoll_gl_resize(e, 1080, 1920);
        anydoll_set_stocking_liquid(e, 7.0f, 0.036f, 1.3f, 1.0f, 1.1f, 0.0f, 0.88f, 0.96f, 1.0f, 0.34f);
        anydoll_stocking_dry_all(e);
        anydoll_step_and_render(e, 1.0 / 60.0);
        int demo_hit = 0;
        for (int ti = 0; ti < 5 && !demo_hit; ti++) {
            demo_hit = anydoll_stocking_splash_at(e, 0.50f, 0.40f + ti * 0.06f);
        }
        assert(demo_hit == 1);
        anydoll_stocking_splash_demo(e);
        for (int f = 0; f < 50; f++) anydoll_step_and_render(e, 1.0 / 60.0);
        float d_wet = anydoll_stocking_wet_ml(e);
        int d_drops = anydoll_stocking_active_drops(e);
        assert(d_wet > 0.2f && d_drops > 4);
        /* Rain drizzle on Universal Demo */
        anydoll_stocking_dry_all(e);
        anydoll_set_stocking_liquid_modes(e, 1, 0);
        for (int f = 0; f < 40; f++) anydoll_step_and_render(e, 1.0 / 60.0);
        assert(anydoll_stocking_active_drops(e) > 0);
        anydoll_set_stocking_liquid_modes(e, 0, 0);
        anydoll_stocking_dry_all(e);
        printf("  OK: Universal Demo fluid + raycast splash + drizzle PASSED (wet=%.2f ml, drops=%d)\n", d_wet, d_drops);

        /* 6c. Universal VRM 0.x */
        assert(anydoll_load_glb_vrm(e, vrm_path, err, sizeof err) == 0);
        anydoll_stocking_dry_all(e);
        anydoll_stocking_splash_demo(e);
        for (int f = 0; f < 30; f++) anydoll_step_and_render(e, 1.0 / 60.0);
        assert(anydoll_stocking_wet_ml(e) > 0.1f && anydoll_stocking_active_drops(e) > 2);
        anydoll_stocking_dry_all(e);
        assert(anydoll_stocking_wet_ml(e) < 1e-5f);

        /* 6d. Universal MMD PMX 2.0 */
        assert(anydoll_load_pmx(e, pmx_path, err, sizeof err) == 0);
        anydoll_stocking_dry_all(e);
        anydoll_stocking_splash_demo(e);
        for (int f = 0; f < 30; f++) anydoll_step_and_render(e, 1.0 / 60.0);
        assert(anydoll_stocking_wet_ml(e) > 0.1f && anydoll_stocking_active_drops(e) > 2);
        anydoll_stocking_dry_all(e);
        assert(anydoll_stocking_wet_ml(e) < 1e-5f);
        printf("  OK: Universal VRM 0.x & PMX 2.0 fluid simulation PASSED\n");
    }

    /* 7. Test v3.9.98 Unrestricted 360° Free Camera, 7 Presets, Open-Mouth & 3D Outer-Skirt Fluid */
    {
        printf("[7/7] Testing v3.9.98 Unrestricted 360° Camera, 7 Presets & 3D Analytical Fluid...\n");
        /* 7a. Universal 360-degree unrestricted pitch & world-space pivot pan + 7 presets */
        assert(anydoll_load_demo(e, err, sizeof err) == 0);
        anydoll_gl_resize(e, 1080, 1920);
        anydoll_set_camera(e, 0.5f, 2.35f, 3.2f, 0.8f, -0.6f);
        anydoll_get_camera(e, cam);
        assert(fabsf(cam[1] - 2.35f) < 1e-4f); /* Pitch > 90 deg preserved without clamp! */
        assert(fabsf(cam[2] - 3.2f) < 1e-4f);
        for (int p = 0; p < 7; p++) {
            anydoll_preset(e, p);
            anydoll_get_camera(e, cam);
            assert(isfinite(cam[0]) && isfinite(cam[1]) && isfinite(cam[2]));
        }
        anydoll_pan(e, 120.0f, -80.0f);
        anydoll_orbit(e, 240.0f, 320.0f);
        anydoll_get_camera(e, cam);
        assert(isfinite(cam[0]) && isfinite(cam[1]) && isfinite(cam[3]) && isfinite(cam[4]));

        /* 7b. Real Robin 360-degree camera + 7 presets + Open-Mouth & Outer-Skirt 3D fluid */
        if (chk) {
            assert(anydoll_load_robin_pack(e, robin_pack, robin_look, err, sizeof err) == 0);
            anydoll_set_camera(e, 0.0f, 2.40f, 2.80f, 0.4f, -0.3f);
            anydoll_get_camera(e, cam);
            assert(fabsf(cam[1] - 2.40f) < 1e-4f);
            for (int p = 0; p < 7; p++) {
                anydoll_preset(e, p);
                anydoll_get_camera(e, cam);
                assert(isfinite(cam[0]) && isfinite(cam[1]) && isfinite(cam[2]));
            }
            /* Open mouth & splash head/face + outer skirt */
            anydoll_set_manual_expr(e, UNI_E_AA, 0.95f);
            anydoll_stocking_dry_all(e);
            anydoll_stocking_splash_at(e, 0.50f, 0.08f); /* Head/Face/Open-Mouth splash */
            anydoll_stocking_splash_demo(e);
            for (int f = 0; f < 40; f++) anydoll_step_and_render(e, 1.0 / 60.0);
            assert(anydoll_stocking_active_drops(e) > 8);
            assert(anydoll_stocking_wet_ml(e) > 0.3f);
            anydoll_reset_manual_expr(e);
            anydoll_stocking_dry_all(e);
        }
        printf("  OK: v3.9.98 Unrestricted 360° Camera + 7 Presets + 3D Fluid PASSED\n");
    }

    /* 8. Test v3.9.99 Full-Modality Scalloped Lace Stockings, Studio Lighting/Bloom/DOF & Fluid 2.0 */
    {
        printf("[8/8] Testing v3.9.99 Full-Modality Lace Stockings, Studio Lighting & Fluid 2.0...\n");
        /* 8a. Universal Demo full-modality stockings + scalloped lace cuff + studio lighting/post-FX */
        assert(anydoll_load_demo(e, err, sizeof err) == 0);
        anydoll_set_stocking(e, 1, 0.08f, 0.07f, 0.09f, 0.38f, 1, 0.75f, 0.75f);
        float st[8] = {0};
        anydoll_get_stocking(e, st);
        assert(st[0] > 0.5f && fabsf(st[4] - 0.38f) < 1e-4f && fabsf(st[5] - 1.0f) < 1e-4f);
        assert(fabsf(st[6] - 0.75f) < 1e-4f && fabsf(st[7] - 0.75f) < 1e-4f);

        anydoll_set_studio_lighting(e, -45.0f, 38.0f, 0.72f, 0.44f, 0.35f);
        float lt[5] = {0};
        anydoll_get_studio_lighting(e, lt);
        assert(fabsf(lt[0] + 45.0f) < 1e-4f && fabsf(lt[1] - 38.0f) < 1e-4f);
        assert(fabsf(lt[2] - 0.72f) < 1e-4f && fabsf(lt[3] - 0.44f) < 1e-4f && fabsf(lt[4] - 0.35f) < 1e-4f);
        /* Neon mode sentinel (>1.5 -> 2.0) */
        anydoll_set_studio_lighting(e, 135.0f, 22.0f, 2.0f, 0.65f, 0.50f);
        anydoll_get_studio_lighting(e, lt);
        assert(fabsf(lt[2] - 2.0f) < 1e-4f);

        /* Fluid 2.0 gyro tilt + viscous open-mouth strands on Universal */
        anydoll_set_gyro(e, 0.95f, 0.25f);
        anydoll_set_manual_expr(e, UNI_E_AA, 0.72f);
        anydoll_set_stocking_liquid(e, 6.0f, 0.032f, 3.2f, 1.1f, 0.8f, 0.0f, 0.99f, 0.98f, 0.95f, 0.85f);
        anydoll_stocking_splash_demo(e);
        for (int f = 0; f < 25; f++) anydoll_step_and_render(e, 1.0 / 60.0);
        assert(anydoll_stocking_active_drops(e) > 2);
        anydoll_set_gyro(e, 0.0f, 0.0f);
        anydoll_stocking_dry_all(e);
        anydoll_reset_manual_expr(e);

        /* 8b. Real Robin: Lace cuff + Studio Lighting + Gyro-coupled Fluid 2.0 */
        if (chk) {
            assert(anydoll_load_robin_pack(e, robin_pack, robin_look, err, sizeof err) == 0);
            anydoll_set_stocking(e, 1, 0.075f, 0.065f, 0.080f, 0.36f, 1, 0.76f, 0.76f);
            anydoll_set_studio_lighting(e, 48.0f, 28.0f, 0.38f, 0.40f, 0.42f);
            anydoll_set_manual_expr(e, UNI_E_AA, 0.65f);
            anydoll_set_gyro(e, -0.85f, 0.15f);
            anydoll_set_stocking_liquid(e, 5.5f, 0.030f, 2.8f, 1.05f, 0.9f, 0.0f, 0.99f, 0.98f, 0.95f, 0.88f);
            anydoll_stocking_splash_at(e, 0.50f, 0.12f);
            anydoll_stocking_splash_demo(e);
            for (int f = 0; f < 30; f++) anydoll_step_and_render(e, 1.0 / 60.0);
            assert(anydoll_stocking_active_drops(e) > 6);
            assert(anydoll_stocking_wet_ml(e) > 0.25f);
            anydoll_set_gyro(e, 0.0f, 0.0f);
            anydoll_stocking_dry_all(e);
            anydoll_reset_manual_expr(e);
        }
        printf("  OK: v3.9.99 Full-Modality Lace Stockings + Studio Lighting + Fluid 2.0 PASSED\n");
    }

    /* 9. Test v3.9.100 Pantyhose 2.0 + 8 Hosiery/Sock Materials (0..7) + Material-Aware Wet Fluid */
    {
        printf("[9/9] Testing v3.9.100 Pantyhose 2.0 & 8 Sock Materials (0..7) on Universal + Robin...\n");
        assert(anydoll_load_demo(e, err, sizeof err) == 0);
        for (int st_i = 0; st_i < 8; st_i++) {
            float lvl = (st_i == 0 || st_i == 5) ? 0.98f : (st_i == 4 ? 0.44f : (st_i == 6 ? 0.38f : 0.72f));
            anydoll_set_stocking(e, 1, 0.95f, 0.96f, 0.98f, 0.85f, st_i, lvl, lvl);
            float out8[8] = {0};
            anydoll_get_stocking(e, out8);
            assert(out8[0] > 0.5f && fabsf(out8[5] - (float)st_i) < 1e-4f);
            assert(fabsf(out8[6] - lvl) < 1e-4f && fabsf(out8[7] - lvl) < 1e-4f);
        }
        /* Clamp safety checks */
        anydoll_set_stocking(e, 1, 0.1f, 0.1f, 0.1f, 0.4f, 12, 0.9f, 0.9f);
        float cl8[8] = {0};
        anydoll_get_stocking(e, cl8);
        assert(fabsf(cl8[5] - 7.0f) < 1e-4f);
        anydoll_set_stocking(e, 1, 0.1f, 0.1f, 0.1f, 0.4f, -3, 0.9f, 0.9f);
        anydoll_get_stocking(e, cl8);
        assert(fabsf(cl8[5] - 0.0f) < 1e-4f);

        /* Wet combed cotton (style 4, high absorption 2.2) stepping on Universal */
        anydoll_set_stocking(e, 1, 0.95f, 0.96f, 0.98f, 0.88f, 4, 0.46f, 0.46f);
        anydoll_set_stocking_liquid(e, 5.0f, 0.035f, 1.15f, 1.0f, 2.20f, 0.0f, 0.88f, 0.94f, 0.99f, 0.08f);
        anydoll_stocking_splash_demo(e);
        for (int f = 0; f < 25; f++) anydoll_step_and_render(e, 1.0 / 60.0);
        assert(anydoll_stocking_wet_ml(e) > 0.15f);
        anydoll_stocking_dry_all(e);

        if (chk) {
            assert(anydoll_load_robin_pack(e, robin_pack, robin_look, err, sizeof err) == 0);
            for (int st_i = 0; st_i < 8; st_i++) {
                float lvl = (st_i == 0 || st_i == 5) ? 0.98f : (st_i == 6 ? 0.38f : 0.72f);
                anydoll_set_stocking(e, 1, 0.12f, 0.11f, 0.14f, 0.45f, st_i, lvl, lvl);
                float out8[8] = {0};
                anydoll_get_stocking(e, out8);
                assert(fabsf(out8[5] - (float)st_i) < 1e-4f);
            }
            /* Wet knit slouch sock (style 6, absorption 2.35) stepping on real Robin */
            anydoll_set_stocking(e, 1, 0.94f, 0.94f, 0.95f, 0.92f, 6, 0.38f, 0.38f);
            anydoll_set_stocking_liquid(e, 4.8f, 0.036f, 1.25f, 1.0f, 2.35f, 0.0f, 0.88f, 0.94f, 0.99f, 0.08f);
            anydoll_stocking_splash_demo(e);
            for (int f = 0; f < 25; f++) anydoll_step_and_render(e, 1.0 / 60.0);
            assert(anydoll_stocking_wet_ml(e) > 0.15f);
            anydoll_stocking_dry_all(e);
        }
        printf("  OK: v3.9.100 Pantyhose 2.0 & 8 Sock Materials (0..7) + Wet Cotton/Slouch PASSED\n");
    }

    {
        printf("[10/10] Testing v3.9.103 Monotonic Rheology, Posed Strands & Real-Mesh Fit...\n");
        float vs[3] = { 1.4f, 4.5f, 8.0f }, drop2s[3], drop10s[3], visc_n[3];
        for (int a = 0; a < 3; a++) {
            static StockingLab lab;
            memset(&lab, 0, sizeof lab);
            stocking_lab_init(&lab);
            stocking_lab_set_bounds(&lab, 0.0f, 0.9f, 1.5f, 0.12f, 0.12f, 0.0f, 0);
            stocking_lab_set_liquid(&lab, 10.0f, 0.03f, vs[a], 0.8f, 1.0f, 0.0f, 0.8f, 0.9f, 1.0f, 0.6f);
            float rest[3] = { 0.1f, 0.78f, 0.08f };
            for (int i = 0; i < 4; i++) stocking_lab_splash(&lab, rest, 1.0f);
            float y0 = 0.0f; int n0 = 0;
            for (int i = 0; i < SLAB_MAX_GPU_DROPS; i++) if (lab.drops3d[i].active) { y0 += lab.drops3d[i].pos[1]; n0++; }
            /* Measure 2.0s active slide before water reaches the ankle */
            for (int f = 0; f < 120; f++) stocking_lab_step(&lab, 1.0f / 60.0f);
            float y2 = 0.0f; int n2 = 0;
            for (int i = 0; i < SLAB_MAX_GPU_DROPS; i++) if (lab.drops3d[i].active) {
                assert(isfinite(lab.drops3d[i].pos[1]));
                y2 += lab.drops3d[i].pos[1]; n2++;
            }
            drop2s[a] = (n0 && n2) ? (y0 / n0 - y2 / n2) : 0.0f;
            /* Continue to 10.0s to verify sustained high-viscosity slow creep */
            for (int f = 0; f < 480; f++) stocking_lab_step(&lab, 1.0f / 60.0f);
            float y10 = 0.0f; int n10 = 0;
            for (int i = 0; i < SLAB_MAX_GPU_DROPS; i++) if (lab.drops3d[i].active) {
                assert(isfinite(lab.drops3d[i].pos[1]));
                y10 += lab.drops3d[i].pos[1]; n10++;
            }
            drop10s[a] = (n0 && n10) ? (y0 / n0 - y10 / n10) : 0.0f;
            float ubo[SLAB_UBO_FLOATS];
            stocking_lab_pack_gpu_ubo(&lab, ubo);
            visc_n[a] = ubo[7]; /* fd_mouth.w carries normalized visc_n [0..1] */
        }
        printf("  Viscosity 2s slide: %.1f / %.1f / %.1f mm (visc 1.4/4.5/8.0), 10s high-visc creep: %.1f mm, visc_n=%.2f/%.2f/%.2f\n",
               drop2s[0] * 1000.0f, drop2s[1] * 1000.0f, drop2s[2] * 1000.0f,
               drop10s[2] * 1000.0f, visc_n[0], visc_n[1], visc_n[2]);
        fflush(stdout);
        /* Strictly monotonic 1.4 > 4.5 > 8.0 over 2s, and high viscosity creeps 20..140mm over 10s (never frozen dead) */
        assert(drop2s[0] > drop2s[1] + 0.020f);
        assert(drop2s[1] > drop2s[2] + 0.015f);
        assert(drop10s[2] > 0.020f && drop10s[2] < 0.140f);
        assert(visc_n[0] < visc_n[1] && visc_n[1] < visc_n[2]);

        /* Verify posed mouth & body strands transform out of T-pose rest space */
        {
            static StockingLab plab;
            memset(&plab, 0, sizeof plab);
            stocking_lab_init(&plab);
            stocking_lab_set_liquid(&plab, 10.0f, 0.03f, 6.5f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 1.0f, 0.7f);
            float m_rest[3]  = { 0.0f, 1.354f, 0.0655f };
            float m_posed[3] = { 0.35f, 1.25f, 0.22f };
            float h_axes[9]  = { 1,0,0, 0,1,0, 0,0,1 };
            stocking_lab_set_scene_state_ex(&plab, 1, 0.9f, m_rest, m_posed, h_axes);
            plab.mouth_wetness = 0.85f;
            float strand_buf[SLAB_MAX_AIR * 8];
            int ns = stocking_lab_pack_strands(&plab, strand_buf, 0, SLAB_MAX_AIR);
            assert(ns >= 2);
            /* Mouth strand must be anchored near m_posed.x (0.35), NOT m_rest.x (0.0) */
            assert(fabsf(strand_buf[0] - m_posed[0]) < 0.05f);
        }

        /* Verify real Robin mesh profile avoids skirt hem overshoot & mouth nose-floating */
        if (chk) {
            assert(anydoll_load_robin_pack(e, robin_pack, robin_look, err, sizeof err) == 0);
            anydoll_step_and_render(e, 1.0 / 60.0);
            /* Profile built on load: skirt hem ~0.62m (not 0.518m), mouth_rest z ~0.0655m (not 0.092m) */
            /* Tested directly via stocking_lab_build_profile on robin_pk */
            BodyPack rpk;
            memset(&rpk, 0, sizeof rpk);
            assert(body_load(&rpk, robin_pack, err, sizeof err) == 0);
            static StockingLab rlab;
            memset(&rlab, 0, sizeof rlab);
            stocking_lab_init(&rlab);
            stocking_lab_build_profile(&rlab, rpk.pt_pos, rpk.n_points, 1);
            assert(rlab.has_profile == 1);
            assert(rlab.y_skirt_hem > 0.58f && rlab.y_skirt_hem < 0.70f);
            body_free(&rpk);
        }
        printf("  OK: v3.9.103 Monotonic Rheology, Posed Strands & Real-Mesh Fit PASSED\n");
    }

    /* 11. Test v3.9.104 P0 120Hz Silkiness (VMD Bezier, Spring Camera, GPU Skinning Parity, Mobile Shadow Cap) */
    {
        printf("[11/11] Testing v3.9.104 P0 (VMD Bezier, 120Hz Spring Camera, GPU Skinning Parity & Mobile Profile)...\n");
        /* 11a. VMD Cubic Bezier solver: linear, ease-in-out S-curve, and monotonicity */
        assert(fabsf(vmd_eval_bezier(0.5f, 20, 20, 107, 107) - 0.5f) < 1e-4f);
        assert(fabsf(vmd_eval_bezier(0.5f, 0, 0, 0, 0) - 0.5f) < 1e-4f);
        float b25 = vmd_eval_bezier(0.25f, 100, 10, 27, 117);
        float b50 = vmd_eval_bezier(0.50f, 100, 10, 27, 117);
        float b75 = vmd_eval_bezier(0.75f, 100, 10, 27, 117);
        assert(b25 < 0.12f && b50 > 0.40f && b50 < 0.60f && b75 > 0.88f);
        float prev_b = 0.0f;
        for (int k = 1; k <= 20; k++) {
            float cur_b = vmd_eval_bezier((float)k / 20.0f, 95, 12, 32, 115);
            assert(cur_b >= prev_b - 1e-5f && cur_b <= 1.0f + 1e-5f);
            prev_b = cur_b;
        }

        /* 11b. Critically-damped spring camera at 120Hz (smooth glide, zero overshoot, immediate set_camera) */
        assert(anydoll_load_demo(e, err, sizeof err) == 0);
        anydoll_gl_resize(e, 1080, 1920);
        anydoll_set_camera(e, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        anydoll_orbit(e, -100.0f, 0.0f); /* positive dyaw = +0.65 rad */
        float c0[5], c1[5], c_end[5];
        anydoll_get_camera(e, c0);
        assert(c0[0] > 0.30f && c0[0] < 0.45f); /* 55% immediate response */
        anydoll_step_and_render(e, 1.0 / 120.0);
        anydoll_get_camera(e, c1);
        assert(c1[0] > c0[0]); /* Spring smoothly glides toward target */
        for (int f = 0; f < 60; f++) anydoll_step_and_render(e, 1.0 / 120.0);
        anydoll_get_camera(e, c_end);
        assert(fabsf(c_end[0] - 0.65f) < 0.005f); /* Settled cleanly at full 0.65 rad with zero overshoot */
        anydoll_set_camera(e, 0.1f, -0.2f, 0.5f, 0.0f, 0.0f);
        anydoll_step_and_render(e, 1.0 / 120.0);
        anydoll_get_camera(e, c1);
        assert(fabsf(c1[0] - 0.1f) < 1e-4f && fabsf(c1[2] - 0.5f) < 1e-4f);

        /* 11c. GLES3 GPU Hardware Skinning (mat3x4 UBO) exact math parity & lazy CPU skip */
        UniModel dm;
        memset(&dm, 0, sizeof dm);
        assert(uni_build_demo_mascot(&dm, err, sizeof err) == 0);
        UniAnimState ast;
        assert(uni_anim_init(&ast, &dm) == 0);
        uni_anim_set_manual_bone(&ast, UNI_H_L_UPPER_ARM, 0.45f, -0.60f, 0.30f);
        uni_anim_set_manual_bone(&ast, UNI_H_HEAD, -0.35f, 0.25f, 0.15f);
        ast.defer_cpu_skin = 1;
        uni_anim_step(&ast, &dm, 1.0 / 120.0);
        assert(ast.cpu_skin_dirty == 1); /* CPU LBS was genuinely skipped! */
        uni_anim_ensure_cpu_skin(&dm, &ast);
        assert(ast.cpu_skin_dirty == 0);
        float max_perr = 0.0f, max_nerr = 0.0f;
        const float *srcp = ast.any_morph ? ast.morphed_pos : dm.rest_pos;
        for (uint32_t v = 0; v < dm.n_verts; v++) {
            float r0[4] = {0}, r1[4] = {0}, r2[4] = {0}, wsum = 0.0f;
            for (int k = 0; k < 4; k++) {
                float w = dm.weights[v*4 + k];
                uint16_t b = dm.joints[v*4 + k];
                if (w <= 1e-6f || b >= dm.n_bones) continue;
                const float *d = ast.bone_skin + 16 * (size_t)b;
                r0[0]+=w*d[0]; r0[1]+=w*d[4]; r0[2]+=w*d[8];  r0[3]+=w*d[12];
                r1[0]+=w*d[1]; r1[1]+=w*d[5]; r1[2]+=w*d[9];  r1[3]+=w*d[13];
                r2[0]+=w*d[2]; r2[1]+=w*d[6]; r2[2]+=w*d[10]; r2[3]+=w*d[14];
                wsum += w;
            }
            float gx = srcp[3*v], gy = srcp[3*v+1], gz = srcp[3*v+2];
            float gnx = dm.rest_nrm[3*v], gny = dm.rest_nrm[3*v+1], gnz = dm.rest_nrm[3*v+2];
            if (wsum > 1e-4f) {
                float inv = 1.0f / wsum;
                float px = (r0[0]*gx + r0[1]*gy + r0[2]*gz + r0[3]) * inv;
                float py = (r1[0]*gx + r1[1]*gy + r1[2]*gz + r1[3]) * inv;
                float pz = (r2[0]*gx + r2[1]*gy + r2[2]*gz + r2[3]) * inv;
                float rx = r0[0]*gnx + r0[1]*gny + r0[2]*gnz;
                float ry = r1[0]*gnx + r1[1]*gny + r1[2]*gnz;
                float rz = r2[0]*gnx + r2[1]*gny + r2[2]*gnz;
                float nl = sqrtf(rx*rx + ry*ry + rz*rz);
                if (nl > 1e-6f) { rx /= nl; ry /= nl; rz /= nl; }
                gx = px; gy = py; gz = pz; gnx = rx; gny = ry; gnz = rz;
            }
            float pe = fabsf(gx - ast.skinned_pos[3*v]) + fabsf(gy - ast.skinned_pos[3*v+1]) + fabsf(gz - ast.skinned_pos[3*v+2]);
            float ne = fabsf(gnx - ast.skinned_nrm[3*v]) + fabsf(gny - ast.skinned_nrm[3*v+1]) + fabsf(gnz - ast.skinned_nrm[3*v+2]);
            if (pe > max_perr) max_perr = pe;
            if (ne > max_nerr) max_nerr = ne;
        }
        assert(max_perr < 1e-5f && max_nerr < 1e-4f);
        uni_anim_free(&ast);
        uni_model_free(&dm);

        /* 11d. Mobile GPU profile caps shadow_taps <= 8 while desktop dGPU keeps 16 */
        RobinGpuCaps mc = {0};
        snprintf(mc.renderer, sizeof mc.renderer, "Adreno (TM) 830");
        mc.max_samples = 4; mc.max_tex_size = 8192; mc.has_r11f_rt = 1;
        robin_gpu_classify(&mc);
        RobinGpuProfile mp = robin_gpu_build_profile(&mc, ROBIN_GPU_AUTO);
        assert(mc.is_mobile == 1 && mp.shadow_taps == 8);

        printf("  OK: v3.9.104 P0 (Bezier=%.3f/%.3f, 120Hz Spring=%.3f->%.3f, GPU Skin err=%.2e, MobileTaps=%d) PASSED\n",
               b25, b75, c0[0], c_end[0], max_perr, mp.shadow_taps);
    }

    anydoll_destroy(e);
    printf("ALL C11 ENGINE TESTS PASSED!\n");
    return 0;
}
