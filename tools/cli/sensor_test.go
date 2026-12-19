package main

import (
	"encoding/json"
	"io"
	"math"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// Nachgebildete Hardware: I²C-Register je Adresse, GPIO-Zustände, 1-Wire-Werte.
type fakeHW struct {
	regs map[uint16]map[byte][]byte
	cur  map[uint16]byte
	gpio map[int]bool
	ds   map[string]float64
	last map[uint16][]byte
}

func newFake() *fakeHW {
	return &fakeHW{regs: map[uint16]map[byte][]byte{}, cur: map[uint16]byte{}, gpio: map[int]bool{}, ds: map[string]float64{}, last: map[uint16][]byte{}}
}
func (f *fakeHW) DS18B20() (map[string]float64, error) { return f.ds, nil }
func (f *fakeHW) I2C(addr uint16, w []byte, n int) ([]byte, error) {
	r, ok := f.regs[addr]
	if !ok {
		return nil, io.EOF
	}
	if len(w) > 0 {
		f.cur[addr] = w[0]
		f.last[addr] = append([]byte(nil), w...)
	}
	if n == 0 {
		return nil, nil
	}
	v := r[f.cur[addr]]
	out := make([]byte, n)
	copy(out, v)
	return out, nil
}
func (f *fakeHW) GPIOIn(pin int, pullUp bool) (bool, error) { return f.gpio[pin], nil }
func (f *fakeHW) Ultrasonic(t, e int) (float64, error)      { return 123.44, nil }
func (f *fakeHW) Close()                                    {}

func TestBMPDatasheet(t *testing.T) {
	// Beispielwerte aus dem BMP280-Datenblatt: 25,08 °C, 1006,53 hPa
	c := &bmeCal{T1: 27504, T2: 26435, T3: -1000, P1: 36477, P2: -10685, P3: 3024, P4: 2855, P5: 140, P6: -7, P7: 15500, P8: -14600, P9: 6000}
	temp, p, _ := c.compensate(519888, 415148, 0)
	if math.Abs(temp-25.08) > 0.01 || math.Abs(p-1006.53) > 0.05 {
		t.Fatalf("T=%.3f p=%.3f", temp, p)
	}
}

func TestBMEHumidity(t *testing.T) {
	// gleiche Kalibrierung wie im C-Test der Firmware: 27000 → ~38,3 %
	c := &bmeCal{hum: true, T1: 27504, T2: 26435, T3: -1000, H1: 75, H2: 362, H3: 0, H4: 313, H5: 50, H6: 30}
	// t_fine ≈ 128422 entspricht adcT 519888
	_, _, h := c.compensate(519888, 415148, 27000)
	if h < 36 || h > 41 {
		t.Fatalf("Feuchte %.2f", h)
	}
}

func TestW1Parse(t *testing.T) {
	if v, ok := parseW1Slave("72 01 4b 46 7f ff 0e 10 57 : crc=57 YES\n72 01 4b 46 7f ff 0e 10 57 t=23125\n"); !ok || v != 23.125 {
		t.Fatal(v, ok)
	}
	if _, ok := parseW1Slave("… crc=00 NO\n… t=23125"); ok {
		t.Fatal("CRC-Fehler übernommen")
	}
	if _, ok := parseW1Slave("YES t=85000"); ok {
		t.Fatal("85 °C (Einschaltwert) übernommen")
	}
}

func TestADS(t *testing.T) {
	if mv := adsMv([]byte{0x40, 0x00}); mv != 2048 {
		t.Fatal(mv)
	}
	if mv := adsMv([]byte{0xFF, 0xF0}); mv != 0 {
		t.Fatal("negativ →", mv)
	}
	f := newFake()
	f.regs[0x48] = map[byte][]byte{0x00: {0x30, 0x00}}
	mv, err := readADS(f, 1)
	if err != nil || mv != 1536 {
		t.Fatal(mv, err)
	}
	// Konfiguration: Start, AIN1 gegen GND, ±4,096 V, Einzelmessung, 128 SPS, ohne Komparator
	if w := f.last[0x48]; len(w) != 2 && w[0] != 0x00 {
		t.Fatal(w)
	}
}

func newTestApp(t *testing.T, hw sensorHW) *sensorApp {
	dir := t.TempDir()
	return newSensorApp(filepath.Join(dir, "sensor.json"), hw)
}

func TestReadAll(t *testing.T) {
	f := newFake()
	f.ds["2803166b2c4fff"] = 21.437
	f.regs[0x23] = map[byte][]byte{0x20: {0x01, 0x2C}} // 300 → 250 lx
	f.regs[0x48] = map[byte][]byte{0x00: {0x40, 0x00}} // 2048 mV
	f.gpio[17] = true
	f.gpio[27] = false
	a := newTestApp(t, f)
	a.cfg.Mods.DS, a.cfg.Mods.BH, a.cfg.Mods.PIR, a.cfg.Mods.Con, a.cfg.Mods.Soil, a.cfg.Mods.SR = true, true, true, true, true, true
	a.readAll()
	l := a.liveCopy()
	if l["ds18b20:2803166b2c4fff"]["temperature"] != 21.44 || l["bh1750:0"]["illuminance"] != 250.0 || l["pir:0"]["motion"] != true ||
		l["contact:0"]["open"] != false || l["soil:0"]["raw_mv"] != 2048 || l["hcsr04:0"]["distance"] != 123.4 {
		b, _ := json.Marshal(l)
		t.Fatal(string(b))
	}
	// (2800-2048)/(2800-1200) = 47 %
	if l["soil:0"]["moisture"] != 47.0 {
		t.Fatal(l["soil:0"])
	}
}

func TestChanged(t *testing.T) {
	f := newFake()
	a := newTestApp(t, f)
	a.cfg.Mods.Con = true
	if a.changed() {
		t.Fatal("erster Lauf meldet Änderung")
	}
	f.gpio[27] = true
	if !a.changed() {
		t.Fatal("Änderung nicht erkannt")
	}
	if a.changed() {
		t.Fatal("doppelt gemeldet")
	}
}

const testKey = "mdk_0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef_Geheim123456"

func TestReportAndRelay(t *testing.T) {
	var got []map[string]any
	var paths, secrets []string
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		var b map[string]any
		json.NewDecoder(r.Body).Decode(&b)
		got = append(got, b)
		paths = append(paths, r.URL.Path)
		secrets = append(secrets, r.Header.Get("X-Machsdir-Secret"))
		w.Write([]byte(`{"ok":true}`))
	}))
	defer srv.Close()
	f := newFake()
	f.ds["28aa"] = 20
	a := newTestApp(t, f)
	a.cfg.Server = srv.URL + "/v1/in"
	a.cfg.Key = testKey
	a.cfg.Mods.DS = true
	if code := a.report(); code != 200 {
		t.Fatal(code)
	}
	if paths[0] != "/v1/in/0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef" || secrets[0] != "Geheim123456" {
		t.Fatal(paths, secrets)
	}
	if got[0]["node"] == "" || got[0]["sensors"].(map[string]any)["ds18b20:28aa"] == nil {
		t.Fatal(got[0])
	}
	// Weiterleitung: nur MDREP-Zeilen
	a.relayLines(strings.NewReader("Start\nMDREP {\"node\":\"machsdir-pico\",\"sensors\":{\"pir:0\":{\"motion\":true}}}\nMDCFG OK 1\nMDREP kaputt\n"))
	if len(got) != 2 || got[1]["node"] != "machsdir-pico" {
		t.Fatal(len(got), got)
	}
	if _, ok := a.relays["machsdir-pico"]; !ok {
		t.Fatal("Weiterleitung nicht vermerkt")
	}
	// ohne Schlüssel nichts senden
	a.cfg.Key = ""
	if code := a.report(); code != -1 || len(got) != 2 {
		t.Fatal(code)
	}
}

func TestWebAPI(t *testing.T) {
	f := newFake()
	a := newTestApp(t, f)
	h := a.handler()
	req := func(method, path, ctype, body string, pw ...string) *httptest.ResponseRecorder {
		r := httptest.NewRequest(method, path, strings.NewReader(body))
		if ctype != "" {
			r.Header.Set("Content-Type", ctype)
		}
		if len(pw) > 0 {
			r.SetBasicAuth("admin", pw[0])
		}
		w := httptest.NewRecorder()
		h.ServeHTTP(w, r)
		return w
	}
	if w := req("GET", "/", "", ""); w.Code != 200 || !strings.Contains(w.Body.String(), "machsdir.io Sensor") {
		t.Fatal("Startseite", w.Code)
	}
	w := req("GET", "/api/state", "", "")
	var st map[string]any
	json.Unmarshal(w.Body.Bytes(), &st)
	if st["no_wifi"] != true || st["pins"] == nil || st["cfg"].(map[string]any)["key_set"] != false {
		t.Fatal(w.Body.String())
	}
	// Schreiben nur als JSON
	if w := req("POST", "/api/config", "text/plain", `{"name":"x"}`); w.Code != 400 {
		t.Fatal("ohne JSON-Typ angenommen", w.Code)
	}
	if w := req("POST", "/api/config", "application/json", `{"key":"falsch"}`); !strings.Contains(w.Body.String(), `"ok":false`) {
		t.Fatal(w.Body.String())
	}
	w = req("POST", "/api/config", "application/json", `{"name":"Gewächshaus Süd mit sehr langem Namen","interval":5,"key":"`+testKey+`","uipass":"pw1","mods":{"ds18b20":true,"pir_pin":22,"sda":9}}`)
	if !strings.Contains(w.Body.String(), `"ok":true`) {
		t.Fatal(w.Body.String())
	}
	b, _ := os.ReadFile(a.path)
	var saved sensorCfg
	json.Unmarshal(b, &saved)
	if saved.Key != testKey || saved.Interval != 30 || !saved.Mods.DS || saved.Mods.PIRPin != 22 || saved.Mods.SDA != 2 || len([]rune(saved.Name)) != 24 || saved.Mods.Trig != 23 {
		t.Fatalf("%+v", saved)
	}
	info, _ := os.Stat(a.path)
	if info.Mode().Perm() != 0o600 {
		t.Fatal("Rechte", info.Mode())
	}
	// jetzt mit Passwort
	if w := req("GET", "/api/state", "", ""); w.Code != 401 {
		t.Fatal("ohne Passwort", w.Code)
	}
	if w := req("GET", "/api/state", "", "", "pw1"); w.Code != 200 || strings.Contains(w.Body.String(), testKey) || strings.Contains(w.Body.String(), "pw1") {
		t.Fatal("Geheimnisse in der Antwort oder kein Zugriff", w.Code)
	}
	// WLAN macht das Betriebssystem
	if w := req("POST", "/api/wifi", "application/json", `{"ssid":"x"}`, "pw1"); w.Code != 400 {
		t.Fatal(w.Code)
	}
	// Neustart erst einmal nicht testen (beendet den Prozess); Werkseinstellungen
	if w := req("POST", "/api/reset", "application/json", `{}`, "pw1"); w.Code != 200 || a.cfg.Key != "" {
		t.Fatal(w.Code)
	}
}

func TestKeyRe(t *testing.T) {
	if !keyRe.MatchString(testKey) || keyRe.MatchString(testKey+"!") || keyRe.MatchString("mdk_abc_def") {
		t.Fatal("Schlüsselprüfung")
	}
}

func TestSensirionCRCAndParsers(t *testing.T) {
	if crc8([]byte{0xBE, 0xEF}) != 0x92 { // Beispiel aus dem Sensirion-Datenblatt
		t.Fatal("CRC")
	}
	if _, err := sensirionWords([]byte{0xBE, 0xEF, 0x00}, 1); err == nil {
		t.Fatal("falsche CRC nicht erkannt")
	}
	// AHT20: 50 % rF, 25 °C → je die Hälfte bzw. 3/8 des 20-Bit-Bereichs
	tt, h, err := ahtParse([]byte{0x1C, 0x80, 0x00, 0x06, 0x00, 0x00})
	if err != nil || math.Abs(h-50) > 0.01 || math.Abs(tt-25) > 0.01 {
		t.Fatalf("AHT20: %v %v %v", tt, h, err)
	}
	if lx := tslLux(1000, 0, 25); math.Abs(lx-163.2) > 0.1 {
		t.Fatalf("TSL2591: %v", lx)
	}
}

// Fernparametrierung, Puffern und Nachsenden, Einstellungen an das Board an USB (4.39)
func TestRemoteCfgBufferRelay(t *testing.T) {
	var got []map[string]any
	reply := `{"ok":true}`
	down := false
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if down {
			w.WriteHeader(503)
			w.Write([]byte(`{"ok":false,"error":{"message":"weg"}}`))
			return
		}
		var b map[string]any
		json.NewDecoder(r.Body).Decode(&b)
		got = append(got, b)
		w.Write([]byte(reply))
	}))
	defer srv.Close()
	f := newFake()
	f.ds["28aa"] = 20
	a := newTestApp(t, f)
	a.cfg.Server = srv.URL + "/v1/in"
	a.cfg.Key = testKey
	a.cfg.Mods.DS = true

	// Bericht meldet Einstellungen und Zähler
	reply = `{"ok":true,"cfg":{"seq":3,"set":{"interval":120,"name":"Keller","dmode":1}}}`
	if a.report() != 200 {
		t.Fatal("Bericht")
	}
	c := got[0]["cfg"].(map[string]any)
	if got[0]["cfg_seq"].(float64) != 0 || c["interval"].(float64) != 300 {
		t.Fatal(got[0])
	}
	if a.cfg.Interval != 120 || a.cfg.Name != "Keller" || a.cfg.CfgSeq != 3 || !a.lastSend.IsZero() {
		t.Fatal("Einstellungen nicht übernommen", a.cfg)
	}
	// gleicher Zähler: nichts mehr ändern
	reply = `{"ok":true,"cfg":{"seq":3,"set":{"interval":600}}}`
	a.report()
	if a.cfg.Interval != 120 || got[1]["cfg_seq"].(float64) != 3 {
		t.Fatal("alte Änderung erneut übernommen")
	}
	// ungültige Werte werden ignoriert
	reply = `{"ok":true,"cfg":{"seq":4,"set":{"interval":5}}}`
	a.report()
	if a.cfg.Interval != 120 || a.cfg.CfgSeq != 4 {
		t.Fatal("ungültiges Intervall übernommen", a.cfg)
	}

	// Server weg: puffern, danach mit Zeitstempel nachsenden
	reply = `{"ok":true}`
	down = true
	a.report()
	a.report()
	if len(a.buf) != 2 {
		t.Fatal("nicht gepuffert", len(a.buf))
	}
	down = false
	n := len(got)
	a.report()
	if len(a.buf) != 0 || len(got) != n+3 || got[n+1]["ts"] == nil || got[n+2]["ts"] == nil || got[n]["ts"] != nil {
		t.Fatal("nicht nachgesendet", len(a.buf), len(got)-n)
	}
	for i := 0; i < sensorBufMax+5; i++ {
		down = true
		a.report()
	}
	if len(a.buf) != sensorBufMax {
		t.Fatal("Puffer nicht begrenzt", len(a.buf))
	}
	down = false
	a.buf = nil

	// Board an USB: offene Einstellungen als MDCFG-Zeile zurück
	var back strings.Builder
	a.relayW = &back
	reply = `{"ok":true,"cfg":{"seq":7,"set":{"interval":900,"name":"Pico","acts":"x"}}}`
	a.relayLine(`MDREP {"node":"machsdir-pico","sensors":{"pir:0":{"motion":true}},"cfg_seq":6}`)
	line := back.String()
	if !strings.HasPrefix(line, "MDCFG {") || !strings.Contains(line, `"cseq":7`) || !strings.Contains(line, `"interval":900`) || strings.Contains(line, "acts") {
		t.Fatal(line)
	}
	if st := a.state(); st["net"].(map[string]any)["buf"].(int) != 0 {
		t.Fatal(st["net"])
	}
}
