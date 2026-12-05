package com.minininjas.android;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Launcher: import the user's own Xbox 360 disc, then start the game.
 *
 * <p>The port never ships game content. On first launch this screen asks for the
 * folder that holds {@code default.xex}, verifies the executable revision, and
 * copies the tree into app-private storage. Later launches just start the game.
 */
public class LauncherActivity extends Activity {

    private static final String TAG = "MiniNinjas";
    private static final int REQUEST_TREE = 0x4E4A;  // "MNJ"
    private static final String PREFS = "minininjas";
    private static final String KEY_BUILD_MODE_LOGGED = "build_mode_logged";

    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Handler main = new Handler(Looper.getMainLooper());

    private TextView status;
    private ProgressBar progress;
    private Button selectButton;
    private Button playButton;
    private Button settingsButton;
    private TextView hint;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        MiniNinjasNative.load();
        // Must happen before anything in the SDK touches the filesystem.
        if (MiniNinjasNative.isLoaded()) {
            MiniNinjasNative.setAppFolder(getFilesDir().getAbsolutePath());
            // The port reads its settings from the app's private directory.
            MiniNinjasNative.setSettingsDirectory(getFilesDir().getAbsolutePath());
        }
        Settings.load(this);

        buildUi();
        refreshState();
    }

    private void buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER_HORIZONTAL);
        int pad = dp(24);
        root.setPadding(pad, dp(48), pad, pad);
        root.setBackgroundColor(0xFF000000);

        TextView title = new TextView(this);
        title.setText(R.string.app_name);
        title.setTextColor(0xFFFFFFFF);
        title.setTextSize(34);
        title.setGravity(Gravity.CENTER);
        root.addView(title);

        TextView subtitle = new TextView(this);
        subtitle.setText(R.string.launcher_subtitle);
        subtitle.setTextColor(0xFFB0B0B0);
        subtitle.setTextSize(14);
        subtitle.setGravity(Gravity.CENTER);
        subtitle.setPadding(0, dp(8), 0, dp(28));
        root.addView(subtitle);

        status = new TextView(this);
        status.setTextColor(0xFFE0E0E0);
        status.setTextSize(15);
        status.setGravity(Gravity.CENTER);
        status.setPadding(0, 0, 0, dp(20));
        root.addView(status);

        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(100);
        progress.setVisibility(View.GONE);
        root.addView(progress, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(8)));

        selectButton = button(R.string.select_game_data, v -> pickGameFolder());
        root.addView(selectButton, buttonParams());

        playButton = button(R.string.play, v -> startGame());
        root.addView(playButton, buttonParams());

        settingsButton = button(R.string.settings, v -> openSettings());
        root.addView(settingsButton, buttonParams());

        hint = new TextView(this);
        hint.setText(R.string.controller_hint);
        hint.setTextColor(0xFF808080);
        hint.setTextSize(13);
        hint.setGravity(Gravity.CENTER);
        hint.setPadding(0, dp(28), 0, 0);
        root.addView(hint);

        ScrollView scroll = new ScrollView(this);
        scroll.addView(root);
        setContentView(scroll);
    }

    private Button button(int textRes, View.OnClickListener listener) {
        Button b = new Button(this);
        b.setText(textRes);
        b.setOnClickListener(listener);
        return b;
    }

    private LinearLayout.LayoutParams buttonParams() {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(10);
        return lp;
    }

    /**
     * Renders the launcher for one of three states.
     *
     * <p>Both buttons used to be disabled whenever the build was a smoke build,
     * which is correct but reads as a broken screen: two grey buttons and a
     * sentence, with nothing saying what to do. A disabled control is a dead
     * end. In a smoke build the buttons are now hidden and replaced by an
     * explanation, so the screen states what this APK is instead of inviting a
     * tap that cannot work.
     */
    private void refreshState() {
        boolean full = false;
        if (MiniNinjasNative.isLoaded()) {
            try {
                full = MiniNinjasNative.isFullBuild();
            } catch (UnsatisfiedLinkError e) {
                Log.w(TAG, "isFullBuild missing in the native library", e);
            }
        }

        boolean imported = GameData.isImported(this);

        if (!full) {
            // Smoke build: there is no game code to start and nothing an
            // imported tree could feed. Say so plainly and offer no controls.
            status.setText(R.string.smoke_build);
            playButton.setVisibility(View.GONE);
            selectButton.setVisibility(View.GONE);
            hint.setText(R.string.select_disabled_in_smoke);
            return;
        }

        playButton.setVisibility(View.VISIBLE);
        selectButton.setVisibility(View.VISIBLE);
        hint.setText(R.string.controller_hint);
        if (imported) {
            String root = GameData.gameRoot(this).getAbsolutePath();
            if (GameData.discImage(this).isFile()) {
                status.setText(getString(R.string.disc_image_ready, root));
            } else {
                status.setText(getString(R.string.game_data_ready, root));
            }
        } else {
            status.setText(R.string.game_data_missing);
        }
        playButton.setEnabled(imported);
        selectButton.setEnabled(true);
    }

    private void pickGameFolder() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        try {
            startActivityForResult(intent, REQUEST_TREE);
        } catch (Exception e) {
            // Some OEM file pickers do not implement OPEN_DOCUMENT_TREE; fall
            // back to the system picker's own UI so the user can still browse.
            Log.w(TAG, "OPEN_DOCUMENT_TREE unavailable, using OPEN_DOCUMENT", e);
            Intent fallback = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            fallback.addCategory(Intent.CATEGORY_OPENABLE);
            fallback.setType("*/*");
            startActivityForResult(fallback, REQUEST_TREE);
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQUEST_TREE || resultCode != RESULT_OK || data == null) {
            return;
        }
        Uri tree = data.getData();
        if (tree == null) {
            return;
        }
        try {
            getContentResolver().takePersistableUriPermission(tree,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            Log.w(TAG, "persistable permission refused", e);
        }
        verifyAndImport(tree);
    }

    private void verifyAndImport(Uri tree) {
        progress.setVisibility(View.VISIBLE);
        progress.setProgress(0);
        status.setText(getString(R.string.importing, 0));

        worker.execute(() -> {
            GameData.CheckResult check = GameData.validate(this, tree);
            main.post(() -> {
                if (check.check == GameData.Check.DISC_IMAGE) {
                    // A disc image: it is copied into the app's own files
                    // directory and mounted in place, so nothing has to be
                    // unpacked on the phone.
                    status.setText(getString(R.string.importing, 0));
                    worker.execute(() -> doImportImage(check.xexUri));
                    return;
                }
                if (check.check != GameData.Check.OK) {
                    progress.setVisibility(View.GONE);
                    status.setText(messageFor(check));
                    refreshState();
                    return;
                }
                status.setText(getString(R.string.importing, 0));
                worker.execute(() -> doImport(tree));
            });
        });
    }

    private void doImportImage(Uri image) {
        try {
            GameData.importDiscImage(this, image, percent -> main.post(() -> {
                progress.setProgress(percent);
                status.setText(getString(R.string.importing, percent));
            }));
            main.post(() -> {
                progress.setVisibility(View.GONE);
                status.setText(R.string.import_done);
                refreshState();
            });
        } catch (Exception e) {
            Log.e(TAG, "disc image import failed", e);
            main.post(() -> {
                progress.setVisibility(View.GONE);
                status.setText(getString(R.string.import_failed, e.getMessage()));
                refreshState();
            });
        }
    }

    private void doImport(Uri tree) {
        try {
            GameData.importTree(this, tree, percent -> main.post(() -> {
                progress.setProgress(percent);
                status.setText(getString(R.string.importing, percent));
            }));
            main.post(() -> {
                progress.setVisibility(View.GONE);
                status.setText(R.string.import_done);
                refreshState();
            });
        } catch (Exception e) {
            Log.e(TAG, "import failed", e);
            main.post(() -> {
                progress.setVisibility(View.GONE);
                status.setText(getString(R.string.import_failed, e.getMessage()));
                refreshState();
            });
        }
    }

    private String messageFor(GameData.CheckResult check) {
        switch (check.check) {
            case DISC_IMAGE:
                return getString(R.string.disc_image_found);
            case NO_EXECUTABLE:
                return getString(R.string.xex_not_found);
            case WRONG_SIZE:
            case WRONG_HASH:
                return getString(R.string.xex_wrong_revision);
            default:
                return getString(R.string.import_failed,
                        check.detail != null ? check.detail : "?");
        }
    }

    private void startGame() {
        // The port reads its settings from this file when the game starts,
        // so what the settings screen wrote has to be on disk before the
        // game starts, not after.
        Settings.load(this);
        if (!Settings.save(this)) {
            Log.w(TAG, "could not write the settings file; the game starts with its defaults");
        }
        GameActivity.configure(GameData.gameRoot(this).getAbsolutePath());
        startActivity(new Intent(this, GameActivity.class));
    }

    private void openSettings() {
        startActivity(new Intent(this, SettingsActivity.class));
    }

    private void logBuildModeOnce() {
        SharedPreferences prefs = getSharedPreferences(PREFS, MODE_PRIVATE);
        if (prefs.getBoolean(KEY_BUILD_MODE_LOGGED, false)) {
            return;
        }
        SharedPreferences.Editor editor = prefs.edit();
        editor.putBoolean(KEY_BUILD_MODE_LOGGED, true);
        editor.apply();
        Log.i(TAG, "build mode: " + (MiniNinjasNative.isLoaded()
                && MiniNinjasNative.isFullBuild() ? "full" : "smoke"));
    }

    @Override
    protected void onResume() {
        super.onResume();
        logBuildModeOnce();
        refreshState();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        worker.shutdownNow();
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }
}
