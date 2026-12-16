package org.bodriodroid.zgirlssdk.core

import java.io.File

/** How the backdrop is turned into a texture. */
data class StageBuildOptions(
    val format: DdsFormat = DdsFormat.DXT5,
    val mipmaps: Boolean = false,
    /** The backdrop texture is width/divisor x height/divisor (1 = full size, 2 = half: a quarter of the memory on a phone). */
    val textureDivisor: Int = 1,
    val fit: FitMode = FitMode.COVER,
    /** Size of the select-screen thumbnail (stage_<id>.png). */
    val thumbWidth: Int = 960,
    val thumbHeight: Int = 540,
)

/** Everything a stage is made of, as files in memory: relative path -> bytes.  Written to a folder or a .zip by the frontends. */
class StagePack(val id: String, val files: LinkedHashMap<String, ByteArray>, val warnings: List<String>) {
    /** The files under `<id>/`, the layout of mods/stages/<id>/ in the game folder. */
    fun entries(): Map<String, ByteArray> = files.entries.associate { "$id/${it.key}" to it.value }

    /** Writes `<stagesDir>/<id>/...`; returns the folder.  An existing stage of the same id is replaced file by file. */
    fun writeTo(stagesDir: File): File {
        val root = File(stagesDir, id)
        for ((path, data) in files) {
            val f = File(root, path)
            f.parentFile?.mkdirs()
            f.writeBytes(data)
        }
        return root
    }

    /** A .zip of the stage (named `<id>.zip`: the game unpacks it next to itself and the folder name is the stage id). */
    fun toZip(): ByteArray = ZipStore.build(entries())
}

object StageMaker {
    /**
     * Builds the stage: `<id>.lvl`, `stage.ini`, the backdrop as .dds, a PNG thumbnail.  `background` null = a plain gradient in the ambient colour
     * (a stage you can walk around in while the real picture is not ready).  `thumbnail` null = made from the backdrop.
     */
    fun build(spec: StageSpec, background: RgbaImage?, thumbnail: RgbaImage? = null, options: StageBuildOptions = StageBuildOptions()): StagePack {
        val errs = Level.problems(spec)
        if (errs.isNotEmpty()) throw SdkException(errs.first())
        if (options.textureDivisor !in 1..16) throw SdkException("texture divisor must be 1..16")
        val warnings = ArrayList(Level.warnings(spec))
        val files = LinkedHashMap<String, ByteArray>()

        val texW = maxOf(16, spec.width / options.textureDivisor)
        val texH = maxOf(16, spec.height / options.textureDivisor)
        val bg = if (background != null) Resample.fit(background, texW, texH, options.fit) else gradient(texW, texH, spec)
        if (background == null) warnings.add("no backdrop picture given: a plain gradient was used")
        if (background != null && Math.abs(background.width.toDouble() / background.height - spec.width.toDouble() / spec.height) > 0.02 && options.fit == FitMode.STRETCH)
            warnings.add("the picture is ${background.width}x${background.height}: stretching it to ${spec.width}:${spec.height} distorts it (try cover or contain)")

        files["${spec.id}.lvl"] = Level.text(spec).toByteArray(Charsets.UTF_8)
        files["stage.ini"] = "name = ${spec.name.trim()}\n".toByteArray(Charsets.UTF_8)
        files[spec.thumbnailFile] = Png.encode(Resample.fit(thumbnail ?: bg, options.thumbWidth, options.thumbHeight, FitMode.COVER))
        files[spec.backgroundPath] = Dds.encode(bg, options.format, options.mipmaps)
        return StagePack(spec.id, files, warnings)
    }

    /** A vertical gradient from a darker to a lighter shade of the stage's ambient colour. */
    fun gradient(w: Int, h: Int, spec: StageSpec): RgbaImage {
        val d = ByteArray(w * h * 4)
        for (y in 0 until h) {
            val t = y.toDouble() / (h - 1).coerceAtLeast(1)
            val k = 0.35 + 0.65 * t
            val r = (spec.ambientR * k).toInt().coerceIn(0, 255)
            val g = (spec.ambientG * k).toInt().coerceIn(0, 255)
            val b = (spec.ambientB * k).toInt().coerceIn(0, 255)
            for (x in 0 until w) {
                val p = (y * w + x) * 4
                d[p] = r.toByte(); d[p + 1] = g.toByte(); d[p + 2] = b.toByte(); d[p + 3] = -1
            }
        }
        return RgbaImage(w, h, d)
    }

    /** Reads a stage back (what the game will see): the .lvl, whether its backdrop exists and decodes. */
    class Check(val ok: Boolean, val lines: List<String>)

    fun check(files: Map<String, ByteArray>, id: String): Check {
        val lines = ArrayList<String>()
        var ok = true
        fun bad(m: String) { ok = false; lines.add("ERROR $m") }
        val lvl = files["$id.lvl"] ?: files.entries.firstOrNull { it.key.endsWith(".lvl") }?.value
        if (lvl == null) { bad("no .lvl file"); return Check(false, lines) }
        val info = Level.parse(String(lvl, Charsets.UTF_8))
        lines.add("lvl: stage ${info.width}x${info.height}, start ${info.start1}/${info.start2}, ambient ${info.ambient.joinToString(",")}")
        if (info.start1 !in 0..info.width || info.start2 !in 0..info.width) bad("start points outside the stage")
        if (info.background2D.isEmpty()) bad("the .lvl names no 2D backdrop")
        else {
            val name = info.background2D.substringAfterLast('/')
            val entry = files.entries.firstOrNull { it.key.substringAfterLast('/').equals(name, ignoreCase = true) }
            if (entry == null) bad("backdrop $name is not in the stage")
            else try {
                val dds = Dds.header(entry.value)
                lines.add("backdrop $name: $dds")
                if (dds.format == DdsFormat.UNKNOWN) bad("backdrop format unknown")
            } catch (e: SdkException) { bad("backdrop $name: ${e.message}") }
        }
        if (files.keys.none { it.substringAfterLast('/').startsWith("stage_$id.") }) lines.add("note: no select-screen thumbnail (stage_$id.png)")
        return Check(ok, lines)
    }
}
