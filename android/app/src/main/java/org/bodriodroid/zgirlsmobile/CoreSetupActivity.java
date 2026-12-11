package org.bodriodroid.zgirlsmobile;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ContentResolver;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.ColorStateList;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.os.StatFs;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.text.format.Formatter;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.Closeable;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.io.OutputStreamWriter;
import java.nio.channels.FileChannel;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * First screen of ZGirlsMobile: where the player's own copy of the game comes from.  The player picks a folder once with Android's own
 * folder picker; the screen looks at what is in it, says how much space that will take (and how much is free), and only then does anything:
 *
 *  (A) The folder already holds the game unpacked (core, ui, stages, characters ...):  nothing is unpacked.  Either
 *      - copy it into the app's private storage (the Core is sealed by the loader into one encrypted file, files/fx/core.vault, with a key
 *        that only exists on this install; the rest goes to files/data, resumable), or
 *      - use it where it is (Android's "all files access": no copy, 0 bytes more, and the loader can write mods/downloads next to it).
 *  (B) The folder holds only the game's packages (*.gfs):  they are unpacked DIRECTLY from where they are into the app's own folder on the
 *      phone (Android/data/<package>/files/unpacked_gfs/<package name>/, where the loader looks for the game by itself).  The package is
 *      never copied first; what is written is the unpacked size, which the package's own index gives exactly before anything starts.
 *      Resumable (what is already there with the same size is kept) and cancellable.
 *  (C) Neither: the screen says so.
 *
 * For the reference: the whole game is about 7 GB packed and about 8 GB unpacked.
 *
 * Nothing outside the app's own folders is ever changed, and the player's original files are never touched.  Shown on a fresh install, when
 * the last import failed, or from the "Change game folder" shortcut (long-press the app icon); "Continue without copying" starts the game
 * with whatever the app's own folder holds.
 */
public class CoreSetupActivity extends Activity {
    static final String ACTION_REIMPORT = "org.bodriodroid.zgirlsmobile.REIMPORT";
    static final String DEVELOPER = "Destroyer And Nitro";

    private static final int REQ_PICK = 4201;
    private static final int REQ_ALLFILES = 4202;      // the system "all files access" page came back
    private static final int REQ_PICK_INPLACE = 4203;  // the folder picker of the all-files shortcut
    private static final int REQ_PERM = 4204;          // Android 7-10: the storage permission dialog
    private static final String PREFS = "zg_setup";
    private static final String KEY_SKIPPED = "skipped2";   // v2: builds before the data copy asked only for the Core
    private static final String UNPACK_DIR = "unpacked_gfs";   // the same folder the in-game "Unpack .gfs" writes to
    private static final String EXTRACT_DONE = ".extract_done";

    // a real Core is ~11 MB / ~900 files; anything near these limits is the wrong folder
    private static final long MAX_CORE_FILE_BYTES = 64L << 20;
    private static final long MAX_CORE_BYTES = 192L << 20;
    private static final int MAX_CORE_FILES = 20000;
    // the rest of the game's data (the whole game is ~8 GB unpacked)
    private static final long MAX_DATA_BYTES = 24L << 30;
    private static final int MAX_DATA_FILES = 200000;
    private static final int MAX_DEPTH = 12;
    // looking for packages: how far and how much of a folder tree is searched
    private static final int GFS_MAX_DEPTH = 8;
    private static final int GFS_MAX_FOLDERS = 6000;
    private static final int GFS_MAX_FILES = 200;
    // space kept free on the phone after a copy / an unpack
    private static final long RESERVE_BYTES = 256L << 20;
    // what the player is told about the whole game
    private static final String REF_ES = "El juego completo ocupa unos 7 GB empaquetado (.gfs) y unos 8 GB desempaquetado.";
    private static final String REF_EN = "The whole game takes about 7 GB packed (.gfs) and about 8 GB unpacked.";

    // things a loader never reads (installers, executables, archives): skipped when copying the data
    private static final String[] SKIP_EXT = { ".exe", ".dll", ".bat", ".msi", ".iso", ".zip", ".7z", ".rar", ".apk" };
    // folders that tell "this is the game's data" (besides a Core)
    private static final String[] DATA_DIRS = { "ui", "stages", "textures", "characters", "sprites", "sounds", "music", "mods", "levels" };

    // the game's look: dark purple, crimson, monospace
    private static final int C_BG = 0xFF14101C;
    private static final int C_CARD = 0xFF1D1527;
    private static final int C_CARD_LINE = 0xFF3A2A4A;
    private static final int C_ROW = 0xFF241A33;
    private static final int C_ROW_LINE = 0xFF4A3560;
    private static final int C_ACCENT = 0xFFC0396B;
    private static final int C_ACCENT_DARK = 0xFF7E2548;
    private static final int C_TEXT = 0xFFEEE6F5;
    private static final int C_DIM = 0xFFA99BB8;
    private static final int C_TITLE = 0xFFE8C5FF;
    private static final int C_WARN = 0xFFFFE082;
    private static final int C_BAD = 0xFFFF8A8A;
    private static final int C_GOOD = 0xFF9BE0A8;

    // ---- views
    private LinearLayout memBox, mainActions, summary, progressBox;
    private TextView status, memFree, memUsed, barText;
    private ProgressBar bar;
    private Button pick, inPlace, skip, remove, cancel;

    // ---- state
    private boolean wantInPlace;   // "use without copying" was pressed: carry on once the permission is in
    private Uri pendingTree;       // the folder to use in place once the permission is in (null: ask for one)
    private Analysis current;
    private volatile boolean busy;
    private volatile boolean cancelled;
    private long lastUiMs;
    private int memGen;
    private long lastUsed;

    // ---------------------------------------------------------------- life cycle

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        boolean reimport = ACTION_REIMPORT.equals(getIntent() == null ? null : getIntent().getAction());
        if (!reimport && !needsSetup()) {
            startGame();
            return;
        }
        buildUi();
        showIdleStatus();
        refreshMemory();
    }

    @Override
    protected void onDestroy() {
        cancelled = true;   // a copy / unpack in progress stops (what is done stays; the next run resumes)
        super.onDestroy();
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (busy) {
            cancelled = true;
            setStatus(t("Cancelando…", "Cancelling…"));
            return;
        }
        if (summary != null && summary.getVisibility() == View.VISIBLE) {
            backToIdle();
            return;
        }
        super.onBackPressed();
    }

    /** A fresh install (nothing copied yet, not skipped before), or the last import failed and there is still no vault. */
    private boolean needsSetup() {
        if (externalHasData()) return false;   // the app's own folder already holds the game: nothing to ask
        if (extractDoneFile().isFile()) return false;   // the packages were unpacked here
        if (hasAllFiles() && inPlaceRoot() != null) return false;   // the game is read where it is
        if (vaultFile().isFile() && dataDoneFile().isFile()) return false;
        if (!vaultFile().isFile() && lastStatus().startsWith("error ")) return true;
        return !prefs().getBoolean(KEY_SKIPPED, false);
    }

    /** Game data the player put in Android/data/<package>/files by hand (it needs no permission): the old way still works. */
    private boolean externalHasData() {
        File ext = getExternalFilesDir(null);
        if (ext == null) return false;
        for (String n : new String[] { "core", "ui", "characters" })
            if (new File(ext, n).isDirectory()) return true;
        return false;
    }

    private SharedPreferences prefs() {
        return getSharedPreferences(PREFS, MODE_PRIVATE);
    }

    private File storeDir() {
        return new File(getFilesDir(), "fx");
    }

    private File vaultFile() {
        return new File(storeDir(), "core.vault");
    }

    private File importDir() {
        return new File(getFilesDir(), "core_import");
    }

    private File dataDir() {
        return new File(getFilesDir(), "data");
    }

    private File dataDoneFile() {
        return new File(dataDir(), ".import_done");
    }

    /** Where unpacked packages go: the app's folder under Android/data (no permission needed), or its private data folder as a fallback. */
    private File unpackRoot() {
        File ext = getExternalFilesDir(null);
        return ext != null ? new File(ext, UNPACK_DIR) : new File(dataDir(), UNPACK_DIR);
    }

    private File extractDoneFile() {
        return new File(unpackRoot(), EXTRACT_DONE);
    }

    /** Where the free space is measured for an unpack (the same volume as unpackRoot). */
    private File unpackVolume() {
        File ext = getExternalFilesDir(null);
        return ext != null ? ext : getFilesDir();
    }

    /** The one-line result the loader left after the last sealing ("ok ..." / "error ..."), or "". */
    private String lastStatus() {
        File f = new File(storeDir(), "core_import_status.txt");
        if (!f.isFile()) return "";
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(f), "UTF-8"))) {
            String line = r.readLine();
            return line == null ? "" : line;
        } catch (IOException e) {
            return "";
        }
    }

    private void startGame() {
        startActivity(new Intent(this, ZGirlsActivity.class));
        finish();
    }

    // ---------------------------------------------------------------- all files access (the game is read where it is)

    /** Android 11+: "all files access" for this app.  Android 7-10: the storage permission (read and write). */
    private boolean hasAllFiles() {
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();
        return checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED
                && checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    /** Opens Android's own page (Android 11+) or dialog (older) for the permission; the answer comes back to the two callbacks below. */
    private void requestAllFiles() {
        if (Build.VERSION.SDK_INT >= 30) {
            try {
                startActivityForResult(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName())),
                        REQ_ALLFILES);
            } catch (Exception e) {
                try {   // a phone without the per-app page: the general list, the player finds this app in it
                    startActivityForResult(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION), REQ_ALLFILES);
                } catch (Exception e2) {
                    wantInPlace = false;
                    setStatus(t("Este teléfono no tiene la pantalla de acceso a todos los archivos.", "This phone has no all-files-access screen."));
                }
            }
        } else {
            requestPermissions(new String[] { Manifest.permission.READ_EXTERNAL_STORAGE, Manifest.permission.WRITE_EXTERNAL_STORAGE }, REQ_PERM);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == REQ_PERM) afterPermission();
    }

    /** The permission question has been answered (either way): carry on with the folder, or say what is missing. */
    private void afterPermission() {
        if (!wantInPlace) {
            showIdleStatus();
            return;
        }
        wantInPlace = false;
        if (!hasAllFiles()) {
            pendingTree = null;
            setStatus(t("No se concedió el acceso a todos los archivos. Sin él no puedo leer tu carpeta donde está; puedes copiarla a la app (sin permisos).",
                    "All files access was not granted. Without it I cannot read your folder where it is; you can copy it into the app (no permission)."));
            return;
        }
        if (pendingTree != null) {
            Uri tree = pendingTree;
            pendingTree = null;
            useFolderInPlace(tree);
        } else {
            openInPlacePicker();
        }
    }

    private void openInPlacePicker() {
        try {
            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), REQ_PICK_INPLACE);
        } catch (Exception e) {
            setStatus(t("Este teléfono no tiene selector de carpetas.", "This phone has no folder picker."));
        }
    }

    /** files/dataroot.txt is where the loader looks for the data folder (one line, a real path). */
    private File dataRootFile() {
        return new File(getFilesDir(), "dataroot.txt");
    }

    /** The folder dataroot.txt names, when it is a game folder that can be read right now (so only with the permission); else null. */
    private File inPlaceRoot() {
        File f = dataRootFile();
        if (!f.isFile()) return null;
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(f), "UTF-8"))) {
            String line = r.readLine();
            if (line == null || line.trim().isEmpty()) return null;
            File d = new File(line.trim());
            String own = getFilesDir().getPath();
            File ext = getExternalFilesDir(null);
            if (d.getPath().startsWith(own) || (ext != null && d.getPath().startsWith(ext.getPath()))) return null;   // the app's own folders are the copy mode
            return looksLikeGame(d) ? d : null;
        } catch (IOException e) {
            return null;
        }
    }

    private void writeDataRoot(File root) throws IOException {
        File tmp = new File(getFilesDir(), "dataroot.txt.tmp");
        try (OutputStreamWriter w = new OutputStreamWriter(new FileOutputStream(tmp), "UTF-8")) {
            w.write(root.getAbsolutePath() + "\n");
        }
        File out = dataRootFile();
        out.delete();
        if (!tmp.renameTo(out)) {
            tmp.delete();
            throw new IOException("cannot store the folder");
        }
    }

    /** The real path of a folder the player picked with the system picker (internal storage, SD card, "raw:" ids); null for any other provider. */
    @SuppressWarnings("deprecation")
    private static String treeToPath(Uri tree) {
        String id;
        try {
            id = DocumentsContract.getTreeDocumentId(tree);
        } catch (Exception e) {
            return null;
        }
        if (id == null) return null;
        if (id.startsWith("raw:")) return id.substring(4);
        int c = id.indexOf(':');
        if (c <= 0) return null;
        String vol = id.substring(0, c), rel = id.substring(c + 1);
        File base = vol.equalsIgnoreCase("primary") ? Environment.getExternalStorageDirectory() : new File("/storage/" + vol);
        if (!base.isDirectory()) return null;
        try {
            String bp = base.getCanonicalPath();
            String cp = (rel.isEmpty() ? base : new File(base, rel)).getCanonicalPath();
            // a document id can never lead out of its volume
            return cp.equals(bp) || cp.startsWith(bp + "/") ? cp : null;
        } catch (IOException e) {
            return null;
        }
    }

    /** A folder that holds the game's data (a Core, or one of the usual data folders). */
    private static boolean looksLikeGame(File d) {
        File[] kids = d.listFiles();
        if (kids == null) return false;
        for (File k : kids) {
            String n = lower(k.getName());
            if (k.isDirectory()) {
                if (n.equals("core") || n.equals("shaders")) return true;
                for (String x : DATA_DIRS)
                    if (n.equals(x)) return true;
            } else if (n.equals("stages.ini") || n.equals("music.ini") || n.equals("toc.ini")) {
                return true;
            }
        }
        return false;
    }

    /** `dir` itself, or the first game folder one or two levels below it (the way extractions nest the game); null when there is none. */
    private static File findGameRootFile(File dir) {
        if (looksLikeGame(dir)) return dir;
        File[] a = dir.listFiles();
        if (a == null) return null;
        for (File c : a)
            if (c.isDirectory() && looksLikeGame(c)) return c;
        for (File c : a) {
            if (!c.isDirectory()) continue;
            File[] b = c.listFiles();
            if (b == null) continue;
            for (File c2 : b)
                if (c2.isDirectory() && looksLikeGame(c2)) return c2;
        }
        return null;
    }

    /** The player chose to use a folder in place: store its path and start the game on it (nothing is copied or unpacked). */
    private void useFolderInPlace(Uri tree) {
        String path = treeToPath(tree);
        if (path == null) {
            fail(t("No pude saber la ruta de esa carpeta (¿viene de otra app de archivos?). Elige una carpeta del almacenamiento del teléfono o de la tarjeta SD, o cópiala a la app.",
                    "I could not tell the path of that folder (does it come from another files app?). Pick a folder from the phone's storage or SD card, or copy it into the app."));
            return;
        }
        File dir = new File(path);
        if (dir.listFiles() == null) {
            fail(t("No puedo leer esa carpeta: Android no me dio el acceso a todos los archivos.", "I cannot read that folder: Android did not give me all files access."));
            return;
        }
        File root = findGameRootFile(dir);
        if (root == null) {
            fail(t("Esa carpeta no parece el juego (no encuentro core, ui, stages, characters...). Elige la carpeta que los contiene.",
                    "That folder does not look like the game (no core, ui, stages, characters ...). Pick the folder that holds them."));
            return;
        }
        try {
            writeDataRoot(root);
        } catch (IOException e) {
            fail(t("No se pudo guardar la carpeta elegida.", "Could not store the chosen folder."));
            return;
        }
        new File(storeDir(), "core_import_status.txt").delete();   // an old failure must not bring this screen back
        prefs().edit().remove(KEY_SKIPPED).apply();
        startGame();
    }

    // ---------------------------------------------------------------- UI (built in code: no layout resources to keep in step)

    private boolean spanish() {
        return "es".equals(Locale.getDefault().getLanguage());
    }

    private String t(String es, String en) {
        return spanish() ? es : en;
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }

    private String fmt(long bytes) {
        return Formatter.formatFileSize(this, Math.max(0, bytes));
    }

    private TextView text(String s, int sp, int color, boolean bold, boolean mono) {
        TextView tv = new TextView(this);
        tv.setText(s);
        tv.setTextSize(sp);
        tv.setTextColor(color);
        tv.setTypeface(mono ? Typeface.MONOSPACE : Typeface.DEFAULT, bold ? Typeface.BOLD : Typeface.NORMAL);
        tv.setPadding(0, dp(3), 0, dp(3));
        return tv;
    }

    private GradientDrawable box(int fill, int line, int radiusDp) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(dp(radiusDp));
        if (line != 0) g.setStroke(dp(1), line);
        return g;
    }

    private LinearLayout card(int line) {
        LinearLayout c = new LinearLayout(this);
        c.setOrientation(LinearLayout.VERTICAL);
        c.setBackground(box(C_CARD, line, 4));
        c.setPadding(dp(14), dp(12), dp(14), dp(12));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(12);
        c.setLayoutParams(lp);
        return c;
    }

    /** A flat menu row in the game's style. */
    private Button row(String s, boolean primary) {
        Button b = new Button(this);
        b.setText(s);
        b.setAllCaps(false);
        b.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        b.setTextSize(14);
        b.setTextColor(primary ? Color.WHITE : C_TEXT);
        b.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
        b.setPadding(dp(16), dp(12), dp(16), dp(12));
        b.setMinimumHeight(dp(48));
        StateListDrawable sl = new StateListDrawable();
        sl.addState(new int[] { android.R.attr.state_pressed }, box(C_ACCENT_DARK, C_ACCENT, 3));
        sl.addState(new int[] {}, box(primary ? C_ACCENT : C_ROW, primary ? C_ACCENT : C_ROW_LINE, 3));
        b.setBackground(sl);
        b.setStateListAnimator(null);   // flat: no raised shadow
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(8);
        b.setLayoutParams(lp);
        return b;
    }

    private static void enable(Button b, boolean on) {
        if (b == null) return;
        b.setEnabled(on);
        b.setAlpha(on ? 1f : 0.4f);
    }

    /** One "label ........ value" line inside a card; returns the value view. */
    private TextView kv(LinearLayout into, String k, String v, int valueColor) {
        LinearLayout r = new LinearLayout(this);
        r.setOrientation(LinearLayout.HORIZONTAL);
        TextView a = text(k, 13, C_DIM, false, true);
        a.setLayoutParams(new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        TextView b = text(v, 13, valueColor, true, true);
        b.setGravity(Gravity.END);
        b.setPadding(dp(10), dp(3), 0, dp(3));
        r.addView(a);
        r.addView(b);
        into.addView(r);
        return b;
    }

    private TextView note(LinearLayout into, String s, int color) {
        TextView n = text(s, 12, color, false, false);
        into.addView(n);
        return n;
    }

    private void buildUi() {
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(dp(20), dp(28), dp(20), dp(24));

        col.addView(text("ZGirlsMobile", 26, Color.WHITE, true, true));
        View bar3 = new View(this);
        bar3.setBackgroundColor(C_ACCENT);
        LinearLayout.LayoutParams blp = new LinearLayout.LayoutParams(dp(56), dp(3));
        blp.topMargin = dp(2);
        blp.bottomMargin = dp(8);
        col.addView(bar3, blp);
        col.addView(text(t("Tu copia del juego", "Your copy of the game"), 17, C_TITLE, true, true));
        col.addView(text(t(
                "Elige la carpeta de tu juego: la que tiene core, ui, stages, characters… o tus paquetes .gfs. Primero miro qué hay y te digo cuánto "
                        + "va a ocupar; no hago nada hasta que lo confirmes.\n"
                        + "• Ya desempaquetado: no se desempaqueta nada. Lo copias a la app o lo usas donde está.\n"
                        + "• Solo .gfs: se extraen directo (sin copiar el paquete) a la carpeta de la app en Android/data.\n"
                        + "Tus archivos originales no se tocan ni se borran, y no sale nada de aquí.",
                "Pick your game folder: the one that holds core, ui, stages, characters… or your .gfs packages. I look at what is in it first and tell you "
                        + "how much space it will take; I do nothing until you confirm.\n"
                        + "• Already unpacked: nothing is unpacked. Copy it into the app or use it where it is.\n"
                        + "• Only .gfs: they are unpacked directly (the package is not copied) into the app's folder under Android/data.\n"
                        + "Your original files are never changed or deleted, and nothing leaves the device."), 14, C_DIM, false, false));

        // ---- memory
        memBox = card(C_CARD_LINE);
        memBox.addView(text(t("MEMORIA", "MEMORY"), 12, C_ACCENT, true, true));
        memFree = kv(memBox, t("Libre en el teléfono", "Free on the phone"), "…", C_TEXT);
        memUsed = kv(memBox, t("Ocupa ahora la app", "The app uses now"), "…", C_TEXT);
        note(memBox, t(REF_ES, REF_EN), C_DIM);
        col.addView(memBox);

        // ---- the main choices
        mainActions = new LinearLayout(this);
        mainActions.setOrientation(LinearLayout.VERTICAL);

        pick = row(t("Elegir carpeta del juego", "Choose game folder"), true);
        pick.setOnClickListener(v -> {
            if (busy) return;
            try {
                startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), REQ_PICK);
            } catch (Exception e) {
                setStatus(t("Este teléfono no tiene selector de carpetas.", "This phone has no folder picker."));
            }
        });
        mainActions.addView(pick);

        inPlace = row(t("Usar mi carpeta sin copiar (acceso a todos los archivos)", "Use my folder without copying (all files access)"), false);
        inPlace.setOnClickListener(v -> {
            if (busy) return;
            wantInPlace = true;
            pendingTree = null;
            if (hasAllFiles()) afterPermission();
            else requestAllFiles();
        });
        mainActions.addView(inPlace);

        skip = row(t("Continuar sin copiar", "Continue without copying"), false);
        skip.setOnClickListener(v -> {
            if (busy) return;
            new File(storeDir(), "core_import_status.txt").delete();   // an old failure must not bring this screen back
            prefs().edit().putBoolean(KEY_SKIPPED, true).apply();
            startGame();
        });
        mainActions.addView(skip);

        remove = row(t("Borrar lo copiado o extraído", "Delete what was copied or unpacked"), false);
        remove.setOnClickListener(v -> {
            if (busy) return;
            confirmDelete();
        });
        mainActions.addView(remove);
        col.addView(mainActions);

        // ---- what was found + the confirmation (filled by showSummary)
        summary = card(C_ACCENT_DARK);
        summary.setVisibility(View.GONE);
        col.addView(summary);

        // ---- progress
        progressBox = card(C_CARD_LINE);
        progressBox.setVisibility(View.GONE);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        bar.setIndeterminate(true);
        bar.setProgressTintList(ColorStateList.valueOf(C_ACCENT));
        bar.setProgressBackgroundTintList(ColorStateList.valueOf(C_ROW_LINE));
        bar.setIndeterminateTintList(ColorStateList.valueOf(C_ACCENT));
        progressBox.addView(bar, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(14)));
        barText = text("", 13, C_TEXT, false, true);
        progressBox.addView(barText);
        cancel = row(t("Cancelar", "Cancel"), false);
        cancel.setOnClickListener(v -> {
            cancelled = true;
            setStatus(t("Cancelando…", "Cancelling…"));
        });
        progressBox.addView(cancel);
        col.addView(progressBox);

        status = text("", 14, C_WARN, false, false);
        status.setPadding(0, dp(12), 0, dp(4));
        col.addView(status);

        TextView dev = text(t("Desarrollador: ", "Developer: ") + DEVELOPER, 12, Color.GRAY, false, true);
        dev.setPadding(0, dp(12), 0, 0);
        col.addView(dev);

        ScrollView sv = new ScrollView(this);
        sv.setBackgroundColor(C_BG);
        sv.setFillViewport(true);
        sv.addView(col);
        setContentView(sv);
    }

    private void setStatus(final String s) {
        runOnUiThread(() -> {
            if (status != null) status.setText(s);
        });
    }

    /** Ends an operation with a message the player can act on: back to the choices, the message under them. */
    private void fail(final String msg) {
        runOnUiThread(() -> {
            backToIdle();
            if (status != null) status.setText(msg);
        });
    }

    /** Working (looking, copying, unpacking): the choices go away, the progress block and Cancel show. */
    private void setBusy(final boolean b, final boolean determinate) {
        busy = b;
        runOnUiThread(() -> {
            if (progressBox == null) return;
            progressBox.setVisibility(b ? View.VISIBLE : View.GONE);
            if (b) {
                mainActions.setVisibility(View.GONE);
                summary.setVisibility(View.GONE);
                memBox.setVisibility(View.GONE);
                bar.setIndeterminate(!determinate);
                bar.setProgress(0);
                barText.setText("");
                getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);   // a long unpack must not be put to sleep
            } else {
                getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            }
        });
    }

    private void backToIdle() {
        current = null;
        pendingTree = null;
        wantInPlace = false;
        busy = false;
        progressBox.setVisibility(View.GONE);
        summary.setVisibility(View.GONE);
        memBox.setVisibility(View.VISIBLE);
        mainActions.setVisibility(View.VISIBLE);
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        showIdleStatus();
        refreshMemory();
    }

    private boolean hasCopy() {
        return vaultFile().isFile() || dataDoneFile().isFile() || extractDoneFile().isFile();
    }

    private void showIdleStatus() {
        boolean has = hasCopy();
        String last = lastStatus();
        File inPlaceDir = hasAllFiles() ? inPlaceRoot() : null;
        if (remove != null) remove.setVisibility(has ? View.VISIBLE : View.GONE);
        if (inPlaceDir != null) setStatus(t("Leyendo el juego en: ", "Reading the game from: ") + inPlaceDir.getPath());
        else if (extractDoneFile().isFile()) setStatus(t("El juego ya está extraído en este teléfono. Puedes actualizarlo eligiendo la carpeta otra vez.",
                "The game is already unpacked on this phone. You can update it by picking the folder again."));
        else if (has) setStatus(t("Ya hay una copia en este teléfono. Puedes actualizarla eligiendo la carpeta otra vez.",
                "A copy is already stored on this phone. You can update it by picking the folder again."));
        else if (last.startsWith("error ")) setStatus(t("La última importación falló: ", "The last import failed: ") + last.substring(6));
        else setStatus("");
    }

    /** Free space and what the app holds, measured off the UI thread. */
    private void refreshMemory() {
        final int gen = ++memGen;
        new Thread(() -> {
            final long free = freeBytes(unpackVolume());
            final long used = dirSize(dataDir()) + dirSize(storeDir()) + dirSize(importDir()) + dirSize(unpackRoot());
            runOnUiThread(() -> {
                if (gen != memGen || memFree == null) return;
                lastUsed = used;
                memFree.setText(fmt(free));
                memUsed.setText(fmt(used));
            });
        }).start();
    }

    private static long freeBytes(File dir) {
        try {
            return new StatFs(dir.getPath()).getAvailableBytes();
        } catch (Exception e) {
            return 0;
        }
    }

    private static long dirSize(File f) {
        if (f == null) return 0;
        File[] kids = f.listFiles();
        if (kids == null) return f.isFile() ? f.length() : 0;
        long total = 0;
        for (File k : kids) total += k.isDirectory() ? dirSize(k) : k.length();
        return total;
    }

    // ---------------------------------------------------------------- delete

    private void confirmDelete() {
        String size = lastUsed > 0 ? " (" + fmt(lastUsed) + ")" : "";
        new AlertDialog.Builder(this)
                .setTitle(t("¿Borrar lo copiado o extraído?", "Delete what was copied or unpacked?"))
                .setMessage(t("Se borra lo que la app guardó" + size + ": el Core cifrado, los datos copiados y los .gfs extraídos. Tus archivos originales no se tocan.",
                        "This deletes what the app stored" + size + ": the encrypted Core, the copied data and the unpacked .gfs. Your original files are not touched."))
                .setPositiveButton(t("Borrar", "Delete"), (d, w) -> doDelete())
                .setNegativeButton(t("Cancelar", "Cancel"), null)
                .show();
    }

    private void doDelete() {
        setBusy(true, false);
        setStatus(t("Borrando…", "Deleting…"));
        new Thread(() -> {
            vaultFile().delete();
            new File(storeDir(), "core_import_status.txt").delete();
            deleteTree(importDir());
            deleteTree(dataDir());
            deleteTree(unpackRoot());
            prefs().edit().putBoolean(KEY_SKIPPED, true).apply();
            busy = false;
            runOnUiThread(this::backToIdle);
        }).start();
    }

    // ---------------------------------------------------------------- picking, looking, confirming

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_ALLFILES) {   // the settings page always answers "cancelled": what counts is whether the permission is in now
            afterPermission();
            return;
        }
        if (requestCode == REQ_PICK_INPLACE) {
            if (resultCode == RESULT_OK && data != null && data.getData() != null) useFolderInPlace(data.getData());
            return;
        }
        if (requestCode != REQ_PICK || resultCode != RESULT_OK || data == null || data.getData() == null) return;
        final Uri tree = data.getData();
        try {   // so a long unpack can carry on if the player leaves for a moment
            getContentResolver().takePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (Exception ignored) {
        }
        cancelled = false;
        setBusy(true, false);
        setStatus(t("Mirando la carpeta…", "Looking at the folder…"));
        new Thread(() -> {
            Analysis a;
            try {
                a = analyze(tree);
            } catch (Failure f) {
                fail(f.getMessage());
                return;
            } catch (Exception e) {
                fail(t("No pude leer esa carpeta: ", "I could not read that folder: ") + e.getMessage());
                return;
            }
            final Analysis done = a;
            runOnUiThread(() -> {
                busy = false;
                progressBox.setVisibility(View.GONE);
                getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                showSummary(done);
            });
        }).start();
    }

    /** A problem the player can act on (wrong folder, too big, no space ...): the message is shown as is. */
    private static final class Failure extends Exception {
        private static final long serialVersionUID = 1L;

        Failure(String m) {
            super(m);
        }
    }

    private static final class Child {
        String id, name;
        boolean dir;
        long size;
    }

    /** One file to copy: where it is, where it goes (relative), how big. */
    private static final class Item {
        String id, rel;
        long size;
    }

    /** One package found in the folder, with its index already read (exact sizes). */
    private static final class Pkg {
        String id, name, stem;
        long fileSize;
        GfsExtract.Index index;
        GfsExtract.Plan plan;
    }

    /** What is in the picked folder and what each way of using it would cost. */
    private static final class Analysis {
        Uri tree;
        // (A) the game, already unpacked
        String rootId, coreId, label;
        List<Item> core = new ArrayList<Item>();
        List<Item> data = new ArrayList<Item>();
        long coreBytes, dataBytes;
        long copyNeed;   // what a copy still has to write (same name and size = already there)
        // (B) packages
        List<Pkg> pkgs = new ArrayList<Pkg>();
        int unreadable;
        String unreadableWhy = "";
        long packed, unpacked, toWrite, alreadyThere;

        boolean isData() {
            return rootId != null;
        }
    }

    private List<Child> children(Uri tree, String docId) {
        List<Child> out = new ArrayList<Child>();
        Uri kids = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId);
        Cursor c = null;
        try {
            c = getContentResolver().query(kids, new String[] { DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                    DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE,
                    DocumentsContract.Document.COLUMN_SIZE }, null, null, null);
            while (c != null && c.moveToNext()) {
                Child k = new Child();
                k.id = c.getString(0);
                k.name = c.getString(1);
                k.dir = DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2));
                k.size = c.isNull(3) ? -1 : c.getLong(3);
                if (k.id != null && k.name != null) out.add(k);
            }
        } finally {
            if (c != null) c.close();
        }
        return out;
    }

    private static String lower(String s) {
        return s.toLowerCase(Locale.ROOT);
    }

    private static boolean isCore(List<Child> kids) {
        for (Child k : kids) {
            String n = lower(k.name);
            if (k.dir && n.equals("shaders")) return true;
            if (!k.dir && (n.equals("stages.ini") || n.equals("music.ini") || n.equals("toc.ini"))) return true;
        }
        return false;
    }

    private static boolean isGameData(List<Child> kids) {
        if (isCore(kids)) return true;
        for (Child k : kids) {
            if (!k.dir) continue;
            String n = lower(k.name);
            if (n.equals("core")) return true;
            for (String d : DATA_DIRS)
                if (n.equals(d)) return true;
        }
        return false;
    }

    private static Child childDir(List<Child> kids, String name) {
        for (Child k : kids)
            if (k.dir && lower(k.name).equals(name)) return k;
        return null;
    }

    private static boolean unsafeName(String name) {
        // a name that could climb out of the destination folder is never followed
        return name.isEmpty() || name.equals(".") || name.equals("..") || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0;
    }

    private static boolean skippedExt(String name) {
        String n = lower(name);
        for (String e : SKIP_EXT)
            if (n.endsWith(e)) return true;
        return false;
    }

    /** The last part of a document id ("primary:Download/game/unpacked" -> "unpacked"), for showing. */
    private static String docName(String id) {
        int s = Math.max(id.lastIndexOf('/'), id.lastIndexOf(':'));
        String n = s >= 0 ? id.substring(s + 1) : id;
        return n.isEmpty() ? id : n;
    }

    /** Lists every file below docId (relative paths with '/'), skipping the folder whose document id is `skipId`. */
    private void scan(Uri tree, String docId, String rel, int depth, boolean skipJunk, List<Item> out, String skipId, int maxFiles, long maxBytes,
            long[] total) throws Failure {
        if (cancelled) throw new Failure(t("Cancelado.", "Cancelled."));
        if (depth > MAX_DEPTH) throw new Failure(t("Esa carpeta es demasiado profunda para ser un juego.", "That folder is too deep to be a game."));
        for (Child k : children(tree, docId)) {
            if (unsafeName(k.name) || k.id.equals(skipId)) continue;
            String r = rel.isEmpty() ? k.name : rel + "/" + k.name;
            if (k.dir) {
                scan(tree, k.id, r, depth + 1, skipJunk, out, skipId, maxFiles, maxBytes, total);
                continue;
            }
            if (skipJunk && skippedExt(k.name)) continue;
            Item it = new Item();
            it.id = k.id;
            it.rel = r;
            it.size = k.size;
            out.add(it);
            total[0] += Math.max(0, k.size);
            if (out.size() > maxFiles || total[0] > maxBytes) throw tooBig();
        }
        reportLooking(out.size());
    }

    private void reportLooking(int files) {
        long now = System.currentTimeMillis();
        if (now - lastUiMs < 250) return;
        lastUiMs = now;
        final String s = t("Mirando la carpeta… ", "Looking at the folder… ") + files;
        runOnUiThread(() -> {
            if (barText != null) barText.setText(s);
        });
    }

    /** The shallowest folder (up to two levels down) that looks like the game's data root; its children are returned through kidsOut. */
    private String findGameRoot(Uri tree, String rootId, List<Child>[] kidsOut) {
        List<Child> kids = children(tree, rootId);
        if (isGameData(kids)) {
            kidsOut[0] = kids;
            return rootId;
        }
        for (Child c : kids) {
            if (!c.dir || unsafeName(c.name)) continue;
            List<Child> k2 = children(tree, c.id);
            if (isGameData(k2)) {
                kidsOut[0] = k2;
                return c.id;
            }
        }
        for (Child c : kids) {
            if (!c.dir || unsafeName(c.name)) continue;
            for (Child c2 : children(tree, c.id)) {
                if (!c2.dir || unsafeName(c2.name)) continue;
                List<Child> k3 = children(tree, c2.id);
                if (isGameData(k3)) {
                    kidsOut[0] = k3;
                    return c2.id;
                }
            }
        }
        return null;
    }

    /** Looks for *.gfs below docId (breadth first, bounded); fills a.pkgs with the ones whose index reads. */
    private void findPackages(Analysis a, String treeId) throws Failure {
        List<Child> found = new ArrayList<Child>();
        List<String> level = new ArrayList<String>();
        level.add(treeId);
        int folders = 0;
        for (int depth = 0; depth <= GFS_MAX_DEPTH && !level.isEmpty() && found.size() < GFS_MAX_FILES; ++depth) {
            List<String> next = new ArrayList<String>();
            for (String id : level) {
                if (cancelled) throw new Failure(t("Cancelado.", "Cancelled."));
                if (++folders > GFS_MAX_FOLDERS) throw tooBig();
                for (Child k : children(a.tree, id)) {
                    if (unsafeName(k.name)) continue;
                    if (k.dir) next.add(k.id);
                    else if (lower(k.name).endsWith(".gfs") && found.size() < GFS_MAX_FILES) found.add(k);
                }
                reportLooking(found.size());
            }
            level = next;
        }
        for (Child k : found) {
            Pkg p = new Pkg();
            p.id = k.id;
            p.name = k.name;
            p.stem = k.name.substring(0, k.name.length() - 4);
            Src s = null;
            try {
                s = open(a.tree, k.id);
                p.fileSize = s.ch.size();
                p.index = GfsExtract.readIndex(s.ch);
            } catch (IOException e) {
                ++a.unreadable;
                if (a.unreadableWhy.isEmpty()) a.unreadableWhy = k.name + ": " + e.getMessage();
                continue;
            } finally {
                if (s != null) s.close();
            }
            if (p.stem.isEmpty() || unsafeName(p.stem)) continue;
            p.plan = GfsExtract.plan(p.index, new File(unpackRoot(), p.stem));
            a.pkgs.add(p);
            a.packed += p.fileSize;
            a.unpacked += p.index.unpackedBytes();
            a.toWrite += p.plan.bytesToWrite;
            a.alreadyThere += p.plan.bytesPresent;
        }
    }

    /** Looks at the picked folder: the game unpacked (A), packages (B), or nothing (C, a Failure). */
    @SuppressWarnings("unchecked")
    private Analysis analyze(Uri tree) throws Failure, IOException {
        Analysis a = new Analysis();
        a.tree = tree;
        String treeId = DocumentsContract.getTreeDocumentId(tree);
        List<Child>[] holder = new List[1];
        String rootId = findGameRoot(tree, treeId, holder);
        if (rootId == null) {
            findPackages(a, treeId);
            if (!a.pkgs.isEmpty()) {
                a.label = docName(treeId);
                return a;
            }
            if (a.unreadable > 0)
                throw new Failure(t("Encontré paquetes .gfs pero no se pueden leer (¿la descarga está completa?). ", "I found .gfs packages but they cannot be read (is the download complete?). ")
                        + a.unreadableWhy);
            throw new Failure(t("Esa carpeta no parece el juego: no encuentro core, ui, stages, characters… ni paquetes .gfs. Elige la carpeta que los contiene.",
                    "That folder does not look like the game: no core, ui, stages, characters … and no .gfs packages. Pick the folder that holds them."));
        }
        a.rootId = rootId;
        a.label = docName(rootId);
        List<Child> kids = holder[0];

        // the Core: the folder itself, or the "core" folder in it (once or twice, the way extractions nest it)
        if (isCore(kids)) {
            a.coreId = rootId;
        } else {
            Child c = childDir(kids, "core");
            for (int level = 0; level < 2 && c != null; ++level) {
                List<Child> k = children(tree, c.id);
                if (isCore(k)) {
                    a.coreId = c.id;
                    break;
                }
                c = childDir(k, "core");
            }
        }
        long[] coreTotal = new long[1];
        if (a.coreId != null) scan(tree, a.coreId, "", 0, false, a.core, null, MAX_CORE_FILES, MAX_CORE_BYTES, coreTotal);
        long[] dataTotal = new long[1];
        if (a.coreId == null || !a.coreId.equals(rootId))   // the picked folder is the Core itself: nothing else to copy
            scan(tree, rootId, "", 0, true, a.data, a.coreId, MAX_DATA_FILES, MAX_DATA_BYTES, dataTotal);
        if (a.core.isEmpty() && a.data.isEmpty()) throw new Failure(t("No hay nada que copiar en esa carpeta.", "There is nothing to copy in that folder."));
        a.coreBytes = coreTotal[0];
        a.dataBytes = dataTotal[0];

        // what a copy would still write: the Core always, the rest minus what is already there (same name and size)
        long need = a.coreBytes;
        File dd = dataDir();
        for (Item it : a.data) {
            File f = new File(dd, it.rel);
            if (!(f.isFile() && it.size >= 0 && f.length() == it.size)) need += Math.max(0, it.size);
        }
        a.copyNeed = need;
        return a;
    }

    /** The result of looking: what was found, what each choice costs, and the buttons to go on (nothing has been written yet). */
    private void showSummary(final Analysis a) {
        current = a;
        summary.removeAllViews();
        mainActions.setVisibility(View.GONE);
        memBox.setVisibility(View.GONE);
        summary.setVisibility(View.VISIBLE);
        status.setText("");

        if (a.isData()) showDataSummary(a);
        else showPackageSummary(a);

        Button back = row(t("Atrás", "Back"), false);
        back.setOnClickListener(v -> backToIdle());
        summary.addView(back);
    }

    private void showDataSummary(final Analysis a) {
        summary.addView(text(t("ENCONTRÉ EL JUEGO YA DESEMPAQUETADO", "FOUND THE GAME ALREADY UNPACKED"), 12, C_ACCENT, true, true));
        kv(summary, t("Carpeta", "Folder"), a.label, C_TEXT);
        kv(summary, t("Archivos", "Files"), String.valueOf(a.core.size() + a.data.size()), C_TEXT);
        kv(summary, t("Tamaño", "Size"), fmt(a.coreBytes + a.dataBytes), C_TEXT);
        note(summary, t("No se desempaqueta ningún .gfs: eso ya está hecho.", "No .gfs is unpacked: that is already done."), C_DIM);

        long free = freeBytes(getFilesDir());
        boolean fits = a.copyNeed + RESERVE_BYTES <= free;
        summary.addView(text(t("SI LO COPIAS A LA APP", "IF YOU COPY IT INTO THE APP"), 12, C_ACCENT, true, true));
        kv(summary, t("Se escribirán", "Will be written"), fmt(a.copyNeed), C_TEXT);
        kv(summary, t("Libre ahora", "Free now"), fmt(free), C_TEXT);
        kv(summary, t("Quedarán libres", "Will stay free"), fits ? fmt(free - a.copyNeed) : t("no alcanza", "not enough"), fits ? C_GOOD : C_BAD);
        if (!fits) note(summary, t("No hay espacio para copiarlo. Libera espacio o úsalo donde está.", "There is not enough space to copy it. Free some space or use it where it is."), C_BAD);

        summary.addView(text(t("SI LO USAS DONDE ESTÁ", "IF YOU USE IT WHERE IT IS"), 12, C_ACCENT, true, true));
        kv(summary, t("Se escribirán", "Will be written"), fmt(0), C_GOOD);
        note(summary, t("Pide el acceso a todos los archivos (solo para leer tu carpeta y escribir mods/descargas junto a ella; puedes quitarlo cuando quieras en los ajustes de Android).",
                "Asks for all files access (only to read your folder and write mods/downloads next to it; you can take it back any time in Android's settings)."), C_DIM);

        Button copy = row(t("Copiar a la app (+" + fmt(a.copyNeed) + ")", "Copy into the app (+" + fmt(a.copyNeed) + ")"), true);
        enable(copy, fits);
        copy.setOnClickListener(v -> copyAsync(a));
        summary.addView(copy);

        Button inPlaceBtn = row(t("Usar sin copiar (+0 B)", "Use without copying (+0 B)"), false);
        inPlaceBtn.setOnClickListener(v -> {
            wantInPlace = true;
            pendingTree = a.tree;
            if (hasAllFiles()) afterPermission();
            else requestAllFiles();
        });
        summary.addView(inPlaceBtn);
    }

    private void showPackageSummary(final Analysis a) {
        summary.addView(text(t("ENCONTRÉ LOS PAQUETES .gfs", "FOUND THE .gfs PACKAGES"), 12, C_ACCENT, true, true));
        kv(summary, t("Carpeta", "Folder"), a.label, C_TEXT);
        kv(summary, t("Paquetes", "Packages"), String.valueOf(a.pkgs.size()), C_TEXT);
        int shown = Math.min(5, a.pkgs.size());
        for (int i = 0; i < shown; ++i) note(summary, "  " + a.pkgs.get(i).name + "  ·  " + fmt(a.pkgs.get(i).fileSize), C_DIM);
        if (a.pkgs.size() > shown) note(summary, t("  …y " + (a.pkgs.size() - shown) + " más", "  …and " + (a.pkgs.size() - shown) + " more"), C_DIM);
        if (a.unreadable > 0)
            note(summary, t(a.unreadable + " paquete(s) no se pueden leer y se omiten (" + a.unreadableWhy + ").",
                    a.unreadable + " package(s) cannot be read and are skipped (" + a.unreadableWhy + ")."), C_WARN);

        long free = freeBytes(unpackVolume());
        boolean fits = a.toWrite + RESERVE_BYTES <= free;
        summary.addView(text(t("MEMORIA", "MEMORY"), 12, C_ACCENT, true, true));
        kv(summary, t("Empaquetado (se lee donde está)", "Packed (read where it is)"), fmt(a.packed), C_TEXT);
        kv(summary, t("Desempaquetado", "Unpacked"), fmt(a.unpacked), C_TEXT);
        if (a.alreadyThere > 0) kv(summary, t("Ya extraído de antes", "Already unpacked before"), fmt(a.alreadyThere), C_GOOD);
        kv(summary, t("Se escribirán ahora", "Will be written now"), fmt(a.toWrite), C_TEXT);
        kv(summary, t("Libre ahora", "Free now"), fmt(free), C_TEXT);
        kv(summary, t("Quedarán libres", "Will stay free"), fits ? fmt(free - a.toWrite) : t("no alcanza", "not enough"), fits ? C_GOOD : C_BAD);
        if (!fits) note(summary, t("No hay espacio para extraerlo: faltan " + fmt(a.toWrite + RESERVE_BYTES - free) + ". Libera espacio y vuelve a intentarlo.",
                "There is not enough space to unpack it: " + fmt(a.toWrite + RESERVE_BYTES - free) + " short. Free some space and try again."), C_BAD);
        note(summary, t("El paquete no se copia: se extrae directo a ", "The package is not copied: it is unpacked straight into ") + unpackRoot().getPath(), C_DIM);
        note(summary, t(REF_ES, REF_EN), C_DIM);

        String label = a.toWrite == 0
                ? t("Terminar (ya está todo extraído)", "Finish (everything is already unpacked)")
                : t("Extraer ahora (+" + fmt(a.toWrite) + ")", "Unpack now (+" + fmt(a.toWrite) + ")");
        Button go = row(label, true);
        enable(go, fits);
        go.setOnClickListener(v -> extractAsync(a));
        summary.addView(go);
    }

    // ---------------------------------------------------------------- progress

    private void reportProgress(long doneBytes, long totalBytes, String line, boolean force) {
        long now = System.currentTimeMillis();
        if (!force && now - lastUiMs < 250) return;
        lastUiMs = now;
        final int pm = totalBytes <= 0 ? 0 : (int) Math.min(1000, doneBytes * 1000 / totalBytes);
        runOnUiThread(() -> {
            if (bar != null) bar.setProgress(pm);
            if (barText != null) barText.setText(line);
        });
    }

    // ---------------------------------------------------------------- (B) unpack the packages directly

    /** A packaged file opened for random access.  The channel is closed with it (and the descriptor behind it). */
    private static final class Src implements Closeable {
        final FileInputStream in;
        final FileChannel ch;

        Src(FileInputStream in) {
            this.in = in;
            this.ch = in.getChannel();
        }

        @Override
        public void close() {
            try {
                in.close();
            } catch (IOException ignored) {
            }
        }
    }

    private Src open(Uri tree, String docId) throws IOException {
        Uri doc = DocumentsContract.buildDocumentUriUsingTree(tree, docId);
        ParcelFileDescriptor pfd = getContentResolver().openFileDescriptor(doc, "r");
        if (pfd == null) throw new IOException(t("no se pudo abrir", "could not be opened"));
        return new Src(new ParcelFileDescriptor.AutoCloseInputStream(pfd));   // closing the stream closes the descriptor exactly once
    }

    private void extractAsync(final Analysis a) {
        cancelled = false;
        setBusy(true, true);
        setStatus("");
        new Thread(() -> {
            String err = null;
            try {
                extractAll(a);
            } catch (Failure f) {
                err = f.getMessage();
            } catch (Exception e) {
                err = t("No se pudo seguir: ", "Could not go on: ") + e.getMessage();
            }
            if (err != null) {
                fail(err);
                return;
            }
            // finished: the loader finds the data by itself (the folder is under its data root); an old "use in place" folder must not hide it
            dataRootFile().delete();
            new File(storeDir(), "core_import_status.txt").delete();
            prefs().edit().remove(KEY_SKIPPED).apply();
            runOnUiThread(this::startGame);
        }).start();
    }

    private void extractAll(Analysis a) throws Failure, IOException {
        File root = unpackRoot();
        if (!root.isDirectory() && !root.mkdirs()) throw new Failure(t("No se pudo crear la carpeta de la app.", "Could not create the app's folder."));
        extractDoneFile().delete();   // not complete until the loop below ends
        long free = freeBytes(unpackVolume());
        if (a.toWrite + RESERVE_BYTES > free)
            throw new Failure(t("No hay espacio: hacen falta " + fmt(a.toWrite) + " y hay " + fmt(free) + " libres.",
                    "Not enough space: " + fmt(a.toWrite) + " are needed and " + fmt(free) + " are free."));
        final long total = a.unpacked;
        long base = 0;
        int filesBefore = 0, totalFiles = 0;
        for (Pkg p : a.pkgs) totalFiles += p.index.entries.size();
        int problems = 0;
        String firstProblem = "";
        for (final Pkg p : a.pkgs) {
            if (cancelled) throw new Failure(t("Cancelado. Lo ya extraído se queda; elige la carpeta otra vez para seguir.", "Cancelled. What is already unpacked stays; pick the folder again to carry on."));
            Src s = open(a.tree, p.id);
            GfsExtract.Stats st;
            try {
                if (s.ch.size() != p.index.fileSize) throw new Failure(t("El paquete " + p.name + " cambió mientras tanto. Elige la carpeta otra vez.", "The package " + p.name + " changed meanwhile. Pick the folder again."));
                final long b0 = base;
                final int f0 = filesBefore, ft = totalFiles;
                st = GfsExtract.extract(s.ch, p.index, new File(root, p.stem), false, (fd, fcount, bd, bt, cur) -> {
                    reportProgress(b0 + bd, total, t("Extrayendo ", "Unpacking ") + p.name + "  " + (f0 + fd) + " / " + ft + "\n"
                            + fmt(b0 + bd) + " / " + fmt(total), false);
                    return !cancelled;
                });
            } finally {
                s.close();
            }
            if (st.cancelled || cancelled)
                throw new Failure(t("Cancelado. Lo ya extraído se queda; elige la carpeta otra vez para seguir.", "Cancelled. What is already unpacked stays; pick the folder again to carry on."));
            if (st.diskFull) throw new Failure(t("Se acabó el espacio mientras extraía. Libera espacio y elige la carpeta otra vez: sigo donde lo dejé.", "The space ran out while unpacking. Free some space and pick the folder again: I carry on where I stopped."));
            problems += st.failed;
            if (st.failed > 0 && firstProblem.isEmpty() && !st.problems.isEmpty()) firstProblem = st.problems.get(0);
            base += p.index.unpackedBytes();
            filesBefore += p.index.entries.size();
        }
        if (problems > 0)
            throw new Failure(t(problems + " archivo(s) no se pudieron escribir (" + firstProblem + "). Elige la carpeta otra vez para reintentar: sigo donde lo dejé.",
                    problems + " file(s) could not be written (" + firstProblem + "). Pick the folder again to retry: I carry on where I stopped."));
        if (!extractDoneFile().createNewFile() && !extractDoneFile().isFile()) throw new Failure(t("No se pudo terminar la extracción.", "Could not finish the unpacking."));
    }

    // ---------------------------------------------------------------- (A) copy the unpacked game into the app

    private void copyAsync(final Analysis a) {
        cancelled = false;
        setBusy(true, true);
        setStatus("");
        new Thread(() -> {
            String err = null;
            try {
                copyGame(a);
            } catch (Failure f) {
                err = f.getMessage();
            } catch (Exception e) {
                err = String.valueOf(e.getMessage());
            }
            if (err != null) {
                fail(err);
                return;
            }
            // the loader seals the Core on its next start
            prefs().edit().remove(KEY_SKIPPED).apply();
            runOnUiThread(this::startGame);
        }).start();
    }

    /** Copies the analysed game folder: the Core to files/core_import (all or nothing), the rest to files/data (resumable). */
    private void copyGame(Analysis a) throws Failure, IOException {
        File dd = dataDir();
        dd.mkdirs();
        long free = freeBytes(getFilesDir());
        if (a.copyNeed + RESERVE_BYTES > free)
            throw new Failure(t("No hay espacio: hacen falta " + fmt(a.copyNeed) + " y hay " + fmt(free) + " libres.",
                    "Not enough space: " + fmt(a.copyNeed) + " are needed and " + fmt(free) + " are free."));

        long[] done = new long[2];   // files, bytes
        long all = a.coreBytes + a.dataBytes;
        int count = a.core.size() + a.data.size();

        if (!a.core.isEmpty()) {
            File tmp = new File(getFilesDir(), "core_import.tmp");
            deleteTree(tmp);
            deleteTree(importDir());
            if (!tmp.mkdirs()) throw new Failure(t("No se pudo crear la carpeta privada de la app.", "Could not create the app's private folder."));
            try {
                for (Item it : a.core) copyOne(a.tree, it, new File(tmp, it.rel), MAX_CORE_FILE_BYTES, false, done, count, all);
                if (!tmp.renameTo(importDir())) throw new Failure(t("No se pudo guardar la copia.", "Could not store the copy."));
            } finally {
                deleteTree(tmp);   // still there only when something above failed
            }
        }
        if (!a.data.isEmpty()) {
            dataDoneFile().delete();   // not complete until the loop below ends
            for (Item it : a.data) copyOne(a.tree, it, new File(dd, it.rel), Integer.MAX_VALUE * 2L, true, done, count, all);
            if (!dataDoneFile().createNewFile() && !dataDoneFile().isFile()) throw new Failure(t("No se pudo terminar la copia.", "Could not finish the copy."));
        }
    }

    private void copyOne(Uri tree, Item it, File out, long maxFile, boolean skipSame, long[] done, int count, long all) throws Failure, IOException {
        if (cancelled) throw new Failure(t("Cancelado.", "Cancelled."));
        if (it.size > maxFile) throw tooBig();
        if (skipSame && it.size >= 0 && out.isFile() && out.length() == it.size) {
            done[0]++;
            done[1] += it.size;
            copyProgress(done, count, all, false);
            return;
        }
        File parent = out.getParentFile();
        if (parent != null && !parent.isDirectory() && !parent.mkdirs() && !parent.isDirectory())
            throw new Failure(t("No se pudo crear una carpeta.", "Could not create a folder."));
        Uri doc = DocumentsContract.buildDocumentUriUsingTree(tree, it.id);
        ContentResolver cr = getContentResolver();
        InputStream in = cr.openInputStream(doc);
        if (in == null) throw new Failure(t("No se pudo leer ", "Could not read ") + it.rel);
        File part = new File(out.getPath() + ".part");
        OutputStream os = new FileOutputStream(part);
        boolean ok = false;
        try {
            byte[] buf = new byte[128 * 1024];
            long fileBytes = 0;
            int r;
            while ((r = in.read(buf)) > 0) {
                if (cancelled) throw new Failure(t("Cancelado.", "Cancelled."));
                fileBytes += r;
                if (fileBytes > maxFile) throw tooBig();
                os.write(buf, 0, r);
                done[1] += r;
                copyProgress(done, count, all, false);
            }
            ok = true;
        } finally {
            try {
                in.close();
            } catch (IOException ignored) {
            }
            os.close();
            if (!ok) part.delete();
        }
        out.delete();
        if (!part.renameTo(out)) {
            part.delete();
            throw new Failure(t("No se pudo guardar ", "Could not store ") + it.rel);
        }
        done[0]++;
        copyProgress(done, count, all, false);
    }

    private void copyProgress(long[] done, int count, long all, boolean force) {
        reportProgress(done[1], all, t("Copiando ", "Copying ") + done[0] + " / " + count + "\n" + fmt(done[1]) + " / " + fmt(all), force);
    }

    private Failure tooBig() {
        return new Failure(t("Esa carpeta es demasiado grande o tiene demasiados archivos para ser el juego. Elige la carpeta del juego, no el disco entero.",
                "That folder is far too big (or has far too many files) to be the game. Pick the game folder, not the whole drive."));
    }

    private static void deleteTree(File f) {
        if (f == null || !f.exists()) return;
        File[] kids = f.listFiles();
        if (kids != null)
            for (File k : kids) deleteTree(k);
        f.delete();
    }
}
