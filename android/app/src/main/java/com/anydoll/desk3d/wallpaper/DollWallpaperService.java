package com.anydoll.desk3d.wallpaper;

import android.app.KeyguardManager;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.os.Build;
import android.os.PowerManager;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.opengl.EGL14;
import android.opengl.EGLConfig;
import android.opengl.EGLContext;
import android.opengl.EGLDisplay;
import android.opengl.EGLSurface;
import android.service.wallpaper.WallpaperService;
import android.util.Log;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;

import com.anydoll.desk3d.engine.DollGlRenderer;
import com.anydoll.desk3d.engine.NativeDollEngine;
import com.anydoll.desk3d.model.CustomAnimStorage;
import com.anydoll.desk3d.model.ModelLibraryManager;
import com.anydoll.desk3d.model.ModelLibraryManager.ModelEntry;
import com.anydoll.desk3d.model.ModelLibraryManager.RenderOptions;

import java.io.File;

/**
 * Battery-aware OpenGL ES 3.0 2K Crisp 3D Character Live Wallpaper Service (v2.0.0).
 * - 1:1 exact sync with Studio Preview: 2K SSAA + 4K Shadows + CAS, Camera, Pose Studio, Action & VMD Dance.
 * - Rich Desktop Interaction:
 *   - Single tap on head/face/hand/body/skirt -> 3D bone hit-zone reaction!
 *   - Swipe across screen -> eye/head follow + live hair/skirt Verlet wind flutter!
 *   - Double tap -> configurable action (next pose/action, cycle camera view, or happy react).
 *   - Home screen page swipe -> smooth 3D parallax + gravity tilt.
 */
public final class DollWallpaperService extends WallpaperService {
    private static final String TAG = "AnyDollWallpaper";

    @Override
    public Engine onCreateEngine() {
        return new DollEngine();
    }

    private final class DollEngine extends Engine implements SensorEventListener, SharedPreferences.OnSharedPreferenceChangeListener {
        private RenderThread thread;
        private SensorManager sensorManager;
        private Sensor gravitySensor;
        private long lastTapMs = 0L, downMs = 0L;
        private float downX = 0f, downY = 0f, prevX = 0f, prevY = 0f;
        private boolean movedMuch = false;
        private boolean wmVisible = true;
        private boolean screenReceiverRegistered = false;
        private int surfaceW = 1080, surfaceH = 1920;

        private final BroadcastReceiver screenStateReceiver = new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent intent) {
                if (intent == null || intent.getAction() == null) return;
                String act = intent.getAction();
                if (Intent.ACTION_SCREEN_ON.equals(act) || Intent.ACTION_USER_PRESENT.equals(act)) {
                    /* Honor MagicOS Keyguard/Bouncer often wakes directly into lockscreen without
                     * re-sending onVisibilityChanged(true). Wake RenderThread immediately on SCREEN_ON! */
                    updateEffectiveVisibility(wmVisible || isScreenAwakeOnKeyguard() || Intent.ACTION_USER_PRESENT.equals(act));
                } else if (Intent.ACTION_SCREEN_OFF.equals(act)) {
                    updateEffectiveVisibility(false);
                }
            }
        };

        @Override
        public void onCreate(SurfaceHolder surfaceHolder) {
            super.onCreate(surfaceHolder);
            setTouchEventsEnabled(true);
            sensorManager = (SensorManager) getSystemService(Context.SENSOR_SERVICE);
            if (sensorManager != null) {
                gravitySensor = sensorManager.getDefaultSensor(Sensor.TYPE_GRAVITY);
            }
            ModelLibraryManager.prefs(DollWallpaperService.this).registerOnSharedPreferenceChangeListener(this);
            try {
                IntentFilter f = new IntentFilter();
                f.addAction(Intent.ACTION_SCREEN_ON);
                f.addAction(Intent.ACTION_SCREEN_OFF);
                f.addAction(Intent.ACTION_USER_PRESENT);
                if (Build.VERSION.SDK_INT >= 33) {
                    registerReceiver(screenStateReceiver, f, Context.RECEIVER_NOT_EXPORTED);
                } else {
                    registerReceiver(screenStateReceiver, f);
                }
                screenReceiverRegistered = true;
            } catch (Throwable t) {
                Log.w(TAG, "Failed registering screenStateReceiver", t);
            }
        }

        @Override
        public void onDestroy() {
            if (screenReceiverRegistered) {
                try { unregisterReceiver(screenStateReceiver); } catch (Throwable ignored) {}
                screenReceiverRegistered = false;
            }
            stopSensors();
            ModelLibraryManager.prefs(DollWallpaperService.this).unregisterOnSharedPreferenceChangeListener(this);
            stopRenderThread();
            super.onDestroy();
        }

        @Override
        public void onSurfaceCreated(SurfaceHolder holder) {
            super.onSurfaceCreated(holder);
            stopRenderThread();
            thread = new RenderThread(holder);
            thread.start();
        }

        @Override
        public void onSurfaceChanged(SurfaceHolder holder, int format, int width, int height) {
            super.onSurfaceChanged(holder, format, width, height);
            surfaceW = Math.max(width, 1);
            surfaceH = Math.max(height, 1);
            if (thread != null) thread.requestResize(surfaceW, surfaceH);
        }

        @Override
        public void onSurfaceDestroyed(SurfaceHolder holder) {
            stopSensors();
            stopRenderThread();
            super.onSurfaceDestroyed(holder);
        }

        private boolean isScreenInteractive() {
            try {
                PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
                return pm != null && pm.isInteractive();
            } catch (Throwable ignored) {
                return false;
            }
        }

        private boolean isScreenAwakeOnKeyguard() {
            try {
                PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
                KeyguardManager km = (KeyguardManager) getSystemService(Context.KEYGUARD_SERVICE);
                return pm != null && pm.isInteractive() && km != null && km.isKeyguardLocked();
            } catch (Throwable ignored) {
                return false;
            }
        }

        private void updateEffectiveVisibility(boolean effectiveVisible) {
            if (thread != null) {
                if (effectiveVisible) thread.requestReloadConfig();
                thread.setVisible(effectiveVisible);
            }
            if (effectiveVisible) startSensorsIfEnabled();
            else stopSensors();
        }

        @Override
        public void onVisibilityChanged(boolean visible) {
            wmVisible = visible;
            /* On Honor MagicOS Lockscreen & PIN/Face bouncer, SystemUI may report visible=false while showing
             * the live wallpaper surface behind lockscreen widgets or bouncer blur. Keep rendering whenever
             * the screen is awake on keyguard so the 3D model stays dynamically alive! */
            boolean effectiveVisible = (visible && isScreenInteractive()) || isScreenAwakeOnKeyguard() || visible;
            if (!isScreenInteractive() && !visible) effectiveVisible = false;
            updateEffectiveVisibility(effectiveVisible);
        }

        @Override
        public android.os.Bundle onCommand(String action, int x, int y, int z, android.os.Bundle extras, boolean resultRequested) {
            if (thread != null && action != null) {
                String low = action.toLowerCase();
                if (low.contains("goingtosleep") || low.contains("sleep")) {
                    /* Only pause if the screen is actually turning off (not an out-of-order wake/keyguard event) */
                    if (!isScreenAwakeOnKeyguard()) {
                        updateEffectiveVisibility(false);
                    }
                } else if (low.contains("wakingup") || low.contains("keyguard") || low.contains("unlock")
                        || low.contains("bouncer") || low.contains("screen_on") || low.contains("dream")) {
                    updateEffectiveVisibility(true);
                }
            }
            return super.onCommand(action, x, y, z, extras, resultRequested);
        }

        @Override
        public void onTouchEvent(MotionEvent event) {
            if (thread == null) return;
            int act = event.getActionMasked();
            if (act == MotionEvent.ACTION_DOWN) {
                downX = prevX = event.getX();
                downY = prevY = event.getY();
                downMs = System.currentTimeMillis();
                movedMuch = false;
            } else if (act == MotionEvent.ACTION_MOVE) {
                float dx = event.getX() - prevX;
                float dy = event.getY() - prevY;
                if (Math.hypot(event.getX() - downX, event.getY() - downY) > 22f) movedMuch = true;
                float nx = (event.getX() / Math.max(surfaceW, 1)) * 2f - 1f;
                float ny = (event.getY() / Math.max(surfaceH, 1)) * 2f - 1f;
                thread.setLook(nx * 0.55f, -ny * 0.30f);
                thread.addSwipeImpulse(event.getX() / Math.max(surfaceW, 1), event.getY() / Math.max(surfaceH, 1), dx, dy);
                prevX = event.getX();
                prevY = event.getY();
            } else if (act == MotionEvent.ACTION_UP) {
                thread.setLook(0f, 0f);
                long dur = System.currentTimeMillis() - downMs;
                if (!movedMuch && dur < 280L) {
                    long now = System.currentTimeMillis();
                    if (now - lastTapMs < 330L) {
                        thread.triggerDoubleTap();
                        lastTapMs = 0L;
                    } else {
                        float nx = event.getX() / Math.max(surfaceW, 1);
                        float ny = event.getY() / Math.max(surfaceH, 1);
                        thread.triggerHitZoneTap(nx, ny);
                        lastTapMs = now;
                    }
                }
            } else if (act == MotionEvent.ACTION_CANCEL) {
                thread.setLook(0f, 0f);
            }
            super.onTouchEvent(event);
        }

        @Override
        public void onOffsetsChanged(float xOffset, float yOffset, float xOffsetStep, float yOffsetStep, int xPixelOffset, int yPixelOffset) {
            if (thread != null) {
                float centered = (xOffset - 0.5f);
                thread.setLook(centered * 0.45f, 0f);
            }
        }

        @Override
        public void onSharedPreferenceChanged(SharedPreferences sharedPreferences, String key) {
            if (ModelLibraryManager.KEY_CONFIG_REV.equals(key) ||
                ModelLibraryManager.KEY_ACTIVE_ID.equals(key)) {
                if (thread != null) thread.requestReloadConfig();
                if (isVisible()) startSensorsIfEnabled();
            }
        }

        private void startSensorsIfEnabled() {
            RenderOptions o = ModelLibraryManager.loadOptions(DollWallpaperService.this);
            if (o.gyroOn && sensorManager != null && gravitySensor != null) {
                sensorManager.unregisterListener(this);
                sensorManager.registerListener(this, gravitySensor, SensorManager.SENSOR_DELAY_GAME);
            } else {
                stopSensors();
            }
        }

        private void stopSensors() {
            if (sensorManager != null) sensorManager.unregisterListener(this);
        }

        @Override
        public void onSensorChanged(SensorEvent event) {
            if (thread != null && event.sensor.getType() == Sensor.TYPE_GRAVITY) {
                float gx = Math.max(-1f, Math.min(1f, -event.values[0] / 6.5f));
                float gy = Math.max(-1f, Math.min(1f, (event.values[1] - 6.0f) / 6.5f));
                thread.setGyro(gx, gy);
            }
        }

        @Override
        public void onAccuracyChanged(Sensor sensor, int accuracy) {}

        private void stopRenderThread() {
            if (thread != null) {
                thread.requestExit();
                try { thread.join(1500); } catch (InterruptedException ignored) {}
                thread = null;
            }
        }
    }

    private final class RenderThread extends Thread {
        private final SurfaceHolder holder;
        private final Object lock = new Object();
        private volatile boolean running = true;
        private volatile boolean visible = true;
        private volatile boolean configDirty = true;
        private volatile boolean resizeDirty = false;
        private volatile boolean doubleTapPending = false;
        private volatile boolean hitTapPending = false;
        private volatile float hitNormX = 0.5f, hitNormY = 0.5f;
        private volatile float swipeNormX = 0.5f, swipeNormY = 0.5f;
        private volatile float swipeDx = 0f, swipeDy = 0f;
        private volatile int reqW = 1080, reqH = 1920;
        private volatile float gyroX = 0f, gyroY = 0f, lookYaw = 0f, lookPitch = 0f;

        private EGLDisplay eglDisplay = EGL14.EGL_NO_DISPLAY;
        private EGLContext eglContext = EGL14.EGL_NO_CONTEXT;
        private EGLSurface eglSurface = EGL14.EGL_NO_SURFACE;
        private NativeDollEngine engine;
        private String loadedModelId = "";
        private String loadedVmdPath = "";
        private String loadedCustomAnimFile = "";
        private int appliedActionPreset = -999;
        private boolean appliedActionLoop = false;
        private int fpsCap = 120;
        private double smoothDt = 0.0;
        private int wpDoubleTapAction = 0;
        private int cycleActionIdx = 0;
        private int cycleCamIdx = 0;

        RenderThread(SurfaceHolder holder) {
            super("AnyDollWallpaperGL");
            this.holder = holder;
        }

        void setVisible(boolean v) {
            synchronized (lock) { visible = v; lock.notifyAll(); }
        }

        void requestResize(int w, int h) {
            synchronized (lock) { reqW = w; reqH = h; resizeDirty = true; lock.notifyAll(); }
        }

        void requestReloadConfig() {
            synchronized (lock) { configDirty = true; lock.notifyAll(); }
        }

        void triggerDoubleTap() { doubleTapPending = true; }

        void triggerHitZoneTap(float nx, float ny) {
            hitNormX = nx; hitNormY = ny; hitTapPending = true;
        }

        void addSwipeImpulse(float nx, float ny, float dx, float dy) {
            swipeNormX = nx; swipeNormY = ny;
            swipeDx += dx; swipeDy += dy;
        }

        void setGyro(float gx, float gy) { gyroX = gx; gyroY = gy; }
        void setLook(float y, float p) { lookYaw = y; lookPitch = p; }

        void requestExit() {
            synchronized (lock) { running = false; lock.notifyAll(); }
        }

        @Override
        public void run() {
            if (!initEgl()) return;
            engine = new NativeDollEngine();
            String umo = ModelLibraryManager.ensureRobinMotionLib(getApplicationContext());
            if (umo != null && !umo.isEmpty()) engine.loadMotionLib(umo);
            long lastNs = System.nanoTime();

            try {
                while (running) {
                    synchronized (lock) {
                        while (running && !visible) {
                            /* Self-heal if screen is awake on Keyguard (e.g. missed OEM wake callback) */
                            try {
                                PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
                                KeyguardManager km = (KeyguardManager) getSystemService(Context.KEYGUARD_SERVICE);
                                if (pm != null && pm.isInteractive() && km != null && km.isKeyguardLocked()) {
                                    visible = true;
                                    break;
                                }
                                lock.wait((pm != null && pm.isInteractive()) ? 350L : 0L);
                            } catch (Throwable ignored) {
                                try { lock.wait(500L); } catch (InterruptedException ignored2) {}
                            }
                            lastNs = System.nanoTime();
                        }
                    }
                    if (!running) break;

                    if (configDirty) {
                        configDirty = false;
                        syncModelAndOptions();
                    }
                    if (resizeDirty) {
                        resizeDirty = false;
                        engine.glResize(reqW, reqH);
                    }
                    if (hitTapPending) {
                        hitTapPending = false;
                        /* Only react when user actually touches the 3D character (never empty background!) */
                        engine.touchAt(hitNormX, hitNormY);
                    }
                    if (doubleTapPending) {
                        doubleTapPending = false;
                        handleDoubleTapAction();
                    }
                    if (Math.abs(swipeDx) > 0.1f || Math.abs(swipeDy) > 0.1f) {
                        engine.grabDrag(swipeNormX, swipeNormY, swipeDx, swipeDy);
                        swipeDx = 0f;
                        swipeDy = 0f;
                    }
                    engine.setGyro(gyroX, gyroY);
                    engine.setLook(lookYaw, lookPitch);

                    long now = System.nanoTime();
                    double rawDt = (now - lastNs) * 1e-9;
                    lastNs = now;
                    if (rawDt < 0.001) rawDt = 0.001;
                    if (rawDt > 0.05) rawDt = 0.05;
                    if (smoothDt <= 0.0 || rawDt > 0.045) {
                        smoothDt = rawDt;
                    } else {
                        double capped = (rawDt > smoothDt * 2.2) ? (smoothDt * 1.6) : rawDt;
                        smoothDt = smoothDt * 0.72 + capped * 0.28;
                    }

                    engine.stepAndRender(smoothDt);
                    EGL14.eglSwapBuffers(eglDisplay, eglSurface);

                    /* Rely on Surface.setFrameRate + eglSwapBuffers VSync at >=60Hz; only pace for battery-saver <60fps */
                    if (fpsCap > 0 && fpsCap < 60) {
                        long frameBudgetNs = 1_000_000_000L / Math.max(fpsCap, 24);
                        long elapsedNs = System.nanoTime() - now;
                        long sleepNs = frameBudgetNs - elapsedNs;
                        if (sleepNs > 1_500_000L) {
                            try { Thread.sleep(sleepNs / 1_000_000L, (int) (sleepNs % 1_000_000L)); }
                            catch (InterruptedException ignored) {}
                        }
                    }
                }
            } finally {
                if (engine != null) {
                    engine.destroy();
                    engine = null;
                }
                releaseEgl();
            }
        }

        private void handleDoubleTapAction() {
            if (wpDoubleTapAction == 1) {
                cycleCamIdx = (cycleCamIdx + 1) % 3;
                engine.preset(cycleCamIdx);
            } else if (wpDoubleTapAction == 2) {
                engine.triggerMood(2);
                engine.triggerGesture(cycleActionIdx++);
            } else {
                int n = engine.getClipCount();
                if (n > 0) {
                    cycleActionIdx = (cycleActionIdx + 1) % n;
                    engine.setActionPreset(cycleActionIdx, false);
                } else {
                    engine.tapReact();
                }
            }
        }

        private void applyWallpaperFrameRate(int targetFps) {
            try {
                Surface s = holder != null ? holder.getSurface() : null;
                if (s == null || !s.isValid()) return;
                float fps = (float) Math.max(targetFps, 24);
                if (Build.VERSION.SDK_INT >= 31) {
                    s.setFrameRate(fps, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT,
                            Surface.CHANGE_FRAME_RATE_ONLY_IF_SEAMLESS);
                } else if (Build.VERSION.SDK_INT >= 30) {
                    s.setFrameRate(fps, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
                }
            } catch (Throwable ignored) {}
        }

        private void syncModelAndOptions() {
            ModelEntry entry = ModelLibraryManager.ensureMaterialized(
                    DollWallpaperService.this, ModelLibraryManager.getActiveModel(DollWallpaperService.this));
            RenderOptions opts = ModelLibraryManager.loadOptions(DollWallpaperService.this);
            fpsCap = opts.fpsCap;
            applyWallpaperFrameRate(fpsCap);
            wpDoubleTapAction = opts.wpDoubleTapAction;

            boolean modelJustLoaded = false;
            boolean isRobin = ModelEntry.TYPE_ROBIN.equals(entry.type);
            if (!entry.id.equals(loadedModelId)) {
                String err;
                if (isRobin) {
                    err = engine.loadRobinPack(entry.mainPath, entry.auxPath);
                } else if (ModelEntry.TYPE_GLB_VRM.equals(entry.type)) {
                    err = engine.loadGlbVrm(entry.mainPath);
                } else if (ModelEntry.TYPE_PMX.equals(entry.type)) {
                    err = engine.loadPmx(entry.mainPath);
                } else {
                    err = engine.loadDemo();
                }
                if (err != null) {
                    Log.e(TAG, "Wallpaper model load failed: " + err);
                    engine.loadDemo();
                    isRobin = false;
                }
                engine.glInit(reqW, reqH, 0);
                File dir = (entry.dirPath != null && !entry.dirPath.isEmpty()) ? new File(entry.dirPath) : null;
                engine.uploadAllTextures(dir, isRobin);
                loadedModelId = entry.id;
                loadedVmdPath = "";
                loadedCustomAnimFile = "";
                appliedActionPreset = -999;
                modelJustLoaded = true;
            }

            engine.setOptions(opts.bgTheme, opts.showFloor, opts.showOutline, opts.physicsOn, opts.autoBlink, opts.lookAt);
            engine.setQuality(opts.qualityLevel, opts.sharpen);

            if (opts.hasCustomCam) {
                engine.setCamera(opts.camYaw, opts.camPitch, opts.camZoom, opts.camPanX, opts.camPanY);
            } else {
                engine.preset(opts.camPreset);
            }

            String targetCustomAnim = CustomAnimStorage.getWallpaperAnimFile(DollWallpaperService.this);
            if (targetCustomAnim == null) targetCustomAnim = "";
            if (modelJustLoaded || !targetCustomAnim.equals(loadedCustomAnimFile)) {
                if (!targetCustomAnim.isEmpty()) {
                    String caJson = CustomAnimStorage.loadWallpaperAnimJson(DollWallpaperService.this);
                    if (caJson != null && !caJson.isEmpty()) {
                        engine.animLoadJson(caJson);
                    } else {
                        engine.animClear();
                    }
                } else {
                    engine.animClear();
                }
                loadedCustomAnimFile = targetCustomAnim;
            }

            boolean actionChanged = modelJustLoaded || (opts.actionPreset != appliedActionPreset) || (opts.actionLoop != appliedActionLoop);
            if (!isRobin) {
                if (loadedCustomAnimFile.isEmpty()) {
                    DollGlRenderer.applyPoseJson(engine, opts.manualPoseJson);
                }
                String targetVmd = opts.activeVmdPath != null ? opts.activeVmdPath : "";
                if (!targetVmd.equals(loadedVmdPath)) {
                    if (!targetVmd.isEmpty() && new File(targetVmd).isFile()) {
                        engine.loadVmd(targetVmd);
                    } else {
                        engine.stopVmd();
                    }
                    loadedVmdPath = targetVmd;
                }
                if (targetVmd.isEmpty() && actionChanged && opts.actionPreset >= 0 && (opts.actionLoop || opts.actionPreset > 0)) {
                    engine.setActionPreset(opts.actionPreset, opts.actionLoop);
                    appliedActionPreset = opts.actionPreset;
                    appliedActionLoop = opts.actionLoop;
                }
            } else {
                if (engine.getPartCount() > 4) {
                    boolean full = opts.hideClothes;
                    engine.setPartVisible(engine.getPartCount() - 5, !opts.hideShoes && !full && !opts.innerBare);
                    engine.setPartVisible(engine.getPartCount() - 4, !full);
                    engine.setPartVisible(engine.getPartCount() - 3, !full && !opts.hideOuter);
                    engine.setPartVisible(engine.getPartCount() - 2, !full && !opts.hideSkirt);
                    engine.setPartVisible(engine.getPartCount() - 1, !opts.innerBare);
                    engine.setStockingPhysics(opts.stockingStiffness, opts.stockingToughness,
                            opts.stockingRunTendency, opts.stockingTension,
                            opts.stockingAdhesion, opts.stockingPullWrinkles);
                    engine.setGarmentPeel(opts.outerPeel, opts.skirtPeel);
                    engine.presetStockingTears(opts.stockingTearPreset);
                }
                if (loadedCustomAnimFile.isEmpty() && opts.manualPoseJson != null && !opts.manualPoseJson.isEmpty()) {
                    DollGlRenderer.applyPoseJson(engine, opts.manualPoseJson);
                }
                if (actionChanged && opts.actionPreset >= 0 && (opts.actionLoop || opts.actionPreset > 0)) {
                    engine.setActionPreset(opts.actionPreset, opts.actionLoop);
                    appliedActionPreset = opts.actionPreset;
                    appliedActionLoop = opts.actionLoop;
                }
            }
            /* Full-modality stockings (Robin + VRM/PMX/Demo), Studio Lighting & Fluid 2.0 */
            float[] stRgb = ModelLibraryManager.stockingRgb(opts.stockingColorIdx);
            engine.setStocking(opts.stockingOn, stRgb[0], stRgb[1], stRgb[2],
                    opts.stockingDenier, opts.stockingStyle,
                    opts.stockingLeft, opts.stockingRight);
            engine.setStudioLighting(opts.lightAzim, opts.lightElev,
                    opts.lightTemp, opts.bloomStrength, opts.dofStrength);
            float[] liq = ModelLibraryManager.liquidRgba(opts.liquidPresetIdx);
            engine.setStockingLiquid(opts.liquidFlow, opts.liquidSpread,
                    opts.liquidViscosity, opts.liquidSurfaceTension,
                    opts.liquidAbsorption, opts.liquidEvaporation,
                    liq[0], liq[1], liq[2], opts.liquidOpacity);
            engine.setStockingLiquidModes(opts.liquidRain, opts.liquidSlowMo);
        }

        private boolean initEgl() {
            eglDisplay = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY);
            if (eglDisplay == EGL14.EGL_NO_DISPLAY) return false;
            int[] ver = new int[2];
            if (!EGL14.eglInitialize(eglDisplay, ver, 0, ver, 1)) return false;

            int EGL_OPENGL_ES3_BIT = 0x00000040;
            int[][] attrList = {
                {
                    EGL14.EGL_RED_SIZE, 8, EGL14.EGL_GREEN_SIZE, 8, EGL14.EGL_BLUE_SIZE, 8, EGL14.EGL_ALPHA_SIZE, 8,
                    EGL14.EGL_DEPTH_SIZE, 24, EGL14.EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                    EGL14.EGL_SAMPLE_BUFFERS, 1, EGL14.EGL_SAMPLES, 4, EGL14.EGL_NONE
                },
                {
                    EGL14.EGL_RED_SIZE, 8, EGL14.EGL_GREEN_SIZE, 8, EGL14.EGL_BLUE_SIZE, 8, EGL14.EGL_ALPHA_SIZE, 8,
                    EGL14.EGL_DEPTH_SIZE, 24, EGL14.EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL14.EGL_NONE
                }
            };

            EGLConfig[] configs = new EGLConfig[1];
            int[] num = new int[1];
            EGLConfig chosen = null;
            for (int[] attrs : attrList) {
                if (EGL14.eglChooseConfig(eglDisplay, attrs, 0, configs, 0, 1, num, 0) && num[0] > 0) {
                    chosen = configs[0];
                    break;
                }
            }
            if (chosen == null) return false;

            int[] ctxAttrs = { EGL14.EGL_CONTEXT_CLIENT_VERSION, 3, EGL14.EGL_NONE };
            eglContext = EGL14.eglCreateContext(eglDisplay, chosen, EGL14.EGL_NO_CONTEXT, ctxAttrs, 0);
            if (eglContext == EGL14.EGL_NO_CONTEXT) return false;

            int[] surfAttrs = { EGL14.EGL_NONE };
            eglSurface = EGL14.eglCreateWindowSurface(eglDisplay, chosen, holder, surfAttrs, 0);
            if (eglSurface == EGL14.EGL_NO_SURFACE) return false;

            if (!EGL14.eglMakeCurrent(eglDisplay, eglSurface, eglSurface, eglContext)) return false;
            int[] dim = new int[1];
            if (EGL14.eglQuerySurface(eglDisplay, eglSurface, EGL14.EGL_WIDTH, dim, 0) && dim[0] > 0) reqW = dim[0];
            if (EGL14.eglQuerySurface(eglDisplay, eglSurface, EGL14.EGL_HEIGHT, dim, 0) && dim[0] > 0) reqH = dim[0];
            return true;
        }

        private void releaseEgl() {
            if (eglDisplay != EGL14.EGL_NO_DISPLAY) {
                EGL14.eglMakeCurrent(eglDisplay, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT);
                if (eglSurface != EGL14.EGL_NO_SURFACE) EGL14.eglDestroySurface(eglDisplay, eglSurface);
                if (eglContext != EGL14.EGL_NO_CONTEXT) EGL14.eglDestroyContext(eglDisplay, eglContext);
                EGL14.eglTerminate(eglDisplay);
            }
            eglSurface = EGL14.EGL_NO_SURFACE;
            eglContext = EGL14.EGL_NO_CONTEXT;
            eglDisplay = EGL14.EGL_NO_DISPLAY;
        }
    }
}
