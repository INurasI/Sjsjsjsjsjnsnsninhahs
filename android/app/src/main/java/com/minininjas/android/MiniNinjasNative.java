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
            // Same order as GameActivity.getLibraries(), and for the same
            // reasons: SDL3 first, then rexruntime (a DT_NEEDED of libmain),
            // then main. bionic returns the cached handle on a second load, so
            // doing it here as well as in SDLActivity is harmless.
            System.loadLibrary("SDL3");
            System.loadLibrary("rexruntime");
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

    /** True when the native side was compiled with the real game code. */
    static native boolean isFullBuild();

    // --- On-screen gamepad and frame clock --------------------------------
    //
    // One call carries the entire pad, never a diff: if an event is dropped the
    // pad cannot get stuck with a button held. Sticks are in Xbox 360 units
    // (-32768..32767) and the button bits are XInput's, so the conversions from
    // screen pixels happen on this side, next to the layout that defines them.

    static native void setTouchPadState(int buttons, int leftX, int leftY,
                                        int rightX, int rightY,
                                        int leftTrigger, int rightTrigger);

    static native void setTouchPadConnected(boolean connected);

    static native boolean isTouchPadConnected();

    /** Last presented guest frame, in tenths of a millisecond. */
    static native int lastFrameMsX10();

    /** Guest frames presented since launch. */
    static native long frameCount();

    // --- Settings ----------------------------------------------------------
    //
    // The settings screen is Java, the settings file is read by the port, and
    // these calls are the bridge between them. The file itself is written by
    // the Java side; the native side only reads it at startup and applies
    // the live changes that arrive through here.

    /** Directory the settings file lives in: the app's private files dir. */
    static native void setSettingsDirectory(String path);

    /** A description of the GPU this device has, e.g. "Adreno (TM) 740". */
    static native String getGpuInfo();

    /**
     * What the port knows about this device: the GPU, the number of CPU cores
     * it may use, the profile in effect, what the render-mode patch did and
     * the settings that are live. One line per fact.
     */
    static native String getPortStatus();

    /** Changes one setting. False when the key or the value is not accepted. */
    static native boolean setSetting(String key, String value);

    /** The current value of one setting. Empty when the key is unknown. */
    static native String getSetting(String key);

    /** Frames per second the port may present. 0 means unlimited. */
    static native void setFpsLimit(int fps);

    static native int getFpsLimit();

    /** Shows or hides the frame rate counter drawn over the game. */
    static native void setFpsCounterVisible(boolean visible);

    /**
     * The refresh rate of the display mode the game asked for, in hertz.
     * The system may still give a different one, so this is what the app
     * wanted, not what the panel does.
     */
    static native void setDisplayRefreshRate(float hertz);
}
