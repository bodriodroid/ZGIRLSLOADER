package org.bodriodroid.zgirlssdk.core

/** Plain-text reports about the files the SDK makes and reads: what the Inspect tab / `inspect` command show. */
object Inspect {
    fun humanSize(n: Long): String = when {
        n >= 1L shl 20 -> "%.1f MB".format(n / 1048576.0)
        n >= 1L shl 10 -> "%.1f KB".format(n / 1024.0)
        else -> "$n bytes"
    }

    /** Looks at the first bytes (not the name) to decide what the file is. */
    fun describe(fileName: String, data: ByteArray): String {
        val lower = fileName.lowercase()
        return when {
            data.size >= 4 && data.u32(0) == 0x20534444L -> describeDds(fileName, data)
            data.size >= 4 && data[0] == 'P'.code.toByte() && data[1] == 'K'.code.toByte() -> describeZip(fileName, data)
            lower.endsWith(".lvl") -> describeLvl(fileName, data)
            data.size >= 8 && data[1] == 'P'.code.toByte() && data[2] == 'N'.code.toByte() && data[3] == 'G'.code.toByte() ->
                "$fileName: PNG picture, ${humanSize(data.size.toLong())}"
            else -> "$fileName: not a file the SDK knows (${humanSize(data.size.toLong())}); it reads .dds, .lvl, .zip stages and pictures"
        }
    }

    fun describeDds(name: String, data: ByteArray): String {
        val b = StringBuilder()
        try {
            val info = Dds.header(data)
            b.append("$name: DDS ${info}, file ${humanSize(data.size.toLong())}\n")
            if (info.cubeMap) b.append("  cube map (only the first face is read by the game)\n")
            val img = Dds.decode(data, 64)
            var opaque = 0L
            var clear = 0L
            var r = 0L; var g = 0L; var bl = 0L
            for (i in 0 until img.width * img.height) {
                val a = img.data.u8(i * 4 + 3)
                if (a >= 128) opaque++ else clear++
                r += img.data.u8(i * 4); g += img.data.u8(i * 4 + 1); bl += img.data.u8(i * 4 + 2)
            }
            val px = (img.width * img.height).toLong()
            b.append("  average colour (${img.width}x${img.height} preview): ${r / px}, ${g / px}, ${bl / px}   transparent pixels: ${clear * 100 / px}%\n")
            if (info.format == DdsFormat.DXT1 && clear > 0) b.append("  DXT1 with see-through pixels: alpha is only on/off\n")
            if (info.width % 4 != 0 || info.height % 4 != 0) b.append("  note: the size is not a multiple of 4 (fine for the game, GPUs pad the blocks)\n")
        } catch (e: SdkException) {
            b.append("$name: not a usable .dds (${e.message})\n")
        }
        return b.toString()
    }

    fun describeLvl(name: String, data: ByteArray): String {
        val i = Level.parse(String(data, Charsets.UTF_8))
        val b = StringBuilder("$name: stage (level) definition\n")
        b.append("  size ${i.width} x ${i.height}, bottom clearance ${i.bottomClearance}, shadow distance ${i.shadowDist}\n")
        b.append("  fighters start at ${i.start1} and ${i.start2}\n")
        b.append("  backdrop: ${i.background2D.ifEmpty { "(none named)" }}\n")
        b.append("  ambient light ${i.ambient.joinToString(", ")}, camera ${i.cameraFov}\n")
        if (i.musicIntro.isNotEmpty() || i.musicLoop.isNotEmpty()) b.append("  music: intro '${i.musicIntro}' loop '${i.musicLoop}'${if (i.musicCutIntro) " (the loop cuts the intro at FIGHT!)" else ""}\n")
        if (i.start1 !in 0..i.width || i.start2 !in 0..i.width) b.append("  WARNING: a start point is outside the stage\n")
        if (i.start1 >= i.start2) b.append("  WARNING: start 1 should be left of start 2\n")
        return b.toString()
    }

    fun describeZip(name: String, data: ByteArray): String {
        val b = StringBuilder()
        try {
            val files = ZipRead.read(data)
            b.append("$name: zip with ${files.size} file(s), ${humanSize(files.values.sumOf { it.size.toLong() })} unpacked\n")
            for ((p, d) in files) b.append("  $p  (${humanSize(d.size.toLong())})\n")
            val lvl = files.keys.firstOrNull { it.endsWith(".lvl") }
            if (lvl != null) {
                val id = lvl.substringAfterLast('/').removeSuffix(".lvl")
                val c = StageMaker.check(files.entries.associate { it.key to it.value }, id)
                b.append(if (c.ok) "stage '$id': OK\n" else "stage '$id': PROBLEMS\n")
                for (l in c.lines) b.append("  $l\n")
            }
        } catch (e: Exception) {
            b.append("$name: cannot read the zip (${e.message})\n")
        }
        return b.toString()
    }
}
