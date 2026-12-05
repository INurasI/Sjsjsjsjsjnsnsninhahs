package com.minininjas.android;

import android.content.ContentResolver;
import android.content.Context;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.List;

/**
 * Locating, validating and importing the user's own Xbox 360 disc.
 *
 * <p>The port ships no game content. The user picks the extracted disc (or a
 * folder inside it) through the Storage Access Framework; we copy it once into
 * app-private storage so the ReXGlue runtime sees a normal POSIX tree, and we
 * verify the executable revision before copying anything.
 */
final class GameData {

    /** Supported Mini Ninjas executable (Title ID 534307E4). */
    static final String XEX_NAME = "default.xex";
    static final long XEX_SIZE = 7_712_768L;
    static final String XEX_SHA256 =
            "2747afb17badc9832ca6fbc8d06ddb309b23205410902180b525a5373c8bdce6";

    /** Where the runtime expects the game: <files>/game/default.xex, scenes/, movies/ ... */
    static final String GAME_DIR = "game";

    private GameData() {}

    // ── Disc image (ISO / XISO), read in place ─────────────────────────────
    //
    // A disc image is never copied: the runtime maps the file itself. The app keeps the
    // picked document open through a ParcelFileDescriptor and hands the native side
    // /proc/self/fd/N, which POSIX open()/mmap() accept for the lifetime of the process.

    static final String PREFS = "minininjas";
    static final String KEY_ISO_URI = "iso_uri";

    /** Magic at sector 32 of the game partition (same as DiscImageDevice::Verify). */
    private static final String XGD_MAGIC = "MICROSOFT*XBOX*MEDIA";
    private static final long[] GAME_OFFSETS = {
            0x00000000L, 0x0000FB20L, 0x00020600L, 0x02080000L, 0x0FD90000L, 0x18300000L,
    };
    private static final long SECTOR = 2048L;

    /** Keeps the descriptor the native runtime reads through open for the whole process. */
    private static ParcelFileDescriptor sIsoDescriptor;

    static String isoUri(Context context) {
        return prefs(context).getString(KEY_ISO_URI, null);
    }

    static void selectIso(Context context, Uri uri) {
        prefs(context).edit().putString(KEY_ISO_URI, uri.toString()).apply();
    }

    static void clearIso(Context context) {
        prefs(context).edit().remove(KEY_ISO_URI).apply();
    }

    static boolean isIsoSelected(Context context) {
        return isoUri(context) != null;
    }

    private static SharedPreferences prefs(Context context) {
        return context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    /**
     * Checks that the picked document is an Xbox 360 disc image. Only the disc header is
     * read; the image itself stays where the user picked it.
     */
    static CheckResult validateIso(Context context, Uri uri) {
        try (ParcelFileDescriptor pfd = context.getContentResolver().openFileDescriptor(uri, "r")) {
            if (pfd == null) {
                return new CheckResult(Check.IO_ERROR, uri, "openFileDescriptor returned null");
            }
            // Not closed: closing the stream would close the descriptor.
            FileChannel channel = new FileInputStream(pfd.getFileDescriptor()).getChannel();
            long size = channel.size();
            byte[] magic = new byte[XGD_MAGIC.length()];
            for (long offset : GAME_OFFSETS) {
                long at = offset + 32 * SECTOR;
                if (at + magic.length > size) {
                    continue;
                }
                ByteBuffer buffer = ByteBuffer.wrap(magic);
                if (readFully(channel, buffer, at) && XGD_MAGIC.equals(new String(magic, "US-ASCII"))) {
                    return new CheckResult(Check.OK, uri, "disc image");
                }
            }
            return new CheckResult(Check.NOT_A_DISC_IMAGE, uri, null);
        } catch (Exception e) {
            return new CheckResult(Check.IO_ERROR, uri, e.toString());
        }
    }

    private static boolean readFully(FileChannel channel, ByteBuffer buffer, long position)
            throws IOException {
        while (buffer.hasRemaining()) {
            int n = channel.read(buffer, position + buffer.position());
            if (n <= 0) {
                return false;
            }
        }
        return true;
    }

    /**
     * Opens the selected disc image and returns the path the native runtime should mount.
     * Returns null when no image is selected or it cannot be opened.
     */
    static String openIsoForNative(Context context) {
        String uriString = isoUri(context);
        if (uriString == null) {
            return null;
        }
        try {
            ParcelFileDescriptor pfd = context.getContentResolver()
                    .openFileDescriptor(Uri.parse(uriString), "r");
            if (pfd == null) {
                return null;
            }
            if (sIsoDescriptor != null) {
                sIsoDescriptor.close();
            }
            sIsoDescriptor = pfd;
            return "/proc/self/fd/" + pfd.getFd();
        } catch (Exception e) {
            return null;
        }
    }

    static File gameRoot(Context context) {
        return new File(context.getFilesDir(), GAME_DIR);
    }

    static boolean isImported(Context context) {
        File xex = new File(gameRoot(context), XEX_NAME);
        return xex.isFile() && xex.length() == XEX_SIZE;
    }

    /**
     * Result of a validation pass. {@link #OK} means the picked tree holds the
     * expected executable and can be copied.
     */
    enum Check {
        OK,
        NO_EXECUTABLE,
        WRONG_SIZE,
        WRONG_HASH,
        NOT_A_DISC_IMAGE,
        IO_ERROR
    }

    static final class CheckResult {
        final Check check;
        final Uri xexUri;
        final String detail;

        CheckResult(Check check, Uri xexUri, String detail) {
            this.check = check;
            this.xexUri = xexUri;
            this.detail = detail;
        }
    }

    /**
     * Finds default.xex under the picked document and hashes it. Hashing 7.7 MB
     * takes milliseconds, so we always do it: a wrong executable produces a
     * runtime that dies deep inside the recompiled code with no useful message.
     */
    static CheckResult validate(Context context, Uri treeUri) {
        Uri xex = findChild(context, treeUri, XEX_NAME);
        if (xex == null) {
            return new CheckResult(Check.NO_EXECUTABLE, null, null);
        }
        ContentResolver resolver = context.getContentResolver();
        long size = -1;
        try (InputStream in = resolver.openInputStream(xex)) {
            if (in == null) {
                return new CheckResult(Check.IO_ERROR, xex, "openInputStream returned null");
            }
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            byte[] buffer = new byte[64 * 1024];
            long total = 0;
            int read;
            while ((read = in.read(buffer)) > 0) {
                digest.update(buffer, 0, read);
                total += read;
            }
            size = total;
            if (total != XEX_SIZE) {
                return new CheckResult(Check.WRONG_SIZE, xex, total + " bytes");
            }
            String hash = toHex(digest.digest());
            if (!XEX_SHA256.equalsIgnoreCase(hash)) {
                return new CheckResult(Check.WRONG_HASH, xex, hash);
            }
            return new CheckResult(Check.OK, xex, hash);
        } catch (Exception e) {
            return new CheckResult(Check.IO_ERROR, xex, e.toString());
        }
    }

    /**
     * Copies the whole picked tree into app-private storage.
     *
     * @param onProgress receives 0..100 (best effort: the executable and the
     *                   scenes tree dominate the size).
     */
    static void importTree(Context context, Uri treeUri, Progress onProgress) throws IOException {
        File root = gameRoot(context);
        deleteRecursively(root);
        if (!root.mkdirs() && !root.isDirectory()) {
            throw new IOException("cannot create " + root);
        }
        totalBytes = Math.max(1, measure(context, treeUri));
        copiedBytes = 0;
        copyNode(context, treeUri, root, onProgress);
    }

    private static long totalBytes = 1;
    private static long copiedBytes;

    /**
     * Rough size of the tree, in bytes, for the progress bar. SAF exposes no
     * cheap way to get it, so this walks the provider once. The executable and
     * the scene archives dominate, so a byte-accurate total is not needed:
     * the result only feeds a percentage.
     */
    private static long measure(Context context, Uri node) {
        if (!isDirectory(context, node)) {
            return sizeOf(context, node);
        }
        long total = 0;
        for (Child child : listChildren(context, node)) {
            total += measure(context, child.uri);
        }
        return total;
    }

    private static long sizeOf(Context context, Uri uri) {
        try (Cursor cursor = context.getContentResolver().query(uri,
                new String[]{DocumentsContract.Document.COLUMN_SIZE},
                null, null, null)) {
            return cursor != null && cursor.moveToFirst() ? cursor.getLong(0) : 0;
        }
    }

    interface Progress {
        void onProgress(int percent);
    }

    private static void copyNode(Context context, Uri node, File target, Progress progress)
            throws IOException {
        if (isDirectory(context, node)) {
            if (!target.exists() && !target.mkdirs()) {
                throw new IOException("cannot create " + target);
            }
            for (Child child : listChildren(context, node)) {
                copyNode(context, child.uri, new File(target, child.name), progress);
            }
        } else {
            copyFile(context, node, target);
            if (progress != null) {
                copiedBytes += Math.max(1, sizeOf(context, node));
                progress.onProgress((int) Math.min(100, copiedBytes * 100 / totalBytes));
            }
        }
    }

    private static void copyFile(Context context, Uri source, File target) throws IOException {
        File parent = target.getParentFile();
        if (parent != null && !parent.exists() && !parent.mkdirs()) {
            throw new IOException("cannot create " + parent);
        }
        try (InputStream in = context.getContentResolver().openInputStream(source);
             java.io.OutputStream out = new java.io.FileOutputStream(target)) {
            if (in == null) {
                throw new IOException("no stream for " + source);
            }
            byte[] buffer = new byte[128 * 1024];
            int read;
            while ((read = in.read(buffer)) > 0) {
                out.write(buffer, 0, read);
            }
        }
    }

    // ── SAF helpers ─────────────────────────────────────────────────────────

    private static final class Child {
        final String name;
        final Uri uri;

        Child(String name, Uri uri) {
            this.name = name;
            this.uri = uri;
        }
    }

    private static List<Child> listChildren(Context context, Uri treeUri) {
        List<Child> children = new ArrayList<>();
        String documentId = DocumentsContract.getTreeDocumentId(treeUri);
        Uri childrenUri =
                DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, documentId);
        try (Cursor cursor = context.getContentResolver().query(childrenUri,
                new String[]{
                        DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                        DocumentsContract.Document.COLUMN_DISPLAY_NAME},
                null, null, null)) {
            if (cursor == null) {
                return children;
            }
            while (cursor.moveToNext()) {
                String id = cursor.getString(0);
                String name = cursor.getString(1);
                if (name == null || name.startsWith(".")) {
                    continue;
                }
                children.add(new Child(name,
                        DocumentsContract.buildDocumentUriUsingTree(treeUri, id)));
            }
        }
        return children;
    }

    private static Uri findChild(Context context, Uri treeUri, String name) {
        if (XEX_NAME.equalsIgnoreCase(displayName(context, treeUri))) {
            return treeUri;
        }
        if (!isDirectory(context, treeUri)) {
            // The user picked a file inside the tree: look beside it.
            return null;
        }
        for (Child child : listChildren(context, treeUri)) {
            if (name.equalsIgnoreCase(child.name)) {
                return child.uri;
            }
            if (isDirectory(context, child.uri)) {
                Uri nested = findChild(context, child.uri, name);
                if (nested != null) {
                    return nested;
                }
            }
        }
        return null;
    }

    private static String displayName(Context context, Uri uri) {
        try (Cursor cursor = context.getContentResolver().query(uri,
                new String[]{DocumentsContract.Document.COLUMN_DISPLAY_NAME},
                null, null, null)) {
            return cursor != null && cursor.moveToFirst() ? cursor.getString(0) : null;
        }
    }

    private static boolean isDirectory(Context context, Uri uri) {
        try (Cursor cursor = context.getContentResolver().query(uri,
                new String[]{DocumentsContract.Document.COLUMN_MIME_TYPE},
                null, null, null)) {
            return cursor != null && cursor.moveToFirst()
                    && DocumentsContract.Document.MIME_TYPE_DIR.equals(cursor.getString(0));
        }
    }

    private static String toHex(byte[] bytes) {
        StringBuilder sb = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) {
            sb.append(Character.forDigit((b >> 4) & 0xF, 16));
            sb.append(Character.forDigit(b & 0xF, 16));
        }
        return sb.toString();
    }

    static void deleteRecursively(File file) {
        if (file == null || !file.exists()) {
            return;
        }
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) {
                deleteRecursively(child);
            }
        }
        //noinspection ResultOfMethodCallIgnored
        file.delete();
    }

}
