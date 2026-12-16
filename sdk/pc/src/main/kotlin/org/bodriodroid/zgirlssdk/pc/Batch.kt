package org.bodriodroid.zgirlssdk.pc

import org.bodriodroid.zgirlssdk.core.Convert
import org.bodriodroid.zgirlssdk.core.SdkException
import java.io.File

/** Converts a picture or a whole folder tree (the game's story-mode, UI or stage art), keeping the sub-folders. */
object Batch {
    class Summary(val converted: Int, val failed: Int, val skipped: Int)

    /**
     * `input` = a file or a folder.  Output goes under `outDir` with the same relative paths (and the new extension).
     * `like` = a folder with the original .dds files: each picture is matched to the original of the same relative path (or, failing that, the same
     * file name anywhere in it) and takes its format, size and mipmaps.
     */
    fun run(input: File, outDir: File, o: Convert.Options, likeDir: File?, log: (String) -> Unit, cancelled: () -> Boolean = { false }): Summary {
        if (!input.exists()) throw SdkException("${input.path}: not found")
        val files: List<Pair<String, File>> = if (input.isFile) listOf(input.name to input) else {
            val root = input.absoluteFile.normalize()
            val outAbs = outDir.absoluteFile.normalize()
            root.walkTopDown().maxDepth(32)
                .filter { it.isFile && Convert.isPicture(it.name) && !it.absoluteFile.normalize().startsWith(outAbs) }
                .map { it.relativeTo(root).path.replace(File.separatorChar, '/') to it }
                .sortedBy { it.first }.toList()
        }
        val byName: Map<String, File> = if (likeDir != null && likeDir.isDirectory) {
            val m = HashMap<String, File>()
            likeDir.walkTopDown().maxDepth(32).filter { it.isFile && it.extension.equals("dds", true) }.forEach { m.putIfAbsent(it.name.lowercase(), it) }
            m
        } else emptyMap()
        val opts = if (likeDir == null || o.to != "dds") o else Convert.Options(
            o.to, o.format, o.mipmaps, o.width, o.height, o.fit,
            reference = { rel ->
                val exact = File(likeDir, Convert.withExtension(rel, "dds"))
                (if (exact.isFile) exact else byName[Convert.withExtension(rel, "dds").substringAfterLast('/').lowercase()])?.readBytes()
            },
        )
        var ok = 0
        var bad = 0
        var skipped = 0
        for ((rel, f) in files) {
            if (cancelled()) { log("cancelled"); break }
            if (Convert.extensionOf(rel) == o.to.lowercase() || (o.to == "jpg" && Convert.extensionOf(rel) == "jpeg")) { skipped++; continue }
            try {
                val r = Convert.convert(rel, f.readBytes(), opts, AwtCodec)
                val dst = File(outDir, r.name)
                dst.absoluteFile.parentFile?.mkdirs()
                dst.writeBytes(r.bytes)
                ok++
                log("$rel -> ${r.name}${if (r.note.isNotEmpty()) "   (${r.note})" else ""}")
            } catch (e: SdkException) {
                bad++
                log("$rel: ${e.message}")
            } catch (e: OutOfMemoryError) {
                bad++
                log("$rel: out of memory (the picture is too large for this Java heap; run with -Xmx2g)")
            }
        }
        return Summary(ok, bad, skipped)
    }
}
