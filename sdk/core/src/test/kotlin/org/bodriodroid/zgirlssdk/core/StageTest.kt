package org.bodriodroid.zgirlssdk.core

import java.io.File
import java.nio.file.Files
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class StageTest {
    private val spec = StageSpec(id = "my_arena", name = "My Arena", musicIntro = "skull04_1", musicLoop = "skull04_2", musicInterruptIntro = true)

    @Test
    fun levelTextIsWhatTheGameParses() {
        // golden_stage.lvl was parsed by the game's own C++ parser (src/core/level.cpp): size, starts, backdrop, music, ambient all came out right
        assertEquals(String(resource("golden_stage.lvl"), Charsets.UTF_8), Level.text(spec))
    }

    @Test
    fun levelParsesBack() {
        val i = Level.parse(Level.text(spec))
        assertEquals(3750, i.width); assertEquals(2000, i.height)
        assertEquals(1675, i.start1); assertEquals(2075, i.start2)
        assertEquals(64, i.bottomClearance); assertEquals(400, i.shadowDist)
        assertEquals("stages/textures/2D/my_arena_bg.dds", i.background2D)
        assertEquals("skull04_1", i.musicIntro); assertEquals("skull04_2", i.musicLoop)
        assertTrue(i.musicCutIntro)
        assertEquals(listOf(85, 96, 122), i.ambient.toList())
    }

    @Test
    fun parserIsTolerant() {
        val i = Level.parse("# comment\r\nStageSize: 1000, 500 # trailing\r\nFoo bar\r\nLight: Amb 1 2 3\r\nMusic_Loop NONE\r\n\r\n2D a/b.dds\r\n")
        assertEquals(1000, i.width); assertEquals(500, i.height)
        assertEquals(listOf(1, 2, 3), i.ambient.toList())
        assertEquals("", i.musicLoop)
        assertEquals("a/b.dds", i.background2D)
    }

    @Test
    fun badSpecsAreRefused() {
        for (bad in listOf(
            spec.copy(id = "Bad Id"), spec.copy(id = ""), spec.copy(id = "x".repeat(41)), spec.copy(id = "a/b"),
            spec.copy(name = "two\nlines"), spec.copy(width = 100), spec.copy(start1 = -1), spec.copy(start2 = 9999),
            spec.copy(ambientR = 300), spec.copy(cameraFov = 5), spec.copy(musicIntro = "a#b"),
        )) {
            assertTrue(Level.problems(bad).isNotEmpty(), "should be refused: $bad")
            assertFailsWith<SdkException> { Level.text(bad) }
        }
        assertTrue(Level.problems(spec).isEmpty())
        assertTrue(Level.warnings(spec.copy(start1 = 2500, start2 = 1000)).isNotEmpty())
    }

    private fun backdrop() = goldenPicture(320, 180)

    @Test
    fun builtStageHasEverythingTheGameLooksFor() {
        val pack = StageMaker.build(spec, backdrop(), null, StageBuildOptions(textureDivisor = 4))
        assertEquals(
            listOf("my_arena.lvl", "stage.ini", "stage_my_arena.png", "stages/textures/2D/my_arena_bg.dds"),
            pack.files.keys.toList(),
        )
        assertEquals("name = My Arena\n", String(pack.files["stage.ini"]!!))
        val dds = Dds.header(pack.files["stages/textures/2D/my_arena_bg.dds"]!!)
        assertEquals(3750 / 4 to 2000 / 4, dds.width to dds.height)
        assertEquals(DdsFormat.DXT5, dds.format)
        val check = StageMaker.check(pack.files, "my_arena")
        assertTrue(check.ok, check.lines.joinToString("\n"))
        assertTrue(pack.entries().keys.all { it.startsWith("my_arena/") })
    }

    @Test
    fun withoutAPictureTheStageGetsAGradient() {
        val pack = StageMaker.build(spec, null, null, StageBuildOptions(textureDivisor = 8))
        assertTrue(pack.warnings.any { it.contains("gradient") })
        assertTrue(StageMaker.check(pack.files, "my_arena").ok)
    }

    @Test
    fun thumbnailIsAPng() {
        val pack = StageMaker.build(spec, backdrop(), null, StageBuildOptions(textureDivisor = 4))
        val png = pack.files["stage_my_arena.png"]!!
        val img = javax.imageio.ImageIO.read(png.inputStream())
        assertEquals(960, img.width); assertEquals(540, img.height)
    }

    @Test
    fun zipRoundTripAndStructure() {
        val pack = StageMaker.build(spec, backdrop(), null, StageBuildOptions(textureDivisor = 4))
        val zip = pack.toZip()
        val back = ZipRead.read(zip)   // java.util.zip reads what ZipStore wrote
        assertEquals(pack.entries().keys.toList(), back.keys.toList())
        for ((k, v) in pack.entries()) assertContentEquals(v, back[k], k)
        java.util.zip.ZipInputStream(zip.inputStream()).use { z ->
            while (true) { val e = z.nextEntry ?: break; assertEquals(java.util.zip.ZipEntry.STORED, e.method, e.name) }
        }
        assertTrue(StageMaker.check(back, "my_arena").ok)
        assertTrue(Inspect.describe("my_arena.zip", zip).contains("stage 'my_arena': OK"))
    }

    @Test
    fun writesAFolder() {
        val dir: File = Files.createTempDirectory("zgsdk").toFile()
        try {
            val pack = StageMaker.build(spec, backdrop(), null, StageBuildOptions(textureDivisor = 4))
            val root = pack.writeTo(dir)
            assertEquals("my_arena", root.name)
            assertTrue(File(root, "my_arena.lvl").isFile)
            assertTrue(File(root, "stages/textures/2D/my_arena_bg.dds").isFile)
            assertContentEquals(pack.files["my_arena.lvl"], File(root, "my_arena.lvl").readBytes())
        } finally { dir.deleteRecursively() }
    }

    @Test
    fun zipReaderRefusesPathsThatClimbOut() {
        val evil = ZipStore.build(mapOf("../evil.txt" to byteArrayOf(1)))
        assertFailsWith<SdkException> { ZipRead.read(evil) }
        assertFalse(ZipRead.read(ZipStore.build(mapOf("a/b.txt" to byteArrayOf(1, 2)))).isEmpty())
    }

    @Test
    fun inspectKnowsItsFiles() {
        assertTrue(Inspect.describe("x.lvl", resource("golden_stage.lvl")).contains("3750 x 2000"))
        assertTrue(Inspect.describe("g.dds", resource("g_A_dxt5.dds")).contains("DXT5"))
        assertTrue(Inspect.describe("what.bin", ByteArray(10)).contains("not a file the SDK knows"))
    }
}
