package com.anydoll.desk3d.engine;

import android.content.Context;
import android.opengl.GLSurfaceView;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import com.anydoll.desk3d.model.ModelLibraryManager;
import com.anydoll.desk3d.model.ModelLibraryManager.ModelEntry;
import com.anydoll.desk3d.model.ModelLibraryManager.RenderOptions;

import java.io.File;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/**
 * OpenGL ES 3.0 GLSurfaceView.Renderer driving NativeDollEngine inside the interactive studio preview.
 */
public final class DollGlRenderer implements GLSurfaceView.Renderer {
    private static final String TAG = "AnyDollRenderer";

    public interface StatusListener {
        void onStatus(String summary, String error);
    }

    private final Context appContext;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private final NativeDollEngine engine = new NativeDollEngine();

    private volatile StatusListener listener;
    private volatile ModelEntry activeEntry;
    private volatile ModelEntry pendingEntry;
    private volatile RenderOptions activeOptions;
    private volatile boolean optionsDirty = true;

    private int viewW = 1080, viewH = 1920;
    private long lastNs = 0L;
    private boolean glReady = false;

    public DollGlRenderer(Context ctx) {
        this.appContext = ctx.getApplicationContext();
        this.activeEntry = ModelLibraryManager.getActiveModel(appContext);
        this.pendingEntry = this.activeEntry;
        this.activeOptions = ModelLibraryManager.loadOptions(appContext);
    }

    public void setStatusListener(StatusListener l) {
        this.listener = l;
    }

    public void requestLoadModel(ModelEntry entry) {
        if (entry == null) return;
        this.pendingEntry = entry;
    }

    public void requestUpdateOptions(RenderOptions opts) {
        if (opts == null) return;
        this.activeOptions = opts;
        this.optionsDirty = true;
    }

    public void orbit(float dx, float dy) { engine.orbit(dx, dy); }
    public void pan(float dx, float dy) { engine.pan(dx, dy); }
    public void zoom(float delta) { engine.zoom(delta); }
    public void preset(int p) { engine.preset(p); }
    public void triggerMood(int m) { engine.triggerMood(m); }
    public void triggerGesture(int g) { engine.triggerGesture(g); }
    public void tapReact() { engine.tapReact(); }
    public void setGyro(float gx, float gy) { engine.setGyro(gx, gy); }
    public void setLook(float yaw, float pitch) { engine.setLook(yaw, pitch); }

    public void release() {
        engine.destroy();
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
        double dt = (lastNs == 0L) ? (1.0 / 60.0) : (frameStart - lastNs) * 1e-9;
        lastNs = frameStart;
        if (dt < 0.0) dt = 0.0;
        if (dt > 0.05) dt = 0.05;
        engine.stepAndRender(dt);

        /* Respect configured FPS cap in Preview too so 185Hz OLED screens stay cool & efficient */
        int cap = (activeOptions != null && activeOptions.fpsCap >= 24) ? activeOptions.fpsCap : 60;
        long budgetNs = 1_000_000_000L / cap;
        long sleepNs = budgetNs - (System.nanoTime() - frameStart);
        if (sleepNs > 1_500_000L) {
            try { Thread.sleep(sleepNs / 1_000_000L, (int) (sleepNs % 1_000_000L)); }
            catch (InterruptedException ignored) {}
        }
    }

    private void applyOptions() {
        RenderOptions o = activeOptions;
        optionsDirty = false;
        if (o == null) return;
        engine.setOptions(o.bgTheme, o.showFloor, o.showOutline, o.physicsOn, o.autoBlink, o.lookAt);
    }

    private void loadPendingOnGlThread() {
        ModelEntry target = pendingEntry;
        pendingEntry = null;
        if (target == null) return;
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
            /* Fallback cleanly to built-in demo so screen never goes black */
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
            engine.preset(activeOptions.camPreset);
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
