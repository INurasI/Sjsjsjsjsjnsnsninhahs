package com.minininjas.android;

import android.content.Context;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/**
 * The port's settings, and the file they live in.
 *
 * <p>The settings screen owns the values, the launcher writes them, and the
 * native side reads the same file when the game starts. The format is a plain
 * {@code key = value} list so that the native side can read it without a
 * parser library; the two sides must agree on it byte for byte, which is why
 * the writer lives here and the native reader only ever parses.
 *
 * <p>Values that change how the game is set up (the resolution, the GPU
 * profile, vertical blank waiting) are read once, at startup. The frame limit
 * and the counter can also be changed while the game runs, through the JNI
 * bridge.
 */
final class Settings {

    static final String FILE_NAME = "settings.ini";

    /** Draw the frame rate over the game. */
    static boolean fpsCounter = true;

    /** Frames per second the port may present: 0 = unlimited, 30 or 60. */
    static int fpsLimit = 0;

    /** Internal render resolution, in percent of the game's own 1280x720. */
    static int renderScale = 100;

    /** Wait for the display's vertical blank between frames. */
    static boolean vsync = true;

    /** Show the on-screen gamepad. */
    static boolean touchControls = true;

    /**
     * Tell the Android system how long a frame takes, so the big cores stay
     * at a clock that fits the work. Needs Android 13; harmless before that.
     */
    static boolean performanceHint = true;

    /** Vendor profile: auto, adreno, mali, helio or generic. */
    static String gpuProfile = "auto";

    /** Graphics API. Only Vulkan exists for the game renderer; see the note
     *  in the settings screen. */
    static String api = "vulkan";

    private Settings() {
    }

    static File file(Context context) {
        return new File(context.getFilesDir(), FILE_NAME);
    }

    /** Reads the file. A missing or unreadable file leaves the defaults. */
    static synchronized void load(Context context) {
        final File file = file(context);
        if (!file.isFile()) {
            return;
        }
        try (FileInputStream in = new FileInputStream(file)) {
            final ByteArrayOutputStream buffer = new ByteArrayOutputStream();
            final byte[] chunk = new byte[4096];
            int read;
            while ((read = in.read(chunk)) > 0) {
                buffer.write(chunk, 0, read);
            }
            parse(new String(buffer.toByteArray(), StandardCharsets.UTF_8));
        } catch (IOException e) {
            // A settings file that cannot be read is not worth failing over:
            // the defaults are a working configuration.
        }
    }

    /** Writes the file. Returns false when it could not be written. */
    static synchronized boolean save(Context context) {
        final File file = file(context);
        final File temporary = new File(context.getFilesDir(), FILE_NAME + ".tmp");
        try (FileOutputStream out = new FileOutputStream(temporary)) {
            out.write(serialize().getBytes(StandardCharsets.UTF_8));
            out.flush();
        } catch (IOException e) {
            return false;
        }
        // Replace in one step: a half-written file would be read as a broken
        // configuration.
        if (file.exists() && !file.delete()) {
            temporary.delete();
            return false;
        }
        if (!temporary.renameTo(file)) {
            temporary.delete();
            return false;
        }
        return true;
    }

    static String serialize() {
        final StringBuilder text = new StringBuilder();
        text.append("# Mini Ninjas settings. Written by the launcher, read by the port.\n");
        text.append("fps_counter = ").append(fpsCounter ? "true" : "false").append('\n');
        text.append("fps_limit = ").append(fpsLimit).append('\n');
        text.append("render_scale = ").append(renderScale).append('\n');
        text.append("vsync = ").append(vsync ? "true" : "false").append('\n');
        text.append("touch_controls = ").append(touchControls ? "true" : "false").append('\n');
        text.append("performance_hint = ").append(performanceHint ? "true" : "false").append('\n');
        text.append("gpu_profile = ").append(gpuProfile).append('\n');
        text.append("api = ").append(api).append('\n');
        return text.toString();
    }

    static void parse(String text) {
        for (String rawLine : text.split("\\r?\\n")) {
            final String line = rawLine.trim();
            if (line.isEmpty() || line.startsWith("#") || line.startsWith(";")) {
                continue;
            }
            final int equals = line.indexOf('=');
            if (equals < 0) {
                continue;
            }
            final String key = line.substring(0, equals).trim().toLowerCase(Locale.US);
            final String value = line.substring(equals + 1).trim();
            switch (key) {
                case "fps_counter":
                    fpsCounter = parseBoolean(value, fpsCounter);
                    break;
                case "fps_limit":
                    fpsLimit = clampFpsLimit(parseInt(value, fpsLimit));
                    break;
                case "render_scale":
                    renderScale = clampRenderScale(parseInt(value, renderScale));
                    break;
                case "vsync":
                    vsync = parseBoolean(value, vsync);
                    break;
                case "touch_controls":
                    touchControls = parseBoolean(value, touchControls);
                    break;
                case "performance_hint":
                    performanceHint = parseBoolean(value, performanceHint);
                    break;
                case "gpu_profile":
                    if (isKnownProfile(value)) {
                        gpuProfile = value.toLowerCase(Locale.US);
                    }
                    break;
                case "api":
                    if (isKnownApi(value)) {
                        api = value.toLowerCase(Locale.US);
                    }
                    break;
                default:
                    // An unknown key belongs to a newer build: ignore it.
                    break;
            }
        }
    }

    static int clampFpsLimit(int fps) {
        if (fps <= 0) {
            return 0;
        }
        if (fps <= 30) {
            return 30;
        }
        return 60;
    }

    static int clampRenderScale(int percent) {
        if (percent >= 95) {
            return 100;
        }
        if (percent >= 80) {
            return 85;
        }
        if (percent >= 70) {
            return 75;
        }
        return 100;
    }

    private static boolean isKnownProfile(String value) {
        switch (value.toLowerCase(Locale.US)) {
            case "auto":
            case "adreno":
            case "mali":
            case "helio":
            case "generic":
                return true;
            default:
                return false;
        }
    }

    private static boolean isKnownApi(String value) {
        final String lowered = value.toLowerCase(Locale.US);
        return "vulkan".equals(lowered) || "opengl".equals(lowered);
    }

    private static boolean parseBoolean(String value, boolean fallback) {
        final String lowered = value.toLowerCase(Locale.US);
        if ("1".equals(lowered) || "true".equals(lowered) || "on".equals(lowered)
                || "yes".equals(lowered)) {
            return true;
        }
        if ("0".equals(lowered) || "false".equals(lowered) || "off".equals(lowered)
                || "no".equals(lowered)) {
            return false;
        }
        return fallback;
    }

    private static int parseInt(String value, int fallback) {
        try {
            return Integer.parseInt(value.trim());
        } catch (NumberFormatException e) {
            return fallback;
        }
    }
}
