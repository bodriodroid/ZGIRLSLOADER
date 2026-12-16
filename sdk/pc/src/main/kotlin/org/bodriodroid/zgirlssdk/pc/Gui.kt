package org.bodriodroid.zgirlssdk.pc

import org.bodriodroid.zgirlssdk.core.*
import java.awt.BorderLayout
import java.awt.Dimension
import java.awt.Font
import java.awt.GridBagConstraints
import java.awt.GridBagLayout
import java.awt.Insets
import java.io.File
import javax.swing.*

/** The desktop window: the same tools as the command line, with file pickers and a log. */
object Gui {
    private fun t(en: String, es: String) = Lang.t(en, es)

    fun open() {
        SwingUtilities.invokeLater {
            try { UIManager.setLookAndFeel(UIManager.getSystemLookAndFeelClassName()) } catch (e: Exception) {}
            val f = JFrame("ZGirlsSDK ${Cli.VERSION}")
            f.defaultCloseOperation = JFrame.EXIT_ON_CLOSE
            val tabs = JTabbedPane()
            tabs.addTab(t("Convert pictures", "Convertir imágenes"), ConvertTab())
            tabs.addTab(t("Stage maker", "Creador de niveles"), StageTab())
            tabs.addTab(t("Art extractor", "Extractor art / art-pt"), ArtTab())
            tabs.addTab(t("Inspect", "Inspector"), InspectTab())
            f.contentPane.add(tabs)
            f.size = Dimension(900, 720)
            f.setLocationRelativeTo(null)
            f.isVisible = true
        }
    }

    // ------------------------------------------------------------------------------------------------ widgets

    private class Form : JPanel(GridBagLayout()) {
        private var row = 0
        fun row(label: String, c: JComponent, wide: Boolean = true) {
            val l = GridBagConstraints().apply { gridx = 0; gridy = row; anchor = GridBagConstraints.WEST; insets = Insets(3, 6, 3, 6) }
            add(JLabel(label), l)
            val r = GridBagConstraints().apply { gridx = 1; gridy = row; fill = if (wide) GridBagConstraints.HORIZONTAL else GridBagConstraints.NONE; weightx = 1.0; anchor = GridBagConstraints.WEST; insets = Insets(3, 6, 3, 6) }
            add(c, r)
            row++
        }
    }

    /** A text field with a "Browse..." button. */
    private class PathField(private val dirsOnly: Boolean, private val filesAndDirs: Boolean = false) : JPanel(BorderLayout(4, 0)) {
        val field = JTextField(36)
        init {
            add(field, BorderLayout.CENTER)
            val b = JButton(t("Browse...", "Elegir..."))
            b.addActionListener {
                val fc = JFileChooser(field.text.takeIf { it.isNotBlank() }?.let { File(it).let { f -> if (f.isDirectory) f else f.parentFile } })
                fc.fileSelectionMode = if (filesAndDirs) JFileChooser.FILES_AND_DIRECTORIES else if (dirsOnly) JFileChooser.DIRECTORIES_ONLY else JFileChooser.FILES_ONLY
                if (fc.showOpenDialog(this) == JFileChooser.APPROVE_OPTION) field.text = fc.selectedFile.path
            }
            add(b, BorderLayout.EAST)
        }
        val text: String get() = field.text.trim()
        val file: File? get() = text.takeIf { it.isNotEmpty() }?.let { File(it) }
    }

    private class Log : JScrollPane(JTextArea().also { it.isEditable = false; it.font = Font(Font.MONOSPACED, Font.PLAIN, 12) }) {
        private val area get() = viewport.view as JTextArea
        fun println(s: String) = SwingUtilities.invokeLater { area.append(s + "\n"); area.caretPosition = area.document.length }
        fun clear() = SwingUtilities.invokeLater { area.text = "" }
        init { preferredSize = Dimension(600, 220) }
    }

    private fun runAsync(button: JButton, log: Log, work: () -> Unit) {
        button.isEnabled = false
        Thread {
            try { work() }
            catch (e: SdkException) { log.println("ERROR: ${e.message}") }
            catch (e: OutOfMemoryError) { log.println("ERROR: out of memory (start with  java -Xmx2g -jar zgirls-sdk.jar)") }
            catch (e: Exception) { log.println("ERROR: $e") }
            finally { SwingUtilities.invokeLater { button.isEnabled = true } }
        }.start()
    }

    private fun intOr(f: JTextField, def: Int): Int = f.text.trim().toIntOrNull() ?: def

    private fun layoutTab(form: Form, buttons: JComponent, log: Log): JPanel {
        val p = JPanel(BorderLayout(6, 6))
        p.border = BorderFactory.createEmptyBorder(8, 8, 8, 8)
        val top = JPanel(BorderLayout())
        top.add(form, BorderLayout.CENTER)
        top.add(buttons, BorderLayout.SOUTH)
        p.add(top, BorderLayout.NORTH)
        p.add(log, BorderLayout.CENTER)
        return p
    }

    private fun single(b: JButton): JPanel = JPanel().also { it.add(b) }

    // ------------------------------------------------------------------------------------------------ tabs

    private class ConvertTab : JPanel(BorderLayout()) {
        init {
            val input = PathField(false, filesAndDirs = true)
            val output = PathField(true)
            val like = PathField(true)
            val to = JComboBox(Convert.outputFormats.toTypedArray())
            val fmt = JComboBox(arrayOf(t("like the original / DXT5", "como el original / DXT5"), "DXT5", "DXT1", "BGRA8"))
            val mips = JComboBox(arrayOf(t("like the original / yes", "como el original / sí"), t("yes", "sí"), t("no", "no")))
            val w = JTextField(6); val h = JTextField(6)
            val fit = JComboBox(FitMode.entries.map { it.label }.toTypedArray())
            val form = Form()
            form.row(t("Picture or folder", "Imagen o carpeta"), input)
            form.row(t("Output folder (empty = next to it)", "Carpeta de salida (vacío = junto al original)"), output)
            form.row(t("Convert to", "Convertir a"), to, false)
            form.row(t("Originals (.dds folder), optional", "Originales (carpeta de .dds), opcional"), like)
            form.row(t(".dds format", "Formato .dds"), fmt, false)
            form.row(t("Mipmaps", "Mipmaps"), mips, false)
            val sz = JPanel(); sz.add(w); sz.add(JLabel("x")); sz.add(h)
            form.row(t("Size (empty = keep)", "Tamaño (vacío = igual)"), sz, false)
            form.row(t("If the shape differs", "Si la forma cambia"), fit, false)
            val log = Log()
            val go = JButton(t("Convert", "Convertir"))
            go.addActionListener {
                val src = input.file
                if (src == null) { log.println(t("Choose a picture or a folder first.", "Elige primero una imagen o una carpeta.")); return@addActionListener }
                val target = to.selectedItem as String
                val o = Convert.Options(
                    to = target,
                    format = when (fmt.selectedIndex) { 1 -> DdsFormat.DXT5; 2 -> DdsFormat.DXT1; 3 -> DdsFormat.BGRA8; else -> null },
                    mipmaps = when (mips.selectedIndex) { 1 -> true; 2 -> false; else -> null },
                    width = w.text.trim().toIntOrNull(), height = h.text.trim().toIntOrNull(),
                    fit = FitMode.parse(fit.selectedItem as String) ?: FitMode.STRETCH,
                )
                val out = output.file ?: if (src.isDirectory) File(src.path + "_" + target) else (src.absoluteFile.parentFile ?: File("."))
                runAsync(go, log) {
                    val s = Batch.run(src, out, o, like.file, { log.println(it) })
                    log.println("${s.converted} " + t("converted", "convertidas") + ", ${s.failed} " + t("failed", "con error") + " -> ${out.path}")
                }
            }
            add(layoutTab(form, single(go), log))
        }
    }

    private class StageTab : JPanel(BorderLayout()) {
        init {
            val id = JTextField("my_stage", 16)
            val name = JTextField("My Stage", 24)
            val bg = PathField(false)
            val thumb = PathField(false)
            val out = PathField(true)
            val width = JTextField("3750", 6); val height = JTextField("2000", 6)
            val s1 = JTextField("1675", 6); val s2 = JTextField("2075", 6)
            val ar = JTextField("85", 4); val ag = JTextField("96", 4); val ab = JTextField("122", 4)
            val mi = JTextField(14); val ml = JTextField(14)
            val cut = JCheckBox(t("the loop cuts the intro at FIGHT!", "el loop corta la intro en FIGHT!"))
            val div = JComboBox(arrayOf("1", "2", "4", "8"))
            val fit = JComboBox(arrayOf("cover", "contain", "stretch"))
            val fmt = JComboBox(arrayOf("DXT5", "DXT1", "BGRA8"))
            val zip = JCheckBox(t("also make <id>.zip to share", "además crear <id>.zip para compartir"), true)
            val form = Form()
            form.row("Id (a-z 0-9 _)", id, false)
            form.row(t("Name", "Nombre"), name, false)
            form.row(t("Backdrop picture", "Imagen de fondo"), bg)
            form.row(t("Thumbnail (optional)", "Miniatura (opcional)"), thumb)
            form.row(t("Output (mods/stages folder)", "Salida (carpeta mods/stages)"), out)
            val sz = JPanel(); sz.add(width); sz.add(JLabel("x")); sz.add(height)
            form.row(t("Stage size", "Tamaño del nivel"), sz, false)
            val st = JPanel(); st.add(s1); st.add(JLabel(" / ")); st.add(s2)
            form.row(t("Start of player 1 / 2", "Inicio jugador 1 / 2"), st, false)
            val am = JPanel(); am.add(ar); am.add(ag); am.add(ab)
            form.row(t("Ambient light R G B", "Luz ambiente R G B"), am, false)
            val mu = JPanel(); mu.add(mi); mu.add(ml)
            form.row(t("Music intro / loop (file stems)", "Música intro / loop (nombres)"), mu, false)
            form.row("", cut, false)
            val opt = JPanel(); opt.add(JLabel(t("texture divisor", "divisor de textura"))); opt.add(div); opt.add(JLabel(t("fit", "ajuste"))); opt.add(fit); opt.add(fmt)
            form.row(t("Texture", "Textura"), opt, false)
            form.row("", zip, false)
            val log = Log()
            val go = JButton(t("Create stage", "Crear nivel"))
            go.addActionListener {
                val d = StageSpec(id = id.text.trim())
                val spec = d.copy(
                    name = name.text.trim().ifEmpty { id.text.trim() },
                    width = intOr(width, d.width), height = intOr(height, d.height), start1 = intOr(s1, d.start1), start2 = intOr(s2, d.start2),
                    ambientR = intOr(ar, d.ambientR), ambientG = intOr(ag, d.ambientG), ambientB = intOr(ab, d.ambientB),
                    musicIntro = mi.text.trim(), musicLoop = ml.text.trim(), musicInterruptIntro = cut.isSelected,
                )
                val outDir = out.file ?: File("mods/stages")
                runAsync(go, log) {
                    val bgImg = bg.file?.let { Images.read(it) }
                    val thImg = thumb.file?.let { Images.read(it) }
                    val opts = StageBuildOptions(
                        format = DdsFormat.parse(fmt.selectedItem as String) ?: DdsFormat.DXT5, textureDivisor = (div.selectedItem as String).toInt(),
                        fit = FitMode.parse(fit.selectedItem as String) ?: FitMode.COVER,
                    )
                    val pack = StageMaker.build(spec, bgImg, thImg, opts)
                    for (w in pack.warnings) log.println("warning: $w")
                    val root = pack.writeTo(outDir)
                    log.println("${root.path}  (${pack.files.size} " + t("files", "archivos") + ")")
                    if (zip.isSelected) { val z = File(outDir, "${spec.id}.zip"); z.writeBytes(pack.toZip()); log.println(z.path) }
                    for (l in StageMaker.check(pack.files, spec.id).lines) log.println("  $l")
                }
            }
            add(layoutTab(form, single(go), log))
        }
    }

    private class ArtTab : JPanel(BorderLayout()) {
        init {
            val dir = PathField(true)
            val character = JTextField(14)
            val out = PathField(true)
            val all = JCheckBox(t("all palettes (default: only the first)", "todas las paletas (por defecto solo la primera)"))
            val zip = JCheckBox(t("pack the result in <character>.zip", "empaquetar en <personaje>.zip"))
            val form = Form()
            form.row(t("Folder with the .foit / .art / .art-pt (and the palettes)", "Carpeta con .foit / .art / .art-pt (y las paletas)"), dir)
            form.row(t("Character (name of its .foit, e.g. filia)", "Personaje (nombre de su .foit, ej. filia)"), character, false)
            form.row(t("Output folder", "Carpeta de salida"), out)
            form.row("", all, false)
            form.row("", zip, false)
            val log = Log()
            val scan = JButton(t("Scan: list characters and frames per section", "Escanear: personajes y frames por sección"))
            val go = JButton(t("Extract", "Extraer"))
            val buttons = JPanel(); buttons.add(scan); buttons.add(go)
            fun foits(d: File) = d.walkTopDown().maxDepth(8).filter { it.isFile && it.extension.equals("foit", true) }.toList()
            scan.addActionListener {
                val d = dir.file
                if (d == null || !d.isDirectory) { log.println(t("Choose the folder first.", "Elige primero la carpeta.")); return@addActionListener }
                runAsync(scan, log) {
                    val list = foits(d)
                    if (list.isEmpty()) log.println(t("no .foit files under that folder", "no hay archivos .foit en esa carpeta"))
                    for (f in list) {
                        val ch = f.nameWithoutExtension
                        val a = d.walkTopDown().maxDepth(8).firstOrNull { it.isFile && it.name.equals("$ch.art", true) }
                        val p = d.walkTopDown().maxDepth(8).firstOrNull { it.isFile && it.name.equals("$ch.art-pt", true) }
                        val file = ArtFile(f.readBytes(), a?.readBytes() ?: ByteArray(0), p?.readBytes() ?: ByteArray(0))
                        log.println(ArtExtractor.summary(ch, file).trimEnd())
                    }
                }
            }
            go.addActionListener {
                val d = dir.file
                val ch = character.text.trim()
                if (d == null || !d.isDirectory || ch.isEmpty()) { log.println(t("Choose the folder and type the character name.", "Elige la carpeta y escribe el nombre del personaje.")); return@addActionListener }
                val o = out.file ?: File(d, "extract")
                runAsync(go, log) {
                    val args = ArrayList(listOf("art", ch, "--dir", d.path, "--out", o.path))
                    if (all.isSelected) args.add("--all-palettes")
                    if (zip.isSelected) args.add("--zip")
                    val ps = java.io.PrintStream(object : java.io.OutputStream() {
                        val sb = StringBuilder()
                        override fun write(b: Int) { if (b == '\n'.code) { log.println(sb.toString()); sb.setLength(0) } else sb.append(b.toChar()) }
                    }, true)
                    Cli.run(args, ps, ps)
                }
            }
            add(layoutTab(form, buttons, log))
        }
    }

    private class InspectTab : JPanel(BorderLayout()) {
        init {
            val file = PathField(false)
            val form = Form()
            form.row(t("File (.dds, .lvl, stage .zip)", "Archivo (.dds, .lvl, .zip de nivel)"), file)
            val log = Log()
            val go = JButton(t("Inspect", "Inspeccionar"))
            go.addActionListener {
                val f = file.file
                if (f == null || !f.isFile) { log.println(t("Choose a file first.", "Elige primero un archivo.")); return@addActionListener }
                runAsync(go, log) {
                    for (line in Inspect.describe(f.name, f.readBytes()).trimEnd().lines()) log.println(line)
                }
            }
            add(layoutTab(form, single(go), log))
        }
    }
}
