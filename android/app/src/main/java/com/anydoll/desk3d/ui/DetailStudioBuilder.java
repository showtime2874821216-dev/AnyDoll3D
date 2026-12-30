package com.anydoll.desk3d.ui;

import android.content.Context;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import com.anydoll.desk3d.engine.DollGlRenderer;
import com.anydoll.desk3d.engine.NativeDollEngine;

import java.util.Locale;

/**
 * v3.9.90 Precision Facial (Eyebrow/Eye/Gaze/Mouth/Lips/Corners), Full-Palm & 30-Finger
 * (Single-Hand/Both), Foot/Toe (Single-Foot/Both), and One-Click L/R Mirror Studio UI.
 */
public final class DetailStudioBuilder {

    public interface HostCallback {
        void onFeedback(String msg);
        void onPoseMutated();
        void onRefreshSheet();
    }

    public static final int TAB_FACE = 0;
    public static final int TAB_HAND = 1;
    public static final int TAB_TOE  = 2;

    /* Exact UniExprSlot constants matching engine/universal/anydoll_types.h */
    private static final int E_BLINK          = 0;
    private static final int E_BLINK_L        = 1;
    private static final int E_BLINK_R        = 2;
    private static final int E_AA             = 8;
    private static final int E_IH             = 9;
    private static final int E_OU             = 10;
    private static final int E_EE             = 11;
    private static final int E_OH             = 12;
    private static final int E_BROW_L_UP      = 13;
    private static final int E_BROW_R_UP      = 14;
    private static final int E_BROW_L_DOWN    = 15;
    private static final int E_BROW_R_DOWN    = 16;
    private static final int E_BROW_L_ANGRY   = 17;
    private static final int E_BROW_R_ANGRY   = 18;
    private static final int E_BROW_L_SAD     = 19;
    private static final int E_BROW_R_SAD     = 20;
    private static final int E_BROW_L_RELAX   = 21;
    private static final int E_BROW_R_RELAX   = 22;
    private static final int E_EYE_L_WIDE     = 23;
    private static final int E_EYE_R_WIDE     = 24;
    private static final int E_EYE_HALF_CLOSE = 25;
    private static final int E_EYE_ANGRY      = 26;
    private static final int E_EYE_SAD        = 27;
    private static final int E_EYE_SMILE      = 28;
    private static final int E_MTH_SHOUT      = 29;
    private static final int E_MTH_LAUGH      = 30;
    private static final int E_MTH_L_UP       = 31;
    private static final int E_MTH_R_UP       = 32;
    private static final int E_MTH_L_DOWN     = 33;
    private static final int E_MTH_R_DOWN     = 34;
    private static final int E_MTH_L_OUT      = 35;
    private static final int E_MTH_R_OUT      = 36;
    private static final int E_MTH_L_IN       = 37;
    private static final int E_MTH_R_IN       = 38;
    private static final int E_MTH_UP         = 39;
    private static final int E_MTH_DOWN       = 40;
    private static final int E_MTH_LEFT       = 41;
    private static final int E_MTH_RIGHT      = 42;
    private static final int E_TOOTH_SHOW     = 43;

    private static final String[] HAND_PRESETS = {
            "自然", "张开", "握拳", "比耶 V", "点赞", "指点", "OK", "兰花指", "比心"
    };
    private static final String[] FINGER_NAMES = {
            "👍 拇指", "☝ 食指", "🖕 中指", "💍 无名", "🤙 小指"
    };
    private static final String[] TOE_PRESETS = {
            "自然", "蜷缩", "上翘", "踮脚", "张趾"
    };

    /* Persistent selection state across refreshes */
    private int activeTab = TAB_FACE;
    private int browSide = NativeDollEngine.SIDE_BOTH;
    private int eyeSide = NativeDollEngine.SIDE_BOTH;
    private int cornerSide = NativeDollEngine.SIDE_BOTH;
    private int handSide = NativeDollEngine.SIDE_LEFT;
    private int selectedFinger = 0; /* 0..4 */
    private int toeSide = NativeDollEngine.SIDE_LEFT;

    public int getActiveTab() {
        return activeTab;
    }

    public void setActiveTab(int tab) {
        if (tab >= TAB_FACE && tab <= TAB_TOE) activeTab = tab;
    }

    public void selectHandFinger(int side, int fingerIdx) {
        activeTab = TAB_HAND;
        handSide = side;
        if (fingerIdx >= 0 && fingerIdx < 5) selectedFinger = fingerIdx;
    }

    public void selectToeSide(int side) {
        activeTab = TAB_TOE;
        toeSide = side;
    }

    public void build(Context ctx, LinearLayout container, DollGlRenderer renderer, HostCallback cb) {
        container.removeAllViews();

        /* Top Tab Selector + Global Mirror */
        HorizontalScrollView tabHs = new HorizontalScrollView(ctx);
        tabHs.setHorizontalScrollBarEnabled(false);
        LinearLayout tabRow = new LinearLayout(ctx);
        tabRow.setOrientation(LinearLayout.HORIZONTAL);
        tabRow.setPadding(0, 0, 0, dp(ctx, 8));

        addTabChip(ctx, tabRow, "🎭 面部表情", activeTab == TAB_FACE, () -> {
            activeTab = TAB_FACE;
            cb.onRefreshSheet();
        });
        addTabChip(ctx, tabRow, "🖐 手掌手指", activeTab == TAB_HAND, () -> {
            activeTab = TAB_HAND;
            cb.onRefreshSheet();
        });
        addTabChip(ctx, tabRow, "🦶 脚趾控制", activeTab == TAB_TOE, () -> {
            activeTab = TAB_TOE;
            cb.onRefreshSheet();
        });

        TextView mirrorAllBtn = makeChip(ctx, "⇄ 全身镜像", 0xFF6D28D9, 0xFFF5F3FF);
        mirrorAllBtn.setOnClickListener(v -> {
            renderer.mirrorPose(NativeDollEngine.MIRROR_ALL);
            cb.onPoseMutated();
            cb.onRefreshSheet();
            cb.onFeedback("⇄ 已一键镜像全身 / 手脚 / 面部姿势");
        });
        addRightMargin(tabRow, mirrorAllBtn, dp(ctx, 6));

        tabHs.addView(tabRow);
        container.addView(tabHs);

        if (activeTab == TAB_FACE) {
            buildFaceTab(ctx, container, renderer, cb);
        } else if (activeTab == TAB_HAND) {
            buildHandTab(ctx, container, renderer, cb);
        } else {
            buildToeTab(ctx, container, renderer, cb);
        }
    }

    /* ======================== TAB 0: FACIAL & GAZE ======================== */
    private void buildFaceTab(Context ctx, LinearLayout box, DollGlRenderer renderer, HostCallback cb) {
        LinearLayout actionRow = new LinearLayout(ctx);
        actionRow.setOrientation(LinearLayout.HORIZONTAL);
        actionRow.setPadding(0, 0, 0, dp(ctx, 6));

        TextView mirrorFace = makeChip(ctx, "⇄ 镜像左右表情", 0xFF1D4ED8, 0xFFE0F2FE);
        mirrorFace.setOnClickListener(v -> {
            renderer.mirrorPose(NativeDollEngine.MIRROR_FACE);
            cb.onRefreshSheet();
            cb.onFeedback("⇄ 已左右镜像眉毛、眼睑、嘴角与眼神");
        });
        addRightMargin(actionRow, mirrorFace, dp(ctx, 6));

        TextView resetFace = makeChip(ctx, "↺ 重置面部", 0xFF6B213A, 0xFFFFD6E0);
        resetFace.setOnClickListener(v -> {
            renderer.resetManualExpr();
            renderer.setEyeGaze(false, 0f, 0f, 0.35f, 0f);
            cb.onRefreshSheet();
            cb.onFeedback("↺ 已重置全部面部表情与眼神");
        });
        actionRow.addView(resetFace);
        box.addView(actionRow);

        /* 1. Eye Gaze Section */
        addSectionTitle(ctx, box, "👁 眼神凝视（防白眼安全限位）");
        float[] gz = renderer.getEyeGaze();
        final boolean[] lockSt = { gz[0] > 0.5f };
        final float[] yawSt = { gz[1] };
        final float[] pitchSt = { gz[2] };
        final float[] headSt = { gz[3] > 0.001f ? gz[3] : 0.35f };
        final float[] convSt = { gz[4] };

        LinearLayout lockRow = new LinearLayout(ctx);
        lockRow.setOrientation(LinearLayout.HORIZONTAL);
        lockRow.setGravity(Gravity.CENTER_VERTICAL);
        lockRow.setPadding(0, dp(ctx, 2), 0, dp(ctx, 4));
        TextView lockLbl = new TextView(ctx);
        lockLbl.setText("锁定手动眼神（停止自动扫视）");
        lockLbl.setTextColor(0xFFDDE8FF);
        lockLbl.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        lockRow.addView(lockLbl, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        Switch lockSw = new Switch(ctx);
        lockSw.setChecked(lockSt[0]);
        lockSw.setOnCheckedChangeListener((btn, checked) -> {
            lockSt[0] = checked;
            renderer.setEyeGaze(lockSt[0], yawSt[0], pitchSt[0], headSt[0], convSt[0]);
        });
        lockRow.addView(lockSw);
        box.addView(lockRow);

        addSignedSlider(ctx, box, "水平视线 (左↔右)", yawSt[0], -1f, 1f, val -> {
            yawSt[0] = val;
            lockSt[0] = true;
            lockSw.setChecked(true);
            renderer.setEyeGaze(true, yawSt[0], pitchSt[0], headSt[0], convSt[0]);
        });
        addSignedSlider(ctx, box, "垂直视线 (下↔上)", pitchSt[0], -1f, 1f, val -> {
            pitchSt[0] = val;
            lockSt[0] = true;
            lockSw.setChecked(true);
            renderer.setEyeGaze(true, yawSt[0], pitchSt[0], headSt[0], convSt[0]);
        });
        addUnitSlider(ctx, box, "头部跟随比例", headSt[0], val -> {
            headSt[0] = val;
            renderer.setEyeGaze(lockSt[0], yawSt[0], pitchSt[0], headSt[0], convSt[0]);
        });
        addUnitSlider(ctx, box, "双目聚焦/斗鸡眼", convSt[0], val -> {
            convSt[0] = val;
            lockSt[0] = true;
            lockSw.setChecked(true);
            renderer.setEyeGaze(true, yawSt[0], pitchSt[0], headSt[0], convSt[0]);
        });

        /* 2. Eyebrows Section */
        addSectionTitle(ctx, box, "🤨 眉毛精细控制");
        addSideSelector(ctx, box, browSide, "仅左眉", "仅右眉", "左右联动", s -> {
            browSide = s;
            cb.onRefreshSheet();
        });
        addPairedExprSlider(ctx, box, "挑眉 (Up)", renderer, browSide, E_BROW_L_UP, E_BROW_R_UP);
        addPairedExprSlider(ctx, box, "压眉 (Down)", renderer, browSide, E_BROW_L_DOWN, E_BROW_R_DOWN);
        addPairedExprSlider(ctx, box, "怒眉 (Angry)", renderer, browSide, E_BROW_L_ANGRY, E_BROW_R_ANGRY);
        addPairedExprSlider(ctx, box, "悲眉 (Sad)", renderer, browSide, E_BROW_L_SAD, E_BROW_R_SAD);
        addPairedExprSlider(ctx, box, "舒展 (Relax)", renderer, browSide, E_BROW_L_RELAX, E_BROW_R_RELAX);

        /* 3. Eyelids & Eye Shape */
        addSectionTitle(ctx, box, "👀 眼睑与眼型");
        addSideSelector(ctx, box, eyeSide, "仅左眼", "仅右眼", "双眼联动", s -> {
            eyeSide = s;
            cb.onRefreshSheet();
        });
        addPairedExprSlider(ctx, box, "闭眼/Wink", renderer, eyeSide, E_BLINK_L, E_BLINK_R);
        addPairedExprSlider(ctx, box, "睁大 (Wide)", renderer, eyeSide, E_EYE_L_WIDE, E_EYE_R_WIDE);
        addSingleExprSlider(ctx, box, "半眯眼 (HalfClose)", renderer, E_EYE_HALF_CLOSE);
        addSingleExprSlider(ctx, box, "笑眼 (Smile)", renderer, E_EYE_SMILE);
        addSingleExprSlider(ctx, box, "怒眼 (Angry)", renderer, E_EYE_ANGRY);
        addSingleExprSlider(ctx, box, "悲眼 (Sad)", renderer, E_EYE_SAD);

        /* 4. Mouth, Lips & Corners */
        addSectionTitle(ctx, box, "👄 嘴巴开合与元音");
        addSingleExprSlider(ctx, box, "张嘴·啊 (Aa)", renderer, E_AA);
        addSingleExprSlider(ctx, box, "扁嘴·伊 (Ih)", renderer, E_IH);
        addSingleExprSlider(ctx, box, "嘟嘴·呜 (Ou)", renderer, E_OU);
        addSingleExprSlider(ctx, box, "微张·诶 (Ee)", renderer, E_EE);
        addSingleExprSlider(ctx, box, "圆嘴·哦 (Oh)", renderer, E_OH);
        addSingleExprSlider(ctx, box, "大喊张口 (Shout)", renderer, E_MTH_SHOUT);
        addSingleExprSlider(ctx, box, "露齿微笑 (Laugh)", renderer, E_MTH_LAUGH);
        addSingleExprSlider(ctx, box, "露齿微调 (Tooth)", renderer, E_TOOTH_SHOW);

        addSectionTitle(ctx, box, "😊 嘴角与嘴唇微调");
        addSideSelector(ctx, box, cornerSide, "仅左嘴角", "仅右嘴角", "左右联动", s -> {
            cornerSide = s;
            cb.onRefreshSheet();
        });
        addPairedExprSlider(ctx, box, "嘴角上扬 (Up)", renderer, cornerSide, E_MTH_L_UP, E_MTH_R_UP);
        addPairedExprSlider(ctx, box, "嘴角下撇 (Down)", renderer, cornerSide, E_MTH_L_DOWN, E_MTH_R_DOWN);
        addPairedExprSlider(ctx, box, "嘴角外拉 (Out)", renderer, cornerSide, E_MTH_L_OUT, E_MTH_R_OUT);
        addPairedExprSlider(ctx, box, "嘴角内收 (In)", renderer, cornerSide, E_MTH_L_IN, E_MTH_R_IN);
        addSingleExprSlider(ctx, box, "嘴唇上提 (Up)", renderer, E_MTH_UP);
        addSingleExprSlider(ctx, box, "嘴唇下拉 (Down)", renderer, E_MTH_DOWN);
        addSingleExprSlider(ctx, box, "嘴唇左偏 (Left)", renderer, E_MTH_LEFT);
        addSingleExprSlider(ctx, box, "嘴唇右偏 (Right)", renderer, E_MTH_RIGHT);
    }

    /* ======================== TAB 1: PALM & 30 FINGERS ======================== */
    private void buildHandTab(Context ctx, LinearLayout box, DollGlRenderer renderer, HostCallback cb) {
        addSideSelector(ctx, box, handSide, "✋ 仅左手", "🤚 仅右手", "🙌 双手同步", s -> {
            handSide = s;
            cb.onRefreshSheet();
        });

        LinearLayout actionRow = new LinearLayout(ctx);
        actionRow.setOrientation(LinearLayout.HORIZONTAL);
        actionRow.setPadding(0, dp(ctx, 4), 0, dp(ctx, 6));

        TextView swapHands = makeChip(ctx, "⇄ 左右手互换", 0xFF1D4ED8, 0xFFE0F2FE);
        swapHands.setOnClickListener(v -> {
            renderer.mirrorPose(NativeDollEngine.MIRROR_HANDS);
            cb.onRefreshSheet();
            cb.onFeedback("⇄ 已镜像互换左右手势与手腕");
        });
        addRightMargin(actionRow, swapHands, dp(ctx, 6));

        TextView resetHand = makeChip(ctx, "↺ 重置当前手", 0xFF6B213A, 0xFFFFD6E0);
        resetHand.setOnClickListener(v -> {
            renderer.resetHand(handSide);
            cb.onRefreshSheet();
            cb.onFeedback("↺ 已重置" + sideLabel(handSide, "左手", "右手", "双手"));
        });
        actionRow.addView(resetHand);
        box.addView(actionRow);

        int querySide = (handSide == NativeDollEngine.SIDE_RIGHT) ? NativeDollEngine.SIDE_RIGHT : NativeDollEngine.SIDE_LEFT;
        float[] hs = renderer.getHandState(querySide);
        int curPreset = Math.round(hs[13]);

        /* 9 Gesture Presets */
        addSectionTitle(ctx, box, "✨ 一键手势预设（作用于：" + sideLabel(handSide, "仅左手", "仅右手", "双手") + "）");
        HorizontalScrollView presetHs = new HorizontalScrollView(ctx);
        presetHs.setHorizontalScrollBarEnabled(false);
        LinearLayout presetRow = new LinearLayout(ctx);
        presetRow.setOrientation(LinearLayout.HORIZONTAL);
        presetRow.setPadding(0, dp(ctx, 2), 0, dp(ctx, 6));
        for (int i = 0; i < HAND_PRESETS.length; i++) {
            final int pid = i;
            boolean active = (curPreset == pid);
            TextView chip = makeChip(ctx, HAND_PRESETS[i],
                    active ? 0xFFD97706 : 0xFF1C2942,
                    active ? 0xFFFFFFFF : 0xFFCBD5E1);
            chip.setOnClickListener(v -> {
                renderer.setHandPreset(handSide, pid);
                cb.onRefreshSheet();
                cb.onFeedback("🖐 " + sideLabel(handSide, "左手", "右手", "双手") + " → " + HAND_PRESETS[pid]);
            });
            addRightMargin(presetRow, chip, dp(ctx, 6));
        }
        presetHs.addView(presetRow);
        box.addView(presetHs);

        /* Whole-Palm Grip & Spread */
        addSectionTitle(ctx, box, "✊ 整掌快捷控制");
        float avgCurl = (hs[0] + hs[1] + hs[2] + hs[3] + hs[4]) * 0.2f;
        float avgSpread = Math.max(-1.0f, Math.min(1.0f, (hs[5] - hs[9]) * 0.5f));
        final float[] palmSt = { avgCurl, avgSpread };
        addSignedSlider(ctx, box, "整掌握合 (张开↔握拳)", palmSt[0], -0.35f, 1.0f, val -> {
            palmSt[0] = val;
            renderer.setHandGrip(handSide, palmSt[0], palmSt[1]);
        });
        addSignedSlider(ctx, box, "五指张开 (并拢↔张开)", palmSt[1], -1.0f, 1.0f, val -> {
            palmSt[1] = val;
            renderer.setHandGrip(handSide, palmSt[0], palmSt[1]);
        });

        /* Single-Finger Independent Control */
        addSectionTitle(ctx, box, "👆 单指独立精调（全 30 指节骨骼）");
        HorizontalScrollView fHs = new HorizontalScrollView(ctx);
        fHs.setHorizontalScrollBarEnabled(false);
        LinearLayout fRow = new LinearLayout(ctx);
        fRow.setOrientation(LinearLayout.HORIZONTAL);
        fRow.setPadding(0, dp(ctx, 2), 0, dp(ctx, 6));
        for (int f = 0; f < 5; f++) {
            final int fi = f;
            boolean sel = (selectedFinger == fi);
            TextView chip = makeChip(ctx, FINGER_NAMES[fi],
                    sel ? 0xFF0F766E : 0xFF1C2942,
                    sel ? 0xFFFFFFFF : 0xFFCBD5E1);
            chip.setOnClickListener(v -> {
                selectedFinger = fi;
                cb.onRefreshSheet();
            });
            addRightMargin(fRow, chip, dp(ctx, 6));
        }
        fHs.addView(fRow);
        box.addView(fHs);

        final float[] fCurl = { hs[selectedFinger] };
        final float[] fSpread = { hs[5 + selectedFinger] };
        addSignedSlider(ctx, box, FINGER_NAMES[selectedFinger] + " · 弯曲", fCurl[0], -0.35f, 1.0f, val -> {
            fCurl[0] = val;
            renderer.setFinger(handSide, selectedFinger, fCurl[0], fSpread[0]);
        });
        addSignedSlider(ctx, box, FINGER_NAMES[selectedFinger] + " · 偏摆", fSpread[0], -1.0f, 1.0f, val -> {
            fSpread[0] = val;
            renderer.setFinger(handSide, selectedFinger, fCurl[0], fSpread[0]);
        });

        /* Wrist Pose */
        addSectionTitle(ctx, box, "⌚ 手腕三轴微调");
        final float[] wrist = { hs[10], hs[11], hs[12] };
        addSignedSlider(ctx, box, "手腕俯仰 (Pitch)", wrist[0], -1.2f, 1.2f, val -> {
            wrist[0] = val;
            renderer.setWrist(handSide, wrist[0], wrist[1], wrist[2]);
        });
        addSignedSlider(ctx, box, "手腕偏航 (Yaw)", wrist[1], -1.0f, 1.0f, val -> {
            wrist[1] = val;
            renderer.setWrist(handSide, wrist[0], wrist[1], wrist[2]);
        });
        addSignedSlider(ctx, box, "手腕翻滚 (Roll)", wrist[2], -1.2f, 1.2f, val -> {
            wrist[2] = val;
            renderer.setWrist(handSide, wrist[0], wrist[1], wrist[2]);
        });
    }

    /* ======================== TAB 2: FOOT & TOES ======================== */
    private void buildToeTab(Context ctx, LinearLayout box, DollGlRenderer renderer, HostCallback cb) {
        addSideSelector(ctx, box, toeSide, "🦶 仅左脚", "🦶 仅右脚", "👣 双脚同步", s -> {
            toeSide = s;
            cb.onRefreshSheet();
        });

        LinearLayout actionRow = new LinearLayout(ctx);
        actionRow.setOrientation(LinearLayout.HORIZONTAL);
        actionRow.setPadding(0, dp(ctx, 4), 0, dp(ctx, 6));

        TextView swapToes = makeChip(ctx, "⇄ 左右脚互换", 0xFF1D4ED8, 0xFFE0F2FE);
        swapToes.setOnClickListener(v -> {
            renderer.mirrorPose(NativeDollEngine.MIRROR_TOES);
            cb.onRefreshSheet();
            cb.onFeedback("⇄ 已镜像互换左右脚趾姿态");
        });
        addRightMargin(actionRow, swapToes, dp(ctx, 6));

        TextView resetToe = makeChip(ctx, "↺ 重置当前脚", 0xFF6B213A, 0xFFFFD6E0);
        resetToe.setOnClickListener(v -> {
            renderer.resetToe(toeSide);
            cb.onRefreshSheet();
            cb.onFeedback("↺ 已重置" + sideLabel(toeSide, "左脚", "右脚", "双脚"));
        });
        actionRow.addView(resetToe);
        box.addView(actionRow);

        int querySide = (toeSide == NativeDollEngine.SIDE_RIGHT) ? NativeDollEngine.SIDE_RIGHT : NativeDollEngine.SIDE_LEFT;
        float[] ts = renderer.getToeState(querySide);
        int curPreset = Math.round(ts[4]);

        addSectionTitle(ctx, box, "✨ 脚趾一键预设（作用于：" + sideLabel(toeSide, "仅左脚", "仅右脚", "双脚") + "）");
        HorizontalScrollView presetHs = new HorizontalScrollView(ctx);
        presetHs.setHorizontalScrollBarEnabled(false);
        LinearLayout presetRow = new LinearLayout(ctx);
        presetRow.setOrientation(LinearLayout.HORIZONTAL);
        presetRow.setPadding(0, dp(ctx, 2), 0, dp(ctx, 6));
        for (int i = 0; i < TOE_PRESETS.length; i++) {
            final int pid = i;
            boolean active = (curPreset == pid);
            TextView chip = makeChip(ctx, TOE_PRESETS[i],
                    active ? 0xFFD97706 : 0xFF1C2942,
                    active ? 0xFFFFFFFF : 0xFFCBD5E1);
            chip.setOnClickListener(v -> {
                renderer.setToePreset(toeSide, pid);
                cb.onRefreshSheet();
                cb.onFeedback("🦶 " + sideLabel(toeSide, "左脚", "右脚", "双脚") + " → " + TOE_PRESETS[pid]);
            });
            addRightMargin(presetRow, chip, dp(ctx, 6));
        }
        presetHs.addView(presetRow);
        box.addView(presetHs);

        addSectionTitle(ctx, box, "🎛 脚趾与前掌微调");
        final float[] st = { ts[0], ts[1], ts[2], ts[3] };
        addSignedSlider(ctx, box, "脚趾弯曲 (上翘↔蜷缩)", st[0], -1.0f, 1.0f, val -> {
            st[0] = val;
            renderer.setToe(toeSide, st[0], st[1], st[2], st[3]);
        });
        addSignedSlider(ctx, box, "脚趾张开 (并拢↔张开)", st[1], -1.0f, 1.0f, val -> {
            st[1] = val;
            renderer.setToe(toeSide, st[0], st[1], st[2], st[3]);
        });
        addSignedSlider(ctx, box, "大脚趾独立 (上翘↔下扣)", st[2], -1.0f, 1.0f, val -> {
            st[2] = val;
            renderer.setToe(toeSide, st[0], st[1], st[2], st[3]);
        });
        addSignedSlider(ctx, box, "前掌踮脚 (脚背伸展)", st[3], -0.6f, 1.0f, val -> {
            st[3] = val;
            renderer.setToe(toeSide, st[0], st[1], st[2], st[3]);
        });
    }

    /* ======================== UI HELPERS ======================== */
    private interface FloatConsumer { void accept(float v); }
    private interface IntConsumer { void accept(int v); }

    private void addSideSelector(Context ctx, LinearLayout box, int curSide,
                                 String lblL, String lblR, String lblBoth, IntConsumer onPick) {
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(0, dp(ctx, 2), 0, dp(ctx, 4));
        int[] sides = { NativeDollEngine.SIDE_LEFT, NativeDollEngine.SIDE_RIGHT, NativeDollEngine.SIDE_BOTH };
        String[] labels = { lblL, lblR, lblBoth };
        for (int i = 0; i < 3; i++) {
            final int s = sides[i];
            boolean sel = (curSide == s);
            TextView btn = makeChip(ctx, labels[i],
                    sel ? 0xFF2563EB : 0xFF162137,
                    sel ? 0xFFFFFFFF : 0xFF9FB4D6);
            btn.setOnClickListener(v -> onPick.accept(s));
            addRightMargin(row, btn, dp(ctx, 6));
        }
        box.addView(row);
    }

    private void addPairedExprSlider(Context ctx, LinearLayout box, String label,
                                     DollGlRenderer renderer, int sideMode, int slotL, int slotR) {
        float init = (sideMode == NativeDollEngine.SIDE_RIGHT)
                ? renderer.getManualExpr(slotR)
                : renderer.getManualExpr(slotL);
        addUnitSlider(ctx, box, label, init, val -> {
            if (sideMode == NativeDollEngine.SIDE_LEFT) {
                renderer.setManualExpr(slotL, val);
            } else if (sideMode == NativeDollEngine.SIDE_RIGHT) {
                renderer.setManualExpr(slotR, val);
            } else {
                renderer.setManualExpr(slotL, val);
                renderer.setManualExpr(slotR, val);
            }
        });
    }

    private void addSingleExprSlider(Context ctx, LinearLayout box, String label,
                                     DollGlRenderer renderer, int slot) {
        float init = renderer.getManualExpr(slot);
        addUnitSlider(ctx, box, label, init, val -> renderer.setManualExpr(slot, val));
    }

    private void addUnitSlider(Context ctx, LinearLayout box, String label, float init, FloatConsumer onChange) {
        addSignedSlider(ctx, box, label, init, 0f, 1f, onChange);
    }

    private void addSignedSlider(Context ctx, LinearLayout box, String label,
                                 float init, float minVal, float maxVal, FloatConsumer onChange) {
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, dp(ctx, 1), 0, dp(ctx, 1));

        TextView tv = new TextView(ctx);
        tv.setText(label);
        tv.setTextColor(0xFFC8D8F0);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        row.addView(tv, new LinearLayout.LayoutParams(dp(ctx, 118), LinearLayout.LayoutParams.WRAP_CONTENT));

        TextView valTv = new TextView(ctx);
        valTv.setTextColor(0xFF93C5FD);
        valTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        valTv.setGravity(Gravity.END);
        valTv.setText(String.format(Locale.US, "%d%%", Math.round(init * 100f)));

        SeekBar sb = new SeekBar(ctx);
        sb.setMax(200);
        float frac = (maxVal > minVal) ? ((init - minVal) / (maxVal - minVal)) : 0f;
        int prog = Math.max(0, Math.min(200, Math.round(frac * 200f)));
        sb.setProgress(prog);
        sb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar seekBar, int p, boolean fromUser) {
                if (!fromUser) return;
                float v = minVal + (p / 200f) * (maxVal - minVal);
                valTv.setText(String.format(Locale.US, "%d%%", Math.round(v * 100f)));
                onChange.accept(v);
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) {}
            @Override public void onStopTrackingTouch(SeekBar seekBar) {}
        });

        row.addView(sb, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        row.addView(valTv, new LinearLayout.LayoutParams(dp(ctx, 40), LinearLayout.LayoutParams.WRAP_CONTENT));
        box.addView(row);
    }

    private void addSectionTitle(Context ctx, LinearLayout box, String title) {
        TextView tv = new TextView(ctx);
        tv.setText(title);
        tv.setTextColor(0xFFFFE082);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        tv.setPadding(0, dp(ctx, 8), 0, dp(ctx, 3));
        box.addView(tv);
    }

    private void addTabChip(Context ctx, LinearLayout row, String text, boolean active, Runnable onClick) {
        TextView chip = makeChip(ctx, text,
                active ? 0xFF0EA5E9 : 0xFF1C2942,
                active ? 0xFFFFFFFF : 0xFFB8CCE8);
        chip.setOnClickListener(v -> onClick.run());
        addRightMargin(row, chip, dp(ctx, 6));
    }

    private static String sideLabel(int side, String l, String r, String b) {
        if (side == NativeDollEngine.SIDE_LEFT) return l;
        if (side == NativeDollEngine.SIDE_RIGHT) return r;
        return b;
    }

    private static TextView makeChip(Context ctx, String text, int bgColor, int fgColor) {
        TextView tv = new TextView(ctx);
        tv.setText(text);
        tv.setTextColor(fgColor);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        tv.setPadding(dp(ctx, 10), dp(ctx, 6), dp(ctx, 10), dp(ctx, 6));
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(bgColor);
        gd.setCornerRadius(dp(ctx, 12));
        tv.setBackground(gd);
        return tv;
    }

    private static void addRightMargin(LinearLayout row, View child, int rightPx) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.rightMargin = rightPx;
        row.addView(child, lp);
    }

    private static int dp(Context ctx, int d) {
        return Math.round(d * ctx.getResources().getDisplayMetrics().density);
    }
}
