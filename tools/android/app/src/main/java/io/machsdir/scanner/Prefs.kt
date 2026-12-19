package io.machsdir.scanner

import android.content.Context
import android.os.Build
import java.util.Locale

/** Einstellungen und Status (SharedPreferences). */
class Prefs(ctx: Context) {
    private val sp = ctx.getSharedPreferences("machsdir", Context.MODE_PRIVATE)

    var url: String
        get() = sp.getString("url", "") ?: ""
        set(v) = sp.edit().putString("url", v.trim()).apply()
    var secret: String
        get() = sp.getString("secret", "") ?: ""
        set(v) = sp.edit().putString("secret", v.trim()).apply()
    var name: String
        get() = sp.getString("name", "") ?: ""
        set(v) = sp.edit().putString("name", v.trim()).apply()
    var interval: Int
        get() = sp.getInt("interval", 60)
        set(v) = sp.edit().putInt("interval", v.coerceIn(30, 3600)).apply()
    var ble: Boolean
        get() = sp.getBoolean("ble", true)
        set(v) = sp.edit().putBoolean("ble", v).apply()
    var wifi: Boolean
        get() = sp.getBoolean("wifi", true)
        set(v) = sp.edit().putBoolean("wifi", v).apply()
    var running: Boolean
        get() = sp.getBoolean("running", false)
        set(v) = sp.edit().putBoolean("running", v).apply()
    var status: String
        get() = sp.getString("status", "") ?: ""
        set(v) = sp.edit().putString("status", v).apply()

    /** Name in machsdir.io: eigener Name oder Gerätemodell. */
    fun scannerName(): String = name.ifBlank { ("android-" + Build.MODEL).replace(Regex("[^\\p{L}\\p{N} ._-]"), "").take(60) }

    companion object {
        val de: Boolean = Locale.getDefault().language == "de"
        fun t(deText: String, enText: String): String = if (de) deText else enText

        /** Gültige Eingangsadresse einer Schnittstelle „Funk-Scanner“: …/in/<64 Hex-Zeichen> */
        fun validUrl(u: String): Boolean = Regex("^https?://[^\\s/]+(/[^\\s]*)?/in/[a-f0-9]{64}$").matches(u.trim())
    }
}
