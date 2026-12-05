package com.minininjas.android;

import android.app.Activity;
import android.content.ClipData;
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

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;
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
    private static final int REQUEST_ISO = 0x4E4B;
    private static final String PREFS = "minininjas";
    private static final String KEY_BUILD_MODE_LOGGED = "build_mode_logged";

    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Handler main = new Handler(Looper.getMainLooper());

    private TextView status;
    private ProgressBar progress;
    private Button selectButton;
    private Button selectIsoButton;
    private Button shareLogsButton;
    private Button playButton;
    private TextView hint;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        MiniNinjasNative.load();
        AppLog.start(this);
        // Must happen before anything in the SDK touches the filesystem.
        if (MiniNinjasNative.isLoaded()) {
            MiniNinjasNative.setAppFolder(getFilesDir().getAbsolutePath());
        }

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

        selectIsoButton = button(R.string.select_game_iso, v -> pickGameIso());
        root.addView(selectIsoButton, buttonParams());

        shareLogsButton = button(R.string.share_logs, v -> shareLogs());
        root.addView(shareLogsButton, buttonParams());

        TextView logLocation = new TextView(this);
        logLocation.setText(getString(R.string.log_location, AppLog.dir(this).getAbsolutePath()));
        logLocation.setTextColor(0xFF808080);
        logLocation.setTextSize(12);
        logLocation.setGravity(Gravity.CENTER);
        logLocation.setPadding(0, dp(12), 0, 0);
        root.addView(logLocation);

        playButton = button(R.string.play, v -> startGame());
        root.addView(playButton, buttonParams());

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
        boolean iso = GameData.isIsoSelected(this);

        if (!full) {
            // Smoke build: there is no game code to start and nothing an
            // imported tree could feed. Say so plainly and offer no controls.
            status.setText(R.string.smoke_build);
            playButton.setVisibility(View.GONE);
            selectButton.setVisibility(View.GONE);
            selectIsoButton.setVisibility(View.GONE);
            hint.setText(R.string.select_disabled_in_smoke);
            return;
        }

        playButton.setVisibility(View.VISIBLE);
        selectButton.setVisibility(View.VISIBLE);
        selectIsoButton.setVisibility(View.VISIBLE);
        hint.setText(R.string.controller_hint);
        if (iso) {
            // The image is read where it is; only its header was checked.
            status.setText(R.string.game_iso_ready);
        } else if (imported) {
            status.setText(getString(R.string.game_data_ready,
                    GameData.gameRoot(this).getAbsolutePath()));
        } else {
            status.setText(R.string.game_data_missing);
        }
        playButton.setEnabled(imported || iso);
        selectButton.setEnabled(true);
    }

    private void pickGameFolder() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        try {
            startActivityForResult(intent, REQUEST_TREE);
        } catch (Exception e) {
            // The folder picker is the only way to choose a folder. Do not fall back to a
            // file picker here: a file returned as a tree is not a folder and cannot be read.
            Log.w(TAG, "OPEN_DOCUMENT_TREE unavailable", e);
            status.setText(R.string.tree_picker_unavailable);
        }
    }

    /** Picks a disc image (ISO). It is not copied: the runtime reads it from this document. */
    private void pickGameIso() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        try {
            startActivityForResult(intent, REQUEST_ISO);
        } catch (Exception e) {
            Log.w(TAG, "OPEN_DOCUMENT unavailable", e);
            status.setText(R.string.file_picker_unavailable);
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if ((requestCode != REQUEST_TREE && requestCode != REQUEST_ISO)
                || resultCode != RESULT_OK || data == null) {
            return;
        }
        Uri uri = data.getData();
        if (uri == null) {
            return;
        }
        try {
            getContentResolver().takePersistableUriPermission(uri,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            Log.w(TAG, "persistable permission refused", e);
        }
        if (requestCode == REQUEST_ISO) {
            verifyIso(uri);
        } else {
            verifyAndImport(uri);
        }
    }

    private void verifyIso(Uri uri) {
        progress.setVisibility(View.GONE);
        status.setText(R.string.checking_iso);
        worker.execute(() -> {
            GameData.CheckResult check = GameData.validateIso(this, uri);
            main.post(() -> {
                if (check.check == GameData.Check.OK) {
                    GameData.selectIso(this, uri);
                    status.setText(R.string.game_iso_ready);
                    refreshState();
                } else {
                    status.setText(messageFor(check));
                    refreshState();
                }
            });
        });
    }

    private void verifyAndImport(Uri tree) {
        progress.setVisibility(View.VISIBLE);
        progress.setProgress(0);
        status.setText(getString(R.string.importing, 0));

        worker.execute(() -> {
            GameData.CheckResult check = GameData.validate(this, tree);
            main.post(() -> {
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

    private void doImport(Uri tree) {
        try {
            GameData.importTree(this, tree, percent -> main.post(() -> {
                progress.setProgress(percent);
                status.setText(getString(R.string.importing, percent));
            }));
            // A copied folder replaces an earlier disc image selection.
            GameData.clearIso(this);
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
            case NO_EXECUTABLE:
                return getString(R.string.xex_not_found);
            case NOT_A_DISC_IMAGE:
                return getString(R.string.iso_not_a_disc);
            case WRONG_SIZE:
            case WRONG_HASH:
                return getString(R.string.xex_wrong_revision);
            default:
                return getString(R.string.import_failed,
                        check.detail != null ? check.detail : "?");
        }
    }

    /** Sends every log file in files/logs through the system share sheet. */
    private void shareLogs() {
        ArrayList<Uri> uris = new ArrayList<>();
        File[] files = AppLog.dir(this).listFiles();
        if (files != null) {
            Arrays.sort(files);
            for (File f : files) {
                if (f.isFile() && (f.getName().endsWith(".txt") || f.getName().endsWith(".log"))) {
                    uris.add(LogFileProvider.uriFor(this, f.getName()));
                }
            }
        }
        if (uris.isEmpty()) {
            status.setText(R.string.no_logs);
            return;
        }
        Intent intent = new Intent(Intent.ACTION_SEND_MULTIPLE);
        intent.setType("text/plain");
        intent.putParcelableArrayListExtra(Intent.EXTRA_STREAM, uris);
        ClipData clip = ClipData.newRawUri("logs", uris.get(0));
        for (int i = 1; i < uris.size(); i++) {
            clip.addItem(new ClipData.Item(uris.get(i)));
        }
        intent.setClipData(clip);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        startActivity(Intent.createChooser(intent, getString(R.string.share_logs)));
    }

    private void startGame() {
        String root;
        if (GameData.isIsoSelected(this)) {
            root = GameData.openIsoForNative(this);
            if (root == null) {
                status.setText(R.string.iso_unavailable);
                refreshState();
                return;
            }
        } else {
            root = GameData.gameRoot(this).getAbsolutePath();
        }
        GameActivity.configure(root);
        startActivity(new Intent(this, GameActivity.class));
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
