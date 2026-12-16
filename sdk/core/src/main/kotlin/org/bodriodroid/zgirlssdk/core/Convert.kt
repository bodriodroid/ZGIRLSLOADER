package org.bodriodroid.zgirlssdk.core

/** What a platform adds: reading PNG / JPG / BMP / GIF (and whatever else it knows) and writing JPG / BMP.  PC = ImageIO, Android = BitmapFactory. */
interface ImageCodec {
    /** The picture, or null when the bytes are not a picture this platform reads. */
    fun decode(bytes: ByteArray): RgbaImage?

    /** `format` = "jpg" or "bmp" (png and tga are written by the core); null when this platform cannot write it. */
    fun encode(img: RgbaImage, format: String): ByteArray?
}

/**
 * Any picture <-> .dds.  One file at a time (`convert`); the frontends walk folders and call it per file, so a whole folder of the game's story-mode
 * or UI art can be turned into PNGs, edited and turned back with the same names.
 */
object Convert {
    val outputFormats = listOf("dds", "png", "jpg", "bmp", "tga")
    /** Extensions read as pictures (by content when the file says what it is, by name for TGA). */
    val inputExtensions = listOf("dds", "png", "jpg", "jpeg", "bmp", "gif", "tga", "webp")

    fun isPicture(fileName: String) = fileName.substringAfterLast('.', "").lowercase() in inputExtensions

    class Result(val name: String, val bytes: ByteArray, val note: String)

    class Options(
        /** dds, png, jpg, bmp or tga. */
        val to: String = "dds",
        /** The .dds format; null = like the reference when there is one, else DXT5. */
        val format: DdsFormat? = null,
        /** null = like the reference when there is one, else with mipmaps. */
        val mipmaps: Boolean? = null,
        /** Make the picture exactly this size first (null = like the reference when there is one, else as it is). */
        val width: Int? = null,
        val height: Int? = null,
        val fit: FitMode = FitMode.STRETCH,
        /**
         * "Like the original": the .dds the picture replaces (its header is read for the format, size and mip count).  Given the relative path of the
         * file being converted (e.g. "story/panel_01.png"), returns the reference .dds bytes or null.
         */
        val reference: ((String) -> ByteArray?)? = null,
    )

    fun extensionOf(name: String) = name.substringAfterLast('.', "").lowercase()
    fun withExtension(name: String, ext: String): String {
        val dot = name.lastIndexOf('.')
        return (if (dot > name.lastIndexOf('/')) name.substring(0, dot) else name) + "." + ext
    }

    /** Reads any picture: .dds, TGA, then whatever the platform codec reads. */
    fun read(name: String, bytes: ByteArray, codec: ImageCodec): RgbaImage {
        if (bytes.size >= 4 && bytes.u32(0) == 0x20534444L) return Dds.decode(bytes)
        if (extensionOf(name) == "tga" || (Tga.looksLikeTga(bytes) && codec.decode(bytes) == null)) return Tga.decode(bytes)
        return codec.decode(bytes)
            ?: throw SdkException("$name: not a picture this tool reads (PNG, JPG, BMP, GIF, TGA or DDS; PSD must be exported to PNG first)")
    }

    /** Converts one file.  `relPath` names it (it decides the output name and the reference lookup). */
    fun convert(relPath: String, bytes: ByteArray, o: Options, codec: ImageCodec): Result {
        val to = o.to.lowercase()
        if (to !in outputFormats) throw SdkException("cannot write '$to' (dds, png, jpg, bmp or tga)")
        var img = read(relPath, bytes, codec)
        val notes = ArrayList<String>()
        var ref: DdsInfo? = null
        if (to == "dds" && o.reference != null) {
            val rb = o.reference.invoke(relPath)
            if (rb != null) try { ref = Dds.header(rb) } catch (e: SdkException) { notes.add("reference is not a usable .dds (${e.message})") }
        }
        var w = o.width
        var h = o.height
        if (ref != null && w == null && h == null) { w = ref.width; h = ref.height; notes.add("like the original: ${ref}") }
        if (w != null || h != null) {
            val tw = w ?: ((img.width.toLong() * (h!!)) / img.height).toInt().coerceAtLeast(1)
            val th = h ?: ((img.height.toLong() * w!!) / img.width).toInt().coerceAtLeast(1)
            if (tw !in 1..16384 || th !in 1..16384) throw SdkException("size ${tw}x$th is out of range (1..16384)")
            if (tw != img.width || th != img.height) {
                if (Math.abs(img.width.toDouble() / img.height - tw.toDouble() / th) > 0.02 && o.fit == FitMode.STRETCH) notes.add("stretched ${img.width}x${img.height} to ${tw}x$th")
                img = Resample.fit(img, tw, th, o.fit)
            }
        }
        val out: ByteArray = when (to) {
            "dds" -> {
                val fmt = o.format ?: ref?.format?.let { f -> if (f.writable) f else if (f == DdsFormat.DXT3) DdsFormat.DXT5 else DdsFormat.BGRA8 } ?: DdsFormat.DXT5
                val mips = o.mipmaps ?: ref?.let { it.mipLevels > 1 } ?: true
                if (ref != null && o.format == null && ref.format != fmt) notes.add("the original is ${ref.format.label}; written as ${fmt.label}")
                Dds.encode(img, fmt, mips)
            }
            "png" -> Png.encode(img)
            "tga" -> Tga.encode(img)
            else -> codec.encode(img, to) ?: throw SdkException("this device cannot write .$to (use png or tga)")
        }
        if (to == "jpg" || to == "bmp") if ((0 until img.width * img.height).any { img.data.u8(it * 4 + 3) < 255 }) notes.add("$to has no transparency: it was lost")
        return Result(withExtension(relPath, to), out, notes.joinToString("; "))
    }
}
