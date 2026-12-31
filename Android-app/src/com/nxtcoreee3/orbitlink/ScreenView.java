package com.nxtcoreee3.orbitlink;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Outline;
import android.graphics.Paint;
import android.graphics.Rect;
import android.view.View;
import android.view.ViewOutlineProvider;

/** Shows the T-Embed's screen as wide as there is room, always in its own shape. */
final class ScreenView extends View {
    private final Bitmap picture = Bitmap.createBitmap(Screen.WIDTH, Screen.HEIGHT, Bitmap.Config.ARGB_8888);
    private final Paint smooth = new Paint(Paint.FILTER_BITMAP_FLAG);
    private final Rect to = new Rect();

    ScreenView(Context c) {
        super(c); setContentDescription("The screen of your T-Embed"); setClipToOutline(true);
        setOutlineProvider(new ViewOutlineProvider() { @Override public void getOutline(View v, Outline o) { o.setRoundRect(0, 0, v.getWidth(), v.getHeight(), 10 * getResources().getDisplayMetrics().density); } });
    }
    void show(int[] pixels) { picture.setPixels(pixels, 0, Screen.WIDTH, 0, 0, Screen.WIDTH, Screen.HEIGHT); invalidate(); }
    @Override protected void onMeasure(int w, int h) { int wide = MeasureSpec.getSize(w); setMeasuredDimension(wide, wide * Screen.HEIGHT / Screen.WIDTH); }
    @Override protected void onDraw(Canvas c) { to.set(0, 0, getWidth(), getHeight()); c.drawBitmap(picture, null, to, smooth); }
}
