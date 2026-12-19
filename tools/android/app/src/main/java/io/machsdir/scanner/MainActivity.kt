// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
package io.machsdir.scanner

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.content.ClipboardManager
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Typeface
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.text.InputType
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import io.machsdir.scanner.Prefs.Companion.t

/** Einstellungen und Start/Stopp des Funk-Scanners. Oberfläche ohne Layout-Dateien, nur Android-Bordmittel. */
class MainActivity : Activity() {

    private lateinit var prefs: Prefs
    private lateinit var url: EditText
    private lateinit var name: EditText
    private lateinit var secret: EditText
    private lateinit var interval: EditText
    private lateinit var ble: CheckBox
    private lateinit var wifi: CheckBox
    private lateinit var toggle: Button
    private lateinit var status: TextView
    private val handler = Handler(Looper.getMainLooper())
    private val refresh = object : Runnable {
        override fun run() {
            showState()
            handler.postDelayed(this, 2000)
        }
    }

    private fun dp(v: Int) = TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v.toFloat(), resources.displayMetrics).toInt()

    private fun label(text: String, size: Float = 14f, bold: Boolean = false) = TextView(this).apply {
        this.text = text
        setTextSize(TypedValue.COMPLEX_UNIT_SP, size)
        if (bold) setTypeface(typeface, Typeface.BOLD)
        setPadding(0, dp(12), 0, dp(4))
    }

    private fun note(text: String) = TextView(this).apply {
        this.text = text
        setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
        alpha = 0.7f
        setPadding(0, dp(2), 0, dp(4))
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = Prefs(this)
        title = "machsdir.io Scanner"

        val col = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(16), dp(20), dp(32))
        }
        col.addView(label(t("Funk-Scanner für machsdir.io", "Radio scanner for machsdir.io"), 22f, true))
        col.addView(note(t(
            "Dieses Handy meldet Bluetooth-Sensoren (z. B. Shelly BLU, RuuviTag, Xiaomi mit ATC/pvvx) und WLAN-Netze an deine Schnittstelle „Funk-Scanner“. Fremde Geräte zählt machsdir.io nur anonym.",
            "This phone reports Bluetooth sensors (e.g. Shelly BLU, RuuviTag, Xiaomi with ATC/pvvx) and Wi-Fi networks to your “radio scanner” integration. Other devices are only counted anonymously.")))

        col.addView(label(t("Eingangsadresse", "Inbound address"), bold = true))
        url = EditText(this).apply {
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI or InputType.TYPE_TEXT_FLAG_MULTI_LINE
            hint = "https://api.machsdir.io/v1/in/…"
            setText(prefs.url)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
        }
        col.addView(url)
        col.addView(Button(this).apply {
            text = t("Aus Zwischenablage einfügen", "Paste from clipboard")
            setOnClickListener {
                val clip = getSystemService(ClipboardManager::class.java)?.primaryClip
                val txt = if (clip != null && clip.itemCount > 0) clip.getItemAt(0).coerceToText(this@MainActivity).toString().trim() else ""
                if (txt.isNotEmpty()) url.setText(txt)
            }
        })
        col.addView(note(t(
            "In machsdir.io: Schnittstellen → Funk-Scanner → Einrichtung „Android“. Dort den QR-Code mit der Kamera scannen – dann wird die Adresse automatisch übernommen.",
            "In machsdir.io: Integrations → radio scanner → setup “Android”. Scan the QR code with your camera and the address is filled in automatically.")))

        col.addView(label(t("Name in machsdir.io", "Name in machsdir.io"), bold = true))
        name = EditText(this).apply { hint = prefs.scannerName(); setText(prefs.name); setSingleLine() }
        col.addView(name)

        col.addView(label(t("Bericht alle … Sekunden", "Report every … seconds"), bold = true))
        interval = EditText(this).apply { inputType = InputType.TYPE_CLASS_NUMBER; setText(prefs.interval.toString()); setSingleLine() }
        col.addView(interval)
        col.addView(note(t("30 bis 3600. Kürzer = aktueller, aber mehr Akku und mehr Meldungen.", "30 to 3600. Shorter = more current, but more battery and more reports.")))

        col.addView(label(t("Geheimnis (optional)", "Secret (optional)"), bold = true))
        secret = EditText(this).apply { inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD; setText(prefs.secret); setSingleLine() }
        col.addView(secret)

        ble = CheckBox(this).apply { text = t("Bluetooth LE suchen", "Scan Bluetooth LE"); isChecked = prefs.ble }
        wifi = CheckBox(this).apply { text = t("WLAN-Netze melden", "Report Wi-Fi networks"); isChecked = prefs.wifi }
        col.addView(ble)
        col.addView(wifi)

        toggle = Button(this).apply {
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f)
            setOnClickListener { if (prefs.running) stopScanner() else startScanner() }
        }
        col.addView(toggle, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply { topMargin = dp(16) })

        status = TextView(this).apply { setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f); setPadding(0, dp(12), 0, dp(12)); gravity = Gravity.START }
        col.addView(status)

        col.addView(Button(this).apply {
            text = t("Akku-Optimierung für diese App ausschalten", "Disable battery optimisation for this app")
            setOnClickListener { startActivity(Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS)) }
        })
        col.addView(note(t(
            "Für Dauerbetrieb das Handy am Ladegerät lassen und die Akku-Optimierung ausschalten. Für Bluetooth und WLAN braucht Android den Standort – er wird nicht gesendet.",
            "For continuous use keep the phone on the charger and disable battery optimisation. Android requires location for Bluetooth and Wi-Fi – it is not sent.")))

        col.addView(Button(this).apply {
            text = t("Open-Source-Lizenzen", "Open source licenses")
            setOnClickListener { showLicenses() }
        }, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply { topMargin = dp(24) })

        setContentView(ScrollView(this).apply { addView(col) })
        handleLink(intent)
    }

    /** Lizenztexte aus der APK (assets/licenses): Übersicht, MIT (machsdir.io) und Apache-2.0 (Kotlin-Standardbibliothek). */
    private fun showLicenses() {
        val txt = listOf("OPEN-SOURCE.txt", "MIT-machsdir.txt", "Apache-2.0.txt").joinToString("\n\n────────────\n\n") { f ->
            try { assets.open("licenses/$f").bufferedReader().use { it.readText() } } catch (e: Exception) { "($f fehlt)" }
        }
        val view = ScrollView(this).apply {
            addView(TextView(this@MainActivity).apply {
                text = txt
                typeface = Typeface.MONOSPACE
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
                setPadding(dp(16), dp(12), dp(16), dp(12))
                setTextIsSelectable(true)
            })
        }
        AlertDialog.Builder(this)
            .setTitle(t("Open-Source-Lizenzen", "Open source licenses"))
            .setView(view)
            .setPositiveButton("OK", null)
            .show()
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        handleLink(intent)
    }

    /** QR-Code aus machsdir.io: machsdir://scanner?url=…&name=…&secret=… */
    private fun handleLink(i: Intent?) {
        val data: Uri = i?.data ?: return
        if (data.scheme != "machsdir" || data.host != "scanner") return
        val u = data.getQueryParameter("url") ?: return
        if (!Prefs.validUrl(u)) {
            Toast.makeText(this, t("Ungültige Adresse im QR-Code", "Invalid address in QR code"), Toast.LENGTH_LONG).show()
            return
        }
        url.setText(u)
        data.getQueryParameter("name")?.let { if (name.text.isBlank()) name.setText(it) }
        data.getQueryParameter("secret")?.let { if (it.length in 12..100) secret.setText(it) }
        Toast.makeText(this, t("Adresse übernommen – jetzt „Starten“ tippen", "Address set – now tap “Start”"), Toast.LENGTH_LONG).show()
    }

    override fun onResume() {
        super.onResume()
        handler.post(refresh)
    }

    override fun onPause() {
        handler.removeCallbacks(refresh)
        super.onPause()
    }

    private fun showState() {
        toggle.text = if (prefs.running) t("Stoppen", "Stop") else t("Starten", "Start")
        status.text = prefs.status.ifBlank { t("Noch nicht gestartet.", "Not started yet.") }
        val editable = !prefs.running
        for (v in listOf<View>(url, name, interval, secret, ble, wifi)) v.isEnabled = editable
    }

    private fun save(): Boolean {
        val u = url.text.toString().trim()
        if (!Prefs.validUrl(u)) {
            Toast.makeText(this, t("Bitte die Eingangsadresse aus machsdir.io eintragen (…/v1/in/…).", "Please enter the inbound address from machsdir.io (…/v1/in/…)."), Toast.LENGTH_LONG).show()
            return false
        }
        if (!ble.isChecked && !wifi.isChecked) {
            Toast.makeText(this, t("Bluetooth oder WLAN auswählen.", "Choose Bluetooth or Wi-Fi."), Toast.LENGTH_LONG).show()
            return false
        }
        prefs.url = u
        prefs.name = name.text.toString()
        prefs.secret = secret.text.toString()
        prefs.interval = interval.text.toString().toIntOrNull() ?: 60
        prefs.ble = ble.isChecked
        prefs.wifi = wifi.isChecked
        return true
    }

    private fun neededPermissions(): Array<String> {
        val p = mutableListOf(Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION)
        if (Build.VERSION.SDK_INT >= 31 && ble.isChecked) p += Manifest.permission.BLUETOOTH_SCAN
        if (Build.VERSION.SDK_INT >= 33) p += Manifest.permission.POST_NOTIFICATIONS
        return p.filter { checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }.toTypedArray()
    }

    private fun startScanner() {
        if (!save()) return
        val need = neededPermissions()
        if (need.isNotEmpty()) requestPermissions(need, 1) else launch()
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode != 1) return
        if (!ScanService.bleAllowed(this) && !ScanService.wifiAllowed(this)) {
            prefs.status = t("Ohne Standort-Berechtigung kann Android weder Bluetooth noch WLAN suchen.", "Without location permission Android can scan neither Bluetooth nor Wi-Fi.")
            showState()
            return
        }
        launch()
    }

    private fun launch() {
        ScanService.start(this)
        prefs.status = t("Startet …", "Starting …")
        showState()
    }

    private fun stopScanner() {
        ScanService.stop(this)
        handler.postDelayed({ showState() }, 500)
    }
}
