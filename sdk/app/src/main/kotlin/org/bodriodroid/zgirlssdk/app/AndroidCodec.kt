package org.bodriodroid.zgirlssdk.app

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import org.bodriodroid.zgirlssdk.core.ImageCodec
import org.bodriodroid.zgirlssdk.core.RgbaImage
import java.io.ByteArrayOutputStream

/** Android's own decoders: PNG, JPG, GIF, BMP, WebP in; JPG out (png / tga / dds are written by the core). */
object AndroidCodec : ImageCodec {
    override fun decode(bytes: ByteArray): RgbaImage? {
        val opts = BitmapFactory.Options().apply { inPreferredConfig = Bitmap.Config.ARGB_8888; inScaled = false }
        val bmp = BitmapFactory.decodeByteArray(bytes, 0, bytes.size, opts) ?: return null
        val w = bmp.width
        val h = bmp.height
        val argb = IntArray(w * h)
        bmp.getPixels(argb, 0, w, 0, 0, w, h)   // straight (non-premultiplied) ARGB
        bmp.recycle()
        return RgbaImage.fromArgb(w, h, argb)
    }

    override fun encode(img: RgbaImage, format: String): ByteArray? {
        if (format != "jpg") return null   // Android cannot write BMP
        val argb = img.toArgb()
        for (i in argb.indices) {   // no alpha in JPG: composite over white
            val p = argb[i]
            val a = p ushr 24
            val r = (((p shr 16) and 255) * a + 255 * (255 - a)) / 255
            val g = (((p shr 8) and 255) * a + 255 * (255 - a)) / 255
            val b = ((p and 255) * a + 255 * (255 - a)) / 255
            argb[i] = (255 shl 24) or (r shl 16) or (g shl 8) or b
        }
        val bmp = Bitmap.createBitmap(argb, img.width, img.height, Bitmap.Config.ARGB_8888)
        val out = ByteArrayOutputStream()
        bmp.compress(Bitmap.CompressFormat.JPEG, 95, out)
        bmp.recycle()
        return out.toByteArray()
    }
}
