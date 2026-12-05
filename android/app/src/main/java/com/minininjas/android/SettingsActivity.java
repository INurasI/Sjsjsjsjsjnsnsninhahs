package com.minininjas.android;

import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * The settings screen.
 *
 * <p>Everything here is a plain Android view: the port has no support
 * library, so the screen is built by hand. The values are written to the
 * settings file, which the native side reads when the game starts.
 *
 * <p>Which changes take effect when:
 *
 * <ul>
 *   <li>The frame limit and the counter also work while the game runs, but
 *       only through the launcher, so they are applied on the next start
 *       like everything else here.
 *   <li>The resolution, the GPU profile and vertical blank waiting are read
 *       once, when the game starts: the render targets and the swapchain
 *       are built at that moment and cannot be rebuilt while the game runs.
 * </ul>
 */
public class SettingsActivity extends Activity {

    private static final String TAG = "MiniNinjas";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        Settings.load(this);

        final LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER_HORIZONTAL);
        final int pad = dp(20);
        root.setPadding(pad, dp(28), pad, dp(28));
        root.setBackgroundColor(0xFF000000);

        final TextView title = new TextView(this);
        title.setText(R.string.settings_title);
        title.setTextColor(0xFFFFFFFF);
        title.setTextSize(26);
        title.setGravity(Gravity.CENTER);
        root.addView(title);

        final TextView gpu = new TextView(this);
        gpu.setTextColor(0xFFB0B0B0);
        gpu.setTextSize(13);
        gpu.setGravity(Gravity.CENTER);
        gpu.setPadding(0, dp(10), 0, dp(18));
        gpu.setText(gpuDescription());
        root.addView(gpu);

        // --- Frame rate -----------------------------------------------------
        addChoice(root, R.string.settings_frame_rate,
                new String[]{
                        getString(R.string.settings_fps_unlimited),
                        getString(R.string.settings_fps_30),
                        getString(R.string.settings_fps_60)},
                new int[]{0, 30, 60},
                Settings.fpsLimit,
                value -> Settings.fpsLimit = Settings.clampFpsLimit(value));

        // --- Render resolution ----------------------------------------------
        addChoice(root, R.string.settings_render_scale,
                new String[]{
                        getString(R.string.settings_scale_100),
                        getString(R.string.settings_scale_85),
                        getString(R.string.settings_scale_75)},
                new int[]{100, 85, 75},
                Settings.renderScale,
                value -> Settings.renderScale = Settings.clampRenderScale(value));

        // --- GPU profile ----------------------------------------------------
        addChoice(root, R.string.settings_gpu_profile,
                new String[]{
                        getString(R.string.settings_profile_auto),
                        getString(R.string.settings_profile_adreno),
                        getString(R.string.settings_profile_mali),
                        getString(R.string.settings_profile_helio),
                        getString(R.string.settings_profile_generic)},
                new String[]{"auto", "adreno", "mali", "helio", "generic"},
                Settings.gpuProfile,
                value -> Settings.gpuProfile = value);

        // --- Switches -------------------------------------------------------
        addSwitch(root, R.string.settings_fps_counter, Settings.fpsCounter,
                value -> Settings.fpsCounter = value);
        addSwitch(root, R.string.settings_vsync, Settings.vsync,
                value -> Settings.vsync = value);
        addSwitch(root, R.string.settings_touch_controls, Settings.touchControls,
                value -> Settings.touchControls = value);
        addSwitch(root, R.string.settings_performance_hint, Settings.performanceHint,
                value -> Settings.performanceHint = value);

        // --- Graphics API ---------------------------------------------------
        // The Xbox 360 GPU is translated to Vulkan only. The SDK carries an
        // OpenGL ES presenter, but there is no OpenGL ES version of the
        // Xenos renderer behind it, so offering the choice would be a lie.
        addNote(root, getString(R.string.settings_api_note, getString(R.string.settings_api_value)));

        addNote(root, getString(R.string.settings_restart_note));

        // --- Diagnostics ---------------------------------------------------
        // What the port found on this device. It is the first thing to send
        // with a bug report, so it is on the screen rather than in a log
        // file the player would have to dig out.
        final TextView diagnostics = new TextView(this);
        diagnostics.setTextColor(0xFF808080);
        diagnostics.setTextSize(12);
        diagnostics.setPadding(0, dp(18), 0, dp(4));
        diagnostics.setText(portStatus());
        root.addView(diagnostics);

        final Button save = new Button(this);
        save.setText(R.string.settings_save);
        save.setOnClickListener(v -> {
            if (!Settings.save(this)) {
                Log.e(TAG, "could not write the settings file");
                android.widget.Toast.makeText(this, R.string.settings_save_failed,
                        android.widget.Toast.LENGTH_SHORT).show();
                return;
            }
            finish();
        });
        root.addView(save, buttonParams());

        final Button reset = new Button(this);
        reset.setText(R.string.settings_reset);
        reset.setOnClickListener(v -> {
            Settings.fpsCounter = true;
            Settings.fpsLimit = 0;
            Settings.renderScale = 100;
            Settings.vsync = true;
            Settings.touchControls = true;
            Settings.performanceHint = true;
            Settings.gpuProfile = "auto";
            Settings.api = "vulkan";
            Settings.save(this);
            finish();
        });
        root.addView(reset, buttonParams());

        final ScrollView scroll = new ScrollView(this);
        scroll.addView(root);
        setContentView(scroll);
    }

    private String portStatus() {
        if (!MiniNinjasNative.isLoaded()) {
            return getString(R.string.settings_gpu_unknown);
        }
        try {
            return MiniNinjasNative.getPortStatus();
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "getPortStatus missing in the native library", e);
            return getString(R.string.settings_gpu_unknown);
        }
    }

    private String gpuDescription() {
        if (!MiniNinjasNative.isLoaded()) {
            return getString(R.string.settings_gpu_unknown);
        }
        try {
            return MiniNinjasNative.getGpuInfo();
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "getGpuInfo missing in the native library", e);
            return getString(R.string.settings_gpu_unknown);
        }
    }

    // --- Widgets -----------------------------------------------------------

    private void addChoice(LinearLayout root, int titleRes, String[] labels, int[] intValues,
                           int current, IntChoice onPick) {
        final String[] values = new String[intValues.length];
        for (int i = 0; i < intValues.length; i++) {
            values[i] = String.valueOf(intValues[i]);
        }
        addChoice(root, titleRes, labels, values, String.valueOf(current),
                value -> {
                    for (int i = 0; i < values.length; i++) {
                        if (values[i].equals(value)) {
                            onPick.picked(intValues[i]);
                            return;
                        }
                    }
                });
    }

    private void addChoice(LinearLayout root, int titleRes, String[] labels, String[] values,
                           String current, StringChoice onPick) {
        final TextView title = new TextView(this);
        title.setText(titleRes);
        title.setTextColor(0xFFFFFFFF);
        title.setTextSize(17);
        title.setPadding(0, dp(18), 0, dp(4));
        root.addView(title);

        final RadioGroup group = new RadioGroup(this);
        group.setOrientation(LinearLayout.VERTICAL);
        final int[] ids = new int[labels.length];
        for (int i = 0; i < labels.length; i++) {
            final RadioButton button = new RadioButton(this);
            button.setText(labels[i]);
            button.setTextColor(0xFFE0E0E0);
            button.setTextSize(15);
            // Every radio button needs its own id: the platform tracks the
            // checked state by id, and two buttons with the same id in
            // different groups uncheck each other.
            ids[i] = View.generateViewId();
            button.setId(ids[i]);
            button.setChecked(values[i].equals(current));
            group.addView(button);
        }
        group.setOnCheckedChangeListener((g, checkedId) -> {
            for (int i = 0; i < ids.length; i++) {
                if (ids[i] == checkedId) {
                    onPick.picked(values[i]);
                    return;
                }
            }
        });
        root.addView(group);
    }

    private void addSwitch(LinearLayout root, int titleRes, boolean current, BoolChoice onPick) {
        final CheckBox box = new CheckBox(this);
        box.setText(titleRes);
        box.setTextColor(0xFFE0E0E0);
        box.setTextSize(16);
        box.setChecked(current);
        box.setPadding(0, dp(8), 0, dp(8));
        box.setOnCheckedChangeListener((b, checked) -> onPick.picked(checked));
        root.addView(box);
    }

    private void addNote(LinearLayout root, String text) {
        final TextView note = new TextView(this);
        note.setText(text);
        note.setTextColor(0xFF909090);
        note.setTextSize(13);
        note.setPadding(0, dp(14), 0, dp(4));
        root.addView(note);
    }

    private LinearLayout.LayoutParams buttonParams() {
        final LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        params.topMargin = dp(12);
        return params;
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private interface IntChoice {
        void picked(int value);
    }

    private interface StringChoice {
        void picked(String value);
    }

    private interface BoolChoice {
        void picked(boolean value);
    }
}
