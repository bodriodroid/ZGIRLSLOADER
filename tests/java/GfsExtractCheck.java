// GfsExtractCheck.java - android/.../GfsExtract.java on a desktop JVM, on packages built here (no game data is read).
//
//   javac -d out android/app/src/main/java/org/bodriodroid/zgirlsmobile/GfsExtract.java tests/java/GfsExtractCheck.java
//   java -cp out org.bodriodroid.zgirlsmobile.GfsExtractCheck [path/to/zdroid_gfs]
//
// With the path of the C++ tool (zdroid_gfs) it also unpacks every sample with it and compares the two folder trees byte by byte:
// the Java reader has to give exactly what the C++ reader gives.
package org.bodriodroid.zgirlsmobile;

import java.io.ByteArrayOutputStream;
import java.io.DataOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.channels.FileChannel;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardOpenOption;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.List;
import java.util.Random;
import java.util.TreeMap;

public final class GfsExtractCheck {
    private static int checks, failed;

    private static void check(boolean ok, String what) {
        ++checks;
        if (!ok) { ++failed; System.out.println("  FAIL: " + what); }
    }

    private static final class F {
        final String path; final byte[] data;
        F(String p, byte[] d) { path = p; data = d; }
    }

    private static F f(String p, String s) { return new F(p, s.getBytes(StandardCharsets.UTF_8)); }

    /** An archive as the game's tools write it. */
    private static byte[] build(List<F> files) throws IOException {
        ByteArrayOutputStream table = new ByteArrayOutputStream();
        DataOutputStream t = new DataOutputStream(table);
        t.writeLong(20);
        t.write("Reverge Package File".getBytes(StandardCharsets.ISO_8859_1));
        t.writeLong(3);
        t.write("1.1".getBytes(StandardCharsets.ISO_8859_1));
        t.writeLong(files.size());
        for (F x : files) {
            byte[] p = x.path.getBytes(StandardCharsets.UTF_8);
            t.writeLong(p.length);
            t.write(p);
            t.writeLong(x.data.length);
            t.writeInt(1);
        }
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        DataOutputStream o = new DataOutputStream(out);
        o.writeInt(table.size() + 4);
        o.write(table.toByteArray());
        for (F x : files) o.write(x.data);
        return out.toByteArray();
    }

    private static void save(File f, byte[] b) throws IOException {
        try (FileOutputStream os = new FileOutputStream(f)) { os.write(b); }
    }

    private static void rmrf(File f) {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) rmrf(k);
        f.delete();
    }

    /** relative path -> bytes of every file under root. */
    private static TreeMap<String, byte[]> tree(File root) throws IOException {
        TreeMap<String, byte[]> m = new TreeMap<>();
        walk(root, "", m);
        return m;
    }

    private static void walk(File dir, String rel, TreeMap<String, byte[]> m) throws IOException {
        File[] kids = dir.listFiles();
        if (kids == null) return;
        for (File k : kids) {
            String r = rel.isEmpty() ? k.getName() : rel + "/" + k.getName();
            if (k.isDirectory()) walk(k, r, m); else m.put(r, Files.readAllBytes(k.toPath()));
        }
    }

    private static boolean sameTree(TreeMap<String, byte[]> a, TreeMap<String, byte[]> b) {
        if (!a.keySet().equals(b.keySet())) return false;
        for (String k : a.keySet()) if (!Arrays.equals(a.get(k), b.get(k))) return false;
        return true;
    }

    private static GfsExtract.Stats unpack(File gfs, File out, boolean overwrite, GfsExtract.Listener l) throws IOException {
        try (FileChannel ch = FileChannel.open(gfs.toPath(), StandardOpenOption.READ)) {
            GfsExtract.Index idx = GfsExtract.readIndex(ch);
            return GfsExtract.extract(ch, idx, out, overwrite, l);
        }
    }

    private static String cxx;   // path of zdroid_gfs, if given

    private static void crossCheck(File gfs, File javaOut, String label, int exitCode) throws Exception {
        if (cxx == null) return;
        File co = new File(javaOut.getParentFile(), javaOut.getName() + "_cxx");
        rmrf(co);
        Process p = new ProcessBuilder(cxx, "unpack", gfs.getPath(), co.getPath()).redirectErrorStream(true).start();
        p.getInputStream().readAllBytes();
        check(p.waitFor() == exitCode, label + ": the C++ tool unpacks it (exit " + exitCode + ": 2 = refused paths listed)");
        check(sameTree(tree(javaOut), tree(co)), label + ": Java and C++ unpack to the same tree");
    }

    public static void main(String[] args) throws Exception {
        cxx = args.length > 0 ? args[0] : null;
        File dir = Files.createTempDirectory("zg_gfs_java_").toFile();
        try {
            run(dir);
        } finally {
            rmrf(dir);
        }
        System.out.println("GfsExtract: " + (failed == 0 ? "ok" : "FAILED") + " (" + checks + " checks" + (cxx != null ? ", C++ cross-check on" : "") + ")");
        System.exit(failed == 0 ? 0 : 1);
    }

    private static void run(File dir) throws Exception {
        Random rnd = new Random(7);
        byte[] big = new byte[3 * (1 << 20) + 12345];   // spans several copy buffers
        rnd.nextBytes(big);

        List<F> files = new ArrayList<>(Arrays.asList(
                f("characters/filia/filia.foit", "FOIT-bytes"),
                new F("ui\\Win\\Main.gbs", new byte[]{'G', 'B', 'S', 0, 1, 2}),   // backslashes in the stored path
                f("empty.txt", ""),
                f("a/b/c.ini", "x=1\n"),
                f("./dot/./x.txt", "dot"),
                f("//lead/slash.txt", "lead"),
                f("utf8/ñandú.txt", "ñ"),
                new F("big/blob.bin", big)));
        byte[] arc = build(files);
        File gfs = new File(dir, "t.gfs");
        save(gfs, arc);

        // ---- index
        try (FileChannel ch = FileChannel.open(gfs.toPath(), StandardOpenOption.READ)) {
            GfsExtract.Index idx = GfsExtract.readIndex(ch);
            check(idx.entries.size() == files.size(), "entry count");
            check(idx.version.equals("1.1") && idx.fileSize == arc.length, "version + file size");
            check(idx.entries.get(0).path.equals("characters/filia/filia.foit") && idx.entries.get(0).size == 10
                    && idx.entries.get(0).offset == idx.dataOffset, "first entry");
            check(idx.entries.get(1).offset == idx.dataOffset + 10, "second entry offset");
            long sum = 0;
            for (F x : files) sum += x.data.length;
            check(idx.unpackedBytes() == sum, "unpacked size is the exact sum of the entries");
        }

        // ---- plain unpack
        File out = new File(dir, "out");
        GfsExtract.Stats st = unpack(gfs, out, false, null);
        check(st.files == files.size() && st.skipped == 0 && st.problems.isEmpty() && !st.cancelled, "all files written, no problems");
        TreeMap<String, byte[]> got = tree(out);
        check(Arrays.equals(got.get("characters/filia/filia.foit"), files.get(0).data), "first file's bytes");
        check(Arrays.equals(got.get("ui/Win/Main.gbs"), files.get(1).data), "backslash path becomes a folder");
        check(got.containsKey("empty.txt") && got.get("empty.txt").length == 0, "empty file exists");
        check(Arrays.equals(got.get("dot/x.txt"), files.get(4).data), "'.' parts dropped");
        check(Arrays.equals(got.get("lead/slash.txt"), files.get(5).data), "leading slashes dropped");
        check(Arrays.equals(got.get("utf8/ñandú.txt"), files.get(6).data), "utf-8 names");
        check(Arrays.equals(got.get("big/blob.bin"), big), "big file (several buffers) byte for byte");
        boolean anyPart = false;
        for (String k : got.keySet()) if (k.endsWith(".part")) anyPart = true;
        check(!anyPart, "no .part file left");
        crossCheck(gfs, out, "plain", 0);

        // ---- plan (what is left to do)
        try (FileChannel ch = FileChannel.open(gfs.toPath(), StandardOpenOption.READ)) {
            GfsExtract.Index idx = GfsExtract.readIndex(ch);
            GfsExtract.Plan done = GfsExtract.plan(idx, out);
            check(done.present == files.size() && done.bytesToWrite == 0 && done.bytesPresent == idx.unpackedBytes(), "plan on a finished unpack: nothing to write");
            GfsExtract.Plan fresh = GfsExtract.plan(idx, new File(dir, "nowhere"));
            check(fresh.present == 0 && fresh.bytesToWrite == idx.unpackedBytes() && fresh.files == files.size(), "plan on an empty folder: everything to write");
        }

        // ---- resume: same sizes are skipped, a file of the wrong size is redone
        File blob = new File(out, "big/blob.bin");
        try (FileChannel c = FileChannel.open(blob.toPath(), StandardOpenOption.WRITE)) { c.truncate(1000); }
        new File(out, "a/b/c.ini").delete();
        st = unpack(gfs, out, false, null);
        check(st.files == 2 && st.skipped == files.size() - 2, "resume redoes only the damaged / missing files (" + st.files + " written, " + st.skipped + " skipped)");
        check(Arrays.equals(tree(out).get("big/blob.bin"), big), "resumed big file is whole again");
        crossCheck(gfs, out, "resumed", 0);
        st = unpack(gfs, out, true, null);
        check(st.files == files.size() && st.skipped == 0, "overwrite rewrites everything");

        // ---- cancel: the file in progress is discarded, finished ones stay, no .part
        File cout = new File(dir, "cancel_out");
        final boolean[] stopped = {false};
        st = unpack(gfs, cout, false, (fd, ft, bd, bt, cur) -> {
            if (cur.equals("big/blob.bin") && bd > 100) { stopped[0] = true; return false; }
            return true;
        });
        check(st.cancelled && stopped[0], "cancel is honoured");
        TreeMap<String, byte[]> ct = tree(cout);
        check(!ct.containsKey("big/blob.bin") && !ct.containsKey("big/blob.bin.part"), "a cancelled file leaves nothing behind");
        check(ct.containsKey("a/b/c.ini"), "files finished before the cancel stay");
        st = unpack(gfs, cout, false, null);
        check(st.skipped >= 1 && !st.cancelled && Arrays.equals(tree(cout).get("big/blob.bin"), big), "after a cancel the next run finishes the job");

        // ---- progress numbers
        final long[] lastBytes = {0};
        final long[] totalSeen = {0};
        final boolean[] monotonic = {true};
        unpack(gfs, new File(dir, "prog_out"), false, (fd, ft, bd, bt, cur) -> {
            if (bd < lastBytes[0]) monotonic[0] = false;
            lastBytes[0] = bd;
            totalSeen[0] = bt;
            return true;
        });
        check(monotonic[0] && lastBytes[0] == totalSeen[0], "progress is monotonic and ends at the total");

        // ---- unsafe paths are refused, the rest still unpacks
        byte[] evil = build(Arrays.asList(
                f("../escape.txt", "no"), f("ok/fine.txt", "yes"), f("a/../b.txt", "no"), f("c:/win.txt", "no"), f("nul\0byte.txt", "no")));
        File eg = new File(dir, "evil.gfs");
        save(eg, evil);
        File eo = new File(dir, "evil_out");
        st = unpack(eg, eo, false, null);
        check(st.refused == 4 && st.files == 1, "four unsafe paths refused, one good file written (" + st.refused + " refused, " + st.files + " written)");
        check(!new File(dir, "escape.txt").exists() && !new File(eo, "b.txt").exists(), "nothing escaped the output folder");
        check(Arrays.equals(tree(eo).get("ok/fine.txt"), "yes".getBytes(StandardCharsets.UTF_8)), "the good file is there");
        crossCheck(eg, eo, "unsafe", 2);

        // ---- damaged packages
        File junk = new File(dir, "junk.gfs");
        save(junk, "not a package at all, just text that is long enough to pass the size check....".getBytes(StandardCharsets.UTF_8));
        expectFormatError(junk, "not a Reverge Package File", "plain text");
        File tiny = new File(dir, "tiny.gfs");
        save(tiny, new byte[10]);
        expectFormatError(tiny, "too short", "tiny file");
        File cut = new File(dir, "cut.gfs");
        save(cut, Arrays.copyOf(arc, arc.length - 50));
        expectFormatError(cut, "incomplete", "a cut-off download");
        byte[] bad = arc.clone();
        bad[0] = 0x7f;   // data offset far beyond the file
        File badf = new File(dir, "badoff.gfs");
        save(badf, bad);
        expectFormatError(badf, "data offset", "data offset beyond the file");
        byte[] cnt = arc.clone();
        for (int i = 0x2B; i < 0x2B + 8; ++i) cnt[i] = (byte) 0xff;   // an absurd file count
        File cntf = new File(dir, "badcount.gfs");
        save(cntf, cnt);
        expectFormatError(cntf, "file count", "absurd file count");

        // ---- a table bigger than the read window (many files), checked against C++
        List<F> many = new ArrayList<>();
        for (int i = 0; i < 6000; ++i) {
            byte[] d = new byte[i % 7];
            rnd.nextBytes(d);
            many.add(new F("set" + (i % 9) + "/dir" + (i % 41) + "/file_" + i + "_" + "x".repeat(i % 120) + ".bin", d));
        }
        File mg = new File(dir, "many.gfs");
        save(mg, build(many));
        File mo = new File(dir, "many_out");
        st = unpack(mg, mo, false, null);
        check(st.files == many.size() && st.problems.isEmpty(), "6000-file package (table larger than the read window) unpacks");
        TreeMap<String, byte[]> mt = tree(mo);
        boolean allSame = mt.size() == many.size();
        for (F x : many) allSame &= Arrays.equals(mt.get(x.path), x.data);
        check(allSame, "every one of the 6000 files matches");
        crossCheck(mg, mo, "many", 0);

        // ---- safePath
        check(GfsExtract.safePath("a\\b//c/./d").equals("a/b/c/d"), "safePath joins and cleans");
        check(GfsExtract.safePath("..").isEmpty() && GfsExtract.safePath("x/../y").isEmpty(), "safePath refuses ..");
        check(GfsExtract.safePath("C:\\x").isEmpty(), "safePath refuses a drive");
        check(GfsExtract.safePath("").isEmpty() && GfsExtract.safePath("/").isEmpty(), "safePath of nothing is nothing");
    }

    private static void expectFormatError(File f, String part, String label) throws IOException {
        try (FileChannel ch = FileChannel.open(f.toPath(), StandardOpenOption.READ)) {
            GfsExtract.readIndex(ch);
            check(false, label + ": must be refused");
        } catch (GfsExtract.FormatException e) {
            check(e.getMessage() != null && e.getMessage().contains(part), label + ": refused with a clear message (got '" + e.getMessage() + "')");
        }
    }
}
