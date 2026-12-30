package com.nxtcoreee3.orbitlink;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RadialGradient;
import android.graphics.Shader;
import android.os.SystemClock;
import android.view.View;

/** Orbit's planet with its moon, the same as in the menu of the T-Embed. */
final class PlanetView extends View {
    private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG), ball = new Paint(Paint.ANTI_ALIAS_FLAG), moon = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final float dp = getResources().getDisplayMetrics().density, r = 54 * dp, a = r * 1.75f, b = r * .5f;
    private double angle = .9; private long last;

    PlanetView(Context c) {
        super(c);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        ring.setStyle(Paint.Style.STROKE); ring.setStrokeWidth(7 * dp);
        ball.setShader(new RadialGradient(-r * .35f, -r * .4f, r * 1.6f, new int[]{0xFF8CB2FF, 0xFF5B8CFF, 0xFF213380}, new float[]{0, .5f, 1}, Shader.TileMode.CLAMP));
    }
    @Override protected void onDraw(Canvas c) {
        LinkService.State s = LinkService.state;
        boolean busy = s == LinkService.State.SEARCHING || s == LinkService.State.CONNECTING || s == LinkService.State.PAIRING, moving = ValueAnimator.areAnimatorsEnabled();
        long now = SystemClock.uptimeMillis();
        if (moving && last != 0) angle = (angle + Math.min(now - last, 50) / 1000.0 * (busy ? 2.4 : .6)) % (Math.PI * 2);
        last = now;
        c.translate(getWidth() / 2f, getHeight() / 2f); c.rotate(-16);
        half(c, false); if (Math.sin(angle) < 0) moon(c, s);
        c.drawCircle(0, 0, r, ball);
        half(c, true); if (Math.sin(angle) >= 0) moon(c, s);
        if (moving) postInvalidateOnAnimation();
    }
    private void half(Canvas c, boolean front) { ring.setColor(front ? 0xFFFFC145 : 0xFF7A6030); c.drawArc(-a, -b, a, b, front ? 0 : 180, 180, false, ring); }
    private void moon(Canvas c, LinkService.State s) { moon.setColor(s == LinkService.State.CONNECTED ? 0xFF4ADE80 : 0xFFFFFFFF); c.drawCircle((float) Math.cos(angle) * a, (float) Math.sin(angle) * b, (11 + (float) Math.sin(angle) * 2.5f) * dp, moon); }
}
