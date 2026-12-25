package com.anydoll.desk3d.wallpaper;

import android.content.Context;
import android.content.SharedPreferences;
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
import android.view.SurfaceHolder;

import com.anydoll.desk3d.engine.NativeDollEngine;
import com.anydoll.desk3d.model.ModelLibraryManager;
import com.anydoll.desk3d.model.ModelLibraryManager.ModelEntry;
import com.anydoll.desk3d.model.ModelLibraryManager.RenderOptions;

import java.io.File;

/**
 * Battery-aware OpenGL ES 3.0 3D Character Live Wallpaper Service.
 * Shares active model & preferences with MainActivity and hot-reloads on changes.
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
        private long lastTapMs = 0L;
        private float lastTouchX = 0f, lastTouchY = 0f;
        private int surfaceW = 1080, surfaceH = 1920;

        @Override
        public void onCreate(SurfaceHolder surfaceHolder) {
            super.onCreate(surfaceHolder);
            setTouchEventsEnabled(true);
            sensorManager = (SensorManager) getSystemService(Context.SENSOR_SERVICE);
            if (sensorManager != null) {
                gravitySensor = sensorManager.getDefaultSensor(Sensor.TYPE_GRAVITY);
            }
            ModelLibraryManager.prefs(DollWallpaperService.this).registerOnSharedPreferenceChangeListener(this);
        }

        @Override
        public void onDestroy() {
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

        @Override
        public void onVisibilityChanged(boolean visible) {
            if (thread != null) thread.setVisible(visible);
            if (visible) startSensorsIfEnabled();
            else stopSensors();
        }

        @Override
        public void onTouchEvent(MotionEvent event) {
            if (thread == null) return;
            int act = event.getActionMasked();
            if (act == MotionEvent.ACTION_DOWN) {
                lastTouchX = event.getX();
                lastTouchY = event.getY();
                long now = System.currentTimeMillis();
                if (now - lastTapMs < 320L) {
                    thread.triggerTapReact();
                    lastTapMs = 0L;
                } else {
                    lastTapMs = now;
                }
            } else if (act == MotionEvent.ACTION_MOVE) {
                float nx = (event.getX() / Math.max(surfaceW, 1)) * 2f - 1f;
                float ny = (event.getY() / Math.max(surfaceH, 1)) * 2f - 1f;
                thread.setLook(nx * 0.55f, -ny * 0.30f);
                lastTouchX = event.getX();
                lastTouchY = event.getY();
            } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                thread.setLook(0f, 0f);
            }
            super.onTouchEvent(event);
        }

        @Override
        public void onOffsetsChanged(float xOffset, float yOffset, float xOffsetStep, float yOffsetStep, int xPixelOffset, int yPixelOffset) {
            if (thread != null) {
                /* Subtle 3D parallax yaw as user swipes launcher pages */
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
        private volatile boolean tapPending = false;
        private volatile int reqW = 1080, reqH = 1920;
        private volatile float gyroX = 0f, gyroY = 0f, lookYaw = 0f, lookPitch = 0f;

        private EGLDisplay eglDisplay = EGL14.EGL_NO_DISPLAY;
        private EGLContext eglContext = EGL14.EGL_NO_CONTEXT;
        private EGLSurface eglSurface = EGL14.EGL_NO_SURFACE;
        private NativeDollEngine engine;
        private String loadedModelId = "";
        private int fpsCap = 60;

        RenderThread(SurfaceHolder holder) {
            super("AnyDollWallpaperGL");
            this.holder = holder;
        }

        void setVisible(boolean v) {
            synchronized (lock) {
                visible = v;
                lock.notifyAll();
            }
        }

        void requestResize(int w, int h) {
            synchronized (lock) {
                reqW = w; reqH = h; resizeDirty = true;
                lock.notifyAll();
            }
        }

        void requestReloadConfig() {
            synchronized (lock) {
                configDirty = true;
                lock.notifyAll();
            }
        }

        void triggerTapReact() { tapPending = true; }
        void setGyro(float gx, float gy) { gyroX = gx; gyroY = gy; }
        void setLook(float y, float p) { lookYaw = y; lookPitch = p; }

        void requestExit() {
            synchronized (lock) {
                running = false;
                lock.notifyAll();
            }
        }

        @Override
        public void run() {
            if (!initEgl()) return;
            engine = new NativeDollEngine();
            long lastNs = System.nanoTime();

            try {
                while (running) {
                    synchronized (lock) {
                        while (running && !visible) {
                            try { lock.wait(); } catch (InterruptedException ignored) {}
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
                    if (tapPending) {
                        tapPending = false;
                        engine.tapReact();
                    }
                    engine.setGyro(gyroX, gyroY);
                    engine.setLook(lookYaw, lookPitch);

                    long now = System.nanoTime();
                    double dt = (now - lastNs) * 1e-9;
                    lastNs = now;
                    if (dt < 0.0) dt = 0.0;
                    if (dt > 0.05) dt = 0.05;

                    engine.stepAndRender(dt);
                    EGL14.eglSwapBuffers(eglDisplay, eglSurface);

                    /* Pace cleanly to configured FPS cap to protect battery & thermals */
                    long frameBudgetNs = 1_000_000_000L / Math.max(fpsCap, 24);
                    long elapsedNs = System.nanoTime() - now;
                    long sleepNs = frameBudgetNs - elapsedNs;
                    if (sleepNs > 1_500_000L) {
                        try { Thread.sleep(sleepNs / 1_000_000L, (int) (sleepNs % 1_000_000L)); }
                        catch (InterruptedException ignored) {}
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

        private void syncModelAndOptions() {
            ModelEntry entry = ModelLibraryManager.getActiveModel(DollWallpaperService.this);
            RenderOptions opts = ModelLibraryManager.loadOptions(DollWallpaperService.this);
            fpsCap = opts.fpsCap;

            if (!entry.id.equals(loadedModelId)) {
                boolean isRobin = ModelEntry.TYPE_ROBIN.equals(entry.type);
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
            }
            engine.setOptions(opts.bgTheme, opts.showFloor, opts.showOutline, opts.physicsOn, opts.autoBlink, opts.lookAt);
            engine.preset(opts.camPreset);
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
