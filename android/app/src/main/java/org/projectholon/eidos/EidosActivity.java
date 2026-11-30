package org.projectholon.eidos;

import android.content.Context;
import android.graphics.Insets;
import android.os.Build;
import android.util.Log;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.View;
import android.view.WindowInsets;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

/*
 * eidos on Android: SDL's activity, with one change to what the game is
 * told about the screen's edges (SDL_GetWindowSafeArea).
 *
 * SDL counts the system's gesture areas (the swipe down from the top, the
 * home gesture at the bottom, the back gestures at the sides) as unsafe.
 * In a fullscreen game those are only places a swipe starts; nothing
 * covers the picture there, so the one-screen layout would leave empty
 * bands for nothing.  The game is told only about what does cover it: the
 * display's cutouts (a camera hole) and the system bars while they show.
 *
 * On a dual-screen handheld the second display shows the second DS screen
 * (DualScreen, host/dual.c).
 *
 * The surface also asks for 60 frames a second.  A 90 or 120 Hz screen
 * then switches to 60 Hz where it can, and every frame of the game is shown
 * for one refresh; at 120 Hz a frame was shown for one, two or three
 * refreshes as its work crossed a refresh, and at 90 Hz the 59.83 fps clock
 * cannot divide the refresh at all.
 */
public class EidosActivity extends SDLActivity {

    static class EidosSurface extends SDLSurface {
        EidosSurface(Context context) {
            super(context);
        }

        @Override
        public WindowInsets onApplyWindowInsets(View v, WindowInsets insets) {
            WindowInsets out = super.onApplyWindowInsets(v, insets);

            if (Build.VERSION.SDK_INT >= 30 /* Android 11 (R) */) {
                Insets in = insets.getInsets(WindowInsets.Type.systemBars() |
                                             WindowInsets.Type.displayCutout());

                SDLActivity.onNativeInsetsChanged(in.left, in.right, in.top, in.bottom);
            }
            return out;
        }

        @Override
        public void surfaceCreated(SurfaceHolder holder) {
            super.surfaceCreated(holder);
            if (Build.VERSION.SDK_INT >= 30 /* Android 11 (R) */) {
                holder.getSurface().setFrameRate(60.0f, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
            }
        }
    }

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new EidosSurface(context);
    }

    private DualScreen dual;

    @Override
    protected void onResume() {
        super.onResume();
        if (mBrokenLibraries) {
            return;                     /* libmain.so did not load          */
        }
        try {
            if (dual == null) {
                dual = new DualScreen(this);
                dual.start();
            } else {
                dual.update();
            }
        } catch (UnsatisfiedLinkError e) {
            Log.w("eidos", "dual screen: not in this build", e);
            dual = null;
        }
    }

    @Override
    protected void onDestroy() {
        if (dual != null) {
            dual.stop();
            dual = null;
        }
        super.onDestroy();
    }
}
