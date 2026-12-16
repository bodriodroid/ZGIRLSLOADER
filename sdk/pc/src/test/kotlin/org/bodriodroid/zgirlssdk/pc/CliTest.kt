package org.bodriodroid.zgirlssdk.pc

import org.bodriodroid.zgirlssdk.core.*
import java.awt.image.BufferedImage
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.PrintStream
import java.nio.file.Files
import javax.imageio.ImageIO
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class CliTest {
    private val tmp: File = Files.createTempDirectory("zgsdk-cli").toFile()

    @AfterTest fun cleanup() { tmp.deleteRecursively() }

    private fun run(vararg args: String): Triple<Int, String, String> {
        val o = ByteArrayOutputStream(); val e = ByteArrayOutputStream()
        val code = Cli.run(args.toList(), PrintStream(o, true), PrintStream(e, true))
        return Triple(code, o.toString(), e.toString())
    }

    private fun picture(f: File, w: Int, h: Int, format: String = "png") {
        val img = BufferedImage(w, h, if (format == "jpg") BufferedImage.TYPE_INT_RGB else BufferedImage.TYPE_INT_ARGB)
        for (y in 0 until h) for (x in 0 until w) img.setRGB(x, y, (255 shl 24) or ((x * 255 / w) shl 16) or ((y * 255 / h) shl 8) or 128)
        f.parentFile.mkdirs()
        ImageIO.write(img, format, f)
    }

    @Test
    fun helpAndUnknown() {
        assertTrue(run("help").second.contains("zgirls-sdk convert"))
        assertEquals(2, run("nope").first)
        assertEquals(2, run("dds").first)
    }

    @Test
    fun ddsAndUndds() {
        val png = File(tmp, "p.png"); picture(png, 100, 60)
        val r = run("dds", png.path, File(tmp, "p.dds").path, "--format", "dxt1", "--size", "64x32", "--fit", "cover")
        assertEquals(0, r.first, r.third)
        val info = Dds.header(File(tmp, "p.dds").readBytes())
        assertEquals(DdsFormat.DXT1, info.format); assertEquals(64 to 32, info.width to info.height)
        assertEquals(0, run("undds", File(tmp, "p.dds").path, File(tmp, "back.png").path).first)
        assertEquals(64, ImageIO.read(File(tmp, "back.png")).width)
    }

    @Test
    fun convertFolderTreeAndLike() {
        val src = File(tmp, "story"); picture(File(src, "ch1/a.png"), 80, 40); picture(File(src, "ch1/b.jpg"), 50, 50, "jpg"); picture(File(src, "ch2/c.png"), 32, 32)
        File(src, "ch2/notes.txt").writeText("ignored")
        // the originals: a.dds is BGRA8 40x20 without mips
        val orig = File(tmp, "orig"); orig.mkdirs()
        File(orig, "ch1").mkdirs()
        File(orig, "ch1/a.dds").writeBytes(Dds.encode(RgbaImage(40, 20, ByteArray(40 * 20 * 4) { 7 }), DdsFormat.BGRA8, false))
        val out = File(tmp, "out")
        val r = run("convert", src.path, "--to", "dds", "--out", out.path, "--like", orig.path)
        assertEquals(0, r.first, r.second + r.third)
        val a = Dds.header(File(out, "ch1/a.dds").readBytes())
        assertEquals(DdsFormat.BGRA8, a.format); assertEquals(40 to 20, a.width to a.height); assertEquals(1, a.mipLevels)
        val b = Dds.header(File(out, "ch1/b.dds").readBytes())   // no original: DXT5 with mips at its own size
        assertEquals(DdsFormat.DXT5, b.format); assertEquals(50, b.width)
        assertTrue(File(out, "ch2/c.dds").isFile)
        assertTrue(r.second.contains("3 converted"))
        // and back to PNG, folder to folder
        val back = File(tmp, "back")
        assertEquals(0, run("convert", out.path, "--to", "png", "--out", back.path).first)
        assertTrue(File(back, "ch1/a.png").isFile && File(back, "ch2/c.png").isFile)
        // TGA out
        assertEquals(0, run("convert", File(out, "ch2/c.dds").path, "--to", "tga", "--out", File(tmp, "tga").path).first)
        assertTrue(Tga.looksLikeTga(File(tmp, "tga/c.tga").readBytes()))
    }

    @Test
    fun convertToJpgAndBmp() {
        val png = File(tmp, "p.png"); picture(png, 40, 40)
        assertEquals(0, run("convert", png.path, "--to", "jpg", "--out", tmp.path).first)
        assertEquals(40, ImageIO.read(File(tmp, "p.jpg")).width)
        assertEquals(0, run("convert", png.path, "--to", "bmp", "--out", tmp.path).first)
        assertEquals(40, ImageIO.read(File(tmp, "p.bmp")).width)
    }

    @Test
    fun badInputIsReportedPerFile() {
        val dir = File(tmp, "mixed"); picture(File(dir, "good.png"), 16, 16)
        File(dir, "broken.png").writeBytes(ByteArray(50))
        val r = run("convert", dir.path, "--to", "dds", "--out", File(tmp, "o2").path)
        assertEquals(1, r.first)
        assertTrue(File(tmp, "o2/good.dds").isFile)
        assertTrue(r.second.contains("broken.png"))
    }

    @Test
    fun stageCommand() {
        val bg = File(tmp, "bg.png"); picture(bg, 320, 180)
        val r = run("stage", "test_arena", "--background", bg.path, "--name", "Test Arena", "--out", File(tmp, "mods/stages").path, "--divisor", "4", "--zip")
        assertEquals(0, r.first, r.second + r.third)
        val zipPath = File(tmp, "mods/stages/test_arena.zip")
        assertTrue(zipPath.isFile)
        assertTrue(Inspect.describe(zipPath.name, zipPath.readBytes()).contains("stage 'test_arena': OK"))
        assertFalse(File(tmp, "mods/stages/test_arena").exists(), "--zip writes only the zip")
        // without --zip: the folder
        val folder = run("stage", "test_arena", "--background", bg.path, "--out", File(tmp, "folder_out").path, "--divisor", "4")
        assertEquals(0, folder.first, folder.second + folder.third)
        val root = File(tmp, "folder_out/test_arena")
        assertTrue(File(root, "test_arena.lvl").isFile)
        assertTrue(File(root, "stages/textures/2D/test_arena_bg.dds").isFile)
        assertEquals(1, run("stage", "Bad Id", "--background", bg.path, "--out", tmp.path).first)
    }

    @Test
    fun artCommand() {
        val dir = File(tmp, "chardata"); dir.mkdirs()
        for (n in listOf("fixture.foit", "fixture.art", "fixture.art-pt", "fixture_1p.dds", "fixture_2p.dds")) File(dir, n).writeBytes(resource("art/$n"))
        val list = run("art", "fixture", "--dir", dir.path, "--list")
        assertEquals(0, list.first, list.third)
        assertTrue(list.second.contains("sprites 2 | extras 2 | siluetas 1"))
        val out = File(tmp, "ext")
        val r = run("art", "fixture", "--dir", dir.path, "--out", out.path, "--all-palettes")
        assertEquals(0, r.first, r.second + r.third)
        assertTrue(File(out, "fixture/frames.csv").isFile)
        assertTrue(File(out, "fixture/1p/siluetas/fixture_0000.png").isFile)
        assertTrue(File(out, "fixture/2p/extras/fixture_0001.png").isFile)
        assertEquals(1, run("art", "missing", "--dir", dir.path).first)
    }

    @Test
    fun inspectCommand() {
        val f = File(tmp, "g.dds"); f.writeBytes(resource("g_A_dxt5.dds"))
        assertTrue(run("inspect", f.path).second.contains("DXT5"))
    }

    private fun resource(path: String): ByteArray = (javaClass.getResourceAsStream("/$path") ?: error("missing $path")).use { it.readBytes() }
}
