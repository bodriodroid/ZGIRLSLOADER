package org.bodriodroid.zgirlssdk.core

import javax.imageio.ImageIO
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertTrue

/** ImageIO as the codec, like the PC build. */
internal object TestCodec : ImageCodec {
    override fun decode(bytes: ByteArray): RgbaImage? {
        val img = try { ImageIO.read(bytes.inputStream()) } catch (e: Exception) { null } ?: return null
        val argb = IntArray(img.width * img.height)
        img.getRGB(0, 0, img.width, img.height, argb, 0, img.width)
        return RgbaImage.fromArgb(img.width, img.height, argb)
    }

    override fun encode(img: RgbaImage, format: String): ByteArray? = null
}

class ConvertTest {
    @Test
    fun tgaRoundTrip() {
        val img = goldenPicture(17, 9)
        val back = Tga.decode(Tga.encode(img))
        assertContentEquals(img.data, back.data)
        assertTrue(Tga.looksLikeTga(Tga.encode(img)))
    }

    @Test
    fun tgaOtherLayouts() {
        // 2x2, 24 bit, bottom-left origin, RLE: rows are stored bottom-up
        val rle = byteArrayOf(0, 0, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 0, 24, 0,
            0x81.toByte(), 1, 2, 3,            // bottom row: two pixels B=1 G=2 R=3
            0x81.toByte(), 10, 20, 30)         // top row: B=10 G=20 R=30
        val img = Tga.decode(rle)
        assertEquals(2, img.width)
        assertEquals(listOf(30, 20, 10, 255), listOf(img.r(0, 0), img.g(0, 0), img.b(0, 0), img.a(0, 0)))   // top row first in memory
        assertEquals(listOf(3, 2, 1, 255), listOf(img.r(1, 1), img.g(1, 1), img.b(1, 1), img.a(1, 1)))
        assertFailsWith<SdkException> { Tga.decode(ByteArray(30)) }
    }

    @Test
    fun pngToDdsAndBack() {
        val src = goldenPicture(64, 32)
        val png = Png.encode(src)
        val r = Convert.convert("story/panel_01.png", png, Convert.Options(to = "dds"), TestCodec)
        assertEquals("story/panel_01.dds", r.name)
        val info = Dds.header(r.bytes)
        assertEquals(64 to 32, info.width to info.height)
        assertEquals(DdsFormat.DXT5, info.format)
        assertEquals(7, info.mipLevels)
        val back = Convert.convert(r.name, r.bytes, Convert.Options(to = "png"), TestCodec)
        assertEquals("story/panel_01.png", back.name)
        val img = TestCodec.decode(back.bytes)!!
        assertTrue(psnr(src.data, img.data, 4) > 30.0)
    }

    @Test
    fun likeTheOriginalKeepsFormatSizeAndMips() {
        val ref = Dds.encode(goldenPicture(40, 20), DdsFormat.BGRA8, false)
        val png = Png.encode(goldenPicture(80, 40))
        val r = Convert.convert("a/x.png", png, Convert.Options(to = "dds", reference = { rel -> if (rel == "a/x.png") ref else null }), TestCodec)
        val info = Dds.header(r.bytes)
        assertEquals(DdsFormat.BGRA8, info.format)
        assertEquals(40 to 20, info.width to info.height)
        assertEquals(1, info.mipLevels)
        assertTrue(r.note.contains("like the original"))
        // no reference for this one: the defaults
        val plain = Dds.header(Convert.convert("b.png", png, Convert.Options(to = "dds", reference = { null }), TestCodec).bytes)
        assertEquals(DdsFormat.DXT5, plain.format); assertEquals(80, plain.width)
    }

    @Test
    fun optionsBeatTheReference() {
        val ref = Dds.encode(goldenPicture(40, 20), DdsFormat.DXT5, true)
        val png = Png.encode(goldenPicture(80, 40))
        val r = Convert.convert("x.png", png, Convert.Options(to = "dds", format = DdsFormat.DXT1, mipmaps = false, width = 20, reference = { ref }), TestCodec)
        val info = Dds.header(r.bytes)
        assertEquals(DdsFormat.DXT1, info.format)
        assertEquals(20 to 10, info.width to info.height)   // height follows the aspect ratio
        assertEquals(1, info.mipLevels)
    }

    @Test
    fun tgaToDds() {
        val tga = Tga.encode(goldenPicture(16, 16))
        val r = Convert.convert("sprite.tga", tga, Convert.Options(to = "dds", format = DdsFormat.BGRA8, mipmaps = false), TestCodec)
        assertContentEquals(goldenPicture(16, 16).data, Dds.decode(r.bytes).data)
        assertEquals("sprite.dds", r.name)
    }

    @Test
    fun ddsToTga() {
        val dds = Dds.encode(goldenPicture(16, 16), DdsFormat.BGRA8, false)
        val r = Convert.convert("t/o.dds", dds, Convert.Options(to = "tga"), TestCodec)
        assertEquals("t/o.tga", r.name)
        assertContentEquals(goldenPicture(16, 16).data, Tga.decode(r.bytes).data)
    }

    @Test
    fun refusals() {
        val png = Png.encode(goldenPicture(8, 8))
        assertFailsWith<SdkException> { Convert.convert("x.png", png, Convert.Options(to = "jpg"), TestCodec) }   // the codec cannot write it
        assertFailsWith<SdkException> { Convert.convert("x.png", png, Convert.Options(to = "psd"), TestCodec) }
        assertFailsWith<SdkException> { Convert.convert("x.png", ByteArray(40), Convert.Options(to = "dds"), TestCodec) }
        assertFailsWith<SdkException> { Convert.convert("x.png", png, Convert.Options(to = "dds", width = 99999), TestCodec) }
    }

    @Test
    fun names() {
        assertEquals("a/b.c/d.dds", Convert.withExtension("a/b.c/d", "dds"))
        assertEquals("story/p1.png", Convert.withExtension("story/p1.dds", "png"))
        assertTrue(Convert.isPicture("X.PNG")); assertTrue(!Convert.isPicture("x.txt"))
    }
}
