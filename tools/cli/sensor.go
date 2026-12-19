package main

// machsdir sensor – Raspberry Pi als Selbstbau-Sensor (gleiche Weboberfläche und gleiches Berichtsformat wie die
// ESP32-Firmware „machsdir.io Sensor“), dazu Weiterleitung für Boards ohne Netz (Pico, STM32), die über USB
// Zeilen „MDREP {…}“ schicken.
//
// Hardware (nur Linux, sensor_linux.go): DS18B20 über 1-Wire (Kernel-Treiber w1-gpio), BH1750 / BME280 / ADS1115
// über /dev/i2c-1, PIR / Reed / HC-SR04 über die GPIO-Zeichenschnittstelle (gpiochip, v2).

import (
	"bufio"
	"bytes"
	"crypto/sha256"
	_ "embed"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"math"
	"net"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
	"sync"
	"syscall"
	"time"
)

//go:embed webui.html
var sensorUI string

// Standard-Pins (BCM) – müssen zu app/Diy/Boards.php ('rpi') passen. Boden/LDR: Kanal am ADS1115.
var piDefaults = sensorMods{SDA: 2, SCL: 3, DS: false, DSPin: 4, PIR: false, PIRPin: 17, Con: false, ConPin: 27, Soil: false, SoilPin: 0,
	SoilDry: 2800, SoilWet: 1200, LDR: false, LDRPin: 1, SR: false, Trig: 23, Echo: 24,
	DHTPin: 4, DHTType: 22, UartRx: 24, UartTx: 23, INAShunt: 100, ACSPin: 2, ACSSens: 185, PulsePin: 27, PulsePer: 1000, LeakPin: 17,
	HXDt: 24, HXSck: 23, MQPin: 3, SpiSck: 23, SpiMiso: 24, SpiMosi: 27, SpiCs: 17, RtdR0: 100, RtdRef: 430, RtdWires: 4}

// Für die Pin-Auswahl in der Weboberfläche (BCM). 0/1 (ID-EEPROM) und 14/15 (UART) bleiben frei.
var piDig = []int{4, 5, 6, 12, 13, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27}

type sensorMods struct {
	SDA     int  `json:"sda"`
	SCL     int  `json:"scl"`
	DS      bool `json:"ds18b20"`
	DSPin   int  `json:"ds_pin"`
	BH      bool `json:"bh1750"`
	BME     bool `json:"bme280"`
	PIR     bool `json:"pir"`
	PIRPin  int  `json:"pir_pin"`
	Con     bool `json:"contact"`
	ConPin  int  `json:"contact_pin"`
	ConInv  bool `json:"contact_inv"`
	Soil    bool `json:"soil"`
	SoilPin int  `json:"soil_pin"`
	SoilDry int  `json:"soil_dry"`
	SoilWet int  `json:"soil_wet"`
	LDR     bool `json:"ldr"`
	LDRPin  int  `json:"ldr_pin"`
	SR      bool `json:"hcsr04"`
	Trig    int  `json:"trig"`
	Echo    int  `json:"echo"`
	// ab 4.20 – auf dem Pi gelesen: sht, aht20, bme680, scd4x, ina, tsl2591, mpu6050, leak, acs712 (Gleichstrom), mq.
	// Die übrigen Schlüssel werden nur gespeichert, damit die gemeinsame Weboberfläche nichts verliert.
	SHT      bool    `json:"sht"`
	AHT      bool    `json:"aht20"`
	B68      bool    `json:"bme680"`
	SCD      bool    `json:"scd4x"`
	SGP      bool    `json:"sgp"`
	DHT      bool    `json:"dht"`
	DHTPin   int     `json:"dht_pin"`
	DHTType  int     `json:"dht_type"`
	MHZ      bool    `json:"mhz19"`
	SDS      bool    `json:"sds011"`
	PMS      bool    `json:"pms5003"`
	UartRx   int     `json:"uart_rx"`
	UartTx   int     `json:"uart_tx"`
	INA      bool    `json:"ina"`
	INAShunt int     `json:"ina_shunt"`
	ACS      bool    `json:"acs712"`
	ACSPin   int     `json:"acs_pin"`
	ACSSens  int     `json:"acs_sens"`
	ACSZero  int     `json:"acs_zero"`
	ACSAc    bool    `json:"acs_ac"`
	Pulse    bool    `json:"pulse"`
	PulsePin int     `json:"pulse_pin"`
	PulseK   int     `json:"pulse_kind"`
	PulsePer float64 `json:"pulse_per"`
	Leak     bool    `json:"leak"`
	LeakPin  int     `json:"leak_pin"`
	LeakInv  bool    `json:"leak_inv"`
	VL       bool    `json:"vl53"`
	MPU      bool    `json:"mpu6050"`
	HX       bool    `json:"hx711"`
	HXDt     int     `json:"hx_dt"`
	HXSck    int     `json:"hx_sck"`
	HXOff    int     `json:"hx_off"`
	HXScale  float64 `json:"hx_scale"`
	MQ       bool    `json:"mq"`
	MQPin    int     `json:"mq_pin"`
	TC       bool    `json:"max6675"`
	RTD      bool    `json:"max31865"`
	SpiSck   int     `json:"spi_sck"`
	SpiMiso  int     `json:"spi_miso"`
	SpiMosi  int     `json:"spi_mosi"`
	SpiCs    int     `json:"spi_cs"`
	RtdR0    int     `json:"rtd_r0"`
	RtdRef   int     `json:"rtd_ref"`
	RtdWires int     `json:"rtd_wires"`
	TSL      bool    `json:"tsl2591"`
}

type sensorCfg struct {
	Name     string     `json:"name"`
	Key      string     `json:"key"`
	Server   string     `json:"server"`
	Interval int        `json:"interval"`
	UIPass   string     `json:"uipass"`
	Mods     sensorMods `json:"mods"`
	CfgSeq   int        `json:"cfg_seq"` // zuletzt übernommene Änderung aus machsdir.io (Fernparametrierung)
}

// Messung, die nicht ankam (kein Netz, Server-Fehler) – wird später mit Zeitstempel nachgesendet
type sensorBuffered struct {
	at      time.Time
	sensors map[string]map[string]any
}

const sensorBufMax = 48

// Zugriff auf die Hardware – unter Linux echt, sonst „nicht verfügbar“; in Tests nachgebildet.
type sensorHW interface {
	DS18B20() (map[string]float64, error)                    // Kennung → °C
	I2C(addr uint16, write []byte, read int) ([]byte, error) // Bus 1
	GPIOIn(pin int, pullUp bool) (bool, error)
	Ultrasonic(trig, echo int) (float64, error) // cm
	Close()
}

type sensorApp struct {
	mu       sync.Mutex
	path     string
	cfg      sensorCfg
	hw       sensorHW
	hc       *http.Client
	node     string
	board    string
	started  time.Time
	live     map[string]map[string]any
	found    map[string]any
	soilMv   int
	lastCode int
	lastMsg  string
	lastSend time.Time
	lastPIR  int
	lastCon  int
	lastLeak int
	scd      bool
	relays   map[string]time.Time // Weiterleitungen: Knoten → zuletzt gesehen
	bme      *bmeCal
	buf      []sensorBuffered // nicht angekommene Messungen
	relayW   io.Writer        // Rückkanal zum Board an USB (Einstellungen aus machsdir.io)
}

var keyRe = regexp.MustCompile(`^mdk_([a-f0-9]{64})_([A-Za-z0-9]{12,100})$`)

func sensorCmd(argv []string) int {
	path := ""
	listen := ":8780"
	var serials []string
	once, enable := false, false
	for i := 0; i < len(argv); i++ {
		a := argv[i]
		next := func() string {
			if i+1 < len(argv) {
				i++
				return argv[i]
			}
			return ""
		}
		switch {
		case a == "--config":
			path = next()
		case a == "--listen":
			listen = next()
		case a == "--serial":
			serials = append(serials, next())
		case a == "--once":
			once = true
		case a == "--enable":
			enable = true
		case a == "-h" || a == "--help":
			fmt.Print(`machsdir sensor – Raspberry Pi als Selbstbau-Sensor für machsdir.io

  machsdir sensor                       Dienst: misst, meldet und zeigt die Weboberfläche auf Port 8780
  machsdir sensor --once                einmal messen und die Werte ausgeben
  machsdir sensor --serial /dev/ttyACM0 zusätzlich Berichte eines Picos/STM32 über USB weiterleiten (mehrfach möglich)
  sudo machsdir sensor --enable         als Dienst einrichten und starten (systemd)

  --config DATEI   Einstellungen (Standard: /var/lib/machsdir/sensor.json im Dienst, sonst ~/.config/machsdir/sensor.json)
  --listen ADR     Weboberfläche, Standard :8780

Einmalig auf dem Pi: in /boot/firmware/config.txt  dtparam=i2c_arm=on  und  dtoverlay=w1-gpio,gpiopin=4
Geräteschlüssel (mdk_…) und Module stellst du in der Weboberfläche ein.
`)
			return 0
		default:
			fmt.Fprintln(os.Stderr, "Unbekannte Angabe:", a)
			return 2
		}
	}
	if enable {
		return sensorEnable()
	}
	app := newSensorApp(sensorCfgPath(path), openHW())
	defer app.hw.Close()
	if once {
		app.readAll()
		b, _ := json.MarshalIndent(app.liveCopy(), "", "  ")
		fmt.Println(string(b))
		return 0
	}
	for _, s := range serials {
		go app.relaySerial(s)
	}
	go app.loop()
	srv := &http.Server{Addr: listen, Handler: app.handler(), ReadHeaderTimeout: 10 * time.Second}
	fmt.Printf("machsdir sensor %s (%s) – Weboberfläche: http://%s%s\n", app.node, app.board, hostIP(), listen)
	if err := srv.ListenAndServe(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		return 1
	}
	return 0
}

func sensorCfgPath(p string) string {
	if p != "" {
		return p
	}
	if d := os.Getenv("MACHSDIR_STATE_DIR"); d != "" {
		return filepath.Join(d, "sensor.json")
	}
	dir, err := os.UserConfigDir()
	if err != nil {
		dir = "."
	}
	return filepath.Join(dir, "machsdir", "sensor.json")
}

func newSensorApp(path string, hw sensorHW) *sensorApp {
	a := &sensorApp{path: path, hw: hw, hc: &http.Client{Timeout: 20 * time.Second}, started: time.Now(), lastPIR: -1, lastCon: -1, lastLeak: -1,
		live: map[string]map[string]any{}, found: map[string]any{}, relays: map[string]time.Time{}}
	a.cfg = sensorCfg{Server: "https://api.machsdir.io/v1/in/", Interval: 300, Mods: piDefaults}
	if b, err := os.ReadFile(path); err == nil {
		_ = json.Unmarshal(b, &a.cfg)
	}
	if a.cfg.Interval < 30 {
		a.cfg.Interval = 30
	}
	a.node, a.board = nodeIdentity()
	return a
}

// Knoten-Name aus /etc/machine-id (stabil, verrät nichts), Board aus dem Gerätebaum.
func nodeIdentity() (string, string) {
	id, _ := os.ReadFile("/etc/machine-id")
	if len(id) == 0 {
		h, _ := os.Hostname()
		id = []byte(h)
	}
	sum := sha256.Sum256(bytes.TrimSpace(id))
	board := "linux"
	if m, err := os.ReadFile("/proc/device-tree/model"); err == nil {
		s := strings.ToLower(string(bytes.Trim(m, "\x00\n ")))
		switch {
		case strings.Contains(s, "raspberry pi 5"):
			board = "rpi-5"
		case strings.Contains(s, "raspberry pi 4"):
			board = "rpi-4"
		case strings.Contains(s, "raspberry pi 3"):
			board = "rpi-3"
		case strings.Contains(s, "zero 2"):
			board = "rpi-zero2w"
		case strings.Contains(s, "raspberry pi"):
			board = "rpi"
		}
	}
	return "machsdir-" + hex.EncodeToString(sum[:3]), board
}

func (a *sensorApp) save() error {
	a.mu.Lock()
	b, _ := json.MarshalIndent(a.cfg, "", "  ")
	a.mu.Unlock()
	if err := os.MkdirAll(filepath.Dir(a.path), 0o750); err != nil {
		return err
	}
	tmp := a.path + ".tmp"
	if err := os.WriteFile(tmp, b, 0o600); err != nil {
		return err
	}
	return os.Rename(tmp, a.path)
}

// ---------------- Messen ----------------

func round(v float64, n int) float64 {
	p := math.Pow(10, float64(n))
	return math.Round(v*p) / p
}

func (a *sensorApp) readAll() {
	a.mu.Lock()
	m := a.cfg.Mods
	a.mu.Unlock()
	live := map[string]map[string]any{}
	found := map[string]any{}
	if m.DS {
		t, err := a.hw.DS18B20()
		found["ds18b20"] = len(t)
		if err == nil {
			for id, c := range t {
				live["ds18b20:"+id] = map[string]any{"temperature": round(c, 2)}
			}
		}
	}
	if m.BH {
		if lx, err := readBH1750(a.hw); err == nil {
			live["bh1750:0"] = map[string]any{"illuminance": round(lx, 1)}
			found["bh1750"] = 1
		} else {
			found["bh1750"] = 0
		}
	}
	if m.BME {
		if a.bme == nil {
			a.bme, _ = bmeInit(a.hw)
		}
		if a.bme != nil {
			if t, p, h, err := a.bme.read(a.hw); err == nil {
				f := map[string]any{"temperature": round(t, 2), "pressure": round(p, 1)}
				key := "bmp280:0"
				if a.bme.hum {
					f["humidity"] = round(h, 1)
					key = "bme280:0"
				}
				live[key] = f
			}
			found["bme280"] = map[bool]string{true: "BME280", false: "BMP280"}[a.bme.hum]
		} else {
			found["bme280"] = ""
		}
	}
	if m.PIR {
		if v, err := a.hw.GPIOIn(m.PIRPin, false); err == nil {
			live["pir:0"] = map[string]any{"motion": v}
		}
	}
	if m.Con {
		if v, err := a.hw.GPIOIn(m.ConPin, true); err == nil {
			live["contact:0"] = map[string]any{"open": v != m.ConInv}
		}
	}
	if m.Soil {
		if mv, err := readADS(a.hw, m.SoilPin); err == nil {
			span := float64(m.SoilDry - m.SoilWet)
			pct := 0.0
			if span != 0 {
				pct = float64(m.SoilDry-mv) * 100 / span
			}
			live["soil:0"] = map[string]any{"moisture": math.Round(math.Max(0, math.Min(100, pct))), "raw_mv": mv}
			a.mu.Lock()
			a.soilMv = mv
			a.mu.Unlock()
		}
	}
	if m.LDR {
		if mv, err := readADS(a.hw, m.LDRPin); err == nil {
			live["ldr:0"] = map[string]any{"light": math.Round(math.Max(0, math.Min(100, float64(mv)*100/3300)))}
		}
	}
	if m.SR {
		if d, err := a.hw.Ultrasonic(m.Trig, m.Echo); err == nil && d >= 2 && d <= 600 {
			live["hcsr04:0"] = map[string]any{"distance": round(d, 1)}
		}
	}
	a.readMore(m, live, found)
	a.mu.Lock()
	a.live, a.found = live, found
	a.mu.Unlock()
}

func (a *sensorApp) liveCopy() map[string]map[string]any {
	a.mu.Lock()
	defer a.mu.Unlock()
	out := make(map[string]map[string]any, len(a.live))
	for k, v := range a.live {
		out[k] = v
	}
	return out
}

// Bewegung/Tür geändert? (→ sofort melden)
func (a *sensorApp) changed() bool {
	a.mu.Lock()
	m := a.cfg.Mods
	a.mu.Unlock()
	c := false
	if m.PIR {
		if v, err := a.hw.GPIOIn(m.PIRPin, false); err == nil {
			n := map[bool]int{true: 1, false: 0}[v]
			if a.lastPIR >= 0 && n != a.lastPIR {
				c = true
			}
			a.lastPIR = n
		}
	}
	if m.Con {
		if v, err := a.hw.GPIOIn(m.ConPin, true); err == nil {
			n := map[bool]int{true: 1, false: 0}[v != m.ConInv]
			if a.lastCon >= 0 && n != a.lastCon {
				c = true
			}
			a.lastCon = n
		}
	}
	if m.Leak {
		if v, err := a.hw.GPIOIn(m.LeakPin, true); err == nil {
			n := map[bool]int{true: 1, false: 0}[!v != m.LeakInv]
			if a.lastLeak >= 0 && n != a.lastLeak {
				c = true
			}
			a.lastLeak = n
		}
	}
	return c
}

// ---------------- Melden ----------------

func (a *sensorApp) post(key string, body map[string]any) (int, string) {
	code, msg, _ := a.postRaw(key, body)
	return code, msg
}

// Wie post, liefert zusätzlich die Antwort von machsdir.io (z. B. offene Einstellungen „cfg“).
func (a *sensorApp) postRaw(key string, body map[string]any) (int, string, []byte) {
	m := keyRe.FindStringSubmatch(key)
	if m == nil {
		return -1, "key", nil
	}
	a.mu.Lock()
	server := a.cfg.Server
	a.mu.Unlock()
	if !strings.HasSuffix(server, "/") {
		server += "/"
	}
	b, _ := json.Marshal(body)
	req, err := http.NewRequest("POST", server+m[1], bytes.NewReader(b))
	if err != nil {
		return -3, err.Error(), nil
	}
	req.Header.Set("Content-Type", "application/json")
	req.Header.Set("X-Machsdir-Secret", m[2])
	req.Header.Set("User-Agent", "machsdir-cli/"+version)
	res, err := a.hc.Do(req)
	if err != nil {
		return -3, err.Error(), nil
	}
	defer res.Body.Close()
	raw, _ := io.ReadAll(io.LimitReader(res.Body, 64<<10))
	msg := ""
	if res.StatusCode != 200 {
		var e struct {
			Error struct {
				Message string `json:"message"`
			} `json:"error"`
		}
		_ = json.Unmarshal(raw, &e)
		msg = e.Error.Message
	}
	return res.StatusCode, msg, raw
}

// Offene Einstellungen aus der Antwort von machsdir.io: {"cfg":{"seq":n,"set":{"name":…,"interval":…}}}
func remoteCfg(raw []byte) (int, map[string]any) {
	var r struct {
		Cfg *struct {
			Seq int            `json:"seq"`
			Set map[string]any `json:"set"`
		} `json:"cfg"`
	}
	if json.Unmarshal(raw, &r) != nil || r.Cfg == nil || r.Cfg.Seq <= 0 {
		return 0, nil
	}
	// Nur was dieses Gerät kann: Name und Sendeintervall (geprüft wie auf der Geräteseite)
	set := map[string]any{}
	if v, ok := r.Cfg.Set["name"].(string); ok {
		set["name"] = truncRunes(strings.TrimSpace(v), 24)
	}
	if v, ok := r.Cfg.Set["interval"].(float64); ok && v >= 30 && v <= 86400 {
		set["interval"] = v
	}
	return r.Cfg.Seq, set
}

// Einstellungen aus machsdir.io für den Pi selbst übernehmen
func (a *sensorApp) applyRemote(raw []byte) {
	seq, set := remoteCfg(raw)
	a.mu.Lock()
	cur := a.cfg.CfgSeq
	a.mu.Unlock()
	if seq <= cur {
		return
	}
	_ = a.applyConfig(set)
	a.mu.Lock()
	a.cfg.CfgSeq = seq
	a.lastSend = time.Time{} // gleich melden, damit machsdir.io die Übernahme sieht
	a.mu.Unlock()
	_ = a.save()
	fmt.Printf("Einstellungen aus machsdir.io übernommen (Nr. %d)\n", seq)
}

func (a *sensorApp) report() int {
	a.readAll()
	a.mu.Lock()
	key, name := a.cfg.Key, a.cfg.Name
	a.mu.Unlock()
	if name == "" {
		name = a.node
	}
	a.mu.Lock()
	interval, seq := a.cfg.Interval, a.cfg.CfgSeq
	a.mu.Unlock()
	live := a.liveCopy()
	body := map[string]any{"node": a.node, "name": name, "fw": "machsdir-cli/" + version, "board": a.board, "ip": hostIP(),
		"uptime": int(time.Since(a.started).Seconds()), "sensors": live,
		"cfg_seq": seq, "cfg": map[string]any{"name": name, "interval": interval}, "caps": map[string]any{}}
	code, msg, raw := a.postRaw(key, body)
	a.mu.Lock()
	a.lastCode, a.lastMsg, a.lastSend = code, msg, time.Now()
	if code <= 0 && code != -1 || code >= 500 {
		// kein Weg zu machsdir.io: merken und später mit Zeitstempel nachsenden
		if len(a.buf) >= sensorBufMax {
			a.buf = a.buf[1:]
		}
		a.buf = append(a.buf, sensorBuffered{at: time.Now(), sensors: live})
	}
	a.mu.Unlock()
	if code != 200 {
		fmt.Fprintf(os.Stderr, "Bericht: %d %s\n", code, msg)
		return code
	}
	a.applyRemote(raw)
	a.flushBuffered(key, name)
	return code
}

// Gepufferte Messungen nachsenden (mit „ts“, höchstens 7 Tage alt – sonst nimmt machsdir.io sie nicht an)
func (a *sensorApp) flushBuffered(key, name string) {
	for i := 0; i < 10; i++ {
		a.mu.Lock()
		if len(a.buf) == 0 {
			a.mu.Unlock()
			return
		}
		e := a.buf[0]
		a.mu.Unlock()
		code, _ := a.post(key, map[string]any{"node": a.node, "name": name, "fw": "machsdir-cli/" + version, "board": a.board,
			"ts": e.at.Unix(), "sensors": e.sensors})
		if code != 200 && (code < 400 || code >= 500 || code == 429) {
			return // später noch einmal
		}
		a.mu.Lock()
		if len(a.buf) > 0 {
			a.buf = a.buf[1:]
		}
		a.mu.Unlock()
	}
}

func (a *sensorApp) loop() {
	a.readAll()
	time.Sleep(3 * time.Second)
	lastEvent := time.Time{}
	tick := time.NewTicker(250 * time.Millisecond)
	defer tick.Stop()
	lastRead := time.Now()
	for range tick.C {
		a.mu.Lock()
		iv := time.Duration(a.cfg.Interval) * time.Second
		hasKey := a.cfg.Key != ""
		last := a.lastSend
		a.mu.Unlock()
		if !hasKey {
			if time.Since(lastRead) > 5*time.Second {
				a.readAll()
				lastRead = time.Now()
			}
			continue
		}
		if a.changed() && time.Since(lastEvent) > 3*time.Second {
			lastEvent = time.Now()
			a.report()
			continue
		}
		if last.IsZero() || time.Since(last) > iv {
			a.report()
		} else if time.Since(lastRead) > 5*time.Second {
			a.readAll()
			lastRead = time.Now()
		}
	}
}

// Berichte eines Boards ohne Netz (Pico, STM32) über USB weiterleiten: Zeilen „MDREP {…}“.
func (a *sensorApp) relaySerial(path string) {
	for {
		conn, err := openSerial(path, 115200, 8, 1, "N")
		if err != nil {
			fmt.Fprintln(os.Stderr, "Weiterleitung:", err)
			time.Sleep(10 * time.Second)
			continue
		}
		fmt.Println("Weiterleitung aktiv:", path)
		a.mu.Lock()
		a.relayW = conn
		a.mu.Unlock()
		a.relayLines(conn)
		a.mu.Lock()
		a.relayW = nil
		a.mu.Unlock()
		conn.Close()
		time.Sleep(3 * time.Second)
	}
}

// Liest Zeilen und leitet MDREP-Berichte weiter, bis der Datenstrom endet (Board abgesteckt).
func (a *sensorApp) relayLines(r io.Reader) {
	var buf []byte
	tmp := make([]byte, 512)
	for {
		n, err := r.Read(tmp)
		if n > 0 {
			buf = append(buf, tmp[:n]...)
			for {
				i := bytes.IndexByte(buf, '\n')
				if i < 0 {
					break
				}
				a.relayLine(string(bytes.TrimSpace(buf[:i])))
				buf = buf[i+1:]
			}
			if len(buf) > 8192 {
				buf = nil
			}
			continue
		}
		if err != nil && !errors.Is(err, syscall.EAGAIN) && !errors.Is(err, syscall.EINTR) {
			return // EOF oder Gerät weg → neu öffnen
		}
		time.Sleep(20 * time.Millisecond)
	}
}

func (a *sensorApp) relayLine(line string) (int, bool) {
	if !strings.HasPrefix(line, "MDREP ") {
		return 0, false
	}
	var body map[string]any
	if json.Unmarshal([]byte(line[6:]), &body) != nil {
		return 0, false
	}
	node, _ := body["node"].(string)
	a.mu.Lock()
	key := a.cfg.Key
	a.relays[node] = time.Now()
	a.mu.Unlock()
	code, msg, raw := a.postRaw(key, body)
	if code != 200 {
		fmt.Fprintf(os.Stderr, "Weiterleitung %s: %d %s\n", node, code, msg)
	}
	// Einstellungen aus machsdir.io für das Board an USB: als MDCFG-Zeile zurückschicken (es speichert und startet neu)
	if seq, set := remoteCfg(raw); code == 200 && seq > 0 {
		set["cseq"] = seq
		b, _ := json.Marshal(set)
		a.mu.Lock()
		w := a.relayW
		a.mu.Unlock()
		if w != nil {
			_, _ = fmt.Fprintf(w, "MDCFG %s\n", b)
			fmt.Printf("Einstellungen an %s (Nr. %d)\n", node, seq)
		}
	}
	return code, true
}

// ---------------- Weboberfläche (gleiche API wie die ESP32-Firmware) ----------------

func (a *sensorApp) handler() http.Handler {
	mux := http.NewServeMux()
	auth := func(h http.HandlerFunc) http.HandlerFunc {
		return func(w http.ResponseWriter, r *http.Request) {
			a.mu.Lock()
			pw := a.cfg.UIPass
			a.mu.Unlock()
			if pw != "" {
				u, p, ok := r.BasicAuth()
				if !ok || u != "admin" || p != pw {
					w.Header().Set("WWW-Authenticate", `Basic realm="machsdir.io Sensor"`)
					http.Error(w, "Anmeldung nötig", 401)
					return
				}
			}
			h(w, r)
		}
	}
	// Schreibende Anfragen nur als JSON (fremde Webseiten können so nichts heimlich ändern)
	post := func(h func(http.ResponseWriter, map[string]any)) http.HandlerFunc {
		return auth(func(w http.ResponseWriter, r *http.Request) {
			if r.Method != "POST" || !strings.HasPrefix(r.Header.Get("Content-Type"), "application/json") {
				http.Error(w, `{"ok":false,"error":"json"}`, 400)
				return
			}
			var d map[string]any
			if json.NewDecoder(io.LimitReader(r.Body, 64<<10)).Decode(&d) != nil {
				http.Error(w, `{"ok":false,"error":"json"}`, 400)
				return
			}
			h(w, d)
		})
	}
	mux.HandleFunc("/", auth(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path != "/" {
			http.NotFound(w, r)
			return
		}
		w.Header().Set("Content-Type", "text/html; charset=utf-8")
		w.Header().Set("Cache-Control", "no-store")
		io.WriteString(w, sensorUI)
	}))
	mux.HandleFunc("/api/state", auth(func(w http.ResponseWriter, r *http.Request) { writeJSON(w, a.state()) }))
	mux.HandleFunc("/api/wifi/scan", auth(func(w http.ResponseWriter, r *http.Request) { writeJSON(w, []any{}) }))
	mux.HandleFunc("/api/wifi", post(func(w http.ResponseWriter, _ map[string]any) {
		http.Error(w, `{"ok":false,"error":"wifi"}`, 400) // WLAN stellt das Betriebssystem ein
	}))
	mux.HandleFunc("/api/config", post(func(w http.ResponseWriter, d map[string]any) {
		if err := a.applyConfig(d); err != nil {
			writeJSON(w, map[string]any{"ok": false, "error": err.Error()})
			return
		}
		writeJSON(w, map[string]any{"ok": true, "restart": false})
	}))
	mux.HandleFunc("/api/calib", post(func(w http.ResponseWriter, d map[string]any) {
		a.mu.Lock()
		on := a.cfg.Mods.Soil
		pin := a.cfg.Mods.SoilPin
		a.mu.Unlock()
		if !on {
			writeJSON(w, map[string]any{"ok": false})
			return
		}
		mv, err := readADS(a.hw, pin)
		if err != nil {
			writeJSON(w, map[string]any{"ok": false, "error": err.Error()})
			return
		}
		a.mu.Lock()
		if d["what"] == "dry" {
			a.cfg.Mods.SoilDry = mv
		} else {
			a.cfg.Mods.SoilWet = mv
		}
		a.mu.Unlock()
		_ = a.save()
		writeJSON(w, map[string]any{"ok": true})
	}))
	mux.HandleFunc("/api/send", post(func(w http.ResponseWriter, _ map[string]any) { writeJSON(w, map[string]any{"code": a.report()}) }))
	mux.HandleFunc("/api/restart", post(func(w http.ResponseWriter, _ map[string]any) {
		writeJSON(w, map[string]any{"ok": true})
		go func() { time.Sleep(500 * time.Millisecond); os.Exit(0) }() // systemd startet neu
	}))
	mux.HandleFunc("/api/reset", post(func(w http.ResponseWriter, _ map[string]any) {
		a.mu.Lock()
		a.cfg = sensorCfg{Server: "https://api.machsdir.io/v1/in/", Interval: 300, Mods: piDefaults}
		a.mu.Unlock()
		_ = a.save()
		writeJSON(w, map[string]any{"ok": true})
	}))
	return mux
}

func writeJSON(w http.ResponseWriter, v any) {
	w.Header().Set("Content-Type", "application/json")
	w.Header().Set("Cache-Control", "no-store")
	_ = json.NewEncoder(w).Encode(v)
}

func (a *sensorApp) applyConfig(d map[string]any) error {
	a.mu.Lock()
	c := a.cfg
	a.mu.Unlock()
	if v, ok := d["key"].(string); ok && strings.TrimSpace(v) != "" {
		v = strings.TrimSpace(v)
		if !keyRe.MatchString(v) {
			return errors.New("key")
		}
		c.Key = v
	}
	if v, ok := d["name"].(string); ok {
		c.Name = truncRunes(strings.TrimSpace(v), 24)
	}
	if v, ok := d["server"].(string); ok && strings.HasPrefix(v, "http") {
		c.Server = truncRunes(v, 200)
	}
	if v, ok := d["interval"].(float64); ok {
		c.Interval = int(math.Max(30, math.Min(86400, v)))
	}
	if v, ok := d["uipass"].(string); ok && v != "" {
		if v == "-" {
			c.UIPass = ""
		} else {
			c.UIPass = truncRunes(v, 64)
		}
	}
	if m, ok := d["mods"].(map[string]any); ok {
		b, _ := json.Marshal(m)
		mods := c.Mods
		if json.Unmarshal(b, &mods) == nil {
			mods.SDA, mods.SCL = 2, 3 // fester I²C-Bus 1
			c.Mods = mods
		}
	}
	a.mu.Lock()
	a.cfg = c
	a.bme = nil
	a.mu.Unlock()
	return a.save()
}

func truncRunes(s string, n int) string {
	r := []rune(s)
	if len(r) > n {
		return string(r[:n])
	}
	return s
}

func (a *sensorApp) state() map[string]any {
	a.mu.Lock()
	defer a.mu.Unlock()
	c := a.cfg
	ago, next := 0, 0
	if !a.lastSend.IsZero() {
		ago = int(time.Since(a.lastSend).Seconds())
		next = c.Interval - ago
		if next < 0 {
			next = 0
		}
	}
	relays := []string{}
	for n, t := range a.relays {
		if time.Since(t) < 30*time.Minute {
			relays = append(relays, n)
		}
	}
	sort.Strings(relays)
	adcNames := map[string]string{}
	for i := 0; i < 4; i++ {
		adcNames[fmt.Sprint(i)] = fmt.Sprintf("ADS1115 A%d", i)
	}
	return map[string]any{
		"node": a.node, "name": c.Name, "fw": "machsdir-cli/" + version, "board": a.board, "host": hostName(), "uptime": int(time.Since(a.started).Seconds()),
		"bat_mv": 0, "wifi_fail": false, "no_wifi": true, "relays": relays,
		"ap":     map[string]any{"on": false, "ssid": "", "clients": 0},
		"sta":    map[string]any{"ok": true, "ssid": "", "ip": hostIP(), "rssi": 0},
		"report": map[string]any{"code": a.lastCode, "msg": a.lastMsg, "ago": ago, "next": next},
		"values": a.live, "found": a.found, "soil_mv": a.soilMv,
		"cfg": map[string]any{"name": c.Name, "ssid": "", "server": c.Server, "interval": c.Interval, "key_set": c.Key != "", "pass_set": false,
			"uipass_set": c.UIPass != "", "mods": c.Mods, "cfg_seq": c.CfgSeq},
		"net":       map[string]any{"buf": len(a.buf)},
		"reserved":  []int{0, 1, 14, 15},
		"pins":      map[string]any{"dig": piDig, "in": piDig, "adc": []int{0, 1, 2, 3}},
		"pin_names": map[string]any{"adc": adcNames},
	}
}

func hostName() string {
	h, _ := os.Hostname()
	return h
}

func hostIP() string {
	addrs, err := net.InterfaceAddrs()
	if err == nil {
		for _, a := range addrs {
			if n, ok := a.(*net.IPNet); ok && !n.IP.IsLoopback() && n.IP.To4() != nil {
				return n.IP.String()
			}
		}
	}
	return "127.0.0.1"
}

// ---------------- Sensoren am I²C-Bus ----------------

func readBH1750(hw sensorHW) (float64, error) {
	for _, addr := range []uint16{0x23, 0x5C} {
		if _, err := hw.I2C(addr, []byte{0x01}, 0); err != nil { // einschalten
			continue
		}
		if _, err := hw.I2C(addr, []byte{0x20}, 0); err != nil { // einmalig, hohe Auflösung
			continue
		}
		time.Sleep(180 * time.Millisecond)
		b, err := hw.I2C(addr, nil, 2)
		if err != nil {
			return 0, err
		}
		return float64(uint16(b[0])<<8|uint16(b[1])) / 1.2, nil
	}
	return 0, errors.New("BH1750 nicht gefunden")
}

// ADS1115: Einzelmessung Kanal ch gegen GND, ±4,096 V, 128 Messungen/s. Ergebnis in mV.
func readADS(hw sensorHW, ch int) (int, error) {
	if ch < 0 || ch > 3 {
		return 0, errors.New("Kanal 0–3")
	}
	cfg := uint16(0x8000) | uint16(4+ch)<<12 | 1<<9 | 1<<8 | 4<<5 | 3
	if _, err := hw.I2C(0x48, []byte{0x01, byte(cfg >> 8), byte(cfg)}, 0); err != nil {
		return 0, errors.New("ADS1115 nicht gefunden (Adresse 0x48)")
	}
	time.Sleep(10 * time.Millisecond)
	b, err := hw.I2C(0x48, []byte{0x00}, 2)
	if err != nil {
		return 0, err
	}
	return adsMv(b), nil
}

func adsMv(b []byte) int {
	raw := int16(uint16(b[0])<<8 | uint16(b[1]))
	if raw < 0 {
		raw = 0
	}
	return int(raw) * 4096 / 32768
}

// BME280/BMP280 – Formeln (Gleitkomma) aus dem Bosch-Datenblatt.
type bmeCal struct {
	addr                           uint16
	hum                            bool
	T1                             uint16
	T2, T3                         int16
	P1                             uint16
	P2, P3, P4, P5, P6, P7, P8, P9 int16
	H1, H3                         uint8
	H2, H4, H5                     int16
	H6                             int8
}

func bmeInit(hw sensorHW) (*bmeCal, error) {
	for _, addr := range []uint16{0x76, 0x77} {
		id, err := hw.I2C(addr, []byte{0xD0}, 1)
		if err != nil || (id[0] != 0x60 && id[0] != 0x58) {
			continue
		}
		c := &bmeCal{addr: addr, hum: id[0] == 0x60}
		b, err := hw.I2C(addr, []byte{0x88}, 26)
		if err != nil {
			return nil, err
		}
		c.parse(b, nil)
		if c.hum {
			h, err := hw.I2C(addr, []byte{0xE1}, 7)
			if err != nil {
				return nil, err
			}
			c.parse(b, h)
			hw.I2C(addr, []byte{0xF2, 0x01}, 0)
		}
		hw.I2C(addr, []byte{0xF5, 0xA0}, 0)
		hw.I2C(addr, []byte{0xF4, 0x27}, 0)
		time.Sleep(50 * time.Millisecond)
		return c, nil
	}
	return nil, errors.New("BME280/BMP280 nicht gefunden")
}

func (c *bmeCal) parse(b, h []byte) {
	u := func(i int) uint16 { return uint16(b[i]) | uint16(b[i+1])<<8 }
	s := func(i int) int16 { return int16(u(i)) }
	c.T1, c.T2, c.T3 = u(0), s(2), s(4)
	c.P1, c.P2, c.P3, c.P4, c.P5, c.P6, c.P7, c.P8, c.P9 = u(6), s(8), s(10), s(12), s(14), s(16), s(18), s(20), s(22)
	c.H1 = b[25]
	if h != nil {
		c.H2 = int16(uint16(h[0]) | uint16(h[1])<<8)
		c.H3 = h[2]
		c.H4 = int16(int8(h[3]))*16 | int16(h[4]&0x0F)
		c.H5 = int16(int8(h[5]))*16 | int16(h[4]>>4)
		c.H6 = int8(h[6])
	}
}

func (c *bmeCal) read(hw sensorHW) (t, p, h float64, err error) {
	n := 6
	if c.hum {
		n = 8
	}
	d, err := hw.I2C(c.addr, []byte{0xF7}, n)
	if err != nil {
		return
	}
	adcP := int32(d[0])<<12 | int32(d[1])<<4 | int32(d[2])>>4
	adcT := int32(d[3])<<12 | int32(d[4])<<4 | int32(d[5])>>4
	if adcT == 0x80000 {
		return 0, 0, 0, errors.New("noch keine Messung")
	}
	adcH := int32(0)
	if c.hum {
		adcH = int32(d[6])<<8 | int32(d[7])
	}
	t, p, h = c.compensate(adcT, adcP, adcH)
	return
}

func (c *bmeCal) compensate(adcT, adcP, adcH int32) (t, p, h float64) {
	v1 := (float64(adcT)/16384 - float64(c.T1)/1024) * float64(c.T2)
	v2 := (float64(adcT)/131072 - float64(c.T1)/8192) * (float64(adcT)/131072 - float64(c.T1)/8192) * float64(c.T3)
	fine := v1 + v2
	t = fine / 5120
	a := fine/2 - 64000
	b := a * a * float64(c.P6) / 32768
	b += a * float64(c.P5) * 2
	b = b/4 + float64(c.P4)*65536
	a = (float64(c.P3)*a*a/524288 + float64(c.P2)*a) / 524288
	a = (1 + a/32768) * float64(c.P1)
	if a != 0 {
		q := 1048576 - float64(adcP)
		q = (q - b/4096) * 6250 / a
		a2 := float64(c.P9) * q * q / 2147483648
		b2 := q * float64(c.P8) / 32768
		p = (q + (a2+b2+float64(c.P7))/16) / 100
	}
	if c.hum {
		x := fine - 76800
		x = (float64(adcH) - (float64(c.H4)*64 + float64(c.H5)/16384*x)) * (float64(c.H2) / 65536 * (1 + float64(c.H6)/67108864*x*(1+float64(c.H3)/67108864*x)))
		x = x * (1 - float64(c.H1)*x/524288)
		h = math.Max(0, math.Min(100, x))
	}
	return
}

// ---------------- Dienst einrichten ----------------

const sensorUnit = `[Unit]
Description=machsdir Sensor (Raspberry Pi als Selbstbau-Sensor)
Documentation=https://machsdir.io/build
After=network-online.target
Wants=network-online.target

[Service]
Type=simple
User=machsdir
Group=machsdir
SupplementaryGroups=gpio i2c dialout
Environment=MACHSDIR_STATE_DIR=/var/lib/machsdir
StateDirectory=machsdir
ExecStart=/usr/bin/machsdir sensor $SENSOR_OPTS
EnvironmentFile=-/etc/machsdir/sensor.conf
Restart=always
RestartSec=5
NoNewPrivileges=yes
ProtectSystem=strict
ProtectHome=yes
PrivateTmp=yes

[Install]
WantedBy=multi-user.target
`

func sensorEnable() int {
	unit := "/lib/systemd/system/machsdir-sensor.service"
	if _, err := os.Stat(unit); err != nil {
		unit = "/etc/systemd/system/machsdir-sensor.service"
		if err := os.WriteFile(unit, []byte(sensorUnit), 0o644); err != nil {
			fmt.Fprintln(os.Stderr, "Dienst kann nicht angelegt werden (mit sudo starten):", err)
			return 1
		}
	}
	for _, args := range [][]string{{"daemon-reload"}, {"enable", "--now", "machsdir-sensor"}} {
		if out, err := exec.Command("systemctl", args...).CombinedOutput(); err != nil {
			fmt.Fprintf(os.Stderr, "systemctl %s: %v\n%s", strings.Join(args, " "), err, out)
			return 1
		}
	}
	fmt.Printf("Dienst machsdir-sensor läuft. Weboberfläche: http://%s:8780\n", hostIP())
	return 0
}

// Für Tests und das --once-Ausgabeformat: Zeilen eines Lesers als Text.
func readLines(r io.Reader) []string {
	var out []string
	s := bufio.NewScanner(r)
	for s.Scan() {
		out = append(out, s.Text())
	}
	return out
}
