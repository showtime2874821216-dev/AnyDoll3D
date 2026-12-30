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
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import com.anydoll.desk3d.engine.DollGlRenderer;
import com.anydoll.desk3d.engine.FrontCameraEyeTracker;
import com.anydoll.desk3d.engine.NativeDollEngine;
import com.anydoll.desk3d.model.CustomAnimStorage;
import com.anydoll.desk3d.model.ModelLibraryManager;
import com.anydoll.desk3d.model.ModelLibraryManager.ModelEntry;
import com.anydoll.desk3d.model.ModelLibraryManager.RenderOptions;
import com.anydoll.desk3d.model.ModelLibraryManager.VmdEntry;
import com.anydoll.desk3d.wallpaper.DollWallpaperService;
import com.anydoll.desk3d.wallpaper.RootWallpaperApplier;

import java.util.ArrayDeque;
import java.util.List;
import java.util.Locale;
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
    private static final int REQ_IMPORT_ADANIM = 4004;
    private static final int REQ_EXPORT_ADANIM = 4005;

    private static final int MODE_CAMERA = 0;
    private static final int MODE_POSE = 1;
    private static final int MODE_INTERACT = 2;

    private static final int SHEET_NONE = 0;
    private static final int SHEET_LOCAL = 1;
    private static final int SHEET_ACTION = 2;
    private static final int SHEET_PARTS = 3;
    private static final int SHEET_SETTINGS = 4;
    private static final int SHEET_STOCKING = 5;
    private static final int SHEET_DETAIL = 6;
    private final DetailStudioBuilder detailStudio = new DetailStudioBuilder();

    private GLSurfaceView glView;
    private DollGlRenderer renderer;
    private PoseGizmoOverlay gizmoOverlay;
    private SensorManager sensorManager;
    private Sensor gravitySensor;
    private FrontCameraEyeTracker eyeTracker;
    private boolean eyeTrackEnabled = false;
    private static final int REQ_CAMERA_EYE_TRACK = 9001;
    private final ExecutorService ioExec = Executors.newSingleThreadExecutor();
    private final Handler uiHandler = new Handler(Looper.getMainLooper());

    private TextView statusPill, feedbackPill, poseHintLabel;
    private TextView modeCamBtn, modePoseBtn, modeInteractBtn, hideHudBtn, posePauseBtn;
    private TextView poseMoveBtn, poseRotateBtn;
    private LinearLayout topBar, modeRow, animStudioBar, poseMicroBar, interactMicroBar, studioSheet, sheetBody, bottomBar;
    private AnimTimelineView animTimelineView;
    private TextView animStudioToggleBtn, animPlayBtn, animTimeLabel, animLoopBtn, animEaseBtn, animDurBtn, animSpeedBtn, animAddKeyBtn;
    private float animSpeed = 1.0f;
    private final ArrayDeque<String> animUndoStack = new ArrayDeque<>();
    private boolean animStudioOpen = false;
    private boolean animPlaying = false;
    private int animLoopMode = 1;
    private int animEasingMode = 1;
    private float animDurationSec = 3.0f;
    private float animCurTimeSec = 0.0f;
    private String pendingExportAnimJson = null;
    private TextView interactTouchBtn, interactHoldBtn, interactPeelBtn, interactTearBtn, interactSplashBtn, interactHintLabel;
    private static final int INTERACT_SUB_TOUCH  = 0;
    private static final int INTERACT_SUB_PEEL   = 1;
    private static final int INTERACT_SUB_TEAR   = 2;
    private static final int INTERACT_SUB_HOLD   = 3;
    private static final int INTERACT_SUB_SPLASH = 4;
    private int stockingGrabLeg = 0;
    private int modelHoldZone = 0;
    private int splashHitLeg = 0;
    private long lastSplashMs = 0L;
    private int interactSubMode = INTERACT_SUB_TOUCH;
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
    private int draggingAxis = PoseGizmoOverlay.AXIS_FREE;
    private int draggingDetailNode = -1;
    private TextView nodeLayerBodyBtn, nodeLayerFingerBtn, nodeLayerToeBtn;
    private int lastSelectedHandle = 4; /* Default: Pelvis / Root */
    private int poseToolMode = PoseGizmoOverlay.TOOL_MOVE;
    private int lastNodeTapHandle = -1;
    private long lastNodeTapMs = 0L;

    private final Runnable hideFeedbackTask = () -> {
        if (feedbackPill != null) feedbackPill.setVisibility(View.GONE);
    };

    private final Runnable gizmoRefreshTask = new Runnable() {
        @Override
        public void run() {
            if (interactMode == MODE_POSE && hudVisible && renderer != null && gizmoOverlay != null) {
                refreshPoseOverlayAll();
                uiHandler.postDelayed(this, 33L);
            }
        }
    };

    private final Runnable animRefreshTask = new Runnable() {
        @Override
        public void run() {
            if (animStudioOpen && hudVisible && renderer != null && animTimelineView != null) {
                refreshAnimStudioUi(false);
                if (animPlaying) {
                    uiHandler.postDelayed(this, 33L);
                }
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

        /* Custom Looping Keyframe Animation Studio Bar (collapsible) */
        animStudioBar = buildAnimStudioBar();
        animStudioBar.setVisibility(View.GONE);
        LinearLayout.LayoutParams asLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        asLp.bottomMargin = dp(8);
        bottomStack.addView(animStudioBar, asLp);

        /* Direct Pose Micro-Bar (visible only in MODE_POSE) */
        poseMicroBar = buildPoseMicroBar();
        poseMicroBar.setVisibility(View.GONE);
        LinearLayout.LayoutParams pmLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        pmLp.bottomMargin = dp(8);
        bottomStack.addView(poseMicroBar, pmLp);

        /* Tactile Interact / Manual Pinch-Peel Micro-Bar (visible only in MODE_INTERACT) */
        interactMicroBar = buildInteractMicroBar();
        interactMicroBar.setVisibility(View.GONE);
        LinearLayout.LayoutParams imLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        imLp.bottomMargin = dp(8);
        bottomStack.addView(interactMicroBar, imLp);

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
        addNavBtn(bottomBar, "精调",   0xFF0EA5E9, () -> toggleSheet(SHEET_DETAIL));
        addNavBtn(bottomBar, "丝·液", 0xFFC7337B, () -> toggleSheet(SHEET_STOCKING));
        addNavBtn(bottomBar, "图层",   0xFF28375E, () -> toggleSheet(SHEET_PARTS));
        addNavBtn(bottomBar, "设置",   0xFF0FA968, () -> toggleSheet(SHEET_SETTINGS));
        bottomStack.addView(bottomBar);

        root.addView(bottomStack, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM));

        setContentView(root);
    }

    private void updatePoseHint() {
        if (poseHintLabel == null) return;
        String nodeName = (lastSelectedHandle >= 0 && lastSelectedHandle < PoseGizmoOverlay.HANDLE_COUNT)
                ? PoseGizmoOverlay.HANDLE_NAMES[lastSelectedHandle] : "重心/骨盆";
        if (poseToolMode == PoseGizmoOverlay.TOOL_MOVE) {
            poseHintLabel.setText("✥ 移动模式 · 已选【" + nodeName + "】｜拖红X/绿Y/蓝Z轴精调，双击节点切旋转");
        } else {
            poseHintLabel.setText("⟳ 旋转模式 · 已选【" + nodeName + "】｜拖X/Y/Z轴或圆环旋转，双击节点切移动");
        }
    }

    private void setPoseToolMode(int mode, boolean toast) {
        poseToolMode = (mode == PoseGizmoOverlay.TOOL_ROTATE)
                ? PoseGizmoOverlay.TOOL_ROTATE : PoseGizmoOverlay.TOOL_MOVE;
        if (gizmoOverlay != null) gizmoOverlay.setToolMode(poseToolMode);
        if (poseMoveBtn != null) {
            boolean m = (poseToolMode == PoseGizmoOverlay.TOOL_MOVE);
            poseMoveBtn.setBackground(pillBg(m ? 0xFFD97706 : 0xFF1C2942, m ? 0xFFFFE082 : 0x4466C2FF, dp(14)));
            poseMoveBtn.setTextColor(m ? 0xFFFFFFFF : 0xFFB8CCE8);
        }
        if (poseRotateBtn != null) {
            boolean r = (poseToolMode == PoseGizmoOverlay.TOOL_ROTATE);
            poseRotateBtn.setBackground(pillBg(r ? 0xFFDB2777 : 0xFF1C2942, r ? 0xFFFFB3D9 : 0x4466C2FF, dp(14)));
            poseRotateBtn.setTextColor(r ? 0xFFFFFFFF : 0xFFB8CCE8);
        }
        updatePoseHint();
        if (toast) {
            String nodeName = (lastSelectedHandle >= 0 && lastSelectedHandle < PoseGizmoOverlay.HANDLE_COUNT)
                    ? PoseGizmoOverlay.HANDLE_NAMES[lastSelectedHandle] : "节点";
            showFeedback(poseToolMode == PoseGizmoOverlay.TOOL_MOVE
                    ? ("✥ 已切换【移动】工具 · " + nodeName)
                    : ("⟳ 已切换【旋转】工具 · " + nodeName));
        }
    }

    private void syncStockingToEngine(boolean save) {
        float[] rgb = ModelLibraryManager.stockingRgb(options.stockingColorIdx);
        renderer.setStocking(options.stockingOn, rgb[0], rgb[1], rgb[2],
                options.stockingDenier, options.stockingStyle,
                options.stockingLeft, options.stockingRight);
        renderer.setStockingPhysics(options.stockingStiffness, options.stockingToughness,
                options.stockingRunTendency, options.stockingTension,
                options.stockingAdhesion, options.stockingPullWrinkles);
        float[] liq = ModelLibraryManager.liquidRgba(options.liquidPresetIdx);
        renderer.setStockingLiquid(options.liquidFlow, options.liquidSpread,
                options.liquidViscosity, options.liquidSurfaceTension,
                options.liquidAbsorption, options.liquidEvaporation,
                liq[0], liq[1], liq[2], options.liquidOpacity);
        renderer.setStockingLiquidModes(options.liquidRain, options.liquidSlowMo);
        renderer.setGarmentPeel(options.outerPeel, options.skirtPeel);
        if (save) ModelLibraryManager.saveOptions(this, options);
    }

    private void setInteractSubMode(int sub) {
        interactSubMode = sub;
        if (interactTouchBtn != null) styleSegBtn(interactTouchBtn, sub == INTERACT_SUB_TOUCH);
        if (interactHoldBtn != null) styleSegBtn(interactHoldBtn, sub == INTERACT_SUB_HOLD);
        if (interactPeelBtn != null) styleSegBtn(interactPeelBtn, sub == INTERACT_SUB_PEEL);
        if (interactTearBtn != null) styleSegBtn(interactTearBtn, sub == INTERACT_SUB_TEAR);
        if (interactSplashBtn != null) styleSegBtn(interactSplashBtn, sub == INTERACT_SUB_SPLASH);
        if (sub == INTERACT_SUB_TEAR && !options.stockingOn) {
            options.stockingOn = true;
            if (options.stockingLeft < 0.1f && options.stockingRight < 0.1f) {
                options.stockingLeft = 0.98f;
                options.stockingRight = 0.98f;
            }
            syncStockingToEngine(true);
        }
        if (interactHintLabel != null) {
            if (sub == INTERACT_SUB_HOLD) {
                interactHintLabel.setText("✊ 按住模型任意部位（头发/裙摆/身体/丝袜）不放并拖拽，松手后自然弹性回弹");
            } else if (sub == INTERACT_SUB_PEEL) {
                interactHintLabel.setText("🤏 捏住上衣上滑脱下 · 捏住裙摆/左右腿丝袜下滑脱到任意位置松手即停");
            } else if (sub == INTERACT_SUB_TEAR) {
                interactHintLabel.setText("✂️ 按住双腿丝袜任意位置拖拽拉扯，超过韧性即可精准撕裂抽丝");
            } else if (sub == INTERACT_SUB_SPLASH) {
                interactHintLabel.setText("💧 全模态实时泼水：点触/滑动任意模型表面触发水花飞溅、水珠融合滑落与滴流（空白处可旋转）");
            } else {
                interactHintLabel.setText("✨ 精准 3D 表面轻触：按住头发/裙摆/身体拖动触发实时物理，点击部位触发互动");
            }
        }
        if (sub == INTERACT_SUB_HOLD) showFeedback("✊ 已切换【捏住不放】：指哪捏哪，全形态持续抓握拖拽并实时物理形变（点空白处可旋转）");
        else if (sub == INTERACT_SUB_PEEL) showFeedback("🤏 已切换【手动捏脱】：拖动上衣/裙摆/丝袜可停在任意位置");
        else if (sub == INTERACT_SUB_TEAR) showFeedback("✂️ 已切换【拉扯撕袜】：按住丝袜任意位置拖拽拉扯，超过韧性即精准撕裂（点空白处可旋转）");
        else if (sub == INTERACT_SUB_SPLASH) showFeedback("💧 已切换【全模态泼水】：点触/滑动任意模型（知更鸟/Demo/VRM/PMX）触发水珠融合滑落与 3D 飞溅");
        else showFeedback("✨ 已切换【物理轻触】：精准 3D 表面拾取，拖动触发头发裙摆与身体软体物理");
    }

    private LinearLayout buildInteractMicroBar() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(10), dp(7), dp(10), dp(7));
        box.setBackground(pillBg(0xDD0B1222, 0x55E85D9E, dp(16)));

        interactHintLabel = new TextView(this);
        interactHintLabel.setText("✨ 按住头发/裙摆/身体拖动触发实时物理，点击部位触发互动");
        interactHintLabel.setTextColor(0xFFFFD6EC);
        interactHintLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        addBottomMargin(box, interactHintLabel, dp(6));

        HorizontalScrollView hs = new HorizontalScrollView(this);
        hs.setHorizontalScrollBarEnabled(false);
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);

        interactTouchBtn = makeSegBtn("✨ 轻触", true);
        interactHoldBtn = makeSegBtn("✊ 捏住", false);
        interactPeelBtn = makeSegBtn("🤏 捏脱", false);
        interactTearBtn = makeSegBtn("✂️ 撕袜", false);
        interactSplashBtn = makeSegBtn("💧 泼水", false);
        interactTouchBtn.setOnClickListener(v -> setInteractSubMode(INTERACT_SUB_TOUCH));
        interactHoldBtn.setOnClickListener(v -> setInteractSubMode(INTERACT_SUB_HOLD));
        interactPeelBtn.setOnClickListener(v -> setInteractSubMode(INTERACT_SUB_PEEL));
        interactTearBtn.setOnClickListener(v -> setInteractSubMode(INTERACT_SUB_TEAR));
        interactSplashBtn.setOnClickListener(v -> setInteractSubMode(INTERACT_SUB_SPLASH));

        TextView rstBtn = makeChip("↺ 复原", 0xFF28375E, 0xFFEAF2FF);
        rstBtn.setOnClickListener(v -> {
            options.outerPeel = 0f;
            options.skirtPeel = 0f;
            options.stockingTearPreset = 0;
            if (options.stockingOn) {
                options.stockingLeft = 0.98f;
                options.stockingRight = 0.98f;
            }
            options.hideOuter = false;
            options.hideSkirt = false;
            options.hideShoes = false;
            renderer.resetParts();
            renderer.clearStockingTears();
            renderer.stockingDryAll();
            syncStockingToEngine(true);
            showFeedback("✓ 已复原上衣、裙摆、鞋子与丝袜（含撕裂缝补与烘干）");
        });

        row.addView(interactTouchBtn);
        row.addView(interactHoldBtn);
        row.addView(interactPeelBtn);
        row.addView(interactTearBtn);
        row.addView(interactSplashBtn);
        LinearLayout.LayoutParams gap = new LinearLayout.LayoutParams(dp(4), 1);
        row.addView(new View(this), gap);
        row.addView(rstBtn);
        hs.addView(row);
        box.addView(hs);
        return box;
    }

    private void refreshPoseOverlayAll() {
        if (gizmoOverlay == null) return;
        gizmoOverlay.updateHandles(renderer.getPoseHandles());
        gizmoOverlay.updateGizmoAxes(renderer.getGizmoAxes(lastSelectedHandle));
        int layer = gizmoOverlay.getNodeLayer();
        if (layer == PoseGizmoOverlay.NODE_LAYER_FINGERS) {
            gizmoOverlay.updateDetailHandles(renderer.getDetailHandles(NativeDollEngine.DETAIL_FINGERS));
        } else if (layer == PoseGizmoOverlay.NODE_LAYER_TOES) {
            gizmoOverlay.updateDetailHandles(renderer.getDetailHandles(NativeDollEngine.DETAIL_TOES));
        }
    }

    private void setPoseNodeLayer(int layer, boolean openDetailTab) {
        if (gizmoOverlay == null) return;
        gizmoOverlay.setNodeLayer(layer);
        if (nodeLayerBodyBtn != null) {
            boolean b = (layer == PoseGizmoOverlay.NODE_LAYER_BODY);
            nodeLayerBodyBtn.setBackground(pillBg(b ? 0xFF0EA5E9 : 0xFF1C2942, b ? 0xFFFFFFFF : 0x00000000, dp(12)));
            nodeLayerBodyBtn.setTextColor(b ? 0xFFFFFFFF : 0xFFB8CCE8);
        }
        if (nodeLayerFingerBtn != null) {
            boolean f = (layer == PoseGizmoOverlay.NODE_LAYER_FINGERS);
            nodeLayerFingerBtn.setBackground(pillBg(f ? 0xFF0EA5E9 : 0xFF1C2942, f ? 0xFFFFFFFF : 0x00000000, dp(12)));
            nodeLayerFingerBtn.setTextColor(f ? 0xFFFFFFFF : 0xFFB8CCE8);
        }
        if (nodeLayerToeBtn != null) {
            boolean t = (layer == PoseGizmoOverlay.NODE_LAYER_TOES);
            nodeLayerToeBtn.setBackground(pillBg(t ? 0xFF0EA5E9 : 0xFF1C2942, t ? 0xFFFFFFFF : 0x00000000, dp(12)));
            nodeLayerToeBtn.setTextColor(t ? 0xFFFFFFFF : 0xFFB8CCE8);
        }
        refreshPoseOverlayAll();
        if (layer == PoseGizmoOverlay.NODE_LAYER_FINGERS) {
            poseHintLabel.setText("🖐 全手指10点模式：点击模型上任意手指圆点选中，上下拖弯曲 / 左右拖偏摆");
            if (openDetailTab) {
                detailStudio.setActiveTab(DetailStudioBuilder.TAB_HAND);
                if (activeSheet != SHEET_DETAIL) toggleSheet(SHEET_DETAIL);
                else refreshSheetContent();
            }
        } else if (layer == PoseGizmoOverlay.NODE_LAYER_TOES) {
            poseHintLabel.setText("🦶 全脚趾10点模式：点击模型上任意脚趾圆点选中，上下拖弯曲 / 左右拖张趾");
            if (openDetailTab) {
                detailStudio.setActiveTab(DetailStudioBuilder.TAB_TOE);
                if (activeSheet != SHEET_DETAIL) toggleSheet(SHEET_DETAIL);
                else refreshSheetContent();
            }
        } else {
            updatePoseHint();
        }
    }

    private LinearLayout buildPoseMicroBar() {
        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.VERTICAL);
        bar.setPadding(dp(10), dp(8), dp(10), dp(8));
        bar.setBackground(pillBg(0xD80D1528, 0x66FF9F1C, dp(16)));

        poseHintLabel = new TextView(this);
        poseHintLabel.setTextColor(0xFFFFE082);
        poseHintLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        bar.addView(poseHintLabel);

        HorizontalScrollView hs = new HorizontalScrollView(this);
        hs.setHorizontalScrollBarEnabled(false);
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(0, dp(6), 0, 0);

        nodeLayerBodyBtn = makeChip("🧍 全身", 0xFF0EA5E9, 0xFFFFFFFF);
        nodeLayerBodyBtn.setOnClickListener(v -> setPoseNodeLayer(PoseGizmoOverlay.NODE_LAYER_BODY, false));
        addRightMargin(row, nodeLayerBodyBtn, dp(5));

        nodeLayerFingerBtn = makeChip("🖐 全手指", 0xFF1C2942, 0xFFB8CCE8);
        nodeLayerFingerBtn.setOnClickListener(v -> setPoseNodeLayer(PoseGizmoOverlay.NODE_LAYER_FINGERS, true));
        addRightMargin(row, nodeLayerFingerBtn, dp(5));

        nodeLayerToeBtn = makeChip("🦶 全脚趾", 0xFF1C2942, 0xFFB8CCE8);
        nodeLayerToeBtn.setOnClickListener(v -> setPoseNodeLayer(PoseGizmoOverlay.NODE_LAYER_TOES, true));
        addRightMargin(row, nodeLayerToeBtn, dp(6));

        poseMoveBtn = makeChip("✥ 移动工具", 0xFFD97706, 0xFFFFFFFF);
        poseMoveBtn.setOnClickListener(v -> setPoseToolMode(PoseGizmoOverlay.TOOL_MOVE, true));
        addRightMargin(row, poseMoveBtn, dp(6));

        poseRotateBtn = makeChip("⟳ 旋转工具", 0xFF1C2942, 0xFFB8CCE8);
        poseRotateBtn.setOnClickListener(v -> setPoseToolMode(PoseGizmoOverlay.TOOL_ROTATE, true));
        addRightMargin(row, poseRotateBtn, dp(6));

        posePauseBtn = makeChip("⏸ 冻结动画", 0xFF2B204A, 0xFFEAD9FF);
        posePauseBtn.setOnClickListener(v -> {
            animPaused = !animPaused;
            renderer.setPaused(animPaused);
            posePauseBtn.setText(animPaused ? "▶ 恢复动态" : "⏸ 冻结动画");
        });
        addRightMargin(row, posePauseBtn, dp(6));

        animStudioToggleBtn = makeChip("🎬 帧动画", 0xFF1D4ED8, 0xFFE0F2FE);
        animStudioToggleBtn.setOnClickListener(v -> toggleAnimStudio(!animStudioOpen));
        addRightMargin(row, animStudioToggleBtn, dp(6));

        TextView poseMirrorBtn = makeChip("⇄ 镜像", 0xFF6D28D9, 0xFFF5F3FF);
        poseMirrorBtn.setOnClickListener(v -> {
            renderer.mirrorPose(NativeDollEngine.MIRROR_ALL);
            refreshPoseOverlayAll();
            if (activeSheet == SHEET_DETAIL) refreshSheetContent();
            showFeedback("⇄ 已一键左右镜像全身 / 手指 / 脚趾 / 面部");
        });
        addRightMargin(row, poseMirrorBtn, dp(6));

        TextView poseDetailBtn = makeChip("🎭 精调", 0xFF0284C7, 0xFFE0F2FE);
        poseDetailBtn.setOnClickListener(v -> toggleSheet(SHEET_DETAIL));
        addRightMargin(row, poseDetailBtn, dp(6));

        TextView saveTpl = makeChip("💾 保存模板", 0xFF0F766E, 0xFFD1FAE5);
        saveTpl.setOnClickListener(v -> showSavePoseTemplateDialog());
        addRightMargin(row, saveTpl, dp(6));

        TextView loadTpl = makeChip("📂 调用模板", 0xFF3730A3, 0xFFE0E7FF);
        loadTpl.setOnClickListener(v -> showLoadPoseTemplateDialog());
        addRightMargin(row, loadTpl, dp(6));

        TextView resetPose = makeChip("↺ 还原姿势", 0xFF6B213A, 0xFFFFD6E0);
        resetPose.setOnClickListener(v -> {
            renderer.clearDirectPose();
            refreshPoseOverlayAll();
            if (activeSheet == SHEET_DETAIL) refreshSheetContent();
            showFeedback("↺ 已还原角色自然姿态");
        });
        addRightMargin(row, resetPose, dp(6));

        hs.addView(row);
        bar.addView(hs);
        setPoseToolMode(poseToolMode, false);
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
        if (interactMicroBar != null) {
            interactMicroBar.setVisibility(mode == MODE_INTERACT && hudVisible ? View.VISIBLE : View.GONE);
        }
        uiHandler.removeCallbacks(gizmoRefreshTask);
        uiHandler.removeCallbacks(animRefreshTask);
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
            if (animStudioBar != null) animStudioBar.setVisibility(View.GONE);
            if (interactMicroBar != null) interactMicroBar.setVisibility(View.GONE);
            gizmoOverlay.setShowSkeleton(false);
        } else {
            poseMicroBar.setVisibility(interactMode == MODE_POSE ? View.VISIBLE : View.GONE);
            if (animStudioBar != null) animStudioBar.setVisibility(animStudioOpen ? View.VISIBLE : View.GONE);
            if (animStudioOpen && animPlaying) uiHandler.post(animRefreshTask);
            if (interactMicroBar != null) {
                interactMicroBar.setVisibility(interactMode == MODE_INTERACT ? View.VISIBLE : View.GONE);
            }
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

                if (!ModelLibraryManager.BUILTIN_DEMO_ID.equals(m.id) && !ModelLibraryManager.BUILTIN_ROBIN_ID.equals(m.id)) {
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

            TextView customAnimChip = makeChip("🎬 自制循环帧动画", 0xFF1D4ED8, 0xFFE0F2FE);
            customAnimChip.setOnClickListener(v -> {
                toggleSheet(SHEET_NONE);
                if (interactMode != MODE_POSE) setInteractMode(MODE_POSE);
                toggleAnimStudio(true);
            });
            addRightMargin(ctrl, customAnimChip, dp(6));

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
            sheetTitle.setText("NSFW 脱衣 / 图层显隐 (" + np + " 层)");
            TextView tip = new TextView(this);
            tip.setText("一键脱衣：完整保留原版头/脸/全部头发/光环/双翼/领饰与两只戴手套的手，仅替换干净连续裸体素体。");
            tip.setTextColor(0xFF9AB0D4);
            tip.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
            tip.setPadding(0, 0, 0, dp(6));
            sheetBody.addView(tip);

            HorizontalScrollView undressHs = new HorizontalScrollView(this);
            undressHs.setHorizontalScrollBarEnabled(false);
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
            TextView btnInnerBare = makeChip("脱鞋+裙内裸", 0xFF7A1F4A, 0xFFFFD6E8);
            btnInnerBare.setOnClickListener(v -> applyUndressPreset("inner_bare"));
            addRightMargin(undressRow, btnInnerBare, dp(4));
            TextView btnFull = makeChip("全脱", 0xFF8B1A3A, 0xFFFFFFFF);
            btnFull.setOnClickListener(v -> applyUndressPreset("full"));
            addRightMargin(undressRow, btnFull, dp(4));
            TextView btnRestore = makeChip("还原服装", 0xFF1F6FEB, 0xFFFFFFFF);
            btnRestore.setOnClickListener(v -> restoreAllClothes());
            undressRow.addView(btnRestore);
            undressHs.addView(undressRow);
            addBottomMargin(sheetBody, undressHs, dp(8));

            TextView rstAll = makeActionRowBtn("↺ 恢复全部图层显示", 0xFF1F6FEB);
            rstAll.setOnClickListener(v -> {
                renderer.resetParts();
                options.hideShoes = false;
                options.hideClothes = false;
                options.hideOuter = false;
                options.hideSkirt = false;
                options.innerBare = false;
                options.outerPeel = 0f;
                options.skirtPeel = 0f;
                renderer.setGarmentPeel(0f, 0f);
                ModelLibraryManager.saveOptions(this, options);
                refreshSheetContent();
                showFeedback("✓ 已恢复显示所有模型图层");
            });
            sheetBody.addView(rstAll);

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
                        ModelLibraryManager.saveOptions(this, options);
                    }
                    if (pname != null && (pname.contains("服装") || pname.contains("素体"))) {
                        options.hideClothes = !nextVis;
                        options.hideOuter = options.hideClothes;
                        options.hideSkirt = options.hideClothes;
                        if (options.hideClothes) options.hideShoes = true;
                        ModelLibraryManager.saveOptions(this, options);
                    }
                    if (pname != null && pname.contains("外套")) {
                        options.hideOuter = !nextVis;
                        options.hideClothes = options.hideOuter && options.hideSkirt;
                        ModelLibraryManager.saveOptions(this, options);
                    }
                    if (pname != null && pname.contains("裙子")) {
                        options.hideSkirt = !nextVis;
                        options.hideClothes = options.hideOuter && options.hideSkirt;
                        ModelLibraryManager.saveOptions(this, options);
                    }
                    if (pname != null && pname.contains("内搭打底")) {
                        options.innerBare = !nextVis;
                        if (options.innerBare) {
                            options.hideShoes = true;
                            options.hideOuter = false;
                            options.hideSkirt = false;
                            options.hideClothes = false;
                        }
                        ModelLibraryManager.saveOptions(this, options);
                    }
                    refreshSheetContent();
                });
                row.addView(sw);
                addBottomMargin(sheetBody, row, dp(5));
            }
        } else if (activeSheet == SHEET_STOCKING) {
            sheetTitle.setText("液体 & 丝袜实验室 · 全模态流体物理");

            /* Top Quick Actions (Robin Stockings) */
            LinearLayout topRow = new LinearLayout(this);
            topRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView swBtn = makeGridChip(options.stockingOn ? "● 丝袜已穿戴" : "○ 开启丝袜",
                    options.stockingOn ? 0xFFC7337B : 0xFF233252, 0xFFFFFFFF);
            swBtn.setOnClickListener(v -> {
                options.stockingOn = !options.stockingOn;
                if (options.stockingOn && options.stockingLeft < 0.08f && options.stockingRight < 0.08f) {
                    options.stockingLeft = 0.98f;
                    options.stockingRight = 0.98f;
                }
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback(options.stockingOn ? "🧦 已穿上光学尼龙丝袜" : "已关闭丝袜图层");
            });
            TextView peelBtn = makeGridChip("🤏 进入手动捏脱", 0xFF7B3FE4, 0xFFFFFFFF);
            peelBtn.setOnClickListener(v -> {
                toggleSheet(SHEET_NONE);
                setInteractMode(MODE_INTERACT);
                setInteractSubMode(INTERACT_SUB_PEEL);
            });
            topRow.addView(swBtn);
            topRow.addView(peelBtn);
            addBottomMargin(sheetBody, topRow, dp(6));

            /* Real-Time Tear / Ladder Lab Row */
            LinearLayout tearRow = new LinearLayout(this);
            tearRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView tearModeBtn = makeChip("✂️ 手动撕破", 0xFFD9386A, 0xFFFFFFFF);
            tearModeBtn.setOnClickListener(v -> {
                toggleSheet(SHEET_NONE);
                setInteractMode(MODE_INTERACT);
                setInteractSubMode(INTERACT_SUB_TEAR);
            });
            TextView tearP1 = makeChip("⚡ 轻度战损", 0xFF3A2454, 0xFFFFD6EC);
            tearP1.setOnClickListener(v -> {
                options.stockingOn = true;
                options.stockingTearPreset = 1;
                renderer.presetStockingTears(1);
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback("⚡ 已应用轻度战损撕裂与抽丝");
            });
            TextView tearP2 = makeChip("💥 深度撕裂", 0xFF4A1D3D, 0xFFFFD6EC);
            tearP2.setOnClickListener(v -> {
                options.stockingOn = true;
                options.stockingTearPreset = 2;
                renderer.presetStockingTears(2);
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback("💥 已应用双腿深度撕裂与长抽丝");
            });
            TextView tearFix = makeChip("🧵 缝补复原", 0xFF1A3A52, 0xFFEAF2FF);
            tearFix.setOnClickListener(v -> {
                options.stockingTearPreset = 0;
                renderer.clearStockingTears();
                ModelLibraryManager.saveOptions(this, options);
                refreshSheetContent();
                showFeedback("🧵 已缝补复原全部丝袜撕裂与抽丝");
            });
            HorizontalScrollView tHs = new HorizontalScrollView(this);
            tHs.setHorizontalScrollBarEnabled(false);
            tearRow.addView(tearModeBtn);
            tearRow.addView(tearP1);
            tearRow.addView(tearP2);
            tearRow.addView(tearFix);
            tHs.addView(tearRow);
            addBottomMargin(sheetBody, tHs, dp(8));

            /* Full-Modality Physical Liquid Lab (Robin / Demo / VRM / PMX) */
            addSectionLabel(sheetBody, "💧 全模态流体实验室（全模型适用 · 滞回水珠滑落 · 融合 · 焦散与3D飞溅）");
            HorizontalScrollView wHs = new HorizontalScrollView(this);
            wHs.setHorizontalScrollBarEnabled(false);
            LinearLayout wetRow = new LinearLayout(this);
            wetRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView splashModeBtn = makeChip("💧 手动泼水", 0xFF0E7490, 0xFFFFFFFF);
            splashModeBtn.setOnClickListener(v -> {
                toggleSheet(SHEET_NONE);
                setInteractMode(MODE_INTERACT);
                setInteractSubMode(INTERACT_SUB_SPLASH);
            });
            TextView splashDemoBtn = makeChip("🌊 泼水演示", 0xFF1D4ED8, 0xFFEAF2FF);
            splashDemoBtn.setOnClickListener(v -> {
                syncStockingToEngine(true);
                renderer.stockingSplashDemo();
                showFeedback("🌊 已向模型表面泼洒液体（含水珠滑落融合与 3D 飞溅）");
            });
            TextView rainBtn = makeChip(options.liquidRain ? "🌧 细雨中" : "○ 细雨",
                    options.liquidRain ? 0xFF0369A1 : 0xFF1A2540, 0xFFFFFFFF);
            rainBtn.setOnClickListener(v -> {
                options.liquidRain = !options.liquidRain;
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback(options.liquidRain ? "🌧 已开启连续细雨滴落与挂珠滑流" : "已关闭细雨模式");
            });
            TextView slowBtn = makeChip(options.liquidSlowMo ? "⏱ 慢动作中" : "○ 慢动作",
                    options.liquidSlowMo ? 0xFF6D28D9 : 0xFF1A2540, 0xFFFFFFFF);
            slowBtn.setOnClickListener(v -> {
                options.liquidSlowMo = !options.liquidSlowMo;
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback(options.liquidSlowMo ? "⏱ 已开启 0.25x 液体慢动作观察" : "已恢复 1.0x 正常流速");
            });
            TextView dryBtn = makeChip("💨 一键烘干", 0xFF1F3A52, 0xFFEAF2FF);
            dryBtn.setOnClickListener(v -> {
                options.liquidRain = false;
                renderer.stockingDryAll();
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback("💨 表面液体已完全烘干");
            });
            boolean stayWet = options.liquidEvaporation <= 0.01f;
            TextView stayWetBtn = makeChip(stayWet ? "✓ 保持湿润" : "○ 保持湿润",
                    stayWet ? 0xFF0284C7 : 0xFF1A2540, 0xFFFFFFFF);
            stayWetBtn.setOnClickListener(v -> {
                options.liquidEvaporation = (options.liquidEvaporation <= 0.01f) ? 0.5f : 0.0f;
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback(options.liquidEvaporation <= 0.01f ? "💧 已开启保持湿润（不蒸发）" : "已恢复自动干燥");
            });
            wetRow.addView(splashModeBtn);
            wetRow.addView(splashDemoBtn);
            wetRow.addView(rainBtn);
            wetRow.addView(slowBtn);
            wetRow.addView(dryBtn);
            wetRow.addView(stayWetBtn);
            wHs.addView(wetRow);
            addBottomMargin(sheetBody, wHs, dp(6));

            /* 4 Liquid Material Presets */
            HorizontalScrollView lpHs = new HorizontalScrollView(this);
            lpHs.setHorizontalScrollBarEnabled(false);
            LinearLayout lpRow = new LinearLayout(this);
            lpRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] lpNames = {"清水", "牛奶", "蜂蜜", "玫瑰"};
            int[] lpBgs = {0xFF1E3A5F, 0xFFD8D6CF, 0xFF8C621B, 0xFF8F284C};
            for (int li = 0; li < lpNames.length; li++) {
                final int lIdx = li;
                boolean act = options.liquidPresetIdx == li;
                TextView lc = makeChip((act ? "✓ " : "") + lpNames[li],
                        act ? 0xFF0284C7 : lpBgs[li],
                        (li == 1 && !act) ? 0xFF101828 : 0xFFFFFFFF);
                lc.setOnClickListener(v -> {
                    options.liquidPresetIdx = lIdx;
                    float[] rgba = ModelLibraryManager.liquidRgba(lIdx);
                    options.liquidOpacity = rgba[3];
                    if (lIdx == 0) options.liquidViscosity = 1.3f;
                    else if (lIdx == 1) options.liquidViscosity = 2.8f;
                    else if (lIdx == 2) options.liquidViscosity = 6.8f;
                    else options.liquidViscosity = 1.9f;
                    syncStockingToEngine(true);
                    refreshSheetContent();
                    showFeedback("💧 已切换液体材质：" + lpNames[lIdx]);
                });
                lpRow.addView(lc);
            }
            lpHs.addView(lpRow);
            addBottomMargin(sheetBody, lpHs, dp(6));

            /* Liquid Lab Fine Sliders */
            TextView flowLbl = addSectionLabel(sheetBody, String.format("单次水量：%.1f ml", options.liquidFlow));
            SeekBar flowSb = new SeekBar(this);
            flowSb.setMax(95);
            flowSb.setProgress(Math.max(0, Math.min(95, Math.round((options.liquidFlow - 0.5f) * 2.5f))));
            flowSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.liquidFlow = 0.5f + p * 0.4f;
                    flowLbl.setText(String.format("单次水量：%.1f ml", options.liquidFlow));
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, flowSb, dp(4));

            TextView sprLbl = addSectionLabel(sheetBody, String.format("落点范围：%.1f cm", options.liquidSpread * 100f));
            SeekBar sprSb = new SeekBar(this);
            sprSb.setMax(88);
            sprSb.setProgress(Math.max(0, Math.min(88, Math.round((options.liquidSpread - 0.008f) * 1000f))));
            sprSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.liquidSpread = 0.008f + p * 0.001f;
                    sprLbl.setText(String.format("落点范围：%.1f cm", options.liquidSpread * 100f));
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, sprSb, dp(4));

            TextView visLbl = addSectionLabel(sheetBody, String.format("液体黏度：×%.1f（越高流动与浸透越慢）", options.liquidViscosity));
            SeekBar visSb = new SeekBar(this);
            visSb.setMax(70);
            visSb.setProgress(Math.max(0, Math.min(70, Math.round((options.liquidViscosity - 1.0f) * 10f))));
            visSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.liquidViscosity = 1.0f + p * 0.1f;
                    visLbl.setText(String.format("液体黏度：×%.1f（越高流动与浸透越慢）", options.liquidViscosity));
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, visSb, dp(4));

            TextView stLbl = addSectionLabel(sheetBody, "表面张力：" + Math.round(options.liquidSurfaceTension * 100) + "%（越高液滴越聚拢）");
            SeekBar stSb = new SeekBar(this);
            stSb.setMax(120);
            stSb.setProgress(Math.max(0, Math.min(120, Math.round((options.liquidSurfaceTension - 0.3f) * 100f))));
            stSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.liquidSurfaceTension = 0.3f + p * 0.01f;
                    stLbl.setText("表面张力：" + Math.round(options.liquidSurfaceTension * 100) + "%（越高液滴越聚拢）");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, stSb, dp(4));

            TextView absLbl = addSectionLabel(sheetBody, String.format("浸透速度：×%.1f", options.liquidAbsorption));
            SeekBar absSb = new SeekBar(this);
            absSb.setMax(28);
            absSb.setProgress(Math.max(0, Math.min(28, Math.round((options.liquidAbsorption - 0.2f) * 10f))));
            absSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.liquidAbsorption = 0.2f + p * 0.1f;
                    absLbl.setText(String.format("浸透速度：×%.1f", options.liquidAbsorption));
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, absSb, dp(4));

            TextView evpLbl = addSectionLabel(sheetBody, options.liquidEvaporation <= 0.01f
                    ? "干燥速度：保持湿润" : String.format("干燥速度：×%.1f", options.liquidEvaporation));
            SeekBar evpSb = new SeekBar(this);
            evpSb.setMax(30);
            evpSb.setProgress(Math.max(0, Math.min(30, Math.round(options.liquidEvaporation * 10f))));
            evpSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.liquidEvaporation = p * 0.1f;
                    evpLbl.setText(p == 0 ? "干燥速度：保持湿润" : String.format("干燥速度：×%.1f", options.liquidEvaporation));
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, evpSb, dp(4));

            TextView opqLbl = addSectionLabel(sheetBody, "液体不透明度：" + Math.round(options.liquidOpacity * 100) + "%");
            SeekBar opqSb = new SeekBar(this);
            opqSb.setMax(100);
            opqSb.setProgress(Math.max(0, Math.min(100, Math.round(options.liquidOpacity * 100f))));
            opqSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.liquidOpacity = p / 100f;
                    opqLbl.setText("液体不透明度：" + p + "%");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, opqSb, dp(8));

            /* Quick Wear / Pull-Off Presets */
            HorizontalScrollView qHs = new HorizontalScrollView(this);
            qHs.setHorizontalScrollBarEnabled(false);
            LinearLayout qRow = new LinearLayout(this);
            qRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] qLabels = {"全穿 (100%)", "大腿 (76%)", "过膝 (54%)", "脚踝 (18%)", "全脱 (0%)"};
            float[] qLvls = {0.98f, 0.76f, 0.54f, 0.18f, 0.0f};
            for (int qi = 0; qi < qLabels.length; qi++) {
                final float lvl = qLvls[qi];
                final String ql = qLabels[qi];
                TextView qc = makeChip(ql, 0xFF1A2540, 0xFFEAF2FF);
                qc.setOnClickListener(v -> {
                    options.stockingOn = lvl > 0.01f;
                    options.stockingLeft = lvl;
                    options.stockingRight = lvl;
                    syncStockingToEngine(true);
                    refreshSheetContent();
                    showFeedback("🧦 丝袜停靠位置：" + ql);
                });
                qRow.addView(qc);
            }
            qHs.addView(qRow);
            addBottomMargin(sheetBody, qHs, dp(8));

            /* 6 Color Presets */
            addSectionLabel(sheetBody, "丝袜色系（含黑丝暖丝光 & 掠射增厚）");
            HorizontalScrollView cHs = new HorizontalScrollView(this);
            cHs.setHorizontalScrollBarEnabled(false);
            LinearLayout cRow = new LinearLayout(this);
            cRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] cNames = {"黑丝", "肉丝", "白丝", "灰丝", "咖啡", "紫丝"};
            int[] cBgs = {0xFF1A1A22, 0xFFB88872, 0xFFCDD4E0, 0xFF565B6B, 0xFF5C3E30, 0xFF5B3588};
            for (int ci = 0; ci < cNames.length; ci++) {
                final int cIdx = ci;
                boolean act = options.stockingColorIdx == ci;
                TextView cc = makeChip((act ? "✓ " : "") + cNames[ci],
                        act ? 0xFFC7337B : cBgs[ci],
                        (ci == 2 && !act) ? 0xFF101828 : 0xFFFFFFFF);
                cc.setOnClickListener(v -> {
                    options.stockingOn = true;
                    options.stockingColorIdx = cIdx;
                    syncStockingToEngine(true);
                    refreshSheetContent();
                    showFeedback("🧦 已切换为" + cNames[cIdx]);
                });
                cRow.addView(cc);
            }
            cHs.addView(cRow);
            addBottomMargin(sheetBody, cHs, dp(8));

            /* 4 Weave / Style Presets */
            addSectionLabel(sheetBody, "织物款式");
            HorizontalScrollView sHs = new HorizontalScrollView(this);
            sHs.setHorizontalScrollBarEnabled(false);
            LinearLayout sRow = new LinearLayout(this);
            sRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] sNames = {"连裤丝袜", "过膝蕾丝", "中筒竖纹", "菱形渔网"};
            for (int si = 0; si < sNames.length; si++) {
                final int sIdx = si;
                boolean act = options.stockingStyle == si;
                TextView sc = makeChip((act ? "✓ " : "") + sNames[si],
                        act ? 0xFF1F6FEB : 0xFF1A2540, 0xFFFFFFFF);
                sc.setOnClickListener(v -> {
                    options.stockingOn = true;
                    options.stockingStyle = sIdx;
                    if (sIdx == 1 && options.stockingLeft > 0.80f) {
                        options.stockingLeft = 0.74f;
                        options.stockingRight = 0.74f;
                    } else if (sIdx == 2 && options.stockingLeft > 0.56f) {
                        options.stockingLeft = 0.44f;
                        options.stockingRight = 0.44f;
                    }
                    syncStockingToEngine(true);
                    refreshSheetContent();
                    showFeedback("🧦 已切换款式：" + sNames[sIdx]);
                });
                sRow.addView(sc);
            }
            sHs.addView(sRow);
            addBottomMargin(sheetBody, sHs, dp(8));

            /* Denier Slider */
            int dVal = Math.round(5 + options.stockingDenier * 115);
            TextView dLbl = addSectionLabel(sheetBody, "丹尼尔厚度：" + dVal + "D（越低越透肉，越高越哑光）");
            SeekBar dSb = new SeekBar(this);
            dSb.setMax(100);
            dSb.setProgress(Math.round(options.stockingDenier * 100f));
            dSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.stockingOn = true;
                    options.stockingDenier = p / 100f;
                    dLbl.setText("丹尼尔厚度：" + Math.round(5 + options.stockingDenier * 115) + "D（越低越透肉，越高越哑光）");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, dSb, dp(8));

            /* v2 Stocking Physics Lab Parameters (1:1 fabric-tear.vercel.app) */
            addSectionLabel(sheetBody, "v2 丝袜物理参数（实时影响拉扯帐篷、回弹与撕裂）");
            LinearLayout physRow = new LinearLayout(this);
            physRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView wrkBtn = makeGridChip(options.stockingPullWrinkles ? "✓ 拉扯褶皱：开" : "○ 拉扯褶皱：关",
                    options.stockingPullWrinkles ? 0xFF2B6CB0 : 0xFF233252, 0xFFFFFFFF);
            wrkBtn.setOnClickListener(v -> {
                options.stockingPullWrinkles = !options.stockingPullWrinkles;
                syncStockingToEngine(true);
                refreshSheetContent();
            });
            physRow.addView(wrkBtn);
            TextView rstPhysBtn = makeGridChip("恢复默认物理", 0xFF2A3B5E, 0xFFE2E8F0);
            rstPhysBtn.setOnClickListener(v -> {
                options.stockingStiffness = 0.50f;
                options.stockingToughness = 0.50f;
                options.stockingRunTendency = 1.00f;
                options.stockingTension = 1.00f;
                options.stockingAdhesion = 0.12f;
                options.stockingPullWrinkles = true;
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback("已重置 v2 丝袜物理参数为默认");
            });
            LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            rlp.leftMargin = dp(8);
            physRow.addView(rstPhysBtn, rlp);
            addBottomMargin(sheetBody, physRow, dp(8));

            TextView stfLbl = addSectionLabel(sheetBody, "弹性回复：" + Math.round(options.stockingStiffness * 100) + "%");
            SeekBar stfSb = new SeekBar(this);
            stfSb.setMax(100);
            stfSb.setProgress(Math.round(options.stockingStiffness * 100f));
            stfSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.stockingStiffness = p / 100f;
                    stfLbl.setText("弹性回复：" + p + "%");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, stfSb, dp(4));

            TextView tghLbl = addSectionLabel(sheetBody, "韧性极限：" + Math.round(options.stockingToughness * 100) + "%（越低越易撕破）");
            SeekBar tghSb = new SeekBar(this);
            tghSb.setMax(100);
            tghSb.setProgress(Math.round(options.stockingToughness * 100f));
            tghSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.stockingToughness = p / 100f;
                    tghLbl.setText("韧性极限：" + p + "%（越低越易撕破）");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, tghSb, dp(4));

            TextView runLbl = addSectionLabel(sheetBody, "脱丝倾向：" + Math.round(options.stockingRunTendency * 100) + "%");
            SeekBar runSb = new SeekBar(this);
            runSb.setMax(200);
            runSb.setProgress(Math.round(options.stockingRunTendency * 100f));
            runSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.stockingRunTendency = p / 100f;
                    runLbl.setText("脱丝倾向：" + p + "%");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, runSb, dp(4));

            TextView tenLbl = addSectionLabel(sheetBody, "预张力：" + Math.round(options.stockingTension * 100) + "%");
            SeekBar tenSb = new SeekBar(this);
            tenSb.setMax(200);
            tenSb.setProgress(Math.round(options.stockingTension * 100f));
            tenSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.stockingTension = p / 100f;
                    tenLbl.setText("预张力：" + p + "%");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, tenSb, dp(4));

            TextView adhLbl = addSectionLabel(sheetBody, "皮肤贴合度：" + Math.round(options.stockingAdhesion * 100) + "%");
            SeekBar adhSb = new SeekBar(this);
            adhSb.setMax(100);
            adhSb.setProgress(Math.round(options.stockingAdhesion * 100f));
            adhSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.stockingAdhesion = p / 100f;
                    adhLbl.setText("皮肤贴合度：" + p + "%");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, adhSb, dp(8));

            /* Left & Right Independent Stop-Height Sliders */
            TextView lLbl = addSectionLabel(sheetBody, "左腿停靠高度：" + Math.round(options.stockingLeft * 100) + "%（可停在腿部任意位置）");
            SeekBar lSb = new SeekBar(this);
            lSb.setMax(100);
            lSb.setProgress(Math.round(options.stockingLeft * 100f));
            lSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.stockingOn = true;
                    options.stockingLeft = p / 100f;
                    lLbl.setText("左腿停靠高度：" + p + "%（可停在腿部任意位置）");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, lSb, dp(6));

            TextView rLbl = addSectionLabel(sheetBody, "右腿停靠高度：" + Math.round(options.stockingRight * 100) + "%（可停在腿部任意位置）");
            SeekBar rSb = new SeekBar(this);
            rSb.setMax(100);
            rSb.setProgress(Math.round(options.stockingRight * 100f));
            rSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.stockingOn = true;
                    options.stockingRight = p / 100f;
                    rLbl.setText("右腿停靠高度：" + p + "%（可停在腿部任意位置）");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, rSb, dp(8));

            /* Garment Continuous Peel Progress Sliders */
            TextView oLbl = addSectionLabel(sheetBody, "上衣手动脱下进度：" + Math.round(options.outerPeel * 100) + "%（支持半脱悬停）");
            SeekBar oSb = new SeekBar(this);
            oSb.setMax(100);
            oSb.setProgress(Math.round(options.outerPeel * 100f));
            oSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.outerPeel = p / 100f;
                    oLbl.setText("上衣手动脱下进度：" + p + "%（支持半脱悬停）");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, oSb, dp(6));

            TextView kLbl = addSectionLabel(sheetBody, "裙摆手动脱下进度：" + Math.round(options.skirtPeel * 100) + "%（支持半脱悬停）");
            SeekBar kSb = new SeekBar(this);
            kSb.setMax(100);
            kSb.setProgress(Math.round(options.skirtPeel * 100f));
            kSb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                    if (!fromUser) return;
                    options.skirtPeel = p / 100f;
                    kLbl.setText("裙摆手动脱下进度：" + p + "%（支持半脱悬停）");
                    syncStockingToEngine(false);
                }
                @Override public void onStartTrackingTouch(SeekBar sb) {}
                @Override public void onStopTrackingTouch(SeekBar sb) { syncStockingToEngine(true); }
            });
            addBottomMargin(sheetBody, kSb, dp(8));

            TextView rstWear = makeActionRowBtn("↺ 复原全部穿戴（丝袜100% · 上衣/裙摆归位）", 0xFF1F6FEB);
            rstWear.setOnClickListener(v -> {
                options.outerPeel = 0f;
                options.skirtPeel = 0f;
                options.stockingLeft = 0.98f;
                options.stockingRight = 0.98f;
                options.hideOuter = false;
                options.hideSkirt = false;
                options.hideShoes = false;
                renderer.resetParts();
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback("✓ 已复原全部服装与丝袜状态");
            });
            sheetBody.addView(rstWear);
        } else if (activeSheet == SHEET_DETAIL) {
            sheetTitle.setText("🎭 面部 · 🖐 手指 · 🦶 脚趾 精调工坊");
            detailStudio.build(this, sheetBody, renderer, new DetailStudioBuilder.HostCallback() {
                @Override public void onFeedback(String msg) { showFeedback(msg); }
                @Override public void onPoseMutated() {
                    refreshPoseOverlayAll();
                }
                @Override public void onRefreshSheet() {
                    int tab = detailStudio.getActiveTab();
                    if (interactMode == MODE_POSE && gizmoOverlay != null) {
                        if (tab == DetailStudioBuilder.TAB_HAND) setPoseNodeLayer(PoseGizmoOverlay.NODE_LAYER_FINGERS, false);
                        else if (tab == DetailStudioBuilder.TAB_TOE) setPoseNodeLayer(PoseGizmoOverlay.NODE_LAYER_TOES, false);
                        else setPoseNodeLayer(PoseGizmoOverlay.NODE_LAYER_BODY, false);
                    }
                    refreshSheetContent();
                }
            });
        } else if (activeSheet == SHEET_SETTINGS) {
            sheetTitle.setText("镜头 · 2K 画质 · 壁纸同步");

            /* Primary CTA: Root Full Home + Lockscreen Direct Apply (bypasses Honor MagicOS picker restrictions) */
            TextView wpRootBtn = makeActionRowBtn("⚡ Root 一键全桌面 + 锁屏直设 (绕过荣耀限制)", 0xFF0FA968);
            wpRootBtn.setOnClickListener(v -> applyRootFullWallpaper());
            sheetBody.addView(wpRootBtn);

            /* Repair CTA: Clear stale FLAG_LOCK static wallpaper & MagicOS blur cache residue */
            TextView repairLockBtn = makeActionRowBtn("🧹 修复/清除锁屏残留底图 (消除旧静态图缓存)", 0xFF8C4A1C);
            repairLockBtn.setOnClickListener(v -> confirmAndRepairLockStaticResidue());
            sheetBody.addView(repairLockBtn);

            LinearLayout wpSubRow = new LinearLayout(this);
            wpSubRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView sysPickBtn = makeGridChip("📱 系统预览", 0xFF162440, 0xFFDCEBFF);
            sysPickBtn.setOnClickListener(v -> launchLiveWallpaperPicker());
            TextView diagBtn = makeGridChip("🔧 Root诊断", 0xFF2A2618, 0xFFFFE4A8);
            diagBtn.setOnClickListener(v -> showRootWallpaperDiagnostics());
            LinearLayout.LayoutParams lp1 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            lp1.rightMargin = dp(5);
            LinearLayout.LayoutParams lp2 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            wpSubRow.addView(sysPickBtn, lp1);
            wpSubRow.addView(diagBtn, lp2);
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
            addSettingToggleRow(
                    "👁 前摄眼动头动: " + (eyeTrackEnabled ? "开" : "关"), this::toggleEyeTracking,
                    "👁 视线回正", () -> { if (renderer != null) renderer.setLook(0f, 0f); showFeedback("👁 眼神与头部已回正"); }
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
            draggingAxis = PoseGizmoOverlay.AXIS_FREE;
            draggingDetailNode = -1;
            stockingGrabLeg = 0;
            modelHoldZone = 0;
            splashHitLeg = 0;
            if (interactMode == MODE_INTERACT && interactSubMode == INTERACT_SUB_TEAR) {
                stockingGrabLeg = renderer.stockingGrabBegin(downX / vw, downY / vh);
                if (stockingGrabLeg != 0) {
                    gizmoOverlay.showTouchRipple(downX, downY);
                }
            } else if (interactMode == MODE_INTERACT && interactSubMode == INTERACT_SUB_SPLASH) {
                splashHitLeg = renderer.stockingSplashAt(downX / vw, downY / vh);
                if (splashHitLeg != 0) {
                    lastSplashMs = System.currentTimeMillis();
                    gizmoOverlay.showTouchRipple(downX, downY);
                    v.performHapticFeedback(android.view.HapticFeedbackConstants.CLOCK_TICK);
                }
            } else if (interactMode == MODE_INTERACT && interactSubMode == INTERACT_SUB_HOLD) {
                modelHoldZone = renderer.holdBegin(downX / vw, downY / vh);
                if (modelHoldZone != 0) {
                    gizmoOverlay.showTouchRipple(downX, downY);
                    v.performHapticFeedback(android.view.HapticFeedbackConstants.CLOCK_TICK);
                }
            }

            if (interactMode == MODE_POSE && gizmoOverlay.getNodeLayer() != PoseGizmoOverlay.NODE_LAYER_BODY) {
                int dHit = gizmoOverlay.hitTestDetailNode(downX, downY, 26f);
                if (dHit >= 0) {
                    draggingDetailNode = dHit;
                    gizmoOverlay.setSelectedDetailNode(dHit);
                    int side = (dHit < 5) ? NativeDollEngine.SIDE_LEFT : NativeDollEngine.SIDE_RIGHT;
                    if (gizmoOverlay.getNodeLayer() == PoseGizmoOverlay.NODE_LAYER_FINGERS) {
                        int fIdx = dHit % 5;
                        detailStudio.selectHandFinger(side, fIdx);
                        poseHintLabel.setText("🖐 已选【" + PoseGizmoOverlay.FINGER_NAMES[dHit] + "】| 上下拖弯曲 · 左右拖偏摆");
                    } else {
                        detailStudio.selectToeSide(side);
                        poseHintLabel.setText("🦶 已选【" + PoseGizmoOverlay.TOE_NAMES[dHit] + "】| 上下拖弯曲 · 左右拖张趾");
                    }
                    if (activeSheet == SHEET_DETAIL) refreshSheetContent();
                }
            } else if (interactMode == MODE_POSE) {
                /* Priority 1: Check 3D XYZ Gizmo axes on currently selected node */
                int hitAxis = gizmoOverlay.hitTestGizmoAxis(downX, downY);
                if (hitAxis != PoseGizmoOverlay.AXIS_FREE) {
                    draggingHandle = lastSelectedHandle;
                    draggingAxis = hitAxis;
                    gizmoOverlay.setDragState(true, hitAxis);
                    String axName = (hitAxis == PoseGizmoOverlay.AXIS_X) ? "X轴(红)"
                            : (hitAxis == PoseGizmoOverlay.AXIS_Y ? "Y轴(绿)" : "Z轴(蓝)");
                    String modeStr = (poseToolMode == PoseGizmoOverlay.TOOL_MOVE) ? "移动" : "旋转";
                    poseHintLabel.setText("🎯 正在沿 " + axName + " " + modeStr + "【"
                            + PoseGizmoOverlay.HANDLE_NAMES[lastSelectedHandle] + "】");
                } else {
                    /* Priority 2: Check all 21 anatomical joint nodes */
                    int hit = gizmoOverlay.hitTestHandle(downX, downY, 26f);
                    if (hit >= 0) {
                        draggingHandle = hit;
                        draggingAxis = PoseGizmoOverlay.AXIS_FREE;
                        lastSelectedHandle = hit;
                        gizmoOverlay.setSelectedHandle(hit);
                        gizmoOverlay.setDragState(true, PoseGizmoOverlay.AXIS_FREE);
                        gizmoOverlay.updateGizmoAxes(renderer.getGizmoAxes(hit));
                        updatePoseHint();
                    }
                }
            }
        } else if (act == MotionEvent.ACTION_POINTER_DOWN && cnt >= 2) {
            if (stockingGrabLeg != 0) {
                renderer.stockingGrabEnd();
                stockingGrabLeg = 0;
            }
            if (modelHoldZone != 0) {
                renderer.holdEnd();
                modelHoldZone = 0;
            }
            splashHitLeg = 0;
            draggingHandle = -1;
            draggingAxis = PoseGizmoOverlay.AXIS_FREE;
            draggingDetailNode = -1;
            gizmoOverlay.setDragState(false, PoseGizmoOverlay.AXIS_FREE);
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

                if (interactMode == MODE_POSE && draggingDetailNode >= 0) {
                    int side = (draggingDetailNode < 5) ? NativeDollEngine.SIDE_LEFT : NativeDollEngine.SIDE_RIGHT;
                    if (gizmoOverlay.getNodeLayer() == PoseGizmoOverlay.NODE_LAYER_FINGERS) {
                        int fIdx = draggingDetailNode % 5;
                        float[] hs = renderer.getHandState(side);
                        float curl = Math.max(-0.35f, Math.min(1.0f, hs[fIdx] + dy * 0.0055f));
                        float spread = Math.max(-1.0f, Math.min(1.0f, hs[5 + fIdx] + dx * 0.0055f));
                        renderer.setFinger(side, fIdx, curl, spread);
                    } else {
                        float[] ts = renderer.getToeState(side);
                        float curl = ts[0], spread = ts[1], big = ts[2], ball = ts[3];
                        if (draggingDetailNode % 5 == 0) {
                            big = Math.max(-1.0f, Math.min(1.0f, big + dy * 0.006f));
                        } else {
                            curl = Math.max(-1.0f, Math.min(1.0f, curl + dy * 0.006f));
                        }
                        spread = Math.max(-1.0f, Math.min(1.0f, spread + dx * 0.005f));
                        renderer.setToe(side, curl, spread, big, ball);
                    }
                    refreshPoseOverlayAll();
                } else if (interactMode == MODE_POSE && draggingHandle >= 0) {
                    /* Direct 3D On-Model Dual-Mode Move/Rotate + XYZ Axis Constrained Transform */
                    renderer.transformHandle(draggingHandle, poseToolMode, draggingAxis, nx, ny, dx, dy);
                    refreshPoseOverlayAll();
                } else if (interactMode == MODE_INTERACT) {
                    if (interactSubMode == INTERACT_SUB_HOLD) {
                        if (modelHoldZone != 0) {
                            renderer.holdMove(nx, ny);
                        } else {
                            renderer.orbit(dx, dy);
                        }
                    } else if (interactSubMode == INTERACT_SUB_SPLASH) {
                        if (splashHitLeg != 0) {
                            long now = System.currentTimeMillis();
                            if (now - lastSplashMs >= 95L) {
                                int hit = renderer.stockingSplashAt(nx, ny);
                                if (hit != 0) {
                                    lastSplashMs = now;
                                    gizmoOverlay.showTouchRipple(e.getX(), e.getY());
                                }
                            }
                        } else {
                            renderer.orbit(dx, dy);
                        }
                    } else if (interactSubMode == INTERACT_SUB_TEAR) {
                        if (stockingGrabLeg != 0) {
                            int res = renderer.stockingGrabMove(nx, ny);
                            if (res == 2) {
                                gizmoOverlay.showTouchRipple(e.getX(), e.getY());
                                v.performHapticFeedback(android.view.HapticFeedbackConstants.CLOCK_TICK);
                                int tc = renderer.getStockingTearCount();
                                showFeedback((stockingGrabLeg == 1 ? "✂️ 精准撕裂左腿" : "✂️ 精准撕裂右腿") + "（共 " + tc + " 处破洞/抽丝）");
                            }
                        } else {
                            renderer.orbit(dx, dy);
                        }
                    } else if (interactSubMode == INTERACT_SUB_PEEL) {
                        /* Continuous Pinch-and-Peel for Top, Skirt, Left/Right Stockings, Shoes */
                        int zone = renderer.peelDrag(nx, ny, dx, dy);
                        if (zone != 0) {
                            gizmoOverlay.showTouchRipple(e.getX(), e.getY());
                            float[] st = renderer.getStocking();
                            float[] gp = renderer.getGarmentPeel();
                            if (st != null && st.length >= 8) {
                                options.stockingOn = st[0] > 0.5f;
                                options.stockingLeft = st[6];
                                options.stockingRight = st[7];
                            }
                            if (gp != null && gp.length >= 2) {
                                options.outerPeel = gp[0];
                                options.skirtPeel = gp[1];
                            }
                            if (zone == 3) showFeedback("🧦 左腿丝袜 " + Math.round(options.stockingLeft * 100) + "%（松手即停）");
                            else if (zone == 4) showFeedback("🧦 右腿丝袜 " + Math.round(options.stockingRight * 100) + "%（松手即停）");
                        }
                    } else {
                        /* Direct Real-Time Cloth / Hair / Skirt / Body Physical Grab! */
                        int hit = renderer.grabDrag(nx, ny, dx, dy);
                        if (hit != 0) gizmoOverlay.showTouchRipple(e.getX(), e.getY());
                    }
                    renderer.setLook((nx * 2f - 1f) * 0.72f, -(ny * 2f - 1f) * 0.52f);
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
            if (stockingGrabLeg != 0) {
                renderer.stockingGrabEnd();
                stockingGrabLeg = 0;
                return true;
            }
            if (modelHoldZone != 0) {
                renderer.holdEnd();
                modelHoldZone = 0;
                return true;
            }
            if (draggingDetailNode >= 0) {
                draggingDetailNode = -1;
                refreshPoseOverlayAll();
                if (activeSheet == SHEET_DETAIL) refreshSheetContent();
                return true;
            }
            /* Keep eye gaze on last touched point briefly (auto-relaxes smoothly in engine after 2.5s) */
            if (draggingHandle >= 0) {
                int releasedHandle = draggingHandle;
                int releasedAxis = draggingAxis;
                draggingHandle = -1;
                draggingAxis = PoseGizmoOverlay.AXIS_FREE;
                gizmoOverlay.setDragState(false, PoseGizmoOverlay.AXIS_FREE);

                /* Double-tap on a node center toggles between Move and Rotate tool! */
                long durUp = System.currentTimeMillis() - downTimeMs;
                if (!movedMuch && durUp < 280L && releasedAxis == PoseGizmoOverlay.AXIS_FREE) {
                    long now = System.currentTimeMillis();
                    if (lastNodeTapHandle == releasedHandle && (now - lastNodeTapMs) < 360L) {
                        int nextMode = (poseToolMode == PoseGizmoOverlay.TOOL_MOVE)
                                ? PoseGizmoOverlay.TOOL_ROTATE : PoseGizmoOverlay.TOOL_MOVE;
                        setPoseToolMode(nextMode, true);
                        lastNodeTapHandle = -1;
                        lastNodeTapMs = 0L;
                    } else {
                        lastNodeTapHandle = releasedHandle;
                        lastNodeTapMs = now;
                        updatePoseHint();
                    }
                } else {
                    updatePoseHint();
                }
                return true;
            }
            if (interactMode == MODE_INTERACT && interactSubMode == INTERACT_SUB_PEEL && movedMuch) {
                ModelLibraryManager.saveOptions(this, options);
            }
            long dur = System.currentTimeMillis() - downTimeMs;
            if (!movedMuch && dur < 250L && interactMode != MODE_POSE) {
                long now = System.currentTimeMillis();
                if (interactMode == MODE_CAMERA) {
                    /* Finger-follow eye tracking: single tap makes character look right at your finger! */
                    float tapNx = e.getX() / vw;
                    float tapNy = e.getY() / vh;
                    float lx = (tapNx * 2f - 1f) * 0.72f;
                    float ly = -(tapNy * 2f - 1f) * 0.52f;
                    renderer.setLook(lx, ly);
                    if (!eyeTrackEnabled && gizmoOverlay != null) {
                        gizmoOverlay.setGazeIndicator(true, true, tapNx, tapNy, "👁 看这里", 1400L);
                    }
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
        renderer.requestCaptureBitmap(snap -> ioExec.execute(() -> {
            RootWallpaperApplier.Result res = RootWallpaperApplier.applyFullHomeAndLock(
                    getApplicationContext(), snap, false);
            if (snap != null && !snap.isRecycled()) snap.recycle();
            runOnUiThread(() -> {
                showFeedback(res.summary);
                Toast.makeText(this, res.summary, Toast.LENGTH_LONG).show();
                if (!res.rootAvailable) {
                    launchLiveWallpaperPicker();
                } else if (!res.lockLiveApplied && res.detailLog != null && !res.detailLog.isEmpty()) {
                    showRootApplyLog(res.detailLog);
                }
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

    private void confirmAndRepairLockStaticResidue() {
        new AlertDialog.Builder(this)
                .setTitle("修复/清除锁屏残留底图")
                .setMessage("将清除早期版本残留的 FLAG_LOCK 静态锁屏底图与荣耀模糊缓存，并在已获 Root 时自动刷新 SystemUI（不重启手机、不掉临时 Root）。\n\n确认执行？")
                .setPositiveButton("立即修复", (d, w) -> {
                    showFeedback("🧹 正在清除锁屏残留静态底图与模糊缓存...");
                    ioExec.execute(() -> {
                        RootWallpaperApplier.RepairResult res =
                                RootWallpaperApplier.repairAndClearLockStaticWallpaper(getApplicationContext());
                        runOnUiThread(() -> {
                            showFeedback(res.summary);
                            Toast.makeText(this, res.summary, Toast.LENGTH_LONG).show();
                        });
                    });
                })
                .setNegativeButton("取消", null)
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
        if (requestCode == REQ_IMPORT_ADANIM && resultCode == RESULT_OK && data != null) {
            final Uri uri = data.getData();
            if (uri != null) {
                ioExec.execute(() -> {
                    try {
                        String json = CustomAnimStorage.readUriUtf8(this, uri);
                        if (json != null && !json.isEmpty()) {
                            String savedName = CustomAnimStorage.saveAnim(this, "import_" + (System.currentTimeMillis() / 1000L), json);
                            runOnUiThread(() -> {
                                boolean ok = renderer.animLoadJson(json);
                                if (ok) {
                                    animPlaying = true;
                                    if (!animStudioOpen) toggleAnimStudio(true);
                                    refreshAnimStudioUi(true);
                                    uiHandler.removeCallbacks(animRefreshTask);
                                    uiHandler.post(animRefreshTask);
                                    showFeedback("🎬 已导入并循环播放: " + savedName);
                                } else {
                                    Toast.makeText(this, "无效的 .adanim 动画文件", Toast.LENGTH_SHORT).show();
                                }
                            });
                        }
                    } catch (Exception e) {
                        runOnUiThread(() -> Toast.makeText(this, "读取动画失败: " + e.getMessage(), Toast.LENGTH_SHORT).show());
                    }
                });
            }
            return;
        }
        if (requestCode == REQ_EXPORT_ADANIM && resultCode == RESULT_OK && data != null) {
            final Uri uri = data.getData();
            final String exportJson = pendingExportAnimJson;
            pendingExportAnimJson = null;
            if (uri != null && exportJson != null) {
                ioExec.execute(() -> {
                    try {
                        CustomAnimStorage.writeUriUtf8(this, uri, exportJson);
                        runOnUiThread(() -> showFeedback("📤 已导出 .adanim 动画文件"));
                    } catch (Exception e) {
                        runOnUiThread(() -> Toast.makeText(this, "导出失败: " + e.getMessage(), Toast.LENGTH_SHORT).show());
                    }
                });
            }
            return;
        }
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
        if (eyeTrackEnabled && eyeTracker != null && !eyeTracker.isRunning()) {
            eyeTracker.start();
        }
        super.onResume();
        if (glView != null) glView.onResume();
        if (interactMode == MODE_POSE && hudVisible) uiHandler.post(gizmoRefreshTask);
        if (animStudioOpen && animPlaying && hudVisible) uiHandler.post(animRefreshTask);
        if (options.gyroOn && sensorManager != null && gravitySensor != null) {
            sensorManager.registerListener(this, gravitySensor, SensorManager.SENSOR_DELAY_GAME);
        }
    }

    @Override
    protected void onPause() {
        if (eyeTracker != null && eyeTracker.isRunning()) eyeTracker.stop();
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
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        tv.setSingleLine(true);
        tv.setGravity(Gravity.CENTER);
        tv.setPadding(dp(3), dp(10), dp(3), dp(10));
        tv.setBackground(pillBg(bg, 0x33FFFFFF, dp(13)));
        tv.setOnClickListener(v -> onClick.run());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        lp.leftMargin = dp(2); lp.rightMargin = dp(2);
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

    private TextView addSectionLabel(LinearLayout col, String text) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(0xFFB5C7E8);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        addBottomMargin(col, tv, dp(4));
        return tv;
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
        boolean isRobinPack = (n > 4 && renderer.getPartName(n - 5) != null && renderer.getPartName(n - 5).contains("鞋")
                && renderer.getPartName(n - 1) != null && renderer.getPartName(n - 1).contains("内搭打底"));
        int hidden = 0;
        int loopLimit = isRobinPack ? (n - 5) : n;
        for (int i = 0; i < loopLimit; i++) {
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
            options.hideClothes = true;
            options.hideOuter = true;
            options.hideSkirt = true;
            options.innerBare = false;
            if (renderer.getPartCount() > 4) {
                renderer.setPartVisible(renderer.getPartCount() - 5, false);
                renderer.setPartVisible(renderer.getPartCount() - 4, false);
                renderer.setPartVisible(renderer.getPartCount() - 3, false);
                renderer.setPartVisible(renderer.getPartCount() - 2, false);
                renderer.setPartVisible(renderer.getPartCount() - 1, true);
            }
            ModelLibraryManager.saveOptions(this, options);
            showFeedback("已切换裸体素体：原版头/饰件/双手手套完整保留（同步至动态壁纸）");
        } else if ("shoes".equals(preset)) {
            options.hideShoes = true;
            options.innerBare = false;
            if (renderer.getPartCount() > 4) {
                renderer.setPartVisible(renderer.getPartCount() - 1, true);
                renderer.setPartVisible(renderer.getPartCount() - 5, false);
            }
            ModelLibraryManager.saveOptions(this, options);
            showFeedback("✓ 已脱鞋露出双足（同步至动态壁纸）");
        } else if ("outer".equals(preset)) {
            options.hideOuter = true;
            if (renderer.getPartCount() > 4) {
                renderer.setPartVisible(renderer.getPartCount() - 3, false);
            }
            ModelLibraryManager.saveOptions(this, options);
            showFeedback("已隐藏外套图层（同步至动态壁纸）");
        } else if ("skirt".equals(preset)) {
            options.hideSkirt = true;
            if (renderer.getPartCount() > 4) {
                renderer.setPartVisible(renderer.getPartCount() - 2, false);
            }
            ModelLibraryManager.saveOptions(this, options);
            showFeedback("已脱下裙摆，保留原版高腰裙腰遮住腰口（全脱才是完整素体）");
        } else if ("inner_bare".equals(preset)) {
            options.hideShoes = true;
            options.hideClothes = false;
            options.hideOuter = false;
            options.hideSkirt = false;
            options.innerBare = true;
            if (renderer.getPartCount() > 4) {
                renderer.setPartVisible(renderer.getPartCount() - 3, true);
                renderer.setPartVisible(renderer.getPartCount() - 2, true);
                renderer.setPartVisible(renderer.getPartCount() - 5, false);
                renderer.setPartVisible(renderer.getPartCount() - 1, false);
            }
            ModelLibraryManager.saveOptions(this, options);
            showFeedback("✓ 已切换脱鞋+裙内裸体（外衣与裙摆保留，同步至动态壁纸）");
        } else {
            showFeedback("已隐藏 " + hidden + " 层相关服装");
        }
        if (activeSheet == SHEET_PARTS) refreshSheetContent();
    }

    private void restoreAllClothes() {
        renderer.resetParts();
        options.hideShoes = false;
        options.hideClothes = false;
        options.hideOuter = false;
        options.hideSkirt = false;
        options.innerBare = false;
        ModelLibraryManager.saveOptions(this, options);
        showFeedback("已还原全部服装与鞋子");
        if (activeSheet == SHEET_PARTS) refreshSheetContent();
    }


    /* ------------------------------------------------------------------ */
    /* Direct Pose Template Save & One-Tap Load (SharedPreferences JSON)  */
    /* ------------------------------------------------------------------ */
    private static final String POSE_TPL_PREFS = "anydoll_pose_templates";
    private static final String POSE_TPL_KEY   = "templates_json";

    private org.json.JSONObject loadPoseTemplatesJson() {
        try {
            String raw = getSharedPreferences(POSE_TPL_PREFS, MODE_PRIVATE).getString(POSE_TPL_KEY, "{}");
            return new org.json.JSONObject(raw == null || raw.isEmpty() ? "{}" : raw);
        } catch (Exception ex) {
            return new org.json.JSONObject();
        }
    }

    private void savePoseTemplatesJson(org.json.JSONObject obj) {
        getSharedPreferences(POSE_TPL_PREFS, MODE_PRIVATE).edit()
                .putString(POSE_TPL_KEY, obj.toString()).apply();
    }

    private void showSavePoseTemplateDialog() {
        float[] data = renderer != null ? renderer.exportPose() : null;
        if (data == null || data.length < 5) {
            showFeedback("⚠ 当前没有可保存的摆拍姿势");
            return;
        }
        org.json.JSONObject all = loadPoseTemplatesJson();
        final android.widget.EditText input = new android.widget.EditText(this);
        input.setSingleLine(true);
        input.setText("动作模板 " + (all.length() + 1));
        input.setSelectAllOnFocus(true);

        new android.app.AlertDialog.Builder(this)
                .setTitle("保存当前动作模板")
                .setView(input)
                .setPositiveButton("保存", (dlg, which) -> {
                    String name = input.getText().toString().trim();
                    if (name.isEmpty()) name = "动作模板 " + (all.length() + 1);
                    try {
                        org.json.JSONArray arr = new org.json.JSONArray();
                        for (float v : data) arr.put((double) v);
                        all.put(name, arr);
                        savePoseTemplatesJson(all);
                        showFeedback("💾 已保存模板: " + name);
                    } catch (Exception ex) {
                        showFeedback("⚠ 保存失败");
                    }
                })
                .setNegativeButton("取消", null)
                .show();
    }

    private void showLoadPoseTemplateDialog() {
        org.json.JSONObject all = loadPoseTemplatesJson();
        java.util.List<String> names = new java.util.ArrayList<>();
        java.util.Iterator<String> it = all.keys();
        while (it.hasNext()) names.add(it.next());
        if (names.isEmpty()) {
            showFeedback("📂 暂无已保存的动作模板");
            return;
        }
        String[] items = names.toArray(new String[0]);
        new android.app.AlertDialog.Builder(this)
                .setTitle("一键调用动作模板（点击启用）")
                .setItems(items, (dlg, which) -> {
                    String name = items[which];
                    try {
                        org.json.JSONArray arr = all.getJSONArray(name);
                        float[] data = new float[arr.length()];
                        for (int i = 0; i < arr.length(); i++) data[i] = (float) arr.getDouble(i);
                        if (renderer.importPose(data)) {
                            refreshPoseOverlayAll();
                            showFeedback("✨ 已启用模板: " + name);
                        } else {
                            showFeedback("⚠ 模板与当前模型不匹配");
                        }
                    } catch (Exception ex) {
                        showFeedback("⚠ 读取模板失败");
                    }
                })
                .setNeutralButton("清空全部", (dlg, which) -> {
                    savePoseTemplatesJson(new org.json.JSONObject());
                    showFeedback("🗑 已清空全部模板");
                })
                .setNegativeButton("关闭", null)
                .show();
    }

    private void toggleEyeTracking() {
        if (eyeTrackEnabled) {
            eyeTrackEnabled = false;
            if (eyeTracker != null) eyeTracker.stop();
            if (renderer != null) renderer.setLook(0f, 0f);
            if (gizmoOverlay != null) gizmoOverlay.setGazeIndicator(false, false, 0.5f, 0.5f, "", 0L);
            showFeedback("👁 已关闭前摄眼动头动追踪");
            return;
        }
        if (checkSelfPermission(android.Manifest.permission.CAMERA) != android.content.pm.PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{android.Manifest.permission.CAMERA}, REQ_CAMERA_EYE_TRACK);
            return;
        }
        startEyeTrackingInternal();
    }

    private void startEyeTrackingInternal() {
        if (eyeTracker == null) {
            eyeTracker = new FrontCameraEyeTracker(this, (yaw, pitch) -> {
                if (renderer != null && eyeTrackEnabled) {
                    renderer.setLook(yaw, pitch);
                }
            });
            eyeTracker.setStatusListener((modeTag, faceFound, nx, ny, yaw, pitch) -> runOnUiThread(() -> {
                if (!eyeTrackEnabled) return;
                if (gizmoOverlay != null) {
                    String tag = faceFound
                            ? ("👁 追踪锁定(" + modeTag + ")")
                            : ("👁 寻找人脸(" + modeTag + ")...");
                    gizmoOverlay.setGazeIndicator(true, faceFound, nx, ny, tag, 0L);
                }
                if (statusPill != null) {
                    if (faceFound) {
                        int yDeg = Math.round((float) Math.toDegrees(yaw));
                        int pDeg = Math.round((float) Math.toDegrees(pitch));
                        statusPill.setText("👁 前摄追踪中(" + modeTag + ") · 水平 " + yDeg + "° 俯仰 " + pDeg + "°");
                    } else if (modeTag.startsWith("ERR") || modeTag.endsWith("ERR") || "FAIL".equals(modeTag)) {
                        statusPill.setText("⚠ 前摄追踪异常: " + modeTag);
                    } else {
                        statusPill.setText("👁 前摄追踪已开启 · 正在检测人脸...");
                    }
                }
            }));
        }
        if (eyeTracker.start()) {
            eyeTrackEnabled = true;
            showFeedback("👁 已开启前摄眼动头动追踪（硬件ISP + 软件双引擎）");
        } else {
            eyeTrackEnabled = false;
            showFeedback("⚠ 无法打开前置摄像头，请检查相机权限");
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == REQ_CAMERA_EYE_TRACK) {
            if (grantResults.length > 0 && grantResults[0] == android.content.pm.PackageManager.PERMISSION_GRANTED) {
                startEyeTrackingInternal();
                refreshSheetContent();
            } else {
                eyeTrackEnabled = false;
                showFeedback("⚠ 需要相机权限才能开启前摄眼动追踪");
            }
        }
    }

    /* ==================== v3.9.88 Custom Looping Keyframe Animation Studio ==================== */

    private LinearLayout buildAnimStudioBar() {
        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.VERTICAL);
        bar.setPadding(dp(10), dp(8), dp(10), dp(8));
        bar.setBackground(pillBg(0xE20B1326, 0x7738BDF8, dp(16)));

        /* Top transport & parameter row */
        LinearLayout top = new LinearLayout(this);
        top.setOrientation(LinearLayout.HORIZONTAL);
        top.setGravity(Gravity.CENTER_VERTICAL);

        animPlayBtn = makeChip("▶ 播放", 0xFF0284C7, 0xFFFFFFFF);
        animPlayBtn.setOnClickListener(v -> {
            float[] keys = renderer.animGetKeyTimes();
            if (keys == null || keys.length == 0) {
                showFeedback("请先摆好姿势并点「➕ 打帧」添加至少 2 个关键帧");
                return;
            }
            animPlaying = !animPlaying;
            renderer.animSetPlayback(true, animPlaying, animLoopMode, animDurationSec, animSpeed);
            refreshAnimStudioUi(false);
            uiHandler.removeCallbacks(animRefreshTask);
            if (animPlaying) uiHandler.post(animRefreshTask);
        });
        addRightMargin(top, animPlayBtn, dp(6));

        animTimeLabel = new TextView(this);
        animTimeLabel.setText("0.00s / 3.00s · 0帧");
        animTimeLabel.setTextColor(0xFFBAE6FD);
        animTimeLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        animTimeLabel.setSingleLine(true);
        top.addView(animTimeLabel, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        animLoopBtn = makeChip("🔄 无缝", 0xFF1E3A8A, 0xFFDBEAFE);
        animLoopBtn.setOnClickListener(v -> {
            animLoopMode = (animLoopMode + 1) % 3;
            renderer.animSetPlayback(true, animPlaying, animLoopMode, animDurationSec, animSpeed);
            refreshAnimStudioUi(false);
        });
        addRightMargin(top, animLoopBtn, dp(5));

        animEaseBtn = makeChip("〰 平滑", 0xFF312E81, 0xFFE0E7FF);
        animEaseBtn.setOnClickListener(v -> {
            animEasingMode = (animEasingMode + 1) % 5;
            refreshAnimStudioUi(false);
        });
        addRightMargin(top, animEaseBtn, dp(5));

        animDurBtn = makeChip("⏱ 3.0s", 0xFF1E293B, 0xFFCBD5E1);
        animDurBtn.setOnClickListener(v -> {
            final float[] presets = { 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f };
            int next = 0;
            for (int i = 0; i < presets.length; i++) {
                if (Math.abs(presets[i] - animDurationSec) < 0.1f) { next = (i + 1) % presets.length; break; }
            }
            animDurationSec = presets[next];
            if (animCurTimeSec > animDurationSec) animCurTimeSec = animDurationSec;
            renderer.animSetPlayback(true, animPlaying, animLoopMode, animDurationSec, animSpeed);
            refreshAnimStudioUi(false);
        });
        addRightMargin(top, animDurBtn, dp(5));

        animSpeedBtn = makeChip("⚡ 1.0x", 0xFF0F172A, 0xFFFDE68A);
        animSpeedBtn.setOnClickListener(v -> {
            final float[] speeds = { 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
            int next = 2;
            for (int i = 0; i < speeds.length; i++) {
                if (Math.abs(speeds[i] - animSpeed) < 0.05f) { next = (i + 1) % speeds.length; break; }
            }
            animSpeed = speeds[next];
            renderer.animSetPlayback(true, animPlaying, animLoopMode, animDurationSec, animSpeed);
            refreshAnimStudioUi(false);
        });
        top.addView(animSpeedBtn);
        bar.addView(top);

        /* Touch Timeline Scrubber */
        animTimelineView = new AnimTimelineView(this);
        animTimelineView.setOnSeekListener((timeSec, fromUser) -> {
            animCurTimeSec = timeSec;
            if (fromUser) {
                animPlaying = false;
                uiHandler.removeCallbacks(animRefreshTask);
                renderer.animSetPlayback(true, false, animLoopMode, animDurationSec, animSpeed);
                renderer.animSeek(timeSec);
                refreshAnimStudioUi(false);
                if (interactMode == MODE_POSE) refreshPoseOverlayAll();
            }
        });
        LinearLayout.LayoutParams tlLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(42));
        tlLp.topMargin = dp(6);
        tlLp.bottomMargin = dp(6);
        bar.addView(animTimelineView, tlLp);

        /* Bottom Keyframe & Save/Load Action Row */
        HorizontalScrollView hs = new HorizontalScrollView(this);
        hs.setHorizontalScrollBarEnabled(false);
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);

        animAddKeyBtn = makeChip("➕ 打帧", 0xFFD97706, 0xFFFFFFFF);
        animAddKeyBtn.setOnClickListener(v -> {
            pushAnimUndoSnapshot();
            int idx = renderer.animCaptureKey(animCurTimeSec, animEasingMode);
            if (idx >= 0) {
                renderer.animSetPlayback(true, animPlaying, animLoopMode, animDurationSec, animSpeed);
                refreshAnimStudioUi(false);
                showFeedback(String.format(Locale.US, "◆ 已在 %.2fs 记录全身+表情+手脚关键帧 (#%d)", animCurTimeSec, idx + 1));
            } else {
                showFeedback("请先拖动角色关节点摆出姿势，再点打帧");
            }
        });
        addRightMargin(row, animAddKeyBtn, dp(6));

        TextView animMirrorBtn = makeChip("⇄ 镜像", 0xFF6D28D9, 0xFFF5F3FF);
        animMirrorBtn.setOnClickListener(v -> {
            renderer.mirrorPose(NativeDollEngine.MIRROR_ALL);
            refreshPoseOverlayAll();
            if (activeSheet == SHEET_DETAIL) refreshSheetContent();
            showFeedback("⇄ 已镜像当前姿势（点「打帧」即可生成对称动画）");
        });
        addRightMargin(row, animMirrorBtn, dp(6));

        TextView animDetailBtn = makeChip("🎭 精调", 0xFF0284C7, 0xFFE0F2FE);
        animDetailBtn.setOnClickListener(v -> toggleSheet(SHEET_DETAIL));
        addRightMargin(row, animDetailBtn, dp(6));

        TextView prevKeyBtn = makeChip("⏮ 上帧", 0xFF1E293B, 0xFFBAE6FD);
        prevKeyBtn.setOnClickListener(v -> jumpAnimKeyframe(-1));
        addRightMargin(row, prevKeyBtn, dp(5));

        TextView nextKeyBtn = makeChip("⏭ 下帧", 0xFF1E293B, 0xFFBAE6FD);
        nextKeyBtn.setOnClickListener(v -> jumpAnimKeyframe(1));
        addRightMargin(row, nextKeyBtn, dp(6));

        TextView dupEndBtn = makeChip("📋 闭环复制", 0xFF0F766E, 0xFFD1FAE5);
        dupEndBtn.setOnClickListener(v -> {
            float[] keys = renderer.animGetKeyTimes();
            if (keys == null || keys.length < 2) {
                showFeedback("请先在 0.0s 附近打第 1 帧，再使用闭环复制");
                return;
            }
            pushAnimUndoSnapshot();
            int near = animTimelineView.findNearestKeyIndex(0.15f);
            int src = near >= 0 ? near : 0;
            int dst = renderer.animDupKey(src, animDurationSec);
            if (dst >= 0) {
                refreshAnimStudioUi(false);
                showFeedback(String.format(Locale.US, "📋 已将第 #%d 帧复制到 %.2fs 形成无缝闭环", src + 1, animDurationSec));
            }
        });
        addRightMargin(row, dupEndBtn, dp(6));

        TextView tplBtn = makeChip("✨ 模板", 0xFF6D28D9, 0xFFEDE9FE);
        tplBtn.setOnClickListener(v -> showAnimPresetTemplatesDialog());
        addRightMargin(row, tplBtn, dp(6));

        TextView delKeyBtn = makeChip("🗑 删帧", 0xFF7F1D1D, 0xFFFECACA);
        delKeyBtn.setOnClickListener(v -> {
            int near = animTimelineView.findNearestKeyIndex(0.15f);
            if (near >= 0) {
                pushAnimUndoSnapshot();
                if (renderer.animDeleteKey(near)) {
                    refreshAnimStudioUi(false);
                    showFeedback("🗑 已删除关键帧 #" + (near + 1));
                }
            } else {
                showFeedback("请先将时间轴蓝线拖到要删除的黄色菱形关键帧上");
            }
        });
        addRightMargin(row, delKeyBtn, dp(6));

        TextView undoBtn = makeChip("↩ 撤销", 0xFF334155, 0xFFFDE68A);
        undoBtn.setOnClickListener(v -> undoLastAnimEdit());
        addRightMargin(row, undoBtn, dp(6));

        TextView saveAnimBtn = makeChip("💾 保存", 0xFF0369A1, 0xFFE0F2FE);
        saveAnimBtn.setOnClickListener(v -> showSaveCustomAnimDialog());
        addRightMargin(row, saveAnimBtn, dp(6));

        TextView loadAnimBtn = makeChip("📂 读取", 0xFF4338CA, 0xFFE0E7FF);
        loadAnimBtn.setOnClickListener(v -> showLoadCustomAnimDialog());
        addRightMargin(row, loadAnimBtn, dp(6));

        TextView clearAnimBtn = makeChip("🧹 清空", 0xFF334155, 0xFFE2E8F0);
        clearAnimBtn.setOnClickListener(v -> {
            pushAnimUndoSnapshot();
            animPlaying = false;
            uiHandler.removeCallbacks(animRefreshTask);
            renderer.animClear();
            CustomAnimStorage.setWallpaperAnimFile(this, null);
            refreshAnimStudioUi(false);
            showFeedback("🧹 已清空自定义帧动画");
        });
        addRightMargin(row, clearAnimBtn, dp(6));

        TextView closeBtn = makeChip("收起", 0xFF1E293B, 0xFF94A3B8);
        closeBtn.setOnClickListener(v -> toggleAnimStudio(false));
        row.addView(closeBtn);

        hs.addView(row);
        bar.addView(hs);
        return bar;
    }

    private void toggleAnimStudio(boolean open) {
        animStudioOpen = open;
        if (animStudioBar != null) {
            animStudioBar.setVisibility(open && hudVisible ? View.VISIBLE : View.GONE);
        }
        if (animStudioToggleBtn != null) {
            animStudioToggleBtn.setText(open ? "🎬 收起帧动画" : "🎬 帧动画");
        }
        if (open) {
            refreshAnimStudioUi(true);
            uiHandler.removeCallbacks(animRefreshTask);
            if (animPlaying) uiHandler.post(animRefreshTask);
        } else {
            uiHandler.removeCallbacks(animRefreshTask);
        }
    }

    private void refreshAnimStudioUi(boolean syncParamsFromEngine) {
        if (renderer == null || animTimelineView == null) return;
        float[] st = renderer.animGetState();
        float[] keys = renderer.animGetKeyTimes();
        int nKeys = (keys != null) ? (keys.length / 2) : 0;
        if (st != null && st.length >= 6) {
            if (syncParamsFromEngine || animPlaying) {
                animCurTimeSec = st[2];
                animDurationSec = Math.max(0.5f, st[3]);
                animLoopMode = Math.max(0, Math.min(2, Math.round(st[4])));
                animPlaying = (st[1] > 0.5f);
            }
        }
        animTimelineView.setTimelineState(animCurTimeSec, animDurationSec, keys);
        if (animPlayBtn != null) animPlayBtn.setText(animPlaying ? "⏸ 暂停" : "▶ 播放");
        if (animTimeLabel != null) {
            animTimeLabel.setText(String.format(Locale.US, "%.2fs / %.2fs · %d帧", animCurTimeSec, animDurationSec, nKeys));
        }
        if (animLoopBtn != null) {
            String[] loopNames = { "🔁 单次", "🔄 无缝", "⇄ 往返" };
            animLoopBtn.setText(loopNames[Math.max(0, Math.min(2, animLoopMode))]);
        }
        if (animEaseBtn != null) {
            /* Aligned with custom_anim.h: 0=LINEAR, 1=SMOOTH, 2=EASE_OUT, 3=EASE_IN, 4=ELASTIC */
            String[] easeNames = { "〰 线性", "〰 平滑", "〰 缓出", "〰 缓入", "〰 弹性" };
            animEaseBtn.setText(easeNames[Math.max(0, Math.min(4, animEasingMode))]);
        }
        if (st != null && st.length >= 6 && syncParamsFromEngine) {
            animSpeed = Math.max(0.25f, Math.min(3.0f, st[5]));
        }
        if (animDurBtn != null) {
            animDurBtn.setText(String.format(Locale.US, "⏱ %.1fs", animDurationSec));
        }
        if (animSpeedBtn != null) {
            animSpeedBtn.setText(String.format(Locale.US, "⚡ %.2gx", animSpeed));
        }
        if (animAddKeyBtn != null) {
            boolean onKey = animTimelineView.findNearestKeyIndex(0.08f) >= 0;
            animAddKeyBtn.setText(onKey ? "◆ 覆盖帧" : "➕ 打帧");
        }
    }

    private void showSaveCustomAnimDialog() {
        float[] keys = renderer.animGetKeyTimes();
        if (keys == null || keys.length == 0) {
            showFeedback("当前没有关键帧可保存，请先点「➕ 打帧」");
            return;
        }
        final EditText input = new EditText(this);
        input.setHint("输入动画名称 (例如: 挥手循环)");
        input.setText("自定义循环_" + (System.currentTimeMillis() % 10000L));
        input.setSingleLine(true);

        new AlertDialog.Builder(this)
                .setTitle("💾 保存自定义循环动画 (.adanim)")
                .setView(input)
                .setPositiveButton("保存并同步壁纸", (d, w) -> saveCustomAnimNow(input.getText().toString(), true))
                .setNeutralButton("导出文件(.adanim)", (d, w) -> {
                    String name = input.getText().toString().trim();
                    if (name.isEmpty()) name = "custom_loop";
                    pendingExportAnimJson = renderer.animSaveJson(name);
                    if (pendingExportAnimJson == null || pendingExportAnimJson.isEmpty()) {
                        showFeedback("序列化动画失败");
                        return;
                    }
                    Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                    intent.addCategory(Intent.CATEGORY_OPENABLE);
                    intent.setType("application/json");
                    intent.putExtra(Intent.EXTRA_TITLE, CustomAnimStorage.sanitizeFileName(name));
                    startActivityForResult(intent, REQ_EXPORT_ADANIM);
                })
                .setNegativeButton("仅本地保存", (d, w) -> saveCustomAnimNow(input.getText().toString(), false))
                .show();
    }

    private void saveCustomAnimNow(String rawName, boolean syncWallpaper) {
        String name = (rawName != null && !rawName.trim().isEmpty()) ? rawName.trim() : "custom_loop";
        String json = renderer.animSaveJson(name);
        if (json == null || json.isEmpty()) {
            showFeedback("保存失败：关键帧数据为空");
            return;
        }
        try {
            String fname = CustomAnimStorage.saveAnim(this, name, json);
            if (syncWallpaper) {
                CustomAnimStorage.setWallpaperAnimFile(this, fname);
                showFeedback("💾 已保存并同步到动态壁纸: " + fname);
            } else {
                showFeedback("💾 已保存到本地动画库: " + fname);
            }
        } catch (Exception e) {
            Toast.makeText(this, "保存失败: " + e.getMessage(), Toast.LENGTH_SHORT).show();
        }
    }

    private void showLoadCustomAnimDialog() {
        final List<String> files = CustomAnimStorage.listAnimFiles(this);
        final String wpFile = CustomAnimStorage.getWallpaperAnimFile(this);
        final String[] labels = new String[files.size() + 1];
        for (int i = 0; i < files.size(); i++) {
            String fn = files.get(i);
            labels[i] = (fn.equals(wpFile) ? "★ [壁纸] " : "🎬 ") + fn;
        }
        labels[files.size()] = "📥 从手机文件导入 .adanim ...";

        new AlertDialog.Builder(this)
                .setTitle("📂 读取自定义循环动画")
                .setItems(labels, (d, which) -> {
                    if (which == files.size()) {
                        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                        intent.addCategory(Intent.CATEGORY_OPENABLE);
                        intent.setType("*/*");
                        startActivityForResult(intent, REQ_IMPORT_ADANIM);
                        return;
                    }
                    final String chosen = files.get(which);
                    showCustomAnimItemActions(chosen);
                })
                .setNegativeButton("取消", null)
                .show();
    }

    private void showCustomAnimItemActions(final String fileName) {
        String[] actions = { "▶ 读取并循环播放", "🖼 设为动态壁纸循环动画", "🗑 删除此动画" };
        new AlertDialog.Builder(this)
                .setTitle(fileName)
                .setItems(actions, (d, idx) -> {
                    if (idx == 0 || idx == 1) {
                        try {
                            String json = CustomAnimStorage.loadAnim(this, fileName);
                            if (json != null && renderer.animLoadJson(json)) {
                                if (idx == 1) CustomAnimStorage.setWallpaperAnimFile(this, fileName);
                                animPlaying = true;
                                refreshAnimStudioUi(true);
                                uiHandler.removeCallbacks(animRefreshTask);
                                uiHandler.post(animRefreshTask);
                                showFeedback(idx == 1 ? ("🖼 已同步至动态壁纸并播放: " + fileName) : ("▶ 正在循环播放: " + fileName));
                            } else {
                                Toast.makeText(this, "读取动画文件失败", Toast.LENGTH_SHORT).show();
                            }
                        } catch (Exception e) {
                            Toast.makeText(this, "读取异常: " + e.getMessage(), Toast.LENGTH_SHORT).show();
                        }
                    } else if (idx == 2) {
                        CustomAnimStorage.deleteAnim(this, fileName);
                        showFeedback("🗑 已删除: " + fileName);
                    }
                })
                .setNegativeButton("取消", null)
                .show();
    }

    private void pushAnimUndoSnapshot() {
        if (renderer == null) return;
        String snap = renderer.animSaveJson("undo_snap");
        if (snap != null && !snap.isEmpty()) {
            animUndoStack.push(snap);
            while (animUndoStack.size() > 10) animUndoStack.removeLast();
        }
    }

    private void undoLastAnimEdit() {
        if (animUndoStack.isEmpty()) {
            showFeedback("没有可撤销的关键帧操作");
            return;
        }
        String snap = animUndoStack.pop();
        animPlaying = false;
        uiHandler.removeCallbacks(animRefreshTask);
        if (snap.contains("\"keys\":[]") || snap.contains("\"keys\": []")) {
            renderer.animClear();
            refreshAnimStudioUi(true);
            if (interactMode == MODE_POSE) refreshPoseOverlayAll();
            showFeedback("↩ 已撤销上一步关键帧修改");
        } else if (renderer.animLoadJson(snap)) {
            renderer.animSetPlayback(true, false, animLoopMode, animDurationSec, animSpeed);
            refreshAnimStudioUi(true);
            if (interactMode == MODE_POSE) refreshPoseOverlayAll();
            showFeedback("↩ 已撤销上一步关键帧修改");
        }
    }

    private void jumpAnimKeyframe(int dir) {
        float[] keys = renderer.animGetKeyTimes();
        if (keys == null || keys.length < 2) {
            showFeedback("当前还没有关键帧可跳转");
            return;
        }
        int n = keys.length / 2;
        float target = keys[0];
        if (dir < 0) {
            target = keys[2 * (n - 1)];
            for (int i = n - 1; i >= 0; i--) {
                if (keys[2 * i] < animCurTimeSec - 0.03f) { target = keys[2 * i]; break; }
            }
        } else {
            target = keys[0];
            for (int i = 0; i < n; i++) {
                if (keys[2 * i] > animCurTimeSec + 0.03f) { target = keys[2 * i]; break; }
            }
        }
        animCurTimeSec = target;
        animPlaying = false;
        uiHandler.removeCallbacks(animRefreshTask);
        renderer.animSetPlayback(true, false, animLoopMode, animDurationSec, animSpeed);
        renderer.animSeek(target);
        refreshAnimStudioUi(false);
        if (interactMode == MODE_POSE) refreshPoseOverlayAll();
        showFeedback(String.format(Locale.US, "◆ 已定位关键帧 %.2fs（可直接摆拍微调后点「覆盖帧」）", target));
    }

    private void showAnimPresetTemplatesDialog() {
        final String[] names = {
            "👋 挥手打招呼循环 (3.0s 无缝 · 4帧)",
            "🌬 柔美呼吸摇摆循环 (4.0s 无缝 · 4帧)",
            "🎀 可爱歪头互动循环 (2.4s 往返 · 3帧)",
            "💃 优雅抬腿展姿循环 (3.6s 无缝 · 4帧)"
        };
        new AlertDialog.Builder(this)
                .setTitle("✨ 选择可编辑循环动画模板")
                .setItems(names, (d, which) -> {
                    pushAnimUndoSnapshot();
                    if (renderer.animLoadPreset(which)) {
                        animPlaying = true;
                        refreshAnimStudioUi(true);
                        uiHandler.removeCallbacks(animRefreshTask);
                        uiHandler.post(animRefreshTask);
                        showFeedback("✨ 已加载模板并循环播放（任意帧均可微调保存）");
                    } else {
                        showFeedback("当前模型暂不支持该模板");
                    }
                })
                .setNegativeButton("取消", null)
                .show();
    }
}
