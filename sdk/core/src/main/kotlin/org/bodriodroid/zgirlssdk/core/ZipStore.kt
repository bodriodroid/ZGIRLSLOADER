package org.bodriodroid.zgirlssdk.core

import java.io.ByteArrayOutputStream
import java.util.zip.CRC32

/**
 * A .zip writer with no compression (method 0, "stored"): enough to share a stage or an extracted sprite set as one file, and exactly what the game's
 * own zip reader (core/zipread.cpp) takes.  Sizes are in the local headers (no data descriptors), names are UTF-8, the time stamp is fixed so the same
 * input always gives the same file.
 */
object ZipStore {
    private const val DOS_TIME = 0
    private const val DOS_DATE = ((2026 - 1980) shl 9) or (1 shl 5) or 1   // 2026-01-01

    fun build(entries: Map<String, ByteArray>): ByteArray {
        val out = ByteArrayOutputStream()
        class Central(val name: ByteArray, val crc: Long, val size: Int, val offset: Int)
        val central = ArrayList<Central>()
        for ((rawName, data) in entries) {
            val name = rawName.replace('\\', '/').trimStart('/').toByteArray(Charsets.UTF_8)
            val crc = CRC32().also { it.update(data) }.value
            central.add(Central(name, crc, data.size, out.size()))
            le32(out, 0x04034b50); le16(out, 10); le16(out, 0x0800); le16(out, 0)   // version 1.0, UTF-8 names, stored
            le16(out, DOS_TIME); le16(out, DOS_DATE)
            le32(out, crc); le32(out, data.size.toLong()); le32(out, data.size.toLong())
            le16(out, name.size); le16(out, 0)
            out.write(name); out.write(data)
        }
        val cdStart = out.size()
        for (c in central) {
            le32(out, 0x02014b50); le16(out, 20); le16(out, 10); le16(out, 0x0800); le16(out, 0)
            le16(out, DOS_TIME); le16(out, DOS_DATE)
            le32(out, c.crc); le32(out, c.size.toLong()); le32(out, c.size.toLong())
            le16(out, c.name.size); le16(out, 0); le16(out, 0); le16(out, 0); le16(out, 0)
            le32(out, 0); le32(out, c.offset.toLong())
            out.write(c.name)
        }
        val cdSize = out.size() - cdStart
        le32(out, 0x06054b50); le16(out, 0); le16(out, 0); le16(out, central.size); le16(out, central.size)
        le32(out, cdSize.toLong()); le32(out, cdStart.toLong()); le16(out, 0)
        return out.toByteArray()
    }

    private fun le16(o: ByteArrayOutputStream, v: Int) { o.write(v and 0xFF); o.write((v shr 8) and 0xFF) }
    private fun le32(o: ByteArrayOutputStream, v: Long) { for (i in 0 until 4) o.write(((v shr (8 * i)) and 0xFF).toInt()) }
    private fun le32(o: ByteArrayOutputStream, v: Int) = le32(o, v.toLong() and 0xFFFFFFFFL)
}

/** Reads a .zip (any method java.util.zip knows) into memory, refusing paths that climb out (`..`, absolute) and zip bombs. */
object ZipRead {
    private const val MAX_TOTAL = 1L shl 30
    private const val MAX_ENTRIES = 20000

    fun read(zip: ByteArray): LinkedHashMap<String, ByteArray> {
        val out = LinkedHashMap<String, ByteArray>()
        var total = 0L
        java.util.zip.ZipInputStream(java.io.ByteArrayInputStream(zip)).use { zin ->
            while (true) {
                val e = zin.nextEntry ?: break
                if (e.isDirectory) continue
                val name = e.name.replace('\\', '/')
                if (name.startsWith("/") || name.split('/').any { it == ".." }) throw SdkException("unsafe path in the zip: $name")
                if (out.size >= MAX_ENTRIES) throw SdkException("too many files in the zip")
                val bytes = java.io.ByteArrayOutputStream()
                val buf = ByteArray(64 * 1024)
                while (true) {
                    val n = zin.read(buf)
                    if (n < 0) break
                    total += n
                    if (total > MAX_TOTAL) throw SdkException("the zip unpacks to more than 1 GB")
                    bytes.write(buf, 0, n)
                }
                out[name] = bytes.toByteArray()
            }
        }
        return out
    }
}
