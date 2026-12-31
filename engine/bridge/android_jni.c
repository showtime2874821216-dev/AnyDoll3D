/* android_jni.c: JNI bridge between com.anydoll.desk3d.engine.NativeDollEngine and pure-C11 AnyDollEngine (v2.0.0). */
#ifdef __ANDROID__

#include <jni.h>
#include <android/log.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "anydoll_engine.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "AnyDoll3D", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "AnyDoll3D", __VA_ARGS__)

static inline AnyDollEngine *eng(jlong handle) { return (AnyDollEngine *)(intptr_t)handle; }

JNIEXPORT jlong JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeCreate(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    AnyDollEngine *e = anydoll_create();
    return (jlong)(intptr_t)e;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeDestroy(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_destroy(eng(h));
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeLoadDemo(JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    char err[256] = "";
    if (anydoll_load_demo(eng(h), err, sizeof err) != 0) {
        LOGE("loadDemo failed: %s", err);
        return (*env)->NewStringUTF(env, err[0] ? err : "loadDemo failed");
    }
    return NULL;
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeLoadGlbVrm(JNIEnv *env, jclass cls, jlong h, jstring jpath) {
    (void)cls;
    const char *path = (*env)->GetStringUTFChars(env, jpath, NULL);
    char err[256] = "";
    int rc = anydoll_load_glb_vrm(eng(h), path, err, sizeof err);
    (*env)->ReleaseStringUTFChars(env, jpath, path);
    if (rc != 0) {
        LOGE("loadGlbVrm failed: %s", err);
        return (*env)->NewStringUTF(env, err[0] ? err : "GLB/VRM load failed");
    }
    return NULL;
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeLoadPmx(JNIEnv *env, jclass cls, jlong h, jstring jpath) {
    (void)cls;
    const char *path = (*env)->GetStringUTFChars(env, jpath, NULL);
    char err[256] = "";
    int rc = anydoll_load_pmx(eng(h), path, err, sizeof err);
    (*env)->ReleaseStringUTFChars(env, jpath, path);
    if (rc != 0) {
        LOGE("loadPmx failed: %s", err);
        return (*env)->NewStringUTF(env, err[0] ? err : "PMX load failed");
    }
    return NULL;
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeLoadRobinPack(JNIEnv *env, jclass cls, jlong h,
                                                                    jstring jpack, jstring jlook) {
    (void)cls;
    const char *pack = (*env)->GetStringUTFChars(env, jpack, NULL);
    const char *look = jlook ? (*env)->GetStringUTFChars(env, jlook, NULL) : NULL;
    char err[256] = "";
    int rc = anydoll_load_robin_pack(eng(h), pack, look, err, sizeof err);
    (*env)->ReleaseStringUTFChars(env, jpack, pack);
    if (look) (*env)->ReleaseStringUTFChars(env, jlook, look);
    if (rc != 0) {
        LOGE("loadRobinPack failed: %s", err);
        return (*env)->NewStringUTF(env, err[0] ? err : "Robin pack load failed");
    }
    return NULL;
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeLoadVmd(JNIEnv *env, jclass cls, jlong h, jstring jpath) {
    (void)cls;
    const char *path = (*env)->GetStringUTFChars(env, jpath, NULL);
    char err[256] = "";
    int rc = anydoll_load_vmd(eng(h), path, err, sizeof err);
    (*env)->ReleaseStringUTFChars(env, jpath, path);
    if (rc != 0) {
        LOGE("loadVmd failed: %s", err);
        return (*env)->NewStringUTF(env, err[0] ? err : "VMD load failed");
    }
    return NULL;
}

JNIEXPORT jboolean JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeLoadMotionLib(JNIEnv *env, jclass cls, jlong h, jstring jpath) {
    (void)cls;
    if (!jpath) return JNI_FALSE;
    const char *path = (*env)->GetStringUTFChars(env, jpath, NULL);
    int rc = anydoll_load_motion_lib(eng(h), path);
    (*env)->ReleaseStringUTFChars(env, jpath, path);
    return rc == 0 ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStopVmd(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_stop_vmd(eng(h));
}

JNIEXPORT jboolean JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeHasVmd(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    return anydoll_has_vmd(eng(h)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGlInit(JNIEnv *env, jclass cls, jlong h,
                                                             jint w, jint hgt, jint tier) {
    (void)cls;
    char err[256] = "";
    if (anydoll_gl_init(eng(h), w, hgt, tier, err, sizeof err) != 0) {
        LOGE("glInit failed: %s", err);
        return (*env)->NewStringUTF(env, err[0] ? err : "GL init failed");
    }
    return NULL;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGlResize(JNIEnv *env, jclass cls, jlong h, jint w, jint hgt) {
    (void)env; (void)cls;
    anydoll_gl_resize(eng(h), w, hgt);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGlRelease(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_gl_release(eng(h));
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStepRender(JNIEnv *env, jclass cls, jlong h, jdouble dt) {
    (void)env; (void)cls;
    anydoll_step_and_render(eng(h), dt);
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTextureCount(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    return anydoll_texture_count(eng(h));
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTextureName(JNIEnv *env, jclass cls, jlong h, jint idx) {
    (void)cls;
    return (*env)->NewStringUTF(env, anydoll_texture_name(eng(h), idx));
}

JNIEXPORT jboolean JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTextureIsSrgb(JNIEnv *env, jclass cls, jlong h, jint idx) {
    (void)env; (void)cls;
    return anydoll_texture_is_srgb(eng(h), idx) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jbyteArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTextureEmbedded(JNIEnv *env, jclass cls, jlong h, jint idx) {
    (void)cls;
    size_t sz = 0;
    const uint8_t *p = anydoll_texture_embedded(eng(h), idx, &sz);
    if (!p || sz == 0) return NULL;
    jbyteArray arr = (*env)->NewByteArray(env, (jsize)sz);
    if (arr) (*env)->SetByteArrayRegion(env, arr, 0, (jsize)sz, (const jbyte *)p);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeUploadTextureRgba(JNIEnv *env, jclass cls, jlong h,
                                                                        jint idx, jint w, jint hgt,
                                                                        jboolean srgb, jbyteArray jrgba) {
    (void)cls;
    if (!jrgba) return;
    jbyte *bytes = (*env)->GetByteArrayElements(env, jrgba, NULL);
    if (bytes) {
        anydoll_upload_texture_rgba(eng(h), idx, w, hgt, srgb ? 1 : 0, (const uint8_t *)bytes);
        (*env)->ReleaseByteArrayElements(env, jrgba, bytes, JNI_ABORT);
    }
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeOrbit(JNIEnv *env, jclass cls, jlong h, jfloat dx, jfloat dy) {
    (void)env; (void)cls; anydoll_orbit(eng(h), dx, dy);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativePan(JNIEnv *env, jclass cls, jlong h, jfloat dx, jfloat dy) {
    (void)env; (void)cls; anydoll_pan(eng(h), dx, dy);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeZoom(JNIEnv *env, jclass cls, jlong h, jfloat delta) {
    (void)env; (void)cls; anydoll_zoom(eng(h), delta);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativePreset(JNIEnv *env, jclass cls, jlong h, jint preset) {
    (void)env; (void)cls; anydoll_preset(eng(h), preset);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetCamera(JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    float c[5];
    anydoll_get_camera(eng(h), c);
    jfloatArray arr = (*env)->NewFloatArray(env, 5);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, 5, c);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetCamera(JNIEnv *env, jclass cls, jlong h,
                                                                jfloat yaw, jfloat pitch, jfloat zoom,
                                                                jfloat panX, jfloat panY) {
    (void)env; (void)cls;
    anydoll_set_camera(eng(h), yaw, pitch, zoom, panX, panY);
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTouchAt(JNIEnv *env, jclass cls, jlong h, jfloat nx, jfloat ny) {
    (void)env; (void)cls;
    return anydoll_touch_at(eng(h), nx, ny);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSwipeImpulse(JNIEnv *env, jclass cls, jlong h, jfloat dx, jfloat dy) {
    (void)env; (void)cls;
    anydoll_swipe_impulse(eng(h), dx, dy);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTriggerMood(JNIEnv *env, jclass cls, jlong h, jint mood) {
    (void)env; (void)cls; anydoll_trigger_mood(eng(h), mood);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTriggerGesture(JNIEnv *env, jclass cls, jlong h, jint g) {
    (void)env; (void)cls; anydoll_trigger_gesture(eng(h), g);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTapReact(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls; anydoll_tap_react(eng(h));
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetActionPreset(JNIEnv *env, jclass cls, jlong h, jint preset, jboolean loop) {
    (void)env; (void)cls; anydoll_set_action_preset(eng(h), preset, loop ? 1 : 0);
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeClipCount(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls; return anydoll_clip_count(eng(h));
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeClipName(JNIEnv *env, jclass cls, jlong h, jint idx) {
    (void)cls; return (*env)->NewStringUTF(env, anydoll_clip_name(eng(h), idx));
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeFaceCount(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls; return anydoll_face_count(eng(h));
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeFaceName(JNIEnv *env, jclass cls, jlong h, jint idx) {
    (void)cls; return (*env)->NewStringUTF(env, anydoll_face_name(eng(h), idx));
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativePlayFace(JNIEnv *env, jclass cls, jlong h, jint idx) {
    (void)env; (void)cls; anydoll_play_face(eng(h), idx);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetPaused(JNIEnv *env, jclass cls, jlong h, jboolean paused) {
    (void)env; (void)cls; anydoll_set_paused(eng(h), paused ? 1 : 0);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetManualBone(JNIEnv *env, jclass cls, jlong h,
                                                                    jint slot, jfloat yaw, jfloat pitch, jfloat roll) {
    (void)env; (void)cls; anydoll_set_manual_bone(eng(h), slot, yaw, pitch, roll);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetManualExpr(JNIEnv *env, jclass cls, jlong h,
                                                                    jint slot, jfloat weight) {
    (void)env; (void)cls; anydoll_set_manual_expr(eng(h), slot, weight);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetManualHipsY(JNIEnv *env, jclass cls, jlong h, jfloat y) {
    (void)env; (void)cls; anydoll_set_manual_hips_y(eng(h), y);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetPoseLock(JNIEnv *env, jclass cls, jlong h, jboolean lock) {
    (void)env; (void)cls; anydoll_set_pose_lock(eng(h), lock ? 1 : 0);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeResetManual(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls; anydoll_reset_manual(eng(h));
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetQuality(JNIEnv *env, jclass cls, jlong h, jint level, jfloat sharpen) {
    (void)env; (void)cls; anydoll_set_quality(eng(h), level, sharpen);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetGyro(JNIEnv *env, jclass cls, jlong h, jfloat gx, jfloat gy) {
    (void)env; (void)cls; anydoll_set_gyro(eng(h), gx, gy);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetLook(JNIEnv *env, jclass cls, jlong h, jfloat yaw, jfloat pitch) {
    (void)env; (void)cls; anydoll_set_look(eng(h), yaw, pitch);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetOptions(JNIEnv *env, jclass cls, jlong h,
                                                                 jint bg, jboolean floor, jboolean outline,
                                                                 jboolean physics, jboolean blink, jboolean look) {
    (void)env; (void)cls;
    anydoll_set_options(eng(h), bg, floor ? 1 : 0, outline ? 1 : 0, physics ? 1 : 0, blink ? 1 : 0, look ? 1 : 0);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetPoseHandles(JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    float buf[ANYDOLL_HANDLE_COUNT * 3];
    int n = anydoll_get_pose_handles(eng(h), buf, ANYDOLL_HANDLE_COUNT);
    jfloatArray arr = (*env)->NewFloatArray(env, n * 3);
    if (arr && n > 0) (*env)->SetFloatArrayRegion(env, arr, 0, n * 3, buf);
    return arr;
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetGizmoAxes(JNIEnv *env, jclass cls, jlong h, jint hid) {
    (void)cls;
    float buf[10];
    int ok = anydoll_get_gizmo_axes(eng(h), hid, buf);
    jfloatArray arr = (*env)->NewFloatArray(env, 10);
    if (arr) {
        if (!ok) memset(buf, 0, sizeof(buf));
        (*env)->SetFloatArrayRegion(env, arr, 0, 10, buf);
    }
    return arr;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTransformHandle(JNIEnv *env, jclass cls, jlong h,
                                                                      jint hid, jint toolMode, jint axis,
                                                                      jfloat nx, jfloat ny, jfloat dx, jfloat dy) {
    (void)env; (void)cls;
    anydoll_transform_handle(eng(h), hid, toolMode, axis, nx, ny, dx, dy);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeDragHandle(JNIEnv *env, jclass cls, jlong h,
                                                                 jint hid, jfloat nx, jfloat ny, jfloat dx, jfloat dy) {
    (void)env; (void)cls;
    anydoll_drag_handle(eng(h), hid, nx, ny, dx, dy);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTwistHandle(JNIEnv *env, jclass cls, jlong h,
                                                                  jint hid, jfloat roll) {
    (void)env; (void)cls;
    anydoll_twist_handle(eng(h), hid, roll);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeClearDirectPose(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_clear_direct_pose(eng(h));
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeExportPose(JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    float buf[2048];
    int n = anydoll_export_pose(eng(h), buf, 2048);
    if (n <= 0) return NULL;
    jfloatArray arr = (*env)->NewFloatArray(env, n);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, n, buf);
    return arr;
}

JNIEXPORT jboolean JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeImportPose(JNIEnv *env, jclass cls, jlong h, jfloatArray data) {
    (void)cls;
    if (!data) return JNI_FALSE;
    jsize len = (*env)->GetArrayLength(env, data);
    if (len <= 0) return JNI_FALSE;
    jfloat *ptr = (*env)->GetFloatArrayElements(env, data, NULL);
    if (!ptr) return JNI_FALSE;
    int ok = anydoll_import_pose(eng(h), ptr, (int)len);
    (*env)->ReleaseFloatArrayElements(env, data, ptr, JNI_ABORT);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGrabDrag(JNIEnv *env, jclass cls, jlong h,
                                                               jfloat nx, jfloat ny, jfloat dx, jfloat dy) {
    (void)env; (void)cls;
    return anydoll_grab_drag(eng(h), nx, ny, dx, dy);
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativePartCount(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    return anydoll_part_count(eng(h));
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativePartName(JNIEnv *env, jclass cls, jlong h, jint idx) {
    (void)cls;
    return (*env)->NewStringUTF(env, anydoll_part_name(eng(h), idx));
}

JNIEXPORT jboolean JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativePartVisible(JNIEnv *env, jclass cls, jlong h, jint idx) {
    (void)env; (void)cls;
    return anydoll_part_visible(eng(h), idx) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetPartVisible(JNIEnv *env, jclass cls, jlong h, jint idx, jboolean vis) {
    (void)env; (void)cls;
    anydoll_set_part_visible(eng(h), idx, vis ? 1 : 0);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeResetParts(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_reset_parts(eng(h));
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeMode(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    return (jint)anydoll_mode(eng(h));
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSummary(JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    char buf[320] = "";
    anydoll_summary(eng(h), buf, sizeof buf);
    return (*env)->NewStringUTF(env, buf);
}


JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativePeelDrag(
        JNIEnv *env, jclass cls, jlong h, jfloat nx, jfloat ny, jfloat dx, jfloat dy) {
    (void)env; (void)cls;
    return (jint)anydoll_peel_drag(eng(h), nx, ny, dx, dy);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetStocking(
        JNIEnv *env, jclass cls, jlong h, jboolean enabled,
        jfloat r, jfloat g, jfloat b, jfloat denier, jint style,
        jfloat leftLvl, jfloat rightLvl) {
    (void)env; (void)cls;
    anydoll_set_stocking(eng(h), enabled ? 1 : 0, r, g, b, denier, style, leftLvl, rightLvl);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetStocking(
        JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    float tmp[8] = {0};
    anydoll_get_stocking(eng(h), tmp);
    jfloatArray arr = (*env)->NewFloatArray(env, 8);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, 8, tmp);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetGarmentPeel(
        JNIEnv *env, jclass cls, jlong h, jfloat outerPeel, jfloat skirtPeel) {
    (void)env; (void)cls;
    anydoll_set_garment_peel(eng(h), outerPeel, skirtPeel);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetGarmentPeel(
        JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    float tmp[2] = {0};
    anydoll_get_garment_peel(eng(h), tmp);
    jfloatArray arr = (*env)->NewFloatArray(env, 2);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, 2, tmp);
    return arr;
}


JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeTearStocking(
        JNIEnv *env, jclass cls, jlong h, jfloat nx, jfloat ny, jfloat dx, jfloat dy) {
    (void)env; (void)cls;
    return (jint)anydoll_tear_stocking(eng(h), nx, ny, dx, dy);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeClearStockingTears(
        JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_clear_stocking_tears(eng(h));
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativePresetStockingTears(
        JNIEnv *env, jclass cls, jlong h, jint preset) {
    (void)env; (void)cls;
    anydoll_preset_stocking_tears(eng(h), preset);
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStockingTearCount(
        JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    return (jint)anydoll_stocking_tear_count(eng(h));
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetStockingPhysics(
        JNIEnv *env, jclass cls, jlong h,
        jfloat stiffness, jfloat toughness, jfloat runTendency,
        jfloat tension, jfloat adhesion, jboolean pullWrinkles) {
    (void)env; (void)cls;
    anydoll_set_stocking_physics(eng(h), stiffness, toughness, runTendency, tension, adhesion, pullWrinkles ? 1 : 0);
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStockingGrabBegin(
        JNIEnv *env, jclass cls, jlong h, jfloat nx, jfloat ny) {
    (void)env; (void)cls;
    return (jint)anydoll_stocking_grab_begin(eng(h), nx, ny);
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStockingGrabMove(
        JNIEnv *env, jclass cls, jlong h, jfloat nx, jfloat ny) {
    (void)env; (void)cls;
    return (jint)anydoll_stocking_grab_move(eng(h), nx, ny);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStockingGrabEnd(
        JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_stocking_grab_end(eng(h));
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetStockingLiquid(
        JNIEnv *env, jclass cls, jlong h,
        jfloat flow, jfloat spread, jfloat viscosity,
        jfloat surfaceTension, jfloat absorption, jfloat evaporation,
        jfloat r, jfloat g, jfloat b, jfloat opacity) {
    (void)env; (void)cls;
    anydoll_set_stocking_liquid(eng(h), flow, spread, viscosity,
                                surfaceTension, absorption, evaporation, r, g, b, opacity);
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStockingSplashAt(
        JNIEnv *env, jclass cls, jlong h, jfloat nx, jfloat ny) {
    (void)env; (void)cls;
    return (jint)anydoll_stocking_splash_at(eng(h), nx, ny);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStockingSplashDemo(
        JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_stocking_splash_demo(eng(h));
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStockingDryAll(
        JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_stocking_dry_all(eng(h));
}

JNIEXPORT jfloat JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStockingWetMl(
        JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    return (jfloat)anydoll_stocking_wet_ml(eng(h));
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetStockingLiquidModes(
        JNIEnv *env, jclass cls, jlong h, jint rainEnabled, jint slowMo) {
    (void)env; (void)cls;
    anydoll_set_stocking_liquid_modes(eng(h), (int)rainEnabled, (int)slowMo);
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeStockingActiveDrops(
        JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    return (jint)anydoll_stocking_active_drops(eng(h));
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeHoldBegin(
        JNIEnv *env, jclass cls, jlong h, jfloat nx, jfloat ny) {
    (void)env; (void)cls;
    return (jint)anydoll_hold_begin(eng(h), nx, ny);
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeHoldMove(
        JNIEnv *env, jclass cls, jlong h, jfloat nx, jfloat ny) {
    (void)env; (void)cls;
    return (jint)anydoll_hold_move(eng(h), nx, ny);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeHoldEnd(
        JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_hold_end(eng(h));
}


/* Custom Looping Keyframe Animation Studio (.adanim JSON) */
JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimClear(JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_anim_clear(eng(h));
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimCaptureKey(
        JNIEnv *env, jclass cls, jlong h, jfloat timeSec, jint easing) {
    (void)env; (void)cls;
    return (jint)anydoll_anim_capture_key(eng(h), timeSec, easing);
}

JNIEXPORT jboolean JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimDeleteKey(
        JNIEnv *env, jclass cls, jlong h, jint idx) {
    (void)env; (void)cls;
    return anydoll_anim_delete_key(eng(h), idx) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimDupKey(
        JNIEnv *env, jclass cls, jlong h, jint srcIdx, jfloat dstTimeSec) {
    (void)env; (void)cls;
    return (jint)anydoll_anim_dup_key(eng(h), srcIdx, dstTimeSec);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimGetKeyTimes(JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    int n = anydoll_anim_key_count(eng(h));
    if (n <= 0) return (*env)->NewFloatArray(env, 0);
    if (n > 256) n = 256;
    float times[256];
    int eas[256];
    int got = anydoll_anim_get_keys(eng(h), times, eas, n);
    float pairs[512];
    for (int i = 0; i < got; i++) {
        pairs[2 * i + 0] = times[i];
        pairs[2 * i + 1] = (float)eas[i];
    }
    jfloatArray arr = (*env)->NewFloatArray(env, got * 2);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, got * 2, pairs);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimSeek(
        JNIEnv *env, jclass cls, jlong h, jfloat timeSec) {
    (void)env; (void)cls;
    anydoll_anim_seek(eng(h), timeSec);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimSetPlayback(
        JNIEnv *env, jclass cls, jlong h, jboolean active, jboolean playing,
        jint loopMode, jfloat durationSec, jfloat speed) {
    (void)env; (void)cls;
    anydoll_anim_set_playback(eng(h), active ? 1 : 0, playing ? 1 : 0, loopMode, durationSec, speed);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimGetState(JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    float st[6];
    anydoll_anim_get_state(eng(h), st);
    jfloatArray arr = (*env)->NewFloatArray(env, 6);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, 6, st);
    return arr;
}

JNIEXPORT jstring JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimSaveJson(
        JNIEnv *env, jclass cls, jlong h, jstring jName) {
    (void)cls;
    const char *name = jName ? (*env)->GetStringUTFChars(env, jName, NULL) : NULL;
    size_t cap = 256 * 1024;
    char *buf = (char *)malloc(cap);
    jstring res = NULL;
    if (buf) {
        int len = anydoll_anim_save_json(eng(h), name ? name : "Custom Loop", buf, cap);
        if (len > 0) res = (*env)->NewStringUTF(env, buf);
        free(buf);
    }
    if (jName && name) (*env)->ReleaseStringUTFChars(env, jName, name);
    return res;
}

JNIEXPORT jboolean JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimLoadJson(
        JNIEnv *env, jclass cls, jlong h, jstring jJson) {
    (void)cls;
    if (!jJson) return JNI_FALSE;
    const char *js = (*env)->GetStringUTFChars(env, jJson, NULL);
    int ok = js ? anydoll_anim_load_json(eng(h), js) : 0;
    if (js) (*env)->ReleaseStringUTFChars(env, jJson, js);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeAnimLoadPreset(
        JNIEnv *env, jclass cls, jlong h, jint presetId) {
    (void)env; (void)cls;
    return anydoll_anim_load_preset(eng(h), (int)presetId) ? JNI_TRUE : JNI_FALSE;
}

/* v3.9.90 Granular Facial/Eye Gaze, Single-Hand 30-Finger, Single-Foot Toe & L/R Mirror */
JNIEXPORT jfloat JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetManualExpr(
        JNIEnv *env, jclass cls, jlong h, jint slot) {
    (void)env; (void)cls;
    return (jfloat)anydoll_get_manual_expr(eng(h), (int)slot);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeResetManualExpr(
        JNIEnv *env, jclass cls, jlong h) {
    (void)env; (void)cls;
    anydoll_reset_manual_expr(eng(h));
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetEyeGaze(
        JNIEnv *env, jclass cls, jlong h, jboolean lock,
        jfloat yawNorm, jfloat pitchNorm, jfloat headFollow, jfloat converge) {
    (void)env; (void)cls;
    anydoll_set_eye_gaze(eng(h), lock ? 1 : 0, yawNorm, pitchNorm, headFollow, converge);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetEyeGaze(
        JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    float gz[5] = {0};
    anydoll_get_eye_gaze(eng(h), gz);
    jfloatArray arr = (*env)->NewFloatArray(env, 5);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, 5, gz);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetHandPreset(
        JNIEnv *env, jclass cls, jlong h, jint side, jint presetId) {
    (void)env; (void)cls;
    anydoll_set_hand_preset(eng(h), (int)side, (int)presetId);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetHandGrip(
        JNIEnv *env, jclass cls, jlong h, jint side, jfloat grip, jfloat spread) {
    (void)env; (void)cls;
    anydoll_set_hand_grip(eng(h), (int)side, grip, spread);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetFinger(
        JNIEnv *env, jclass cls, jlong h, jint side, jint fingerIdx, jfloat curl, jfloat spread) {
    (void)env; (void)cls;
    anydoll_set_finger(eng(h), (int)side, (int)fingerIdx, curl, spread);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetWrist(
        JNIEnv *env, jclass cls, jlong h, jint side, jfloat pitchRad, jfloat yawRad, jfloat rollRad) {
    (void)env; (void)cls;
    anydoll_set_wrist(eng(h), (int)side, pitchRad, yawRad, rollRad);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetHandState(
        JNIEnv *env, jclass cls, jlong h, jint side) {
    (void)cls;
    float st[14] = {0};
    anydoll_get_hand_state(eng(h), (int)side, st);
    jfloatArray arr = (*env)->NewFloatArray(env, 14);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, 14, st);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeResetHand(
        JNIEnv *env, jclass cls, jlong h, jint side) {
    (void)env; (void)cls;
    anydoll_reset_hand(eng(h), (int)side);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetToePreset(
        JNIEnv *env, jclass cls, jlong h, jint side, jint presetId) {
    (void)env; (void)cls;
    anydoll_set_toe_preset(eng(h), (int)side, (int)presetId);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetToe(
        JNIEnv *env, jclass cls, jlong h, jint side,
        jfloat curl, jfloat spread, jfloat bigToeCurl, jfloat ballPitch) {
    (void)env; (void)cls;
    anydoll_set_toe(eng(h), (int)side, curl, spread, bigToeCurl, ballPitch);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetToeState(
        JNIEnv *env, jclass cls, jlong h, jint side) {
    (void)cls;
    float st[5] = {0};
    anydoll_get_toe_state(eng(h), (int)side, st);
    jfloatArray arr = (*env)->NewFloatArray(env, 5);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, 5, st);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeResetToe(
        JNIEnv *env, jclass cls, jlong h, jint side) {
    (void)env; (void)cls;
    anydoll_reset_toe(eng(h), (int)side);
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeMirrorPose(
        JNIEnv *env, jclass cls, jlong h, jint scopeMask) {
    (void)env; (void)cls;
    anydoll_mirror_pose(eng(h), (int)scopeMask);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetDetailHandles(
        JNIEnv *env, jclass cls, jlong h, jint group) {
    (void)cls;
    float xyv[30] = {0};
    int n = anydoll_get_detail_handles(eng(h), (int)group, xyv, 10);
    if (n <= 0) return (*env)->NewFloatArray(env, 0);
    jfloatArray arr = (*env)->NewFloatArray(env, n * 3);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, n * 3, xyv);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeSetStudioLighting(
        JNIEnv *env, jclass cls, jlong h,
        jfloat azimDeg, jfloat elevDeg, jfloat temp, jfloat bloom, jfloat dof) {
    (void)env; (void)cls;
    anydoll_set_studio_lighting(eng(h), azimDeg, elevDeg, temp, bloom, dof);
}

JNIEXPORT jfloatArray JNICALL
Java_com_anydoll_desk3d_engine_NativeDollEngine_nativeGetStudioLighting(
        JNIEnv *env, jclass cls, jlong h) {
    (void)cls;
    float st[5] = { 28.0f, 32.0f, 0.0f, 0.18f, 0.0f };
    anydoll_get_studio_lighting(eng(h), st);
    jfloatArray arr = (*env)->NewFloatArray(env, 5);
    if (arr) (*env)->SetFloatArrayRegion(env, arr, 0, 5, st);
    return arr;
}

#endif /* __ANDROID__ */


