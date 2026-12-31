package com.anydoll.desk3d.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

/**
 * Mobile-first touch keyframe timeline scrubber with diamond key markers and glowing playhead.
 */
public final class AnimTimelineView extends View {
    public interface OnSeekListener {
        void onSeek(float timeSec, boolean fromUser);
    }

    private float durationSec = 3.0f;
    private float curTimeSec = 0.0f;
    private float[] keyTimes = new float[0];
    private OnSeekListener listener;

    private final Paint bgPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint borderPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint trackPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint tickPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint keyPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint keySelPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint headPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path diamondPath = new Path();
    private final RectF bgRect = new RectF();
    private final float density;

    public AnimTimelineView(Context ctx) {
        super(ctx);
        density = ctx.getResources().getDisplayMetrics().density;
        bgPaint.setColor(StudioUiKit.GLASS_CARD);
        borderPaint.setColor(StudioUiKit.HAIRLINE);
        borderPaint.setStyle(Paint.Style.STROKE);
        borderPaint.setStrokeWidth(1.0f * density);
        trackPaint.setColor(0x38FFFFFF);
        trackPaint.setStrokeWidth(2.6f * density);
        trackPaint.setStrokeCap(Paint.Cap.ROUND);
        tickPaint.setColor(0x6694A3B8);
        tickPaint.setStrokeWidth(1.0f * density);
        keyPaint.setColor(StudioUiKit.ACCENT_AMBER);
        keySelPaint.setColor(StudioUiKit.ACCENT_ROSE);
        headPaint.setColor(StudioUiKit.ACCENT_CYAN);
        headPaint.setStrokeWidth(2.2f * density);
        textPaint.setColor(StudioUiKit.TEXT_SECONDARY);
        textPaint.setTextSize(9.2f * density);
        textPaint.setTextAlign(Paint.Align.CENTER);
    }

    public void setOnSeekListener(OnSeekListener l) {
        this.listener = l;
    }

    public void setTimelineState(float curTime, float duration, float[] interleavedTimesEasings) {
        this.durationSec = Math.max(0.2f, duration);
        this.curTimeSec = Math.max(0f, Math.min(this.durationSec, curTime));
        if (interleavedTimesEasings != null && interleavedTimesEasings.length >= 2) {
            int n = interleavedTimesEasings.length / 2;
            float[] kt = new float[n];
            for (int i = 0; i < n; i++) kt[i] = interleavedTimesEasings[2 * i];
            this.keyTimes = kt;
        } else {
            this.keyTimes = new float[0];
        }
        invalidate();
    }

    public int findNearestKeyIndex(float thresholdSec) {
        int best = -1;
        float bestD = thresholdSec;
        for (int i = 0; i < keyTimes.length; i++) {
            float d = Math.abs(keyTimes[i] - curTimeSec);
            if (d <= bestD) {
                bestD = d;
                best = i;
            }
        }
        return best;
    }

    private float padX() {
        return 14f * density;
    }

    private float timeToX(float t) {
        float px = padX();
        float w = Math.max(1f, getWidth() - 2f * px);
        return px + (Math.max(0f, Math.min(durationSec, t)) / durationSec) * w;
    }

    private float xToTime(float x) {
        float px = padX();
        float w = Math.max(1f, getWidth() - 2f * px);
        float u = Math.max(0f, Math.min(1f, (x - px) / w));
        /* Snap gently to 0.05s increments for crisp mobile keyframing */
        return Math.round(u * durationSec * 20f) / 20f;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float w = getWidth();
        float h = getHeight();
        if (w <= 0 || h <= 0) return;

        bgRect.set(0.5f, 0.5f, w - 0.5f, h - 0.5f);
        canvas.drawRoundRect(bgRect, 12f * density, 12f * density, bgPaint);
        canvas.drawRoundRect(bgRect, 12f * density, 12f * density, borderPaint);

        float px = padX();
        float trackY = h * 0.62f;
        canvas.drawLine(px, trackY, w - px, trackY, trackPaint);

        /* Ruler ticks every 0.5s (or 1.0s if duration > 6s) */
        float step = durationSec > 6.5f ? 1.0f : 0.5f;
        for (float t = 0f; t <= durationSec + 1e-3f; t += step) {
            float x = timeToX(t);
            boolean major = Math.abs(t - Math.round(t)) < 0.05f;
            float top = major ? (h * 0.22f) : (h * 0.34f);
            canvas.drawLine(x, top, x, trackY - 3f * density, tickPaint);
            if (major) {
                canvas.drawText(String.format(java.util.Locale.US, "%ds", Math.round(t)),
                        x, h * 0.20f, textPaint);
            }
        }

        /* Draw diamond keyframes */
        int nearIdx = findNearestKeyIndex(0.08f);
        float r = 6.2f * density;
        for (int i = 0; i < keyTimes.length; i++) {
            float kx = timeToX(keyTimes[i]);
            diamondPath.reset();
            diamondPath.moveTo(kx, trackY - r);
            diamondPath.lineTo(kx + r, trackY);
            diamondPath.lineTo(kx, trackY + r);
            diamondPath.lineTo(kx - r, trackY);
            diamondPath.close();
            canvas.drawPath(diamondPath, i == nearIdx ? keySelPaint : keyPaint);
        }

        /* Draw playhead */
        float hx = timeToX(curTimeSec);
        canvas.drawLine(hx, 6f * density, hx, h - 6f * density, headPaint);
        canvas.drawCircle(hx, trackY, 4.5f * density, headPaint);
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        int act = event.getActionMasked();
        if (act == MotionEvent.ACTION_DOWN || act == MotionEvent.ACTION_MOVE) {
            if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true);
            float t = xToTime(event.getX());
            curTimeSec = t;
            invalidate();
            if (listener != null) listener.onSeek(t, true);
            return true;
        }
        return super.onTouchEvent(event);
    }
}
