package com.anydoll.desk3d.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.View;

/**
 * Translucent 21-Node Full-Body Skeleton & Interactive 3D XYZ Gizmo Overlay (Move / Rotate).
 * - In Direct Pose Mode:
 *   - Displays 21 anatomical joint nodes (Head, Neck, Chest, Waist, Pelvis, L/R Clavicle, UpperArm,
 *     Elbow, Hand, Thigh, Knee, Foot, Toe) with clean bone connectors.
 *   - Draws a live 3D-projected Red-X / Green-Y / Blue-Z Gizmo directly on the selected node:
 *     * TOOL_MOVE (0): 3D XYZ translation/IK arrows with arrowheads + free-move center ring.
 *     * TOOL_ROTATE (1): 3D XYZ rotation ring + color-coded axis rotation handles.
 * - In Physics Interact Mode: draws subtle elastic touch & drag feedback ripple at finger contact.
 */
public final class PoseGizmoOverlay extends View {
    public static final int HANDLE_COUNT = 21;
    public static final int NODE_LAYER_BODY    = 0;
    public static final int NODE_LAYER_FINGERS = 1;
    public static final int NODE_LAYER_TOES    = 2;

    public static final String[] FINGER_NAMES = {
        "左拇指", "左食指", "左中指", "左无名指", "左小指",
        "右拇指", "右食指", "右中指", "右无名指", "右小指"
    };
    public static final String[] TOE_NAMES = {
        "左大趾", "左二趾", "左中趾", "左四趾", "左小趾",
        "右大趾", "右二趾", "右中趾", "右四趾", "右小趾"
    };

    private int nodeLayer = NODE_LAYER_BODY;
    private float[] detailHandles = null; /* 10 * 3: sx, sy, valid */
    private int selectedDetailNode = 0;
    public static final int TOOL_MOVE   = 0;
    public static final int TOOL_ROTATE = 1;

    public static final int AXIS_FREE = 0;
    public static final int AXIS_X    = 1;
    public static final int AXIS_Y    = 2;
    public static final int AXIS_Z    = 3;

    public static final String[] HANDLE_NAMES = {
        "头部", "颈部", "胸部", "腰部", "重心/骨盆",
        "左锁骨", "左大臂", "左肘", "左手",
        "右锁骨", "右大臂", "右肘", "右手",
        "左大腿", "左膝", "左脚", "左脚尖",
        "右大腿", "右膝", "右脚", "右脚尖"
    };

    private static final int[][] BONE_LINKS = {
        {0, 1}, {1, 2}, {2, 3}, {3, 4},
        {2, 5}, {5, 6}, {6, 7}, {7, 8},
        {2, 9}, {9, 10}, {10, 11}, {11, 12},
        {4, 13}, {13, 14}, {14, 15}, {15, 16},
        {4, 17}, {17, 18}, {18, 19}, {19, 20}
    };

    private static final int COLOR_X = 0xFFFF4D5E; /* Red X */
    private static final int COLOR_Y = 0xFF2EE59D; /* Green Y (Up) */
    private static final int COLOR_Z = 0xFF4DA3FF; /* Blue Z (Forward) */
    private static final int COLOR_ACTIVE_AXIS = 0xFFFFE066;

    private final Paint linePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ringPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint badgeTextPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint axisPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint rotRingPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ripplePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path arrowPath = new Path();

    private float[] handles = null;    /* 21 * 3: sx, sy, valid */
    private float[] gizmoAxes = null;  /* 10: ox, oy, xx, xy, yx, yy, zx, zy, valid, cz */
    private boolean showSkeleton = false;
    private int selectedHandle = 4;    /* Default selected: Pelvis / Root */
    private int toolMode = TOOL_MOVE;
    private int activeAxis = AXIS_FREE;
    private boolean isDragging = false;

    private float rippleX = -1f, rippleY = -1f;
    private long rippleStartMs = 0L;

    /* Live eye/face gaze tracking reticle & trajectory trail */
    private static final int GAZE_TRAIL_MAX = 14;
    private boolean gazeActive = false;
    private boolean gazeLocked = false;
    private float gazeNormX = 0.5f, gazeNormY = 0.5f;
    private String gazeLabel = "";
    private long gazeExpireMs = 0L;
    private final float[] gazeTrailX = new float[GAZE_TRAIL_MAX];
    private final float[] gazeTrailY = new float[GAZE_TRAIL_MAX];
    private int gazeTrailCount = 0;
    private final Paint gazePaint = new Paint(Paint.ANTI_ALIAS_FLAG);

    private final float density;

    public PoseGizmoOverlay(Context ctx) {
        super(ctx);
        this.density = ctx.getResources().getDisplayMetrics().density;

        linePaint.setColor(0x6688D4FF);
        linePaint.setStrokeWidth(1.8f * density);
        linePaint.setStyle(Paint.Style.STROKE);

        fillPaint.setStyle(Paint.Style.FILL);
        ringPaint.setStyle(Paint.Style.STROKE);
        ringPaint.setStrokeWidth(2.2f * density);

        textPaint.setColor(0xFFFFFFFF);
        textPaint.setTextSize(11.5f * density);
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setShadowLayer(4f, 0f, 1f, 0xCC000000);

        badgeTextPaint.setColor(0xFF0A0F1D);
        badgeTextPaint.setTextSize(10.5f * density);
        badgeTextPaint.setFakeBoldText(true);
        badgeTextPaint.setTextAlign(Paint.Align.CENTER);

        axisPaint.setStyle(Paint.Style.STROKE);
        axisPaint.setStrokeCap(Paint.Cap.ROUND);

        rotRingPaint.setStyle(Paint.Style.STROKE);
        rotRingPaint.setStrokeWidth(2.4f * density);
        rotRingPaint.setPathEffect(new DashPathEffect(new float[]{6f * density, 4f * density}, 0f));

        ripplePaint.setStyle(Paint.Style.STROKE);
        ripplePaint.setStrokeWidth(2.5f * density);
    }

    public void setShowSkeleton(boolean show) {
        this.showSkeleton = show;
        if (!show) {
            isDragging = false;
            activeAxis = AXIS_FREE;
        }
        invalidate();
    }

    public void updateHandles(float[] xyv) {
        this.handles = xyv;
        if (showSkeleton) invalidate();
    }

    public void updateGizmoAxes(float[] axes10) {
        this.gizmoAxes = axes10;
        if (showSkeleton) invalidate();
    }

    public void setSelectedHandle(int hid) {
        if (hid >= 0 && hid < HANDLE_COUNT) {
            this.selectedHandle = hid;
            invalidate();
        }
    }

    public int getSelectedHandle() {
        return selectedHandle;
    }

    public void setNodeLayer(int layer) {
        if (layer >= NODE_LAYER_BODY && layer <= NODE_LAYER_TOES) {
            this.nodeLayer = layer;
            invalidate();
        }
    }

    public int getNodeLayer() { return nodeLayer; }

    public void updateDetailHandles(float[] xyv10) {
        this.detailHandles = xyv10;
        if (showSkeleton && nodeLayer != NODE_LAYER_BODY) invalidate();
    }

    public void setSelectedDetailNode(int idx) {
        if (idx >= 0 && idx < 10) {
            this.selectedDetailNode = idx;
            invalidate();
        }
    }

    public int getSelectedDetailNode() { return selectedDetailNode; }

    public int hitTestDetailNode(float px, float py, float hitRadiusDp) {
        if (!showSkeleton || nodeLayer == NODE_LAYER_BODY || detailHandles == null || detailHandles.length < 30) return -1;
        int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return -1;
        float maxDist = hitRadiusDp * density;
        int best = -1;
        float bestDist = maxDist;
        for (int i = 0; i < 10; i++) {
            if (detailHandles[3 * i + 2] < 0.5f) continue;
            float hx = detailHandles[3 * i] * w;
            float hy = detailHandles[3 * i + 1] * h;
            float d = (float) Math.hypot(px - hx, py - hy);
            if (d < bestDist) {
                bestDist = d;
                best = i;
            }
        }
        return best;
    }

    public void setToolMode(int mode) {
        this.toolMode = (mode == TOOL_ROTATE) ? TOOL_ROTATE : TOOL_MOVE;
        invalidate();
    }

    public int getToolMode() {
        return toolMode;
    }

    public void setDragState(boolean dragging, int axis) {
        this.isDragging = dragging;
        this.activeAxis = axis;
        invalidate();
    }

    public void showTouchRipple(float px, float py) {
        this.rippleX = px;
        this.rippleY = py;
        this.rippleStartMs = System.currentTimeMillis();
        invalidate();
    }

    /** Updates the live gaze reticle & motion trail (durationMs <= 0 means persistent while eye-tracking is on). */
    public void setGazeIndicator(boolean active, boolean locked, float normX, float normY, String label, long durationMs) {
        this.gazeActive = active;
        this.gazeLocked = locked;
        this.gazeNormX = Math.max(0.02f, Math.min(0.98f, normX));
        this.gazeNormY = Math.max(0.02f, Math.min(0.98f, normY));
        this.gazeLabel = (label != null) ? label : "";
        this.gazeExpireMs = (durationMs > 0L) ? (System.currentTimeMillis() + durationMs) : 0L;
        if (!active) {
            gazeTrailCount = 0;
        } else if (locked) {
            if (gazeTrailCount < GAZE_TRAIL_MAX) {
                gazeTrailX[gazeTrailCount] = this.gazeNormX;
                gazeTrailY[gazeTrailCount] = this.gazeNormY;
                gazeTrailCount++;
            } else {
                System.arraycopy(gazeTrailX, 1, gazeTrailX, 0, GAZE_TRAIL_MAX - 1);
                System.arraycopy(gazeTrailY, 1, gazeTrailY, 0, GAZE_TRAIL_MAX - 1);
                gazeTrailX[GAZE_TRAIL_MAX - 1] = this.gazeNormX;
                gazeTrailY[GAZE_TRAIL_MAX - 1] = this.gazeNormY;
            }
        }
        invalidate();
    }

    /** Compute pixel endpoint for gizmo axis (1=X, 2=Y, 3=Z), enforcing a minimum comfortable screen length. */
    private void getAxisTipPx(int axis, int w, int h, float[] outOxOyTxTy) {
        float ox = gizmoAxes[0] * w;
        float oy = gizmoAxes[1] * h;
        int idx = (axis == AXIS_X) ? 2 : (axis == AXIS_Y ? 4 : 6);
        float tx = gizmoAxes[idx] * w;
        float ty = gizmoAxes[idx + 1] * h;
        float dx = tx - ox, dy = ty - oy;
        float len = (float) Math.hypot(dx, dy);
        float minLen = 48f * density;
        float maxLen = 78f * density;
        if (len < 1e-3f) {
            if (axis == AXIS_X) { dx = 1f; dy = 0f; }
            else if (axis == AXIS_Y) { dx = 0f; dy = -1f; }
            else { dx = -0.7f; dy = 0.7f; }
            len = 1f;
        }
        float clamped = Math.max(minLen, Math.min(maxLen, len));
        outOxOyTxTy[0] = ox;
        outOxOyTxTy[1] = oy;
        outOxOyTxTy[2] = ox + (dx / len) * clamped;
        outOxOyTxTy[3] = oy + (dy / len) * clamped;
    }

    private static float distPointToSegment(float px, float py, float ax, float ay, float bx, float by) {
        float abx = bx - ax, aby = by - ay;
        float ab2 = abx * abx + aby * aby;
        float t = ab2 > 1e-4f ? ((px - ax) * abx + (py - ay) * aby) / ab2 : 0f;
        t = Math.max(0.18f, Math.min(1f, t)); /* exclude center origin so center ring stays clickable */
        float cx = ax + abx * t, cy = ay + aby * t;
        return (float) Math.hypot(px - cx, py - cy);
    }

    /** Tests if touch (px, py) hits the X(1), Y(2), or Z(3) gizmo handle of the selected node; returns AXIS_FREE(0) if none. */
    public int hitTestGizmoAxis(float px, float py) {
        if (!showSkeleton || selectedHandle < 0 || gizmoAxes == null || gizmoAxes.length < 10 || gizmoAxes[8] < 0.5f) {
            return AXIS_FREE;
        }
        int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return AXIS_FREE;

        float[] seg = new float[4];
        float hitRad = 24f * density;
        int bestAxis = AXIS_FREE;
        float bestDist = hitRad;
        for (int ax = AXIS_X; ax <= AXIS_Z; ax++) {
            getAxisTipPx(ax, w, h, seg);
            float dTip = (float) Math.hypot(px - seg[2], py - seg[3]);
            float dSeg = distPointToSegment(px, py, seg[0], seg[1], seg[2], seg[3]);
            float d = Math.min(dTip * 0.85f, dSeg);
            if (d < bestDist) {
                bestDist = d;
                bestAxis = ax;
            }
        }
        return bestAxis;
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
            /* Slight priority to currently selected node for smooth center drag / double-tap */
            float score = (i == selectedHandle) ? d * 0.85f : d;
            if (d < maxDist && score < bestDist) {
                bestDist = score;
                best = i;
            }
        }
        return best;
    }

    private void drawArrowHead(Canvas canvas, float ox, float oy, float tx, float ty, int color) {
        float dx = tx - ox, dy = ty - oy;
        float len = (float) Math.hypot(dx, dy);
        if (len < 1f) return;
        float ux = dx / len, uy = dy / len;
        float px = -uy, py = ux;
        float headLen = 11f * density;
        float headW = 5.5f * density;
        float bx = tx - ux * headLen, by = ty - uy * headLen;
        arrowPath.reset();
        arrowPath.moveTo(tx + ux * 3f * density, ty + uy * 3f * density);
        arrowPath.lineTo(bx + px * headW, by + py * headW);
        arrowPath.lineTo(bx - px * headW, by - py * headW);
        arrowPath.close();
        fillPaint.setColor(color);
        canvas.drawPath(arrowPath, fillPaint);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return;

        if (showSkeleton && nodeLayer == NODE_LAYER_BODY && handles != null && handles.length >= HANDLE_COUNT * 3) {
            /* 1. Bone connector lines */
            for (int[] link : BONE_LINKS) {
                int a = link[0], b = link[1];
                if (handles[3 * a + 2] > 0.5f && handles[3 * b + 2] > 0.5f) {
                    canvas.drawLine(handles[3 * a] * w, handles[3 * a + 1] * h,
                            handles[3 * b] * w, handles[3 * b + 1] * h, linePaint);
                }
            }

            /* 2. All 21 joint nodes (clean, uncluttered dots) */
            for (int i = 0; i < HANDLE_COUNT; i++) {
                if (handles[3 * i + 2] < 0.5f) continue;
                float cx = handles[3 * i] * w;
                float cy = handles[3 * i + 1] * h;
                boolean isPrimary = (i == 0 || i == 4 || i == 8 || i == 12 || i == 15 || i == 19);
                boolean isHips = (i == 4);
                boolean sel = (i == selectedHandle);
                float r = (sel ? 13.5f : (isPrimary ? 9.5f : 7.0f)) * density;

                if (sel) {
                    fillPaint.setColor(toolMode == TOOL_MOVE ? 0xDDFF9F1C : 0xDDFF4FA3);
                    ringPaint.setColor(0xFFFFFFFF);
                } else if (isHips) {
                    fillPaint.setColor(0xBB10B981);
                    ringPaint.setColor(0xFFA7F3D0);
                } else if (isPrimary) {
                    fillPaint.setColor(0xAAFF9F1C);
                    ringPaint.setColor(0xFFFFE082);
                } else {
                    fillPaint.setColor(0x992563EB);
                    ringPaint.setColor(0xCC93C5FD);
                }
                canvas.drawCircle(cx, cy, r, fillPaint);
                canvas.drawCircle(cx, cy, r, ringPaint);
            }

            /* 3. Interactive 3D XYZ Gizmo on Selected Node */
            if (selectedHandle >= 0 && selectedHandle < HANDLE_COUNT
                    && gizmoAxes != null && gizmoAxes.length >= 10 && gizmoAxes[8] > 0.5f) {
                float ox = gizmoAxes[0] * w;
                float oy = gizmoAxes[1] * h;
                float[] seg = new float[4];

                if (toolMode == TOOL_ROTATE) {
                    /* Dashed outer trackball ring to visually distinguish Rotate mode */
                    rotRingPaint.setColor(isDragging && activeAxis == AXIS_FREE ? COLOR_ACTIVE_AXIS : 0xCCFF85C0);
                    canvas.drawCircle(ox, oy, 46f * density, rotRingPaint);
                } else {
                    /* Translucent free-move center halo */
                    ringPaint.setColor(isDragging && activeAxis == AXIS_FREE ? COLOR_ACTIVE_AXIS : 0xAAFFFFFF);
                    canvas.drawCircle(ox, oy, 18.5f * density, ringPaint);
                }

                int[] axIds = { AXIS_X, AXIS_Y, AXIS_Z };
                int[] axColors = { COLOR_X, COLOR_Y, COLOR_Z };
                String[] axLabels = { "X", "Y", "Z" };

                for (int k = 0; k < 3; k++) {
                    int ax = axIds[k];
                    boolean hi = (isDragging && activeAxis == ax);
                    int col = hi ? COLOR_ACTIVE_AXIS : axColors[k];
                    getAxisTipPx(ax, w, h, seg);

                    axisPaint.setColor(col);
                    axisPaint.setStrokeWidth((hi ? 4.2f : 3.0f) * density);
                    canvas.drawLine(seg[0], seg[1], seg[2], seg[3], axisPaint);

                    if (toolMode == TOOL_MOVE) {
                        drawArrowHead(canvas, seg[0], seg[1], seg[2], seg[3], col);
                    }

                    /* Tip Axis Badge (X / Y / Z) */
                    float br = (hi ? 12f : 10f) * density;
                    float dx = seg[2] - seg[0], dy = seg[3] - seg[1];
                    float len = Math.max((float) Math.hypot(dx, dy), 1f);
                    float bx = seg[2] + (dx / len) * (toolMode == TOOL_MOVE ? 11f * density : 2f * density);
                    float by = seg[3] + (dy / len) * (toolMode == TOOL_MOVE ? 11f * density : 2f * density);

                    fillPaint.setColor(col);
                    canvas.drawCircle(bx, by, br, fillPaint);
                    ringPaint.setColor(0xFFFFFFFF);
                    canvas.drawCircle(bx, by, br, ringPaint);
                    canvas.drawText(axLabels[k], bx, by + 3.8f * density, badgeTextPaint);
                }

                /* Selected Node Name & Mode Tag above gizmo */
                String tag = HANDLE_NAMES[selectedHandle] + (toolMode == TOOL_MOVE ? " · 移动" : " · 旋转");
                canvas.drawText(tag, ox, oy - 24f * density, textPaint);
            }
        }

        /* Detail Finger (10) or Toe (10) visible selectable nodes */
        if (showSkeleton && nodeLayer != NODE_LAYER_BODY && detailHandles != null && detailHandles.length >= 30) {
            String[] names = (nodeLayer == NODE_LAYER_FINGERS) ? FINGER_NAMES : TOE_NAMES;
            String[] shortIdx = { "L1","L2","L3","L4","L5","R1","R2","R3","R4","R5" };
            for (int i = 0; i < 10; i++) {
                if (detailHandles[3 * i + 2] < 0.5f) continue;
                float hx = detailHandles[3 * i] * w;
                float hy = detailHandles[3 * i + 1] * h;
                boolean isSel = (i == selectedDetailNode);
                boolean isLeft = (i < 5);
                int fillCol = isSel ? 0xFFFF9F1C : (isLeft ? 0xE638BDF8 : 0xE6FBBF24);
                float r = (isSel ? 12.5f : 8.5f) * density;
                fillPaint.setColor(fillCol);
                canvas.drawCircle(hx, hy, r, fillPaint);
                ringPaint.setColor(isSel ? 0xFFFFFFFF : 0xCCFFFFFF);
                canvas.drawCircle(hx, hy, r, ringPaint);
                canvas.drawText(shortIdx[i], hx, hy + 3.4f * density, badgeTextPaint);
                if (isSel) {
                    String hint = names[i] + (nodeLayer == NODE_LAYER_FINGERS
                            ? " · 上下拖弯曲 / 左右拖偏摆" : " · 上下拖弯曲 / 左右拖张趾");
                    canvas.drawText(hint, hx, hy - 18f * density, textPaint);
                }
            }
        }

        /* Live gaze tracking reticle & trajectory trail */
        if (gazeActive) {
            long nowMs = System.currentTimeMillis();
            if (gazeExpireMs > 0L && nowMs > gazeExpireMs) {
                gazeActive = false;
                gazeTrailCount = 0;
            } else {
                if (gazeTrailCount >= 2) {
                    gazePaint.setStyle(Paint.Style.STROKE);
                    gazePaint.setStrokeCap(Paint.Cap.ROUND);
                    for (int i = 1; i < gazeTrailCount; i++) {
                        float frac = i / (float) gazeTrailCount;
                        int a = Math.round(frac * 150f);
                        gazePaint.setColor((a << 24) | 0x0038BDF8);
                        gazePaint.setStrokeWidth((1.5f + frac * 2.2f) * density);
                        canvas.drawLine(gazeTrailX[i - 1] * w, gazeTrailY[i - 1] * h,
                                gazeTrailX[i] * w, gazeTrailY[i] * h, gazePaint);
                    }
                }
                float gx = gazeNormX * w;
                float gy = gazeNormY * h;
                int baseCol = gazeLocked ? 0xFF38BDF8 : 0xFFFBBF24;
                gazePaint.setStyle(Paint.Style.STROKE);
                gazePaint.setStrokeWidth(2.2f * density);
                gazePaint.setColor((0xCC << 24) | (baseCol & 0x00FFFFFF));
                float rOuter = (gazeLocked ? 14f : 11f) * density;
                canvas.drawCircle(gx, gy, rOuter, gazePaint);
                gazePaint.setStyle(Paint.Style.FILL);
                gazePaint.setColor(baseCol);
                canvas.drawCircle(gx, gy, 4.2f * density, gazePaint);
                if (!gazeLabel.isEmpty()) {
                    canvas.drawText(gazeLabel, gx, gy - 19f * density, textPaint);
                }
                if (gazeExpireMs > 0L) postInvalidateOnAnimation();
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
