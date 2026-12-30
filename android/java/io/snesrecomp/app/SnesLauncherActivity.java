package io.snesrecomp.app;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;

import io.snesrecomp.menu.LauncherPage;
import io.snesrecomp.menu.LauncherPage.Icon;
import io.snesrecomp.menu.LauncherPage.Tone;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.security.MessageDigest;
import java.text.DateFormat;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * The first screen every port starts with: pick the player's own ROM, verify it,
 * copy it into private storage where the native host looks for it, then start
 * the game. Also imports and exports the battery save, and hands out the log.
 * The page itself is LauncherPage.
 *
 * A port says which ROM it is for and which activity is the game; everything
 * else has a default. docs/ANDROID_APP.md.
 *
 * Nothing here ships game data: the APK holds code generated from a ROM, never
 * the ROM itself.
 */
public abstract class SnesLauncherActivity extends Activity {
    private static final int PICK_ROM = 1, SAVE_LOG = 2, IMPORT_SAVE = 3, EXPORT_SAVE = 4;
    /** Requests of the port's own start here. */
    protected static final int FIRST_REQUEST = 100;

    /** The native host's battery save, relative to the data directory
     *  (SnesDesktopHostGame.sram_path). */
    private static final String SRAM = "saves/save.srm";

    protected final Handler ui = new Handler(Looper.getMainLooper());
    protected LauncherPage page;
    private LauncherPage.Row save, help;
    private boolean checkingRom;
    private boolean answered;   // a file was just chosen: onResume comes after its message

    // ---- For the port ----

    /** From rom_identity.txt: BuildConfig.ROM_FILE and BuildConfig.ROM_SHA256. */
    protected abstract String romName();
    protected abstract String romSha256();
    /** The activity that hosts the game, in the process ":game". */
    protected abstract Class<? extends Activity> gameActivity();
    protected int accent() { return Color.rgb(242, 163, 58); }
    /** Sections above "Game", such as Packs, and rows at the top of it. */
    protected void addSections() { }
    protected void addGameRows(LauncherPage.Section game) { }
    /** Bring the port's own rows up to date. */
    protected void refreshRows() { }
    /** False while something runs that the game must not start into. */
    protected boolean canPlay() { return true; }
    /** A line over the button once the ROM is there; "" for none. */
    protected String notice() { return ""; }
    /** A file chosen after open(), create() or ask(), for the port's own requests. */
    protected void picked(int request, Uri uri) { }
    /** More rows for the two sheets, before their last ones. */
    protected void addSaveRows(LauncherPage.Sheet sheet) { }
    protected void addHelpRows(LauncherPage.Sheet sheet) { }
    /** On the right of "Help and logs". */
    protected String helpValue() { return ""; }
    /** For "About this app", after the first paragraph. */
    protected String about() {
        return "In game: tap the gear under L, or press Back, for the menu: save states, shaders, touch controls "
                + "and more. The on-screen pad hides when a controller is connected.\n\n"
                + "Emulator save states (.state, .zst, .ss0) are not battery saves.";
    }
    /** The bytes of battery save the cartridge has, 0 for none. Read from the ROM's header. */
    protected int saveSize() { return headerSaveSize(); }
    /** Why this isn't a save of this game, or null. */
    protected String saveProblem(byte[] sram) {
        for (byte b : sram) if (b != sram[0]) return null;
        return "That save file is empty.";
    }
    /** What the save in use is, for its row. */
    protected String describeSave(File f) { return DateFormat.getDateInstance(DateFormat.MEDIUM).format(new Date(f.lastModified())); }
    /** How the player saves in this game. */
    protected String howToSave() { return "Save in the game"; }

    // ---- The page ----

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        unpackContent();
        page = new LauncherPage(this, appName(), version(), accent());
        addSections();
        LauncherPage.Section game = page.section("Game");
        addGameRows(game);
        save = game.row(Icon.SAVE, "Save file", this::saveFile);
        help = game.row(Icon.TOOLS, "Help and logs", this::help);
        setContentView(page);
        refresh();
    }

    @Override
    protected void onResume() {
        super.onResume();
        String said = answered ? page.said() : "";
        answered = false;
        refresh();
        if (!said.isEmpty()) say(said);
    }

    protected final void say(String text) { page.say(text); }

    protected final void refresh() {
        boolean ok = haveRom();
        page.main(checkingRom ? "Checking ROM\u2026" : ok ? "Play" : "Choose ROM", canPlay() && !checkingRom, ok ? this::startGame : this::pickRom);
        save.show(!ok || saveSize() > 0);
        save.set(sramFile().isFile() ? describeSave(sramFile()) : "None yet", Tone.PLAIN);
        help.set(helpValue(), Tone.PLAIN);
        refreshRows();
        say(checkingRom ? "" : !ok ? "Choose your ROM file to begin." : notice());
    }

    private void saveFile() {
        LauncherPage.Sheet sheet = page.sheet("Save file", sramFile().isFile() ? "In use: " + describeSave(sramFile()) + "." : "No save yet. " + howToSave() + ", or import one.")
                .row(null, "Import save (.srm)", "", () -> open(IMPORT_SAVE, "*/*"));
        addSaveRows(sheet);
        sheet.row(null, "Export save", "", this::exportSave).show();
    }

    private void help() {
        LauncherPage.Sheet sheet = page.sheet("Help and logs", null);
        addHelpRows(sheet);
        sheet.row(null, "Save latest log", "", this::exportLog)
                .row(null, "Choose ROM", haveRom() ? "Verified" : "", this::pickRom)
                .row(null, "About this app", "", () -> new AlertDialog.Builder(this).setTitle("About this app")
                        .setMessage("Personal build. It needs your own copy of the ROM this port was made from (" + romName() + ").\n\n" + about())
                        .setPositiveButton("Close", null).show()).show();
    }

    protected final String appName() { return getApplicationInfo().loadLabel(getPackageManager()).toString(); }
    /** The app's name, fit for a file. */
    protected final String fileTitle() { return appName().replaceAll("[\\\\/:*?\"<>|]", "").trim(); }
    protected final String version() { PackageInfo p = packageInfo(); return p == null ? "" : p.versionName; }
    @SuppressWarnings("deprecation")
    private int versionCode() { PackageInfo p = packageInfo(); return p == null ? 0 : p.versionCode; }
    private PackageInfo packageInfo() {
        try { return getPackageManager().getPackageInfo(getPackageName(), 0); } catch (PackageManager.NameNotFoundException e) { return null; }
    }

    protected final boolean haveRom() { return romFile().isFile() && romFile().length() > 0; }
    protected final File romFile() { return new File(getFilesDir(), romName()); }
    protected final File sramFile() { return new File(getFilesDir(), SRAM); }

    private void startGame() { startActivity(new Intent(this, gameActivity())); }
    private void pickRom() { open(PICK_ROM, "*/*"); }

    protected final void open(int request, String type) {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType(type);
        ask(i, request);
    }

    protected final void create(int request, String type, String name) {
        Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType(type);
        i.putExtra(Intent.EXTRA_TITLE, name);
        ask(i, request);
    }

    protected final void ask(Intent i, int request) {
        try {
            startActivityForResult(i, request);
        } catch (ActivityNotFoundException e) {
            answered = true;   // Android resumes the page after this as well
            say("This device has no app for choosing files.");
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        answered = true;
        say("");
        switch (request) {
            case PICK_ROM: importRom(uri); break;
            case SAVE_LOG: copyOut(latestLog(), uri, "Log saved."); break;
            case IMPORT_SAVE: importSave(uri); break;
            case EXPORT_SAVE: copyOut(sramFile(), uri, "Save exported."); break;
            default: picked(request, uri);
        }
    }

    // ---- ROM ----

    private void importRom(Uri uri) {
        if (checkingRom) return;
        checkingRom = true;
        refresh();
        new Thread(() -> {
            String message;
            File tmp = new File(getFilesDir(), "rom.tmp");
            try (InputStream in = getContentResolver().openInputStream(uri);
                 OutputStream out = new FileOutputStream(tmp)) {
                if (in == null) throw new IOException("cannot open file");
                MessageDigest sha = MessageDigest.getInstance("SHA-256");
                byte[] buf = new byte[1 << 16];
                long total = 0;
                for (int n; (n = in.read(buf)) > 0; ) {
                    sha.update(buf, 0, n);
                    out.write(buf, 0, n);
                    total += n;
                    if (total > 16L << 20) throw new IOException("file is too large for a SNES ROM");
                }
                String got = hex(sha.digest());
                if (got.equalsIgnoreCase(romSha256())) {
                    out.close();
                    if (!tmp.renameTo(romFile())) throw new IOException("could not store the ROM");
                    message = null;
                } else {
                    message = "That file doesn't match the ROM this build was made from.\n"
                            + "Expected SHA-256 " + romSha256().substring(0, 16) + "…\n"
                            + "Got " + got.substring(0, 16) + "… (" + total + " bytes).\n"
                            + "A headered (.smc with a 512-byte header) or differently patched copy won't work.";
                }
            } catch (Exception e) {
                message = "Could not read the file: " + e.getMessage();
            }
            tmp.delete();
            final String m = message;
            ui.post(() -> {
                checkingRom = false;
                refresh();
                say(m != null ? m : "ROM verified. Ready to play.");
            });
        }).start();
    }

    /** The save size in the SNES header of the ROM in use: a LoROM's, a HiROM's or
     *  an ExHiROM's, whichever has a checksum that agrees with its complement. */
    private int headerSaveSize() {
        try (RandomAccessFile f = new RandomAccessFile(romFile(), "r")) {
            for (int at : new int[] { 0x40FFC0, 0xFFC0, 0x7FC0 }) {
                if (f.length() < at + 0x20) continue;
                byte[] h = new byte[0x20];
                f.seek(at);
                f.readFully(h);
                int complement = (h[0x1C] & 0xFF) | (h[0x1D] & 0xFF) << 8, sum = (h[0x1E] & 0xFF) | (h[0x1F] & 0xFF) << 8;
                if ((complement ^ sum) == 0xFFFF) return h[0x18] > 0 && h[0x18] <= 8 ? 1024 << h[0x18] : 0;
            }
        } catch (IOException e) { /* no ROM yet */ }
        return 0;
    }

    // ---- Battery save ----

    private void importSave(Uri uri) {
        if (!haveRom()) { say("Choose your ROM first."); return; }
        byte[] data;
        try {
            data = readLimited(getContentResolver().openInputStream(uri), 1 << 20);
        } catch (IOException e) {
            say("Could not read the save: " + e.getMessage());
            return;
        }
        // Some tools append a trailer; the save is at the start.
        int size = saveSize();
        if (data.length < size) {
            say("That isn't a battery save of this game (" + data.length + " bytes; expected " + size + "). Emulator save states can't be imported.");
            return;
        }
        byte[] sram = java.util.Arrays.copyOf(data, size);
        String bad = saveProblem(sram);
        if (bad != null) { say(bad); return; }
        confirmReplace(sram, "the save", "");
    }

    protected final void confirmReplace(byte[] sram, String what, String notes) {
        new AlertDialog.Builder(this)
                .setTitle("Replace the current save?")
                .setMessage(notes + "Import " + what + ". The game's current save file is kept as a backup in "
                        + "the app's saves folder, and a running game is closed first.")
                .setPositiveButton("Import", (dlg, w) -> writeSave(sram, what))
                .setNegativeButton("Cancel", null)
                .show();
    }

    /** Puts a save in place of the game's, which is kept beside it as a backup. */
    protected final void writeSave(byte[] sram, String what) {
        stopGame();
        File f = sramFile();
        f.getParentFile().mkdirs();
        try {
            if (f.isFile()) {
                String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
                File backup = new File(f.getParentFile(), "save-backup-" + stamp + ".srm");
                try (InputStream in = new FileInputStream(f); OutputStream out = new FileOutputStream(backup)) {
                    copy(in, out);
                }
            }
            File tmp = new File(f.getParentFile(), "save.srm.tmp");
            try (OutputStream out = new FileOutputStream(tmp)) { out.write(sram); }
            if (!tmp.renameTo(f)) throw new IOException("could not replace the save");
            refresh();
            say("Imported " + what + ". It is there when the game starts.");
        } catch (IOException e) {
            say("Could not write the save: " + e.getMessage());
        }
    }

    private void exportSave() {
        if (!sramFile().isFile()) { say("No save yet. " + howToSave() + " first."); return; }
        create(EXPORT_SAVE, "application/octet-stream", fileTitle() + ".srm");
    }

    /** The game runs in its own ":game" process. Stop it so it can't write its
     *  in-memory save over a freshly imported one. */
    protected final void stopGame() {
        ActivityManager am = (ActivityManager) getSystemService(ACTIVITY_SERVICE);
        if (am == null || am.getRunningAppProcesses() == null) return;
        for (ActivityManager.RunningAppProcessInfo p : am.getRunningAppProcesses()) {
            if (p.processName != null && p.processName.endsWith(":game") && p.uid == Process.myUid()) {
                Process.killProcess(p.pid);
            }
        }
    }

    // ---- Logs ----

    private void exportLog() {
        File log = latestLog();
        if (log == null) {
            say("No log found yet. Play for a moment, return here with Back, then try again.");
            return;
        }
        create(SAVE_LOG, "text/plain", fileTitle() + " " + log.getName());
    }

    private File latestLog() {
        File best = null;
        for (File dir : new File[] { new File(getFilesDir(), "logs"), getFilesDir() }) {
            File[] files = dir.listFiles();
            if (files == null) continue;
            for (File f : files) {
                String n = f.getName();
                if (!f.isFile() || f.length() == 0 || !(n.endsWith(".log") || n.endsWith(".txt"))) continue;
                if (best == null || f.lastModified() > best.lastModified()) best = f;
            }
        }
        return best;
    }

    // ---- Files ----

    protected void copyOut(File source, Uri uri, String done) {
        if (source == null) return;
        try (InputStream in = new FileInputStream(source);
             OutputStream out = getContentResolver().openOutputStream(uri)) {
            if (out == null) throw new IOException("cannot open destination");
            copy(in, out);
            say(done);
        } catch (IOException e) {
            say("Could not save the file: " + e.getMessage());
        }
    }

    /** Mods, assets and licences packaged by the build, unpacked beside the ROM
     *  once per app version (the native host reads them relative to its data dir). */
    private void unpackContent() {
        File stamp = new File(getFilesDir(), ".content-version");
        String want = versionCode() + ":" + version();
        try {
            if (stamp.isFile() && want.equals(new String(readAll(new FileInputStream(stamp)), "UTF-8"))) return;
        } catch (IOException ignored) { }
        File root = getFilesDir();
        delete(new File(root, "assets")); // 1.2.0 left filters there
        try (ZipInputStream zip = new ZipInputStream(getAssets().open("content.zip"))) {
            String base = root.getCanonicalPath() + File.separator;
            for (ZipEntry e; (e = zip.getNextEntry()) != null; ) {
                File out = new File(root, e.getName());
                if (!out.getCanonicalPath().startsWith(base)) continue;
                if (e.isDirectory()) { out.mkdirs(); continue; }
                out.getParentFile().mkdirs();
                try (OutputStream o = new FileOutputStream(out)) { copy(zip, o); }
            }
            try (OutputStream o = new FileOutputStream(stamp)) { o.write(want.getBytes("UTF-8")); }
        } catch (IOException ignored) {
            // No packaged content is fine: the game itself needs only the ROM.
        }
    }

    protected static void delete(File f) {
        File[] inside = f.listFiles();
        if (inside != null) for (File g : inside) delete(g);
        f.delete();
    }

    protected static byte[] readAll(InputStream in) throws IOException {
        return readLimited(in, Integer.MAX_VALUE);
    }

    protected static byte[] readLimited(InputStream in, int limit) throws IOException {
        if (in == null) throw new IOException("cannot open file");
        try (InputStream s = in) {
            ByteArrayOutputStream b = new ByteArrayOutputStream();
            byte[] buf = new byte[1 << 16];
            for (int n; (n = s.read(buf)) > 0; ) {
                b.write(buf, 0, n);
                if (b.size() > limit) throw new IOException("file is too large");
            }
            return b.toByteArray();
        }
    }

    protected static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buf = new byte[1 << 16];
        for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
    }

    protected static String hex(byte[] d) {
        StringBuilder s = new StringBuilder();
        for (byte b : d) s.append(String.format("%02x", b));
        return s.toString();
    }
}
