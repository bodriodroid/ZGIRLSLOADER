package org.bodriodroid.zgirlssdk.core

import java.io.ByteArrayOutputStream
import java.util.zip.CRC32
import java.util.zip.Deflater

/** PNG writer (8-bit RGBA, deflate level 6).  Reading is the platform's job (ImageIO on the PC, BitmapFactory on Android). */
object Png {
    private val SIGNATURE = byteArrayOf(0x89.toByte(), 'P'.code.toByte(), 'N'.code.toByte(), 'G'.code.toByte(), 0x0D, 0x0A, 0x1A, 0x0A)

    fun encode(img: RgbaImage): ByteArray = encode(img.data, img.width, img.height)

    fun encode(rgba: ByteArray, w: Int, h: Int): ByteArray {
        require(w > 0 && h > 0 && rgba.size == w * h * 4) { "bad RGBA buffer" }
        val raw = ByteArray(h * (w * 4 + 1))
        for (y in 0 until h) {   // filter type 0 (None) in front of every row
            raw[y * (w * 4 + 1)] = 0
            System.arraycopy(rgba, y * w * 4, raw, y * (w * 4 + 1) + 1, w * 4)
        }
        val z = Deflater(6)
        z.setInput(raw)
        z.finish()
        val idat = ByteArrayOutputStream()
        val buf = ByteArray(64 * 1024)
        while (!z.finished()) idat.write(buf, 0, z.deflate(buf))
        z.end()

        val out = ByteArrayOutputStream()
        out.write(SIGNATURE)
        val ihdr = ByteArray(13)
        be32(ihdr, 0, w); be32(ihdr, 4, h)
        ihdr[8] = 8; ihdr[9] = 6   // 8 bits, RGBA
        chunk(out, "IHDR", ihdr)
        chunk(out, "IDAT", idat.toByteArray())
        chunk(out, "IEND", ByteArray(0))
        return out.toByteArray()
    }

    private fun be32(a: ByteArray, o: Int, v: Int) {
        a[o] = (v ushr 24).toByte(); a[o + 1] = (v ushr 16).toByte(); a[o + 2] = (v ushr 8).toByte(); a[o + 3] = v.toByte()
    }

    private fun chunk(out: ByteArrayOutputStream, type: String, data: ByteArray) {
        val len = ByteArray(4)
        be32(len, 0, data.size)
        out.write(len)
        val body = type.toByteArray(Charsets.US_ASCII) + data
        out.write(body)
        val crc = CRC32()
        crc.update(body)
        val c = ByteArray(4)
        be32(c, 0, crc.value.toInt())
        out.write(c)
    }
}
