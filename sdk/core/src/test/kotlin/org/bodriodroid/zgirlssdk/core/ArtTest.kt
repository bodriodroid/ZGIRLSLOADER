package org.bodriodroid.zgirlssdk.core

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertNull
import kotlin.test.assertTrue

class ArtTest {
    private val file by lazy { ArtFile(resource("art/fixture.foit"), resource("art/fixture.art"), resource("art/fixture.art-pt")) }

    /** The expected lines were written by the C++ decoder (src/core/art.cpp, checked against real game data) on the same files. */
    private val expected: List<Map<String, String>> by lazy {
        String(resource("art/expected.txt")).lines().filter { it.startsWith("frame ") }.map { line ->
            val p = line.split(' ')
            mutableMapOf("index" to p[1], "section" to p[2], "src" to p[3]).also { m -> p.drop(4).forEach { kv -> val (k, v) = kv.split('='); m[k] = v } }
        }
    }

    @Test
    fun findsEveryFrameAndSkipsTheDecoy() {
        assertEquals(5, file.records.size)
        assertEquals(expected.map { it["foit"]!!.toInt() }, file.records.map { it.foitOff })
        assertEquals(expected.map { it["A"]!!.toLong() }, file.records.map { it.a })
        assertEquals(expected.map { it["B"]!!.toLong() }, file.records.map { it.b })
        assertEquals(expected.map { it["tag"]!!.toInt() }, file.records.map { it.tag })
    }

    @Test
    fun sectionsAreTheOnesOfTheOriginalExtractor() {
        assertEquals(expected.map { it["section"] }, file.records.map { it.section.folder })
        assertEquals(2, file.count(ArtSection.SPRITES))
        assertEquals(1, file.count(ArtSection.SILHOUETTES))
        assertEquals(2, file.count(ArtSection.EXTRAS))   // the .art-pt silhouette-tagged frame stays in extras: the file decides
        assertEquals(listOf(".art", ".art", ".art-pt", ".art", ".art-pt").toList(), file.records.map { it.sourceFile })
        assertTrue(file.records[3].flagged)
    }

    @Test
    fun pixelsMatchTheCppDecoder() {
        val pal1 = Palette.read(resource("art/fixture_1p.dds"))
        val pal2 = Palette.read(resource("art/fixture_2p.dds"))
        val fb = Palette.fallback()
        assertEquals(16, pal1.tones); assertEquals(8, pal1.bands)
        val t1 = pal1.buildRgbaTables(); val t2 = pal2.buildRgbaTables(); val tf = fb.buildRgbaTables()
        for ((i, e) in expected.withIndex()) {
            val planes = file.decode(i)
            assertEquals(e["w"]!!.toInt(), planes.width, "width of frame $i")
            assertEquals(e["h"]!!.toInt(), planes.height, "height of frame $i")
            assertEquals(e["p1"], fnv64(ArtRender.toRgba(planes, t1).data), "palette 1, frame $i")
            assertEquals(e["p2"], fnv64(ArtRender.toRgba(planes, t2).data), "palette 2, frame $i")
            assertEquals(e["pf"], fnv64(ArtRender.toRgba(planes, tf).data), "fallback palette, frame $i")
        }
    }

    @Test
    fun extractionWritesSectionFoldersAndACsv() {
        val written = LinkedHashMap<String, ByteArray>()
        val pals = listOf("1p" to Palette.read(resource("art/fixture_1p.dds")), "2p" to Palette.read(resource("art/fixture_2p.dds")))
        val n = ArtExtractor.extract("fixture", file, pals, false, { p, d -> written[p] = d })
        assertEquals(5, n)
        assertEquals(
            listOf("fixture/frames.csv", "fixture/1p/sprites/fixture_0000.png", "fixture/1p/siluetas/fixture_0000.png", "fixture/1p/extras/fixture_0000.png",
                "fixture/1p/sprites/fixture_0001.png", "fixture/1p/extras/fixture_0001.png"),
            written.keys.toList(),
        )
        val csv = String(written["fixture/frames.csv"]!!).lines()
        assertEquals("frame,seccion,origen,tag,foit_off,ancho,alto,bloques,A,B", csv[0])
        assertEquals("sprites/fixture_0000,sprites,art,0x3A,0x1D,32,32,3,100,200", csv[1])
        assertEquals("extras/fixture_0001,extras,art-pt,0xFA,0xD3,16,16,1,104,204", csv[5])
        val png = javax.imageio.ImageIO.read(written["fixture/1p/sprites/fixture_0000.png"]!!.inputStream())
        assertEquals(32, png.width)
        val both = LinkedHashMap<String, ByteArray>()
        assertEquals(10, ArtExtractor.extract("fixture", file, pals, true, { p, d -> both[p] = d }))
        assertTrue(both.keys.any { it.startsWith("fixture/2p/") })
    }

    @Test
    fun withoutAPaletteTheStandInIsUsed() {
        val n = ArtExtractor.extract("fixture", file, emptyList(), false, { p, _ -> assertTrue(p.startsWith("fixture/")) })
        assertEquals(5, n)
    }

    @Test
    fun summaryAndCoverage() {
        assertTrue(file.coverage(false) > 0.99)
        assertTrue(file.coverage(true) > 0.99)
        assertTrue(ArtExtractor.summary("fixture", file).contains("sprites 2 | extras 2 | siluetas 1"))
    }

    @Test
    fun aFoitWithoutFramesIsReportedNotCrashed() {
        val empty = ArtFile(ByteArray(64), ByteArray(8), ByteArray(0))
        assertEquals(0, empty.records.size)
        assertFailsWith<SdkException> { ArtExtractor.extract("x", empty, emptyList(), false, { _, _ -> }) }
        // a .foit whose frames live in an .art-pt that was not given: those frames are simply not found
        val noPt = ArtFile(resource("art/fixture.foit"), resource("art/fixture.art"), ByteArray(0))
        assertEquals(3, noPt.records.size)
    }

    @Test
    fun paletteFileNames() {
        assertEquals("1p", PaletteNames.labelOf("boss_marie_1p.dds", "bossmarie"))
        assertEquals("2p", PaletteNames.labelOf("Annie_2p.DDS", "annie"))
        assertNull(PaletteNames.labelOf("annie_lab_1p.dds", "annie"))
        assertNull(PaletteNames.labelOf("annie_1p.png", "annie"))
        assertNull(PaletteNames.labelOf("filia_1p.dds", "annie"))
    }

    @Test
    fun rleForms() {
        val out = ByteArray(10)
        assertTrue(Rle.decodeExact(byteArrayOf(2, 7, 8, 9, 0x82.toByte(), 5), 0, 6, out, 6))   // 3 literals + 3 copies
        assertEquals(listOf<Byte>(7, 8, 9, 5, 5, 5), out.take(6))
        assertTrue(!Rle.decodeExact(byteArrayOf(2, 7, 8), 0, 3, out, 3))                     // literal run cut short
        assertTrue(!Rle.decodeExact(byteArrayOf(0x82.toByte(), 5), 0, 2, out, 4))            // wrong total length
        assertTrue(Rle.decodeExact(byteArrayOf(0xFD.toByte(), 10, 1), 0, 3, out, 10))        // FD form
    }
}
