package org.bodriodroid.zgirlssdk.app

import android.app.Activity
import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.text.InputType
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Spinner
import android.widget.TextView
import org.bodriodroid.zgirlssdk.core.*

/** ZGirlsSDK for Android: the same tools as the PC build, driven by the system file picker (no storage permission needed). */
class MainActivity : Activity() {
    private val callbacks = HashMap<Int, (Intent?) -> Unit>()
    private var nextCode = 100
    private lateinit var content: FrameLayout
    private val tabViews = ArrayList<View>()
    private val tabButtons = ArrayList<Button>()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setBackgroundColor(BG) }
        content = FrameLayout(this)
        root.addView(content, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f))
        val nav = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setBackgroundColor(0xFF23232B.toInt()) }
        val tabs = listOf(
            Lang.t("Convert", "Convertir") to ConvertTab(this),
            Lang.t("Stages", "Niveles") to StageTab(this),
            Lang.t("Art", "Art") to ArtTab(this),
            Lang.t("Inspect", "Inspector") to InspectTab(this),
        )
        for ((i, p) in tabs.withIndex()) {
            val b = Button(this).apply { text = p.first; setAllCaps(false); setOnClickListener { show(i) } }
            nav.addView(b, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
            tabButtons.add(b)
            tabViews.add(p.second.root)
            content.addView(p.second.root, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        }
        root.addView(nav, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT))
        setContentView(root)
        show(0)
    }

    private fun show(index: Int) {
        for ((i, v) in tabViews.withIndex()) v.visibility = if (i == index) View.VISIBLE else View.GONE
        for ((i, b) in tabButtons.withIndex()) b.alpha = if (i == index) 1f else 0.55f
    }

    // ------------------------------------------------------------------------------------------------ system file picker

    @Suppress("DEPRECATION")
    private fun launch(intent: Intent, cb: (Intent?) -> Unit) {
        val code = nextCode++
        callbacks[code] = cb
        startActivityForResult(intent, code)
    }

    @Suppress("DEPRECATION")
    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        val cb = callbacks.remove(requestCode) ?: return
        cb(if (resultCode == RESULT_OK) data else null)
    }

    fun pickFiles(multiple: Boolean, mime: String = "*/*", cb: (List<Uri>) -> Unit) {
        val i = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = mime
            putExtra(Intent.EXTRA_ALLOW_MULTIPLE, multiple)
        }
        launch(i) { d ->
            if (d == null) return@launch
            val list = ArrayList<Uri>()
            d.clipData?.let { c -> for (k in 0 until c.itemCount) list.add(c.getItemAt(k).uri) }
            if (list.isEmpty()) d.data?.let { list.add(it) }
            if (list.isNotEmpty()) cb(list)
        }
    }

    fun pickTree(cb: (SafDir) -> Unit) {
        val i = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).apply {
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
        }
        launch(i) { d ->
            val uri = d?.data ?: return@launch
            try { contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION) } catch (e: Exception) { /* a one-time grant still works */ }
            cb(SafDir.fromTree(contentResolver, uri))
        }
    }

    fun nameOf(uri: Uri): String {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) c.getString(0)?.let { return it }
        }
        return uri.lastPathSegment?.substringAfterLast('/') ?: "file"
    }

    fun readUri(uri: Uri): ByteArray = (contentResolver.openInputStream(uri) ?: throw SdkException("cannot read ${nameOf(uri)}")).use { it.readBytes() }

    companion object {
        const val BG = 0xFF17171C.toInt()
        const val ACCENT = 0xFFE8483B.toInt()
    }
}

// ---------------------------------------------------------------------------------------------------- tab plumbing

/** A scrolling form with a log at the bottom. */
private abstract class Tab(val a: MainActivity) {
    val root = ScrollView(a)
    protected val col = LinearLayout(a).apply { orientation = LinearLayout.VERTICAL }
    private val logView = TextView(a).apply { typeface = Typeface.MONOSPACE; setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f); setTextColor(0xFFCFCFD6.toInt()); setTextIsSelectable(true) }
    private val logLines = ArrayDeque<String>()

    init {
        val pad = dp(14)
        col.setPadding(pad, pad, pad, pad)
        root.addView(col, ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT))
        root.isFillViewport = true
    }

    protected fun finishLayout() { col.addView(logView) }

    fun dp(v: Int) = (v * a.resources.displayMetrics.density).toInt()

    protected fun title(text: String) = col.addView(TextView(a).apply {
        this.text = text; setTextColor(Color.WHITE); setTextSize(TypedValue.COMPLEX_UNIT_SP, 20f); setPadding(0, 0, 0, dp(8))
    })

    protected fun note(text: String) = col.addView(TextView(a).apply { this.text = text; setTextColor(0xFFB5B5BE.toInt()); setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f); setPadding(0, 0, 0, dp(8)) })

    protected fun label(text: String) = col.addView(TextView(a).apply { this.text = text; setTextColor(0xFFCFCFD6.toInt()); setPadding(0, dp(10), 0, dp(2)) })

    protected fun status(text: String = ""): TextView = TextView(a).apply { this.text = text; setTextColor(0xFF8FD18F.toInt()); setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f) }.also { col.addView(it) }

    protected fun button(text: String, accent: Boolean = false, onClick: (Button) -> Unit): Button =
        Button(a).apply {
            this.text = text; setAllCaps(false)
            if (accent) setBackgroundColor(MainActivity.ACCENT)
            setOnClickListener { onClick(this) }
        }.also { col.addView(it, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)) }

    protected fun edit(hint: String, value: String = "", number: Boolean = false): EditText = EditText(a).apply {
        this.hint = hint; setText(value); setTextColor(Color.WHITE); setHintTextColor(0xFF77777F.toInt()); setSingleLine()
        if (number) inputType = InputType.TYPE_CLASS_NUMBER
    }.also { col.addView(it, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)) }

    protected fun spinner(vararg items: String): Spinner = Spinner(a).apply {
        adapter = ArrayAdapter(a, android.R.layout.simple_spinner_item, items).also { it.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item) }
    }.also { col.addView(it, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)) }

    protected fun check(text: String, on: Boolean = false): CheckBox = CheckBox(a).apply { this.text = text; isChecked = on; setTextColor(Color.WHITE) }
        .also { col.addView(it) }

    fun log(s: String) = a.runOnUiThread {
        logLines.addLast(s)
        while (logLines.size > 300) logLines.removeFirst()
        logView.text = logLines.joinToString("\n")
    }

    fun clearLog() = a.runOnUiThread { logLines.clear(); logView.text = "" }

    /** Runs `work` off the UI thread with the button disabled; every failure ends up in the log. */
    protected fun runWork(b: Button, work: () -> Unit) {
        b.isEnabled = false
        clearLog()
        Thread {
            try { work() }
            catch (e: SdkException) { log("ERROR: ${e.message}") }
            catch (e: OutOfMemoryError) { log("ERROR: out of memory (the picture is too large for this device)") }
            catch (e: Exception) { log("ERROR: $e") }
            finally { a.runOnUiThread { b.isEnabled = true } }
        }.start()
    }

    protected fun int(e: EditText, def: Int): Int = e.text.toString().trim().toIntOrNull() ?: def
}

// ---------------------------------------------------------------------------------------------------- convert

private class ConvertTab(a: MainActivity) : Tab(a) {
    private var files: List<Uri> = emptyList()
    private var inTree: SafDir? = null
    private var outTree: SafDir? = null
    private var likeTree: SafDir? = null

    init {
        title(Lang.t("Convert pictures", "Convertir imágenes"))
        note(Lang.t("Any picture (PNG, JPG, BMP, GIF, WebP, TGA, DDS) to .dds, or .dds back to a picture. A whole folder at a time keeps its sub-folders.",
            "Cualquier imagen (PNG, JPG, BMP, GIF, WebP, TGA, DDS) a .dds, o de .dds a imagen. Una carpeta entera conserva sus subcarpetas."))
        val inInfo = TextView(a).apply { setTextColor(0xFF8FD18F.toInt()) }
        button(Lang.t("Pick pictures...", "Elegir imágenes...")) { a.pickFiles(true) { files = it; inTree = null; inInfo.text = "${it.size} " + Lang.t("file(s)", "archivo(s)") } }
        button(Lang.t("Pick a folder...", "Elegir una carpeta...")) { a.pickTree { inTree = it; files = emptyList(); inInfo.text = Lang.t("folder chosen", "carpeta elegida") } }
        col.addView(inInfo)
        val outInfo = status()
        button(Lang.t("Output folder...", "Carpeta de salida...")) { a.pickTree { outTree = it; outInfo.text = Lang.t("output folder chosen", "carpeta de salida elegida") } }
        label(Lang.t("Convert to", "Convertir a"))
        val to = spinner("dds", "png", "jpg", "tga")
        label(Lang.t(".dds format", "Formato .dds"))
        val fmt = spinner(Lang.t("like the original / DXT5", "como el original / DXT5"), "DXT5", "DXT1", "BGRA8")
        label("Mipmaps")
        val mips = spinner(Lang.t("like the original / yes", "como el original / sí"), Lang.t("yes", "sí"), "no")
        label(Lang.t("Size (empty = keep)", "Tamaño (vacío = igual)"))
        val w = edit(Lang.t("width", "ancho"), number = true)
        val h = edit(Lang.t("height", "alto"), number = true)
        label(Lang.t("If the shape changes", "Si la forma cambia"))
        val fit = spinner("stretch", "cover", "contain")
        val likeInfo = status()
        button(Lang.t("Originals folder (optional): keep their format and size", "Carpeta de originales (opcional): conservar su formato y tamaño")) {
            a.pickTree { likeTree = it; likeInfo.text = Lang.t("originals chosen", "originales elegidos") }
        }
        button(Lang.t("Convert", "Convertir"), accent = true) { b ->
            val out = outTree
            if (out == null || (files.isEmpty() && inTree == null)) { log(Lang.t("Pick the pictures (or a folder) and an output folder first.", "Elige las imágenes (o una carpeta) y una carpeta de salida primero.")); return@button }
            val target = to.selectedItem as String
            val like = likeTree
            val fm = FitMode.parse(fit.selectedItem as String) ?: FitMode.STRETCH
            val fo = when (fmt.selectedItemPosition) { 1 -> DdsFormat.DXT5; 2 -> DdsFormat.DXT1; 3 -> DdsFormat.BGRA8; else -> null }
            val mo = when (mips.selectedItemPosition) { 1 -> true; 2 -> false; else -> null }
            val ww = w.text.toString().trim().toIntOrNull()
            val hh = h.text.toString().trim().toIntOrNull()
            val pickedFiles = files
            val tree = inTree
            runWork(b) {
                val inputs = ArrayList<Pair<String, () -> ByteArray>>()
                for (u in pickedFiles) inputs.add(a.nameOf(u) to { a.readUri(u) })
                if (tree != null) for ((rel, e, dir) in tree.walk()) if (Convert.isPicture(e.name)) inputs.add(rel to { dir.read(e) })
                var reference: ((String) -> ByteArray?)? = null
                if (like != null && target == "dds") {
                    val originals = like.walk().filter { it.second.name.endsWith(".dds", true) }
                    val byPath = originals.associateBy { it.first.lowercase() }
                    val byName = HashMap<String, Triple<String, SafDir.Entry, SafDir>>()
                    for (o in originals) byName.putIfAbsent(o.second.name.lowercase(), o)
                    reference = { rel ->
                        val want = Convert.withExtension(rel, "dds").lowercase()
                        (byPath[want] ?: byName[want.substringAfterLast('/')])?.let { it.third.read(it.second) }
                    }
                }
                val opts = Convert.Options(to = target, format = fo, mipmaps = mo, width = ww, height = hh, fit = fm, reference = reference)
                var ok = 0
                var bad = 0
                for ((rel, read) in inputs) {
                    if (Convert.extensionOf(rel) == target) continue
                    try {
                        val r = Convert.convert(rel, read(), opts, AndroidCodec)
                        out.write(r.name, r.bytes)
                        ok++
                        log("$rel -> ${r.name}${if (r.note.isNotEmpty()) "  (${r.note})" else ""}")
                    } catch (e: SdkException) { bad++; log("$rel: ${e.message}") }
                }
                log("$ok " + Lang.t("converted", "convertidas") + ", $bad " + Lang.t("failed", "con error"))
            }
        }
        finishLayout()
    }
}

// ---------------------------------------------------------------------------------------------------- stage maker

private class StageTab(a: MainActivity) : Tab(a) {
    private var bgUri: Uri? = null
    private var thumbUri: Uri? = null
    private var outTree: SafDir? = null

    init {
        title(Lang.t("Stage (level) maker", "Creador de niveles"))
        note(Lang.t("Makes <id>/<id>.lvl + backdrop .dds + thumbnail + stage.ini and <id>.zip. Pick the game's mods/stages folder as the output, or share the .zip.",
            "Crea <id>/<id>.lvl + fondo .dds + miniatura + stage.ini y <id>.zip. Elige como salida la carpeta mods/stages del juego, o comparte el .zip."))
        val id = edit("id (a-z 0-9 _)", "my_stage")
        val name = edit(Lang.t("name", "nombre"), "My Stage")
        val bgInfo = status()
        button(Lang.t("Backdrop picture...", "Imagen de fondo...")) { a.pickFiles(false, "image/*") { bgUri = it[0]; bgInfo.text = a.nameOf(it[0]) } }
        val thInfo = status()
        button(Lang.t("Thumbnail (optional)...", "Miniatura (opcional)...")) { a.pickFiles(false, "image/*") { thumbUri = it[0]; thInfo.text = a.nameOf(it[0]) } }
        val outInfo = status()
        button(Lang.t("Output folder (mods/stages)...", "Carpeta de salida (mods/stages)...")) { a.pickTree { outTree = it; outInfo.text = Lang.t("output folder chosen", "carpeta de salida elegida") } }
        label(Lang.t("Stage size", "Tamaño del nivel"))
        val width = edit("3750", "3750", number = true)
        val height = edit("2000", "2000", number = true)
        label(Lang.t("Start of player 1 / player 2", "Inicio del jugador 1 / jugador 2"))
        val s1 = edit("1675", "1675", number = true)
        val s2 = edit("2075", "2075", number = true)
        label(Lang.t("Ambient light R / G / B", "Luz ambiente R / G / B"))
        val ar = edit("85", "85", number = true)
        val ag = edit("96", "96", number = true)
        val ab = edit("122", "122", number = true)
        label(Lang.t("Music (file stems, optional)", "Música (nombres de archivo, opcional)"))
        val mi = edit("intro")
        val ml = edit("loop")
        val cut = check(Lang.t("the loop cuts the intro at FIGHT!", "el loop corta la intro en FIGHT!"))
        label(Lang.t("Texture divisor (2 = half size, a quarter of the memory)", "Divisor de textura (2 = mitad, un cuarto de memoria)"))
        val div = spinner("1", "2", "4", "8")
        label(Lang.t("If the picture's shape differs", "Si la forma de la imagen difiere"))
        val fit = spinner("cover", "contain", "stretch")
        val zip = check(Lang.t("also make <id>.zip", "además crear <id>.zip"), true)
        button(Lang.t("Create stage", "Crear nivel"), accent = true) { b ->
            val out = outTree
            if (out == null) { log(Lang.t("Pick an output folder first.", "Elige primero una carpeta de salida.")); return@button }
            val d = StageSpec(id = id.text.toString().trim())
            val spec = d.copy(
                name = name.text.toString().trim().ifEmpty { d.id },
                width = int(width, d.width), height = int(height, d.height), start1 = int(s1, d.start1), start2 = int(s2, d.start2),
                ambientR = int(ar, d.ambientR), ambientG = int(ag, d.ambientG), ambientB = int(ab, d.ambientB),
                musicIntro = mi.text.toString().trim(), musicLoop = ml.text.toString().trim(), musicInterruptIntro = cut.isChecked,
            )
            val opts = StageBuildOptions(textureDivisor = (div.selectedItem as String).toInt(), fit = FitMode.parse(fit.selectedItem as String) ?: FitMode.COVER)
            val bg = bgUri
            val th = thumbUri
            val wantZip = zip.isChecked
            runWork(b) {
                val bgImg = bg?.let { Convert.read(a.nameOf(it), a.readUri(it), AndroidCodec) }
                val thImg = th?.let { Convert.read(a.nameOf(it), a.readUri(it), AndroidCodec) }
                val pack = StageMaker.build(spec, bgImg, thImg, opts)
                for (w in pack.warnings) log("warning: $w")
                for ((path, bytes) in pack.files) { out.write("${spec.id}/$path", bytes); log("${spec.id}/$path") }
                if (wantZip) { out.write("${spec.id}.zip", pack.toZip()); log("${spec.id}.zip") }
                for (l in StageMaker.check(pack.files, spec.id).lines) log("  $l")
            }
        }
        finishLayout()
    }
}

// ---------------------------------------------------------------------------------------------------- art / art-pt extractor

private class ArtTab(a: MainActivity) : Tab(a) {
    private var dataTree: SafDir? = null
    private var outTree: SafDir? = null
    private var listing: List<Triple<String, SafDir.Entry, SafDir>> = emptyList()

    init {
        title(Lang.t("Art / art-pt extractor", "Extractor art / art-pt"))
        note(Lang.t("Reads <character>.foit + .art + .art-pt (+ palettes <character>_<N>p.dds) and writes every frame as a PNG in its section: sprites (.art), extras (.art-pt), siluetas (tag 0xBA), plus frames.csv.",
            "Lee <personaje>.foit + .art + .art-pt (+ paletas <personaje>_<N>p.dds) y escribe cada frame como PNG en su sección: sprites (.art), extras (.art-pt), siluetas (tag 0xBA), más frames.csv."))
        val dataInfo = status()
        val character = edit(Lang.t("character (name of its .foit, e.g. filia)", "personaje (nombre de su .foit, ej. filia)"))
        button(Lang.t("Folder with the character data...", "Carpeta con los datos del personaje...")) {
            a.pickTree { t ->
                dataTree = t
                dataInfo.text = Lang.t("scanning...", "escaneando...")
                Thread {
                    val all = t.walk()
                    listing = all
                    val foits = all.filter { it.second.name.endsWith(".foit", true) }.map { it.second.name.substringBeforeLast('.') }
                    a.runOnUiThread {
                        dataInfo.text = if (foits.isEmpty()) Lang.t("no .foit files found", "no se encontraron .foit") else Lang.t("characters: ", "personajes: ") + foits.joinToString(", ")
                        if (foits.size == 1 && character.text.isEmpty()) character.setText(foits[0])
                    }
                }.start()
            }
        }
        val outInfo = status()
        button(Lang.t("Output folder...", "Carpeta de salida...")) { a.pickTree { outTree = it; outInfo.text = Lang.t("output folder chosen", "carpeta de salida elegida") } }
        val all = check(Lang.t("all palettes (default: the first only)", "todas las paletas (por defecto solo la primera)"))
        val zip = check(Lang.t("pack everything in <character>.zip (much faster to write)", "empaquetar todo en <personaje>.zip (mucho más rápido)"), true)
        button(Lang.t("Scan frames per section", "Escanear frames por sección")) { b ->
            val ch = character.text.toString().trim()
            val files = charFiles(ch) ?: return@button
            runWork(b) { log(ArtExtractor.summary(ch, load(files)).trimEnd()) }
        }
        button(Lang.t("Extract", "Extraer"), accent = true) { b ->
            val ch = character.text.toString().trim()
            val out = outTree
            val files = charFiles(ch) ?: return@button
            if (out == null) { log(Lang.t("Pick an output folder first.", "Elige primero una carpeta de salida.")); return@button }
            val wantZip = zip.isChecked
            val allPals = all.isChecked
            runWork(b) {
                val art = load(files)
                log(ArtExtractor.summary(ch, art).trimEnd())
                val pals = ArrayList<Pair<String, Palette>>()
                for ((label, e, dir) in files.palettes.sortedBy { it.first.dropLast(1).toInt() }) pals.add(label to Palette.read(dir.read(e)))
                log(if (pals.isEmpty()) "no palette ${ch}_<N>p.dds found: a stand-in palette is used" else "palettes: ${pals.joinToString(", ") { it.first }}")
                val zipEntries = LinkedHashMap<String, ByteArray>()
                val n = ArtExtractor.extract(ch, art, pals, allPals, { path, data -> if (wantZip) { zipEntries[path] = data } else { out.write(path, data) } }) { done, total ->
                    if (done % 25 == 0 || done == total) log("$done / $total")
                    true
                }
                if (wantZip) out.write("$ch.zip", ZipStore.build(zipEntries))
                log("$n frames" + if (wantZip) " -> $ch.zip" else " -> $ch/")
            }
        }
        finishLayout()
    }

    private class CharFiles(
        val foit: Pair<SafDir.Entry, SafDir>,
        val art: Pair<SafDir.Entry, SafDir>?,
        val pt: Pair<SafDir.Entry, SafDir>?,
        val palettes: List<Triple<String, SafDir.Entry, SafDir>>,
    )

    /** The files of one character in the picked folder, or null (with a message in the log). */
    private fun charFiles(ch: String): CharFiles? {
        if (dataTree == null) { log(Lang.t("Pick the folder with the character data first.", "Elige primero la carpeta con los datos del personaje.")); return null }
        if (ch.isEmpty()) { log(Lang.t("Type the character name (the name of its .foit).", "Escribe el nombre del personaje (el de su .foit).")); return null }
        fun find(name: String) = listing.firstOrNull { it.second.name.equals(name, true) }?.let { it.second to it.third }
        val foit = find("$ch.foit") ?: run { log("$ch.foit " + Lang.t("not found in that folder", "no está en esa carpeta")); return null }
        val art = find("$ch.art")
        val pt = find("$ch.art-pt")
        if (art == null && pt == null) { log("$ch.art / $ch.art-pt " + Lang.t("not found", "no encontrados")); return null }
        val pals = listing.mapNotNull { (_, e, d) -> PaletteNames.labelOf(e.name, ch)?.let { Triple(it, e, d) } }.distinctBy { it.first }
        return CharFiles(foit, art, pt, pals)
    }

    private fun load(f: CharFiles) = ArtFile(
        f.foit.second.read(f.foit.first),
        f.art?.let { it.second.read(it.first) } ?: ByteArray(0),
        f.pt?.let { it.second.read(it.first) } ?: ByteArray(0),
    )
}

// ---------------------------------------------------------------------------------------------------- inspector

private class InspectTab(a: MainActivity) : Tab(a) {
    init {
        title(Lang.t("Inspector", "Inspector"))
        note(Lang.t("Describes a .dds, a .lvl or a stage .zip.", "Describe un .dds, un .lvl o un .zip de nivel."))
        button(Lang.t("Pick a file...", "Elegir un archivo...")) { b ->
            a.pickFiles(false) { uris ->
                runWork(b) {
                    val u = uris[0]
                    val bytes = a.readUri(u)
                    for (line in Inspect.describe(a.nameOf(u), bytes).trimEnd().lines()) log(line)
                }
            }
        }
        finishLayout()
    }
}
