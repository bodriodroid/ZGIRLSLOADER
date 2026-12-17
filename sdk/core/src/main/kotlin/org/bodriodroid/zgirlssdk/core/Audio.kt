package org.bodriodroid.zgirlssdk.core

/** Interleaved signed 16-bit audio. */
class Pcm(val rate: Int, val channels: Int, val samples: ShortArray) {
    init {
        require(rate > 0 && channels > 0 && samples.size % channels == 0) { "bad PCM: rate $rate, $channels channels, ${samples.size} samples" }
    }

    val frames: Int get() = samples.size / channels
    val seconds: Double get() = frames.toDouble() / rate

    /** The game plays mono and stereo: more channels are folded down (even channels -> left, odd -> right). */
    fun forGame(): Pcm {
        if (channels <= 2) return this
        val out = ShortArray(frames * 2)
        for (f in 0 until frames) {
            var l = 0; var r = 0; var nl = 0; var nr = 0
            for (c in 0 until channels) {
                val v = samples[f * channels + c].toInt()
                if (c % 2 == 0) { l += v; nl++ } else { r += v; nr++ }
            }
            out[f * 2] = (l / nl).toShort()
            out[f * 2 + 1] = (r / nr).toShort()
        }
        return Pcm(rate, 2, out)
    }
}

/**
 * Reads audio formats the core does not know (.mp3, .ogg, .flac, .m4a, .aiff ...).  The frontends bring their own: the PC one uses javax.sound
 * (.aiff, .au), the Android one the system decoders (MediaCodec: .mp3, .ogg, .m4a, .flac ...).  Returns null when the format is not understood.
 */
interface AudioCodec {
    fun decode(name: String, bytes: ByteArray): Pcm?
}

/** RIFF / WAVE: the one audio format the game's player reads (SDL: PCM, float and MS-ADPCM; loop points from the `smpl` chunk). */
object Wav {
    class Info(val formatTag: Int, val channels: Int, val rate: Int, val bits: Int, val frames: Long, val hasLoopChunk: Boolean) {
        val seconds: Double get() = if (rate > 0) frames.toDouble() / rate else 0.0
        val formatName: String
            get() = when (formatTag) {
                1 -> "PCM $bits-bit"
                2 -> "MS-ADPCM"
                3 -> "float $bits-bit"
                6 -> "A-law"
                7 -> "mu-law"
                0x55 -> "MP3 in WAV"
                else -> "format 0x%X".format(formatTag)
            }

        override fun toString(): String =
            "$formatName, $rate Hz, ${if (channels == 1) "mono" else if (channels == 2) "stereo" else "$channels channels"}, ${formatSeconds(seconds)}" +
                if (hasLoopChunk) ", loop points inside" else ""
    }

    private class Chunk(val id: String, val body: Int, val size: Int)

    fun isWav(b: ByteArray): Boolean = b.size >= 12 && b.u32(0) == 0x46464952L && b.u32(8) == 0x45564157L   // "RIFF" ... "WAVE"

    private fun chunks(b: ByteArray): List<Chunk> {
        if (!isWav(b)) throw SdkException("not a RIFF/WAVE file")
        val out = ArrayList<Chunk>()
        var p = 12
        while (p + 8 <= b.size) {
            val id = String(b, p, 4, Charsets.ISO_8859_1)
            var size = b.u32(p + 4)
            val body = p + 8
            val rest = (b.size - body).toLong()
            // a streamed file can say 0 or 0xFFFFFFFF for "data": it runs to the end of the file
            if (size > rest || (id == "data" && size == 0L)) size = rest
            out.add(Chunk(id, body, size.toInt()))
            p = body + size.toInt() + (size.toInt() and 1)
        }
        return out
    }

    private class Fmt(val tag: Int, val channels: Int, val rate: Int, val bits: Int)

    private fun fmtOf(b: ByteArray, c: Chunk): Fmt {
        if (c.size < 16) throw SdkException("the fmt chunk is too short")
        var tag = b.u16(c.body)
        if (tag == 0xFFFE && c.size >= 26) tag = b.u16(c.body + 24)   // WAVE_FORMAT_EXTENSIBLE: the sub-format's first word
        return Fmt(tag, b.u16(c.body + 2), b.u32(c.body + 4).toInt(), b.u16(c.body + 14))
    }

    fun info(b: ByteArray): Info {
        val cs = chunks(b)
        val fc = cs.firstOrNull { it.id == "fmt " } ?: throw SdkException("no fmt chunk: not a playable WAV")
        val dc = cs.firstOrNull { it.id == "data" } ?: throw SdkException("no data chunk: the WAV has no audio")
        val f = fmtOf(b, fc)
        if (f.channels <= 0 || f.rate <= 0 || f.bits <= 0) throw SdkException("the fmt chunk is not valid")
        val frameBytes = f.channels * ((f.bits + 7) / 8)
        return Info(f.tag, f.channels, f.rate, f.bits, (dc.size / frameBytes).toLong(), cs.any { it.id == "smpl" })
    }

    /** PCM 8/16/24/32-bit and float 32/64-bit, mono to any channel count (folded to stereo by [Pcm.forGame]). */
    fun decode(b: ByteArray): Pcm {
        val cs = chunks(b)
        val fc = cs.firstOrNull { it.id == "fmt " } ?: throw SdkException("no fmt chunk: not a playable WAV")
        val dc = cs.firstOrNull { it.id == "data" } ?: throw SdkException("no data chunk: the WAV has no audio")
        val f = fmtOf(b, fc)
        if (f.channels <= 0 || f.rate <= 0) throw SdkException("the fmt chunk is not valid")
        val bytes = f.bits / 8
        val ok = (f.tag == 1 && f.bits in setOf(8, 16, 24, 32)) || (f.tag == 3 && f.bits in setOf(32, 64))
        if (!ok) {
            throw SdkException("this WAV is ${Info(f.tag, f.channels, f.rate, f.bits, 0, false).formatName}: the SDK reads PCM and float WAVs only. Convert it to a normal 16-bit .wav (Audacity: File > Export > WAV).")
        }
        val n = (dc.size / bytes / f.channels) * f.channels   // whole frames only
        val out = ShortArray(n)
        var p = dc.body
        for (i in 0 until n) {
            val v: Int = when {
                f.tag == 1 && f.bits == 8 -> (b.u8(p) - 128) shl 8
                f.tag == 1 && f.bits == 16 -> b.u16(p).toShort().toInt()
                f.tag == 1 && f.bits == 24 -> ((b.u8(p + 2) shl 8) or b.u8(p + 1)).toShort().toInt()   // the top 16 of 24 bits
                f.tag == 1 -> (b.u32(p).toInt() shr 16)
                f.bits == 32 -> toShort(java.lang.Float.intBitsToFloat(b.u32(p).toInt()).toDouble())
                else -> toShort(java.lang.Double.longBitsToDouble(b.u32(p) or (b.u32(p + 4) shl 32)))
            }
            out[i] = v.toShort()
            p += bytes
        }
        return Pcm(f.rate, f.channels, out).forGame()
    }

    private fun toShort(v: Double): Int = if (v.isNaN()) 0 else Math.round(v.coerceIn(-1.0, 1.0) * 32767.0).toInt()

    /** A canonical 44-byte-header 16-bit PCM .wav; `smpl` = the body of a loop-points chunk to carry over. */
    fun encode(p: Pcm, smpl: ByteArray? = null): ByteArray {
        val data = p.samples.size * 2
        val extra = if (smpl != null) 8 + smpl.size + (smpl.size and 1) else 0
        val out = java.io.ByteArrayOutputStream(44 + data + extra)
        fun u32(v: Int) { out.write(v); out.write(v shr 8); out.write(v shr 16); out.write(v shr 24) }
        fun u16(v: Int) { out.write(v); out.write(v shr 8) }
        out.write("RIFF".toByteArray()); u32(36 + data + extra); out.write("WAVE".toByteArray())
        out.write("fmt ".toByteArray()); u32(16); u16(1); u16(p.channels); u32(p.rate); u32(p.rate * p.channels * 2); u16(p.channels * 2); u16(16)
        out.write("data".toByteArray()); u32(data)
        val buf = ByteArray(data)
        for (i in p.samples.indices) { buf[i * 2] = p.samples[i].toByte(); buf[i * 2 + 1] = (p.samples[i].toInt() shr 8).toByte() }
        out.write(buf)
        if (smpl != null) {
            out.write("smpl".toByteArray()); u32(smpl.size); out.write(smpl)
            if (smpl.size and 1 == 1) out.write(0)
        }
        return out.toByteArray()
    }

    /** What the game gets: a 16-bit PCM mono/stereo file is kept byte for byte (loop points included); anything else is converted (loop points kept). */
    fun forGame(b: ByteArray): Pair<ByteArray, String?> {
        val i = info(b)
        if (i.formatTag == 1 && i.bits == 16 && i.channels in 1..2) return b to null
        val pcm = decode(b)
        val cs = chunks(b)
        val smpl = cs.firstOrNull { it.id == "smpl" }?.let { b.copyOfRange(it.body, it.body + it.size) }
        val note = "converted from ${i.formatName}${if (i.channels > 2) ", ${i.channels} channels folded to stereo" else ""} to 16-bit PCM"
        return encode(pcm, smpl) to note
    }
}

fun formatSeconds(s: Double): String {
    val t = Math.round(s * 10) / 10.0
    return if (t < 60) "%.1f s".format(java.util.Locale.ROOT, t) else "%d:%02d".format(t.toInt() / 60, t.toInt() % 60)
}

/** A stage's music: the audio the player picked, as the game will read it. */
object Music {
    class Track(val wav: ByteArray, val info: Wav.Info, val note: String?)

    const val MAX_BYTES = 200L * 1024 * 1024

    /** Any audio the frontends can read -> a .wav for the game.  `name` is the file name (the extension helps the codecs and the messages). */
    fun prepare(name: String, bytes: ByteArray, codec: AudioCodec?): Track {
        if (bytes.isEmpty()) throw SdkException("$name is empty")
        val wav: ByteArray
        val note: String?
        if (Wav.isWav(bytes)) {
            try {
                val r = Wav.forGame(bytes)
                wav = r.first; note = r.second
            } catch (e: SdkException) { throw SdkException("$name: ${e.message}") }
        } else {
            val pcm = codec?.decode(name, bytes)?.forGame()
                ?: throw SdkException(
                    "$name: this audio format cannot be read here. The game plays .wav: convert it first (Audacity: File > Export > WAV, or: ffmpeg -i song.mp3 song.wav)" +
                        if (codec == null) "." else " - formats this build reads besides .wav: ${codec.javaClass.simpleName}."
                )
            wav = Wav.encode(pcm)
            note = "converted from .${extensionOf(name)} to 16-bit PCM .wav"
        }
        if (wav.size > MAX_BYTES) throw SdkException("$name is ${wav.size / 1024 / 1024} MB as a .wav: more than ${MAX_BYTES / 1024 / 1024} MB is too much for a phone")
        return Track(wav, Wav.info(wav), note)
    }

    private fun extensionOf(name: String): String = name.substringAfterLast('.', "audio").lowercase()

    fun warnings(label: String, t: Track, isLoop: Boolean): List<String> {
        val w = ArrayList<String>()
        if (isLoop && t.info.seconds < 2.0) w.add("the $label is only ${formatSeconds(t.info.seconds)} long: a loop that short will be heard repeating")
        if (t.info.rate < 8000) w.add("the $label has a very low sample rate (${t.info.rate} Hz)")
        return w
    }
}
