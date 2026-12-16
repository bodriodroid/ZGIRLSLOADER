package org.bodriodroid.zgirlssdk.core

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals

class PngTest {
    @Test
    fun encodedPngDecodesToTheSamePixels() {
        val img = goldenPicture(37, 21)
        val back = javax.imageio.ImageIO.read(Png.encode(img).inputStream())
        assertEquals(37, back.width); assertEquals(21, back.height)
        val argb = IntArray(37 * 21)
        back.getRGB(0, 0, 37, 21, argb, 0, 37)
        assertContentEquals(img.data, RgbaImage.fromArgb(37, 21, argb).data)   // BufferedImage's getRGB returns straight (non-premultiplied) ARGB
    }

    @Test
    fun argbConversionRoundTrips() {
        val img = goldenPicture(8, 5)
        assertContentEquals(img.data, RgbaImage.fromArgb(8, 5, img.toArgb()).data)
    }
}
