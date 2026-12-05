package com.minininjas.android;

import android.content.Context;
import android.util.Log;

import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.File;
import java.io.FileWriter;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.PrintWriter;
import java.io.Writer;

/**
 * Log files the player can send without adb.
 *
 * <p>Everything lives in {@code files/logs/}:
 * <ul>
 *   <li>{@code logcat.txt}: this app's logcat, streamed while it runs (no permission
 *       needed: Android only returns the caller's own lines).</li>
 *   <li>{@code java_crash.txt}: stack trace of an uncaught Java exception.</li>
 *   <li>{@code native_crash.txt}: faulting addresses of a native crash (see
 *       minininjas_crash_log.cpp).</li>
 *   <li>{@code <app>_NNN.log}: the SDK's own log, written by the runtime.</li>
 * </ul>
 * Files from the previous run are kept as {@code previous_<name>}. The launcher's
 * "Send logs" button passes them to the system share sheet via {@link LogFileProvider}.
 */
final class AppLog {

    static final String DIR = "logs";
    static final String LOGCAT = "logcat.txt";
    static final String JAVA_CRASH = "java_crash.txt";
    static final String NATIVE_CRASH = "native_crash.txt";

    private static final String TAG = "MiniNinjas";
    private static final long MAX_LOGCAT_CHARS = 8L << 20;

    private static boolean sStarted;

    private AppLog() {}

    static File dir(Context context) {
        return new File(context.getFilesDir(), DIR);
    }

    /**
     * Starts capture for this process. Safe to call from every activity; only the first
     * call does anything. Needs the native library loaded for the native crash record.
     */
    static synchronized void start(Context context) {
        if (sStarted) {
            return;
        }
        sStarted = true;

        File dir = dir(context);
        if (!dir.isDirectory() && !dir.mkdirs()) {
            Log.w(TAG, "cannot create " + dir);
            return;
        }
        for (String name : new String[]{LOGCAT, JAVA_CRASH, NATIVE_CRASH}) {
            File current = new File(dir, name);
            if (current.exists()) {
                File previous = new File(dir, "previous_" + name);
                previous.delete();
                current.renameTo(previous);
            }
        }

        installJavaCrashHandler(dir);
        startLogcat(new File(dir, LOGCAT));
        if (MiniNinjasNative.isLoaded()) {
            try {
                MiniNinjasNative.installCrashLog(dir.getAbsolutePath());
            } catch (UnsatisfiedLinkError e) {
                Log.w(TAG, "native crash log unavailable", e);
            }
        }
        Log.i(TAG, "logs in " + dir.getAbsolutePath());
    }

    private static void installJavaCrashHandler(File dir) {
        final Thread.UncaughtExceptionHandler previous =
                Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, error) -> {
            try (PrintWriter out = new PrintWriter(new FileWriter(new File(dir, JAVA_CRASH)))) {
                out.println("thread: " + thread.getName());
                error.printStackTrace(out);
            } catch (IOException e) {
                Log.w(TAG, "cannot write " + JAVA_CRASH, e);
            }
            if (previous != null) {
                previous.uncaughtException(thread, error);
            }
        });
    }

    private static void startLogcat(File file) {
        Thread thread = new Thread(() -> {
            Process process = null;
            try {
                process = new ProcessBuilder("logcat", "-v", "threadtime")
                        .redirectErrorStream(true)
                        .start();
                try (BufferedReader in = new BufferedReader(
                             new InputStreamReader(process.getInputStream()));
                     Writer out = new BufferedWriter(new FileWriter(file, false))) {
                    String line;
                    long written = 0;
                    while ((line = in.readLine()) != null) {
                        out.write(line);
                        out.write('\n');
                        // Flush per line: a crash must not take the last lines with it.
                        out.flush();
                        written += line.length() + 1;
                        if (written > MAX_LOGCAT_CHARS) {
                            out.write("[logcat size limit reached]\n");
                            out.flush();
                            break;
                        }
                    }
                }
            } catch (IOException e) {
                Log.w(TAG, "logcat capture stopped", e);
            } finally {
                if (process != null) {
                    process.destroy();
                }
            }
        }, "minininjas-logcat");
        thread.setDaemon(true);
        thread.start();
    }
}
