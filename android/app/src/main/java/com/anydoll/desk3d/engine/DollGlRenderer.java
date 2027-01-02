package com.anydoll.desk3d.engine;

import android.content.Context;
import android.graphics.Bitmap;
import android.opengl.GLES30;
import android.opengl.GLSurfaceView;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Surface;

import com.anydoll.desk3d.model.ModelLibraryManager;
import com.anydoll.desk3d.model.ModelLibraryManager.ModelEntry;
import com.anydoll.desk3d.model.ModelLibraryManager.RenderOptions;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/**
 * OpenGL ES 3.0 GLSurfaceView.Renderer driving NativeDollEngine (v2.0.0) inside the interactive studio preview.
 */
public final class DollGlRenderer implements GLSurfaceView.Renderer {
    private static final String TAG = "AnyDollRenderer";

    public interface StatusListener {
        void onStatus(String summary, String error);
    }

    public interface CaptureCallback {
        void onCaptured(Bitmap bitmap);
    }

    private final Context appContext;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private final NativeDollEngine engine = new NativeDollEngine();

    private volatile StatusListener listener;
    private volatile CaptureCallback pendingCapture;
    private volatile ModelEntry activeEntry;
    private volatile ModelEntry pendingEntry;
    private volatile RenderOptions activeOptions;
    private volatile boolean optionsDirty = true;
    private volatile String pendingVmdPath = null;
    private volatile boolean stopVmdPending = false;

    private int viewW = 1080, viewH = 1920;
    private long lastNs = 0L;
    private double smoothDt = 0.0;
    private volatile Surface boundSurface;
    private boolean glReady = false;

    public DollGlRenderer(Context ctx) {
        this.appContext = ctx.getApplicationContext();
        String umo = ModelLibraryManager.ensureRobinMotionLib(appContext);
        if (umo != null && !umo.isEmpty()) this.engine.loadMotionLib(umo);
        this.activeEntry = ModelLibraryManager.getActiveModel(appContext);
        this.pendingEntry = this.activeEntry;
        this.activeOptions = ModelLibraryManager.loadOptions(appContext);
    }

    public void bindSurface(Surface surface) {
        this.boundSurface = surface;
        applySurfaceFrameRate();
    }

    private void applySurfaceFrameRate() {
        Surface s = this.boundSurface;
        if (s == null || !s.isValid()) return;
        int cap = (activeOptions != null && activeOptions.fpsCap >= 24) ? activeOptions.fpsCap : 120;
        float targetFps = (float) cap;
        try {
            if (Build.VERSION.SDK_INT >= 31) {
                s.setFrameRate(targetFps, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT,
                        Surface.CHANGE_FRAME_RATE_ONLY_IF_SEAMLESS);
            } else if (Build.VERSION.SDK_INT >= 30) {
                s.setFrameRate(targetFps, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
            }
        } catch (Throwable ignored) {}
    }

    public void setStatusListener(StatusListener l) {
        this.listener = l;
    }

    public void requestCaptureBitmap(CaptureCallback cb) {
        this.pendingCapture = cb;
    }

    public void requestLoadModel(ModelEntry entry) {
        if (entry == null) return;
        this.pendingEntry = entry;
    }

    public void requestUpdateOptions(RenderOptions opts) {
        if (opts == null) return;
        this.activeOptions = opts;
        this.optionsDirty = true;
        applySurfaceFrameRate();
    }

    public void requestLoadVmd(String path) {
        if (path == null || path.isEmpty()) {
            this.stopVmdPending = true;
            this.pendingVmdPath = null;
        } else {
            this.pendingVmdPath = path;
            this.stopVmdPending = false;
        }
    }

    public void orbit(float dx, float dy) { engine.orbit(dx, dy); }
    public void pan(float dx, float dy) { engine.pan(dx, dy); }
    public void zoom(float delta) { engine.zoom(delta); }
    public void preset(int p) { engine.preset(p); }
    public float[] getCamera() { return engine.getCamera(); }
    public void setCamera(float yaw, float pitch, float zoom, float panX, float panY) {
        engine.setCamera(yaw, pitch, zoom, panX, panY);
    }
    public int touchAt(float nx, float ny) { return engine.touchAt(nx, ny); }
    public void swipeImpulse(float dx, float dy) { engine.swipeImpulse(dx, dy); }
    public void triggerMood(int m) { engine.triggerMood(m); }
    public void triggerGesture(int g) { engine.triggerGesture(g); }
    public void tapReact() { engine.tapReact(); }
    public void setActionPreset(int preset, boolean loop) { engine.setActionPreset(preset, loop); }
    public int getClipCount() { return engine.getClipCount(); }
    public String getClipName(int idx) { return engine.getClipName(idx); }
    public int getFaceCount() { return engine.getFaceCount(); }
    public String getFaceName(int idx) { return engine.getFaceName(idx); }
    public void playFace(int idx) { engine.playFace(idx); }
    public void setPaused(boolean paused) { engine.setPaused(paused); }
    public int getMode() { return engine.getMode(); }
    public boolean hasVmd() { return engine.hasVmd(); }
    public void setManualBone(int slot, float yaw, float pitch, float roll) { engine.setManualBone(slot, yaw, pitch, roll); }
    public void setManualExpr(int slot, float weight) { engine.setManualExpr(slot, weight); }
    public float getManualExpr(int slot) { return engine.getManualExpr(slot); }
    public void resetManualExpr() { engine.resetManualExpr(); }
    public void setEyeGaze(boolean lock, float yawNorm, float pitchNorm, float headFollow, float converge) {
        engine.setEyeGaze(lock, yawNorm, pitchNorm, headFollow, converge);
    }
    public float[] getEyeGaze() { return engine.getEyeGaze(); }
    public void setHandPreset(int side, int presetId) { engine.setHandPreset(side, presetId); }
    public void setHandGrip(int side, float grip, float spread) { engine.setHandGrip(side, grip, spread); }
    public void setFinger(int side, int fingerIdx, float curl, float spread) { engine.setFinger(side, fingerIdx, curl, spread); }
    public void setWrist(int side, float pitchRad, float yawRad, float rollRad) { engine.setWrist(side, pitchRad, yawRad, rollRad); }
    public float[] getHandState(int side) { return engine.getHandState(side); }
    public void resetHand(int side) { engine.resetHand(side); }
    public void setToePreset(int side, int presetId) { engine.setToePreset(side, presetId); }
    public void setToe(int side, float curl, float spread, float bigToeCurl, float ballPitch) { engine.setToe(side, curl, spread, bigToeCurl, ballPitch); }
    public float[] getToeState(int side) { return engine.getToeState(side); }
    public void resetToe(int side) { engine.resetToe(side); }
    public void mirrorPose(int scopeMask) { engine.mirrorPose(scopeMask); }
    public void setManualHipsY(float y) { engine.setManualHipsY(y); }
    public void setPoseLock(boolean lock) { engine.setPoseLock(lock); }
    public void resetManual() { engine.resetManual(); }
    public float[] getPoseHandles() { return engine.getPoseHandles(); }
    public float[] getDetailHandles(int group) { return engine.getDetailHandles(group); }
    public float[] getGizmoAxes(int id) { return engine.getGizmoAxes(id); }
    public void transformHandle(int id, int toolMode, int axis, float nx, float ny, float dx, float dy) {
        engine.transformHandle(id, toolMode, axis, nx, ny, dx, dy);
    }
    public void dragHandle(int id, float nx, float ny, float dx, float dy) { engine.dragHandle(id, nx, ny, dx, dy); }
    public void twistHandle(int id, float roll) { engine.twistHandle(id, roll); }
    public void clearDirectPose() { engine.clearDirectPose(); }
    public float[] exportPose() { return engine.exportPose(); }
    public boolean importPose(float[] data) { return engine.importPose(data); }
    public void animClear() { engine.animClear(); }
    public int animCaptureKey(float timeSec, int easing) { return engine.animCaptureKey(timeSec, easing); }
    public boolean animDeleteKey(int idx) { return engine.animDeleteKey(idx); }
    public int animDupKey(int srcIdx, float dstTimeSec) { return engine.animDupKey(srcIdx, dstTimeSec); }
    public float[] animGetKeyTimes() { return engine.animGetKeyTimes(); }
    public void animSeek(float timeSec) { engine.animSeek(timeSec); }
    public void animSetPlayback(boolean active, boolean playing, int loopMode, float durationSec, float speed) {
        engine.animSetPlayback(active, playing, loopMode, durationSec, speed);
    }
    public float[] animGetState() { return engine.animGetState(); }
    public String animSaveJson(String name) { return engine.animSaveJson(name); }
    public boolean animLoadJson(String json) { return engine.animLoadJson(json); }
    public boolean animLoadPreset(int presetId) { return engine.animLoadPreset(presetId); }
    public int tearStocking(float nx, float ny, float dx, float dy) { return engine.tearStocking(nx, ny, dx, dy); }
    public void clearStockingTears() { engine.clearStockingTears(); }
    public void presetStockingTears(int preset) { engine.presetStockingTears(preset); }
    public int getStockingTearCount() { return engine.getStockingTearCount(); }
    public void setStockingPhysics(float stiffness, float toughness, float runTendency,
                                   float tension, float adhesion, boolean pullWrinkles) {
        engine.setStockingPhysics(stiffness, toughness, runTendency, tension, adhesion, pullWrinkles);
    }
    public int stockingGrabBegin(float nx, float ny) { return engine.stockingGrabBegin(nx, ny); }
    public int stockingGrabMove(float nx, float ny) { return engine.stockingGrabMove(nx, ny); }
    public void stockingGrabEnd() { engine.stockingGrabEnd(); }
    public void setStockingLiquid(float flow, float spread, float viscosity,
                                  float surfaceTension, float absorption, float evaporation,
                                  float r, float g, float b, float opacity) {
        engine.setStockingLiquid(flow, spread, viscosity, surfaceTension, absorption, evaporation, r, g, b, opacity);
    }
    public int stockingSplashAt(float nx, float ny) { return engine.stockingSplashAt(nx, ny); }
    public void stockingSplashDemo() { engine.stockingSplashDemo(); }
    public void stockingDryAll() { engine.stockingDryAll(); }
    public float getStockingWetMl() { return engine.getStockingWetMl(); }
    public void setStockingLiquidModes(boolean rainEnabled, boolean slowMo) {
        engine.setStockingLiquidModes(rainEnabled, slowMo);
    }
    public int holdBegin(float nx, float ny) { return engine.holdBegin(nx, ny); }
    public int holdMove(float nx, float ny) { return engine.holdMove(nx, ny); }
    public void holdEnd() { engine.holdEnd(); }
    public int peelDrag(float nx, float ny, float dx, float dy) { return engine.peelDrag(nx, ny, dx, dy); }
    public void setStocking(boolean enabled, float r, float g, float b,
                            float denier, int style, float leftLvl, float rightLvl) {
        engine.setStocking(enabled, r, g, b, denier, style, leftLvl, rightLvl);
    }
    public float[] getStocking() { return engine.getStocking(); }
    public void setGarmentPeel(float outerPeel, float skirtPeel) {
        engine.setGarmentPeel(outerPeel, skirtPeel);
    }
    public float[] getGarmentPeel() { return engine.getGarmentPeel(); }
    public int grabDrag(float nx, float ny, float dx, float dy) { return engine.grabDrag(nx, ny, dx, dy); }
    public int getPartCount() { return engine.getPartCount(); }
    public String getPartName(int idx) { return engine.getPartName(idx); }
    public boolean isPartVisible(int idx) { return engine.isPartVisible(idx); }
    public void setPartVisible(int idx, boolean vis) {
        /* Flags update immediately. The GLES outfit rebuild runs on the next
         * onDrawFrame, which is the only thread with a current GL context. */
        engine.setPartVisible(idx, vis);
    }
    public void resetParts() { engine.resetParts(); }
    public void setGyro(float gx, float gy) { engine.setGyro(gx, gy); }
    public void setLook(float yaw, float pitch) { engine.setLook(yaw, pitch); }
    public void setStudioLighting(float azimDeg, float elevDeg, float temp, float bloom, float dof) {
        engine.setStudioLighting(azimDeg, elevDeg, temp, bloom, dof);
    }
    public float[] getStudioLighting() { return engine.getStudioLighting(); }
    public String getSummary() { return engine.getSummary(); }

    public void release() {
        engine.destroy();
    }

    /** Applies a serialized Pose Studio JSON object to any NativeDollEngine (used by Preview & Live Wallpaper). */
    public static void applyPoseJson(NativeDollEngine eng, String json) {
        if (eng == null || !eng.isValid()) return;
        eng.resetManual();
        if (json == null || json.isEmpty()) return;
        try {
            JSONObject root = new JSONObject(json);
            eng.setPoseLock(root.optBoolean("lock", false));
            eng.setManualHipsY((float) root.optDouble("hipsY", 0.0));
            JSONObject bones = root.optJSONObject("bones");
            if (bones != null) {
                java.util.Iterator<String> it = bones.keys();
                while (it.hasNext()) {
                    String k = it.next();
                    int slot = Integer.parseInt(k);
                    JSONArray a = bones.optJSONArray(k);
                    if (a != null && a.length() >= 3) {
                        eng.setManualBone(slot, (float) a.optDouble(0), (float) a.optDouble(1), (float) a.optDouble(2));
                    }
                }
            }
            JSONObject exprs = root.optJSONObject("exprs");
            if (exprs != null) {
                java.util.Iterator<String> it = exprs.keys();
                while (it.hasNext()) {
                    String k = it.next();
                    int slot = Integer.parseInt(k);
                    eng.setManualExpr(slot, (float) exprs.optDouble(k, 0.0));
                }
            }
        } catch (Throwable t) {
            Log.w(TAG, "Invalid manual pose JSON", t);
        }
    }

    @Override
    public void onSurfaceCreated(GL10 gl, EGLConfig config) {
        glReady = true;
        lastNs = System.nanoTime();
        if (pendingEntry == null) pendingEntry = activeEntry;
        loadPendingOnGlThread();
    }

    @Override
    public void onSurfaceChanged(GL10 gl, int width, int height) {
        viewW = Math.max(width, 1);
        viewH = Math.max(height, 1);
        engine.glResize(viewW, viewH);
    }

    @Override
    public void onDrawFrame(GL10 gl) {
        if (!glReady || !engine.isValid()) return;
        long frameStart = System.nanoTime();
        if (pendingEntry != null) {
            loadPendingOnGlThread();
        }
        if (optionsDirty) {
            applyOptions();
        }
        if (stopVmdPending) {
            stopVmdPending = false;
            engine.stopVmd();
            notifyStatus(engine.getSummary(), null);
        }
        if (pendingVmdPath != null) {
            String vp = pendingVmdPath;
            pendingVmdPath = null;
            String verr = engine.loadVmd(vp);
            notifyStatus(engine.getSummary(), verr);
        }

        double rawDt = (lastNs == 0L) ? (1.0 / 120.0) : (frameStart - lastNs) * 1e-9;
        lastNs = frameStart;
        if (rawDt < 0.001) rawDt = 0.001;
        if (rawDt > 0.05) rawDt = 0.05;
        if (smoothDt <= 0.0 || rawDt > 0.045) {
            smoothDt = rawDt;
        } else {
            double capped = (rawDt > smoothDt * 2.2) ? (smoothDt * 1.6) : rawDt;
            smoothDt = smoothDt * 0.72 + capped * 0.28;
        }
        engine.stepAndRender(smoothDt);

        CaptureCallback capCb = pendingCapture;
        if (capCb != null) {
            pendingCapture = null;
            Bitmap snap = captureCurrentFramebuffer();
            mainHandler.post(() -> capCb.onCaptured(snap));
        }
        /* Native VSync pacing via Surface.setFrameRate (no Thread.sleep stutter!) */
    }

    private Bitmap captureCurrentFramebuffer() {
        try {
            int w = Math.max(viewW, 1), h = Math.max(viewH, 1);
            ByteBuffer buf = ByteBuffer.allocateDirect(w * h * 4).order(ByteOrder.nativeOrder());
            GLES30.glFinish();
            GLES30.glPixelStorei(GLES30.GL_PACK_ALIGNMENT, 1);
            GLES30.glReadPixels(0, 0, w, h, GLES30.GL_RGBA, GLES30.GL_UNSIGNED_BYTE, buf);
            byte[] rgba = new byte[w * h * 4];
            buf.rewind();
            buf.get(rgba);
            int[] pixels = new int[w * h];
            for (int y = 0; y < h; y++) {
                int srcRow = (h - 1 - y) * w * 4;
                int dstRow = y * w;
                for (int x = 0; x < w; x++) {
                    int i = srcRow + x * 4;
                    int r = rgba[i] & 0xFF;
                    int g = rgba[i + 1] & 0xFF;
                    int b = rgba[i + 2] & 0xFF;
                    pixels[dstRow + x] = 0xFF000000 | (r << 16) | (g << 8) | b;
                }
            }
            return Bitmap.createBitmap(pixels, w, h, Bitmap.Config.ARGB_8888);
        } catch (Throwable t) {
            Log.w(TAG, "captureCurrentFramebuffer failed", t);
            return null;
        }
    }

    private void applyOptions() {
        RenderOptions o = activeOptions;
        optionsDirty = false;
        if (o == null) return;
        engine.setOptions(o.bgTheme, o.showFloor, o.showOutline, o.physicsOn, o.autoBlink, o.lookAt);
        engine.setQuality(o.qualityLevel, o.sharpen);
        engine.setStudioLighting(o.lightAzim, o.lightElev, o.lightTemp, o.bloomStrength, o.dofStrength);
        notifyStatus(engine.getSummary(), null);
    }

    private void loadPendingOnGlThread() {
        ModelEntry target = pendingEntry;
        pendingEntry = null;
        if (target == null) return;
        target = ModelLibraryManager.ensureMaterialized(appContext, target);
        activeEntry = target;

        String err;
        boolean isRobin = ModelEntry.TYPE_ROBIN.equals(target.type);
        if (isRobin) {
            err = engine.loadRobinPack(target.mainPath, target.auxPath);
        } else if (ModelEntry.TYPE_GLB_VRM.equals(target.type)) {
            err = engine.loadGlbVrm(target.mainPath);
        } else if (ModelEntry.TYPE_PMX.equals(target.type)) {
            err = engine.loadPmx(target.mainPath);
        } else {
            err = engine.loadDemo();
        }

        if (err != null) {
            Log.e(TAG, "Model load failed (" + target.name + "): " + err);
            engine.loadDemo();
            String glErr = engine.glInit(viewW, viewH, 0);
            engine.uploadAllTextures(null, false);
            applyOptions();
            notifyStatus(engine.getSummary(), "加载失败，已回退内置角色: " + err + (glErr != null ? " / " + glErr : ""));
            return;
        }

        String glErr = engine.glInit(viewW, viewH, 0);
        if (glErr != null) {
            Log.e(TAG, "GL init failed: " + glErr);
            notifyStatus("", "GLES3 初始化失败: " + glErr);
            return;
        }
        File dir = (target.dirPath != null && !target.dirPath.isEmpty()) ? new File(target.dirPath) : null;
        engine.uploadAllTextures(dir, isRobin);
        applyOptions();

        if (activeOptions != null) {
            if (activeOptions.hasCustomCam) {
                engine.setCamera(activeOptions.camYaw, activeOptions.camPitch, activeOptions.camZoom,
                        activeOptions.camPanX, activeOptions.camPanY);
            } else {
                engine.preset(activeOptions.camPreset);
            }
            if (!isRobin) {
                applyPoseJson(engine, activeOptions.manualPoseJson);
                if (activeOptions.activeVmdPath != null && !activeOptions.activeVmdPath.isEmpty()
                        && new File(activeOptions.activeVmdPath).isFile()) {
                    engine.loadVmd(activeOptions.activeVmdPath);
                } else if (activeOptions.actionPreset >= 0 && (activeOptions.actionLoop || activeOptions.actionPreset > 0)) {
                    engine.setActionPreset(activeOptions.actionPreset, activeOptions.actionLoop);
                }
            } else {
                if (engine.getPartCount() > 4) {
                    boolean full = activeOptions.hideClothes;
                    engine.setPartVisible(engine.getPartCount() - 5, !activeOptions.hideShoes && !full && !activeOptions.innerBare);
                    engine.setPartVisible(engine.getPartCount() - 4, !full);
                    engine.setPartVisible(engine.getPartCount() - 3, !full && !activeOptions.hideOuter);
                    engine.setPartVisible(engine.getPartCount() - 2, !full && !activeOptions.hideSkirt);
                    engine.setPartVisible(engine.getPartCount() - 1, !activeOptions.innerBare);
                    engine.setStockingPhysics(activeOptions.stockingStiffness, activeOptions.stockingToughness,
                            activeOptions.stockingRunTendency, activeOptions.stockingTension,
                            activeOptions.stockingAdhesion, activeOptions.stockingPullWrinkles);
                    engine.setGarmentPeel(activeOptions.outerPeel, activeOptions.skirtPeel);
                    if (activeOptions.stockingTearPreset > 0) engine.presetStockingTears(activeOptions.stockingTearPreset);
                }
                if (activeOptions.actionPreset >= 0 && (activeOptions.actionLoop || activeOptions.actionPreset > 0)) {
                    engine.setActionPreset(activeOptions.actionPreset, activeOptions.actionLoop);
                }
            }
            /* Full-modality stockings (Robin + Universal VRM/PMX/Demo), Studio Lighting & Fluid 2.0 */
            float[] stRgb = ModelLibraryManager.stockingRgb(activeOptions.stockingColorIdx);
            engine.setStocking(activeOptions.stockingOn, stRgb[0], stRgb[1], stRgb[2],
                    activeOptions.stockingDenier, activeOptions.stockingStyle,
                    activeOptions.stockingLeft, activeOptions.stockingRight);
            engine.setStudioLighting(activeOptions.lightAzim, activeOptions.lightElev,
                    activeOptions.lightTemp, activeOptions.bloomStrength, activeOptions.dofStrength);
            float[] liq = ModelLibraryManager.liquidRgba(activeOptions.liquidPresetIdx);
            engine.setStockingLiquid(activeOptions.liquidFlow, activeOptions.liquidSpread,
                    activeOptions.liquidViscosity, activeOptions.liquidSurfaceTension,
                    activeOptions.liquidAbsorption, activeOptions.liquidEvaporation,
                    liq[0], liq[1], liq[2], activeOptions.liquidOpacity);
            engine.setStockingLiquidModes(activeOptions.liquidRain, activeOptions.liquidSlowMo);
        }
        notifyStatus(engine.getSummary(), null);
    }

    private void notifyStatus(final String summary, final String error) {
        final StatusListener l = this.listener;
        if (l != null) {
            mainHandler.post(() -> l.onStatus(summary, error));
        }
    }
}
