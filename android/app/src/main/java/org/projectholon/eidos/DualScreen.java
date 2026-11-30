package org.projectholon.eidos;

import android.app.Activity;
import android.app.Presentation;
import android.content.Context;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.view.Display;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.FrameLayout;

/*
 * The second display of a dual-screen handheld (the AYN Thor, the Ayaneo
 * Flip DS, ...): a Presentation there holding one SurfaceView, whose Surface
 * goes to the game (host/dual.c).  The game draws the second DS screen into
 * it and reads fingers on it as the stylus (engine/platform/plat_dual.h).
 *
 * With no second display nothing happens and the game keeps its own
 * layouts.  A display that comes or goes while the game runs is followed.
 */
final class DualScreen implements DisplayManager.DisplayListener {

    private static final String TAG = "eidos";

    static native void nativeDualSurface(Object surface, int w, int h);
    static native void nativeDualSurfaceGone();
    static native void nativeDualTouch(int down, int x, int y);

    private final Activity activity;
    private final DisplayManager displays;
    private Screen shown;

    DualScreen(Activity activity) {
        this.activity = activity;
        this.displays = (DisplayManager) activity.getSystemService(Context.DISPLAY_SERVICE);
    }

    /* Throws UnsatisfiedLinkError when the native side is not in this
     * build, so the caller can leave the second display alone (a native
     * method binds only at its first call; without this the error would
     * come later, from a touch or a Surface, on the UI thread). */
    void start() {
        nativeDualTouch(0, 0, 0);
        if (displays == null) {
            return;
        }
        displays.registerDisplayListener(this, new Handler(Looper.getMainLooper()));
        update();
    }

    void stop() {
        if (displays != null) {
            displays.unregisterDisplayListener(this);
        }
        hide();
    }

    /* The display for the second screen: one the system offers for
     * presentations, else any display that is not the activity's own. */
    private Display pick() {
        int own = Display.DEFAULT_DISPLAY;

        if (Build.VERSION.SDK_INT >= 30 && activity.getDisplay() != null) {
            own = activity.getDisplay().getDisplayId();
        }
        for (Display d : displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) {
            if (d.getDisplayId() != own && d.getState() != Display.STATE_OFF) {
                return d;
            }
        }
        for (Display d : displays.getDisplays()) {
            if (d.getDisplayId() != own && d.getState() != Display.STATE_OFF) {
                return d;
            }
        }
        return null;
    }

    void update() {
        Display d = pick();

        if (shown != null && (d == null || shown.getDisplay().getDisplayId() != d.getDisplayId())) {
            hide();
        }
        if (d == null || shown != null || activity.isFinishing()) {
            return;
        }
        try {
            shown = new Screen(activity, d);
            shown.show();
            Log.i(TAG, "dual screen: second display " + d.getDisplayId() + " (" + d.getName() + ")");
        } catch (WindowManager.InvalidDisplayException | WindowManager.BadTokenException e) {
            Log.w(TAG, "dual screen: cannot show on display " + d.getDisplayId(), e);
            shown = null;
        }
    }

    private void hide() {
        if (shown != null) {
            shown.dismiss();            /* its surfaceDestroyed tells the game */
            shown = null;
        }
    }

    @Override public void onDisplayAdded(int id) { update(); }
    @Override public void onDisplayRemoved(int id) { update(); }
    @Override public void onDisplayChanged(int id) {
        /* a new size or rotation: the SurfaceView was sized for the old one */
        if (shown != null && shown.getDisplay().getDisplayId() == id) {
            shown.relayout();       /* in place: the window is never closed */
        }
        update();
    }

    /* The Presentation: one SurfaceView, all of the display. */
    private static final class Screen extends Presentation implements SurfaceHolder.Callback {

        private final android.graphics.Point laidOut = new android.graphics.Point();
        private SurfaceView view;
        /* the finger that is the stylus (MotionEvent pointer id), or -1 */
        private int stylus = -1;

        Screen(Context context, Display display) {
            super(context, display);
        }

        /* the DS screen's shape (256 x 192), as large as fits the display */
        private static FrameLayout.LayoutParams fit(android.graphics.Point size) {
            int w, h;

            if ((long) size.x * 192 <= (long) size.y * 256) {
                w = size.x;
                h = size.x * 192 / 256;
            } else {
                h = size.y;
                w = size.y * 256 / 192;
            }
            return new FrameLayout.LayoutParams(Math.max(1, w), Math.max(1, h), Gravity.CENTER);
        }

        /* The display changed (Android says so for its brightness, refresh
         * rate or power too): only a new size lays the view out again, in
         * place, and its surface then reports the new size (surfaceChanged).
         * The window stays: closing it would blank the display and take
         * the game out of two-display mode for a moment. */
        void relayout() {
            android.graphics.Point now = new android.graphics.Point();

            if (view == null) {
                return;
            }
            getDisplay().getRealSize(now);
            if (now.equals(laidOut)) {
                return;
            }
            Log.i(TAG, "dual screen: display " + getDisplay().getDisplayId() + " now "
                    + now.x + "x" + now.y + " (was " + laidOut.x + "x" + laidOut.y + ")");
            laidOut.set(now.x, now.y);
            view.setLayoutParams(fit(now));
        }

        @Override
        protected void onCreate(Bundle state) {
            super.onCreate(state);
            FrameLayout root = new FrameLayout(getContext());
            android.graphics.Point size = new android.graphics.Point();

            view = new SurfaceView(getContext());
            /* centred on black: the game copies its picture in at this size */
            getDisplay().getRealSize(size);
            laidOut.set(size.x, size.y);
            root.setBackgroundColor(Color.BLACK);
            view.getHolder().setFormat(PixelFormat.RGBA_8888);
            view.getHolder().addCallback(this);
            view.setOnTouchListener(this::touch);
            root.addView(view, fit(size));
            setContentView(root);
            /* touches only: the buttons and sticks stay with the game's
             * window, which a focused window here would take them from */
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                    | WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
            immersive(view);
        }

        /* no status or navigation bar over the picture */
        @SuppressWarnings("deprecation")
        private void immersive(View view) {
            if (Build.VERSION.SDK_INT >= 30) {
                getWindow().setDecorFitsSystemWindows(false);
                WindowInsetsController c = getWindow().getInsetsController();
                if (c != null) {
                    c.hide(WindowInsets.Type.systemBars());
                    c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                }
            } else {
                view.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
            }
        }

        /* One finger is the stylus: the first down, until it lifts.  Other
         * fingers are ignored, and a second finger never takes over (its
         * index can become 0 once the first lifts). */
        private boolean touch(View v, MotionEvent e) {
            int w = Math.max(1, v.getWidth()), h = Math.max(1, v.getHeight());
            int action = e.getActionMasked();
            int at;

            if (action == MotionEvent.ACTION_DOWN) {
                stylus = e.getPointerId(0);
            }
            at = stylus >= 0 ? e.findPointerIndex(stylus) : -1;
            if (at < 0) {
                if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
                    stylus = -1;
                }
                return true;
            }
            int x = (int) (e.getX(at) * 65535f / w), y = (int) (e.getY(at) * 65535f / h);

            switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_MOVE:
                nativeDualTouch(1, x, y);
                break;
            case MotionEvent.ACTION_POINTER_UP:
                if (e.getActionIndex() == at) {
                    nativeDualTouch(0, x, y);   /* the stylus finger lifted */
                    stylus = -1;
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                nativeDualTouch(0, x, y);
                stylus = -1;
                break;
            default:
                break;
            }
            return true;
        }

        @Override
        public void surfaceCreated(SurfaceHolder holder) {
            if (Build.VERSION.SDK_INT >= 30) {
                /* as the game's own surface (EidosActivity): 60 a second */
                try {
                    holder.getSurface().setFrameRate(60.0f, android.view.Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
                } catch (IllegalArgumentException | IllegalStateException e) {
                    Log.w(TAG, "dual screen: no frame rate", e);
                }
            }
        }

        @Override
        public void surfaceChanged(SurfaceHolder holder, int format, int w, int h) {
            nativeDualSurface(holder.getSurface(), w, h);
        }

        @Override
        public void surfaceDestroyed(SurfaceHolder holder) {
            nativeDualSurfaceGone();
        }
    }
}
