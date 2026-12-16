package org.bodriodroid.zgirlssdk.pc

import org.bodriodroid.zgirlssdk.core.*
import java.io.File
import java.io.PrintStream

/** The command line: `zgirls-sdk <command> ...`.  Returns the exit code (0 = ok, 1 = a problem with the files, 2 = a problem with the arguments). */
object Cli {
    const val VERSION = "0.1.0"

    private class Args(list: List<String>) {
        val positional = ArrayList<String>()
        val flags = HashSet<String>()
        val options = HashMap<String, MutableList<String>>()

        init {
            var i = 0
            while (i < list.size) {
                val a = list[i]
                if (a.startsWith("--") && a.length > 2) {
                    val key = a.substring(2)
                    if (key in VALUE_OPTIONS) {
                        if (i + 1 >= list.size) throw UsageError("--$key needs a value")
                        options.getOrPut(key) { ArrayList() }.add(list[++i])
                    } else flags.add(key)
                } else positional.add(a)
                i++
            }
        }

        fun opt(key: String): String? = options[key]?.lastOrNull()
        fun all(key: String): List<String> = options[key] ?: emptyList()
        fun has(key: String) = key in flags
        fun int(key: String): Int? = opt(key)?.let { it.toIntOrNull() ?: throw UsageError("--$key must be a number, not '$it'") }
    }

    private class UsageError(message: String) : Exception(message)

    private val VALUE_OPTIONS = setOf(
        "format", "size", "fit", "max", "out", "name", "background", "thumb", "start1", "start2", "ambient", "music-intro", "music-loop",
        "divisor", "dir", "pal", "width", "height", "shadow", "clearance", "fov", "to", "like",
    )

    fun help(): String = """
        ZGirlsSDK $VERSION - tools to make content for ZGirlsMobile / ZGirlsLoader   (java -jar zgirls-sdk.jar ...)

          zgirls-sdk                      open the window
          zgirls-sdk dds <picture> [out.dds] [--format dxt5|dxt1|bgra8] [--no-mips] [--size WxH] [--fit cover|contain|stretch]
                                          picture (PNG, JPG, BMP, GIF) -> .dds   (default: DXT5 with mipmaps)
          zgirls-sdk undds <file.dds> [out.png] [--max N]
                                          .dds -> PNG (--max N = the smallest mip level at least N px)
          zgirls-sdk stage <id> --background <picture> [--name "My Stage"] [--out <mods/stages>] [--zip]
                                          [--thumb <picture>] [--width N --height N] [--start1 N --start2 N] [--ambient r,g,b]
                                          [--music-intro stem --music-loop stem --cut-intro] [--divisor N] [--format dxt5|dxt1|bgra8]
                                          [--fit cover|contain|stretch] [--mips] [--shadow N] [--clearance N] [--fov N]
                                          make a custom stage: <id>/<id>.lvl + backdrop .dds + thumbnail + stage.ini (a folder, or <id>.zip with --zip)
          zgirls-sdk art <character> --dir <folder> [--out <folder>] [--pal file.dds ...] [--all-palettes] [--zip] [--list]
                                          extract <character>.foit + .art + .art-pt (+ palettes <character>_<N>p.dds) into PNG frames,
                                          one folder per section: sprites (.art), extras (.art-pt), siluetas (tag 0xBA), and frames.csv
          zgirls-sdk convert <file|folder> --to dds|png|jpg|bmp|tga [--out <folder>] [--like <folder with the original .dds>]
                                          [--format dxt5|dxt1|bgra8] [--mips|--no-mips] [--size WxH] [--fit cover|contain|stretch]
                                          any picture (PNG JPG BMP GIF TGA DDS) -> any other, a whole folder tree at a time (story-mode art, UI...).
                                          --like keeps the format, size and mipmaps of the .dds each picture replaces.
          zgirls-sdk inspect <file...>    describe a .dds, .lvl or stage .zip
    """.trimIndent() + "\n"

    fun run(argv: List<String>, out: PrintStream, err: PrintStream): Int {
        if (argv.isEmpty() || argv[0] in setOf("help", "--help", "-h")) { out.print(help()); return 0 }
        return try {
            val a = Args(argv.drop(1))
            when (argv[0]) {
                "dds" -> dds(a, out)
                "undds" -> undds(a, out)
                "stage" -> stage(a, out)
                "art" -> art(a, out)
                "inspect" -> inspect(a, out)
                "convert" -> convert(a, out)
                else -> { err.println("unknown command '${argv[0]}'"); err.print(help()); 2 }
            }
        } catch (e: UsageError) {
            err.println("error: ${e.message}"); 2
        } catch (e: SdkException) {
            err.println("error: ${e.message}"); 1
        }
    }

    private fun format(a: Args, default: DdsFormat = DdsFormat.DXT5): DdsFormat =
        a.opt("format")?.let { DdsFormat.parse(it)?.takeIf { f -> f.writable } ?: throw UsageError("--format must be dxt5, dxt1 or bgra8") } ?: default

    private fun fit(a: Args, default: FitMode): FitMode =
        a.opt("fit")?.let { FitMode.parse(it) ?: throw UsageError("--fit must be cover, contain or stretch") } ?: default

    private fun sizeOpt(a: Args): Pair<Int, Int>? = a.opt("size")?.let {
        val m = Regex("(\\d+)x(\\d+)", RegexOption.IGNORE_CASE).matchEntire(it) ?: throw UsageError("--size must look like 1024x512")
        m.groupValues[1].toInt() to m.groupValues[2].toInt()
    }

    private fun dds(a: Args, out: PrintStream): Int {
        val src = a.positional.getOrNull(0) ?: throw UsageError("dds: which picture?")
        val dst = File(a.positional.getOrNull(1) ?: (src.substringBeforeLast('.') + ".dds"))
        var img = Images.read(File(src))
        val fmt = format(a)
        sizeOpt(a)?.let { (w, h) ->
            if (w !in 1..16384 || h !in 1..16384) throw UsageError("--size is 1..16384 per side")
            img = Resample.fit(img, w, h, fit(a, FitMode.STRETCH))
        }
        val bytes = Dds.encode(img, fmt, !a.has("no-mips"))
        dst.absoluteFile.parentFile?.mkdirs()
        dst.writeBytes(bytes)
        out.println("${dst.path}: ${img.width}x${img.height} ${fmt.label}${if (a.has("no-mips")) "" else ", ${Dds.mipCount(img.width, img.height, true)} mip levels"}, ${Inspect.humanSize(bytes.size.toLong())}")
        return 0
    }

    private fun undds(a: Args, out: PrintStream): Int {
        val src = File(a.positional.getOrNull(0) ?: throw UsageError("undds: which .dds?"))
        val dst = File(a.positional.getOrNull(1) ?: (src.path.substringBeforeLast('.') + ".png"))
        val img = Dds.decode(src.readBytes(), a.int("max") ?: 0)
        Images.writePng(img, dst)
        out.println("${dst.path}: ${img.width}x${img.height}")
        return 0
    }

    private fun stage(a: Args, out: PrintStream): Int {
        val id = a.positional.getOrNull(0) ?: throw UsageError("stage: which id? (lowercase letters, digits and _)")
        val amb = a.opt("ambient")?.split(',')?.map { it.trim().toIntOrNull() ?: throw UsageError("--ambient must look like 85,96,122") }
        if (amb != null && amb.size != 3) throw UsageError("--ambient must look like 85,96,122")
        val d = StageSpec(id = id)
        val spec = d.copy(
            name = a.opt("name") ?: id,
            width = a.int("width") ?: d.width, height = a.int("height") ?: d.height,
            bottomClearance = a.int("clearance") ?: d.bottomClearance, shadowDist = a.int("shadow") ?: d.shadowDist,
            start1 = a.int("start1") ?: d.start1, start2 = a.int("start2") ?: d.start2,
            ambientR = amb?.get(0) ?: d.ambientR, ambientG = amb?.get(1) ?: d.ambientG, ambientB = amb?.get(2) ?: d.ambientB,
            cameraFov = a.int("fov") ?: d.cameraFov,
            musicIntro = a.opt("music-intro") ?: "", musicLoop = a.opt("music-loop") ?: "", musicInterruptIntro = a.has("cut-intro"),
        )
        val bg = a.opt("background")?.let { Images.read(File(it)) }
        val thumb = a.opt("thumb")?.let { Images.read(File(it)) }
        val opts = StageBuildOptions(format = format(a), mipmaps = a.has("mips"), textureDivisor = a.int("divisor") ?: 1, fit = fit(a, FitMode.COVER))
        val pack = StageMaker.build(spec, bg, thumb, opts)
        val outDir = File(a.opt("out") ?: ".")
        for (w in pack.warnings) out.println("warning: $w")
        if (a.has("zip")) {
            val z = File(outDir, "$id.zip")
            z.absoluteFile.parentFile?.mkdirs()
            z.writeBytes(pack.toZip())
            out.println("${z.path}: stage '$id' (${Inspect.humanSize(z.length())}) - drop it into the game's mods/stages/ folder")
        } else {
            val root = pack.writeTo(outDir)
            out.println("${root.path}: stage '$id' (${pack.files.size} files) - put the folder in the game's mods/stages/")
        }
        val check = StageMaker.check(pack.files, id)
        for (l in check.lines) out.println("  $l")
        return if (check.ok) 0 else 1
    }

    private fun findFile(dir: File, name: String): File? =
        dir.walkTopDown().maxDepth(8).firstOrNull { it.isFile && it.name.equals(name, ignoreCase = true) }

    private fun art(a: Args, out: PrintStream): Int {
        val ch = a.positional.getOrNull(0) ?: throw UsageError("art: which character? (the name of its .foit, e.g. filia)")
        val dir = File(a.opt("dir") ?: ".")
        if (!dir.isDirectory) throw UsageError("--dir ${dir.path} is not a folder")
        val foit = findFile(dir, "$ch.foit") ?: throw SdkException("$ch.foit not found under ${dir.path}")
        val artF = findFile(dir, "$ch.art")
        val ptF = findFile(dir, "$ch.art-pt")
        if (artF == null && ptF == null) throw SdkException("neither $ch.art nor $ch.art-pt found under ${dir.path}")
        val file = ArtFile(foit.readBytes(), artF?.readBytes() ?: ByteArray(0), ptF?.readBytes() ?: ByteArray(0))
        out.print(ArtExtractor.summary(ch, file))
        if (a.has("list")) {
            for (it in ArtExtractor.items(file)) out.println("  ${it.name(ch)}  ${it.record.pixelWidth}x${it.record.pixelHeight}  from ${it.record.sourceFile}  tag 0x%02X".format(it.record.tag))
            return 0
        }
        val pals = ArrayList<Pair<String, Palette>>()
        for (p in a.all("pal")) pals.add((PaletteNames.labelOf(File(p).name, ch) ?: File(p).nameWithoutExtension) to Palette.read(File(p).readBytes()))
        if (pals.isEmpty()) {
            dir.walkTopDown().maxDepth(8).filter { it.isFile && PaletteNames.labelOf(it.name, ch) != null }
                .sortedBy { PaletteNames.labelOf(it.name, ch)!!.dropLast(1).toInt() }
                .forEach { f -> val l = PaletteNames.labelOf(f.name, ch)!!; if (pals.none { it.first == l }) pals.add(l to Palette.read(f.readBytes())) }
        }
        if (pals.isEmpty()) out.println("note: no palette ${ch}_<N>p.dds found: a stand-in palette is used (pass --pal file.dds)")
        else out.println("palettes: ${pals.joinToString(", ") { it.first }}")
        val outDir = File(a.opt("out") ?: "extract")
        val zip = a.has("zip")
        val zipEntries = LinkedHashMap<String, ByteArray>()
        val n = ArtExtractor.extract(ch, file, pals, a.has("all-palettes"), { path, data ->
            if (zip) { zipEntries[path] = data } else { File(outDir, path).also { it.parentFile?.mkdirs() }.writeBytes(data) }
        })
        if (zip) {
            val z = File(outDir, "$ch.zip")
            z.parentFile?.mkdirs()
            z.writeBytes(ZipStore.build(zipEntries))
            out.println("${z.path}: $n frames")
        } else out.println("${File(outDir, ch).path}: $n frames")
        return 0
    }

    private fun convert(a: Args, out: PrintStream): Int {
        val src = File(a.positional.getOrNull(0) ?: throw UsageError("convert: which file or folder?"))
        val to = (a.opt("to") ?: throw UsageError("convert: --to dds|png|jpg|bmp|tga")).lowercase().removePrefix(".").let { if (it == "jpeg") "jpg" else it }
        if (to !in Convert.outputFormats) throw UsageError("--to must be one of ${Convert.outputFormats.joinToString(", ")}")
        val size = sizeOpt(a)
        val fmt = a.opt("format")?.let { format(a) }
        val mips = if (a.has("mips")) true else if (a.has("no-mips")) false else null
        val like = a.opt("like")?.let { File(it).also { f -> if (!f.isDirectory) throw UsageError("--like ${f.path} is not a folder") } }
        val outDir = File(a.opt("out") ?: if (src.isDirectory) src.path.trimEnd('/', '\\') + "_" + to else (src.absoluteFile.parent ?: "."))
        val opts = Convert.Options(to = to, format = fmt, mipmaps = mips, width = size?.first, height = size?.second, fit = fit(a, FitMode.STRETCH))
        val s = Batch.run(src, outDir, opts, like, { out.println(it) })
        out.println("${s.converted} converted, ${s.failed} failed, ${s.skipped} already .$to -> ${outDir.path}")
        return if (s.failed > 0) 1 else 0
    }

    private fun inspect(a: Args, out: PrintStream): Int {
        if (a.positional.isEmpty()) throw UsageError("inspect: which file?")
        var code = 0
        for (p in a.positional) {
            val f = File(p)
            if (!f.isFile) { out.println("$p: no such file"); code = 1; continue }
            out.print(Inspect.describe(f.name, f.readBytes()))
        }
        return code
    }
}
