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
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import com.anydoll.desk3d.engine.DollGlRenderer;
import com.anydoll.desk3d.engine.NativeDollEngine;
import com.anydoll.desk3d.model.ModelLibraryManager;
import com.anydoll.desk3d.model.ModelLibraryManager.ModelEntry;
import com.anydoll.desk3d.model.ModelLibraryManager.RenderOptions;
import com.anydoll.desk3d.model.ModelLibraryManager.VmdEntry;
import com.anydoll.desk3d.wallpaper.DollWallpaperService;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * AnyDoll3D v2.0.0 Interactive 3D Character Studio.
 * - True 2K SSAA + 4K Shadows + CAS Crispness
 * - 3D Bone Hit-Zone Interactive Touch (摸头/戳脸/牵手/轻点身体/轻拨裙摆) + Stroke Physics Mode
 * - Live Pose & Expression Studio (full 3-axis joint & facial morph sliders + save/load presets)
 * - Full Action / MMD .vmd Dance & Robin Clip Browser
 * - Multi-platform Online Model Hub & WebView Sniffer
 * - 1:1 Camera + Pose + VMD Sync to Live Wallpaper
 */
public final class MainActivity extends Activity implements SensorEventListener {
    private static final int REQ_IMPORT_FILE = 4001;
    private static final int REQ_MODEL_HUB = 4002;

    /* Humanoid slot indices matching UniHumanBone in anydoll_types.h */
    private static final int[] POSE_SLOTS = {
        4, 3, 2, 1, 0,
        6, 7, 8,
        10, 11, 12,
        13, 14, 16, 17
    };
    private static final String[] POSE_SLOT_NAMES = {
        "头部", "颈部", "胸部", "腰部", "骨盆",
        "左大臂", "左小臂", "左手",
        "右大臂", "右小臂", "右手",
        "左大腿", "左小腿", "右大腿", "右小腿"
    };
    /* Expression slots matching UniExprSlot in anydoll_types.h */
    private static final int[] EXPR_SLOTS = { 0, 3, 6, 4, 5, 7, 8 };
    private static final String[] EXPR_NAMES = { "眨眼", "开心微笑", "温柔放松", "生气", "委屈", "惊讶", "张嘴 (A)" };

    private GLSurfaceView glView;
    private DollGlRenderer renderer;
    private SensorManager sensorManager;
    private Sensor gravitySensor;
    private final ExecutorService ioExec = Executors.newSingleThreadExecutor();
    private final Handler uiHandler = new Handler(Looper.getMainLooper());

    private TextView statusPill, touchFeedbackPill, modeChip, pauseChip;
    private LinearLayout bottomDock, poseDrawer;
    private boolean hudVisible = true;
    private boolean strokeMode = false; /* false=旋转镜头+点击互动, true=抚摸互动模式(滑动拨动发丝/裙摆) */
    private boolean animPaused = false;
    private RenderOptions options;

    /* Pose Studio live state */
    private int selectedBoneIdx = 0;
    private final Map<Integer, float[]> manualBones = new HashMap<>();
    private final Map<Integer, Float> manualExprs = new HashMap<>();
    private float manualHipsY = 0f;
    private boolean manualPoseLock = false;
    private SeekBar sbYaw, sbPitch, sbRoll, sbHipsY;
    private TextView tvBoneLabel, tvPoseLockBtn;
    private LinearLayout boneSliderPane, exprSliderPane;
    private boolean updatingSliders = false;

    /* Touch state */
    private float prevX, prevY, prevPinchDist, downX, downY;
    private long downTimeMs, lastTapMs;
    private boolean movedMuch;

    private final Runnable hideFeedbackRunnable = () -> {
        if (touchFeedbackPill != null) touchFeedbackPill.setVisibility(View.GONE);
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS);
        getWindow().setStatusBarColor(Color.TRANSPARENT);
        getWindow().setNavigationBarColor(Color.TRANSPARENT);

        options = ModelLibraryManager.loadOptions(this);
        loadManualStateFromJson(options.manualPoseJson);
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

        /* Top bar (clears user's top-left telemetry HUD at dp(86)) */
        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setPadding(dp(12), dp(86), dp(12), dp(6));

        statusPill = new TextView(this);
        statusPill.setText("AnyDoll3D v2.0 · 2K超清引擎已就绪");
        statusPill.setTextColor(0xFFEAF2FF);
        statusPill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        statusPill.setSingleLine(true);
        statusPill.setPadding(dp(11), dp(7), dp(11), dp(7));
        statusPill.setBackground(pillBg(0xAA0D1526, 0x4466C2FF, dp(16)));
        topBar.addView(statusPill, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        modeChip = makeChip("旋转+点触", 0xAA162A4D, 0xFF9AD6FF);
        modeChip.setOnClickListener(v -> {
            strokeMode = !strokeMode;
            modeChip.setText(strokeMode ? "抚摸互动中" : "旋转+点触");
            modeChip.setBackground(pillBg(strokeMode ? 0xCC7B2F8C : 0xAA162A4D, 0x66FFFFFF, dp(14)));
            showTouchFeedback(strokeMode ? "✨ 抚摸模式：滑动轻拨发丝/裙摆，点击不同部位触发反馈" : "🎥 镜头模式：单指旋转 · 双指缩放平移 · 点击角色互动");
        });
        addLeftMargin(topBar, modeChip, dp(6));

        TextView eyeBtn = makeChip("隐藏", 0xAA0D1526, 0xFF9AD6FF);
        eyeBtn.setOnClickListener(v -> {
            hudVisible = !hudVisible;
            bottomDock.setVisibility(hudVisible ? View.VISIBLE : View.GONE);
            if (!hudVisible) poseDrawer.setVisibility(View.GONE);
            statusPill.setVisibility(hudVisible ? View.VISIBLE : View.INVISIBLE);
            modeChip.setVisibility(hudVisible ? View.VISIBLE : View.INVISIBLE);
            eyeBtn.setText(hudVisible ? "隐藏" : "显示");
        });
        addLeftMargin(topBar, eyeBtn, dp(6));
        root.addView(topBar, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP));

        /* Floating 3D touch reaction feedback pill */
        touchFeedbackPill = new TextView(this);
        touchFeedbackPill.setTextColor(0xFFFFFFFF);
        touchFeedbackPill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        touchFeedbackPill.setPadding(dp(16), dp(8), dp(16), dp(8));
        touchFeedbackPill.setBackground(pillBg(0xCC3B1E6D, 0x88D1A3FF, dp(20)));
        touchFeedbackPill.setVisibility(View.GONE);
        FrameLayout.LayoutParams fbLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        fbLp.topMargin = dp(132);
        root.addView(touchFeedbackPill, fbLp);

        /* Bottom glassmorphic dock */
        bottomDock = new LinearLayout(this);
        bottomDock.setOrientation(LinearLayout.VERTICAL);
        bottomDock.setPadding(dp(10), dp(9), dp(10), dp(24));
        bottomDock.setBackground(pillBg(0xCC0B1120, 0x3366C2FF, dp(22)));

        /* Row 1: Camera Presets + Quick Actions + Sync Cam */
        HorizontalScrollView quickScroll = new HorizontalScrollView(this);
        quickScroll.setHorizontalScrollBarEnabled(false);
        LinearLayout quickRow = new LinearLayout(this);
        quickRow.setOrientation(LinearLayout.HORIZONTAL);

        TextView actionBtn = makeChip("💃 动作/舞蹈", 0xAA3A1F66, 0xFFF2DCFF);
        actionBtn.setOnClickListener(v -> showActionAndDanceDialog());
        addRightMargin(quickRow, actionBtn, dp(6));

        TextView faceBtn = makeChip("😊 表情", 0xAA29224D, 0xFFEAD9FF);
        faceBtn.setOnClickListener(v -> showFacePickerDialog());
        addRightMargin(quickRow, faceBtn, dp(6));

        pauseChip = makeChip("⏸ 暂停", 0x8816233D, 0xFFDCEBFF);
        pauseChip.setOnClickListener(v -> {
            animPaused = !animPaused;
            renderer.setPaused(animPaused);
            pauseChip.setText(animPaused ? "▶ 继续" : "⏸ 暂停");
        });
        addRightMargin(quickRow, pauseChip, dp(6));

        String[] presets = {"全身", "半身", "特写", "背面"};
        for (int i = 0; i < presets.length; i++) {
            final int pi = i;
            TextView c = makeChip(presets[i], 0x8816233D, 0xFFDCEBFF);
            c.setOnClickListener(v -> {
                options.camPreset = pi;
                options.hasCustomCam = false;
                ModelLibraryManager.saveOptions(this, options);
                renderer.preset(pi);
            });
            addRightMargin(quickRow, c, dp(6));
        }

        TextView saveCamBtn = makeChip("📌 同步视角到壁纸", 0xAA0E4F3D, 0xFFA8FFE1);
        saveCamBtn.setOnClickListener(v -> {
            syncCurrentCameraAndPoseToPrefs();
            showTouchFeedback("✓ 当前视角、姿态与2K画质已同步到动态壁纸");
        });
        addRightMargin(quickRow, saveCamBtn, dp(6));

        quickScroll.addView(quickRow);
        bottomDock.addView(quickScroll);

        /* Row 2: 5 Main Studio Buttons */
        LinearLayout actionRow = new LinearLayout(this);
        actionRow.setOrientation(LinearLayout.HORIZONTAL);
        actionRow.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams arLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        arLp.topMargin = dp(9);

        addDockButton(actionRow, "全网模型", 0xFF7B3FE4, 0xFFFFFFFF, this::openModelHub);
        addDockButton(actionRow, "本地库",   0xFF1F6FEB, 0xFFFFFFFF, this::showModelLibraryDialog);
        addDockButton(actionRow, "姿态工坊", 0xFF2D3F73, 0xFFFFFFFF, this::togglePoseDrawer);
        addDockButton(actionRow, "画质设置", 0xFF1C2942, 0xFFEAF2FF, this::showSettingsDialog);
        addDockButton(actionRow, "设壁纸",   0xFF0FA968, 0xFFFFFFFF, this::launchLiveWallpaperPicker);
        bottomDock.addView(actionRow, arLp);

        FrameLayout.LayoutParams dockLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM);
        dockLp.leftMargin = dp(10);
        dockLp.rightMargin = dp(10);
        dockLp.bottomMargin = dp(10);
        root.addView(bottomDock, dockLp);

        /* Live Pose & Expression Studio Overlay Drawer (initially GONE) */
        poseDrawer = buildPoseStudioDrawer();
        poseDrawer.setVisibility(View.GONE);
        FrameLayout.LayoutParams pdLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM);
        pdLp.leftMargin = dp(10);
        pdLp.rightMargin = dp(10);
        pdLp.bottomMargin = dp(10);
        root.addView(poseDrawer, pdLp);

        setContentView(root);
    }

    private LinearLayout buildPoseStudioDrawer() {
        LinearLayout drawer = new LinearLayout(this);
        drawer.setOrientation(LinearLayout.VERTICAL);
        drawer.setPadding(dp(12), dp(10), dp(12), dp(22));
        drawer.setBackground(pillBg(0xE60B1120, 0x557CB7FF, dp(20)));

        /* Header row */
        LinearLayout hdr = new LinearLayout(this);
        hdr.setOrientation(LinearLayout.HORIZONTAL);
        hdr.setGravity(Gravity.CENTER_VERTICAL);

        TextView title = new TextView(this);
        title.setText("姿态与表情工坊");
        title.setTextColor(0xFFFFFFFF);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        hdr.addView(title, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        final TextView tabBone = makeChip("骨骼关节", 0xFF1F6FEB, 0xFFFFFFFF);
        final TextView tabExpr = makeChip("面部表情", 0xFF1C2942, 0xFFC5D6F2);
        tabBone.setOnClickListener(v -> {
            boneSliderPane.setVisibility(View.VISIBLE);
            exprSliderPane.setVisibility(View.GONE);
            tabBone.setBackground(pillBg(0xFF1F6FEB, 0x44FFFFFF, dp(12)));
            tabExpr.setBackground(pillBg(0xFF1C2942, 0x3366C2FF, dp(12)));
        });
        tabExpr.setOnClickListener(v -> {
            boneSliderPane.setVisibility(View.GONE);
            exprSliderPane.setVisibility(View.VISIBLE);
            tabExpr.setBackground(pillBg(0xFF1F6FEB, 0x44FFFFFF, dp(12)));
            tabBone.setBackground(pillBg(0xFF1C2942, 0x3366C2FF, dp(12)));
        });
        addRightMargin(hdr, tabBone, dp(6));
        addRightMargin(hdr, tabExpr, dp(6));

        TextView closeBtn = makeChip("完成", 0xFF0FA968, 0xFFFFFFFF);
        closeBtn.setOnClickListener(v -> {
            syncCurrentCameraAndPoseToPrefs();
            poseDrawer.setVisibility(View.GONE);
            bottomDock.setVisibility(View.VISIBLE);
        });
        hdr.addView(closeBtn);
        drawer.addView(hdr);

        /* Bone Sliders Pane */
        boneSliderPane = new LinearLayout(this);
        boneSliderPane.setOrientation(LinearLayout.VERTICAL);

        HorizontalScrollView jointScroll = new HorizontalScrollView(this);
        jointScroll.setHorizontalScrollBarEnabled(false);
        LinearLayout jointRow = new LinearLayout(this);
        jointRow.setOrientation(LinearLayout.HORIZONTAL);
        jointRow.setPadding(0, dp(8), 0, dp(6));
        for (int i = 0; i < POSE_SLOTS.length; i++) {
            final int idx = i;
            TextView jc = makeChip(POSE_SLOT_NAMES[i], 0xFF192744, 0xFFEAF2FF);
            jc.setOnClickListener(v -> {
                selectedBoneIdx = idx;
                refreshBoneSlidersUI();
            });
            addRightMargin(jointRow, jc, dp(5));
        }
        jointScroll.addView(jointRow);
        boneSliderPane.addView(jointScroll);

        tvBoneLabel = new TextView(this);
        tvBoneLabel.setTextColor(0xFF9AD6FF);
        tvBoneLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        boneSliderPane.addView(tvBoneLabel);

        sbYaw = addSliderRow(boneSliderPane, "左右转向", 240, 120, val -> onBoneSliderChanged());
        sbPitch = addSliderRow(boneSliderPane, "前后俯仰", 240, 120, val -> onBoneSliderChanged());
        sbRoll = addSliderRow(boneSliderPane, "侧向倾斜", 240, 120, val -> onBoneSliderChanged());
        sbHipsY = addSliderRow(boneSliderPane, "身体高度", 160, 80, val -> {
            if (updatingSliders) return;
            manualHipsY = (val - 80) * 0.01f;
            renderer.setManualHipsY(manualHipsY);
        });
        drawer.addView(boneSliderPane);

        /* Expression Sliders Pane */
        exprSliderPane = new LinearLayout(this);
        exprSliderPane.setOrientation(LinearLayout.VERTICAL);
        exprSliderPane.setVisibility(View.GONE);
        ScrollView exprScroll = new ScrollView(this);
        LinearLayout exprInner = new LinearLayout(this);
        exprInner.setOrientation(LinearLayout.VERTICAL);
        for (int i = 0; i < EXPR_SLOTS.length; i++) {
            final int eslot = EXPR_SLOTS[i];
            float cur = manualExprs.containsKey(eslot) ? manualExprs.get(eslot) : 0f;
            addSliderRow(exprInner, EXPR_NAMES[i], 100, Math.round(cur * 100f), val -> {
                float w = val / 100f;
                manualExprs.put(eslot, w);
                renderer.setManualExpr(eslot, w);
            });
        }
        exprScroll.addView(exprInner);
        exprSliderPane.addView(exprScroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(165)));
        drawer.addView(exprSliderPane);

        /* Bottom studio buttons */
        LinearLayout ops = new LinearLayout(this);
        ops.setOrientation(LinearLayout.HORIZONTAL);
        ops.setPadding(0, dp(8), 0, 0);

        tvPoseLockBtn = makeChip(manualPoseLock ? "🔒 静态摆拍:开" : "🔓 静态摆拍:关", 0xFF28204B, 0xFFEAD9FF);
        tvPoseLockBtn.setOnClickListener(v -> {
            manualPoseLock = !manualPoseLock;
            renderer.setPoseLock(manualPoseLock);
            tvPoseLockBtn.setText(manualPoseLock ? "🔒 静态摆拍:开" : "🔓 静态摆拍:关");
        });
        addRightMargin(ops, tvPoseLockBtn, dp(6));

        TextView savePoseBtn = makeChip("💾 存预设", 0xFF1F6FEB, 0xFFFFFFFF);
        savePoseBtn.setOnClickListener(v -> showSavePoseDialog());
        addRightMargin(ops, savePoseBtn, dp(6));

        TextView loadPoseBtn = makeChip("📂 读预设", 0xFF1C2942, 0xFFEAF2FF);
        loadPoseBtn.setOnClickListener(v -> showLoadPoseDialog());
        addRightMargin(ops, loadPoseBtn, dp(6));

        TextView resetBtn = makeChip("↺ 重置", 0xFF5C2334, 0xFFFFD6E0);
        resetBtn.setOnClickListener(v -> {
            manualBones.clear();
            manualExprs.clear();
            manualHipsY = 0f;
            manualPoseLock = false;
            renderer.resetManual();
            tvPoseLockBtn.setText("🔓 静态摆拍:关");
            refreshBoneSlidersUI();
            syncCurrentCameraAndPoseToPrefs();
            showTouchFeedback("↺ 已重置全部手动骨骼与表情");
        });
        ops.addView(resetBtn);
        drawer.addView(ops);

        refreshBoneSlidersUI();
        return drawer;
    }

    private SeekBar addSliderRow(LinearLayout parent, String label, int max, int initVal, java.util.function.IntConsumer onChange) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, dp(2), 0, dp(2));

        TextView tv = new TextView(this);
        tv.setText(label);
        tv.setTextColor(0xFFDCEBFF);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        row.addView(tv, new LinearLayout.LayoutParams(dp(72), LinearLayout.LayoutParams.WRAP_CONTENT));

        SeekBar sb = new SeekBar(this);
        sb.setMax(max);
        sb.setProgress(initVal);
        sb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                if (fromUser) onChange.accept(progress);
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) {}
            @Override public void onStopTrackingTouch(SeekBar seekBar) {}
        });
        row.addView(sb, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        parent.addView(row);
        return sb;
    }

    private void refreshBoneSlidersUI() {
        updatingSliders = true;
        int slot = POSE_SLOTS[selectedBoneIdx];
        float[] deg = manualBones.get(slot);
        float y = deg != null ? deg[0] : 0f;
        float p = deg != null ? deg[1] : 0f;
        float r = deg != null ? deg[2] : 0f;
        tvBoneLabel.setText("当前微调关节: " + POSE_SLOT_NAMES[selectedBoneIdx] + " (拖动上方滑块实时生效)");
        sbYaw.setProgress(Math.max(0, Math.min(240, Math.round(y * 180f / (float) Math.PI) + 120)));
        sbPitch.setProgress(Math.max(0, Math.min(240, Math.round(p * 180f / (float) Math.PI) + 120)));
        sbRoll.setProgress(Math.max(0, Math.min(240, Math.round(r * 180f / (float) Math.PI) + 120)));
        sbHipsY.setProgress(Math.max(0, Math.min(160, Math.round(manualHipsY * 100f) + 80)));
        updatingSliders = false;
    }

    private void onBoneSliderChanged() {
        if (updatingSliders) return;
        int slot = POSE_SLOTS[selectedBoneIdx];
        float yaw = (sbYaw.getProgress() - 120) * (float) Math.PI / 180f;
        float pitch = (sbPitch.getProgress() - 120) * (float) Math.PI / 180f;
        float roll = (sbRoll.getProgress() - 120) * (float) Math.PI / 180f;
        manualBones.put(slot, new float[]{ yaw, pitch, roll });
        renderer.setManualBone(slot, yaw, pitch, roll);
    }

    private void togglePoseDrawer() {
        if (renderer.getMode() == NativeDollEngine.MODE_ROBIN_PACK) {
            new AlertDialog.Builder(this)
                    .setTitle("当前为 ZZZ 原生资产包 (Robin)")
                    .setMessage("知更鸟原生包采用预烘焙 60 套动作与微表情，您可以直接点上方「💃 动作/舞蹈」和「😊 表情」切换任意动作并同步到壁纸。\n\n自由骨骼微调（姿态工坊）与 .vmd 舞蹈导入适用于所有 .vrm / .glb / .pmx 通用角色（如 AliciaSolid、VRoid 及 BOOTH/模之屋下载模型）。")
                    .setPositiveButton("打开动作列表", (d, w) -> showActionAndDanceDialog())
                    .setNegativeButton("知道了", null)
                    .show();
            return;
        }
        boolean show = poseDrawer.getVisibility() != View.VISIBLE;
        poseDrawer.setVisibility(show ? View.VISIBLE : View.GONE);
        bottomDock.setVisibility(show ? View.GONE : View.VISIBLE);
        if (show) refreshBoneSlidersUI();
    }

    private String serializeManualStateToJson() {
        try {
            JSONObject root = new JSONObject();
            root.put("lock", manualPoseLock);
            root.put("hipsY", manualHipsY);
            JSONObject bones = new JSONObject();
            for (Map.Entry<Integer, float[]> en : manualBones.entrySet()) {
                JSONArray a = new JSONArray();
                a.put(en.getValue()[0]);
                a.put(en.getValue()[1]);
                a.put(en.getValue()[2]);
                bones.put(String.valueOf(en.getKey()), a);
            }
            root.put("bones", bones);
            JSONObject exprs = new JSONObject();
            for (Map.Entry<Integer, Float> en : manualExprs.entrySet()) {
                exprs.put(String.valueOf(en.getKey()), en.getValue());
            }
            root.put("exprs", exprs);
            return root.toString();
        } catch (Throwable t) {
            return "";
        }
    }

    private void loadManualStateFromJson(String json) {
        manualBones.clear();
        manualExprs.clear();
        manualHipsY = 0f;
        manualPoseLock = false;
        if (json == null || json.isEmpty()) return;
        try {
            JSONObject root = new JSONObject(json);
            manualPoseLock = root.optBoolean("lock", false);
            manualHipsY = (float) root.optDouble("hipsY", 0.0);
            JSONObject bones = root.optJSONObject("bones");
            if (bones != null) {
                java.util.Iterator<String> it = bones.keys();
                while (it.hasNext()) {
                    String k = it.next();
                    JSONArray a = bones.optJSONArray(k);
                    if (a != null && a.length() >= 3) {
                        manualBones.put(Integer.parseInt(k),
                                new float[]{ (float) a.optDouble(0), (float) a.optDouble(1), (float) a.optDouble(2) });
                    }
                }
            }
            JSONObject exprs = root.optJSONObject("exprs");
            if (exprs != null) {
                java.util.Iterator<String> it = exprs.keys();
                while (it.hasNext()) {
                    String k = it.next();
                    manualExprs.put(Integer.parseInt(k), (float) exprs.optDouble(k, 0.0));
                }
            }
        } catch (Throwable ignored) {}
    }

    private void syncCurrentCameraAndPoseToPrefs() {
        float[] cam = renderer.getCamera();
        options.hasCustomCam = true;
        options.camYaw = cam[0];
        options.camPitch = cam[1];
        options.camZoom = cam[2];
        options.camPanX = cam[3];
        options.camPanY = cam[4];
        options.manualPoseJson = serializeManualStateToJson();
        ModelLibraryManager.saveOptions(this, options);
    }

    private void showSavePoseDialog() {
        EditText et = new EditText(this);
        et.setHint("输入自定义姿态名称（如：单手叉腰）");
        new AlertDialog.Builder(this)
                .setTitle("保存当前自定义姿态")
                .setView(et)
                .setPositiveButton("保存", (d, w) -> {
                    String name = et.getText().toString().trim();
                    if (name.isEmpty()) name = "自定义姿态 " + (System.currentTimeMillis() % 1000);
                    String j = serializeManualStateToJson();
                    ModelLibraryManager.saveNamedPose(this, name, j);
                    syncCurrentCameraAndPoseToPrefs();
                    Toast.makeText(this, "已保存姿态: " + name, Toast.LENGTH_SHORT).show();
                })
                .setNegativeButton("取消", null)
                .show();
    }

    private void showLoadPoseDialog() {
        List<String[]> list = ModelLibraryManager.listSavedPoses(this);
        if (list.isEmpty()) {
            Toast.makeText(this, "暂无已保存姿态，请先微调并点击「存预设」", Toast.LENGTH_SHORT).show();
            return;
        }
        String[] names = new String[list.size()];
        for (int i = 0; i < list.size(); i++) names[i] = list.get(i)[0];
        new AlertDialog.Builder(this)
                .setTitle("加载自定义姿态预设")
                .setItems(names, (d, which) -> {
                    String json = list.get(which)[1];
                    loadManualStateFromJson(json);
                    renderer.resetManual();
                    renderer.setPoseLock(manualPoseLock);
                    renderer.setManualHipsY(manualHipsY);
                    for (Map.Entry<Integer, float[]> en : manualBones.entrySet()) {
                        renderer.setManualBone(en.getKey(), en.getValue()[0], en.getValue()[1], en.getValue()[2]);
                    }
                    for (Map.Entry<Integer, Float> en : manualExprs.entrySet()) {
                        renderer.setManualExpr(en.getKey(), en.getValue());
                    }
                    refreshBoneSlidersUI();
                    tvPoseLockBtn.setText(manualPoseLock ? "🔒 静态摆拍:开" : "🔓 静态摆拍:关");
                    syncCurrentCameraAndPoseToPrefs();
                    showTouchFeedback("✓ 已加载姿态: " + names[which]);
                })
                .setNegativeButton("取消", null)
                .show();
    }

    private void showActionAndDanceDialog() {
        int nClips = renderer.getClipCount();
        boolean isUniversal = (renderer.getMode() == NativeDollEngine.MODE_UNIVERSAL);
        List<VmdEntry> vmds = isUniversal ? ModelLibraryManager.listVmds(this) : java.util.Collections.emptyList();

        int extra = isUniversal ? (2 + vmds.size()) : 1;
        String[] labels = new String[nClips + extra];
        int k = 0;
        if (isUniversal) {
            labels[k++] = "📂 导入新 .vmd 舞蹈/动作文件...";
            labels[k++] = renderer.hasVmd() ? "⏹ 停止当前 VMD 舞蹈（切回常规动作）" : "🔁 动作循环保持: " + (options.actionLoop ? "开启" : "关闭") + " (点此切换)";
            for (VmdEntry ve : vmds) {
                labels[k++] = "🎵 [VMD舞蹈] " + ve.name;
            }
        } else {
            labels[k++] = "🔁 动作持续保持: " + (options.actionLoop ? "开启" : "关闭") + " (点此切换)";
        }
        for (int i = 0; i < nClips; i++) {
            labels[k++] = "✨ " + renderer.getClipName(i);
        }

        new AlertDialog.Builder(this)
                .setTitle(isUniversal ? "动作库 & MMD VMD 舞蹈" : "Robin 原生动作集合 (" + nClips + " 组)")
                .setItems(labels, (d, which) -> {
                    if (isUniversal) {
                        if (which == 0) {
                            launchImportPicker();
                            return;
                        }
                        if (which == 1) {
                            if (renderer.hasVmd()) {
                                options.activeVmdPath = "";
                                ModelLibraryManager.saveOptions(this, options);
                                renderer.requestLoadVmd("");
                                showTouchFeedback("⏹ 已停止 VMD 舞蹈");
                            } else {
                                options.actionLoop = !options.actionLoop;
                                ModelLibraryManager.saveOptions(this, options);
                                showActionAndDanceDialog();
                            }
                            return;
                        }
                        if (which < 2 + vmds.size()) {
                            VmdEntry v = vmds.get(which - 2);
                            options.activeVmdPath = v.path;
                            ModelLibraryManager.saveOptions(this, options);
                            renderer.requestLoadVmd(v.path);
                            showTouchFeedback("🎵 正在播放 VMD: " + v.name);
                            return;
                        }
                        int presetIdx = which - (2 + vmds.size());
                        options.activeVmdPath = "";
                        options.actionPreset = presetIdx;
                        ModelLibraryManager.saveOptions(this, options);
                        renderer.setActionPreset(presetIdx, options.actionLoop);
                        showTouchFeedback("💃 动作: " + renderer.getClipName(presetIdx));
                    } else {
                        if (which == 0) {
                            options.actionLoop = !options.actionLoop;
                            ModelLibraryManager.saveOptions(this, options);
                            showActionAndDanceDialog();
                            return;
                        }
                        int clipIdx = which - 1;
                        options.actionPreset = clipIdx;
                        ModelLibraryManager.saveOptions(this, options);
                        renderer.setActionPreset(clipIdx, options.actionLoop);
                        showTouchFeedback("💃 播放动作: " + renderer.getClipName(clipIdx));
                    }
                })
                .setNegativeButton("关闭", null)
                .show();
    }

    private void showFacePickerDialog() {
        int n = renderer.getFaceCount();
        String[] labels = new String[n + 1];
        labels[0] = "↺ 恢复默认表情";
        for (int i = 0; i < n; i++) labels[i + 1] = "😊 " + renderer.getFaceName(i);
        new AlertDialog.Builder(this)
                .setTitle("表情切换")
                .setItems(labels, (d, which) -> {
                    renderer.playFace(which == 0 ? -1 : (which - 1));
                    showTouchFeedback(labels[which]);
                })
                .setNegativeButton("关闭", null)
                .show();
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
        uiHandler.removeCallbacksAndMessages(null);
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
                if (strokeMode) {
                    /* Stroke & physical flutter mode */
                    renderer.swipeImpulse(dx, dy);
                    float nx = (e.getX() / Math.max(v.getWidth(), 1)) * 2f - 1f;
                    float ny = (e.getY() / Math.max(v.getHeight(), 1)) * 2f - 1f;
                    renderer.setLook(nx * 0.60f, -ny * 0.35f);
                } else {
                    renderer.orbit(dx, dy);
                }
                prevX = e.getX();
                prevY = e.getY();
            } else if (cnt >= 2) {
                float d = pinchDist(e);
                float mx = 0.5f * (e.getX(0) + e.getX(1));
                float my = 0.5f * (e.getY(0) + e.getY(1));
                if (prevPinchDist > 10f) renderer.zoom((d - prevPinchDist) / dp(28));
                renderer.pan(mx - prevX, my - prevY);
                prevPinchDist = d;
                prevX = mx;
                prevY = my;
            }
        } else if (act == MotionEvent.ACTION_UP) {
            if (strokeMode) renderer.setLook(0f, 0f);
            long dur = System.currentTimeMillis() - downTimeMs;
            if (!movedMuch && dur < 260L) {
                long now = System.currentTimeMillis();
                if (now - lastTapMs < 320L) {
                    renderer.preset(0);
                    options.hasCustomCam = false;
                    ModelLibraryManager.saveOptions(this, options);
                    showTouchFeedback("🎥 双击重置镜头");
                    lastTapMs = 0L;
                } else {
                    float nx = e.getX() / Math.max(v.getWidth(), 1);
                    float ny = e.getY() / Math.max(v.getHeight(), 1);
                    int zone = renderer.touchAt(nx, ny);
                    if (zone == NativeDollEngine.ZONE_NONE) {
                        renderer.tapReact();
                        showTouchFeedback("✨ 互动回应");
                    } else {
                        showTouchFeedback(zoneFeedbackText(zone));
                    }
                    lastTapMs = now;
                }
            }
        }
        return true;
    }

    private static String zoneFeedbackText(int zone) {
        switch (zone) {
            case NativeDollEngine.ZONE_HEAD:  return "✨ 摸头 · 开心眯眼 ♡";
            case NativeDollEngine.ZONE_FACE:  return "😳 戳脸 · 害羞歪头";
            case NativeDollEngine.ZONE_HAND:  return "🤝 牵手 · 挥手回应";
            case NativeDollEngine.ZONE_TORSO: return "😲 轻点身体 · 惊讶后仰";
            case NativeDollEngine.ZONE_LEGS:  return "🎀 轻拨裙摆 · 物理晃动";
            default: return "✨ 互动反馈";
        }
    }

    private void showTouchFeedback(String msg) {
        if (touchFeedbackPill == null) return;
        touchFeedbackPill.setText(msg);
        touchFeedbackPill.setVisibility(View.VISIBLE);
        uiHandler.removeCallbacks(hideFeedbackRunnable);
        uiHandler.postDelayed(hideFeedbackRunnable, 1800L);
    }

    private static float pinchDist(MotionEvent e) {
        float dx = e.getX(0) - e.getX(1);
        float dy = e.getY(0) - e.getY(1);
        return (float) Math.hypot(dx, dy);
    }

    private void openModelHub() {
        startActivityForResult(new Intent(this, ModelHubActivity.class), REQ_MODEL_HUB);
    }

    private void launchImportPicker() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        startActivityForResult(intent, REQ_IMPORT_FILE);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_MODEL_HUB && resultCode == RESULT_OK) {
            options = ModelLibraryManager.loadOptions(this);
            String type = data != null ? data.getStringExtra(ModelHubActivity.EXTRA_IMPORTED_TYPE) : "model";
            if ("vmd".equals(type)) {
                if (options.activeVmdPath != null && !options.activeVmdPath.isEmpty()) {
                    renderer.requestLoadVmd(options.activeVmdPath);
                    showTouchFeedback("🎵 VMD 舞蹈已导入并开始播放");
                }
            } else {
                renderer.requestLoadModel(ModelLibraryManager.getActiveModel(this));
            }
            return;
        }

        if (requestCode == REQ_IMPORT_FILE && resultCode == RESULT_OK && data != null) {
            final Uri uri = data.getData();
            if (uri == null) return;
            Toast.makeText(this, "正在解析导入文件，请稍候...", Toast.LENGTH_SHORT).show();
            ioExec.execute(() -> {
                ModelLibraryManager.ImportResult res = ModelLibraryManager.importFromUri(this, uri);
                runOnUiThread(() -> {
                    if (res.error != null || (res.entry == null && res.vmdEntry == null)) {
                        new AlertDialog.Builder(this)
                                .setTitle("导入提示")
                                .setMessage(res.error != null ? res.error : "未知导入错误")
                                .setPositiveButton("确定", null)
                                .show();
                    } else if (res.entry != null) {
                        Toast.makeText(this, "已导入模型: " + res.entry.name, Toast.LENGTH_SHORT).show();
                        renderer.requestLoadModel(res.entry);
                    } else if (res.vmdEntry != null) {
                        options.activeVmdPath = res.vmdEntry.path;
                        ModelLibraryManager.saveOptions(this, options);
                        renderer.requestLoadVmd(res.vmdEntry.path);
                        showTouchFeedback("🎵 已导入并播放舞蹈: " + res.vmdEntry.name);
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
                .setTitle("本地模型库 (点击切换)")
                .setItems(labels, (d, which) -> {
                    ModelEntry picked = models.get(which);
                    ModelLibraryManager.setActiveModel(this, picked.id);
                    options = ModelLibraryManager.loadOptions(this);
                    renderer.requestLoadModel(picked);
                })
                .setNeutralButton("管理删除", (d, w) -> showDeleteModelDialog(models))
                .setPositiveButton("导入本地文件", (d, w) -> launchImportPicker())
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
                "渲染画质: " + qualityName(options.qualityLevel) + " (点此切换)",
                "CAS 边缘锐化强度: " + Math.round(options.sharpen * 100) + "% (点此调节)",
                "背景主题: " + themeName(options.bgTheme),
                "二次元描边: " + (options.showOutline ? "开启" : "关闭"),
                "地面接触阴影: " + (options.showFloor ? "开启" : "关闭"),
                "头发/裙摆弹簧物理: " + (options.physicsOn ? "开启" : "关闭"),
                "自动眨眼与表情: " + (options.autoBlink ? "开启" : "关闭"),
                "视线追踪 & 陀螺仪体感: " + (options.gyroOn ? "开启" : "关闭"),
                "壁纸帧率上限: " + options.fpsCap + " FPS (30/60/120)",
                "桌面双击壁纸行为: " + doubleTapName(options.wpDoubleTapAction)
        };
        new AlertDialog.Builder(this)
                .setTitle("2K 渲染与桌面交互设置")
                .setItems(items, (d, which) -> {
                    switch (which) {
                        case 0: options.qualityLevel = (options.qualityLevel + 1) % 3; break;
                        case 1:
                            options.sharpen = (options.sharpen < 0.35f) ? 0.55f : (options.sharpen < 0.70f ? 0.85f : 0.20f);
                            break;
                        case 2: options.bgTheme = (options.bgTheme + 1) % 3; break;
                        case 3: options.showOutline = !options.showOutline; break;
                        case 4: options.showFloor = !options.showFloor; break;
                        case 5: options.physicsOn = !options.physicsOn; break;
                        case 6: options.autoBlink = !options.autoBlink; break;
                        case 7:
                            options.gyroOn = !options.gyroOn;
                            options.lookAt = options.gyroOn;
                            if (!options.gyroOn) renderer.setGyro(0f, 0f);
                            break;
                        case 8:
                            options.fpsCap = (options.fpsCap == 30) ? 60 : (options.fpsCap == 60 ? 120 : 30);
                            break;
                        case 9:
                            options.wpDoubleTapAction = (options.wpDoubleTapAction + 1) % 3;
                            break;
                    }
                    ModelLibraryManager.saveOptions(this, options);
                    renderer.requestUpdateOptions(options);
                    showSettingsDialog();
                })
                .setPositiveButton("完成", null)
                .show();
    }

    private static String qualityName(int q) {
        if (q == 0) return "标准 1080P (省电 · 1K阴影)";
        if (q == 1) return "超清 1.25x (2K阴影 · 4x MSAA)";
        return "原生 2K 极致 (1.5x超采 · 4K阴影 · 16x各向异性)";
    }

    private static String doubleTapName(int a) {
        if (a == 1) return "切换镜头视角 (全身/半身/特写)";
        if (a == 2) return "触发开心互动回应";
        return "切换下一组动作/姿态";
    }

    private static String themeName(int t) {
        if (t == 1) return "浅色摄影棚";
        if (t == 2) return "樱夜幻紫";
        return "深空赛博蓝";
    }

    private void launchLiveWallpaperPicker() {
        syncCurrentCameraAndPoseToPrefs();
        Toast.makeText(this, "已同步当前视角、动作与2K画质，正在打开壁纸应用界面...", Toast.LENGTH_SHORT).show();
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
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        tv.setGravity(Gravity.CENTER);
        tv.setPadding(dp(6), dp(10), dp(6), dp(10));
        tv.setBackground(pillBg(bg, 0x33FFFFFF, dp(13)));
        tv.setOnClickListener(v -> onClick.run());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        lp.leftMargin = dp(3);
        lp.rightMargin = dp(3);
        row.addView(tv, lp);
    }

    private TextView makeChip(String text, int bg, int fg) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(fg);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        tv.setPadding(dp(10), dp(6), dp(10), dp(6));
        tv.setBackground(pillBg(bg, 0x3366C2FF, dp(13)));
        return tv;
    }

    private void addRightMargin(LinearLayout row, View child, int m) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.rightMargin = m;
        row.addView(child, lp);
    }

    private void addLeftMargin(LinearLayout row, View child, int m) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.leftMargin = m;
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
