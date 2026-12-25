package org.projectholon.eidos;

import android.Manifest;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Insets;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.view.Display;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;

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
 * The surface also asks for 60 frames a second.  A 90 or 120 Hz screen
 * then switches to 60 Hz where it can, and every frame of the game is shown
 * for one refresh; at 120 Hz a frame was shown for one, two or three
 * refreshes as its work crossed a refresh, and at 90 Hz the 59.83 fps clock
 * cannot divide the refresh at all.
 *
 * The player's profiles (saves, settings, mods) live in Documents/eidos on
 * the shared storage, where a file manager or a computer can reach them
 * (host/main.c, public_user_dir).  That needs access to all files from
 * Android 11 on (the storage permission before): the app asks once, at its
 * first start, and the game starts only when the player comes back from the
 * system's page (SDL starts the game's thread once the activity is in front).
 * The folder goes to the game in EIDOS_PUBLIC_DIR, and only while the access
 * is there: without it the profiles stay in the app's own folder.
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

        private void applyFrameRate(SurfaceHolder holder) {
            Surface s = holder != null ? holder.getSurface() : null;
            if (s == null || !s.isValid()) {
                return;
            }
            if (Build.VERSION.SDK_INT >= 31 /* Android 12 (S) */) {
                s.setFrameRate(60.0f, Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE,
                               Surface.CHANGE_FRAME_RATE_ALWAYS);
            } else if (Build.VERSION.SDK_INT >= 30 /* Android 11 (R) */) {
                s.setFrameRate(60.0f, Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE);
            }
        }

        @Override
        public void surfaceCreated(SurfaceHolder holder) {
            super.surfaceCreated(holder);
            applyFrameRate(holder);
        }

        @Override
        public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
            super.surfaceChanged(holder, format, width, height);
            applyFrameRate(holder);
        }
    }

    private static final int REQUEST_STORAGE = 0x6569;     /* (not one of SDL's) */

    /* While the system's access page or dialog is up: the game waits for the
     * player's answer before it starts (getArguments).  SDL can start the
     * game's thread in the moment before the page covers the activity. */
    private static final Object sAskLock = new Object();
    private static boolean sAsking;
    private boolean mLeftForPage;

    private boolean haveFileAccess() {
        if (Build.VERSION.SDK_INT >= 30 /* Android 11 (R) */) {
            return Environment.isExternalStorageManager();
        }
        return checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)
            == PackageManager.PERMISSION_GRANTED;
    }

    private static void askDone() {
        synchronized (sAskLock) {
            sAsking = false;
            sAskLock.notifyAll();
        }
    }

    private void lockDisplay60Hz() {
        Window w = getWindow();
        if (w == null) {
            return;
        }
        WindowManager.LayoutParams lp = w.getAttributes();
        lp.preferredRefreshRate = 60.0f;
        if (Build.VERSION.SDK_INT >= 23) {
            Display d = Build.VERSION.SDK_INT >= 30 ? getDisplay()
                : getWindowManager().getDefaultDisplay();
            if (d != null) {
                Display.Mode cur = d.getMode();
                Display.Mode best = null;
                float bestDiff = 1000.0f;
                for (Display.Mode m : d.getSupportedModes()) {
                    if (m.getPhysicalWidth() == cur.getPhysicalWidth()
                        && m.getPhysicalHeight() == cur.getPhysicalHeight()) {
                        float diff = Math.abs(m.getRefreshRate() - 60.0f);
                        if (diff < bestDiff) {
                            bestDiff = diff;
                            best = m;
                        }
                    }
                }
                if (best != null && bestDiff < 3.0f) {
                    lp.preferredDisplayModeId = best.getModeId();
                }
            }
        }
        w.setAttributes(lp);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        SharedPreferences prefs = getSharedPreferences("eidos", MODE_PRIVATE);
        boolean ask = !haveFileAccess() && !prefs.getBoolean("asked_file_access", false);

        if (ask) {
            synchronized (sAskLock) {
                sAsking = true;
            }
        }
        super.onCreate(savedInstanceState);
        lockDisplay60Hz();
        if (ask) {
            prefs.edit().putBoolean("asked_file_access", true).apply();
            try {
                if (Build.VERSION.SDK_INT >= 30) {
                    startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                                             Uri.parse("package:" + getPackageName())));
                } else {
                    requestPermissions(new String[]{Manifest.permission.WRITE_EXTERNAL_STORAGE},
                                       REQUEST_STORAGE);
                }
            } catch (Exception e) {
                askDone();      /* (no such page on this system: the profiles stay in the app's folder) */
            }
        }
    }

    @Override
    protected void onPause() {
        synchronized (sAskLock) {
            if (sAsking) {
                mLeftForPage = true;
            }
        }
        super.onPause();
    }

    @Override
    protected void onResume() {
        boolean back;

        synchronized (sAskLock) {
            back = sAsking && mLeftForPage && Build.VERSION.SDK_INT >= 30;
        }
        if (back) {
            askDone();          /* back from the access page, with whatever the player chose */
        }
        super.onResume();
        lockDisplay60Hz();
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        if (requestCode == REQUEST_STORAGE) {
            askDone();
            return;
        }
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
    }

    /* Called on the game's thread just before the game starts. */
    @Override
    protected String[] getArguments() {
        synchronized (sAskLock) {
            while (sAsking) {
                try {
                    sAskLock.wait();
                } catch (InterruptedException e) {
                    break;
                }
            }
        }
        if (haveFileAccess()) {
            java.io.File dir = new java.io.File(
                Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS), "eidos");

            if (dir.isDirectory() || dir.mkdirs()) {
                SDLActivity.nativeSetenv("EIDOS_PUBLIC_DIR", dir.getAbsolutePath());
            }
        }
        return super.getArguments();
    }

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new EidosSurface(context);
    }
}
