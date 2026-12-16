package org.bodriodroid.zgirlssdk.core

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertTrue

class DdsTest {
    private val sizes = listOf("A" to (13 to 9), "B" to (5 to 3))
    private val formats = listOf("dxt1" to DdsFormat.DXT1, "dxt5" to DdsFormat.DXT5, "bgra8" to DdsFormat.BGRA8)

    @Test
    fun outputIsByteIdenticalToTheCppReference() {
        // g_*.dds were written by the C++ encoder that was checked against the game's own decoder (see sdk/README.md)
        for ((tag, wh) in sizes) for ((fname, fmt) in formats) {
            val golden = resource("g_${tag}_$fname.dds")
            val mine = Dds.encode(goldenPicture(wh.first, wh.second), fmt, true)
            assertEquals(golden.size, mine.size, "size of $tag $fname")
            assertContentEquals(golden, mine, "bytes of $tag $fname")
        }
    }

    @Test
    fun headerIsWhatTheGameReads() {
        val info = Dds.header(Dds.encode(goldenPicture(13, 9), DdsFormat.DXT5, true))
        assertEquals(13, info.width); assertEquals(9, info.height)
        assertEquals(DdsFormat.DXT5, info.format)
        assertEquals(4, info.mipLevels)   // 13x9 -> 6x4 -> 3x2 -> 1x1
        assertEquals(1, Dds.header(Dds.encode(goldenPicture(13, 9), DdsFormat.DXT1, false)).mipLevels)
        assertEquals(DdsFormat.BGRA8, Dds.header(Dds.encode(goldenPicture(4, 4), DdsFormat.BGRA8, false)).format)
    }

    @Test
    fun mipCounts() {
        assertEquals(1, Dds.mipCount(1, 1, true))
        assertEquals(12, Dds.mipCount(3750, 2000, true))
        assertEquals(1, Dds.mipCount(3750, 2000, false))
    }

    @Test
    fun roundTripQuality() {
        val img = goldenPicture(130, 70)
        val bgra = Dds.decode(Dds.encode(img, DdsFormat.BGRA8, true))
        assertContentEquals(img.data, bgra.data)   // uncompressed = lossless
        val dxt5 = Dds.decode(Dds.encode(img, DdsFormat.DXT5, true))
        assertTrue(psnr(img.data, dxt5.data, 4) > 30.0, "DXT5 psnr ${psnr(img.data, dxt5.data, 4)}")
        val dxt1 = Dds.decode(Dds.encode(img, DdsFormat.DXT1, false))
        assertTrue(psnr(img.data, dxt1.data, 3, ignoreClear = true) > 28.0, "DXT1 psnr")
    }

    @Test
    fun smallerMipLevelsDecode() {
        val d = Dds.encode(goldenPicture(130, 70), DdsFormat.DXT5, true)
        val small = Dds.decode(d, 32)
        assertTrue(maxOf(small.width, small.height) in 32..64, "${small.width}x${small.height}")
    }

    @Test
    fun flatBlocksStayFlat() {
        val flat = RgbaImage(8, 8, ByteArray(8 * 8 * 4) { i -> when (i % 4) { 0 -> 40; 1 -> 90; 2 -> -56; else -> -1 }.toByte() })
        val out = Dds.decode(Dds.encode(flat, DdsFormat.DXT1, false))
        for (i in 0 until 64) for (c in 0 until 3) assertTrue(Math.abs(out.data.u8(i * 4 + c) - flat.data.u8(i * 4 + c)) <= 8)
    }

    @Test
    fun refusesWhatItCannotWriteOrRead() {
        assertFailsWith<SdkException> { Dds.encode(goldenPicture(4, 4), DdsFormat.DXT3, false) }
        assertFailsWith<SdkException> { Dds.header(ByteArray(10)) }
        assertFailsWith<SdkException> { Dds.header(ByteArray(200)) }
        val ok = Dds.encode(goldenPicture(16, 16), DdsFormat.DXT5, false)
        assertFailsWith<SdkException> { Dds.decode(ok.copyOf(ok.size - 10)) }
    }

    @Test
    fun resizeAndFit() {
        val img = goldenPicture(100, 50)
        assertEquals(40 to 20, Resample.resize(img, 40, 20).let { it.width to it.height })
        assertEquals(200 to 100, Resample.resize(img, 200, 100).let { it.width to it.height })
        assertEquals(60 to 60, Resample.resize(img, 60, 60).let { it.width to it.height })
        val cover = Resample.fit(img, 40, 40, FitMode.COVER)
        assertEquals(40, cover.width); assertEquals(40, cover.height)
        assertTrue(cover.a(20, 20) > 0)   // the picture fills the whole area
        val contain = Resample.fit(img, 40, 40, FitMode.CONTAIN)   // 100x50 into 40x40 -> 40x20 with 10 transparent rows above and below
        assertEquals(0, contain.a(20, 2)); assertEquals(0, contain.a(20, 37))
        assertTrue(contain.a(35, 20) > 0)
    }
}
