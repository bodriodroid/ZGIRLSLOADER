package org.bodriodroid.zgirlssdk.core

/** Truevision TGA, a format neither ImageIO nor Android read: uncompressed and RLE true-colour (16/24/32 bit) and grey (8 bit); written as 32-bit. */
object Tga {
    /** A plausible TGA header (the format has no magic number, so the extension is the other half of the test). */
    fun looksLikeTga(d: ByteArray): Boolean {
        if (d.size < 18) return false
        val cmType = d.u8(1)
        val type = d.u8(2)
        val bpp = d.u8(16)
        val w = d.u16(12)
        val h = d.u16(14)
        return cmType == 0 && type in intArrayOf(2, 3, 10, 11) && bpp in intArrayOf(8, 16, 24, 32) && w > 0 && h > 0
    }

    fun decode(d: ByteArray): RgbaImage {
        if (!looksLikeTga(d)) throw SdkException("not a supported TGA (true-colour or grey, 8/16/24/32 bit, no colour map)")
        val idLen = d.u8(0)
        val type = d.u8(2)
        val w = d.u16(12)
        val h = d.u16(14)
        val bpp = d.u8(16)
        val desc = d.u8(17)
        val bytes = bpp / 8
        val rle = type >= 9
        if (w.toLong() * h > 64L * 1024 * 1024) throw SdkException("TGA larger than 64 megapixels")
        val raw = ByteArray(w * h * bytes)
        var pos = 18 + idLen
        if (!rle) {
            if (pos + raw.size > d.size) throw SdkException("the TGA is truncated")
            System.arraycopy(d, pos, raw, 0, raw.size)
        } else {
            var o = 0
            while (o < raw.size) {
                if (pos >= d.size) throw SdkException("the TGA is truncated")
                val head = d.u8(pos++)
                val count = (head and 0x7F) + 1
                if (o + count * bytes > raw.size) throw SdkException("the TGA's RLE data does not fit the picture")
                if (head and 0x80 != 0) {
                    if (pos + bytes > d.size) throw SdkException("the TGA is truncated")
                    for (i in 0 until count) { System.arraycopy(d, pos, raw, o, bytes); o += bytes }
                    pos += bytes
                } else {
                    if (pos + count * bytes > d.size) throw SdkException("the TGA is truncated")
                    System.arraycopy(d, pos, raw, o, count * bytes)
                    o += count * bytes
                    pos += count * bytes
                }
            }
        }
        val topDown = (desc and 0x20) != 0
        val rightToLeft = (desc and 0x10) != 0
        val out = ByteArray(w * h * 4)
        for (y in 0 until h) {
            val sy = if (topDown) y else h - 1 - y
            for (x in 0 until w) {
                val sx = if (rightToLeft) w - 1 - x else x
                val s = (sy * w + sx) * bytes
                val p = (y * w + x) * 4
                when (bpp) {
                    8 -> { out[p] = raw[s]; out[p + 1] = raw[s]; out[p + 2] = raw[s]; out[p + 3] = -1 }
                    16 -> {
                        val v = raw.u8(s) or (raw.u8(s + 1) shl 8)   // A1R5G5B5
                        val r = (v shr 10) and 31
                        val g = (v shr 5) and 31
                        val b = v and 31
                        out[p] = ((r shl 3) or (r shr 2)).toByte(); out[p + 1] = ((g shl 3) or (g shr 2)).toByte(); out[p + 2] = ((b shl 3) or (b shr 2)).toByte()
                        out[p + 3] = if (desc and 0x0F != 0 && v and 0x8000 == 0) 0 else -1
                    }
                    24 -> { out[p] = raw[s + 2]; out[p + 1] = raw[s + 1]; out[p + 2] = raw[s]; out[p + 3] = -1 }
                    else -> { out[p] = raw[s + 2]; out[p + 1] = raw[s + 1]; out[p + 2] = raw[s]; out[p + 3] = if (desc and 0x0F != 0) raw[s + 3] else -1 }
                }
            }
        }
        return RgbaImage(w, h, out)
    }

    /** 32-bit uncompressed, top-left origin, 8 alpha bits. */
    fun encode(img: RgbaImage): ByteArray {
        if (img.width > 65535 || img.height > 65535) throw SdkException("TGA is limited to 65535 pixels per side")
        val out = ByteArray(18 + img.width * img.height * 4)
        out[2] = 2
        out[12] = img.width.toByte(); out[13] = (img.width shr 8).toByte()
        out[14] = img.height.toByte(); out[15] = (img.height shr 8).toByte()
        out[16] = 32
        out[17] = 0x28   // top-left origin, 8 alpha bits
        for (i in 0 until img.width * img.height) {
            out[18 + i * 4] = img.data[i * 4 + 2]; out[18 + i * 4 + 1] = img.data[i * 4 + 1]; out[18 + i * 4 + 2] = img.data[i * 4]; out[18 + i * 4 + 3] = img.data[i * 4 + 3]
        }
        return out
    }
}
