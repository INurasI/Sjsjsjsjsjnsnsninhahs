package com.minininjas.android;

import android.os.Bundle;
import android.util.Log;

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
 * <p>The library list is SDL's default on purpose: {@code SDL3} first (it must
 * be loaded before anything that links it) and then {@code main}, which is our
 * {@code libmain.so}. SDL resolves {@code SDL_main} inside it.
 */
public class GameActivity extends SDLActivity {

    private static final String TAG = "MiniNinjas";

    private static String sGameRoot;
    private static String sShaderLibrary;

    /** Called by {@link LauncherActivity} before starting this activity. */
    static void configure(String gameRoot, String shaderLibrary) {
        sGameRoot = gameRoot;
        sShaderLibrary = shaderLibrary;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // Load our library early: the setters below are native calls. Loading
        // it here rather than letting SDL do it later also means the app folder
        // is known before the SDK's first filesystem access.
        MiniNinjasNative.load();

        File files = getFilesDir();
        if (MiniNinjasNative.isLoaded()) {
            MiniNinjasNative.setAppFolder(files.getAbsolutePath());

            String root = sGameRoot;
            if (root == null) {
                // Started without the launcher (`adb shell am start`): fall back
                // to the folder the launcher imports into.
                root = GameData.gameRoot(this).getAbsolutePath();
            }
            MiniNinjasNative.setGameRoot(root);

            String shaders = sShaderLibrary;
            if (shaders == null) {
                File dslib = new File(root, "minininjas_shaders.dslib");
                if (dslib.isFile()) {
                    shaders = dslib.getAbsolutePath();
                }
            }
            if (shaders != null) {
                MiniNinjasNative.setShaderLibrary(shaders);
            }
            Log.i(TAG, "game root: " + root);
        }

        super.onCreate(savedInstanceState);
    }

    @Override
    protected String[] getLibraries() {
        return new String[]{"SDL3", "main"};
    }
}
