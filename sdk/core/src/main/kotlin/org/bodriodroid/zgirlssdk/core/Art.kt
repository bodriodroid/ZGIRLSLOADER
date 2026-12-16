package org.bodriodroid.zgirlssdk.core

/**
 * The character sprite data of the game: `<char>.foit` (the index of every frame), `<char>.art` and `<char>.art-pt` (their pixels, as two index
 * planes per frame) and the palettes `<char>_<N>p.dds`.  A port of ZGirlsLoader's src/core/art.cpp (itself a port of tools/reference/sg_extract.py).
 *
 * Every frame belongs to one **section** - the same three the original extractor files them under:
 *   sprites   frames stored in the .art
 *   extras    frames stored in the .art-pt
 *   siluetas  .art frames with the silhouette tag (0xBA), e.g. the Skull Heart's spirit
 */
enum class ArtSection(val folder: String, val label: String) {
    SPRITES("sprites", "sprites (.art)"),
    EXTRAS("extras", "extras (.art-pt)"),
    SILHOUETTES("siluetas", "siluetas (tag 0xBA)"),
}

class ArtRecord(
    val fromArtPt: Boolean,
    val tag: Int,
    /** Size in 16x16 cells. */
    val w: Int,
    val h: Int,
    /** Cells actually stored. */
    val n: Int,
    /** Bit j (LSB first, row-major) set = cell j is stored. */
    val mask: ByteArray,
    /** Two u32 before the record in the .foit (probably the pivot; the meaning is not confirmed). */
    val a: Long,
    val b: Long,
    /** Offset of the 0x41 marker inside the .foit. */
    val foitOff: Int,
    /** Offset of the compressed data inside the .art / .art-pt. */
    val off: Int,
    val sizeNormal: Int,
    val sizeGrad: Int,
    val sizeBand: Int,
) {
    val pixelWidth: Int get() = w * 16
    val pixelHeight: Int get() = h * 16
    val silhouette: Boolean get() = (tag and 0x80) != 0
    /** Tag bit 6 (0x7A / 0xFA): only the even rows' tone bits are stored. */
    val flagged: Boolean get() = (tag and 0x40) != 0
    val compressedSize: Int get() = sizeNormal + sizeGrad + sizeBand
    val section: ArtSection get() = if (fromArtPt) ArtSection.EXTRAS else if (silhouette) ArtSection.SILHOUETTES else ArtSection.SPRITES
    val sourceFile: String get() = if (fromArtPt) ".art-pt" else ".art"
}

/** Two 8-bit planes of a frame: `band` = palette row (0 = outline layer), `grad` = bits 7..5 line darkening, bits 4..0 tone*2. */
class ArtPlanes(val width: Int, val height: Int, val band: ByteArray, val grad: ByteArray)

object Rle {
    /**
     * 00-7F: n+1 literals | 80-FC: repeat 1 byte (c&7F)+1 times | FD n V | FE u16be V | FF u24be V.
     * Decodes src[start, end) into out[0, expected) and succeeds only when the stream ends exactly at `end` and produces exactly `expected` bytes.
     */
    fun decodeExact(src: ByteArray, start: Int, end: Int, out: ByteArray, expected: Int): Boolean {
        if (end > src.size || start > end || expected > out.size) return false
        var i = start
        var o = 0
        while (i < end) {
            val c = src.u8(i)
            val len: Int
            val adv: Int
            if (c < 0x80) {
                len = c + 1
                adv = 2 + c
                if (i + adv > end || o + len > expected) return false
                System.arraycopy(src, i + 1, out, o, len)
                o += len
                i += adv
                continue
            }
            val v: Byte
            if (c < 0xFD) { len = (c and 0x7F) + 1; adv = 2; if (i + adv > end) return false; v = src[i + 1] }
            else if (c == 0xFD) { adv = 3; if (i + adv > end) return false; len = src.u8(i + 1); v = src[i + 2] }
            else if (c == 0xFE) { adv = 4; if (i + adv > end) return false; len = (src.u8(i + 1) shl 8) or src.u8(i + 2); v = src[i + 3] }
            else { adv = 5; if (i + adv > end) return false; len = (src.u8(i + 1) shl 16) or (src.u8(i + 2) shl 8) or src.u8(i + 3); v = src[i + 4] }
            if (o + len > expected) return false
            java.util.Arrays.fill(out, o, o + len, v)
            o += len
            i += adv
        }
        return i == end && o == expected
    }
}

/** One character's files in memory and the validated list of frames. */
class ArtFile(private val foit: ByteArray, private val art: ByteArray, private val artPt: ByteArray) {
    val records: List<ArtRecord> = scan()
    val hasArt: Boolean get() = art.isNotEmpty()
    val hasArtPt: Boolean get() = artPt.isNotEmpty()

    /** Fraction of the .art / .art-pt covered by valid frames (a sanity number: close to 1 = every frame was found). */
    fun coverage(artPtFile: Boolean): Double {
        val size = if (artPtFile) artPt.size else art.size
        if (size == 0) return 0.0
        var s = 0.0
        for (r in records) if (r.fromArtPt == artPtFile) s += r.compressedSize
        return s / size
    }

    fun count(section: ArtSection): Int = records.count { it.section == section }

    private fun scan(): List<ArtRecord> {
        val out = ArrayList<ArtRecord>()
        val nf = foit.size
        if (nf < 11) return out
        var scratch = ByteArray(0)
        var i = 10
        while (true) {
            var hit = -1
            for (k in i until nf) if (foit[k] == 0x41.toByte()) { hit = k; break }
            if (hit < 0) break
            i = hit
            var nxt = i + 1
            val pre = foit.u8(i - 2)
            if (foit.u8(i - 1) == 0 && (pre == 4 || pre == 5) && i + 10 <= nf) {
                val cells = foit.u16(i + 1)
                val w = foit.u16(i + 3)
                val h = foit.u16(i + 5)
                val n = foit.u16(i + 7)
                val tag = foit.u8(i + 9)
                if ((tag and 0x3F) == 0x3A && w != 0 && h != 0 && cells == w * h && n > 0 && n <= cells) {
                    val ml = (cells + 7) / 8
                    val e = i + 10 + ml
                    if (e + 16 <= nf) {
                        var pc = 0
                        for (m in 0 until ml) pc += Integer.bitCount(foit.u8(i + 10 + m))
                        if (pc == n) {
                            val off = foit.u32(e)
                            val a = foit.u32(e + 4)
                            val b = foit.u32(e + 8)
                            val c = foit.u32(e + 12)
                            val src = if (pre == 5) art else artPt
                            val p = n * 256
                            val total = off + a + b + c
                            if (src.isNotEmpty() && a != 0L && b != 0L && c != 0L && total <= src.size) {
                                if (scratch.size < p) scratch = ByteArray(p)
                                val o = off.toInt()
                                val ai = a.toInt()
                                val bi = b.toInt()
                                val ci = c.toInt()
                                val ok = Rle.decodeExact(src, o, o + ai, scratch, p) &&
                                    Rle.decodeExact(src, o + ai, o + ai + bi, scratch, p) &&
                                    Rle.decodeExact(src, o + ai + bi, o + ai + bi + ci, scratch, p)
                                if (ok) {
                                    out.add(ArtRecord(
                                        fromArtPt = pre != 5, tag = tag, w = w, h = h, n = n,
                                        mask = foit.copyOfRange(i + 10, i + 10 + ml),
                                        a = foit.u32(i - 10), b = foit.u32(i - 6), foitOff = i,
                                        off = o, sizeNormal = ai, sizeGrad = bi, sizeBand = ci,
                                    ))
                                    nxt = e + 16
                                }
                            }
                        }
                    }
                }
            }
            if (nxt >= nf) break
            i = nxt
        }
        return out
    }

    /** Decodes the two planes of frame `idx` and assembles the full frame (cells that are not stored stay 0). */
    fun decode(idx: Int): ArtPlanes {
        val r = records[idx]
        val src = if (r.fromArtPt) artPt else art
        val p = r.n * 256
        val grad = ByteArray(p)
        val band = ByteArray(p)
        val o = r.off
        if (!Rle.decodeExact(src, o + r.sizeNormal, o + r.sizeNormal + r.sizeGrad, grad, p)) throw SdkException("frame $idx: the tone plane does not decode")
        if (!Rle.decodeExact(src, o + r.sizeNormal + r.sizeGrad, o + r.compressedSize, band, p)) throw SdkException("frame $idx: the palette plane does not decode")
        if (r.flagged) interpolateOddToneRows(grad, r.n * 16)
        return placeCells(r.w, r.h, r.n, r.mask, grad, band)
    }

    companion object {
        /**
         * Tag bit 6 (0x7A / 0xFA frames): the encoder stored only the even rows' tone bits; rows 1,3,..,13 of every 16-row tile hold just the line level
         * (bits 7..5) and their tone is rebuilt as the average of the rows above and below.  `sw` = strip width in bytes (n*16).
         */
        fun interpolateOddToneRows(grad: ByteArray, sw: Int) {
            var y = 1
            while (y < 14) {
                for (x in 0 until sw) {
                    val up = grad.u8((y - 1) * sw + x) and 31
                    val dn = grad.u8((y + 1) * sw + x) and 31
                    grad[y * sw + x] = ((grad.u8(y * sw + x) and 0xE0) or ((up + dn) / 2)).toByte()
                }
                y += 2
            }
        }

        /** Assembles the `n` stored 16x16 cells (a strip n*16 wide, 16 rows) into full planes of (w*16) x (h*16) pixels. */
        fun placeCells(w: Int, h: Int, n: Int, mask: ByteArray, grad: ByteArray, band: ByteArray): ArtPlanes {
            val bw = w * 16
            val bh = h * 16
            val sw = n * 16
            val outBand = ByteArray(bw * bh)
            val outGrad = ByteArray(bw * bh)
            var k = 0
            for (j in 0 until w * h) {
                if ((j shr 3) >= mask.size) break
                if (((mask.u8(j shr 3) shr (j and 7)) and 1) == 0) continue
                if (k >= n) break
                val cy = j / w
                val cx = j % w
                val base = cy * 16 * bw + cx * 16
                val s0 = k * 16
                for (row in 0 until 16) {
                    System.arraycopy(band, row * sw + s0, outBand, base + row * bw, 16)
                    System.arraycopy(grad, row * sw + s0, outGrad, base + row * bw, 16)
                }
                k++
            }
            return ArtPlanes(bw, bh, outBand, outGrad)
        }
    }
}

/** A colour table: `bands` rows (one per palette row of the sprite) of `tones` colours.  The game's `<char>_<N>p.dds`. */
class Palette(val tones: Int, val bands: Int, val rgb: ByteArray, val alpha: ByteArray?) {
    fun at(band: Int, tone: Int): Int = (band * tones + tone) * 3

    companion object {
        /** Reads an uncompressed 32-bit palette .dds. */
        fun read(d: ByteArray): Palette {
            if (d.size < 128 || d.u32(0) != 0x20534444L) throw SdkException("not a DDS file")
            val h = d.u32(12)
            val w = d.u32(16)
            val flags = d.u32(80)
            val bits = d.u32(88)
            var rm = d.u32(92)
            var gm = d.u32(96)
            var bm = d.u32(100)
            val fourccSet = (0 until 4).any { d[84 + it] != 0.toByte() }
            if ((flags and 4L) != 0L && fourccSet) throw SdkException("compressed palette DDS is not supported")
            if (w == 0L || h == 0L || w > 16384 || h > 16384) throw SdkException("bad palette dimensions")
            if (128 + w * h * 4 > d.size) throw SdkException("palette pixel data is truncated")
            if (bits != 32L || !(rm != 0L && gm != 0L && bm != 0L)) { rm = 0xFF0000; gm = 0xFF00; bm = 0xFF }
            fun shift(m: Long): Int { var s = 0; while (((m shr s) and 1L) == 0L) s++; return s }
            val sr = shift(rm)
            val sg = shift(gm)
            val sb = shift(bm)
            val am = if (bits == 32L) d.u32(104) else 0L
            val sa = if (am != 0L) shift(am) else 0
            val wi = w.toInt()
            val hi = h.toInt()
            val rgb = ByteArray(wi * hi * 3)
            val alpha = if (am != 0L) ByteArray(wi * hi) else null
            for (y in 0 until hi) for (x in 0 until wi) {
                val p = d.u32(128 + (y * wi + x) * 4)
                val o = (y * wi + x) * 3
                rgb[o] = ((p and rm) shr sr).toByte()
                rgb[o + 1] = ((p and gm) shr sg).toByte()
                rgb[o + 2] = ((p and bm) shr sb).toByte()
                if (alpha != null) alpha[y * wi + x] = ((p and am) shr sa).toByte()
            }
            return Palette(wi, hi, rgb, alpha)
        }

        /** The stand-in sg_extract uses when no palette .dds is found (hues per band; for previews only). */
        fun fallback(): Palette {
            val rgb = ByteArray(32 * 16 * 3)
            for (b in 0 until 32) {
                val hue = (b * 0.137) % 1.0
                for (t in 0 until 16) {
                    val c = hsvToRgb(hue, if (b != 0) 0.55 else 0.0, 0.25 + 0.75 * t / 15)
                    val o = (b * 16 + t) * 3
                    rgb[o] = (255 * c[0]).toInt().toByte(); rgb[o + 1] = (255 * c[1]).toInt().toByte(); rgb[o + 2] = (255 * c[2]).toInt().toByte()
                }
            }
            return Palette(16, 32, rgb, null)
        }

        private fun hsvToRgb(h: Double, s: Double, v: Double): DoubleArray {
            if (s == 0.0) return doubleArrayOf(v, v, v)
            var i = (h * 6.0).toInt()
            val f = (h * 6.0) - i
            val p = v * (1.0 - s)
            val q = v * (1.0 - s * f)
            val t = v * (1.0 - s * (1.0 - f))
            i %= 6
            return when (i) {
                0 -> doubleArrayOf(v, t, p)
                1 -> doubleArrayOf(q, v, p)
                2 -> doubleArrayOf(p, v, t)
                3 -> doubleArrayOf(p, q, v)
                4 -> doubleArrayOf(t, p, v)
                else -> doubleArrayOf(v, p, q)
            }
        }
    }

    /** 256 bands x 4 channels (R,G,B,A) x 256 grad values, index ((band*4+ch)*256+g).  Band 0 = outline (black, alpha = line/7). */
    fun buildRgbaTables(): ByteArray {
        val t = ByteArray(256 * 4 * 256)
        fun set(band: Int, ch: Int, g: Int, v: Int) { t[(band * 4 + ch) * 256 + g] = v.toByte() }
        for (g in 0 until 256) set(0, 3, g, (255 * (g shr 5) + 3) / 7)
        val nb = minOf(bands, 256)
        val c = DoubleArray(3)
        for (b in 1 until nb) for (g in 0 until 256) {
            keyRgb(b, g, c)
            for (ch in 0 until 3) set(b, ch, g, minOf(255, (c[ch] + 0.5).toInt()))
            set(b, 3, g, 255)
        }
        val last = maxOf(nb, 1) - 1
        for (b in maxOf(nb, 1) until 256) System.arraycopy(t, last * 4 * 256, t, b * 4 * 256, 4 * 256)
        return t
    }

    /** Colour of (band, grad): tone interpolation, then line darkening (sg_extract.key_rgb). */
    fun keyRgb(band: Int, g: Int, out: DoubleArray) {
        val line = g shr 5
        val t = (g and 31) / 2.0
        var t0 = t.toInt()
        val fr = t - t0
        val t1 = minOf(t0 + 1, tones - 1)
        t0 = minOf(t0, tones - 1)
        val row = minOf(band, bands - 1)
        val k = 1 - line / 7.0
        val ia = at(row, t0)
        val ib = at(row, t1)
        for (c in 0 until 3) out[c] = (rgb.u8(ia + c) * (1 - fr) + rgb.u8(ib + c) * fr) * k
    }
}

object ArtRender {
    /** The RGBA picture of a frame with the tables of a palette (`Palette.buildRgbaTables`). */
    fun toRgba(pl: ArtPlanes, tables: ByteArray): RgbaImage {
        val n = pl.width * pl.height
        val out = ByteArray(n * 4)
        for (i in 0 until n) {
            val base = pl.band.u8(i) * 4 * 256
            val g = pl.grad.u8(i)
            out[i * 4] = tables[base + g]
            out[i * 4 + 1] = tables[base + 256 + g]
            out[i * 4 + 2] = tables[base + 512 + g]
            out[i * 4 + 3] = tables[base + 768 + g]
        }
        return RgbaImage(pl.width, pl.height, out)
    }
}

/** Which palette file belongs to which character (`<name>_<N>p.dds`; underscores and case do not matter: boss_marie_1p.dds serves "bossmarie"). */
object PaletteNames {
    fun norm(s: String) = s.lowercase().filter { it in 'a'..'z' || it in '0'..'9' }

    /** The label ("1p", "2p"...) when `fileName` is a palette of `character`, else null. */
    fun labelOf(fileName: String, character: String): String? {
        if (!fileName.lowercase().endsWith(".dds")) return null
        val stem = norm(fileName.substring(0, fileName.length - 4))
        val n = norm(character)
        if (!stem.startsWith(n)) return null
        val rest = stem.substring(n.length)
        val m = Regex("p?(\\d{1,2})p?").matchEntire(rest) ?: return null
        return m.groupValues[1].toInt().toString() + "p"
    }
}

/** The extraction itself: every frame of a character as a PNG in its section's folder, plus frames.csv (with the section of each frame). */
object ArtExtractor {
    /** The file name (without extension) of frame number `seq` of a section, e.g. "sprites/filia_0003". */
    fun frameName(character: String, section: ArtSection, seq: Int) = "${section.folder}/${character}_${seq.toString().padStart(4, '0')}"

    /** Frames in file order, each with its section and its number inside the section. */
    class Item(val record: ArtRecord, val index: Int, val section: ArtSection, val seq: Int) {
        fun name(character: String) = frameName(character, section, seq)
    }

    fun items(file: ArtFile): List<Item> {
        val seq = IntArray(ArtSection.entries.size)
        return file.records.mapIndexed { i, r -> Item(r, i, r.section, seq[r.section.ordinal]++) }
    }

    fun csv(character: String, items: List<Item>): String {
        val b = StringBuilder("frame,seccion,origen,tag,foit_off,ancho,alto,bloques,A,B\n")
        for (it in items) {
            val r = it.record
            b.append(it.name(character)).append(',').append(it.section.folder).append(',').append(r.sourceFile.removePrefix(".")).append(',')
                .append("0x%02X".format(r.tag)).append(',').append("0x%X".format(r.foitOff)).append(',')
                .append(r.pixelWidth).append(',').append(r.pixelHeight).append(',').append(r.n).append(',').append(r.a).append(',').append(r.b).append('\n')
        }
        return b.toString()
    }

    /** A short report: how many frames per section and how much of each data file they cover. */
    fun summary(character: String, file: ArtFile): String {
        val b = StringBuilder()
        b.append("$character: ${file.records.size} frames  (")
        b.append(ArtSection.entries.joinToString(" | ") { "${it.folder} ${file.count(it)}" }).append(")\n")
        b.append("  .art ${if (file.hasArt) "present" else "missing"}, covered %.1f%%   .art-pt ${if (file.hasArtPt) "present" else "missing"}, covered %.1f%%\n".format(file.coverage(false) * 100, file.coverage(true) * 100))
        return b.toString()
    }

    /**
     * Writes everything through `sink(path, bytes)`: `<character>/frames.csv` and `<character>/<label>/<section>/<character>_NNNN.png` for every palette
     * (the first one only when `allPalettes` is false).  `progress(done, total)` is called after each frame; return false from it to stop.
     */
    fun extract(
        character: String,
        file: ArtFile,
        palettes: List<Pair<String, Palette>>,
        allPalettes: Boolean,
        sink: (String, ByteArray) -> Unit,
        progress: (Int, Int) -> Boolean = { _, _ -> true },
    ): Int {
        if (file.records.isEmpty()) throw SdkException("no image records in the .foit (is it the right character's .foit?)")
        val pals = (if (palettes.isEmpty()) listOf("prueba" to Palette.fallback()) else palettes).let { if (allPalettes) it else it.take(1) }
        val its = items(file)
        sink("$character/frames.csv", csv(character, its).toByteArray(Charsets.UTF_8))
        val total = its.size * pals.size
        var done = 0
        for ((label, pal) in pals) {
            val tables = pal.buildRgbaTables()
            for (item in its) {
                val img = ArtRender.toRgba(file.decode(item.index), tables)
                sink("$character/$label/${item.name(character)}.png", Png.encode(img))
                done++
                if (!progress(done, total)) return done
            }
        }
        return done
    }
}
