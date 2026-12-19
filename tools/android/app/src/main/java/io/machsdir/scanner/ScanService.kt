package io.machsdir.scanner

import android.Manifest
import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.bluetooth.BluetoothManager
import android.bluetooth.le.BluetoothLeScanner
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.net.wifi.WifiManager
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.PowerManager
import org.json.JSONArray
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.Executors

/**
 * Vordergrunddienst: sucht laufend nach Bluetooth-LE-Werbepaketen, liest die WLAN-Netze in Reichweite
 * und schickt alle [Prefs.interval] Sekunden einen Bericht an die Schnittstelle „Funk-Scanner“.
 * Format wie beim ESP32: { scanner, fw, ble: [{mac, rssi, adv}], wifi: [{bssid, ssid, rssi, ch}] }
 * Entschlüsselt (BTHome, RuuviTag, Xiaomi, iBeacon) wird in machsdir.io.
 */
class ScanService : Service() {

    companion object {
        const val ACTION_STOP = "io.machsdir.scanner.STOP"
        private const val CHANNEL = "scan"
        private const val NOTIF_ID = 1
        private const val MAX_BLE = 150
        private const val BLE_RESTART_MS = 25 * 60 * 1000L // Android drosselt Suchläufe nach 30 Minuten

        fun start(ctx: Context) {
            val i = Intent(ctx, ScanService::class.java)
            if (Build.VERSION.SDK_INT >= 26) ctx.startForegroundService(i) else ctx.startService(i)
        }

        fun stop(ctx: Context) {
            ctx.startService(Intent(ctx, ScanService::class.java).setAction(ACTION_STOP))
        }

        fun granted(ctx: Context, p: String) = ctx.checkSelfPermission(p) == PackageManager.PERMISSION_GRANTED

        fun bleAllowed(ctx: Context) =
            if (Build.VERSION.SDK_INT >= 31) granted(ctx, Manifest.permission.BLUETOOTH_SCAN) && granted(ctx, Manifest.permission.ACCESS_FINE_LOCATION)
            else granted(ctx, Manifest.permission.ACCESS_FINE_LOCATION)

        fun wifiAllowed(ctx: Context) = granted(ctx, Manifest.permission.ACCESS_FINE_LOCATION)
    }

    private class Seen(var rssi: Int, var adv: String, var name: String?)

    private lateinit var prefs: Prefs
    private val seen = ConcurrentHashMap<String, Seen>()
    private val handler = Handler(Looper.getMainLooper())
    private val net = Executors.newSingleThreadExecutor()
    private var scanner: BluetoothLeScanner? = null
    private var bleStartedAt = 0L
    private var lastWifiScan = 0L
    private var wakeLock: PowerManager.WakeLock? = null
    private var reports = 0

    private val callback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) = add(result)
        override fun onBatchScanResults(results: MutableList<ScanResult>) = results.forEach { add(it) }
        override fun onScanFailed(errorCode: Int) {
            status(Prefs.t("Bluetooth-Suche fehlgeschlagen (Code $errorCode)", "Bluetooth scan failed (code $errorCode)"))
        }
    }

    private val tick = object : Runnable {
        override fun run() {
            report()
            if (scanner != null && System.currentTimeMillis() - bleStartedAt > BLE_RESTART_MS) {
                stopBle(); startBle()
            }
            handler.postDelayed(this, prefs.interval * 1000L)
        }
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        prefs = Prefs(this)
        val nm = getSystemService(NotificationManager::class.java)!!
        nm.createNotificationChannel(NotificationChannel(CHANNEL, Prefs.t("Funk-Scanner", "Radio scanner"), NotificationManager.IMPORTANCE_LOW))
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == ACTION_STOP) {
            stopSelf()
            return START_NOT_STICKY
        }
        // Nur die Dienst-Arten anmelden, für die es Rechte gibt (Android 14 prüft das)
        var types = 0
        if (prefs.ble && bleAllowed(this)) types = types or ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
        if (wifiAllowed(this)) types = types or ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION
        try {
            if (Build.VERSION.SDK_INT >= 29 && types != 0) startForeground(NOTIF_ID, notification(Prefs.t("Startet …", "Starting …")), types)
            else startForeground(NOTIF_ID, notification(Prefs.t("Startet …", "Starting …")))
        } catch (e: Exception) {
            status(Prefs.t("Dienst konnte nicht starten: ", "Service could not start: ") + e.message)
            stopSelf()
            return START_NOT_STICKY
        }
        if (!prefs.running) {
            prefs.running = true
            val pm = getSystemService(PowerManager::class.java)!!
            wakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "machsdir:scan").apply { setReferenceCounted(false); acquire() }
            if (prefs.ble) startBle()
            status(Prefs.t("Läuft – erster Bericht in Kürze", "Running – first report shortly"))
            handler.removeCallbacks(tick)
            handler.postDelayed(tick, 10_000L) // erst ein paar Werbepakete sammeln
        }
        return START_STICKY
    }

    override fun onDestroy() {
        handler.removeCallbacks(tick)
        stopBle()
        wakeLock?.let { if (it.isHeld) it.release() }
        prefs.running = false
        status(Prefs.t("Gestoppt", "Stopped"))
        net.shutdown()
        super.onDestroy()
    }

    // ---------------- Bluetooth LE ----------------

    @SuppressLint("MissingPermission")
    private fun startBle() {
        if (!bleAllowed(this)) {
            status(Prefs.t("Keine Berechtigung für Bluetooth", "No Bluetooth permission")); return
        }
        val adapter = getSystemService(BluetoothManager::class.java)?.adapter
        if (adapter == null || !adapter.isEnabled) {
            status(Prefs.t("Bluetooth ist aus – nur WLAN wird gemeldet", "Bluetooth is off – reporting Wi-Fi only")); return
        }
        val s = adapter.bluetoothLeScanner ?: return
        val settings = ScanSettings.Builder()
            .setScanMode(ScanSettings.SCAN_MODE_BALANCED)
            .setReportDelay(0)
            .build()
        // Ein leerer Filter hält die Suche bei vielen Geräten auch bei ausgeschaltetem Bildschirm am Laufen
        try {
            s.startScan(listOf(ScanFilter.Builder().build()), settings, callback)
            scanner = s
            bleStartedAt = System.currentTimeMillis()
        } catch (e: Exception) {
            status(Prefs.t("Bluetooth-Suche nicht möglich: ", "Bluetooth scan not possible: ") + e.message)
        }
    }

    @SuppressLint("MissingPermission")
    private fun stopBle() {
        try { scanner?.stopScan(callback) } catch (_: Exception) { }
        scanner = null
    }

    private fun add(r: ScanResult) {
        val mac = r.device?.address ?: return
        val bytes = r.scanRecord?.bytes ?: ByteArray(0)
        val adv = hex(bytes, adLength(bytes))
        val devName: String? = r.scanRecord?.deviceName
        val rs = r.rssi
        if (seen.size >= 300 && !seen.containsKey(mac)) return
        val old = seen[mac]
        if (old == null) {
            seen[mac] = Seen(rs, adv, devName)
        } else {
            if (rs > old.rssi) old.rssi = rs
            if (adv.isNotEmpty()) old.adv = adv
            if (!devName.isNullOrBlank()) old.name = devName
        }
    }

    /** Länge der gültigen AD-Strukturen (Android füllt auf 62 Bytes mit Nullen auf). */
    private fun adLength(b: ByteArray): Int {
        var i = 0
        while (i < b.size) {
            val l = b[i].toInt() and 0xFF
            if (l == 0 || i + 1 + l > b.size) break
            i += 1 + l
        }
        return minOf(i, 124)
    }

    private fun hex(b: ByteArray, n: Int): String {
        val sb = StringBuilder(n * 2)
        for (k in 0 until n) sb.append(String.format(Locale.ROOT, "%02x", b[k].toInt() and 0xFF))
        return sb.toString()
    }

    // ---------------- WLAN ----------------

    @SuppressLint("MissingPermission")
    private fun wifiList(): JSONArray? {
        if (!prefs.wifi || !wifiAllowed(this)) return null
        val wm = applicationContext.getSystemService(WifiManager::class.java) ?: return null
        val now = System.currentTimeMillis()
        if (now - lastWifiScan > 120_000L) { // Android erlaubt nur wenige Suchläufe – sonst gelten die zuletzt gefundenen Netze
            lastWifiScan = now
            @Suppress("DEPRECATION")
            try { wm.startScan() } catch (_: Exception) { }
        }
        val arr = JSONArray()
        try {
            for (r in wm.scanResults.sortedByDescending { it.level }.take(60)) {
                @Suppress("DEPRECATION")
                val ssid = r.SSID ?: ""
                arr.put(JSONObject().put("bssid", r.BSSID).put("ssid", ssid.trim('"')).put("rssi", r.level).put("ch", channel(r.frequency)))
            }
        } catch (_: SecurityException) {
            return null
        }
        return arr
    }

    private fun channel(f: Int): Int = when {
        f == 2484 -> 14
        f in 2412..2472 -> (f - 2407) / 5
        f in 5000..5900 -> (f - 5000) / 5
        f in 5955..7115 -> (f - 5950) / 5
        else -> 0
    }

    // ---------------- Bericht ----------------

    private fun report() {
        val list = seen.entries.sortedByDescending { it.value.rssi }.take(MAX_BLE)
        seen.clear()
        val body = JSONObject()
            .put("scanner", prefs.scannerName())
            .put("fw", "machsdir-android/" + appVersion() + " (Android " + Build.VERSION.RELEASE + ")")
        if (prefs.ble) {
            val ble = JSONArray()
            for ((mac, s) in list) {
                val o = JSONObject().put("mac", mac).put("rssi", s.rssi).put("adv", s.adv)
                if (!s.name.isNullOrBlank()) o.put("name", s.name)
                ble.put(o)
            }
            body.put("ble", ble)
        }
        wifiList()?.let { body.put("wifi", it) }
        val url = prefs.url
        val secret = prefs.secret
        net.execute { post(url, secret, body, list.size) }
    }

    private fun post(url: String, secret: String, body: JSONObject, nBle: Int) {
        val time = SimpleDateFormat("HH:mm:ss", Locale.getDefault()).format(Date())
        try {
            val c = URL(url).openConnection() as HttpURLConnection
            c.requestMethod = "POST"
            c.connectTimeout = 15000
            c.readTimeout = 20000
            c.doOutput = true
            c.setRequestProperty("Content-Type", "application/json")
            c.setRequestProperty("User-Agent", "machsdir-android/" + appVersion())
            if (secret.isNotEmpty()) c.setRequestProperty("X-Machsdir-Secret", secret)
            c.outputStream.use { it.write(body.toString().toByteArray(Charsets.UTF_8)) }
            val code = c.responseCode
            val text = (if (code < 400) c.inputStream else c.errorStream)?.bufferedReader()?.use { it.readText() } ?: ""
            c.disconnect()
            val j = try { JSONObject(text) } catch (_: Exception) { null }
            if (code == 200 && j?.optBoolean("ok") == true) {
                reports++
                val d = j.getJSONObject("data")
                val wifiN = body.optJSONArray("wifi")?.length() ?: 0
                status(Prefs.t(
                    "$time ✓ $nBle Bluetooth, $wifiN WLAN · ${d.optInt("sensors")} Sensoren · ${d.optInt("applied")} Werte weitergegeben",
                    "$time ✓ $nBle Bluetooth, $wifiN Wi-Fi · ${d.optInt("sensors")} sensors · ${d.optInt("applied")} values passed on"))
            } else {
                val msg = j?.optJSONObject("error")?.optString("message") ?: "HTTP $code"
                status("$time ✗ $msg")
            }
        } catch (e: Exception) {
            status("$time ✗ " + (e.message ?: e.javaClass.simpleName))
        }
    }

    private fun appVersion(): String = try {
        packageManager.getPackageInfo(packageName, 0).versionName ?: "?"
    } catch (_: Exception) { "?" }

    // ---------------- Anzeige ----------------

    private fun status(s: String) {
        prefs.status = s
        if (prefs.running) getSystemService(NotificationManager::class.java)?.notify(NOTIF_ID, notification(s))
    }

    private fun notification(text: String): Notification {
        val open = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        val stop = PendingIntent.getService(this, 1, Intent(this, ScanService::class.java).setAction(ACTION_STOP), PendingIntent.FLAG_IMMUTABLE)
        return Notification.Builder(this, CHANNEL)
            .setSmallIcon(R.drawable.ic_stat)
            .setContentTitle(Prefs.t("Funk-Scanner aktiv", "Radio scanner active") + " · " + prefs.scannerName())
            .setContentText(text)
            .setStyle(Notification.BigTextStyle().bigText(text))
            .setOngoing(true)
            .setContentIntent(open)
            .addAction(Notification.Action.Builder(null, Prefs.t("Stopp", "Stop"), stop).build())
            .build()
    }
}
