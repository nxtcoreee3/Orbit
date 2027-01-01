package com.nxtcoreee3.orbitlink;

import android.content.Context;
import android.graphics.BlurMaskFilter;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.SweepGradient;
import android.os.Bundle;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.accessibility.AccessibilityNodeInfo;
import java.util.Arrays;

/** The T-Embed's dial: drag around the ring to turn it, press the middle to press it. A press lasts as long as the finger does. */
final class ControlView extends View {
    interface Dial { void turn(int steps); void press(boolean down); }
    private static final double STEP = Math.PI / 10;  // 20 steps for a full turn, like the real one
    private final Dial dial;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private boolean pressing, turning;
    private double last, rest, shown;
    private int[] ring;
    private final Paint light = new Paint(Paint.ANTI_ALIAS_FLAG), halo = new Paint(Paint.ANTI_ALIAS_FLAG);

    ControlView(Context c, Dial d) { super(c); dial = d; setFocusable(true); setContentDescription("Dial. Swipe up or down to turn it, double tap to press it"); }

    /** The colours of the T-Embed's light ring, the first one on the right, or null. */
    void lights(int[] c) {
        if (Arrays.equals(c, ring)) return; ring = c; if (c == null || getWidth() == 0) { invalidate(); return; }
        float r = getWidth() / 2f, w = r * .13f; int[] round = Arrays.copyOf(c, 9); round[8] = c[0]; SweepGradient g = new SweepGradient(r, r, round, null);
        for (Paint p : new Paint[]{halo, light}) { p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(w); p.setShader(g); }
        halo.setMaskFilter(new BlurMaskFilter(r * .07f, BlurMaskFilter.Blur.NORMAL)); invalidate();
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) { int[] c = ring; ring = null; lights(c); }
    @Override protected void onMeasure(int w, int h) { int s = Math.min(MeasureSpec.getSize(w), Math.round(208 * getResources().getDisplayMetrics().density)); setMeasuredDimension(s, s); }
    @Override protected void onDraw(Canvas c) {
        float r = getWidth() / 2f, d = getResources().getDisplayMetrics().density;
        paint.setStyle(Paint.Style.FILL); paint.setColor(0xFF26304A); c.drawCircle(r, r, r, paint);
        if (ring != null && light.getShader() != null) { float at = r * .9f; paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(r * .13f); paint.setColor(0x59000000); c.drawCircle(r, r, at, paint); paint.setStyle(Paint.Style.FILL); c.drawCircle(r, r, at, halo); c.drawCircle(r, r, at, light); }
        paint.setColor(turning ? 0xFF7DA2FF : 0xFF6F7FA8);
        for (int i = 0; i < 20; i++) { double a = shown + i * STEP; c.drawCircle(r + (float) Math.cos(a) * r * .7f, r + (float) Math.sin(a) * r * .7f, (i == 0 ? 5.5f : 3) * d, paint); }
        paint.setColor(pressing ? 0xFF7DA2FF : 0xFF141A2B); c.drawCircle(r, r, r * .52f, paint);
        paint.setColor(pressing ? 0xFF0A1024 : 0xFFF2F5FF); paint.setTextSize(17 * getResources().getDisplayMetrics().scaledDensity); paint.setTextAlign(Paint.Align.CENTER);
        c.drawText("Press", r, r - (paint.ascent() + paint.descent()) / 2, paint);
    }
    private double angle(MotionEvent e) { return Math.atan2(e.getY() - getHeight() / 2f, e.getX() - getWidth() / 2f); }
    @Override public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: {
                float r = getWidth() / 2f; double far = Math.hypot(e.getX() - r, e.getY() - r); if (far > r) return false;
                getParent().requestDisallowInterceptTouchEvent(true);  // the page must not scroll while the dial is used
                if (far < r * .52) press(true); else { turning = true; last = angle(e); rest = 0; } break;
            }
            case MotionEvent.ACTION_MOVE:
                if (turning) {
                    double now = angle(e), by = now - last; if (by > Math.PI) by -= 2 * Math.PI; if (by < -Math.PI) by += 2 * Math.PI; last = now; rest += by; shown += by;
                    int steps = (int) (rest / STEP); if (steps != 0) { rest -= steps * STEP; dial.turn(steps); performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK); }
                }
                break;
            case MotionEvent.ACTION_UP: case MotionEvent.ACTION_CANCEL: letGo(); break;
            default: return true;
        }
        invalidate(); return true;
    }
    private void press(boolean down) { if (pressing == down) return; pressing = down; dial.press(down); if (down) performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY); invalidate(); }
    /** Also when the page goes away while a finger is still down. */
    void letGo() { turning = false; press(false); }
    @Override protected void onDetachedFromWindow() { letGo(); super.onDetachedFromWindow(); }

    @Override public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo i) { super.onInitializeAccessibilityNodeInfo(i); i.setClickable(true); i.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_CLICK); i.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_FORWARD); i.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_BACKWARD); }
    @Override public boolean performAccessibilityAction(int a, Bundle b) {
        if (a == AccessibilityNodeInfo.ACTION_CLICK) { dial.press(true); dial.press(false); return true; }
        if (a == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD || a == AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD) { dial.turn(a == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD ? 1 : -1); return true; }
        return super.performAccessibilityAction(a, b);
    }
}
