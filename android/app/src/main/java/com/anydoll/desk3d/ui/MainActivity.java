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
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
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
    private TextView camQuickBtn, topSettingsBtn;
    private TextView poseMoveBtn, poseRotateBtn;
    private LinearLayout topBar, camQuickBar, modeRow, animStudioBar, poseMicroBar, interactMicroBar, studioSheet, sheetBody, bottomBar;
    private LinearLayout dockTabModel, dockTabAction, dockTabDetail, dockTabLiquid, dockTabParts;
    private boolean camQuickOpen = false;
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
        glView.getHolder().addCallback(new SurfaceHolder.Callback() {
            @Override public void surfaceCreated(SurfaceHolder holder) {
                renderer.bindSurface(holder.getSurface());
                applyPreferredRefreshRate(options != null ? options.fpsCap : 120);
            }
            @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
                renderer.bindSurface(holder.getSurface());
            }
            @Override public void surfaceDestroyed(SurfaceHolder holder) {
                renderer.bindSurface(null);
            }
        });
        glView.setOnTouchListener(this::handleViewportTouch);
        root.addView(glView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        /* 2. Live 3D Skeleton Handle & Touch Ripple Overlay (pass-through to glView) */
        gizmoOverlay = new PoseGizmoOverlay(this);
        root.addView(gizmoOverlay, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        /* 3. Slim Frosted-Glass Top Bar + Collapsible 7-Angle Studio Camera Strip */
        LinearLayout topContainer = new LinearLayout(this);
        topContainer.setOrientation(LinearLayout.VERTICAL);
        topContainer.setPadding(dp(12), dp(74), dp(12), dp(4));

        topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);

        statusPill = new TextView(this);
        statusPill.setText("AnyDoll3D · 自由工作室");
        statusPill.setTextColor(StudioUiKit.TEXT_PRIMARY);
        statusPill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        statusPill.setSingleLine(true);
        statusPill.setPadding(dp(12), dp(6), dp(12), dp(6));
        statusPill.setBackground(StudioUiKit.glassRect(this, StudioUiKit.GLASS_BAR, StudioUiKit.HAIRLINE, 18));
        topBar.addView(statusPill, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        camQuickBtn = StudioUiKit.chip(this, "📷 镜头", false, StudioUiKit.ACCENT_CYAN);
        camQuickBtn.setOnClickListener(v -> {
            camQuickOpen = !camQuickOpen;
            if (camQuickBar != null) camQuickBar.setVisibility(camQuickOpen ? View.VISIBLE : View.GONE);
            StudioUiKit.styleChip(this, camQuickBtn, camQuickOpen, StudioUiKit.ACCENT_CYAN);
        });
        addLeftMargin(topBar, camQuickBtn, dp(6));

        topSettingsBtn = StudioUiKit.chip(this, "⚙", false, StudioUiKit.ACCENT_CYAN);
        topSettingsBtn.setOnClickListener(v -> toggleSheet(SHEET_SETTINGS));
        addLeftMargin(topBar, topSettingsBtn, dp(5));

        hideHudBtn = StudioUiKit.chip(this, "纯净", false, StudioUiKit.ACCENT_CYAN);
        hideHudBtn.setOnClickListener(v -> toggleHudVisibility());
        addLeftMargin(topBar, hideHudBtn, dp(5));
        topContainer.addView(topBar, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        camQuickBar = new LinearLayout(this);
        camQuickBar.setOrientation(LinearLayout.HORIZONTAL);
        camQuickBar.setPadding(dp(8), dp(6), dp(8), dp(6));
        camQuickBar.setBackground(StudioUiKit.glassRect(this, StudioUiKit.GLASS_BAR, StudioUiKit.HAIRLINE, 16));
        camQuickBar.setVisibility(View.GONE);
        HorizontalScrollView camHs = new HorizontalScrollView(this);
        camHs.setHorizontalScrollBarEnabled(false);
        LinearLayout camInner = new LinearLayout(this);
        camInner.setOrientation(LinearLayout.HORIZONTAL);
        camInner.setGravity(Gravity.CENTER_VERTICAL);
        String[] quickCamNames = { "正面", "半身", "特写", "背面", "右侧", "俯视", "仰视" };
        for (int i = 0; i < quickCamNames.length; i++) {
            final int ci = i;
            TextView cb = StudioUiKit.chip(this, quickCamNames[i], false, StudioUiKit.ACCENT_CYAN);
            cb.setOnClickListener(v -> {
                options.camPreset = ci;
                options.hasCustomCam = false;
                ModelLibraryManager.saveOptions(this, options);
                renderer.preset(ci);
                showFeedback("📷 镜头已切换：" + quickCamNames[ci] + "（可360°无限制旋转）");
            });
            addRightMargin(camInner, cb, dp(5));
        }
        camHs.addView(camInner);
        camQuickBar.addView(camHs, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        LinearLayout.LayoutParams cqLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        cqLp.topMargin = dp(6);
        topContainer.addView(camQuickBar, cqLp);

        root.addView(topContainer, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP));

        /* 4. Calm Frosted Feedback Toast positioned near bottom (NEVER covers character's face/eyes) */
        feedbackPill = new TextView(this);
        feedbackPill.setTextColor(StudioUiKit.TEXT_PRIMARY);
        feedbackPill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        feedbackPill.setPadding(dp(14), dp(7), dp(14), dp(7));
        feedbackPill.setBackground(StudioUiKit.glassRect(this, 0xE6101622, StudioUiKit.ACCENT_CYAN_LINE, 18));
        feedbackPill.setVisibility(View.GONE);
        FrameLayout.LayoutParams fbLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        fbLp.bottomMargin = dp(126);
        root.addView(feedbackPill, fbLp);

        /* 5. Bottom Ergonomic Stack: Micro-Bars + Frosted Sheet + Mode Capsule + 5-Tab Monochrome Studio Dock */
        LinearLayout bottomStack = new LinearLayout(this);
        bottomStack.setOrientation(LinearLayout.VERTICAL);
        bottomStack.setPadding(dp(10), 0, dp(10), dp(12));

        /* Custom Looping Keyframe Animation Studio Bar (collapsible) */
        animStudioBar = buildAnimStudioBar();
        animStudioBar.setVisibility(View.GONE);
        LinearLayout.LayoutParams asLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        asLp.bottomMargin = dp(6);
        bottomStack.addView(animStudioBar, asLp);

        /* Direct Pose Micro-Bar (visible only in MODE_POSE) */
        poseMicroBar = buildPoseMicroBar();
        poseMicroBar.setVisibility(View.GONE);
        LinearLayout.LayoutParams pmLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        pmLp.bottomMargin = dp(6);
        bottomStack.addView(poseMicroBar, pmLp);

        /* Tactile Interact / Manual Pinch-Peel Micro-Bar (visible only in MODE_INTERACT) */
        interactMicroBar = buildInteractMicroBar();
        interactMicroBar.setVisibility(View.GONE);
        LinearLayout.LayoutParams imLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        imLp.bottomMargin = dp(6);
        bottomStack.addView(interactMicroBar, imLp);

        /* Unified Slide-Up Dark Frosted-Glass Studio Sheet */
        studioSheet = buildStudioSheet();
        studioSheet.setVisibility(View.GONE);
        LinearLayout.LayoutParams ssLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        ssLp.bottomMargin = dp(6);
        bottomStack.addView(studioSheet, ssLp);

        /* Slim Mode Segmented Capsule right above bottom dock */
        modeRow = new LinearLayout(this);
        modeRow.setOrientation(LinearLayout.HORIZONTAL);
        modeRow.setGravity(Gravity.CENTER);
        modeRow.setPadding(dp(3), dp(3), dp(3), dp(3));
        modeRow.setBackground(StudioUiKit.glassRect(this, StudioUiKit.GLASS_BAR, StudioUiKit.HAIRLINE, 18));
        LinearLayout.LayoutParams mrLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        mrLp.gravity = Gravity.CENTER_HORIZONTAL;
        mrLp.bottomMargin = dp(6);

        modeCamBtn = makeSegBtn("视角", true);
        modePoseBtn = makeSegBtn("摆拍", false);
        modeInteractBtn = makeSegBtn("互动", false);
        modeCamBtn.setOnClickListener(v -> setInteractMode(MODE_CAMERA));
        modePoseBtn.setOnClickListener(v -> setInteractMode(MODE_POSE));
        modeInteractBtn.setOnClickListener(v -> setInteractMode(MODE_INTERACT));
        modeRow.addView(modeCamBtn);
        modeRow.addView(modePoseBtn);
        modeRow.addView(modeInteractBtn);
        bottomStack.addView(modeRow, mrLp);

        /* Minimalist 5-Tab Monochrome Frosted-Glass Studio Dock */
        bottomBar = new LinearLayout(this);
        bottomBar.setOrientation(LinearLayout.HORIZONTAL);
        bottomBar.setGravity(Gravity.CENTER);
        bottomBar.setPadding(dp(6), dp(5), dp(6), dp(6));
        bottomBar.setBackground(StudioUiKit.glassRect(this, StudioUiKit.GLASS_BAR, StudioUiKit.HAIRLINE, 20));

        dockTabModel  = StudioUiKit.dockTab(this, "◈", "模型", false);
        dockTabAction = StudioUiKit.dockTab(this, "✦", "动作", false);
        dockTabDetail = StudioUiKit.dockTab(this, "◎", "精调", false);
        dockTabLiquid = StudioUiKit.dockTab(this, "💧", "丝液", false);
        dockTabParts  = StudioUiKit.dockTab(this, "◫", "图层", false);
        dockTabModel.setOnClickListener(v -> toggleSheet(SHEET_LOCAL));
        dockTabAction.setOnClickListener(v -> toggleSheet(SHEET_ACTION));
        dockTabDetail.setOnClickListener(v -> toggleSheet(SHEET_DETAIL));
        dockTabLiquid.setOnClickListener(v -> toggleSheet(SHEET_STOCKING));
        dockTabParts.setOnClickListener(v -> toggleSheet(SHEET_PARTS));

        LinearLayout[] tabs = { dockTabModel, dockTabAction, dockTabDetail, dockTabLiquid, dockTabParts };
        for (LinearLayout tab : tabs) {
            LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            tlp.leftMargin = dp(2);
            tlp.rightMargin = dp(2);
            bottomBar.addView(tab, tlp);
        }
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
        box.setBackground(StudioUiKit.glassRect(this, StudioUiKit.GLASS_BAR, StudioUiKit.HAIRLINE, 16));

        interactHintLabel = new TextView(this);
        interactHintLabel.setText("轻触发丝、裙摆与肌肤体验实时物理反馈");
        interactHintLabel.setTextColor(StudioUiKit.TEXT_SECONDARY);
        interactHintLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.8f);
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

        TextView rstBtn = StudioUiKit.chip(this, "↺ 复原", false, StudioUiKit.ACCENT_CYAN);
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
            showFeedback("✓ 已复原衣着、丝袜并烘干表面液体");
        });

        row.addView(interactTouchBtn);
        row.addView(interactHoldBtn);
        row.addView(interactPeelBtn);
        row.addView(interactTearBtn);
        row.addView(interactSplashBtn);
        LinearLayout.LayoutParams gap = new LinearLayout.LayoutParams(dp(6), 1);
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
            StudioUiKit.styleChip(this, nodeLayerBodyBtn, layer == PoseGizmoOverlay.NODE_LAYER_BODY, StudioUiKit.ACCENT_CYAN);
        }
        if (nodeLayerFingerBtn != null) {
            StudioUiKit.styleChip(this, nodeLayerFingerBtn, layer == PoseGizmoOverlay.NODE_LAYER_FINGERS, StudioUiKit.ACCENT_CYAN);
        }
        if (nodeLayerToeBtn != null) {
            StudioUiKit.styleChip(this, nodeLayerToeBtn, layer == PoseGizmoOverlay.NODE_LAYER_TOES, StudioUiKit.ACCENT_CYAN);
        }
        if (openDetailTab && renderer != null) {
            if (layer == PoseGizmoOverlay.NODE_LAYER_FINGERS) {
                renderer.setCamera(0.0f, 0.02f, 0.56f, 0.0f, 0.04f);
                showFeedback("📷 镜头已自动聚焦手部节点特写");
            } else if (layer == PoseGizmoOverlay.NODE_LAYER_TOES) {
                renderer.setCamera(0.0f, -0.18f, 0.72f, 0.0f, -0.52f);
                showFeedback("📷 镜头已自动聚焦足部与脚趾特写");
            }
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
        bar.setPadding(dp(10), dp(7), dp(10), dp(7));
        bar.setBackground(StudioUiKit.glassRect(this, StudioUiKit.GLASS_BAR, StudioUiKit.HAIRLINE, 16));

        poseHintLabel = new TextView(this);
        poseHintLabel.setTextColor(StudioUiKit.TEXT_SECONDARY);
        poseHintLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.8f);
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
        sheet.setPadding(dp(12), dp(8), dp(12), dp(10));
        sheet.setBackground(StudioUiKit.glassRect(this, StudioUiKit.GLASS_SHEET, StudioUiKit.HAIRLINE, 20));

        /* Subtle studio sheet grip indicator */
        View grip = new View(this);
        grip.setBackground(StudioUiKit.glassRect(this, 0x3DFFFFFF, 0, 2));
        LinearLayout.LayoutParams glp = new LinearLayout.LayoutParams(dp(34), dp(3));
        glp.gravity = Gravity.CENTER_HORIZONTAL;
        glp.bottomMargin = dp(8);
        sheet.addView(grip, glp);

        LinearLayout hdr = new LinearLayout(this);
        hdr.setOrientation(LinearLayout.HORIZONTAL);
        hdr.setGravity(Gravity.CENTER_VERTICAL);
        hdr.setPadding(0, 0, 0, dp(8));

        sheetTitle = new TextView(this);
        sheetTitle.setTextColor(StudioUiKit.TEXT_PRIMARY);
        sheetTitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
        sheetTitle.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        hdr.addView(sheetTitle, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView close = StudioUiKit.chip(this, "✕", false, StudioUiKit.ACCENT_CYAN);
        close.setOnClickListener(v -> toggleSheet(SHEET_NONE));
        hdr.addView(close);
        sheet.addView(hdr);

        ScrollView scroll = new ScrollView(this);
        scroll.setVerticalScrollBarEnabled(false);
        sheetBody = new LinearLayout(this);
        sheetBody.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(sheetBody);
        sheet.addView(scroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(270)));
        return sheet;
    }

    private void updateDockTabHighlight() {
        StudioUiKit.styleDockTab(this, dockTabModel,  activeSheet == SHEET_LOCAL);
        StudioUiKit.styleDockTab(this, dockTabAction, activeSheet == SHEET_ACTION);
        StudioUiKit.styleDockTab(this, dockTabDetail, activeSheet == SHEET_DETAIL);
        StudioUiKit.styleDockTab(this, dockTabLiquid, activeSheet == SHEET_STOCKING);
        StudioUiKit.styleDockTab(this, dockTabParts,  activeSheet == SHEET_PARTS);
        if (topSettingsBtn != null) {
            StudioUiKit.styleChip(this, topSettingsBtn, activeSheet == SHEET_SETTINGS, StudioUiKit.ACCENT_CYAN);
        }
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
            showFeedback("✋ 摆拍模式：直接按住角色关节点拖动，自由塑造动作");
        } else if (mode == MODE_INTERACT) {
            toggleSheet(SHEET_NONE);
            showFeedback("✨ 互动模式：轻触、捏住或泼水，体验实时丝液与发裙物理");
        } else {
            showFeedback("🎥 自由视角：单指360°无极环绕 · 双指任意平移与微距缩放");
        }
    }

    private void toggleHudVisibility() {
        hudVisible = !hudVisible;
        int vis = hudVisible ? View.VISIBLE : View.GONE;
        statusPill.setVisibility(hudVisible ? View.VISIBLE : View.INVISIBLE);
        if (camQuickBtn != null) camQuickBtn.setVisibility(hudVisible ? View.VISIBLE : View.INVISIBLE);
        if (topSettingsBtn != null) topSettingsBtn.setVisibility(hudVisible ? View.VISIBLE : View.INVISIBLE);
        if (camQuickBar != null) camQuickBar.setVisibility(hudVisible && camQuickOpen ? View.VISIBLE : View.GONE);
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
        hideHudBtn.setText(hudVisible ? "纯净" : "显示");
        StudioUiKit.styleChip(this, hideHudBtn, !hudVisible, StudioUiKit.ACCENT_CYAN);
    }

    private void toggleSheet(int target) {
        if (target == SHEET_NONE || activeSheet == target) {
            activeSheet = SHEET_NONE;
            studioSheet.setVisibility(View.GONE);
            updateDockTabHighlight();
            return;
        }
        activeSheet = target;
        studioSheet.setVisibility(View.VISIBLE);
        updateDockTabHighlight();
        refreshSheetContent();
    }

    private void refreshSheetContent() {
        sheetBody.removeAllViews();
        if (activeSheet == SHEET_LOCAL) {
            sheetTitle.setText("◈ 模型中心 · 全网与本地库");
            LinearLayout topActions = new LinearLayout(this);
            topActions.setOrientation(LinearLayout.HORIZONTAL);
            TextView hubBtn = makeGridChip("🌐 探索全网模型库", StudioUiKit.ACCENT_CYAN_BG, StudioUiKit.TEXT_PRIMARY);
            hubBtn.setBackground(StudioUiKit.glassRect(this, StudioUiKit.ACCENT_CYAN_BG, StudioUiKit.ACCENT_CYAN_LINE, 12));
            hubBtn.setOnClickListener(v -> openModelHub());
            TextView importBtn = makeGridChip("📂 导入文件/压缩包", StudioUiKit.GLASS_PILL_IDLE, StudioUiKit.TEXT_PRIMARY);
            importBtn.setOnClickListener(v -> launchImportPicker());
            LinearLayout.LayoutParams a1 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            a1.rightMargin = dp(6);
            topActions.addView(hubBtn, a1);
            topActions.addView(importBtn, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
            addBottomMargin(sheetBody, topActions, dp(6));

            TextView folderBtn = makeActionRowBtn("📁 导入整个模型文件夹（自动关联 .pmx 与贴图）", StudioUiKit.GLASS_PILL_IDLE);
            folderBtn.setOnClickListener(v -> launchFolderImportPicker());
            sheetBody.addView(folderBtn);

            List<ModelEntry> models = ModelLibraryManager.listModels(this);
            ModelEntry active = ModelLibraryManager.getActiveModel(this);
            for (final ModelEntry m : models) {
                boolean isCur = m.id.equals(active.id);
                LinearLayout row = new LinearLayout(this);
                row.setOrientation(LinearLayout.HORIZONTAL);
                row.setGravity(Gravity.CENTER_VERTICAL);
                row.setPadding(dp(11), dp(9), dp(11), dp(9));
                row.setBackground(StudioUiKit.glassRect(this,
                        isCur ? StudioUiKit.ACCENT_CYAN_BG : StudioUiKit.GLASS_CARD,
                        isCur ? StudioUiKit.ACCENT_CYAN_LINE : StudioUiKit.HAIRLINE, 12));

                TextView nm = new TextView(this);
                nm.setText((isCur ? "● " : "") + m.name + "  ·  " + m.type);
                nm.setTextColor(StudioUiKit.TEXT_PRIMARY);
                nm.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.2f);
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
                row.setPadding(dp(11), dp(8), dp(11), dp(8));
                row.setBackground(StudioUiKit.glassRect(this,
                        vis ? StudioUiKit.GLASS_CARD : 0xA624131E,
                        vis ? StudioUiKit.HAIRLINE : StudioUiKit.ACCENT_ROSE_LINE, 12));

                TextView tv = new TextView(this);
                tv.setText((i + 1) + ". " + (pname.isEmpty() ? ("Material_" + i) : pname));
                tv.setTextColor(vis ? StudioUiKit.TEXT_PRIMARY : StudioUiKit.TEXT_SECONDARY);
                tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
                row.addView(tv, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

                TextView sw = StudioUiKit.chip(this, vis ? "显示中" : "已隐藏", vis,
                        vis ? StudioUiKit.ACCENT_MINT : StudioUiKit.ACCENT_ROSE);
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
            sheetTitle.setText("💧 流体 2.0 · 🧦 全系袜材工坊");

            /* ================= Card 0: One-Tap Studio Scene Presets ================= */
            LinearLayout sceneCard = StudioUiKit.sectionCard(this,
                    "✨ 一键情景预设",
                    "快速组合连裤丝袜 2.0、纯棉湿袜、蕾丝花边、流体拉丝与棚拍光效");
            HorizontalScrollView scHs = new HorizontalScrollView(this);
            scHs.setHorizontalScrollBarEnabled(false);
            LinearLayout scRow = new LinearLayout(this);
            scRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] scNames = { "🌧 雨后湿润", "🌸 蕾丝过膝", "🖤 连裤丝袜", "🧦 学院湿棉袜", "💧 微醺张口", "✨ 棚拍特写", "↺ 还原默认" };
            int[] scAcc = { StudioUiKit.ACCENT_CYAN, StudioUiKit.ACCENT_ROSE, StudioUiKit.ACCENT_ROSE,
                    StudioUiKit.ACCENT_CYAN, StudioUiKit.ACCENT_ROSE, StudioUiKit.ACCENT_AMBER, StudioUiKit.ACCENT_MINT };
            for (int si = 0; si < scNames.length; si++) {
                final int preset = si;
                TextView scBtn = StudioUiKit.chip(this, scNames[si], false, scAcc[si]);
                scBtn.setOnClickListener(v -> applyOneTapScenePreset(preset));
                addRightMargin(scRow, scBtn, dp(6));
            }
            scHs.addView(scRow);
            sceneCard.addView(scHs);
            addBottomMargin(sheetBody, sceneCard, dp(10));

            /* ================= Card 1: 3D Physical Fluid Lab ================= */
            LinearLayout fluidCard = StudioUiKit.sectionCard(this,
                    "💧 物理流体 2.0 实验室",
                    "陀螺仪重力 · 骨骼绑定跟随 · 3D 解析水珠与张口/裙边黏稠拉丝");

            HorizontalScrollView wHs = new HorizontalScrollView(this);
            wHs.setHorizontalScrollBarEnabled(false);
            LinearLayout wetRow = new LinearLayout(this);
            wetRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView splashModeBtn = StudioUiKit.chip(this, "💧 手动泼水",
                    interactMode == MODE_INTERACT && interactSubMode == INTERACT_SUB_SPLASH, StudioUiKit.ACCENT_CYAN);
            splashModeBtn.setOnClickListener(v -> {
                toggleSheet(SHEET_NONE);
                setInteractMode(MODE_INTERACT);
                setInteractSubMode(INTERACT_SUB_SPLASH);
            });
            TextView splashDemoBtn = StudioUiKit.chip(this, "🌊 演示泼洒", false, StudioUiKit.ACCENT_CYAN);
            splashDemoBtn.setOnClickListener(v -> {
                syncStockingToEngine(true);
                renderer.stockingSplashDemo();
                showFeedback("🌊 已在表面泼洒液体（3D 解析水珠滑落与飞溅）");
            });
            TextView rainBtn = StudioUiKit.chip(this, options.liquidRain ? "🌧 细雨中" : "🌧 细雨",
                    options.liquidRain, StudioUiKit.ACCENT_CYAN);
            rainBtn.setOnClickListener(v -> {
                options.liquidRain = !options.liquidRain;
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback(options.liquidRain ? "🌧 细雨模式已开启" : "细雨模式已关闭");
            });
            TextView slowBtn = StudioUiKit.chip(this, options.liquidSlowMo ? "⏱ 慢动作" : "⏱ 0.25x",
                    options.liquidSlowMo, StudioUiKit.ACCENT_ROSE);
            slowBtn.setOnClickListener(v -> {
                options.liquidSlowMo = !options.liquidSlowMo;
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback(options.liquidSlowMo ? "⏱ 慢动作观察已开启" : "已恢复常速流动");
            });
            boolean stayWet = options.liquidEvaporation <= 0.01f;
            TextView stayWetBtn = StudioUiKit.chip(this, stayWet ? "✓ 保持湿润" : "保持湿润",
                    stayWet, StudioUiKit.ACCENT_CYAN);
            stayWetBtn.setOnClickListener(v -> {
                options.liquidEvaporation = (options.liquidEvaporation <= 0.01f) ? 0.5f : 0.0f;
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback(options.liquidEvaporation <= 0.01f ? "💧 已锁定持久湿润" : "已恢复自然蒸发");
            });
            TextView dryBtn = StudioUiKit.chip(this, "💨 烘干", false, StudioUiKit.ACCENT_MINT);
            dryBtn.setOnClickListener(v -> {
                options.liquidRain = false;
                renderer.stockingDryAll();
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback("💨 表面液体已完全烘干");
            });
            addRightMargin(wetRow, splashModeBtn, dp(5));
            addRightMargin(wetRow, splashDemoBtn, dp(5));
            addRightMargin(wetRow, rainBtn, dp(5));
            addRightMargin(wetRow, slowBtn, dp(5));
            addRightMargin(wetRow, stayWetBtn, dp(5));
            wetRow.addView(dryBtn);
            wHs.addView(wetRow);
            addBottomMargin(fluidCard, wHs, dp(8));

            /* Tactile Liquid Material Swatches */
            HorizontalScrollView lpHs = new HorizontalScrollView(this);
            lpHs.setHorizontalScrollBarEnabled(false);
            LinearLayout lpRow = new LinearLayout(this);
            lpRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] lpNames = {"清水", "牛奶", "蜂蜜", "玫瑰"};
            int[] lpDots = {0xFF7DD3FC, 0xFFF8FAFC, 0xFFF59E0B, 0xFFF43F5E};
            for (int li = 0; li < lpNames.length; li++) {
                final int lIdx = li;
                LinearLayout sw = StudioUiKit.swatchChip(this, lpNames[li], lpDots[li],
                        options.liquidPresetIdx == li, StudioUiKit.ACCENT_CYAN);
                sw.setOnClickListener(v -> {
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
                addRightMargin(lpRow, sw, dp(6));
            }
            lpHs.addView(lpRow);
            addBottomMargin(fluidCard, lpHs, dp(10));

            StudioUiKit.addStudioSlider(this, fluidCard, "单次水量", 95,
                    Math.round((options.liquidFlow - 0.5f) * 2.5f), StudioUiKit.ACCENT_CYAN,
                    p -> String.format("%.1f ml", 0.5f + p * 0.4f),
                    p -> { options.liquidFlow = 0.5f + p * 0.4f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, fluidCard, "落点扩散", 88,
                    Math.round((options.liquidSpread - 0.008f) * 1000f), StudioUiKit.ACCENT_CYAN,
                    p -> String.format("%.1f cm", (0.008f + p * 0.001f) * 100f),
                    p -> { options.liquidSpread = 0.008f + p * 0.001f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, fluidCard, "黏稠度（越大越缓流）", 70,
                    Math.round((options.liquidViscosity - 1.0f) * 10f), StudioUiKit.ACCENT_CYAN,
                    p -> String.format("×%.1f", 1.0f + p * 0.1f),
                    p -> { options.liquidViscosity = 1.0f + p * 0.1f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, fluidCard, "表面张力（聚珠饱满度）", 120,
                    Math.round((options.liquidSurfaceTension - 0.3f) * 100f), StudioUiKit.ACCENT_CYAN,
                    p -> (30 + p) + "%",
                    p -> { options.liquidSurfaceTension = 0.3f + p * 0.01f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, fluidCard, "浸透吸收", 28,
                    Math.round((options.liquidAbsorption - 0.2f) * 10f), StudioUiKit.ACCENT_CYAN,
                    p -> String.format("×%.1f", 0.2f + p * 0.1f),
                    p -> { options.liquidAbsorption = 0.2f + p * 0.1f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, fluidCard, "自然蒸发", 30,
                    Math.round(options.liquidEvaporation * 10f), StudioUiKit.ACCENT_CYAN,
                    p -> p == 0 ? "恒湿" : String.format("×%.1f", p * 0.1f),
                    p -> { options.liquidEvaporation = p * 0.1f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, fluidCard, "液体浓淡", 100,
                    Math.round(options.liquidOpacity * 100f), StudioUiKit.ACCENT_CYAN,
                    p -> p + "%",
                    p -> { options.liquidOpacity = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            addBottomMargin(sheetBody, fluidCard, dp(10));

            /* ================= Card 2: Optical Stocking & Lace Cuff Lab ================= */
            LinearLayout stockCard = StudioUiKit.sectionCard(this,
                    "🧦 全模态光学丝袜与蕾丝花边",
                    "知更鸟 / VRM / PMX / Demo 通用 · 扇贝波浪花边袜口 · 弹性拉扯与撕裂");

            LinearLayout topRow = new LinearLayout(this);
            topRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView swBtn = StudioUiKit.chip(this, options.stockingOn ? "● 丝袜已穿戴" : "○ 穿上丝袜",
                    options.stockingOn, StudioUiKit.ACCENT_ROSE);
            swBtn.setOnClickListener(v -> {
                options.stockingOn = !options.stockingOn;
                if (options.stockingOn && options.stockingLeft < 0.08f && options.stockingRight < 0.08f) {
                    options.stockingLeft = 0.98f;
                    options.stockingRight = 0.98f;
                }
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback(options.stockingOn ? "🧦 已穿戴光学丝袜" : "已褪下丝袜");
            });
            TextView peelBtn = StudioUiKit.chip(this, "🤏 手动捏脱", false, StudioUiKit.ACCENT_CYAN);
            peelBtn.setOnClickListener(v -> {
                toggleSheet(SHEET_NONE);
                setInteractMode(MODE_INTERACT);
                setInteractSubMode(INTERACT_SUB_PEEL);
            });
            TextView tearModeBtn = StudioUiKit.chip(this, "✂️ 拉扯撕破", false, StudioUiKit.ACCENT_ROSE);
            tearModeBtn.setOnClickListener(v -> {
                toggleSheet(SHEET_NONE);
                setInteractMode(MODE_INTERACT);
                setInteractSubMode(INTERACT_SUB_TEAR);
            });
            LinearLayout.LayoutParams tp1 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            tp1.rightMargin = dp(5);
            LinearLayout.LayoutParams tp2 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            tp2.rightMargin = dp(5);
            topRow.addView(swBtn, tp1);
            topRow.addView(peelBtn, tp2);
            topRow.addView(tearModeBtn, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
            addBottomMargin(stockCard, topRow, dp(6));

            HorizontalScrollView tHs = new HorizontalScrollView(this);
            tHs.setHorizontalScrollBarEnabled(false);
            LinearLayout tearRow = new LinearLayout(this);
            tearRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView tearP1 = StudioUiKit.chip(this, "⚡ 轻度战损", options.stockingTearPreset == 1, StudioUiKit.ACCENT_ROSE);
            tearP1.setOnClickListener(v -> {
                options.stockingOn = true;
                options.stockingTearPreset = 1;
                renderer.presetStockingTears(1);
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback("⚡ 已应用轻度战损撕裂");
            });
            TextView tearP2 = StudioUiKit.chip(this, "💥 深度撕裂", options.stockingTearPreset == 2, StudioUiKit.ACCENT_ROSE);
            tearP2.setOnClickListener(v -> {
                options.stockingOn = true;
                options.stockingTearPreset = 2;
                renderer.presetStockingTears(2);
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback("💥 已应用双腿深度撕裂");
            });
            TextView tearFix = StudioUiKit.chip(this, "🧵 缝补复原", false, StudioUiKit.ACCENT_MINT);
            tearFix.setOnClickListener(v -> {
                options.stockingTearPreset = 0;
                renderer.clearStockingTears();
                ModelLibraryManager.saveOptions(this, options);
                refreshSheetContent();
                showFeedback("🧵 已缝补复原丝袜");
            });
            addRightMargin(tearRow, tearP1, dp(5));
            addRightMargin(tearRow, tearP2, dp(5));
            tearRow.addView(tearFix);
            tHs.addView(tearRow);
            addBottomMargin(stockCard, tHs, dp(8));

            /* Quick Wear Height Presets */
            HorizontalScrollView qHs = new HorizontalScrollView(this);
            qHs.setHorizontalScrollBarEnabled(false);
            LinearLayout qRow = new LinearLayout(this);
            qRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] qLabels = {"全穿", "大腿", "过膝", "脚踝", "全脱"};
            float[] qLvls = {0.98f, 0.76f, 0.54f, 0.18f, 0.0f};
            for (int qi = 0; qi < qLabels.length; qi++) {
                final float lvl = qLvls[qi];
                final String ql = qLabels[qi];
                boolean near = Math.abs(options.stockingLeft - lvl) < 0.06f && Math.abs(options.stockingRight - lvl) < 0.06f;
                TextView qc = StudioUiKit.chip(this, ql, near, StudioUiKit.ACCENT_ROSE);
                qc.setOnClickListener(v -> {
                    options.stockingOn = lvl > 0.01f;
                    options.stockingLeft = lvl;
                    options.stockingRight = lvl;
                    syncStockingToEngine(true);
                    refreshSheetContent();
                    showFeedback("🧦 丝袜停靠位置：" + ql);
                });
                addRightMargin(qRow, qc, dp(5));
            }
            qHs.addView(qRow);
            addBottomMargin(stockCard, qHs, dp(8));

            /* 6 Fabric Color Swatches */
            HorizontalScrollView cHs = new HorizontalScrollView(this);
            cHs.setHorizontalScrollBarEnabled(false);
            LinearLayout cRow = new LinearLayout(this);
            cRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] cNames = {"黑丝", "肉丝", "白丝", "灰丝", "咖啡", "紫丝"};
            int[] cDots = {0xFF1F2430, 0xFFD9A68C, 0xFFF1F5F9, 0xFF7B8498, 0xFF7C523D, 0xFF8B5CF6};
            for (int ci = 0; ci < cNames.length; ci++) {
                final int cIdx = ci;
                LinearLayout cc = StudioUiKit.swatchChip(this, cNames[ci], cDots[ci],
                        options.stockingColorIdx == ci, StudioUiKit.ACCENT_ROSE);
                cc.setOnClickListener(v -> {
                    options.stockingOn = true;
                    options.stockingColorIdx = cIdx;
                    syncStockingToEngine(true);
                    refreshSheetContent();
                    showFeedback("🧦 已切换色系：" + cNames[cIdx]);
                });
                addRightMargin(cRow, cc, dp(5));
            }
            cHs.addView(cRow);
            addBottomMargin(stockCard, cHs, dp(8));

            /* 8 Hosiery & Sock Material Styles (Pantyhose 2.0, Floral Lace, Ribbed, Fishnet, Combed Cotton, Velvet, Knit Slouch, Silk Garter) */
            HorizontalScrollView sHs = new HorizontalScrollView(this);
            sHs.setHorizontalScrollBarEnabled(false);
            LinearLayout sRow = new LinearLayout(this);
            sRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] sNames = {
                    "连裤丝袜", "🌸 花边过膝", "中筒竖纹", "菱形渔网",
                    "🧦 精梳纯棉", "✨ 天鹅绒", "🎀 针织堆堆袜", "💃 丝绸吊带"
            };
            for (int si = 0; si < sNames.length; si++) {
                final int sIdx = si;
                final String sLabel = sNames[si];
                TextView sc = StudioUiKit.chip(this, sLabel, options.stockingStyle == si, StudioUiKit.ACCENT_ROSE);
                sc.setOnClickListener(v -> {
                    options.stockingOn = true;
                    options.stockingStyle = sIdx;
                    if (sIdx == 0) {
                        options.stockingLeft = 0.98f;
                        options.stockingRight = 0.98f;
                        options.liquidAbsorption = 1.00f;
                    } else if (sIdx == 1) {
                        if (options.stockingLeft > 0.80f) {
                            options.stockingLeft = 0.74f;
                            options.stockingRight = 0.74f;
                        }
                        options.liquidAbsorption = 1.00f;
                    } else if (sIdx == 2) {
                        if (options.stockingLeft > 0.56f) {
                            options.stockingLeft = 0.46f;
                            options.stockingRight = 0.46f;
                        }
                        options.liquidAbsorption = 1.05f;
                    } else if (sIdx == 3) {
                        if (options.stockingLeft > 0.82f) {
                            options.stockingLeft = 0.75f;
                            options.stockingRight = 0.75f;
                        }
                        options.liquidAbsorption = 0.80f;
                    } else if (sIdx == 4) {
                        options.stockingLeft = 0.44f;
                        options.stockingRight = 0.44f;
                        options.stockingDenier = 0.88f;
                        options.liquidAbsorption = 2.15f;
                    } else if (sIdx == 5) {
                        options.stockingLeft = 0.98f;
                        options.stockingRight = 0.98f;
                        options.stockingDenier = 0.72f;
                        options.liquidAbsorption = 1.45f;
                    } else if (sIdx == 6) {
                        options.stockingLeft = 0.38f;
                        options.stockingRight = 0.38f;
                        options.stockingDenier = 0.92f;
                        options.liquidAbsorption = 2.35f;
                    } else if (sIdx == 7) {
                        options.stockingLeft = 0.72f;
                        options.stockingRight = 0.72f;
                        options.stockingDenier = 0.34f;
                        options.liquidAbsorption = 0.90f;
                    }
                    syncStockingToEngine(true);
                    refreshSheetContent();
                    showFeedback("🧦 已切换材质款式：" + sLabel);
                });
                addRightMargin(sRow, sc, dp(5));
            }
            sHs.addView(sRow);
            addBottomMargin(stockCard, sHs, dp(10));

            StudioUiKit.addStudioSlider(this, stockCard, "丹尼尔厚度（透肉 ↔ 哑光）", 100,
                    Math.round(options.stockingDenier * 100f), StudioUiKit.ACCENT_ROSE,
                    p -> Math.round(5 + (p / 100f) * 115) + "D",
                    p -> { options.stockingOn = true; options.stockingDenier = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, stockCard, "左腿停靠高度", 100,
                    Math.round(options.stockingLeft * 100f), StudioUiKit.ACCENT_ROSE,
                    p -> p + "%",
                    p -> { options.stockingOn = true; options.stockingLeft = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, stockCard, "右腿停靠高度", 100,
                    Math.round(options.stockingRight * 100f), StudioUiKit.ACCENT_ROSE,
                    p -> p + "%",
                    p -> { options.stockingOn = true; options.stockingRight = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            addBottomMargin(sheetBody, stockCard, dp(10));

            /* ================= Card 3: Fabric Physics & Garment Peel ================= */
            LinearLayout physCard = StudioUiKit.sectionCard(this,
                    "✦ 弹性织物物理 & 衣物半脱",
                    "精细调节拉扯回弹、撕裂韧性与上衣裙摆悬停进度");

            LinearLayout physRow = new LinearLayout(this);
            physRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView wrkBtn = StudioUiKit.chip(this, options.stockingPullWrinkles ? "✓ 拉扯褶皱" : "拉扯褶皱",
                    options.stockingPullWrinkles, StudioUiKit.ACCENT_CYAN);
            wrkBtn.setOnClickListener(v -> {
                options.stockingPullWrinkles = !options.stockingPullWrinkles;
                syncStockingToEngine(true);
                refreshSheetContent();
            });
            TextView rstPhysBtn = StudioUiKit.chip(this, "↺ 默认物理", false, StudioUiKit.ACCENT_CYAN);
            rstPhysBtn.setOnClickListener(v -> {
                options.stockingStiffness = 0.50f;
                options.stockingToughness = 0.50f;
                options.stockingRunTendency = 1.00f;
                options.stockingTension = 1.00f;
                options.stockingAdhesion = 0.12f;
                options.stockingPullWrinkles = true;
                syncStockingToEngine(true);
                refreshSheetContent();
                showFeedback("✓ 已恢复默认丝袜物理参数");
            });
            addRightMargin(physRow, wrkBtn, dp(6));
            physRow.addView(rstPhysBtn);
            addBottomMargin(physCard, physRow, dp(8));

            StudioUiKit.addStudioSlider(this, physCard, "弹性回复", 100,
                    Math.round(options.stockingStiffness * 100f), StudioUiKit.ACCENT_CYAN,
                    p -> p + "%",
                    p -> { options.stockingStiffness = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, physCard, "韧性极限（越低越易撕破）", 100,
                    Math.round(options.stockingToughness * 100f), StudioUiKit.ACCENT_CYAN,
                    p -> p + "%",
                    p -> { options.stockingToughness = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, physCard, "脱丝延展", 200,
                    Math.round(options.stockingRunTendency * 100f), StudioUiKit.ACCENT_CYAN,
                    p -> p + "%",
                    p -> { options.stockingRunTendency = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, physCard, "织物预张力", 200,
                    Math.round(options.stockingTension * 100f), StudioUiKit.ACCENT_CYAN,
                    p -> p + "%",
                    p -> { options.stockingTension = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, physCard, "肌肤贴合度", 100,
                    Math.round(options.stockingAdhesion * 100f), StudioUiKit.ACCENT_CYAN,
                    p -> p + "%",
                    p -> { options.stockingAdhesion = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, physCard, "上衣褪下进度", 100,
                    Math.round(options.outerPeel * 100f), StudioUiKit.ACCENT_ROSE,
                    p -> p + "%",
                    p -> { options.outerPeel = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));
            StudioUiKit.addStudioSlider(this, physCard, "裙摆褪下进度", 100,
                    Math.round(options.skirtPeel * 100f), StudioUiKit.ACCENT_ROSE,
                    p -> p + "%",
                    p -> { options.skirtPeel = p / 100f; syncStockingToEngine(false); },
                    () -> syncStockingToEngine(true));

            TextView rstWear = makeActionRowBtn("↺ 一键复原全部衣着与丝袜", StudioUiKit.ACCENT_CYAN_BG);
            rstWear.setBackground(StudioUiKit.glassRect(this, StudioUiKit.ACCENT_CYAN_BG, StudioUiKit.ACCENT_CYAN_LINE, 12));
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
                showFeedback("✓ 已复原全部衣着与丝袜");
            });
            physCard.addView(rstWear);
            sheetBody.addView(physCard);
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
            sheetTitle.setText("⚙ 镜头 · 画质 · 桌面同步");

            /* Card 1: Unrestricted 360 Camera Angles */
            LinearLayout camCard = StudioUiKit.sectionCard(this,
                    "📷 无极自由镜头",
                    "支持 360° 全方向环绕、双指世界支点平移与微距缩放");
            HorizontalScrollView camHs = new HorizontalScrollView(this);
            camHs.setHorizontalScrollBarEnabled(false);
            LinearLayout camRow = new LinearLayout(this);
            camRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] cams = { "正面全景", "半身", "面部特写", "背面", "右侧面", "俯视", "仰视" };
            for (int i = 0; i < cams.length; i++) {
                final int ci = i;
                TextView c = StudioUiKit.chip(this, cams[i], !options.hasCustomCam && options.camPreset == ci, StudioUiKit.ACCENT_CYAN);
                c.setOnClickListener(v -> {
                    options.camPreset = ci;
                    options.hasCustomCam = false;
                    ModelLibraryManager.saveOptions(this, options);
                    renderer.preset(ci);
                    refreshSheetContent();
                    showFeedback("📷 镜头：" + cams[ci]);
                });
                addRightMargin(camRow, c, dp(5));
            }
            camHs.addView(camRow);
            camCard.addView(camHs);
            addBottomMargin(sheetBody, camCard, dp(8));

            /* Card 2: Wallpaper Sync */
            LinearLayout wpCard = StudioUiKit.sectionCard(this,
                    "⚡ 动态壁纸同步",
                    "将当前模型、服装、丝液与镜头同步至桌面及锁屏");
            TextView wpRootBtn = makeActionRowBtn("⚡ Root 一键全桌面 + 锁屏直设", StudioUiKit.ACCENT_MINT_BG);
            wpRootBtn.setBackground(StudioUiKit.glassRect(this, StudioUiKit.ACCENT_MINT_BG, 0x8834D399, 12));
            wpRootBtn.setOnClickListener(v -> applyRootFullWallpaper());
            wpCard.addView(wpRootBtn);

            TextView repairLockBtn = makeActionRowBtn("🧹 清除锁屏旧静态底图残留", StudioUiKit.ACCENT_AMBER_BG);
            repairLockBtn.setBackground(StudioUiKit.glassRect(this, StudioUiKit.ACCENT_AMBER_BG, 0x77FBBF24, 12));
            repairLockBtn.setOnClickListener(v -> confirmAndRepairLockStaticResidue());
            wpCard.addView(repairLockBtn);

            LinearLayout wpSubRow = new LinearLayout(this);
            wpSubRow.setOrientation(LinearLayout.HORIZONTAL);
            TextView sysPickBtn = StudioUiKit.chip(this, "📱 系统预览", false, StudioUiKit.ACCENT_CYAN);
            sysPickBtn.setOnClickListener(v -> launchLiveWallpaperPicker());
            TextView diagBtn = StudioUiKit.chip(this, "🔧 Root诊断", false, StudioUiKit.ACCENT_AMBER);
            diagBtn.setOnClickListener(v -> showRootWallpaperDiagnostics());
            LinearLayout.LayoutParams lp1 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            lp1.rightMargin = dp(6);
            wpSubRow.addView(sysPickBtn, lp1);
            wpSubRow.addView(diagBtn, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
            wpCard.addView(wpSubRow);
            addBottomMargin(sheetBody, wpCard, dp(8));

            /* Card 3: Render Quality & CAS Sharpening */
            LinearLayout qCard = StudioUiKit.sectionCard(this,
                    "✦ 渲染画质与细节锐化",
                    "平衡性能、抗锯齿与二次元发丝锐度");
            LinearLayout qRow = new LinearLayout(this);
            qRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] qLabels = { "1080P 省电", "2K 锐清", "4K 极致" };
            for (int i = 0; i < 3; i++) {
                final int qi = i;
                TextView qb = StudioUiKit.chip(this, qLabels[i], options.qualityLevel == i, StudioUiKit.ACCENT_CYAN);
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
            addBottomMargin(qCard, qRow, dp(8));

            StudioUiKit.addStudioSlider(this, qCard, "CAS 细节锐化", 100,
                    Math.round(options.sharpen * 100), StudioUiKit.ACCENT_CYAN,
                    p -> p + "%",
                    p -> {
                        options.sharpen = p / 100f;
                        renderer.requestUpdateOptions(options);
                    },
                    () -> ModelLibraryManager.saveOptions(MainActivity.this, options));
            addBottomMargin(sheetBody, qCard, dp(8));

            /* Card 4: Studio 360 Lighting, Color Temp, Soft Anime Bloom & Studio DOF */
            LinearLayout lightCard = StudioUiKit.sectionCard(this,
                    "💡 摄影棚主光 · 辉光 · 景深",
                    "360° 实时主光方向 · 柔和二次元 Bloom · 棚拍人像景深虚化");
            LinearLayout tempRow = new LinearLayout(this);
            tempRow.setOrientation(LinearLayout.HORIZONTAL);
            String[] tLabels = { "☀ 日光", "🌅 暖金", "❄ 冰蓝", "⚡ 霓虹" };
            float[] tVals = { 0.0f, 0.72f, -0.72f, 2.0f };
            int[] tAccs = { StudioUiKit.ACCENT_CYAN, StudioUiKit.ACCENT_AMBER, StudioUiKit.ACCENT_CYAN, StudioUiKit.ACCENT_ROSE };
            for (int ti = 0; ti < tLabels.length; ti++) {
                final float tv = tVals[ti];
                final String tLbl = tLabels[ti];
                boolean active = Math.abs(options.lightTemp - tv) < 0.15f;
                TextView tb = StudioUiKit.chip(this, tLbl, active, tAccs[ti]);
                tb.setOnClickListener(v -> {
                    options.lightTemp = tv;
                    renderer.setStudioLighting(options.lightAzim, options.lightElev,
                            options.lightTemp, options.bloomStrength, options.dofStrength);
                    ModelLibraryManager.saveOptions(this, options);
                    refreshSheetContent();
                    showFeedback("💡 色温风格：" + tLbl);
                });
                LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
                if (ti < tLabels.length - 1) tlp.rightMargin = dp(5);
                tempRow.addView(tb, tlp);
            }
            addBottomMargin(lightCard, tempRow, dp(8));

            StudioUiKit.addStudioSlider(this, lightCard, "主光水平方位 (360°)", 360,
                    Math.round(options.lightAzim + 180f), StudioUiKit.ACCENT_AMBER,
                    p -> (p - 180) + "°",
                    p -> {
                        options.lightAzim = p - 180f;
                        renderer.setStudioLighting(options.lightAzim, options.lightElev,
                                options.lightTemp, options.bloomStrength, options.dofStrength);
                    },
                    () -> ModelLibraryManager.saveOptions(MainActivity.this, options));
            StudioUiKit.addStudioSlider(this, lightCard, "主光仰角（顶光 ↔ 侧逆光）", 95,
                    Math.round(options.lightElev + 15f), StudioUiKit.ACCENT_AMBER,
                    p -> (p - 15) + "°",
                    p -> {
                        options.lightElev = p - 15f;
                        renderer.setStudioLighting(options.lightAzim, options.lightElev,
                                options.lightTemp, options.bloomStrength, options.dofStrength);
                    },
                    () -> ModelLibraryManager.saveOptions(MainActivity.this, options));
            StudioUiKit.addStudioSlider(this, lightCard, "柔和二次元辉光 (Anime Bloom)", 100,
                    Math.round(options.bloomStrength * 100f), StudioUiKit.ACCENT_ROSE,
                    p -> p + "%",
                    p -> {
                        options.bloomStrength = p / 100f;
                        renderer.setStudioLighting(options.lightAzim, options.lightElev,
                                options.lightTemp, options.bloomStrength, options.dofStrength);
                    },
                    () -> ModelLibraryManager.saveOptions(MainActivity.this, options));
            StudioUiKit.addStudioSlider(this, lightCard, "棚拍浅景深虚化 (Studio DOF)", 100,
                    Math.round(options.dofStrength * 100f), StudioUiKit.ACCENT_CYAN,
                    p -> p + "%",
                    p -> {
                        options.dofStrength = p / 100f;
                        renderer.setStudioLighting(options.lightAzim, options.lightElev,
                                options.lightTemp, options.bloomStrength, options.dofStrength);
                    },
                    () -> ModelLibraryManager.saveOptions(MainActivity.this, options));
            addBottomMargin(sheetBody, lightCard, dp(8));

            /* Toggle chips grid */
            addSettingToggleRow(
                    "背景: " + themeName(options.bgTheme), () -> options.bgTheme = (options.bgTheme + 1) % 3,
                    "帧率上限: " + options.fpsCap + " FPS", () -> {
                        options.fpsCap = (options.fpsCap == 30) ? 60
                                : (options.fpsCap == 60 ? 90 : (options.fpsCap == 90 ? 120 : 30));
                        applyPreferredRefreshRate(options.fpsCap);
                    }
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
        tv.setSingleLine(true);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.2f);
        tv.setPadding(dp(13), dp(6), dp(13), dp(6));
        styleSegBtn(tv, active);
        return tv;
    }

    private void styleSegBtn(TextView tv, boolean active) {
        tv.setTextColor(active ? 0xFFFFFFFF : StudioUiKit.TEXT_SECONDARY);
        tv.setTypeface(active ? android.graphics.Typeface.DEFAULT_BOLD : android.graphics.Typeface.DEFAULT);
        tv.setBackground(active
                ? StudioUiKit.glassRect(this, StudioUiKit.ACCENT_CYAN_BG, StudioUiKit.ACCENT_CYAN_LINE, 14)
                : null);
    }

    private TextView makeActionRowBtn(String text, int bg) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(StudioUiKit.TEXT_PRIMARY);
        tv.setGravity(Gravity.CENTER);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.8f);
        tv.setPadding(dp(10), dp(10), dp(10), dp(10));
        int fill = (bg == StudioUiKit.GLASS_PILL_IDLE || (bg >>> 24) < 0x80)
                ? bg : ((bg & 0x00FFFFFF) | 0x38000000);
        int stroke = (bg == StudioUiKit.GLASS_PILL_IDLE)
                ? StudioUiKit.HAIRLINE : ((bg & 0x00FFFFFF) | 0x80000000);
        tv.setBackground(StudioUiKit.glassRect(this, fill, stroke, 12));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = dp(7);
        tv.setLayoutParams(lp);
        return tv;
    }

    private TextView makeGridChip(String text, int bg, int fg) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(fg);
        tv.setGravity(Gravity.CENTER);
        tv.setSingleLine(true);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.2f);
        tv.setPadding(dp(8), dp(8), dp(8), dp(8));
        boolean isIdleDark = (bg == 0xFF162440 || bg == 0xFF1C2942 || bg == 0xFF1A2540 || bg == 0xFF233252 || bg == StudioUiKit.GLASS_PILL_IDLE);
        tv.setBackground(StudioUiKit.glassRect(this,
                isIdleDark ? StudioUiKit.GLASS_PILL_IDLE : ((bg & 0x00FFFFFF) | 0x44000000),
                isIdleDark ? StudioUiKit.HAIRLINE : ((bg & 0x00FFFFFF) | 0x88000000),
                12));
        return tv;
    }

    private TextView makeChip(String text, int bg, int fg) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(fg);
        tv.setSingleLine(true);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f);
        tv.setPadding(dp(10), dp(6), dp(10), dp(6));
        boolean isIdleDark = (bg == 0xFF162440 || bg == 0xFF1C2942 || bg == 0xFF1A2540 || bg == 0xFF28375E || bg == 0xFF233252);
        tv.setBackground(StudioUiKit.glassRect(this,
                isIdleDark ? StudioUiKit.GLASS_PILL_IDLE : ((bg & 0x00FFFFFF) | 0x40000000),
                isIdleDark ? StudioUiKit.HAIRLINE : ((bg & 0x00FFFFFF) | 0x88000000),
                15));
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
        tv.setTextColor(StudioUiKit.TEXT_SECONDARY);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f);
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
        gd.setStroke(Math.max(1, dp(1)), stroke);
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

    private void applyOneTapScenePreset(int preset) {
        if (renderer == null) return;
        if (preset == 0) {
            /* 🌧 雨后湿润 */
            options.stockingOn = true;
            options.stockingColorIdx = 0;
            options.stockingStyle = 1;
            options.stockingDenier = 0.34f;
            options.stockingLeft = 0.75f;
            options.stockingRight = 0.75f;
            options.liquidPresetIdx = 0;
            options.liquidOpacity = 0.08f;
            options.liquidViscosity = 1.35f;
            options.liquidEvaporation = 0.0f;
            options.liquidRain = true;
            options.lightAzim = -36f;
            options.lightElev = 42f;
            options.lightTemp = -0.45f;
            options.bloomStrength = 0.30f;
            options.dofStrength = 0.22f;
            syncStockingToEngine(false);
            renderer.setStudioLighting(options.lightAzim, options.lightElev,
                    options.lightTemp, options.bloomStrength, options.dofStrength);
            renderer.stockingSplashDemo();
            ModelLibraryManager.saveOptions(this, options);
            refreshSheetContent();
            showFeedback("🌧 已切换「雨后湿润」情景（细雨 + 冰蓝棚光 + 蕾丝湿丝）");
        } else if (preset == 1) {
            /* 🌸 蕾丝过膝 */
            options.stockingOn = true;
            options.stockingColorIdx = 0;
            options.stockingStyle = 1;
            options.stockingDenier = 0.38f;
            options.stockingLeft = 0.75f;
            options.stockingRight = 0.75f;
            options.liquidRain = false;
            options.lightAzim = 32f;
            options.lightElev = 30f;
            options.lightTemp = 0.18f;
            options.bloomStrength = 0.24f;
            options.dofStrength = 0.18f;
            syncStockingToEngine(false);
            renderer.setStudioLighting(options.lightAzim, options.lightElev,
                    options.lightTemp, options.bloomStrength, options.dofStrength);
            ModelLibraryManager.saveOptions(this, options);
            refreshSheetContent();
            showFeedback("🌸 已切换「蕾丝过膝」情景（扇贝波浪刺绣花边袜口）");
        } else if (preset == 2) {
            /* 🖤 连裤丝袜 2.0 */
            options.stockingOn = true;
            options.stockingColorIdx = 0;
            options.stockingStyle = 0;
            options.stockingDenier = 0.36f;
            options.stockingLeft = 0.98f;
            options.stockingRight = 0.98f;
            options.liquidAbsorption = 1.00f;
            options.liquidRain = false;
            options.lightAzim = 34f;
            options.lightElev = 28f;
            options.lightTemp = 0.12f;
            options.bloomStrength = 0.24f;
            options.dofStrength = 0.20f;
            syncStockingToEngine(false);
            renderer.setStudioLighting(options.lightAzim, options.lightElev,
                    options.lightTemp, options.bloomStrength, options.dofStrength);
            ModelLibraryManager.saveOptions(this, options);
            refreshSheetContent();
            showFeedback("🖤 已切换「连裤丝袜 2.0」（高弹罗纹腰头 + 提臀三角档 + 纵缝）");
        } else if (preset == 3) {
            /* 🧦 学院湿棉袜 */
            options.stockingOn = true;
            options.stockingColorIdx = 2; /* pure white cotton with navy academy stripes */
            options.stockingStyle = 4;
            options.stockingDenier = 0.88f;
            options.stockingLeft = 0.46f;
            options.stockingRight = 0.46f;
            options.liquidPresetIdx = 0;
            options.liquidOpacity = 0.08f;
            options.liquidViscosity = 1.15f;
            options.liquidAbsorption = 2.20f;
            options.liquidEvaporation = 0.0f;
            options.liquidRain = false;
            options.lightAzim = 28f;
            options.lightElev = 34f;
            options.lightTemp = 0.08f;
            options.bloomStrength = 0.22f;
            options.dofStrength = 0.18f;
            syncStockingToEngine(false);
            renderer.setStudioLighting(options.lightAzim, options.lightElev,
                    options.lightTemp, options.bloomStrength, options.dofStrength);
            renderer.stockingSplashDemo();
            ModelLibraryManager.saveOptions(this, options);
            refreshSheetContent();
            showFeedback("🧦 已切换「学院湿棉袜」（双杠罗纹精梳纯棉 + 亲水暗斑浸润）");
        } else if (preset == 4) {
            /* 💧 微醺张口 */
            renderer.setManualExpr(8, 0.58f);  /* UNI_E_AA open mouth */
            renderer.setManualExpr(25, 0.36f); /* UNI_E_EYE_HALF_CLOSE */
            options.liquidPresetIdx = 1;
            options.liquidOpacity = 0.88f;
            options.liquidViscosity = 2.8f;
            options.liquidEvaporation = 0.0f;
            options.liquidRain = false;
            options.lightAzim = 24f;
            options.lightElev = 26f;
            options.lightTemp = 0.48f;
            options.bloomStrength = 0.36f;
            options.dofStrength = 0.38f;
            syncStockingToEngine(false);
            renderer.setStudioLighting(options.lightAzim, options.lightElev,
                    options.lightTemp, options.bloomStrength, options.dofStrength);
            renderer.preset(2);
            renderer.stockingSplashAt(0.50f, 0.36f);
            ModelLibraryManager.saveOptions(this, options);
            refreshSheetContent();
            showFeedback("💧 已切换「微醺张口」特写（张口黏稠拉丝 + 暖金柔光）");
        } else if (preset == 5) {
            /* ✨ 棚拍特写 */
            options.lightAzim = 52f;
            options.lightElev = 24f;
            options.lightTemp = 0.38f;
            options.bloomStrength = 0.44f;
            options.dofStrength = 0.48f;
            renderer.setStudioLighting(options.lightAzim, options.lightElev,
                    options.lightTemp, options.bloomStrength, options.dofStrength);
            renderer.preset(1);
            ModelLibraryManager.saveOptions(this, options);
            refreshSheetContent();
            showFeedback("✨ 已切换「棚拍特写」黄金侧光 + 二次元辉光 + 浅景深");
        } else {
            /* ↺ 还原默认 */
            options.liquidRain = false;
            options.liquidSlowMo = false;
            options.liquidEvaporation = 0.45f;
            options.lightAzim = 28f;
            options.lightElev = 32f;
            options.lightTemp = 0.0f;
            options.bloomStrength = 0.18f;
            options.dofStrength = 0.0f;
            renderer.stockingDryAll();
            renderer.resetManualExpr();
            renderer.setStudioLighting(options.lightAzim, options.lightElev,
                    options.lightTemp, options.bloomStrength, options.dofStrength);
            renderer.preset(0);
            syncStockingToEngine(true);
            refreshSheetContent();
            showFeedback("↺ 已还原默认日光棚拍与干燥状态");
        }
    }

    /* ==================== v3.9.88 Custom Looping Keyframe Animation Studio ==================== */

    private LinearLayout buildAnimStudioBar() {
        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.VERTICAL);
        bar.setPadding(dp(10), dp(8), dp(10), dp(8));
        bar.setBackground(StudioUiKit.glassRect(this, StudioUiKit.GLASS_BAR, StudioUiKit.HAIRLINE, 16));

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

    /** Negotiates native 60/90/120Hz display refresh rate via Window & Surface.setFrameRate (no Thread.sleep). */
    private void applyPreferredRefreshRate(int fpsCap) {
        try {
            float targetFps = (fpsCap >= 24) ? (float) fpsCap : 120.0f;
            Window w = getWindow();
            if (w != null) {
                WindowManager.LayoutParams lp = w.getAttributes();
                if (lp != null && Math.abs(lp.preferredRefreshRate - targetFps) > 0.5f) {
                    lp.preferredRefreshRate = targetFps;
                    w.setAttributes(lp);
                }
            }
            if (glView != null && glView.getHolder() != null) {
                Surface s = glView.getHolder().getSurface();
                if (s != null && s.isValid()) {
                    if (Build.VERSION.SDK_INT >= 31) {
                        s.setFrameRate(targetFps, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT,
                                Surface.CHANGE_FRAME_RATE_ONLY_IF_SEAMLESS);
                    } else if (Build.VERSION.SDK_INT >= 30) {
                        s.setFrameRate(targetFps, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
                    }
                }
            }
        } catch (Throwable ignored) {}
    }
}
