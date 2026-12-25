package com.anydoll.desk3d.ui;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.WallpaperManager;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.net.Uri;
import android.opengl.GLSurfaceView;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import com.anydoll.desk3d.engine.DollGlRenderer;
import com.anydoll.desk3d.model.ModelLibraryManager;
import com.anydoll.desk3d.model.ModelLibraryManager.ModelEntry;
import com.anydoll.desk3d.model.ModelLibraryManager.RenderOptions;
import com.anydoll.desk3d.wallpaper.DollWallpaperService;

import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Interactive 3D Character Studio Preview & Model Manager Activity.
 * - 1-finger drag: Orbit | 2-finger pinch: Zoom | 2-finger drag: Pan
 * - Single tap: Mood/Wave react | Double tap: Reset camera
 * - One-tap import for .vrm / .glb / .pmx / .pack / .zip
 */
public final class MainActivity extends Activity implements SensorEventListener {
    private static final int REQ_IMPORT_MODEL = 4001;

    private GLSurfaceView glView;
    private DollGlRenderer renderer;
    private SensorManager sensorManager;
    private Sensor gravitySensor;
    private final ExecutorService ioExec = Executors.newSingleThreadExecutor();

    private TextView statusPill;
    private LinearLayout bottomDock;
    private boolean hudVisible = true;
    private RenderOptions options;

    /* Touch state */
    private float prevX, prevY, prevPinchDist, downX, downY;
    private long downTimeMs, lastTapMs;
    private boolean movedMuch;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS);
        getWindow().setStatusBarColor(Color.TRANSPARENT);
        getWindow().setNavigationBarColor(Color.TRANSPARENT);

        options = ModelLibraryManager.loadOptions(this);
        sensorManager = (SensorManager) getSystemService(Context.SENSOR_SERVICE);
        if (sensorManager != null) gravitySensor = sensorManager.getDefaultSensor(Sensor.TYPE_GRAVITY);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xFF0A0F1D);

        glView = new GLSurfaceView(this);
        glView.setEGLContextClientVersion(3);
        glView.setEGLConfigChooser(8, 8, 8, 8, 24, 0);
        glView.setPreserveEGLContextOnPause(true);
        renderer = new DollGlRenderer(this);
        renderer.setStatusListener((summary, err) -> {
            if (statusPill != null && summary != null && !summary.isEmpty()) {
                statusPill.setText(summary);
            }
            if (err != null && !err.isEmpty()) {
                Toast.makeText(this, err, Toast.LENGTH_LONG).show();
            }
        });
        glView.setRenderer(renderer);
        glView.setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);
        glView.setOnTouchListener(this::handleGlTouch);
        root.addView(glView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        /* Top translucent info pill + hide-HUD toggle (clears top-left system/telemetry HUD pills) */
        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        int topPad = dp(86);
        topBar.setPadding(dp(14), topPad, dp(14), dp(8));

        statusPill = new TextView(this);
        statusPill.setText("AnyDoll3D · 点下方「在线下载」或「导入模型」加载高精度3D角色");
        statusPill.setTextColor(0xFFEAF2FF);
        statusPill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        statusPill.setSingleLine(true);
        statusPill.setPadding(dp(12), dp(7), dp(12), dp(7));
        statusPill.setBackground(pillBg(0xAA0D1526, 0x4466C2FF, dp(18)));
        LinearLayout.LayoutParams spLp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        topBar.addView(statusPill, spLp);

        TextView eyeBtn = makeChip("隐藏界面", 0xAA0D1526, 0xFF9AD6FF);
        eyeBtn.setOnClickListener(v -> {
            hudVisible = !hudVisible;
            bottomDock.setVisibility(hudVisible ? View.VISIBLE : View.GONE);
            statusPill.setVisibility(hudVisible ? View.VISIBLE : View.INVISIBLE);
            eyeBtn.setText(hudVisible ? "隐藏界面" : "显示界面");
        });
        LinearLayout.LayoutParams ebLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        ebLp.leftMargin = dp(8);
        topBar.addView(eyeBtn, ebLp);

        root.addView(topBar, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP));

        /* Bottom glassmorphic control dock */
        bottomDock = new LinearLayout(this);
        bottomDock.setOrientation(LinearLayout.VERTICAL);
        bottomDock.setPadding(dp(12), dp(10), dp(12), dp(28));
        bottomDock.setBackground(pillBg(0xCC0B1120, 0x3366C2FF, dp(22)));

        /* Row 1: Camera Presets + Quick Moods */
        HorizontalScrollView quickScroll = new HorizontalScrollView(this);
        quickScroll.setHorizontalScrollBarEnabled(false);
        LinearLayout quickRow = new LinearLayout(this);
        quickRow.setOrientation(LinearLayout.HORIZONTAL);
        String[] presets = {"全身", "半身", "特写", "背面"};
        for (int i = 0; i < presets.length; i++) {
            final int pi = i;
            TextView c = makeChip(presets[i], 0x8816233D, 0xFFDCEBFF);
            c.setOnClickListener(v -> {
                options.camPreset = pi;
                ModelLibraryManager.saveOptions(this, options);
                renderer.preset(pi);
            });
            addWithMargin(quickRow, c, dp(6));
        }
        String[] moods = {"挥手", "微笑", "惊讶", "思考", "元气"};
        int[] moodIdx = {2, 1, 6, 5, 4};
        for (int i = 0; i < moods.length; i++) {
            final int mi = moodIdx[i];
            TextView c = makeChip(moods[i], 0x88241C3B, 0xFFEAD9FF);
            c.setOnClickListener(v -> renderer.triggerMood(mi));
            addWithMargin(quickRow, c, dp(6));
        }
        quickScroll.addView(quickRow);
        bottomDock.addView(quickScroll);

        /* Row 2: Main Actions */
        LinearLayout actionRow = new LinearLayout(this);
        actionRow.setOrientation(LinearLayout.HORIZONTAL);
        actionRow.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams arLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        arLp.topMargin = dp(10);

        addDockButton(actionRow, "导入模型", 0xFF1F6FEB, 0xFFFFFFFF, this::launchImportPicker);
        addDockButton(actionRow, "在线下载", 0xFF7B3FE4, 0xFFFFFFFF, this::showOnlineModelsDialog);
        addDockButton(actionRow, "模型库",   0xFF1C2942, 0xFFEAF2FF, this::showModelLibraryDialog);
        addDockButton(actionRow, "设置",     0xFF1C2942, 0xFFEAF2FF, this::showSettingsDialog);
        addDockButton(actionRow, "设壁纸",   0xFF0FA968, 0xFFFFFFFF, this::launchLiveWallpaperPicker);
        bottomDock.addView(actionRow, arLp);

        FrameLayout.LayoutParams dockLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM);
        dockLp.leftMargin = dp(10);
        dockLp.rightMargin = dp(10);
        dockLp.bottomMargin = dp(10);
        root.addView(bottomDock, dockLp);

        setContentView(root);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (glView != null) glView.onResume();
        if (options.gyroOn && sensorManager != null && gravitySensor != null) {
            sensorManager.registerListener(this, gravitySensor, SensorManager.SENSOR_DELAY_GAME);
        }
    }

    @Override
    protected void onPause() {
        if (sensorManager != null) sensorManager.unregisterListener(this);
        if (glView != null) glView.onPause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        ioExec.shutdownNow();
        if (renderer != null) renderer.release();
        super.onDestroy();
    }

    @Override
    public void onSensorChanged(SensorEvent event) {
        if (renderer != null && options.gyroOn && event.sensor.getType() == Sensor.TYPE_GRAVITY) {
            float gx = Math.max(-1f, Math.min(1f, -event.values[0] / 6.5f));
            float gy = Math.max(-1f, Math.min(1f, (event.values[1] - 6.0f) / 6.5f));
            renderer.setGyro(gx, gy);
        }
    }

    @Override
    public void onAccuracyChanged(Sensor sensor, int accuracy) {}

    private boolean handleGlTouch(View v, MotionEvent e) {
        int act = e.getActionMasked();
        int cnt = e.getPointerCount();
        if (act == MotionEvent.ACTION_DOWN) {
            downX = prevX = e.getX();
            downY = prevY = e.getY();
            downTimeMs = System.currentTimeMillis();
            movedMuch = false;
        } else if (act == MotionEvent.ACTION_POINTER_DOWN && cnt >= 2) {
            prevPinchDist = pinchDist(e);
            prevX = 0.5f * (e.getX(0) + e.getX(1));
            prevY = 0.5f * (e.getY(0) + e.getY(1));
            movedMuch = true;
        } else if (act == MotionEvent.ACTION_MOVE) {
            if (cnt == 1) {
                float dx = e.getX() - prevX;
                float dy = e.getY() - prevY;
                if (Math.hypot(e.getX() - downX, e.getY() - downY) > dp(10)) movedMuch = true;
                renderer.orbit(dx, dy);
                prevX = e.getX();
                prevY = e.getY();
            } else if (cnt >= 2) {
                float d = pinchDist(e);
                float mx = 0.5f * (e.getX(0) + e.getX(1));
                float my = 0.5f * (e.getY(0) + e.getY(1));
                if (prevPinchDist > 10f) {
                    renderer.zoom((d - prevPinchDist) / dp(28));
                }
                renderer.pan(mx - prevX, my - prevY);
                prevPinchDist = d;
                prevX = mx;
                prevY = my;
            }
        } else if (act == MotionEvent.ACTION_UP) {
            long dur = System.currentTimeMillis() - downTimeMs;
            if (!movedMuch && dur < 260L) {
                long now = System.currentTimeMillis();
                if (now - lastTapMs < 320L) {
                    renderer.preset(0);
                    lastTapMs = 0L;
                } else {
                    renderer.tapReact();
                    lastTapMs = now;
                }
            }
        }
        return true;
    }

    private static float pinchDist(MotionEvent e) {
        float dx = e.getX(0) - e.getX(1);
        float dy = e.getY(0) - e.getY(1);
        return (float) Math.hypot(dx, dy);
    }

    private void launchImportPicker() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        startActivityForResult(intent, REQ_IMPORT_MODEL);
    }

    private void showOnlineModelsDialog() {
        String[] choices = {
                "1. 知更鸟 Robin (绝区零 ZZZ 原生高精度 · 60动作 · ~72MB)",
                "2. 爱丽丝 AliciaSolid (官方 VRM 0.x 二次元少女 · 7.6MB)",
                "3. VRoid 少女示例 (官方 VRM 1.0 · 79条物理链 · 11MB)"
        };
        new AlertDialog.Builder(this)
                .setTitle("一键在线下载高精度 3D 角色")
                .setItems(choices, (d, which) -> {
                    final ModelLibraryManager.ProgressCallback progress = msg ->
                            runOnUiThread(() -> {
                                if (statusPill != null) statusPill.setText(msg);
                            });
                    Toast.makeText(this, "开始后台下载，进度显示在顶部状态条...", Toast.LENGTH_SHORT).show();
                    ioExec.execute(() -> {
                        ModelLibraryManager.ImportResult res;
                        if (which == 0) {
                            res = ModelLibraryManager.downloadOnlineRobinPack(
                                    this,
                                    "https://raw.githubusercontent.com/showtime2874821216-dev/12-11-2026-Robin-in-C/main/web/assets/",
                                    progress);
                        } else if (which == 1) {
                            res = ModelLibraryManager.downloadOnlineVrm(
                                    this,
                                    "爱丽丝 AliciaSolid (VRM 0.x)",
                                    "https://raw.githubusercontent.com/vrm-c/UniVRM/master/Tests/Models/Alicia_vrm-0.51/AliciaSolid_vrm-0.51.vrm",
                                    progress);
                        } else {
                            res = ModelLibraryManager.downloadOnlineVrm(
                                    this,
                                    "VRoid 少女示例 (VRM 1.0)",
                                    "https://raw.githubusercontent.com/pixiv/three-vrm/dev/packages/three-vrm/examples/models/VRM1_Constraint_Twist_Sample.vrm",
                                    progress);
                        }
                        runOnUiThread(() -> {
                            if (res.error != null || res.entry == null) {
                                new AlertDialog.Builder(this)
                                        .setTitle("下载提示")
                                        .setMessage(res.error != null ? res.error : "下载失败")
                                        .setPositiveButton("确定", null)
                                        .show();
                            } else {
                                Toast.makeText(this, "下载完成，正在切换至: " + res.entry.name, Toast.LENGTH_SHORT).show();
                                renderer.requestLoadModel(res.entry);
                            }
                        });
                    });
                })
                .setNegativeButton("取消", null)
                .show();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_IMPORT_MODEL && resultCode == RESULT_OK && data != null) {
            final Uri uri = data.getData();
            if (uri == null) return;
            Toast.makeText(this, "正在解析并导入 3D 模型，请稍候...", Toast.LENGTH_SHORT).show();
            ioExec.execute(() -> {
                ModelLibraryManager.ImportResult res = ModelLibraryManager.importFromUri(this, uri);
                runOnUiThread(() -> {
                    if (res.error != null || res.entry == null) {
                        new AlertDialog.Builder(this)
                                .setTitle("导入提示")
                                .setMessage(res.error != null ? res.error : "未知导入错误")
                                .setPositiveButton("确定", null)
                                .show();
                    } else {
                        Toast.makeText(this, "已导入: " + res.entry.name, Toast.LENGTH_SHORT).show();
                        renderer.requestLoadModel(res.entry);
                    }
                });
            });
        }
    }

    private void showModelLibraryDialog() {
        final List<ModelEntry> models = ModelLibraryManager.listModels(this);
        final ModelEntry active = ModelLibraryManager.getActiveModel(this);
        String[] labels = new String[models.size()];
        for (int i = 0; i < models.size(); i++) {
            ModelEntry e = models.get(i);
            String mark = e.id.equals(active.id) ? "★ " : "   ";
            labels[i] = mark + e.name + "  [" + e.type + "]";
        }
        new AlertDialog.Builder(this)
                .setTitle("模型库 (点击切换)")
                .setItems(labels, (d, which) -> {
                    ModelEntry picked = models.get(which);
                    ModelLibraryManager.setActiveModel(this, picked.id);
                    renderer.requestLoadModel(picked);
                })
                .setNeutralButton("管理删除", (d, w) -> showDeleteModelDialog(models))
                .setPositiveButton("导入新模型", (d, w) -> launchImportPicker())
                .setNegativeButton("关闭", null)
                .show();
    }

    private void showDeleteModelDialog(List<ModelEntry> models) {
        if (models.size() <= 1) {
            Toast.makeText(this, "当前只有内置测试角色，暂无可删除项", Toast.LENGTH_SHORT).show();
            return;
        }
        String[] names = new String[models.size() - 1];
        for (int i = 1; i < models.size(); i++) names[i - 1] = models.get(i).name;
        new AlertDialog.Builder(this)
                .setTitle("选择要移除的模型")
                .setItems(names, (d, which) -> {
                    ModelEntry target = models.get(which + 1);
                    ModelLibraryManager.deleteModel(this, target.id);
                    renderer.requestLoadModel(ModelLibraryManager.getActiveModel(this));
                    Toast.makeText(this, "已删除: " + target.name, Toast.LENGTH_SHORT).show();
                })
                .setNegativeButton("取消", null)
                .show();
    }

    private void showSettingsDialog() {
        String[] items = {
                "背景主题: " + themeName(options.bgTheme) + " (点此循环切换)",
                "二次元描边: " + (options.showOutline ? "开启" : "关闭"),
                "地面接触阴影: " + (options.showFloor ? "开启" : "关闭"),
                "头发/裙摆弹簧物理: " + (options.physicsOn ? "开启" : "关闭"),
                "自动眨眼与表情: " + (options.autoBlink ? "开启" : "关闭"),
                "视线追踪 & 陀螺仪体感: " + (options.gyroOn ? "开启" : "关闭"),
                "壁纸帧率上限: " + options.fpsCap + " FPS (30/60/120)"
        };
        new AlertDialog.Builder(this)
                .setTitle("渲染与壁纸设置")
                .setItems(items, (d, which) -> {
                    switch (which) {
                    case 0: options.bgTheme = (options.bgTheme + 1) % 3; break;
                    case 1: options.showOutline = !options.showOutline; break;
                    case 2: options.showFloor = !options.showFloor; break;
                    case 3: options.physicsOn = !options.physicsOn; break;
                    case 4: options.autoBlink = !options.autoBlink; break;
                    case 5:
                        options.gyroOn = !options.gyroOn;
                        options.lookAt = options.gyroOn;
                        if (!options.gyroOn) renderer.setGyro(0f, 0f);
                        break;
                    case 6:
                        options.fpsCap = (options.fpsCap == 30) ? 60 : (options.fpsCap == 60 ? 120 : 30);
                        break;
                    }
                    ModelLibraryManager.saveOptions(this, options);
                    renderer.requestUpdateOptions(options);
                    showSettingsDialog();
                })
                .setPositiveButton("完成", null)
                .show();
    }

    private static String themeName(int t) {
        if (t == 1) return "浅色摄影棚";
        if (t == 2) return "樱夜幻紫";
        return "深空赛博蓝";
    }

    private void launchLiveWallpaperPicker() {
        try {
            Intent intent = new Intent(WallpaperManager.ACTION_CHANGE_LIVE_WALLPAPER);
            intent.putExtra(WallpaperManager.EXTRA_LIVE_WALLPAPER_COMPONENT,
                    new ComponentName(this, DollWallpaperService.class));
            startActivity(intent);
        } catch (Throwable t) {
            try {
                startActivity(new Intent(WallpaperManager.ACTION_LIVE_WALLPAPER_CHOOSER));
            } catch (Throwable ignored) {
                Toast.makeText(this, "请在系统设置 -> 壁纸 -> 动态壁纸中选择 AnyDoll3D", Toast.LENGTH_LONG).show();
            }
        }
    }

    private void addDockButton(LinearLayout row, String title, int bg, int fg, Runnable onClick) {
        TextView tv = new TextView(this);
        tv.setText(title);
        tv.setTextColor(fg);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        tv.setGravity(Gravity.CENTER);
        tv.setPadding(dp(8), dp(11), dp(8), dp(11));
        tv.setBackground(pillBg(bg, 0x33FFFFFF, dp(14)));
        tv.setOnClickListener(v -> onClick.run());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        lp.leftMargin = dp(4);
        lp.rightMargin = dp(4);
        row.addView(tv, lp);
    }

    private TextView makeChip(String text, int bg, int fg) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(fg);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        tv.setPadding(dp(11), dp(6), dp(11), dp(6));
        tv.setBackground(pillBg(bg, 0x3366C2FF, dp(14)));
        return tv;
    }

    private void addWithMargin(LinearLayout row, View child, int rMargin) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.rightMargin = rMargin;
        row.addView(child, lp);
    }

    private GradientDrawable pillBg(int fill, int stroke, int radiusPx) {
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(fill);
        gd.setCornerRadius(radiusPx);
        gd.setStroke(dp(1), stroke);
        return gd;
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}
