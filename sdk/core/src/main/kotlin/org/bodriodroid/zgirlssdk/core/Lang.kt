package org.bodriodroid.zgirlssdk.core

import java.util.Locale

/** English / Spanish text picked at run time (the person's language; Spanish when the device is Spanish, else English). */
object Lang {
    @Volatile var spanish: Boolean = Locale.getDefault().language == "es"

    fun t(en: String, es: String): String = if (spanish) es else en
}
