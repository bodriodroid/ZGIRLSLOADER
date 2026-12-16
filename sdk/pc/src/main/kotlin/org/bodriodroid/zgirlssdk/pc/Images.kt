package org.bodriodroid.zgirlssdk.pc

import org.bodriodroid.zgirlssdk.core.Convert
import org.bodriodroid.zgirlssdk.core.ImageCodec
import org.bodriodroid.zgirlssdk.core.RgbaImage
import org.bodriodroid.zgirlssdk.core.SdkException
import java.awt.image.BufferedImage
import java.io.ByteArrayOutputStream
import java.io.File
import javax.imageio.ImageIO

/** ImageIO as the platform codec: reads PNG, JPG, BMP, GIF (and WBMP); writes JPG and BMP (the core writes PNG, TGA and DDS itself). */
object AwtCodec : ImageCodec {
    override fun decode(bytes: ByteArray): RgbaImage? {
        val img = try { ImageIO.read(bytes.inputStream()) } catch (e: Exception) { null } ?: return null
        val w = img.width
        val h = img.height
        val argb = IntArray(w * h)
        img.getRGB(0, 0, w, h, argb, 0, w)
        return RgbaImage.fromArgb(w, h, argb)
    }

    override fun encode(img: RgbaImage, format: String): ByteArray? {
        val b = BufferedImage(img.width, img.height, BufferedImage.TYPE_INT_RGB)
        // no alpha in JPG / BMP: composite over white so a transparent area does not turn black
        val argb = img.toArgb()
        for (i in argb.indices) {
            val p = argb[i]
            val a = p ushr 24
            val r = (((p shr 16) and 255) * a + 255 * (255 - a)) / 255
            val g = (((p shr 8) and 255) * a + 255 * (255 - a)) / 255
            val bl = ((p and 255) * a + 255 * (255 - a)) / 255
            argb[i] = (r shl 16) or (g shl 8) or bl
        }
        b.setRGB(0, 0, img.width, img.height, argb, 0, img.width)
        val out = ByteArrayOutputStream()
        val writer = if (format == "jpg") "jpg" else "bmp"
        return if (ImageIO.write(b, writer, out)) out.toByteArray() else null
    }
}

object Images {
    fun read(f: File): RgbaImage {
        if (!f.isFile) throw SdkException("${f.path}: no such file")
        return Convert.read(f.name, f.readBytes(), AwtCodec)
    }

    fun writePng(img: RgbaImage, f: File) {
        f.absoluteFile.parentFile?.mkdirs()
        f.writeBytes(org.bodriodroid.zgirlssdk.core.Png.encode(img))
    }

    fun toBufferedImage(img: RgbaImage): BufferedImage {
        val b = BufferedImage(img.width, img.height, BufferedImage.TYPE_INT_ARGB)
        b.setRGB(0, 0, img.width, img.height, img.toArgb(), 0, img.width)
        return b
    }
}
