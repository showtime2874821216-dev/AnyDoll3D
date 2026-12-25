package com.anydoll.desk3d.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.View;

/**
 * Translucent 3D-projected Skeleton Control Handle & Tactile Touch Ripple Overlay.
 * - In Direct Pose Mode: draws glowing draggable joint handles + bone connectors directly on the 3D character.
 *   (Cyan = FK rotation joint, Gold/Magenta = 2-Bone IK End-Effector for Hands & Feet, Green = Hips Move).
 * - In Physics Interact Mode: draws subtle elastic touch & drag feedback ripple directly at finger contact.
 */
public final class PoseGizmoOverlay extends View {
    public static final int HANDLE_COUNT = 13;
    public static final String[] HANDLE_NAMES = {
        "头部", "胸部", "重心/骨盆",
        "左肩", "左肘", "左手 (IK)",
        "右肩", "右肘", "右手 (IK)",
        "左膝", "左脚 (IK)",
        "右膝", "右脚 (IK)"
    };
    private static final int[][] BONE_LINKS = {
        {0, 1}, {1, 2},
        {1, 3}, {3, 4}, {4, 5},
        {1, 6}, {6, 7}, {7, 8},
        {2, 9}, {9, 10},
        {2, 11}, {11, 12}
    };

    private final Paint linePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ringPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ripplePaint = new Paint(Paint.ANTI_ALIAS_FLAG);

    private float[] handles = null; /* 13 * 3: sx, sy, valid */
    private boolean showSkeleton = false;
    private int activeHandle = -1;

    private float rippleX = -1f, rippleY = -1f;
    private long rippleStartMs = 0L;
    private final float density;

    public PoseGizmoOverlay(Context ctx) {
        super(ctx);
        this.density = ctx.getResources().getDisplayMetrics().density;

        linePaint.setColor(0x7788D4FF);
        linePaint.setStrokeWidth(2.0f * density);
        linePaint.setStyle(Paint.Style.STROKE);

        fillPaint.setStyle(Paint.Style.FILL);
        ringPaint.setStyle(Paint.Style.STROKE);
        ringPaint.setStrokeWidth(2.4f * density);

        textPaint.setColor(0xFFFFFFFF);
        textPaint.setTextSize(11.5f * density);
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setShadowLayer(4f, 0f, 1f, 0xCC000000);

        ripplePaint.setStyle(Paint.Style.STROKE);
        ripplePaint.setStrokeWidth(2.5f * density);
    }

    public void setShowSkeleton(boolean show) {
        this.showSkeleton = show;
        if (!show) activeHandle = -1;
        invalidate();
    }

    public void updateHandles(float[] xyv) {
        this.handles = xyv;
        if (showSkeleton) invalidate();
    }

    public void setActiveHandle(int hid) {
        this.activeHandle = hid;
        invalidate();
    }

    public int getActiveHandle() {
        return activeHandle;
    }

    public void showTouchRipple(float px, float py) {
        this.rippleX = px;
        this.rippleY = py;
        this.rippleStartMs = System.currentTimeMillis();
        invalidate();
    }

    /** Finds the nearest visible control handle to touch (px, py) within hitRadiusDp, or -1 if none. */
    public int hitTestHandle(float px, float py, float hitRadiusDp) {
        if (!showSkeleton || handles == null || handles.length < HANDLE_COUNT * 3) return -1;
        int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return -1;
        float maxDist = hitRadiusDp * density;
        int best = -1;
        float bestDist = maxDist;
        for (int i = 0; i < HANDLE_COUNT; i++) {
            if (handles[3 * i + 2] < 0.5f) continue;
            float hx = handles[3 * i] * w;
            float hy = handles[3 * i + 1] * h;
            float d = (float) Math.hypot(px - hx, py - hy);
            if (d < bestDist) {
                bestDist = d;
                best = i;
            }
        }
        return best;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return;

        if (showSkeleton && handles != null && handles.length >= HANDLE_COUNT * 3) {
            /* Bone connector lines */
            for (int[] link : BONE_LINKS) {
                int a = link[0], b = link[1];
                if (handles[3 * a + 2] > 0.5f && handles[3 * b + 2] > 0.5f) {
                    canvas.drawLine(handles[3 * a] * w, handles[3 * a + 1] * h,
                            handles[3 * b] * w, handles[3 * b + 1] * h, linePaint);
                }
            }
            /* Draggable joint nodes */
            for (int i = 0; i < HANDLE_COUNT; i++) {
                if (handles[3 * i + 2] < 0.5f) continue;
                float cx = handles[3 * i] * w;
                float cy = handles[3 * i + 1] * h;
                boolean isIk = (i == 5 || i == 8 || i == 10 || i == 12);
                boolean isHips = (i == 2);
                boolean sel = (i == activeHandle);
                float r = (sel ? 16f : (isIk ? 13f : 10f)) * density;

                if (sel) {
                    fillPaint.setColor(0xDDFF4FA3);
                    ringPaint.setColor(0xFFFFFFFF);
                } else if (isIk) {
                    fillPaint.setColor(0xBBFF9F1C);
                    ringPaint.setColor(0xFFFFE082);
                } else if (isHips) {
                    fillPaint.setColor(0xBB10B981);
                    ringPaint.setColor(0xFFA7F3D0);
                } else {
                    fillPaint.setColor(0xAA2563EB);
                    ringPaint.setColor(0xFF93C5FD);
                }
                canvas.drawCircle(cx, cy, r, fillPaint);
                canvas.drawCircle(cx, cy, r, ringPaint);
                if (sel || isIk || i == 0) {
                    canvas.drawText(HANDLE_NAMES[i], cx, cy - r - 5f * density, textPaint);
                }
            }
        }

        /* Touch feedback ripple */
        if (rippleStartMs > 0L) {
            long age = System.currentTimeMillis() - rippleStartMs;
            if (age < 420L) {
                float t = age / 420f;
                int alpha = Math.round((1f - t) * 210f);
                ripplePaint.setColor((alpha << 24) | 0x00C084FC);
                canvas.drawCircle(rippleX, rippleY, (12f + t * 38f) * density, ripplePaint);
                postInvalidateOnAnimation();
            } else {
                rippleStartMs = 0L;
            }
        }
    }
}
