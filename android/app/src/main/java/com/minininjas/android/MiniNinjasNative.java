package com.minininjas.android;

import android.util.Log;

/**
 * The only place that talks to libmain.so before the SDL activity starts.
 *
 * <p>Everything the native side needs before {@code SDL_main} runs is exported
 * here: the app's private folder (logs, caches, saves), the imported game root,
 * and whether this APK was built with the game or as a smoke build.
 */
final class MiniNinjasNative {

    private static final String TAG = "MiniNinjas";

    private static volatile boolean sLoaded;

    private MiniNinjasNative() {}

    /** Loads libmain.so once. Safe to call from any thread. */
    static synchronized boolean load() {
        if (sLoaded) {
            return true;
        }
        try {
            // SDL3 first: libmain.so links against it. "main" is ours and is
            // also what SDLActivity's default getLibraries() loads, so loading
            // it here first is harmless (bionic returns the cached handle).
            System.loadLibrary("SDL3");
            System.loadLibrary("main");
            sLoaded = true;
            return true;
        } catch (UnsatisfiedLinkError e) {
            Log.e(TAG, "native libraries did not load", e);
            return false;
        }
    }

    static boolean isLoaded() {
        return sLoaded;
    }

    /** Tells the SDK where it may write logs, caches and saves. */
    static native void setAppFolder(String path);

    /** Points the runtime at the imported game tree ({@code <files>/game}). */
    static native void setGameRoot(String path);

    /** Optional: an alternative shader library built from the user's disc. */
    static native void setShaderLibrary(String path);

    /** True when the native side was compiled with the real game code. */
    static native boolean isFullBuild();
}
