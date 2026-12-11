package org.bodriodroid.zgirlsmobile;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Reads the game's package files (*.gfs, "Reverge Package File") and unpacks them straight from where they are, with no
 * intermediate copy of the package.  Pure Java (no Android classes) so it can be checked on a desktop JVM against the C++
 * reader (src/core/gfs.cpp), whose rules it follows to the letter.
 *
 * Layout, all numbers big endian:
 *   u32 data offset | u64 20, "Reverge Package File" | u64 3, "1.1" | u64 file count (at 0x2B) |
 *   per file: u64 path length, path, u64 size, u32 flag | then the bytes of every file in table order from the data offset.
 *
 * The package is read through a {@link FileChannel} with positional reads: nothing is loaded whole, an entry can be reached
 * without reading the ones before it (cheap resume), and the index gives the exact packed and unpacked sizes before a single
 * byte is written.
 */
final class GfsExtract {
    private GfsExtract() {}

    static final int HEADER = 0x33;
    static final long MAX_TABLE = 512L << 20;   // a table bigger than this is not a package
    private static final String MAGIC = "Reverge Package File";
    private static final int COPY_BUFFER = 1 << 20;

    /** The package is not what it claims to be (message is meant to be shown to the person). */
    static final class FormatException extends IOException {
        private static final long serialVersionUID = 1L;
        FormatException(String m) { super(m); }
    }

    static final class Entry {
        final String path;     // as stored
        final long offset;     // absolute position of the bytes inside the package
        final long size;
        Entry(String path, long offset, long size) { this.path = path; this.offset = offset; this.size = size; }
    }

    static final class Index {
        long dataOffset;
        long fileSize;
        String version = "";
        final ArrayList<Entry> entries = new ArrayList<>();

        /** Sum of the unpacked sizes: what the package needs on disk once unpacked. */
        long unpackedBytes() {
            long t = 0;
            for (Entry e : entries) t += e.size;
            return t;
        }
    }

    /** What an unpack would do on top of what is already there (same name and size = already done). */
    static final class Plan {
        int files, present, refused;
        long bytesToWrite, bytesPresent;
    }

    static final class Stats {
        int files, skipped, refused, failed;
        long bytes;                // written now
        long skippedBytes;         // already there
        boolean cancelled, diskFull;
        final List<String> problems = new ArrayList<>();
    }

    interface Listener {
        /** Called as bytes go out; return false to stop (the file in progress is discarded, the finished ones stay). */
        boolean progress(int filesDone, int filesTotal, long bytesDone, long bytesTotal, String current);
    }

    // ------------------------------------------------------------------------------------------------ index

    private static long be32(byte[] b, int p) {
        return ((long) (b[p] & 0xff) << 24) | ((b[p + 1] & 0xff) << 16) | ((b[p + 2] & 0xff) << 8) | (b[p + 3] & 0xff);
    }

    private static long be64(byte[] b, int p) {
        return (be32(b, p) << 32) | be32(b, p + 4);
    }

    private static void readFully(FileChannel ch, long pos, byte[] dst, int off, int len) throws IOException {
        ByteBuffer bb = ByteBuffer.wrap(dst, off, len);
        long at = pos;
        while (bb.hasRemaining()) {
            int n = ch.read(bb, at);
            if (n < 0) throw new FormatException("the package ends before its table does");
            at += n;
        }
    }

    /** Buffered window over the table so a big table is never held whole. */
    private static final class Window {
        final FileChannel ch;
        final long end;                 // the table ends here (= the data offset)
        final byte[] buf = new byte[1 << 16];
        long base;                      // package position of buf[0]
        int len;
        long pos;

        Window(FileChannel ch, long start, long end) { this.ch = ch; this.pos = start; this.end = end; this.base = start; }

        /** Makes sure `n` bytes from pos are in the buffer; returns the offset into buf. */
        int need(int n) throws IOException {
            if (pos + n > end) throw new FormatException("the table ends early");
            if (pos < base || pos + n > base + len) {
                int want = (int) Math.min(buf.length, end - pos);
                readFully(ch, pos, buf, 0, want);
                base = pos;
                len = want;
            }
            return (int) (pos - base);
        }

        long u64() throws IOException {
            int o = need(8);
            long v = be64(buf, o);
            pos += 8;
            return v;
        }

        long skip32() throws IOException {
            need(4);
            pos += 4;
            return 0;
        }

        byte[] bytes(int n) throws IOException {
            byte[] out = new byte[n];
            int done = 0;
            while (done < n) {
                int chunk = Math.min(n - done, buf.length);
                int o = need(chunk);
                System.arraycopy(buf, o, out, done, chunk);
                pos += chunk;
                done += chunk;
            }
            return out;
        }
    }

    /** Reads the header and the table; checks every entry fits inside the file ("archive is incomplete" otherwise). */
    static Index readIndex(FileChannel ch) throws IOException {
        final long fileSize = ch.size();
        if (fileSize < HEADER) throw new FormatException("too short to be a .gfs");
        byte[] head = new byte[HEADER];
        readFully(ch, 0, head, 0, HEADER);
        if (be64(head, 4) != MAGIC.length()
                || !new String(head, 12, MAGIC.length(), StandardCharsets.ISO_8859_1).equals(MAGIC))
            throw new FormatException("not a Reverge Package File");
        if (be64(head, 32) != 3) throw new FormatException("unsupported .gfs header");
        Index idx = new Index();
        idx.version = new String(head, 40, 3, StandardCharsets.ISO_8859_1);
        idx.dataOffset = be32(head, 0);
        idx.fileSize = fileSize;
        final long count = be64(head, 0x2B);
        if (idx.dataOffset < HEADER || idx.dataOffset > fileSize || idx.dataOffset > MAX_TABLE)
            throw new FormatException("the data offset is outside the file");
        if (count < 0 || count > (idx.dataOffset - HEADER) / 20)
            throw new FormatException("the file count does not fit the table");   // an entry takes at least 20 bytes
        Window w = new Window(ch, HEADER, idx.dataOffset);
        long at = idx.dataOffset;
        idx.entries.ensureCapacity((int) count);
        for (long i = 0; i < count; ++i) {
            long pl = w.u64();
            if (pl < 0 || pl > 4096 || w.pos + pl + 12 > idx.dataOffset) throw new FormatException("a path in the table is damaged");
            String path = new String(w.bytes((int) pl), StandardCharsets.UTF_8);
            long size = w.u64();
            w.skip32();   // the flag word
            if (size < 0 || size > fileSize || at > fileSize - size)
                throw new FormatException("archive is incomplete (a file lies beyond its end)");
            idx.entries.add(new Entry(path, at, size));
            at += size;
        }
        return idx;
    }

    // ------------------------------------------------------------------------------------------------ paths

    /**
     * The stored path made relative and safe: backslashes become '/', empty and "." parts are dropped; a path with "..", a NUL
     * or a ':' is refused (returns ""), so nothing can land outside the output folder.
     */
    static String safePath(String stored) {
        StringBuilder out = new StringBuilder();
        int i = 0;
        final int n = stored.length();
        while (i <= n) {
            int j = i;
            while (j < n && stored.charAt(j) != '/' && stored.charAt(j) != '\\') ++j;
            String part = stored.substring(i, j);
            i = j + 1;
            if (part.isEmpty() || part.equals(".")) continue;
            if (part.equals("..")) return "";
            if (part.indexOf('\0') >= 0 || part.indexOf(':') >= 0) return "";
            if (out.length() > 0) out.append('/');
            out.append(part);
        }
        return out.toString();
    }

    // ------------------------------------------------------------------------------------------------ plan + extract

    /** What unpacking into outDir would write: the entries already there with the same size count as done. */
    static Plan plan(Index idx, File outDir) {
        Plan p = new Plan();
        for (Entry e : idx.entries) {
            String rel = safePath(e.path);
            if (rel.isEmpty()) { ++p.refused; continue; }
            ++p.files;
            File dest = new File(outDir, rel);
            if (dest.isFile() && dest.length() == e.size) { ++p.present; p.bytesPresent += e.size; }
            else p.bytesToWrite += e.size;
        }
        return p;
    }

    private static boolean isDiskFull(IOException e) {
        String m = e.getMessage();
        return m != null && (m.contains("ENOSPC") || m.contains("No space left"));
    }

    /**
     * Unpacks every entry of the package under outDir.  Files already there with the same size are kept (so a stopped unpack
     * resumes where it left off); each file is written as "name.part" and renamed when complete, so a stop never leaves a
     * half file under its real name.  A read failure of the package itself is thrown; per-file problems are listed in the stats.
     */
    static Stats extract(FileChannel ch, Index idx, File outDir, boolean overwrite, Listener listener) throws IOException {
        Stats st = new Stats();
        if (!outDir.isDirectory() && !outDir.mkdirs()) throw new IOException("cannot create " + outDir);
        final long total = idx.unpackedBytes();
        final int count = idx.entries.size();
        long done = 0;
        ByteBuffer buf = ByteBuffer.allocateDirect(COPY_BUFFER);
        for (int i = 0; i < count; ++i) {
            Entry e = idx.entries.get(i);
            String rel = safePath(e.path);
            if (rel.isEmpty()) {
                ++st.refused;
                st.problems.add("refused path: " + e.path);
                done += e.size;
            } else {
                File dest = new File(outDir, rel);
                if (!overwrite && dest.isFile() && dest.length() == e.size) {
                    ++st.skipped;
                    st.skippedBytes += e.size;
                    done += e.size;
                } else {
                    File dir = dest.getParentFile();
                    File part = new File(dest.getPath() + ".part");
                    boolean ok = (dir == null || dir.isDirectory() || dir.mkdirs());
                    long fileDone = 0;
                    if (!ok) st.problems.add("could not create the folder for: " + rel);
                    FileOutputStream os = null;
                    FileChannel oc = null;
                    try {
                        if (ok) {
                            os = new FileOutputStream(part, false);
                            oc = os.getChannel();
                            long left = e.size, at = e.offset;
                            while (left > 0) {
                                buf.clear();
                                buf.limit((int) Math.min(left, buf.capacity()));
                                int n = ch.read(buf, at);
                                if (n < 0) throw new FormatException("the package ends inside " + rel);
                                buf.flip();
                                while (buf.hasRemaining()) oc.write(buf);
                                at += n;
                                left -= n;
                                fileDone += n;
                                if (listener != null && !listener.progress(i, count, done + fileDone, total, rel)) {
                                    st.cancelled = true;
                                    break;
                                }
                            }
                        }
                    } catch (FormatException fe) {
                        closeQuietly(oc, os);
                        part.delete();
                        throw fe;     // the package itself is bad or cut: nothing sensible to continue with
                    } catch (IOException ioe) {
                        ok = false;
                        st.problems.add("could not write: " + rel + " (" + ioe.getMessage() + ")");
                        if (isDiskFull(ioe)) st.diskFull = true;
                    } finally {
                        closeQuietly(oc, os);
                    }
                    if (st.cancelled || !ok) {
                        part.delete();
                    } else if (dest.exists() && !dest.delete()) {
                        part.delete();
                        ok = false;
                        st.problems.add("could not replace: " + rel);
                    } else if (!part.renameTo(dest)) {
                        part.delete();
                        ok = false;
                        st.problems.add("could not write: " + rel);
                    }
                    if (st.cancelled || st.diskFull) break;
                    if (ok) {
                        ++st.files;
                        st.bytes += e.size;
                    } else {
                        ++st.failed;
                    }
                    done += e.size;
                }
            }
            if (listener != null && !listener.progress(i + 1, count, done, total, rel.isEmpty() ? e.path : rel)) {
                st.cancelled = true;
                break;
            }
        }
        return st;
    }

    private static void closeQuietly(FileChannel oc, FileOutputStream os) {
        try { if (oc != null) oc.close(); } catch (IOException ignored) { }
        try { if (os != null) os.close(); } catch (IOException ignored) { }
    }
}
