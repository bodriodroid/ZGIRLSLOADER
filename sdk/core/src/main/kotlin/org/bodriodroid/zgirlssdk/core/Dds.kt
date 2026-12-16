package org.bodriodroid.zgirlssdk.core

/**
 * .dds, the texture format the game reads (stage backdrops, thumbnails, UI).
 *
 * Written here: DXT5 (4:1 with smooth alpha, what the game's own stage backgrounds are), DXT1 (8:1, colour only, alpha cut at 50%) and BGRA8
 * (uncompressed A8R8G8B8, for pixel art that block compression would smear).  Read here: those plus DXT3, RGBA8, BGR8, RGB565, L8, A8, i.e. everything
 * the game's reader (src/core/dds.cpp) understands.
 *
 * The encoder is a port of the C++ reference that was checked against the game's own decoder (PSNR about 40 dB on a gradient test picture); its
 * output is compared byte for byte with files written by that reference (see DdsTest).  Block compression is an endpoint fit along the block's
 * principal colour axis, refined once by least squares: fast and a few dB under an offline compressor - fine for a backdrop.
 */
enum class DdsFormat(val label: String) {
    UNKNOWN("unknown"), DXT1("DXT1"), DXT3("DXT3"), DXT5("DXT5"), BGRA8("BGRA8"), RGBA8("RGBA8"), BGR8("BGR8"), RGB565("RGB565"), L8("L8"), A8("A8");

    /** Formats the writer produces. */
    val writable: Boolean get() = this == DXT1 || this == DXT5 || this == BGRA8

    companion object {
        fun parse(s: String): DdsFormat? = entries.firstOrNull { it != UNKNOWN && it.label.equals(s, ignoreCase = true) }
    }
}

class DdsInfo(val width: Int, val height: Int, val mipLevels: Int, val format: DdsFormat, val cubeMap: Boolean) {
    override fun toString() = "${width}x$height ${format.label}, $mipLevels mip level(s)"
}

object Dds {
    private const val MAGIC = 0x20534444L
    private const val MAX_SIDE = 16384

    fun mipCount(w: Int, h: Int, mipmaps: Boolean): Int {
        if (!mipmaps) return 1
        var n = 1
        var m = maxOf(w, h)
        while (m > 1) { m = m shr 1; n++ }
        return n
    }

    // ------------------------------------------------------------------------------------------------ reading

    private fun fourccFormat(cc: Long): DdsFormat = when (cc) {
        0x31545844L -> DdsFormat.DXT1
        0x33545844L, 0x32545844L -> DdsFormat.DXT3   // DXT2 = DXT3 with premultiplied alpha
        0x35545844L, 0x34545844L -> DdsFormat.DXT5   // DXT4 = DXT5 with premultiplied alpha
        else -> DdsFormat.UNKNOWN
    }

    private fun blockBytes(f: DdsFormat) = if (f == DdsFormat.DXT1) 8 else 16

    private fun levelSize(f: DdsFormat, w: Int, h: Int): Long {
        if (f == DdsFormat.DXT1 || f == DdsFormat.DXT3 || f == DdsFormat.DXT5) return ((w + 3) / 4).toLong() * ((h + 3) / 4) * blockBytes(f)
        val bits = when (f) { DdsFormat.RGB565 -> 16; DdsFormat.BGR8 -> 24; DdsFormat.L8, DdsFormat.A8 -> 8; else -> 32 }
        return ((w.toLong() * bits + 7) / 8) * h
    }

    /** Parses the 128-byte header (no pixel data touched). */
    fun header(d: ByteArray): DdsInfo {
        if (d.size < 128) throw SdkException("not a DDS file (too small)")
        if (d.u32(0) != MAGIC) throw SdkException("not a DDS file (bad magic)")
        if (d.u32(4) != 124L) throw SdkException("bad DDS header size")
        val h = d.u32(12)
        val w = d.u32(16)
        val mips = d.u32(28)
        val caps = d.u32(108)
        val caps2 = d.u32(112)
        val pfFlags = d.u32(80)
        val fourcc = d.u32(84)
        val bpp = d.u32(88)
        val rMask = d.u32(92)
        if (w == 0L || h == 0L) throw SdkException("empty image")
        if (w > MAX_SIDE || h > MAX_SIDE) throw SdkException("picture larger than $MAX_SIDE pixels")
        val levels = if ((caps and 0x400000L) != 0L && (caps and 0x8L) != 0L && mips != 0L) mips.toInt() else 1
        val cube = (caps2 and 0x200L) != 0L
        val fmt: DdsFormat = when {
            (pfFlags and 0x4L) != 0L -> fourccFormat(fourcc).also { if (it == DdsFormat.UNKNOWN) throw SdkException("unsupported fourcc") }
            (pfFlags and 0x20000L) != 0L -> { if (bpp != 8L && bpp != 16L) throw SdkException("unsupported luminance layout"); DdsFormat.L8 }
            (pfFlags and 0x2L) != 0L || ((pfFlags and 0x1L) != 0L && (pfFlags and 0x40L) == 0L) -> {
                if (bpp != 8L) throw SdkException("unsupported alpha-only layout"); DdsFormat.A8
            }
            (pfFlags and 0x40L) != 0L -> when (bpp) {
                32L -> if (rMask == 0xFFL) DdsFormat.RGBA8 else DdsFormat.BGRA8
                24L -> DdsFormat.BGR8
                16L -> DdsFormat.RGB565
                else -> throw SdkException("unsupported RGB bit count")
            }
            else -> throw SdkException("unknown pixel format")
        }
        return DdsInfo(w.toInt(), h.toInt(), levels, fmt, cube)
    }

    private fun unpack565(v: Int, out: IntArray) {
        var r = (v shr 8) and 0xF8
        var g = (v shr 3) and 0xFC
        var b = (v shl 3) and 0xF8
        r = r or (r shr 5)
        g = g or (g shr 6)
        b = b or (b shr 5)
        out[0] = r; out[1] = g; out[2] = b
    }

    /**
     * Decodes one mip level to RGBA8.  `maxSize` > 0 picks the smallest level whose larger side is still >= maxSize (cheap preview of a 3750x2000
     * backdrop); 0 = the full-size level.
     */
    fun decode(d: ByteArray, maxSize: Int = 0): RgbaImage {
        val info = header(d)
        var lw = info.width
        var lh = info.height
        var offset = 128L
        var l = 1
        while (l < info.mipLevels && maxSize > 0) {
            val w = maxOf(1, info.width shr l)
            val h = maxOf(1, info.height shr l)
            if (maxOf(w, h) < maxSize) break
            offset += levelSize(info.format, lw, lh)
            lw = w; lh = h
            l++
        }
        val need = levelSize(info.format, lw, lh)
        if (offset + need > d.size) throw SdkException("file is truncated")
        val out = ByteArray(lw * lh * 4)
        val base = offset.toInt()
        when (info.format) {
            DdsFormat.DXT1, DdsFormat.DXT3, DdsFormat.DXT5 -> {
                val bw = (lw + 3) / 4
                val bh = (lh + 3) / 4
                val step = blockBytes(info.format)
                for (by in 0 until bh) for (bx in 0 until bw) decodeBlock(d, base + (by * bw + bx) * step, info.format, out, lw, lh, bx * 4, by * 4)
            }
            else -> decodeUncompressed(d, base, info.format, out, lw, lh)
        }
        return RgbaImage(lw, lh, out)
    }

    private fun decodeBlock(s: ByteArray, o: Int, fmt: DdsFormat, dst: ByteArray, dw: Int, dh: Int, bx: Int, by: Int) {
        val off = if (fmt == DdsFormat.DXT1) 0 else 8
        val c0 = s.u16(o + off)
        val c1 = s.u16(o + off + 2)
        val pal = Array(4) { IntArray(4) }
        unpack565(c0, pal[0]); unpack565(c1, pal[1])
        val alphaBlocks = fmt == DdsFormat.DXT3 || fmt == DdsFormat.DXT5
        val threeColour = !alphaBlocks && c0 <= c1
        for (i in 0 until 3) {
            // 3-colour block: the third colour is the midpoint and the fourth is transparent black (S3TC spec)
            pal[2][i] = if (threeColour) (pal[0][i] + pal[1][i]) / 2 else (pal[0][i] * 2 + pal[1][i]) / 3
            pal[3][i] = if (threeColour) 0 else (pal[0][i] + pal[1][i] * 2) / 3
        }
        pal[0][3] = 255; pal[1][3] = 255; pal[2][3] = 255
        pal[3][3] = if (threeColour) 0 else 255
        var idx = 0L
        for (i in 0 until 4) idx = idx or (s.u8(o + off + 4 + i).toLong() shl (8 * i))

        var alpha = 0L
        val aPal = IntArray(8)
        if (fmt == DdsFormat.DXT5) {
            aPal[0] = s.u8(o); aPal[1] = s.u8(o + 1)
            if (aPal[0] > aPal[1]) {
                for (i in 0 until 6) aPal[2 + i] = ((6 - i) * aPal[0] + (i + 1) * aPal[1]) / 7
            } else {
                for (i in 0 until 4) aPal[2 + i] = ((4 - i) * aPal[0] + (i + 1) * aPal[1]) / 5
                aPal[6] = 0; aPal[7] = 255
            }
            for (i in 0 until 6) alpha = alpha or (s.u8(o + 2 + i).toLong() shl (8 * i))
        }
        for (y in 0 until 4) for (x in 0 until 4) {
            val px = bx + x
            val py = by + y
            if (px >= dw || py >= dh) continue
            val p = (py * dw + px) * 4
            val sel = ((idx shr (2 * (y * 4 + x))) and 3L).toInt()
            dst[p] = pal[sel][0].toByte(); dst[p + 1] = pal[sel][1].toByte(); dst[p + 2] = pal[sel][2].toByte()
            dst[p + 3] = when (fmt) {
                DdsFormat.DXT1 -> pal[sel][3].toByte()
                DdsFormat.DXT5 -> aPal[((alpha shr (3 * (y * 4 + x))) and 7L).toInt()].toByte()
                else -> {   // DXT3: one 4-bit value per pixel
                    val nib = y * 4 + x
                    val b = s.u8(o + nib / 2)
                    (((if (nib and 1 != 0) b shr 4 else b and 0xF)) * 17).toByte()
                }
            }
        }
    }

    private fun decodeUncompressed(s: ByteArray, base: Int, fmt: DdsFormat, dst: ByteArray, w: Int, h: Int) {
        val tmp = IntArray(3)
        for (y in 0 until h) for (x in 0 until w) {
            val d = (y * w + x) * 4
            when (fmt) {
                DdsFormat.BGRA8 -> { val p = base + (y * w + x) * 4; dst[d] = s[p + 2]; dst[d + 1] = s[p + 1]; dst[d + 2] = s[p]; dst[d + 3] = s[p + 3] }
                DdsFormat.RGBA8 -> { val p = base + (y * w + x) * 4; dst[d] = s[p]; dst[d + 1] = s[p + 1]; dst[d + 2] = s[p + 2]; dst[d + 3] = s[p + 3] }
                DdsFormat.BGR8 -> { val p = base + (y * w + x) * 3; dst[d] = s[p + 2]; dst[d + 1] = s[p + 1]; dst[d + 2] = s[p]; dst[d + 3] = -1 }
                DdsFormat.RGB565 -> {
                    unpack565(s.u16(base + (y * w + x) * 2), tmp)
                    dst[d] = tmp[0].toByte(); dst[d + 1] = tmp[1].toByte(); dst[d + 2] = tmp[2].toByte(); dst[d + 3] = -1
                }
                DdsFormat.L8 -> { val v = s[base + y * w + x]; dst[d] = v; dst[d + 1] = v; dst[d + 2] = v; dst[d + 3] = -1 }
                DdsFormat.A8 -> { dst[d] = -1; dst[d + 1] = -1; dst[d + 2] = -1; dst[d + 3] = s[base + y * w + x] }
                else -> {}
            }
        }
    }

    // ------------------------------------------------------------------------------------------------ writing

    /** One whole .dds file: magic, 124-byte header, the levels largest first (each the box filter of the previous). */
    fun encode(img: RgbaImage, format: DdsFormat = DdsFormat.DXT5, mipmaps: Boolean = true): ByteArray {
        if (!format.writable) throw SdkException("format must be DXT1, DXT5 or BGRA8")
        if (img.width > MAX_SIDE || img.height > MAX_SIDE) throw SdkException("picture larger than $MAX_SIDE pixels")
        val w = img.width
        val h = img.height
        val levels = mipCount(w, h, mipmaps)
        val compressed = format != DdsFormat.BGRA8
        var total = 128L
        run { var cw = w; var ch = h; for (l in 0 until levels) { total += levelSize(format, cw, ch); cw = maxOf(1, cw / 2); ch = maxOf(1, ch / 2) } }
        if (total > Int.MAX_VALUE - 16) throw SdkException("the result would be larger than 2 GB")
        val out = ByteArray(total.toInt())
        var pos = 0
        fun put32(v: Long) { for (i in 0 until 4) out[pos++] = (v shr (8 * i)).toByte() }

        put32(MAGIC)
        put32(124)
        put32(0x1L or 0x2L or 0x4L or 0x1000L or (if (levels > 1) 0x20000L else 0L) or (if (compressed) 0x80000L else 0x8L))
        put32(h.toLong())
        put32(w.toLong())
        put32(if (compressed) levelSize(format, w, h) else w.toLong() * 4)
        put32(0)
        put32(if (levels > 1) levels.toLong() else 0L)
        for (i in 0 until 11) put32(0)
        put32(32)
        if (compressed) {
            put32(0x4)
            put32(if (format == DdsFormat.DXT1) 0x31545844L else 0x35545844L)
            for (i in 0 until 5) put32(0)
        } else {
            put32(0x41); put32(0); put32(32)
            put32(0x00FF0000L); put32(0x0000FF00L); put32(0x000000FFL); put32(0xFF000000L)
        }
        put32(0x1000L or (if (levels > 1) (0x8L or 0x400000L) else 0L))
        for (i in 0 until 4) put32(0)
        check(pos == 128)

        var cur = img.data
        var cw = w
        var ch = h
        val enc = BlockEncoder()
        for (l in 0 until levels) {
            pos = enc.encodeLevel(cur, cw, ch, format, out, pos)
            if (l + 1 < levels) {
                val nw = maxOf(1, cw / 2)
                val nh = maxOf(1, ch / 2)
                cur = Resample.box(cur, cw, ch, nw, nh)
                cw = nw; ch = nh
            }
        }
        check(pos == out.size)
        return out
    }

    /** `encode` for a picture that is not yet the right size: made `outW` x `outH` first (see FitMode). */
    fun encode(img: RgbaImage, format: DdsFormat, mipmaps: Boolean, outW: Int, outH: Int, fit: FitMode): ByteArray =
        encode(Resample.fit(img, outW, outH, fit), format, mipmaps)
}

/** The block compressor (a port of the validated C++ one; same operation order so the output is bit-identical). */
internal class BlockEncoder {
    private val px = IntArray(64)        // one 4x4 block, RGBA
    private val idx = IntArray(16)
    private val ep = arrayOf(IntArray(3), IntArray(3))
    private val e0 = IntArray(3)
    private val e1 = IntArray(3)
    private val pal = Array(4) { IntArray(3) }

    private fun clampi(v: Int, lo: Int, hi: Int) = if (v < lo) lo else if (v > hi) hi else v
    private fun pack565(c: IntArray) = ((c[0] shr 3) shl 11) or ((c[1] shr 2) shl 5) or (c[2] shr 3)
    private fun unpack565(v: Int, c: IntArray) {
        var r = (v shr 8) and 0xF8
        var g = (v shr 3) and 0xFC
        var b = (v shl 3) and 0xF8
        r = r or (r shr 5); g = g or (g shr 6); b = b or (b shr 5)
        c[0] = r; c[1] = g; c[2] = b
    }

    private fun fetch(rgba: ByteArray, w: Int, h: Int, bx: Int, by: Int) {
        for (y in 0 until 4) for (x in 0 until 4) {
            val sx = minOf(w - 1, bx * 4 + x)
            val sy = minOf(h - 1, by * 4 + y)
            val s = (sy * w + sx) * 4
            val d = (y * 4 + x) * 4
            px[d] = rgba.u8(s); px[d + 1] = rgba.u8(s + 1); px[d + 2] = rgba.u8(s + 2); px[d + 3] = rgba.u8(s + 3)
        }
    }

    private fun swapEnds() { val t = ep[0]; ep[0] = ep[1]; ep[1] = t }

    /** Colour half of a block (8 bytes) at out[o].  `punch` = DXT1 with transparent pixels: the 3-colour mode, index 3 = transparent black. */
    private fun encodeColour(punch: Boolean, out: ByteArray, o: Int) {
        var n = 0
        val mean = doubleArrayOf(0.0, 0.0, 0.0)
        for (i in 0 until 16) {
            if (punch && px[i * 4 + 3] < 128) continue
            for (c in 0 until 3) mean[c] += px[i * 4 + c].toDouble()
            n++
        }
        if (n == 0) {   // fully transparent: any colours, every index "transparent"
            out[o] = 0; out[o + 1] = 0; out[o + 2] = 0; out[o + 3] = 0
            out[o + 4] = -1; out[o + 5] = -1; out[o + 6] = -1; out[o + 7] = -1
            return
        }
        for (c in 0 until 3) mean[c] /= n

        val cov = DoubleArray(6)
        for (i in 0 until 16) {
            if (punch && px[i * 4 + 3] < 128) continue
            val d0 = px[i * 4] - mean[0]
            val d1 = px[i * 4 + 1] - mean[1]
            val d2 = px[i * 4 + 2] - mean[2]
            cov[0] += d0 * d0; cov[1] += d0 * d1; cov[2] += d0 * d2
            cov[3] += d1 * d1; cov[4] += d1 * d2; cov[5] += d2 * d2
        }
        val axis = doubleArrayOf(1.0, 1.0, 1.0)
        for (it in 0 until 8) {
            val x = cov[0] * axis[0] + cov[1] * axis[1] + cov[2] * axis[2]
            val y = cov[1] * axis[0] + cov[3] * axis[1] + cov[4] * axis[2]
            val z = cov[2] * axis[0] + cov[4] * axis[1] + cov[5] * axis[2]
            val len = Math.sqrt(x * x + y * y + z * z)
            if (len < 1e-9) break
            axis[0] = x / len; axis[1] = y / len; axis[2] = z / len
        }
        var tMin = 1e9
        var tMax = -1e9
        for (i in 0 until 16) {
            if (punch && px[i * 4 + 3] < 128) continue
            val t = (px[i * 4] - mean[0]) * axis[0] + (px[i * 4 + 1] - mean[1]) * axis[1] + (px[i * 4 + 2] - mean[2]) * axis[2]
            tMin = minOf(tMin, t)
            tMax = maxOf(tMax, t)
        }
        val inset = (tMax - tMin) / 16.0
        tMin += inset
        tMax -= inset
        for (c in 0 until 3) {
            ep[0][c] = clampi(Math.round(mean[c] + axis[c] * tMax).toInt(), 0, 255)
            ep[1][c] = clampi(Math.round(mean[c] + axis[c] * tMin).toInt(), 0, 255)
        }

        var c0 = 0
        var c1 = 0
        for (round in 0 until 2) {
            c0 = pack565(ep[0])
            c1 = pack565(ep[1])
            if (!punch) {   // 4-colour mode needs c0 > c1
                if (c0 < c1) { val t = c0; c0 = c1; c1 = t; swapEnds() }
            } else if (c0 > c1) {   // 3-colour mode needs c0 <= c1
                val t = c0; c0 = c1; c1 = t; swapEnds()
            }
            unpack565(c0, e0)
            unpack565(c1, e1)
            for (c in 0 until 3) {
                pal[0][c] = e0[c]
                pal[1][c] = e1[c]
                if (!punch) {
                    pal[2][c] = (2 * e0[c] + e1[c]) / 3
                    pal[3][c] = (e0[c] + 2 * e1[c]) / 3
                } else {
                    pal[2][c] = (e0[c] + e1[c]) / 2
                    pal[3][c] = 0
                }
            }
            val colours = if (punch) 3 else 4
            for (i in 0 until 16) {
                if (punch && px[i * 4 + 3] < 128) { idx[i] = 3; continue }
                var best = 0
                var bestD = 1 shl 30
                for (k in 0 until colours) {
                    val dr = px[i * 4] - pal[k][0]
                    val dg = px[i * 4 + 1] - pal[k][1]
                    val db = px[i * 4 + 2] - pal[k][2]
                    val d = dr * dr + dg * dg + db * db
                    if (d < bestD) { bestD = d; best = k }
                }
                idx[i] = best
            }
            if (round == 1 || c0 == c1) break
            if (punch) break   // (the 3-colour mode keeps the fitted endpoints)
            // one least-squares refinement of the endpoints for the chosen indices: pixel = a*E0 + b*E1 with the weights the indices stand for
            var aa = 0.0
            var ab = 0.0
            var bb = 0.0
            val ra = DoubleArray(3)
            val rb = DoubleArray(3)
            for (i in 0 until 16) {
                val a = W0[idx[i]]
                val bw = 1.0 - a
                aa += a * a
                ab += a * bw
                bb += bw * bw
                for (c in 0 until 3) {
                    ra[c] += a * px[i * 4 + c]
                    rb[c] += bw * px[i * 4 + c]
                }
            }
            val det = aa * bb - ab * ab
            if (Math.abs(det) < 1e-6) break
            for (c in 0 until 3) {
                ep[0][c] = clampi(Math.round((ra[c] * bb - rb[c] * ab) / det).toInt(), 0, 255)
                ep[1][c] = clampi(Math.round((rb[c] * aa - ra[c] * ab) / det).toInt(), 0, 255)
            }
        }
        if (c0 == c1 && !punch) for (i in 0 until 16) idx[i] = 0   // a flat block: equal endpoints make the decoder use the 3-colour layout
        out[o] = c0.toByte(); out[o + 1] = (c0 shr 8).toByte()
        out[o + 2] = c1.toByte(); out[o + 3] = (c1 shr 8).toByte()
        var bits = 0L
        for (i in 0 until 16) bits = bits or ((idx[i] and 3).toLong() shl (2 * i))
        for (i in 0 until 4) out[o + 4 + i] = (bits shr (8 * i)).toByte()
    }

    /** Alpha half of a DXT5 block (8 bytes): two endpoints and sixteen 3-bit indices into the 8-step ramp. */
    private fun encodeAlpha(out: ByteArray, o: Int) {
        var lo = 255
        var hi = 0
        for (i in 0 until 16) { lo = minOf(lo, px[i * 4 + 3]); hi = maxOf(hi, px[i * 4 + 3]) }
        val a0 = hi
        val a1 = lo   // a0 > a1: the 8-value mode
        val ramp = IntArray(8)
        ramp[0] = a0; ramp[1] = a1
        for (k in 1..6) ramp[1 + k] = ((7 - k) * a0 + k * a1) / 7
        var bits = 0L
        for (i in 0 until 16) {
            var best = 0
            var bestD = 1 shl 30
            if (a0 != a1) {
                for (k in 0 until 8) {
                    val d = Math.abs(px[i * 4 + 3] - ramp[k])
                    if (d < bestD) { bestD = d; best = k }
                }
            }
            bits = bits or (best.toLong() shl (3 * i))
        }
        out[o] = a0.toByte(); out[o + 1] = a1.toByte()
        for (i in 0 until 6) out[o + 2 + i] = (bits shr (8 * i)).toByte()
    }

    /** Encodes one level into out[pos..] and returns the new position. */
    fun encodeLevel(rgba: ByteArray, w: Int, h: Int, fmt: DdsFormat, out: ByteArray, start: Int): Int {
        var pos = start
        if (fmt == DdsFormat.BGRA8) {
            for (i in 0 until w * h) {
                out[pos] = rgba[i * 4 + 2]; out[pos + 1] = rgba[i * 4 + 1]; out[pos + 2] = rgba[i * 4]; out[pos + 3] = rgba[i * 4 + 3]
                pos += 4
            }
            return pos
        }
        val bw = (w + 3) / 4
        val bh = (h + 3) / 4
        var anyClear = false   // DXT1: only a picture with see-through pixels needs the punch-through blocks
        if (fmt == DdsFormat.DXT1) {
            var i = 0
            while (i < w * h && !anyClear) { anyClear = rgba.u8(i * 4 + 3) < 128; i++ }
        }
        for (by in 0 until bh) for (bx in 0 until bw) {
            fetch(rgba, w, h, bx, by)
            if (fmt == DdsFormat.DXT5) {
                encodeAlpha(out, pos)
                encodeColour(false, out, pos + 8)
                pos += 16
            } else {
                var clear = false
                if (anyClear) for (i in 0 until 16) if (px[i * 4 + 3] < 128) { clear = true; break }
                encodeColour(clear, out, pos)
                pos += 8
            }
        }
        return pos
    }

    private companion object {
        val W0 = doubleArrayOf(1.0, 0.0, 2.0 / 3.0, 1.0 / 3.0)
    }
}
