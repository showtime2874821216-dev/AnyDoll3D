package com.anydoll.desk3d.ui;

import android.content.Context;
import android.graphics.Typeface;
import android.graphics.drawable.ClipDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.LayerDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;

/**
 * Refined dark frosted-glass Studio UI design system inspired by modern tactile
 * physics labs (minimal monochrome smoked glass, 1dp hairlines, thin glowing
 * sliders with live value badges, and calm anthropomorphic copy).
 */
public final class StudioUiKit {

    public static final int GLASS_SHEET      = 0xEB0B0F17;
    public static final int GLASS_BAR        = 0xD40D121C;
    public static final int GLASS_CARD       = 0xA6131A26;
    public static final int GLASS_PILL_IDLE  = 0x1AFFFFFF;
    public static final int GLASS_PILL_HOVER = 0x26FFFFFF;
    public static final int HAIRLINE         = 0x24FFFFFF;
    public static final int HAIRLINE_STRONG  = 0x3DFFFFFF;

    public static final int ACCENT_CYAN      = 0xFF38BDF8;
    public static final int ACCENT_CYAN_BG   = 0x3338BDF8;
    public static final int ACCENT_CYAN_LINE = 0x8838BDF8;

    public static final int ACCENT_ROSE      = 0xFFF472B6;
    public static final int ACCENT_ROSE_BG   = 0x33F472B6;
    public static final int ACCENT_ROSE_LINE = 0x88F472B6;

    public static final int ACCENT_MINT      = 0xFF34D399;
    public static final int ACCENT_MINT_BG   = 0x2E34D399;
    public static final int ACCENT_AMBER     = 0xFFFBBF24;
    public static final int ACCENT_AMBER_BG  = 0x2EFBBF24;

    public static final int TEXT_PRIMARY     = 0xFFF1F5F9;
    public static final int TEXT_SECONDARY   = 0xFF94A3B8;
    public static final int TEXT_MUTED       = 0xFF64748B;

    private StudioUiKit() {}

    public static int dp(Context ctx, float v) {
        return Math.round(v * ctx.getResources().getDisplayMetrics().density);
    }

    public static GradientDrawable glassRect(Context ctx, int fill, int stroke, float radiusDp) {
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(fill);
        gd.setCornerRadius(dp(ctx, radiusDp));
        if (stroke != 0) {
            gd.setStroke(Math.max(1, dp(ctx, 0.9f)), stroke);
        }
        return gd;
    }

    public static GradientDrawable circle(Context ctx, int fill, int stroke, float sizeDp) {
        GradientDrawable gd = new GradientDrawable();
        gd.setShape(GradientDrawable.OVAL);
        gd.setColor(fill);
        int sz = dp(ctx, sizeDp);
        gd.setSize(sz, sz);
        if (stroke != 0) {
            gd.setStroke(Math.max(1, dp(ctx, 1.2f)), stroke);
        }
        return gd;
    }

    /** Sleek frosted section card with title & calm anthropomorphic subtitle. */
    public static LinearLayout sectionCard(Context ctx, String title, String subtitle) {
        LinearLayout card = new LinearLayout(ctx);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(ctx, 12), dp(ctx, 10), dp(ctx, 12), dp(ctx, 10));
        card.setBackground(glassRect(ctx, GLASS_CARD, HAIRLINE, 14));

        if (title != null && !title.isEmpty()) {
            TextView tv = new TextView(ctx);
            tv.setText(title);
            tv.setTextColor(TEXT_PRIMARY);
            tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
            tv.setTypeface(Typeface.DEFAULT_BOLD);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            lp.bottomMargin = dp(ctx, (subtitle != null && !subtitle.isEmpty()) ? 2 : 7);
            card.addView(tv, lp);
        }
        if (subtitle != null && !subtitle.isEmpty()) {
            TextView sub = new TextView(ctx);
            sub.setText(subtitle);
            sub.setTextColor(TEXT_SECONDARY);
            sub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.5f);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            lp.bottomMargin = dp(ctx, 8);
            card.addView(sub, lp);
        }
        return card;
    }

    /** Minimalist smoked-glass pill chip with active hairline glow. */
    public static TextView chip(Context ctx, String text, boolean active, int accent) {
        TextView tv = new TextView(ctx);
        tv.setText(text);
        tv.setSingleLine(true);
        tv.setGravity(Gravity.CENTER);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.2f);
        tv.setPadding(dp(ctx, 11), dp(ctx, 6.5f), dp(ctx, 11), dp(ctx, 6.5f));
        styleChip(ctx, tv, active, accent);
        return tv;
    }

    public static void styleChip(Context ctx, TextView tv, boolean active, int accent) {
        int bg = active ? ((accent & 0x00FFFFFF) | 0x33000000) : GLASS_PILL_IDLE;
        int bd = active ? ((accent & 0x00FFFFFF) | 0x99000000) : HAIRLINE;
        tv.setTextColor(active ? 0xFFFFFFFF : TEXT_PRIMARY);
        tv.setTypeface(active ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        tv.setBackground(glassRect(ctx, bg, bd, 16));
    }

    /** Material / color swatch chip with embedded tactile dot on dark glass. */
    public static LinearLayout swatchChip(Context ctx, String label, int dotColor, boolean active, int accent) {
        LinearLayout box = new LinearLayout(ctx);
        box.setOrientation(LinearLayout.HORIZONTAL);
        box.setGravity(Gravity.CENTER_VERTICAL);
        box.setPadding(dp(ctx, 9), dp(ctx, 6), dp(ctx, 11), dp(ctx, 6));
        int bg = active ? ((accent & 0x00FFFFFF) | 0x33000000) : GLASS_PILL_IDLE;
        int bd = active ? ((accent & 0x00FFFFFF) | 0xAA000000) : HAIRLINE;
        box.setBackground(glassRect(ctx, bg, bd, 16));

        View dot = new View(ctx);
        dot.setBackground(circle(ctx, dotColor, 0x66FFFFFF, 10));
        LinearLayout.LayoutParams dlp = new LinearLayout.LayoutParams(dp(ctx, 10), dp(ctx, 10));
        dlp.rightMargin = dp(ctx, 6);
        box.addView(dot, dlp);

        TextView tv = new TextView(ctx);
        tv.setText(label);
        tv.setSingleLine(true);
        tv.setTextColor(active ? 0xFFFFFFFF : TEXT_PRIMARY);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.2f);
        tv.setTypeface(active ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        box.addView(tv);
        return box;
    }

    /** Style any Android SeekBar into a thin 3dp glowing studio fader. */
    public static void styleSeekBar(Context ctx, SeekBar sb, int accent) {
        GradientDrawable bgTrack = new GradientDrawable();
        bgTrack.setColor(0x2BFFFFFF);
        bgTrack.setCornerRadius(dp(ctx, 2));
        bgTrack.setSize(-1, dp(ctx, 3));

        GradientDrawable fgTrack = new GradientDrawable();
        fgTrack.setColor(accent);
        fgTrack.setCornerRadius(dp(ctx, 2));
        fgTrack.setSize(-1, dp(ctx, 3));
        ClipDrawable fgClip = new ClipDrawable(fgTrack, Gravity.START, ClipDrawable.HORIZONTAL);

        LayerDrawable ld = new LayerDrawable(new Drawable[]{ bgTrack, fgClip });
        ld.setId(0, android.R.id.background);
        ld.setId(1, android.R.id.progress);
        sb.setProgressDrawable(ld);
        sb.setThumb(circle(ctx, 0xFFFFFFFF, accent, 14));
        sb.setThumbOffset(dp(ctx, 4));
        sb.setSplitTrack(false);
        sb.setMinimumHeight(dp(ctx, 26));
        sb.setPadding(dp(ctx, 6), dp(ctx, 4), dp(ctx, 6), dp(ctx, 4));
    }

    public interface SliderFormatter {
        String format(int progress);
    }

    public interface SliderChangeListener {
        void onChanged(int progress);
    }

    /** Complete 2-row Studio slider with left title, right live numeric badge, and glowing track. */
    public static SeekBar addStudioSlider(
            Context ctx, LinearLayout parent,
            String label, int max, int progress, int accent,
            SliderFormatter fmt, SliderChangeListener onMove, Runnable onCommit) {
        LinearLayout wrap = new LinearLayout(ctx);
        wrap.setOrientation(LinearLayout.VERTICAL);

        LinearLayout hdr = new LinearLayout(ctx);
        hdr.setOrientation(LinearLayout.HORIZONTAL);
        hdr.setGravity(Gravity.CENTER_VERTICAL);

        TextView lbl = new TextView(ctx);
        lbl.setText(label);
        lbl.setTextColor(TEXT_PRIMARY);
        lbl.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        hdr.addView(lbl, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        final TextView badge = new TextView(ctx);
        badge.setText(fmt.format(progress));
        badge.setTextColor(accent);
        badge.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.5f);
        badge.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        badge.setPadding(dp(ctx, 7), dp(ctx, 2), dp(ctx, 7), dp(ctx, 2));
        badge.setBackground(glassRect(ctx, (accent & 0x00FFFFFF) | 0x22000000,
                (accent & 0x00FFFFFF) | 0x55000000, 10));
        hdr.addView(badge);
        wrap.addView(hdr);

        SeekBar sb = new SeekBar(ctx);
        sb.setMax(max);
        sb.setProgress(Math.max(0, Math.min(max, progress)));
        styleSeekBar(ctx, sb, accent);
        sb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean fromUser) {
                if (!fromUser) return;
                badge.setText(fmt.format(p));
                if (onMove != null) onMove.onChanged(p);
            }
            @Override public void onStartTrackingTouch(SeekBar s) {}
            @Override public void onStopTrackingTouch(SeekBar s) {
                if (onCommit != null) onCommit.run();
            }
        });
        wrap.addView(sb, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        LinearLayout.LayoutParams wlp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        wlp.bottomMargin = dp(ctx, 6);
        parent.addView(wrap, wlp);
        return sb;
    }

    /** Subtle monochrome frosted bottom dock tab with top highlight when active. */
    public static LinearLayout dockTab(Context ctx, String icon, String title, boolean active) {
        LinearLayout tab = new LinearLayout(ctx);
        tab.setOrientation(LinearLayout.VERTICAL);
        tab.setGravity(Gravity.CENTER);
        tab.setPadding(dp(ctx, 4), dp(ctx, 7), dp(ctx, 4), dp(ctx, 7));

        TextView ic = new TextView(ctx);
        ic.setText(icon);
        ic.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        ic.setGravity(Gravity.CENTER);
        tab.addView(ic);

        TextView tx = new TextView(ctx);
        tx.setText(title);
        tx.setSingleLine(true);
        tx.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.2f);
        tx.setGravity(Gravity.CENTER);
        tab.addView(tx);

        styleDockTab(ctx, tab, active);
        return tab;
    }

    public static void styleDockTab(Context ctx, LinearLayout tab, boolean active) {
        if (tab == null || tab.getChildCount() < 2) return;
        tab.setBackground(active
                ? glassRect(ctx, ACCENT_CYAN_BG, ACCENT_CYAN_LINE, 14)
                : null);
        TextView ic = (TextView) tab.getChildAt(0);
        TextView tx = (TextView) tab.getChildAt(1);
        ic.setAlpha(active ? 1.0f : 0.72f);
        tx.setTextColor(active ? 0xFFFFFFFF : TEXT_SECONDARY);
        tx.setTypeface(active ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
    }
}
