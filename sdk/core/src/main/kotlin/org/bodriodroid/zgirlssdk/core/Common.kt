package org.bodriodroid.zgirlssdk.core

/** Every error the SDK reports to the person (bad picture, bad id, truncated file...) is one of these: the message is what the UI shows. */
class SdkException(message: String) : Exception(message)

internal fun ByteArray.u8(i: Int): Int = this[i].toInt() and 0xFF
internal fun ByteArray.u16(i: Int): Int = u8(i) or (u8(i + 1) shl 8)
/** Little-endian u32 as a Long (the masks and magic numbers of a .dds header do not fit a signed Int). */
internal fun ByteArray.u32(i: Int): Long = (u8(i).toLong()) or (u8(i + 1).toLong() shl 8) or (u8(i + 2).toLong() shl 16) or (u8(i + 3).toLong() shl 24)

/** Straight (non-premultiplied) RGBA8, top-down rows: the one picture shape every part of the SDK speaks. */
class RgbaImage(val width: Int, val height: Int, val data: ByteArray) {
    init {
        require(width > 0 && height > 0) { "empty picture" }
        require(data.size == width * height * 4) { "RGBA data size does not match ${width}x$height" }
    }

    fun r(x: Int, y: Int) = data.u8((y * width + x) * 4)
    fun g(x: Int, y: Int) = data.u8((y * width + x) * 4 + 1)
    fun b(x: Int, y: Int) = data.u8((y * width + x) * 4 + 2)
    fun a(x: Int, y: Int) = data.u8((y * width + x) * 4 + 3)

    companion object {
        /** A picture from Android-style packed ARGB ints (Bitmap.getPixels) or java.awt.image.BufferedImage.getRGB. */
        fun fromArgb(width: Int, height: Int, argb: IntArray): RgbaImage {
            val out = ByteArray(width * height * 4)
            for (i in 0 until width * height) {
                val p = argb[i]
                out[i * 4] = (p shr 16).toByte()
                out[i * 4 + 1] = (p shr 8).toByte()
                out[i * 4 + 2] = p.toByte()
                out[i * 4 + 3] = (p ushr 24).toByte()
            }
            return RgbaImage(width, height, out)
        }
    }

    /** The other direction: packed ARGB ints (Bitmap.setPixels / BufferedImage.setRGB). */
    fun toArgb(): IntArray {
        val out = IntArray(width * height)
        for (i in out.indices) {
            out[i] = (data.u8(i * 4 + 3) shl 24) or (data.u8(i * 4) shl 16) or (data.u8(i * 4 + 1) shl 8) or data.u8(i * 4 + 2)
        }
        return out
    }
}

/** How a picture of another shape is made to fit a stage backdrop. */
enum class FitMode(val label: String) {
    /** Stretch to the exact size (aspect ratio changes). */
    STRETCH("stretch"),
    /** Scale until it covers the whole size and cut what hangs over (nothing empty, edges lost). */
    COVER("cover"),
    /** Scale until it fits inside and fill the rest with transparent pixels (nothing lost, bars). */
    CONTAIN("contain");

    companion object {
        fun parse(s: String): FitMode? = entries.firstOrNull { it.label.equals(s, ignoreCase = true) }
    }
}

object Resample {
    /** Box filter, integer maths: the same one the game's own reader uses to make previews (core/dds.cpp resampleRgba), so mips match. */
    fun box(src: ByteArray, w: Int, h: Int, nw: Int, nh: Int): ByteArray {
        if (nw <= 0 || nh <= 0 || w <= 0 || h <= 0) return ByteArray(0)
        if (nw == w && nh == h) return src.copyOf()
        val out = ByteArray(nw * nh * 4)
        for (y in 0 until nh) {
            val y0 = y * h / nh
            val y1 = maxOf(y0 + 1, (y + 1) * h / nh)
            for (x in 0 until nw) {
                val x0 = x * w / nw
                val x1 = maxOf(x0 + 1, (x + 1) * w / nw)
                var s0 = 0L; var s1 = 0L; var s2 = 0L; var s3 = 0L
                var n = 0L
                for (yy in y0 until y1) {
                    var p = (yy * w + x0) * 4
                    for (xx in x0 until x1) {
                        s0 += src.u8(p); s1 += src.u8(p + 1); s2 += src.u8(p + 2); s3 += src.u8(p + 3)
                        p += 4
                        n++
                    }
                }
                val d = (y * nw + x) * 4
                val div = maxOf(1L, n)
                out[d] = (s0 / div).toByte(); out[d + 1] = (s1 / div).toByte(); out[d + 2] = (s2 / div).toByte(); out[d + 3] = (s3 / div).toByte()
            }
        }
        return out
    }

    /** Box filter to shrink, bilinear to grow (the box filter alone only works for shrinking). */
    fun resize(src: ByteArray, w: Int, h: Int, nw: Int, nh: Int): ByteArray {
        if (nw <= 0 || nh <= 0 || w <= 0 || h <= 0) return ByteArray(0)
        if (nw == w && nh == h) return src.copyOf()
        if (nw <= w && nh <= h) return box(src, w, h, nw, nh)
        var cur = src
        var sw = w
        var sh = h
        if (nw < w || nh < h) {   // shrinking along one axis, growing along the other: shrink first so nothing aliases
            sw = minOf(nw, w); sh = minOf(nh, h)
            cur = box(src, w, h, sw, sh)
        }
        val out = ByteArray(nw * nh * 4)
        for (y in 0 until nh) {
            val fy = maxOf(0.0, (y + 0.5) * sh / nh - 0.5)
            val y0 = minOf(sh - 1, fy.toInt())
            val y1 = minOf(sh - 1, y0 + 1)
            val ty = fy - y0
            for (x in 0 until nw) {
                val fx = maxOf(0.0, (x + 0.5) * sw / nw - 0.5)
                val x0 = minOf(sw - 1, fx.toInt())
                val x1 = minOf(sw - 1, x0 + 1)
                val tx = fx - x0
                for (c in 0 until 4) {
                    val top = cur.u8((y0 * sw + x0) * 4 + c) * (1 - tx) + cur.u8((y0 * sw + x1) * 4 + c) * tx
                    val bot = cur.u8((y1 * sw + x0) * 4 + c) * (1 - tx) + cur.u8((y1 * sw + x1) * 4 + c) * tx
                    val v = Math.round(top * (1 - ty) + bot * ty).toInt()
                    out[(y * nw + x) * 4 + c] = (if (v < 0) 0 else if (v > 255) 255 else v).toByte()
                }
            }
        }
        return out
    }

    fun resize(img: RgbaImage, nw: Int, nh: Int): RgbaImage = RgbaImage(nw, nh, resize(img.data, img.width, img.height, nw, nh))

    /** The picture made exactly `outW` x `outH`: stretched, covered (centre crop) or contained (transparent bars). */
    fun fit(img: RgbaImage, outW: Int, outH: Int, mode: FitMode): RgbaImage {
        if (img.width == outW && img.height == outH) return img
        if (mode == FitMode.STRETCH) return resize(img, outW, outH)
        val sx = outW.toDouble() / img.width
        val sy = outH.toDouble() / img.height
        val s = if (mode == FitMode.COVER) maxOf(sx, sy) else minOf(sx, sy)
        val sw = maxOf(1, Math.round(img.width * s).toInt())
        val sh = maxOf(1, Math.round(img.height * s).toInt())
        val scaled = resize(img, sw, sh)
        val out = ByteArray(outW * outH * 4)   // transparent black
        for (y in 0 until outH) {
            val srcY = y - (outH - sh) / 2
            if (srcY < 0 || srcY >= sh) continue
            for (x in 0 until outW) {
                val srcX = x - (outW - sw) / 2
                if (srcX < 0 || srcX >= sw) continue
                System.arraycopy(scaled.data, (srcY * sw + srcX) * 4, out, (y * outW + x) * 4, 4)
            }
        }
        return RgbaImage(outW, outH, out)
    }
}
