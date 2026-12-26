package com.anydoll.desk3d.ui;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.WallpaperManager;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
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
import com.anydoll.desk3d.wallpaper.RootWallpaperApplier;

import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * AnyDoll3D v3.0.0 — Re-architected Pro 3D Character Studio.
 * - 3 Clean Interaction Modes:
 *   1) 视角 (Free 6-DOF orbit/pan + unlimited close-up zoom down to 5cm, zero empty-bg accidental taps)
 *   2) 摆拍 (Direct on-model 13-handle 3D dragging + 2-Bone CCD IK on BOTH Robin .pack & VRM/GLB/PMX)
 *   3) 互动 (Real-time finger-grab hair/skirt/cloth spring physics + accurate 3D bone hit-zone touch)
 * - Unified Glassmorphic Slide-Up Studio Drawer (Local Library, 16+ Clean Actions & VMD Dances,
 *   Live 3D Material Layer Toggles, 2K Crispness/Settings, and 1:1 Wallpaper Sync).
 */
public final class MainActivity extends Activity implements SensorEventListener {
    private static final int REQ_IMPORT_FILE = 4001;
    private static final int REQ_MODEL_HUB = 4002;
    private static final int REQ_IMPORT_FOLDER = 4003;

    private static final int MODE_CAMERA = 0;
    private static final int MODE_POSE = 1;
    private static final int MODE_INTERACT = 2;

    private static final int SHEET_NONE = 0;
    private static final int SHEET_LOCAL = 1;
    private static final int SHEET_ACTION = 2;
    private static final int SHEET_PARTS = 3;
    private static final int SHEET_SETTINGS = 4;

    private GLSurfaceView glView;
    private DollGlRenderer renderer;
    private PoseGizmoOverlay gizmoOverlay;
    private SensorManager sensorManager;
    private Sensor gravitySensor;
    private final ExecutorService ioExec = Executors.newSingleThreadExecutor();
    private final Handler uiHandler = new Handler(Looper.getMainLooper());

    private TextView statusPill, feedbackPill, poseHintLabel;
    private TextView modeCamBtn, modePoseBtn, modeInteractBtn, hideHudBtn, posePauseBtn;
    private LinearLayout topBar, modeRow, poseMicroBar, studioSheet, sheetBody, bottomBar;
    private TextView sheetTitle;

    private int interactMode = MODE_CAMERA;
    private int activeSheet = SHEET_NONE;
    private boolean hudVisible = true;
    private boolean animPaused = false;
    private RenderOptions options;

    /* Touch & Direct Pose Handle Drag State */
    private float prevX, prevY, prevPinchDist, downX, downY;
    private long downTimeMs, lastTapMs;
    private boolean movedMuch;
    private int draggingHandle = -1;
    private int lastSelectedHandle = 0;
    private int stockingDragLeg = 0;

    private final Runnable hideFeedbackTask = () -> {
        if (feedbackPill != null) feedbackPill.setVisibility(View.GONE);
    };

    private final Runnable gizmoRefreshTask = new Runnable() {
        @Override
        public void run() {
            if (interactMode == MODE_POSE && hudVisible && renderer != null && gizmoOverlay != null) {
                gizmoOverlay.updateHandles(renderer.getPoseHandles());
                uiHandler.postDelayed(this, 33L);
            }
        }
    };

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

        /* 1. Fullscreen OpenGL ES 3.0 Viewport */
        glView = new GLSurfaceView(this);
        glView.setEGLContextClientVersion(3);
        glView.setEGLConfigChooser(8, 8, 8, 8, 24, 0);
        glView.setPreserveEGLContextOnPause(true);
        renderer = new DollGlRenderer(this);
        renderer.setStatusListener((summary, err) -> {
            if (statusPill != null && summary != null && !summary.isEmpty()) statusPill.setText(summary);
            if (err != null && !err.isEmpty()) Toast.makeText(this, err, Toast.LENGTH_LONG).show();
            if (activeSheet == SHEET_ACTION || activeSheet == SHEET_PARTS) refreshSheetContent();
        });
        glView.setRenderer(renderer);
        glView.setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);
        glView.setOnTouchListener(this::handleViewportTouch);
        root.addView(glView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        /* 2. Live 3D Skeleton Handle & Touch Ripple Overlay (pass-through to glView) */
        gizmoOverlay = new PoseGizmoOverlay(this);
        root.addView(gizmoOverlay, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        /* 3. Slim Unobstructed Top Status Row (zero overlap with character halo or top telemetry HUD) */
        topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setPadding(dp(12), dp(76), dp(12), dp(4));

        statusPill = new TextView(this);
        statusPill.setText("AnyDoll3D v3.1 · 2K锐清引擎");
        statusPill.setTextColor(0xFFEAF2FF);
        statusPill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        statusPill.setSingleLine(true);
        statusPill.setPadding(dp(11), dp(6), dp(11), dp(6));
        statusPill.setBackground(pillBg(0x990D1526, 0x3366C2FF, dp(15)));
        topBar.addView(statusPill, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        hideHudBtn = makeChip("隐藏", 0x990D1526, 0xFF9AD6FF);
        hideHudBtn.setOnClickListener(v -> toggleHudVisibility());
        addLeftMargin(topBar, hideHudBtn, dp(6));
        root.addView(topBar, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP));

        /* 4. Floating Feedback Pill positioned near bottom (NEVER covers character's face/eyes!) */
        feedbackPill = new TextView(this);
        feedbackPill.setTextColor(0xFFFFFFFF);
        feedbackPill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        feedbackPill.setPadding(dp(14), dp(7), dp(14), dp(7));
        feedbackPill.setBackground(pillBg(0xD9231747, 0x88C084FC, dp(18)));
        feedbackPill.setVisibility(View.GONE);
        FrameLayout.LayoutParams fbLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        fbLp.bottomMargin = dp(132);
        root.addView(feedbackPill, fbLp);

        /* 5. Bottom Ergonomic Stack: Pose Micro-Bar + Slide-Up Sheet + Mode Switcher + 5-Tab Bar */
        LinearLayout bottomStack = new LinearLayout(this);
        bottomStack.setOrientation(LinearLayout.VERTICAL);
        bottomStack.setPadding(dp(10), 0, dp(10), dp(14));

        /* Direct Pose Micro-Bar (visible only in MODE_POSE) */
        poseMicroBar = buildPoseMicroBar();
        poseMicroBar.setVisibility(View.GONE);
        LinearLayout.LayoutParams pmLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        pmLp.bottomMargin = dp(8);
        bottomStack.addView(poseMicroBar, pmLp);

        /* Unified Slide-Up Glassmorphic Studio Sheet */
        studioSheet = buildStudioSheet();
        studioSheet.setVisibility(View.GONE);
        LinearLayout.LayoutParams ssLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        ssLp.bottomMargin = dp(8);
        bottomStack.addView(studioSheet, ssLp);

        /* Compact Mode Segmented Switcher right above bottom dock (one-thumb reach, never blocks character) */
        modeRow = new LinearLayout(this);
        modeRow.setOrientation(LinearLayout.HORIZONTAL);
        modeRow.setGravity(Gravity.CENTER);
        modeRow.setPadding(dp(4), dp(3), dp(4), dp(3));
        modeRow.setBackground(pillBg(0xCC0B1222, 0x4466C2FF, dp(17)));
        LinearLayout.LayoutParams mrLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        mrLp.gravity = Gravity.CENTER_HORIZONTAL;
        mrLp.bottomMargin = dp(7);

        modeCamBtn = makeSegBtn("🎥 自由视角", true);
        modePoseBtn = makeSegBtn("✋ 直接摆拍", false);
        modeInteractBtn = makeSegBtn("✨ 物理互动", false);
        modeCamBtn.setOnClickListener(v -> setInteractMode(MODE_CAMERA));
        modePoseBtn.setOnClickListener(v -> setInteractMode(MODE_POSE));
        modeInteractBtn.setOnClickListener(v -> setInteractMode(MODE_INTERACT));
        modeRow.addView(modeCamBtn);
        modeRow.addView(modePoseBtn);
        modeRow.addView(modeInteractBtn);
        bottomStack.addView(modeRow, mrLp);

        /* Minimal 5-Tab Navigation Bar */
        bottomBar = new LinearLayout(this);
        bottomBar.setOrientation(LinearLayout.HORIZONTAL);
        bottomBar.setGravity(Gravity.CENTER);
        bottomBar.setPadding(dp(8), dp(9), dp(8), dp(14));
        bottomBar.setBackground(pillBg(0xDD0B1120, 0x4466C2FF, dp(22)));

        addNavBtn(bottomBar, "全网库", 0xFF7B3FE4, this::openModelHub);
        addNavBtn(bottomBar, "本地库", 0xFF1F6FEB, () -> toggleSheet(SHEET_LOCAL));
        addNavBtn(bottomBar, "动作",   0xFF28375E, () -> toggleSheet(SHEET_ACTION));
        addNavBtn(bottomBar, "图层",   0xFF28375E, () -> toggleSheet(SHEET_PARTS));
        addNavBtn(bottomBar, "设置",   0xFF0FA968, () -> toggleSheet(SHEET_SETTINGS));
        bottomStack.addView(bottomBar);

        root.addView(bottomStack, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM));

        setContentView(root);
    }

    private LinearLayout buildPoseMicroBar() {
        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.VERTICAL);
        bar.setPadding(dp(10), dp(8), dp(10), dp(8));
        bar.setBackground(pillBg(0xD80D1528, 0x66FF9F1C, dp(16)));

        poseHintLabel = new TextView(this);
        poseHintLabel.setText("✋ 直接按住人物身上任意圆点拖动（金圈=手脚IK跟随，双指可随时缩放视角）");
        poseHintLabel.setTextColor(0xFFFFE082);
        poseHintLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        bar.addView(poseHintLabel);

        HorizontalScrollView hs = new HorizontalScrollView(this);
        hs.setHorizontalScrollBarEnabled(false);
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(0, dp(6), 0, 0);

        posePauseBtn = makeChip("⏸ 冻结动画摆拍", 0xFF2B204A, 0xFFEAD9FF);
        posePauseBtn.setOnClickListener(v -> {
            animPaused = !animPaused;
            renderer.setPaused(animPaused);
            posePauseBtn.setText(animPaused ? "▶ 恢复动态" : "⏸ 冻结动画摆拍");
        });
        addRightMargin(row, posePauseBtn, dp(6));

        TextView twistL = makeChip("↺ 关节左扭", 0xFF1C2942, 0xFFEAF2FF);
        twistL.setOnClickListener(v -> {
            renderer.twistHandle(lastSelectedHandle, -0.22f);
            showFeedback("↺ 已微调 " + PoseGizmoOverlay.HANDLE_NAMES[lastSelectedHandle]);
        });
        addRightMargin(row, twistL, dp(6));

        TextView twistR = makeChip("↻ 关节右扭", 0xFF1C2942, 0xFFEAF2FF);
        twistR.setOnClickListener(v -> {
            renderer.twistHandle(lastSelectedHandle, 0.22f);
            showFeedback("↻ 已微调 " + PoseGizmoOverlay.HANDLE_NAMES[lastSelectedHandle]);
        });
        addRightMargin(row, twistR, dp(6));

        TextView resetPose = makeChip("↺ 还原姿势", 0xFF6B213A, 0xFFFFD6E0);
        resetPose.setOnClickListener(v -> {
            renderer.clearDirectPose();
            showFeedback("↺ 已还原角色自然姿态");
        });
        addRightMargin(row, resetPose, dp(6));

        hs.addView(row);
        bar.addView(hs);
        return bar;
    }

    private LinearLayout buildStudioSheet() {
        LinearLayout sheet = new LinearLayout(this);
        sheet.setOrientation(LinearLayout.VERTICAL);
        sheet.setPadding(dp(12), dp(10), dp(12), dp(10));
        sheet.setBackground(pillBg(0xEB0B1222, 0x557CB7FF, dp(20)));

        LinearLayout hdr = new LinearLayout(this);
        hdr.setOrientation(LinearLayout.HORIZONTAL);
        hdr.setGravity(Gravity.CENTER_VERTICAL);
        hdr.setPadding(0, 0, 0, dp(6));

        sheetTitle = new TextView(this);
        sheetTitle.setTextColor(0xFFFFFFFF);
        sheetTitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        hdr.addView(sheetTitle, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView close = makeChip("收起 ✕", 0xFF1C2942, 0xFF9AD6FF);
        close.setOnClickListener(v -> toggleSheet(SHEET_NONE));
        hdr.addView(close);
        sheet.addView(hdr);

        ScrollView scroll = new ScrollView(this);
        sheetBody = new LinearLayout(this);
        sheetBody.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(sheetBody);
        sheet.addView(scroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(255)));
        return sheet;
    }

    private void setInteractMode(int mode) {
        interactMode = mode;
        styleSegBtn(modeCamBtn, mode == MODE_CAMERA);
        styleSegBtn(modePoseBtn, mode == MODE_POSE);
        styleSegBtn(modeInteractBtn, mode == MODE_INTERACT);
        gizmoOverlay.setShowSkeleton(mode == MODE_POSE && hudVisible);
        poseMicroBar.setVisibility(mode == MODE_POSE && hudVisible ? View.VISIBLE : View.GONE);
        uiHandler.removeCallbacks(gizmoRefreshTask);
        if (mode == MODE_POSE) {
            toggleSheet(SHEET_NONE);
            uiHandler.post(gizmoRefreshTask);
            showFeedback("✋ 摆拍模式：直接按住角色身上的关节点拖动即可自由摆拍");
        } else if (mode == MODE_INTERACT) {
            toggleSheet(SHEET_NONE);
            showFeedback("✨ 互动模式：按住头发/裙摆/衣服拖动触发真实物理，点击部位触发互动");
        } else {
            showFeedback("🎥 自由视角：单指360°旋转 · 双指任意平移与超近放大（无视角限制）");
        }
    }

    private void toggleHudVisibility() {
        hudVisible = !hudVisible;
        int vis = hudVisible ? View.VISIBLE : View.GONE;
        statusPill.setVisibility(hudVisible ? View.VISIBLE : View.INVISIBLE);
        if (modeRow != null) modeRow.setVisibility(vis);
        bottomBar.setVisibility(vis);
        if (!hudVisible) {
            studioSheet.setVisibility(View.GONE);
            poseMicroBar.setVisibility(View.GONE);
            gizmoOverlay.setShowSkeleton(false);
        } else {
            poseMicroBar.setVisibility(interactMode == MODE_POSE ? View.VISIBLE : View.GONE);
            gizmoOverlay.setShowSkeleton(interactMode == MODE_POSE);
            if (interactMode == MODE_POSE) uiHandler.post(gizmoRefreshTask);
            if (activeSheet != SHEET_NONE) studioSheet.setVisibility(View.VISIBLE);
        }
        hideHudBtn.setText(hudVisible ? "隐藏" : "显示");
    }

    private void toggleSheet(int target) {
        if (target == SHEET_NONE || activeSheet == target) {
            activeSheet = SHEET_NONE;
            studioSheet.setVisibility(View.GONE);
            return;
        }
        activeSheet = target;
        studioSheet.setVisibility(View.VISIBLE);
        refreshSheetContent();
    }

    private void refreshSheetContent() {
        sheetBody.removeAllViews();
        if (activeSheet == SHEET_LOCAL) {
            sheetTitle.setText("本地模型与舞蹈库");
            TextView importBtn = makeActionRowBtn("📂 导入单文件 / 压缩包 (.zip / .vrm / .glb / .pmx / .vmd)", 0xFF1F6FEB);
            importBtn.setOnClickListener(v -> launchImportPicker());
            sheetBody.addView(importBtn);

            TextView folderBtn = makeActionRowBtn("📁 导入整个模型文件夹 (自动含 .pmx + tex / sph / toon)", 0xFF238636);
            folderBtn.setOnClickListener(v -> launchFolderImportPicker());
            sheetBody.addView(folderBtn);

            List<ModelEntry> models = ModelLibraryManager.listModels(this);
            ModelEntry active = ModelLibraryManager.getActiveModel(this);
            for (final ModelEntry m : models) {
                boolean isCur = m.id.equals(active.id);
                LinearLayout row = new LinearLayout(this);
                row.setOrientation(LinearLayout.HORIZONTAL);
                row.setGravity(Gravity.CENTER_VERTICAL);
                row.setPadding(dp(10), dp(9), dp(10), dp(9));
                row.setBackground(pillBg(isCur ? 0xFF193666 : 0xFF131D33, isCur ? 0xFF66C2FF : 0x2266C2FF, dp(12)));

                TextView nm = new TextView(this);
                nm.setText((isCur ? "★ " : "") + m.name + "  [" + m.type + "]");
                nm.setTextColor(0xFFFFFFFF);
                nm.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
                nm.setOnClickListener(v -> {
                    ModelLibraryManager.setActiveModel(this, m.id);
                    options = ModelLibraryManager.loadOptions(this);
                    renderer.requestLoadModel(m);
                    refreshSheetContent();
                });
                row.addView(nm, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

                if (!ModelLibraryManager.BUILTIN_DEMO_ID.equals(m.id)) {
                    TextView del = makeChip("删除", 0xFF5C2334, 0xFFFFD6E0);
                    del.setOnClickListener(v -> {
                        ModelLibraryManager.deleteModel(this, m.id);
                        renderer.requestLoadModel(ModelLibraryManager.getActiveModel(this));
                        refreshSheetContent();
                    });
                    row.addView(del);
                }
                addBottomMargin(sheetBody, row, dp(6));
            }
        } else if (activeSheet == SHEET_ACTION) {
            boolean isUni = (renderer.getMode() == NativeDollEngine.MODE_UNIVERSAL);
            int nClips = renderer.getClipCount();
            sheetTitle.setText(isUni ? "动作库 & MMD VMD 舞蹈" : "角色全部动作 (" + nClips + " 组) & 表情");

            /* Controls row: Loop toggle + Pause + Import VMD */
            LinearLayout ctrl = new LinearLayout(this);
            ctrl.setOrientation(LinearLayout.HORIZONTAL);
            TextView loopChip = makeChip("循环保持: " + (options.actionLoop ? "开" : "关"),
                    options.actionLoop ? 0xFF1F6FEB : 0xFF1C2942, 0xFFFFFFFF);
            loopChip.setOnClickListener(v -> {
                options.actionLoop = !options.actionLoop;
                ModelLibraryManager.saveOptions(this, options);
                if (options.actionPreset >= 0) {
                    renderer.setActionPreset(options.actionPreset, options.actionLoop);
                }
                refreshSheetContent();
            });
            addRightMargin(ctrl, loopChip, dp(6));

            TextView pChip = makeChip(animPaused ? "▶ 继续播放" : "⏸ 暂停动作", 0xFF28204B, 0xFFEAD9FF);
            pChip.setOnClickListener(v -> {
                animPaused = !animPaused;
                renderer.setPaused(animPaused);
                refreshSheetContent();
            });
            addRightMargin(ctrl, pChip, dp(6));

            if (isUni) {
                TextView vmdBtn = makeChip(renderer.hasVmd() ? "⏹ 停止VMD" : "📂 导入.vmd舞蹈", 0xFF7B3FE4, 0xFFFFFFFF);
                vmdBtn.setOnClickListener(v -> {
                    if (renderer.hasVmd()) {
                        options.activeVmdPath = "";
                        ModelLibraryManager.saveOptions(this, options);
                        renderer.requestLoadVmd("");
                        refreshSheetContent();
                    } else {
                        launchImportPicker();
                    }
                });
                ctrl.addView(vmdBtn);
            }
            addBottomMargin(sheetBody, ctrl, dp(8));

            if (isUni) {
                List<VmdEntry> vmds = ModelLibraryManager.listVmds(this);
                for (final VmdEntry ve : vmds) {
                    TextView vb = makeActionRowBtn("🎵 [VMD舞蹈] " + ve.name, 0xFF4C1D95);
                    vb.setOnClickListener(v -> {
                        options.activeVmdPath = ve.path;
                        ModelLibraryManager.saveOptions(this, options);
                        renderer.requestLoadVmd(ve.path);
                        showFeedback("🎵 正在播放舞蹈: " + ve.name);
                    });
                    sheetBody.addView(vb);
                }
            }

            /* 2-column grid of ALL clean actions */
            for (int i = 0; i < nClips; i += 2) {
                LinearLayout pair = new LinearLayout(this);
                pair.setOrientation(LinearLayout.HORIZONTAL);
                for (int k = 0; k < 2 && (i + k) < nClips; k++) {
                    final int ci = i + k;
                    final String cname = renderer.getClipName(ci);
                    TextView b = makeGridChip("✨ " + cname, 0xFF162440, 0xFFEAF2FF);
                    b.setOnClickListener(v -> {
                        options.activeVmdPath = "";
                        options.actionPreset = ci;
                        ModelLibraryManager.saveOptions(this, options);
                        renderer.setActionPreset(ci, options.actionLoop);
                        showFeedback("💃 动作: " + cname);
                    });
                    LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
                    if (k == 0) lp.rightMargin = dp(6);
                    pair.addView(b, lp);
                }
                addBottomMargin(sheetBody, pair, dp(6));
            }

            /* Facial expressions strip */
            int nFaces = renderer.getFaceCount();
            if (nFaces > 0) {
                TextView fl = new TextView(this);
                fl.setText("表情切换 (" + nFaces + ")");
                fl.setTextColor(0xFF9AD6FF);
                fl.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
                fl.setPadding(0, dp(6), 0, dp(4));
                sheetBody.addView(fl);

                HorizontalScrollView fhs = new HorizontalScrollView(this);
                fhs.setHorizontalScrollBarEnabled(false);
                LinearLayout frow = new LinearLayout(this);
                TextView rst = makeChip("默认", 0xFF1C2942, 0xFFEAF2FF);
                rst.setOnClickListener(v -> renderer.playFace(-1));
                addRightMargin(frow, rst, dp(6));
                for (int i = 0; i < nFaces; i++) {
                    final int fi = i;
                    final String fn = renderer.getFaceName(i);
                    TextView fc = makeChip(fn, 0xFF28204B, 0xFFEAD9FF);
                    fc.setOnClickListener(v -> {
                        renderer.playFace(fi);
                        showFeedback("😊 表情: " + fn);
                    });
                    addRightMargin(frow, fc, dp(6));
                }
                fhs.addView(frow);
                sheetBody.addView(fhs);
            }
        } else if (activeSheet == SHEET_PARTS) {
            int np = renderer.getPartCount();
            sheetTitle.setText("模块化图层 / 丝袜 (" + np + " 层)");
            TextView tip = new TextView(this);
            tip.setText("已验证可干净开关的配件：光环、音符、头翼、耳环、右手环、领结、飘带。脱鞋走水密裸足替换。丝袜覆盖小腿与裸足。");
            tip.setTextColor(0xFF9AB0D4);
            tip.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
            tip.setPadding(0, 0, 0, dp(6));
            sheetBody.addView(tip);

            LinearLayout undressRow = new LinearLayout(this);
            undressRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView btnShoes = makeChip("脱鞋露足", 0xFF6B213A, 0xFFFFD6E0);
            btnShoes.setOnClickListener(v -> applyUndressPreset("shoes"));
            addRightMargin(undressRow, btnShoes, dp(4));
            TextView btnOuter = makeChip("脱外套", 0xFF6B213A, 0xFFFFD6E0);
            btnOuter.setOnClickListener(v -> applyUndressPreset("outer"));
            addRightMargin(undressRow, btnOuter, dp(4));
            TextView btnSkirt = makeChip("脱裙子", 0xFF6B213A, 0xFFFFD6E0);
            btnSkirt.setOnClickListener(v -> applyUndressPreset("skirt"));
            addRightMargin(undressRow, btnSkirt, dp(4));
            TextView btnFull = makeChip("全脱", 0xFF8B1A3A, 0xFFFFFFFF);
            btnFull.setOnClickListener(v -> applyUndressPreset("full"));
            addRightMargin(undressRow, btnFull, dp(4));
            TextView btnRestore = makeChip("还原服装", 0xFF1F6FEB, 0xFFFFFFFF);
            btnRestore.setOnClickListener(v -> restoreAllClothes());
            undressRow.addView(btnRestore);
            addBottomMargin(sheetBody, undressRow, dp(8));

            TextView rstAll = makeActionRowBtn("↺ 恢复全部图层显示", 0xFF1F6FEB);
            rstAll.setOnClickListener(v -> {
                renderer.resetParts();
                options.hideShoes = false;
                options.modularHiddenMask = 0;
                options.stockingOn = false;
                options.stockingPreset = 0;
                options.stockingHeightL = 0.82f;
                options.stockingHeightR = 0.82f;
                ModelLibraryManager.saveOptions(this, options);
                refreshSheetContent();
                showFeedback("✓ 已恢复显示所有模型图层");
            });
            sheetBody.addView(rstAll);

            int nm = renderer.getModularCount();
            if (nm > 0) {
                TextView modTitle = new TextView(this);
                modTitle.setText("已验证模块化配件");
                modTitle.setTextColor(0xFFEAD9FF);
                modTitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
                modTitle.setPadding(0, dp(6), 0, dp(4));
                sheetBody.addView(modTitle);
                for (int i = 0; i < nm; i++) {
                    final int mi = i;
                    final String mname = renderer.getModularName(i);
                    if (mname != null && mname.contains("丝袜")) continue;
                    final boolean vis = renderer.isModularVisible(i);
                    LinearLayout row = new LinearLayout(this);
                    row.setOrientation(LinearLayout.HORIZONTAL);
                    row.setGravity(Gravity.CENTER_VERTICAL);
                    row.setPadding(dp(10), dp(8), dp(10), dp(8));
                    row.setBackground(pillBg(vis ? 0xFF131D33 : 0xFF241626, vis ? 0x3366C2FF : 0x55FF6B81, dp(11)));
                    TextView tv = new TextView(this);
                    tv.setText(mname);
                    tv.setTextColor(vis ? 0xFFFFFFFF : 0xFF9A8CA0);
                    tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
                    row.addView(tv, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
                    TextView sw = makeChip(vis ? "显示中" : "已隐藏", vis ? 0xFF0FA968 : 0xFF6B213A, 0xFFFFFFFF);
                    sw.setOnClickListener(v -> {
                        boolean nextVis = !vis;
                        renderer.setModularVisible(mi, nextVis);
                        if (nextVis) options.modularHiddenMask &= ~(1 << mi);
                        else options.modularHiddenMask |= (1 << mi);
                        if (mi == 0) options.hideShoes = !nextVis;
                        ModelLibraryManager.saveOptions(this, options);
                        refreshSheetContent();
                    });
                    row.addView(sw);
                    addBottomMargin(sheetBody, row, dp(5));
                }
            }

            TextView hoseTitle = new TextView(this);
            hoseTitle.setText("丝袜 / 裤袜");
            hoseTitle.setTextColor(0xFFEAD9FF);
            hoseTitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
            hoseTitle.setPadding(0, dp(8), 0, dp(4));
            sheetBody.addView(hoseTitle);
            HorizontalScrollView hoseScroll = new HorizontalScrollView(this);
            LinearLayout hoseRow = new LinearLayout(this);
            hoseRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] hoseNames = { "裸腿", "黑丝透肉 20D", "黑丝浓密 80D", "白丝透肉 30D", "过膝黑丝", "过膝白丝" };
            for (int i = 0; i < hoseNames.length; i++) {
                final int preset = i;
                TextView chip = makeChip(hoseNames[i], options.stockingPreset == i ? 0xFF7B3FE4 : 0xFF28204B, 0xFFFFFFFF);
                chip.setOnClickListener(v -> {
                    options.stockingPreset = preset;
                    options.stockingOn = preset > 0;
                    renderer.applyStockingPreset(preset);
                    float[] st = renderer.getStockings();
                    if (st != null && st.length >= 10) {
                        options.stockingDenier = st[2];
                        options.stockingHeight = st[3];
                        options.stockingTransmission = st[6];
                        options.stockingTintR = st[7];
                        options.stockingTintG = st[8];
                        options.stockingTintB = st[9];
                    }
                    options.stockingHeightL = options.stockingHeight;
                    options.stockingHeightR = options.stockingHeight;
                    ModelLibraryManager.saveOptions(this, options);
                    refreshSheetContent();
                    showFeedback("丝袜: " + hoseNames[preset]);
                });
                addRightMargin(hoseRow, chip, dp(4));
            }
            hoseScroll.addView(hoseRow);
            addBottomMargin(sheetBody, hoseScroll, dp(6));

            TextView denLbl = new TextView(this);
            denLbl.setText("Denier 厚度  " + Math.round(options.stockingDenier) + "D");
            denLbl.setTextColor(0xFF9AB0D4);
            denLbl.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
            sheetBody.addView(denLbl);
            SeekBar denBar = new SeekBar(this);
            denBar.setMax(105);
            denBar.setProgress(Math.max(0, Math.min(105, Math.round(options.stockingDenier) - 15)));
            denBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                    if (!fromUser) return;
                    options.stockingDenier = 15f + progress;
                    options.stockingOn = true;
                    if (options.stockingPreset == 0) options.stockingPreset = 6;
                    denLbl.setText("Denier 厚度  " + Math.round(options.stockingDenier) + "D");
                    renderer.setStockings(true, options.stockingPreset, options.stockingDenier, options.stockingHeight,
                            options.stockingFresnelPower, options.stockingFresnelEdge, options.stockingTransmission,
                            options.stockingTintR, options.stockingTintG, options.stockingTintB);
                    renderer.setStockingPull(options.stockingHeightL, options.stockingHeightR);
                }
                @Override public void onStartTrackingTouch(SeekBar seekBar) {}
                @Override public void onStopTrackingTouch(SeekBar seekBar) {
                    ModelLibraryManager.saveOptions(MainActivity.this, options);
                }
            });
            addBottomMargin(sheetBody, denBar, dp(4));

            TextView hoseHint = new TextView(this);
            hoseHint.setText("互动模式：按住左/右腿上下拖，可单独把丝袜拉到任意高度");
            hoseHint.setTextColor(0xFF9AB0D4);
            hoseHint.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
            addBottomMargin(sheetBody, hoseHint, dp(4));

            TextView hLbl = new TextView(this);
            hLbl.setText("丝袜高度  " + String.format(java.util.Locale.US, "%.2f", options.stockingHeight));
            hLbl.setTextColor(0xFF9AB0D4);
            hLbl.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
            sheetBody.addView(hLbl);
            SeekBar hBar = new SeekBar(this);
            hBar.setMax(74);
            hBar.setProgress(Math.max(0, Math.min(74, Math.round((options.stockingHeight - 0.12f) * 100f))));
            hBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                    if (!fromUser) return;
                    options.stockingHeight = 0.12f + progress / 100f;
                    options.stockingHeightL = options.stockingHeight;
                    options.stockingHeightR = options.stockingHeight;
                    options.stockingOn = true;
                    hLbl.setText("丝袜高度  " + String.format(java.util.Locale.US, "%.2f", options.stockingHeight));
                    renderer.setStockings(true, options.stockingPreset, options.stockingDenier, options.stockingHeight,
                            options.stockingFresnelPower, options.stockingFresnelEdge, options.stockingTransmission,
                            options.stockingTintR, options.stockingTintG, options.stockingTintB);
                }
                @Override public void onStartTrackingTouch(SeekBar seekBar) {}
                @Override public void onStopTrackingTouch(SeekBar seekBar) {
                    ModelLibraryManager.saveOptions(MainActivity.this, options);
                }
            });
            addBottomMargin(sheetBody, hBar, dp(8));

            for (int i = 0; i < np; i++) {
                final int pi = i;
                final String pname = renderer.getPartName(i);
                final boolean vis = renderer.isPartVisible(i);
                LinearLayout row = new LinearLayout(this);
                row.setOrientation(LinearLayout.HORIZONTAL);
                row.setGravity(Gravity.CENTER_VERTICAL);
                row.setPadding(dp(10), dp(8), dp(10), dp(8));
                row.setBackground(pillBg(vis ? 0xFF131D33 : 0xFF241626, vis ? 0x3366C2FF : 0x55FF6B81, dp(11)));

                TextView tv = new TextView(this);
                tv.setText((i + 1) + ". " + (pname.isEmpty() ? ("Material_" + i) : pname));
                tv.setTextColor(vis ? 0xFFFFFFFF : 0xFF9A8CA0);
                tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
                row.addView(tv, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

                TextView sw = makeChip(vis ? "显示中" : "已隐藏", vis ? 0xFF0FA968 : 0xFF6B213A, 0xFFFFFFFF);
                sw.setOnClickListener(v -> {
                    boolean nextVis = !vis;
                    renderer.setPartVisible(pi, nextVis);
                    if (pname != null && (pname.contains("鞋") || pname.toLowerCase().contains("shoe"))) {
                        options.hideShoes = !nextVis;
                        if (options.hideShoes) options.modularHiddenMask |= 1;
                        else options.modularHiddenMask &= ~1;
                        ModelLibraryManager.saveOptions(this, options);
                    }
                    refreshSheetContent();
                });
                row.addView(sw);
                addBottomMargin(sheetBody, row, dp(5));
            }
        } else if (activeSheet == SHEET_SETTINGS) {
            sheetTitle.setText("镜头 · 2K 画质 · 壁纸同步");

            /* Primary CTA: Root Full Home + Lockscreen Direct Apply (bypasses Honor MagicOS picker restrictions) */
            TextView wpRootBtn = makeActionRowBtn("⚡ Root 一键全桌面 + 锁屏直设 (绕过荣耀限制)", 0xFF0FA968);
            wpRootBtn.setOnClickListener(v -> applyRootFullWallpaper());
            sheetBody.addView(wpRootBtn);

            LinearLayout wpSubRow = new LinearLayout(this);
            wpSubRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView lockSnapBtn = makeGridChip("🖼️ 同步锁屏/密码底图", 0xFF282048, 0xFFE5D4FF);
            lockSnapBtn.setOnClickListener(v -> sync3dFrameToLockBackdrop());
            TextView sysPickBtn = makeGridChip("📱 系统预览", 0xFF162440, 0xFFDCEBFF);
            sysPickBtn.setOnClickListener(v -> launchLiveWallpaperPicker());
            TextView diagBtn = makeGridChip("🔧 Root诊断", 0xFF2A2618, 0xFFFFE4A8);
            diagBtn.setOnClickListener(v -> showRootWallpaperDiagnostics());
            LinearLayout.LayoutParams lp1 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1.35f);
            lp1.rightMargin = dp(5);
            LinearLayout.LayoutParams lp2 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 0.9f);
            lp2.rightMargin = dp(5);
            LinearLayout.LayoutParams lp3 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 0.9f);
            wpSubRow.addView(lockSnapBtn, lp1);
            wpSubRow.addView(sysPickBtn, lp2);
            wpSubRow.addView(diagBtn, lp3);
            addBottomMargin(sheetBody, wpSubRow, dp(8));

            /* Camera preset row */
            LinearLayout camRow = new LinearLayout(this);
            camRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] cams = { "全身", "半身", "特写", "背面" };
            for (int i = 0; i < cams.length; i++) {
                final int ci = i;
                TextView c = makeGridChip(cams[i], 0xFF162440, 0xFFDCEBFF);
                c.setOnClickListener(v -> {
                    options.camPreset = ci;
                    options.hasCustomCam = false;
                    ModelLibraryManager.saveOptions(this, options);
                    renderer.preset(ci);
                });
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
                if (i < 3) lp.rightMargin = dp(5);
                camRow.addView(c, lp);
            }
            addBottomMargin(sheetBody, camRow, dp(8));

            /* Quality 3-tier selector */
            LinearLayout qRow = new LinearLayout(this);
            qRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] qLabels = { "1080P省电", "2K锐清(推荐)", "极致4K影" };
            for (int i = 0; i < 3; i++) {
                final int qi = i;
                TextView qb = makeGridChip(qLabels[i], options.qualityLevel == i ? 0xFF1F6FEB : 0xFF162440, 0xFFFFFFFF);
                qb.setOnClickListener(v -> {
                    options.qualityLevel = qi;
                    ModelLibraryManager.saveOptions(this, options);
                    renderer.requestUpdateOptions(options);
                    refreshSheetContent();
                });
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
                if (i < 2) lp.rightMargin = dp(5);
                qRow.addView(qb, lp);
            }
            addBottomMargin(sheetBody, qRow, dp(8));

            /* Live CAS Detail Sharpen Slider */
            LinearLayout shRow = new LinearLayout(this);
            shRow.setOrientation(LinearLayout.HORIZONTAL);
            shRow.setGravity(Gravity.CENTER_VERTICAL);
            TextView shLbl = new TextView(this);
            shLbl.setText("细节锐化 " + Math.round(options.sharpen * 100) + "%");
            shLbl.setTextColor(0xFFDCEBFF);
            shLbl.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
            shRow.addView(shLbl, new LinearLayout.LayoutParams(dp(92), LinearLayout.LayoutParams.WRAP_CONTENT));
            SeekBar shSb = new SeekBar(this);
            shSb.setMax(100);
            shSb.setProgress(Math.round(options.sharpen * 100));
            shSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.sharpen = p / 100f;
                    shLbl.setText("细节锐化 " + p + "%");
                    ModelLibraryManager.saveOptions(MainActivity.this, options);
                    renderer.requestUpdateOptions(options);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) {}
            });
            shRow.addView(shSb, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
            addBottomMargin(sheetBody, shRow, dp(8));

            /* Toggle chips grid */
            addSettingToggleRow(
                    "背景: " + themeName(options.bgTheme), () -> options.bgTheme = (options.bgTheme + 1) % 3,
                    "帧率上限: " + options.fpsCap + " FPS", () -> options.fpsCap = (options.fpsCap == 30) ? 60 : (options.fpsCap == 60 ? 120 : 30)
            );
            addSettingToggleRow(
                    "二次元描边: " + (options.showOutline ? "开" : "关"), () -> options.showOutline = !options.showOutline,
                    "地面阴影: " + (options.showFloor ? "开" : "关"), () -> options.showFloor = !options.showFloor
            );
            addSettingToggleRow(
                    "物理弹簧: " + (options.physicsOn ? "开" : "关"), () -> options.physicsOn = !options.physicsOn,
                    "自动眨眼: " + (options.autoBlink ? "开" : "关"), () -> options.autoBlink = !options.autoBlink
            );
            addSettingToggleRow(
                    "陀螺仪体感: " + (options.gyroOn ? "开" : "关"), () -> {
                        options.gyroOn = !options.gyroOn;
                        options.lookAt = options.gyroOn;
                        if (!options.gyroOn) renderer.setGyro(0f, 0f);
                    },
                    "桌面双击: " + doubleTapName(options.wpDoubleTapAction), () -> options.wpDoubleTapAction = (options.wpDoubleTapAction + 1) % 3
            );
        }
    }

    private void addSettingToggleRow(String l1, Runnable a1, String l2, Runnable a2) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        TextView b1 = makeGridChip(l1, 0xFF162440, 0xFFEAF2FF);
        b1.setOnClickListener(v -> {
            a1.run();
            ModelLibraryManager.saveOptions(this, options);
            renderer.requestUpdateOptions(options);
            refreshSheetContent();
        });
        TextView b2 = makeGridChip(l2, 0xFF162440, 0xFFEAF2FF);
        b2.setOnClickListener(v -> {
            a2.run();
            ModelLibraryManager.saveOptions(this, options);
            renderer.requestUpdateOptions(options);
            refreshSheetContent();
        });
        LinearLayout.LayoutParams lp1 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        lp1.rightMargin = dp(6);
        row.addView(b1, lp1);
        row.addView(b2, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        addBottomMargin(sheetBody, row, dp(6));
    }

    private boolean handleViewportTouch(View v, MotionEvent e) {
        int act = e.getActionMasked();
        int cnt = e.getPointerCount();
        int vw = Math.max(v.getWidth(), 1), vh = Math.max(v.getHeight(), 1);

        if (act == MotionEvent.ACTION_DOWN) {
            downX = prevX = e.getX();
            downY = prevY = e.getY();
            downTimeMs = System.currentTimeMillis();
            movedMuch = false;
            draggingHandle = -1;
            stockingDragLeg = 0;

            if (interactMode == MODE_INTERACT && options.stockingOn) {
                float nx0 = downX / Math.max(v.getWidth(), 1);
                float ny0 = downY / Math.max(v.getHeight(), 1);
                stockingDragLeg = renderer.stockingHit(nx0, ny0);
            }

            if (interactMode == MODE_POSE) {
                int hit = gizmoOverlay.hitTestHandle(downX, downY, 34f);
                if (hit >= 0) {
                    draggingHandle = hit;
                    lastSelectedHandle = hit;
                    gizmoOverlay.setActiveHandle(hit);
                    poseHintLabel.setText("✋ 正在拖动: " + PoseGizmoOverlay.HANDLE_NAMES[hit] + " (松手即固定)");
                }
            }
        } else if (act == MotionEvent.ACTION_POINTER_DOWN && cnt >= 2) {
            draggingHandle = -1;
            stockingDragLeg = 0;
            gizmoOverlay.setActiveHandle(-1);
            prevPinchDist = pinchDist(e);
            prevX = 0.5f * (e.getX(0) + e.getX(1));
            prevY = 0.5f * (e.getY(0) + e.getY(1));
            movedMuch = true;
        } else if (act == MotionEvent.ACTION_MOVE) {
            if (cnt == 1) {
                float dx = e.getX() - prevX;
                float dy = e.getY() - prevY;
                if (Math.hypot(e.getX() - downX, e.getY() - downY) > dp(8)) movedMuch = true;
                float nx = e.getX() / vw;
                float ny = e.getY() / vh;

                if (interactMode == MODE_POSE && draggingHandle >= 0) {
                    /* Direct 3D On-Model Dragging & 2-Bone CCD IK! */
                    renderer.dragHandle(draggingHandle, nx, ny, dx, dy);
                    gizmoOverlay.updateHandles(renderer.getPoseHandles());
                } else if (interactMode == MODE_INTERACT && stockingDragLeg != 0) {
                    /* Independent left/right stocking pull along the thigh-to-foot axis. */
                    if (renderer.stockingDrag(stockingDragLeg, dy) != 0) {
                        gizmoOverlay.showTouchRipple(e.getX(), e.getY());
                        syncStockingPullFromRenderer();
                    }
                } else if (interactMode == MODE_INTERACT) {
                    /* Direct Real-Time Cloth / Hair / Skirt / Body Physical Grab! */
                    int hit = renderer.grabDrag(nx, ny, dx, dy);
                    if (hit != 0) gizmoOverlay.showTouchRipple(e.getX(), e.getY());
                    renderer.setLook((nx * 2f - 1f) * 0.55f, -(ny * 2f - 1f) * 0.35f);
                } else {
                    /* Free 360° Orbit */
                    renderer.orbit(dx, dy);
                }
                prevX = e.getX();
                prevY = e.getY();
            } else if (cnt >= 2) {
                /* 2-finger unrestricted pinch zoom (down to 5cm!) + free pan in ALL modes */
                float d = pinchDist(e);
                float mx = 0.5f * (e.getX(0) + e.getX(1));
                float my = 0.5f * (e.getY(0) + e.getY(1));
                if (prevPinchDist > 8f) renderer.zoom((d - prevPinchDist) / dp(22));
                renderer.pan(mx - prevX, my - prevY);
                prevPinchDist = d;
                prevX = mx;
                prevY = my;
            }
        } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
            if (interactMode == MODE_INTERACT) renderer.setLook(0f, 0f);
            if (stockingDragLeg != 0) {
                syncStockingPullFromRenderer();
                ModelLibraryManager.saveOptions(this, options);
                stockingDragLeg = 0;
            }
            if (draggingHandle >= 0) {
                draggingHandle = -1;
                gizmoOverlay.setActiveHandle(-1);
                poseHintLabel.setText("✋ 直接按住人物身上任意圆点拖动（金圈=手脚IK跟随，双指可随时缩放视角）");
                return true;
            }
            long dur = System.currentTimeMillis() - downTimeMs;
            if (!movedMuch && dur < 250L && interactMode != MODE_POSE) {
                long now = System.currentTimeMillis();
                if (interactMode == MODE_CAMERA) {
                    /* Pure 6-DOF Free Camera: double-tap resets view, single tap NEVER triggers accidental motions! */
                    if (now - lastTapMs < 320L) {
                        renderer.preset(0);
                        options.hasCustomCam = false;
                        ModelLibraryManager.saveOptions(this, options);
                        showFeedback("🎥 双击重置镜头");
                        lastTapMs = 0L;
                    } else {
                        lastTapMs = now;
                    }
                } else if (interactMode == MODE_INTERACT) {
                    float nx = e.getX() / vw;
                    float ny = e.getY() / vh;
                    int zone = renderer.touchAt(nx, ny);
                    if (zone != NativeDollEngine.ZONE_NONE) {
                        gizmoOverlay.showTouchRipple(e.getX(), e.getY());
                        showFeedback(zoneFeedbackText(zone));
                    }
                    lastTapMs = now;
                }
            }
        }
        return true;
    }

    private void syncStockingPullFromRenderer() {
        float[] pull = renderer.getStockingPull();
        if (pull == null || pull.length < 2) return;
        options.stockingHeightL = pull[0];
        options.stockingHeightR = pull[1];
        options.stockingHeight = Math.max(pull[0], pull[1]);
        options.stockingOn = true;
        if (options.stockingPreset == 0) options.stockingPreset = 6;
    }

    private static String zoneFeedbackText(int zone) {
        switch (zone) {
            case NativeDollEngine.ZONE_HEAD:  return "✨ 摸头 · 头部弹性回弹";
            case NativeDollEngine.ZONE_FACE:  return "😳 戳脸 · 害羞扭头";
            case NativeDollEngine.ZONE_HAND:  return "🤝 轻触手臂 · 弹性反馈";
            case NativeDollEngine.ZONE_TORSO: return "😲 轻触身体 · 惊讶后仰";
            case NativeDollEngine.ZONE_LEGS:  return "🎀 轻拨裙摆 · 物理晃动";
            default: return "";
        }
    }

    private void showFeedback(String msg) {
        if (feedbackPill == null || msg == null || msg.isEmpty()) return;
        feedbackPill.setText(msg);
        feedbackPill.setVisibility(View.VISIBLE);
        uiHandler.removeCallbacks(hideFeedbackTask);
        uiHandler.postDelayed(hideFeedbackTask, 1800L);
    }

    private void syncCurrentCameraToPrefs() {
        float[] cam = renderer.getCamera();
        options.hasCustomCam = true;
        options.camYaw = cam[0];
        options.camPitch = cam[1];
        options.camZoom = cam[2];
        options.camPanX = cam[3];
        options.camPanY = cam[4];
        ModelLibraryManager.saveOptions(this, options);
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

    private void launchFolderImportPicker() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        startActivityForResult(intent, REQ_IMPORT_FOLDER);
    }

    private void applyRootFullWallpaper() {
        syncCurrentCameraToPrefs();
        showFeedback("⚡ 正在通过 Root 直连系统壁纸服务设置全桌面+锁屏动态壁纸...");
        ioExec.execute(() -> {
            RootWallpaperApplier.Result res = RootWallpaperApplier.applyFullHomeAndLock(
                    getApplicationContext(), null, false);
            runOnUiThread(() -> {
                showFeedback(res.summary);
                Toast.makeText(this, res.summary, Toast.LENGTH_LONG).show();
                if (!res.rootAvailable) {
                    launchLiveWallpaperPicker();
                } else if (!res.lockLiveApplied && res.detailLog != null && !res.detailLog.isEmpty()) {
                    showRootApplyLog(res.detailLog);
                }
            });
        });
    }

    private void sync3dFrameToLockBackdrop() {
        syncCurrentCameraToPrefs();
        showFeedback("🖼️ 正在截取当前纯 3D 画面并同步到锁屏/密码页底图...");
        renderer.requestCaptureBitmap(snap -> ioExec.execute(() -> {
            boolean ok = RootWallpaperApplier.applyLockStaticBitmap(getApplicationContext(), snap, null);
            if (snap != null && !snap.isRecycled()) snap.recycle();
            runOnUiThread(() -> {
                String msg = ok
                        ? "✓ 锁屏与密码页底图已替换为当前 3D 知更鸟画面"
                        : "⚠ 锁屏底图写入失败，请检查权限或使用 Root 一键直设";
                showFeedback(msg);
                Toast.makeText(this, msg, Toast.LENGTH_LONG).show();
            });
        }));
    }

    private void showRootApplyLog(String report) {
        ScrollView sv = new ScrollView(this);
        TextView tv = new TextView(this);
        tv.setText(report);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f);
        tv.setTextColor(0xFFE6EEFF);
        tv.setTextIsSelectable(true);
        tv.setPadding(dp(14), dp(12), dp(14), dp(12));
        sv.addView(tv);
        sv.setBackgroundColor(0xFF0E1424);
        new AlertDialog.Builder(this)
                .setTitle("Root 锁屏绑定日志")
                .setView(sv)
                .setPositiveButton("一键复制日志", (d, w) -> {
                    ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
                    if (cm != null) {
                        cm.setPrimaryClip(ClipData.newPlainText("AnyDollRootApply", report));
                        Toast.makeText(this, "✓ 绑定日志已复制到剪贴板", Toast.LENGTH_SHORT).show();
                    }
                })
                .setNegativeButton("关闭", null)
                .show();
    }

    private void showRootWallpaperDiagnostics() {
        showFeedback("🔧 正在通过 Root 采集荣耀 MagicOS 壁纸服务诊断信息...");
        ioExec.execute(() -> {
            String report = RootWallpaperApplier.runDiagnostics(getApplicationContext());
            runOnUiThread(() -> {
                ScrollView sv = new ScrollView(this);
                TextView tv = new TextView(this);
                tv.setText(report);
                tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f);
                tv.setTextColor(0xFFE6EEFF);
                tv.setTextIsSelectable(true);
                tv.setPadding(dp(14), dp(12), dp(14), dp(12));
                sv.addView(tv);
                sv.setBackgroundColor(0xFF0E1424);
                new AlertDialog.Builder(this)
                        .setTitle("Root 荣耀壁纸服务诊断")
                        .setView(sv)
                        .setPositiveButton("一键复制日志", (d, w) -> {
                            ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
                            if (cm != null) {
                                cm.setPrimaryClip(ClipData.newPlainText("AnyDollRootDiag", report));
                                Toast.makeText(this, "✓ 诊断日志已复制到剪贴板", Toast.LENGTH_SHORT).show();
                            }
                        })
                        .setNegativeButton("关闭", null)
                        .show();
            });
        });
    }

    private void launchLiveWallpaperPicker() {
        syncCurrentCameraToPrefs();
        showFeedback("✓ 已同步视角/循环动作/图层，请在系统页面点击应用");
        try {
            Intent intent = new Intent(WallpaperManager.ACTION_CHANGE_LIVE_WALLPAPER);
            intent.putExtra(WallpaperManager.EXTRA_LIVE_WALLPAPER_COMPONENT,
                    new ComponentName(this, DollWallpaperService.class));
            startActivity(intent);
        } catch (Throwable t) {
            try { startActivity(new Intent(WallpaperManager.ACTION_LIVE_WALLPAPER_CHOOSER)); }
            catch (Throwable ignored) {
                Toast.makeText(this, "请在系统设置 -> 壁纸 -> 动态壁纸中选择 AnyDoll3D", Toast.LENGTH_LONG).show();
            }
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_MODEL_HUB && resultCode == RESULT_OK) {
            options = ModelLibraryManager.loadOptions(this);
            String type = data != null ? data.getStringExtra(ModelHubActivity.EXTRA_IMPORTED_TYPE) : "model";
            if ("vmd".equals(type) && options.activeVmdPath != null && !options.activeVmdPath.isEmpty()) {
                renderer.requestLoadVmd(options.activeVmdPath);
                showFeedback("🎵 VMD 舞蹈已导入并播放");
            } else {
                renderer.requestLoadModel(ModelLibraryManager.getActiveModel(this));
            }
            return;
        }
        if (requestCode == REQ_IMPORT_FOLDER && resultCode == RESULT_OK && data != null) {
            final Uri treeUri = data.getData();
            if (treeUri == null) return;
            showFeedback("📁 正在递归导入整个模型文件夹 (含贴图目录)...");
            ioExec.execute(() -> {
                ModelLibraryManager.ImportResult res = ModelLibraryManager.importFromFolderUri(this, treeUri);
                runOnUiThread(() -> {
                    if (res.error != null || res.entry == null) {
                        Toast.makeText(this, res.error != null ? res.error : "文件夹导入失败", Toast.LENGTH_LONG).show();
                    } else {
                        showFeedback("✓ 已完整导入文件夹模型: " + res.entry.name);
                        renderer.requestLoadModel(res.entry);
                        if (activeSheet == SHEET_LOCAL) refreshSheetContent();
                    }
                });
            });
            return;
        }
        if (requestCode == REQ_IMPORT_FILE && resultCode == RESULT_OK && data != null) {
            final Uri uri = data.getData();
            if (uri == null) return;
            showFeedback("正在解析导入文件...");
            ioExec.execute(() -> {
                ModelLibraryManager.ImportResult res = ModelLibraryManager.importFromUri(this, uri);
                runOnUiThread(() -> {
                    if (res.error != null || (res.entry == null && res.vmdEntry == null)) {
                        Toast.makeText(this, res.error != null ? res.error : "导入失败", Toast.LENGTH_LONG).show();
                    } else if (res.entry != null) {
                        showFeedback("✓ 已导入角色: " + res.entry.name);
                        renderer.requestLoadModel(res.entry);
                        if (activeSheet == SHEET_LOCAL) refreshSheetContent();
                    } else if (res.vmdEntry != null) {
                        options.activeVmdPath = res.vmdEntry.path;
                        ModelLibraryManager.saveOptions(this, options);
                        renderer.requestLoadVmd(res.vmdEntry.path);
                        showFeedback("🎵 已导入并播放舞蹈: " + res.vmdEntry.name);
                    }
                });
            });
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (glView != null) glView.onResume();
        if (interactMode == MODE_POSE && hudVisible) uiHandler.post(gizmoRefreshTask);
        if (options.gyroOn && sensorManager != null && gravitySensor != null) {
            sensorManager.registerListener(this, gravitySensor, SensorManager.SENSOR_DELAY_GAME);
        }
    }

    @Override
    protected void onPause() {
        uiHandler.removeCallbacks(gizmoRefreshTask);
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

    @Override public void onAccuracyChanged(Sensor sensor, int accuracy) {}

    private static float pinchDist(MotionEvent e) {
        return (float) Math.hypot(e.getX(0) - e.getX(1), e.getY(0) - e.getY(1));
    }

    private static String themeName(int t) { return t == 1 ? "浅色棚" : (t == 2 ? "樱夜紫" : "深空蓝"); }
    private static String doubleTapName(int a) { return a == 1 ? "切镜头" : (a == 2 ? "开心互动" : "切动作"); }

    private void addNavBtn(LinearLayout row, String title, int bg, Runnable onClick) {
        TextView tv = new TextView(this);
        tv.setText(title);
        tv.setTextColor(0xFFFFFFFF);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        tv.setGravity(Gravity.CENTER);
        tv.setPadding(dp(6), dp(10), dp(6), dp(10));
        tv.setBackground(pillBg(bg, 0x33FFFFFF, dp(13)));
        tv.setOnClickListener(v -> onClick.run());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        lp.leftMargin = dp(3); lp.rightMargin = dp(3);
        row.addView(tv, lp);
    }

    private TextView makeSegBtn(String text, boolean active) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        tv.setPadding(dp(12), dp(6), dp(12), dp(6));
        styleSegBtn(tv, active);
        return tv;
    }

    private void styleSegBtn(TextView tv, boolean active) {
        tv.setTextColor(active ? 0xFFFFFFFF : 0xFF9AB0D4);
        tv.setBackground(active ? pillBg(0xFF1F6FEB, 0x55FFFFFF, dp(14)) : null);
    }

    private TextView makeActionRowBtn(String text, int bg) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(0xFFFFFFFF);
        tv.setGravity(Gravity.CENTER);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        tv.setPadding(dp(10), dp(10), dp(10), dp(10));
        tv.setBackground(pillBg(bg, 0x44FFFFFF, dp(12)));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = dp(8);
        tv.setLayoutParams(lp);
        return tv;
    }

    private TextView makeGridChip(String text, int bg, int fg) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(fg);
        tv.setGravity(Gravity.CENTER);
        tv.setSingleLine(true);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        tv.setPadding(dp(8), dp(9), dp(8), dp(9));
        tv.setBackground(pillBg(bg, 0x3366C2FF, dp(11)));
        return tv;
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

    private void addBottomMargin(LinearLayout col, View child, int m) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = m;
        col.addView(child, lp);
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

    private void applyUndressPreset(String preset) {
        int n = renderer.getPartCount();
        if (n <= 0) {
            showFeedback("当前模型没有可切换图层");
            return;
        }
        int hidden = 0;
        for (int i = 0; i < n; i++) {
            String name = renderer.getPartName(i);
            if (name == null) name = "";
            String low = name.toLowerCase();
            boolean isCoreBody = low.contains("body") || low.contains("fullbody") || low.contains("face")
                    || low.contains("skin") || low.contains("head") || low.contains("eye") || low.contains("iris")
                    || low.contains("hair") || low.contains("brow") || low.contains("lash") || low.contains("mouth")
                    || name.contains("顏") || name.contains("颜") || name.contains("肌") || name.contains("髪")
                    || name.contains("髮") || name.contains("目") || name.contains("瞳") || name.contains("眉")
                    || name.contains("口") || name.contains("舌") || name.contains("齒") || name.contains("躯");
            boolean hide = false;
            if (!isCoreBody) {
                if ("shoes".equals(preset)) {
                    hide = low.contains("shoe") || low.contains("boot") || low.contains("footware")
                            || low.contains("heel") || low.contains("sock") || low.contains("stocking")
                            || name.contains("鞋") || name.contains("靴") || name.contains("袜") || name.contains("襪");
                } else if ("outer".equals(preset)) {
                    hide = low.contains("jacket") || low.contains("coat") || low.contains("outer")
                            || low.contains("cape") || low.contains("cloak") || low.contains("sleeve")
                            || name.contains("外套") || name.contains("大衣") || name.contains("披风") || name.contains("袖");
                } else if ("skirt".equals(preset)) {
                    hide = low.contains("skirt") || low.contains("dress") || low.contains("bottom")
                            || name.contains("裙") || name.contains("下装");
                } else if ("full".equals(preset)) {
                    hide = low.contains("cloth") || low.contains("outfit") || low.contains("wear")
                            || low.contains("bunny") || low.contains("underwear") || low.contains("bra")
                            || low.contains("top") || low.contains("bottom") || low.contains("dress")
                            || low.contains("skirt") || low.contains("jacket") || low.contains("coat")
                            || low.contains("shoe") || low.contains("boot") || low.contains("glove")
                            || low.contains("sock") || low.contains("stocking") || low.contains("pant")
                            || low.contains("short") || low.contains("ribbon") || low.contains("tie")
                            || name.contains("衣") || name.contains("裙") || name.contains("鞋")
                            || name.contains("袜") || name.contains("襪") || name.contains("外套")
                            || name.contains("手套") || name.contains("裤") || name.contains("褲")
                            || name.contains("內著") || name.contains("内着");
                }
            }
            if (hide && renderer.isPartVisible(i)) {
                renderer.setPartVisible(i, false);
                hidden++;
            }
        }
        if ("full".equals(preset)) {
            options.hideShoes = true;
            options.modularHiddenMask |= 1;
            ModelLibraryManager.saveOptions(this, options);
            showFeedback("已隐藏 " + hidden + " 层服装");
        } else if ("shoes".equals(preset)) {
            options.hideShoes = true;
            options.modularHiddenMask |= 1;
            renderer.setModularVisible(0, false);
            ModelLibraryManager.saveOptions(this, options);
            showFeedback("✓ 已脱鞋露出双足（同步至动态壁纸）");
        } else {
            showFeedback("已隐藏 " + hidden + " 层相关服装");
        }
        if (activeSheet == SHEET_PARTS) refreshSheetContent();
    }

    private void restoreAllClothes() {
        renderer.resetParts();
        options.hideShoes = false;
        options.modularHiddenMask = 0;
        options.stockingOn = false;
        options.stockingPreset = 0;
        options.stockingHeightL = 0.82f;
        options.stockingHeightR = 0.82f;
        renderer.resetModular();
        ModelLibraryManager.saveOptions(this, options);
        showFeedback("已还原全部服装与鞋子");
        if (activeSheet == SHEET_PARTS) refreshSheetContent();
    }

}

