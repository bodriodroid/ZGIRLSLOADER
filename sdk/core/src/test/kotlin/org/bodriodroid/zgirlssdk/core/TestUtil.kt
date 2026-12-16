package org.bodriodroid.zgirlssdk.core

internal fun resource(path: String): ByteArray =
    (object {}.javaClass.getResourceAsStream("/$path") ?: error("missing test resource $path")).use { it.readBytes() }

/** The same pictures the C++ reference wrote the golden .dds files from (integer maths only, so both sides agree). */
internal fun goldenPicture(w: Int, h: Int): RgbaImage {
    val d = ByteArray(w * h * 4)
    for (y in 0 until h) for (x in 0 until w) {
        val p = (y * w + x) * 4
        d[p] = (x * 255 / w).toByte()
        d[p + 1] = (y * 255 / h).toByte()
        d[p + 2] = (128 + ((x * 7 + y * 13) % 100)).toByte()
        d[p + 3] = (x * 255 / w).toByte()
        if (x * 4 >= w * 3) { d[p] = -1; d[p + 1] = 0; d[p + 2] = 0; d[p + 3] = -1 }
    }
    return RgbaImage(w, h, d)
}

internal fun fnv64(d: ByteArray): String {
    var h = -3750763034362895579L   // 14695981039346656037 as a signed Long
    for (b in d) { h = h xor (b.toLong() and 0xFF); h *= 1099511628211L }
    return "%016x".format(h)
}

internal fun psnr(a: ByteArray, b: ByteArray, channels: Int, ignoreClear: Boolean = false): Double {
    var se = 0.0
    var n = 0L
    var i = 0
    while (i < a.size) {
        if (ignoreClear && a.u8(i + 3) < 128) { i += 4; continue }
        for (c in 0 until channels) { val d = (a.u8(i + c) - b.u8(i + c)).toDouble(); se += d * d; n++ }
        i += 4
    }
    se /= maxOf(1L, n)
    return if (se < 1e-9) 99.0 else 10 * Math.log10(255.0 * 255.0 / se)
}
