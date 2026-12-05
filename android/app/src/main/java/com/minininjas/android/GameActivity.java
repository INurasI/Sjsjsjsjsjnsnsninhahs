package com.minininjas.android;

import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.RelativeLayout;

import org.libsdl.app.SDLActivity;

import java.io.File;

/**
 * The game window.
 *
 * <p>Everything on screen is SDL's: the SurfaceView, the EGL/Vulkan surface,
 * gamepad and touch input, the audio device. This class only hands the native
 * side the paths it needs, and does so *before* SDLActivity spawns the thread
 * that calls {@code SDL_main}, because the SDK reads them while building its
 * filesystem layout.
 *
 * <p>Load order is explicit and matters. {@code SDL3} first, because everything
 * links it. Then {@code rexruntime}, because {@code libmain.so} has it as a
 * DT_NEEDED entry: bionic can only resolve that name from inside the app's own
 * linker namespace, which is what System.loadLibrary establishes. Last comes
 * {@code main}, which holds {@code SDL_main}.
 *
 * <p>{@code librexgpu-xenos.so} is deliberately NOT in this list. The runtime
 * dlopen()s it by soname after {@code main} has started; loading it early puts
 * it in a different class-loader namespace, and the plugin loader then cannot
 * find it. Dantes-inferno-Android documents the same split.
 */
public class GameActivity extends SDLActivity {

    private static final String TAG = "MiniNinjas";

    private static String sGameRoot;

    /** The on-screen pad, or null when the player turned it off. */
    private TouchControlsView mTouchControls;

    /** Called by {@link LauncherActivity} before starting this activity. */
    static void configure(String gameRoot) {
        sGameRoot = gameRoot;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // Refuse to start without game data.
        //
        // This activity is not a launcher entry point any more, but it can
        // still be reached - an old launcher icon left on the home screen by a
        // previous install, `adb shell am start`, or a stale singleTask entry.
        // Starting SDL here with no imported data made the native side fail
        // during startup, which Android surfaces as "App not installed" even
        // though the package is fine. Sending the user to the launcher instead
        // turns an unexplained crash into an instruction.
        if (!GameData.isImported(this)) {
            Log.w(TAG, "game data missing, opening the launcher instead");
            startActivity(new Intent(this, LauncherActivity.class));
            finish();
            return;
        }

        // Load our library early: the setters below are native calls. Loading
        // it here rather than letting SDL do it later also means the app folder
        // is known before the SDK's first filesystem access.
        MiniNinjasNative.load();

        File files = getFilesDir();
        if (MiniNinjasNative.isLoaded()) {
            MiniNinjasNative.setAppFolder(files.getAbsolutePath());
            MiniNinjasNative.setSettingsDirectory(files.getAbsolutePath());

            String root = sGameRoot;
            if (root == null) {
                // Started without the launcher (`adb shell am start`): fall back
                // to the folder the launcher imports into.
                root = GameData.gameRoot(this).getAbsolutePath();
            }
            MiniNinjasNative.setGameRoot(root);

            // No shader library is passed: the Vulkan backend translates the
            // game's Xenos microcode to SPIR-V at run time, so the Switch
            // port's prebuilt .dslib is neither needed nor readable here
            // (docs/DECISIONS.md, ADR-014).
            Log.i(TAG, "game root: " + root);
        }

        super.onCreate(savedInstanceState);

        // The screen must not dim while the game runs: a dimmed screen lets
        // the CPU drop to its idle frequencies, and the next frame takes
        // seconds instead of milliseconds.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        // Ask for the display's fastest mode. A phone with a 90 or 120 Hz
        // panel can then show more than 60 frames a second, which is what
        // the "60+" in the frame rate setting is about.
        preferFastestDisplayMode();

        // SDLActivity builds its RelativeLayout (mLayout) before returning from
        // its own onCreate, so the overlay can be added on top here and receive
        // touches before SDL's surface does.
        installTouchControls();
    }

    /**
     * The hardware back button opens the in-game menu instead of closing the
     * game on the first press. A second press, with the menu open, leaves.
     */
    @Override
    public void onBackPressed() {
        if (mTouchControls != null && mTouchControls.toggleMenu()) {
            return;
        }
        super.onBackPressed();
    }

    /**
     * Asks the window for the display mode with the highest refresh rate.
     *
     * <p>Android picks the mode by itself, and on many phones that is not the
     * fastest one: the system prefers a mode that matches what the app asks
     * for, and an app that says nothing gets the "safe" one. Naming the
     * fastest mode is the supported way to ask for more than 60 frames a
     * second on a panel that can do it.
     */
    private void preferFastestDisplayMode() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.M) {
            return;
        }
        try {
            final Display display = getWindowManager().getDefaultDisplay();
            final Display.Mode[] modes = display.getSupportedModes();
            if (modes == null || modes.length == 0) {
                return;
            }
            Display.Mode best = null;
            for (Display.Mode mode : modes) {
                if (best == null || mode.getRefreshRate() > best.getRefreshRate()) {
                    best = mode;
                }
            }
            if (best == null) {
                return;
            }
            final WindowManager.LayoutParams params = getWindow().getAttributes();
            params.preferredDisplayModeId = best.getModeId();
            getWindow().setAttributes(params);
            Log.i(TAG, "display mode: " + best.getModeId() + " @ "
                    + best.getRefreshRate() + " Hz");
            // The port shows the refresh rate in its diagnostics: "the app
            // asked for 120 Hz" and "the panel gave 120 Hz" are different
            // things, and only the second one is worth knowing.
            if (MiniNinjasNative.isLoaded()) {
                MiniNinjasNative.setDisplayRefreshRate((float) best.getRefreshRate());
            }
        } catch (Exception e) {
            // A device that does not want to answer is not a reason to stop
            // the game from starting.
            Log.w(TAG, "could not ask for the fastest display mode", e);
        }
    }

    /**
     * Adds the on-screen gamepad above SDL's surface.
     *
     * <p>It must be a sibling <em>after</em> the surface in the layout, not a
     * child of it: SDL's SDLSurface consumes every touch it is given, so a child
     * would never see one. As a later sibling it gets the event first and only
     * passes on what it did not claim (see {@code onTouchEvent} returning false
     * for touches that miss a control), which keeps camera drags working.
     */
    private void installTouchControls() {
        // getContentView() is mLayout itself, typed as View; SDL always builds
        // it as a RelativeLayout, which is what the layout params below need.
        final View content = SDLActivity.getContentView();
        if (!(content instanceof ViewGroup) || mTouchControls != null) {
            return;
        }
        final ViewGroup layout = (ViewGroup) content;
        if (!MiniNinjasNative.isLoaded()) {
            Log.w(TAG, "native library missing: no touch controls");
            return;
        }

        mTouchControls = new TouchControlsView(this);
        final RelativeLayout.LayoutParams params = new RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
        layout.addView(mTouchControls, params);

        // The player can turn the on-screen pad off in the settings: someone
        // with a real controller does not want it in the way.
        Settings.load(this);
        mTouchControls.setShowFps(Settings.fpsCounter);
        mTouchControls.setFpsLimit(Settings.fpsLimit);
        if (!Settings.touchControls) {
            mTouchControls.setVisibility(View.GONE);
        }

        // Connect after the view exists so the pad is neutral until the first
        // touch, and so a game started without it (smoke build) still reports a
        // controller rather than none.
        MiniNinjasNative.setTouchPadConnected(true);
        MiniNinjasNative.setTouchPadState(0, 0, 0, 0, 0, 0, 0);
    }

    @Override
    protected void onDestroy() {
        if (mTouchControls != null) {
            MiniNinjasNative.setTouchPadConnected(false);
            final View content = SDLActivity.getContentView();
            if (content instanceof ViewGroup) {
                ((ViewGroup) content).removeView(mTouchControls);
            }
            mTouchControls = null;
        }
        super.onDestroy();
    }

    @Override
    protected String[] getLibraries() {
        // c++_shared is pulled in by the linker as a DT_NEEDED of everything
        // below it, so it does not need naming here; SDL3 and rexruntime do.
        return new String[]{"SDL3", "rexruntime", "main"};
    }
}
