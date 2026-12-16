package org.bodriodroid.zgirlssdk.core

/**
 * A stage ("level") as the game defines it: a plain-text `<id>.lvl` next to the backdrop texture.  See src/core/level.h of ZGirlsLoader.
 * The numbers are in stage units: x runs 0..width (centre = width/2), the fighters spawn at start1 / start2.
 */
data class StageSpec(
    /** Folder / file name of the stage: lowercase letters, digits and `_`, 1..40 characters. */
    val id: String,
    /** The name the Mods screen and the stage list show (stage.ini `name =`). */
    val name: String = id,
    val width: Int = 3750,
    val height: Int = 2000,
    val bottomClearance: Int = 64,
    val start1: Int = 1675,
    val start2: Int = 2075,
    val shadowDist: Int = 400,
    val ambientR: Int = 85,
    val ambientG: Int = 96,
    val ambientB: Int = 122,
    val cameraFov: Int = 66,
    /** File stems of the stage's own music (as in the game's sound data); empty = none. */
    val musicIntro: String = "",
    val musicLoop: String = "",
    val musicInterruptIntro: Boolean = false,
) {
    val backgroundFile: String get() = "${id}_bg.dds"
    val backgroundPath: String get() = "stages/textures/2D/$backgroundFile"
    val thumbnailFile: String get() = "stage_$id.png"
}

object Level {
    private val ID = Regex("[a-z0-9][a-z0-9_]{0,39}")

    fun validId(id: String) = ID.matches(id)

    /** What is wrong with the spec (empty = fine): the SDK refuses to write a stage that has any of these. */
    fun problems(s: StageSpec): List<String> {
        val p = ArrayList<String>()
        if (!validId(s.id)) p.add("id must be 1-40 characters: lowercase letters, digits and _ (starting with a letter or digit)")
        if (s.name.isBlank() || s.name.any { it == '\n' || it == '\r' }) p.add("name must be one line of text")
        if (s.width !in 640..16384 || s.height !in 360..16384) p.add("stage size must be between 640x360 and 16384x16384")
        if (s.start1 !in 0..s.width || s.start2 !in 0..s.width) p.add("start1 / start2 must be inside the stage (0..width)")
        if (s.bottomClearance < 0) p.add("bottom clearance cannot be negative")
        if (s.shadowDist < 0) p.add("shadow distance cannot be negative")
        for (c in listOf(s.ambientR, s.ambientG, s.ambientB)) if (c !in 0..255) { p.add("ambient light must be 0..255 per channel"); break }
        if (s.cameraFov !in 10..170) p.add("camera field of view must be 10..170")
        for ((label, stem) in listOf("music intro" to s.musicIntro, "music loop" to s.musicLoop)) {
            if (stem.any { it == '#' || it == '\n' || it == '\r' || it == ':' }) p.add("$label: a file stem cannot contain # : or line breaks")
        }
        return p
    }

    /** Things that work but are probably a mistake. */
    fun warnings(s: StageSpec): List<String> {
        val w = ArrayList<String>()
        if (s.start1 >= s.start2) w.add("start1 should be left of start2 (player 1 spawns on the left)")
        if (s.width.toDouble() / s.height !in 1.5..2.2) w.add("stage ratio ${s.width}:${s.height} is far from the game's 3750:2000")
        return w
    }

    /** The `.lvl` text (what the game's parser reads: one `Key: value` or `Key value` per line, `#` starts a comment). */
    fun text(s: StageSpec): String {
        val errs = problems(s)
        if (errs.isNotEmpty()) throw SdkException(errs.first())
        val b = StringBuilder()
        b.append("# ").append(s.name).append(" - made with ZGirlsSDK\n")
        b.append("StageSize: ${s.width} ${s.height}\n")
        b.append("BottomClearance: ${s.bottomClearance}\n")
        b.append("Start1: ${s.start1}\n")
        b.append("Start2: ${s.start2}\n")
        b.append("ShadowDist: ${s.shadowDist}\n")
        b.append("2D ${s.backgroundPath}\n")
        b.append("Light: Amb ${s.ambientR} ${s.ambientG} ${s.ambientB}\n")
        b.append("CAMERA ${s.cameraFov}\n")
        if (s.musicIntro.isNotBlank()) b.append("Music_Intro ${s.musicIntro.trim()}\n")
        if (s.musicLoop.isNotBlank()) b.append("Music_Loop ${s.musicLoop.trim()}\n")
        if (s.musicInterruptIntro) b.append("Music_InterruptIntro 1\n")
        return b.toString()
    }

    /** What a .lvl says (the fields ZGirlsLoader reads; everything else is skipped, like the game's tolerant parser). */
    class Info {
        var width = 3750; var height = 2000
        var bottomClearance = 64
        var start1 = 0; var start2 = 0
        var shadowDist = 400
        var cameraFov = 66.0
        val ambient = intArrayOf(85, 96, 122)
        var background2D = ""
        var musicIntro = ""; var musicLoop = ""; var musicOutro = ""
        var musicCutIntro = false
        val lights = ArrayList<String>()
    }

    fun parse(text: String): Info {
        val info = Info()
        for (raw in text.split('\n')) {
            var line = raw.trim()
            if (line.isEmpty() || line[0] == '#') continue
            val hash = line.indexOf('#')
            if (hash >= 0) line = line.substring(0, hash).trim()
            if (line.isEmpty()) continue
            val colon = line.indexOf(':')
            val key: String
            val tk: List<String>
            if (colon < 0) {
                val all = tokens(line)
                key = all.firstOrNull() ?: ""
                tk = all.drop(1)
            } else {
                key = line.substring(0, colon).trim()
                tk = tokens(line.substring(colon + 1))
            }
            when {
                key == "StageSize" && tk.size >= 2 -> { info.width = tk[0].toIntOrNull() ?: info.width; info.height = tk[1].toIntOrNull() ?: info.height }
                key == "BottomClearance" && tk.isNotEmpty() -> info.bottomClearance = tk[0].toIntOrNull() ?: info.bottomClearance
                key == "Start1" && tk.isNotEmpty() -> info.start1 = tk[0].toIntOrNull() ?: info.start1
                key == "Start2" && tk.isNotEmpty() -> info.start2 = tk[0].toIntOrNull() ?: info.start2
                key == "ShadowDist" && tk.isNotEmpty() -> info.shadowDist = tk[0].toIntOrNull() ?: info.shadowDist
                key == "2D" && tk.isNotEmpty() -> info.background2D = tk[0]
                key == "CAMERA" && tk.isNotEmpty() -> info.cameraFov = tk[0].toDoubleOrNull() ?: info.cameraFov
                key == "Light" && tk.size >= 4 -> {
                    info.lights.add(tk.joinToString(" "))
                    if (tk[0].equals("Amb", ignoreCase = true)) {
                        info.ambient[0] = tk[1].toIntOrNull() ?: 0; info.ambient[1] = tk[2].toIntOrNull() ?: 0; info.ambient[2] = tk[3].toIntOrNull() ?: 0
                    }
                }
                key.length > 6 && key.lowercase().startsWith("music_") && tk.isNotEmpty() -> {
                    val v = tk.joinToString(" ").let { if (it.equals("none", ignoreCase = true)) "" else it }
                    when (key.lowercase()) {
                        "music_intro" -> info.musicIntro = v
                        "music_loop" -> info.musicLoop = v
                        "music_outro" -> info.musicOutro = v
                        "music_interruptintro" -> info.musicCutIntro = (tk[0].toIntOrNull() ?: 0) > 0
                    }
                }
            }
        }
        return info
    }

    private fun tokens(s: String): List<String> = s.split(' ', '\t', ',', '\r').filter { it.isNotEmpty() }
}
