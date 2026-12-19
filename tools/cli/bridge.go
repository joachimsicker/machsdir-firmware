// machsdir bridge – Gerätebrücke ohne Browser: holt Befehle über die API ab und führt sie aus
// (HTTP im lokalen Netz auf allen Systemen; seriell und Modbus RTU unter Linux).
package main

import (
	"bytes"
	"context"
	"crypto/rand"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"math"
	"net/http"
	"os"
	"os/user"
	"path/filepath"
	"regexp"
	"runtime"
	"sort"
	"strconv"
	"strings"
	"time"
)

const bridgeHelp = `machsdir bridge – Gerätebrücke ohne Browser

Aufruf: machsdir bridge [optionen]

Holt Befehle deiner Geräte über die API ab, führt sie aus und meldet das Ergebnis zurück –
genau wie die Gerätebrücke im Browser, aber als Dienst (z. B. auf einem Raspberry Pi).
Braucht einen API-Schlüssel mit Schreibrecht auf alle Bausteine (machsdir login …).

  --name NAME          Name dieser Gerätebrücke (Standard: Rechnername)
  --port ID=GERÄT      serielles Gerät für Gerät ID, z. B. --port 3=/dev/ttyUSB0 (mehrfach möglich)
                       ohne Angabe: Zuordnung über USB-Hersteller/-Produkt aus den Geräte-Einstellungen
  --only 3,5           nur diese Geräte bedienen
  --no-http            keine HTTP-Geräte bedienen
  --interval SEK       Abfrage alle SEK Sekunden, wenn nichts zu tun ist (Standard 3)
  --once               einmal abfragen und beenden

Unterstützt: HTTP (alle Systeme), seriell und Modbus RTU (Linux). Bluetooth LE führt der ESP32-Scanner aus.

Als Dienst (Paket „machsdir“): sudo machsdir login --system jsk_…
                               sudo systemctl enable --now machsdir-bridge
`

type bridgeDev struct {
	ID     int            `json:"id"`
	Name   string         `json:"name"`
	Kind   string         `json:"kind"`
	Config map[string]any `json:"config"`
}

type bridgeJob struct {
	ID      int            `json:"id"`
	Device  bridgeDev      `json:"device"`
	Command string         `json:"command"`
	Exec    map[string]any `json:"exec"`
}

type bridgeOpts struct {
	name     string
	ports    map[int]string
	only     map[int]bool
	http     bool
	interval int
	once     bool
}

func bridgeCmd(c *client, argv []string) int {
	o := bridgeOpts{ports: map[int]string{}, http: true, interval: 3}
	if h, err := os.Hostname(); err == nil {
		o.name = strings.Split(h, ".")[0]
	}
	for i := 0; i < len(argv); i++ {
		a := argv[i]
		val := func() string {
			if k := strings.IndexByte(a, '='); k > 0 && strings.HasPrefix(a, "--") && !strings.HasPrefix(a, "--port") {
				return a[k+1:]
			}
			if strings.HasPrefix(a, "--port=") {
				return a[7:]
			}
			if i+1 < len(argv) {
				i++
				return argv[i]
			}
			return ""
		}
		switch {
		case a == "-h" || a == "--help":
			fmt.Print(bridgeHelp)
			return 0
		case strings.HasPrefix(a, "--name"):
			if v := val(); v != "" {
				o.name = v
			}
		case strings.HasPrefix(a, "--port"):
			v := val()
			id, dev, ok := strings.Cut(v, "=")
			n, err := strconv.Atoi(strings.TrimSpace(id))
			if !ok || err != nil || dev == "" {
				fmt.Fprintln(os.Stderr, "--port erwartet ID=/dev/…, z. B. --port 3=/dev/ttyUSB0")
				return 2
			}
			o.ports[n] = strings.TrimSpace(dev)
		case strings.HasPrefix(a, "--only"):
			o.only = map[int]bool{}
			for _, p := range strings.Split(val(), ",") {
				if n, err := strconv.Atoi(strings.TrimSpace(p)); err == nil {
					o.only[n] = true
				}
			}
		case a == "--no-http":
			o.http = false
		case strings.HasPrefix(a, "--interval"):
			o.interval, _ = strconv.Atoi(val())
		case a == "--once":
			o.once = true
		default:
			fmt.Fprintln(os.Stderr, "Unbekannte Option:", a)
			fmt.Fprint(os.Stderr, bridgeHelp)
			return 2
		}
	}
	if c.cfg.Token == "" {
		fmt.Fprintln(os.Stderr, "Kein API-Schlüssel. Führe „machsdir login <token>“ (bzw. für den Dienst „sudo machsdir login --system <token>“) aus.")
		return 2
	}
	if o.interval < 1 {
		o.interval = 1
	}
	if o.name == "" {
		o.name = "machsdir-bridge"
	}
	station := stationToken()
	fmt.Printf("machsdir bridge %s – „%s“ (%s/%s), Abfrage alle %d s\n", version, o.name, runtime.GOOS, runtime.GOARCH, o.interval)

	serials := newSerialPool()
	defer serials.closeAll()
	var serving []int
	var known string
	fails := 0
	for {
		res, err := c.do("POST", "/bridge/poll", nil, map[string]any{"station": station, "name": o.name, "serving": serving, "max": 5})
		if err != nil {
			fails++
			fmt.Fprintf(os.Stderr, "%s ✗ %v\n", time.Now().Format("15:04:05"), err)
			var ae *apiErr
			if errors.As(err, &ae) && (ae.Status == 401 || ae.Status == 403) {
				fmt.Fprintln(os.Stderr, "  → Der API-Schlüssel braucht Schreibrecht auf alle Bausteine.")
			}
			if o.once {
				return 1
			}
			time.Sleep(time.Duration(min(300, o.interval*(1<<min(fails, 6)))) * time.Second)
			continue
		}
		fails = 0
		var data struct {
			Station int         `json:"station"`
			Booked  bool        `json:"booked"`
			Devices []bridgeDev `json:"devices"`
			Jobs    []bridgeJob `json:"jobs"`
		}
		b, _ := json.Marshal(res["data"])
		_ = json.Unmarshal(b, &data)

		// Welche Geräte kann diese Brücke bedienen?
		var next []int
		var lines []string
		for _, d := range data.Devices {
			if o.only != nil && !o.only[d.ID] {
				continue
			}
			switch d.Kind {
			case "http":
				if o.http {
					next = append(next, d.ID)
					lines = append(lines, fmt.Sprintf("#%d %s (HTTP)", d.ID, d.Name))
				}
			case "serial", "modbus":
				if p := portFor(d, o.ports); p != "" {
					next = append(next, d.ID)
					lines = append(lines, fmt.Sprintf("#%d %s (%s %s)", d.ID, d.Name, d.Kind, p))
				}
			}
		}
		sort.Ints(next)
		if s := strings.Join(lines, ", "); s != known {
			known = s
			if s == "" {
				fmt.Println("Bedient: keine Geräte (HTTP-Geräte anlegen oder --port für serielle Geräte angeben)")
			} else {
				fmt.Println("Bedient:", s)
			}
			if !data.Booked {
				fmt.Println("Hinweis: Die Erweiterung „Geräte“ ist nicht gebucht – es werden keine Befehle ausgeführt.")
			}
		}
		changed := fmt.Sprint(next) != fmt.Sprint(serving)
		serving = next

		for _, j := range data.Jobs {
			start := time.Now()
			raw, err := runJob(j, o.ports, serials)
			body := map[string]any{"station": data.Station, "job": j.ID, "ok": err == nil, "raw": raw}
			if err != nil {
				body["error"] = err.Error()
			}
			_, perr := c.do("POST", "/bridge/result", nil, body)
			status := "✓"
			if err != nil {
				status = "✗ " + err.Error()
			}
			fmt.Printf("%s %s #%d %s → %s (%d ms)%s\n", time.Now().Format("15:04:05"), j.Device.Name, j.ID, j.Command, short(raw, 60), time.Since(start).Milliseconds(),
				map[bool]string{true: "", false: " " + status}[err == nil])
			if perr != nil {
				fmt.Fprintln(os.Stderr, "  Ergebnis nicht zugestellt:", perr)
			}
		}
		if o.once && !changed {
			return 0
		}
		if len(data.Jobs) == 0 && !changed {
			time.Sleep(time.Duration(o.interval) * time.Second)
		}
	}
}

func short(s string, n int) string {
	s = strings.ReplaceAll(strings.TrimSpace(s), "\n", " ")
	if len([]rune(s)) > n {
		return string([]rune(s)[:n]) + "…"
	}
	if s == "" {
		return "(leer)"
	}
	return s
}

// stationToken bleibt je Rechner gleich, damit machsdir.io die Brücke wiedererkennt.
func stationToken() string {
	dir := os.Getenv("MACHSDIR_STATE_DIR") // Dienst: /var/lib/machsdir
	if dir == "" {
		dir = filepath.Dir(cfgPath())
	}
	p := filepath.Join(dir, "bridge-station")
	if b, err := os.ReadFile(p); err == nil {
		if t := strings.TrimSpace(string(b)); len(t) >= 16 {
			return t
		}
	}
	buf := make([]byte, 16)
	_, _ = rand.Read(buf)
	t := hex.EncodeToString(buf)
	_ = os.MkdirAll(dir, 0o750)
	_ = os.WriteFile(p, []byte(t+"\n"), 0o640)
	return t
}

// shareWithServiceGroup: systemweite Konfiguration für den Dienst-Benutzer „machsdir“ lesbar machen.
func shareWithServiceGroup(p string) {
	if g, err := user.LookupGroup("machsdir"); err == nil {
		if gid, err := strconv.Atoi(g.Gid); err == nil {
			_ = os.Chown(p, 0, gid)
			_ = os.Chown(filepath.Dir(p), 0, gid)
		}
	}
}

// ---------------- Ausführen ----------------

func str2(m map[string]any, k string) string {
	switch v := m[k].(type) {
	case string:
		return v
	case float64:
		return strconv.FormatFloat(v, 'f', -1, 64)
	case nil:
		return ""
	default:
		return fmt.Sprint(v)
	}
}

func num2(m map[string]any, k string, def float64) float64 {
	switch v := m[k].(type) {
	case float64:
		return v
	case string:
		if f, err := strconv.ParseFloat(strings.Replace(v, ",", ".", 1), 64); err == nil {
			return f
		}
	}
	return def
}

func runJob(j bridgeJob, ports map[int]string, pool *serialPool) (string, error) {
	switch j.Device.Kind {
	case "http":
		return runHTTP(j.Device, j.Exec)
	case "serial":
		p := portFor(j.Device, ports)
		if p == "" {
			return "", errors.New("kein serieller Anschluss zugeordnet (--port)")
		}
		return runSerial(j.Device, j.Exec, p, pool)
	case "modbus":
		p := portFor(j.Device, ports)
		if p == "" {
			return "", errors.New("kein serieller Anschluss zugeordnet (--port)")
		}
		return runModbus(j.Device, j.Exec, p, pool)
	}
	return "", fmt.Errorf("Geräteart „%s“ wird hier nicht unterstützt", j.Device.Kind)
}

var reUnescape = regexp.MustCompile(`\\(r|n|t|\\|x([0-9a-fA-F]{2}))`)

// unescapeText wie in der Browser-Gerätebrücke: \r \n \t \\ \xHH
func unescapeText(s string) string {
	return reUnescape.ReplaceAllStringFunc(s, func(m string) string {
		switch m[1] {
		case 'r':
			return "\r"
		case 'n':
			return "\n"
		case 't':
			return "\t"
		case '\\':
			return "\\"
		case 'x':
			b, _ := hex.DecodeString(m[2:])
			return string(b)
		}
		return m
	})
}

func runHTTP(d bridgeDev, x map[string]any) (string, error) {
	path := str2(x, "path")
	url := path
	if !regexp.MustCompile(`(?i)^https?://`).MatchString(path) {
		url = str2(d.Config, "base_url")
		if path != "" && !strings.HasPrefix(path, "/") {
			url += "/"
		}
		url += path
	}
	method := strings.ToUpper(str2(x, "method"))
	if method == "" {
		method = "GET"
	}
	timeout := time.Duration(num2(d.Config, "timeout_ms", 8000)) * time.Millisecond
	ctx, cancel := context.WithTimeout(context.Background(), timeout)
	defer cancel()
	var body io.Reader
	hasBody := str2(x, "body") != "" && method != "GET" && method != "DELETE"
	if hasBody {
		body = strings.NewReader(str2(x, "body"))
	}
	req, err := http.NewRequestWithContext(ctx, method, url, body)
	if err != nil {
		return "", err
	}
	ct := false
	if h, ok := d.Config["headers"].(map[string]any); ok {
		for k, v := range h {
			req.Header.Set(k, fmt.Sprint(v))
			if strings.EqualFold(k, "content-type") {
				ct = true
			}
		}
	}
	if hasBody && !ct {
		t := str2(x, "content_type")
		if t == "" {
			t = "application/json"
		}
		req.Header.Set("Content-Type", t)
	}
	req.Header.Set("User-Agent", "machsdir-bridge/"+version)
	res, err := http.DefaultClient.Do(req)
	if err != nil {
		if ctx.Err() != nil {
			return "", errors.New("Zeitüberschreitung")
		}
		return "", fmt.Errorf("Gerät nicht erreichbar: %v", err)
	}
	defer res.Body.Close()
	b, _ := io.ReadAll(io.LimitReader(res.Body, 1<<20))
	if res.StatusCode >= 300 {
		return "", fmt.Errorf("HTTP %d: %s", res.StatusCode, short(string(b), 200))
	}
	return string(b), nil
}

// ---------------- Seriell ----------------

type serialConn interface {
	io.ReadWriteCloser
	flush()
}

type serialPool struct{ open map[string]serialConn }

func newSerialPool() *serialPool { return &serialPool{open: map[string]serialConn{}} }

func (p *serialPool) get(path string, cfg map[string]any) (serialConn, error) {
	if c, ok := p.open[path]; ok {
		return c, nil
	}
	c, err := openSerial(path, int(num2(cfg, "baud", 9600)), int(num2(cfg, "data_bits", 8)), int(num2(cfg, "stop_bits", 1)), str2(cfg, "parity"))
	if err != nil {
		return nil, err
	}
	p.open[path] = c
	return c, nil
}

func (p *serialPool) drop(path string) {
	if c, ok := p.open[path]; ok {
		_ = c.Close()
		delete(p.open, path)
	}
}

func (p *serialPool) closeAll() {
	for k := range p.open {
		p.drop(k)
	}
}

// portFor: Anschluss aus --port oder über USB-Hersteller/-Produkt (Linux, /sys/class/tty).
func portFor(d bridgeDev, ports map[int]string) string {
	if p, ok := ports[d.ID]; ok {
		return p
	}
	v, pr := strings.ToLower(str2(d.Config, "usb_vendor")), strings.ToLower(str2(d.Config, "usb_product"))
	if v == "" {
		return ""
	}
	return findUSBSerial(v, pr)
}

func findUSBSerial(vendor, product string) string {
	matches, _ := filepath.Glob("/sys/class/tty/tty*")
	sort.Strings(matches)
	for _, m := range matches {
		dev, err := filepath.EvalSymlinks(filepath.Join(m, "device"))
		if err != nil {
			continue
		}
		for i, p := 0, dev; i < 5; i, p = i+1, filepath.Dir(p) {
			vb, err := os.ReadFile(filepath.Join(p, "idVendor"))
			if err != nil {
				continue
			}
			pb, _ := os.ReadFile(filepath.Join(p, "idProduct"))
			if strings.TrimLeft(strings.TrimSpace(string(vb)), "0") == strings.TrimLeft(vendor, "0") &&
				(product == "" || strings.TrimLeft(strings.TrimSpace(string(pb)), "0") == strings.TrimLeft(product, "0")) {
				return "/dev/" + filepath.Base(m)
			}
			break
		}
	}
	return ""
}

// readUntil liest bis zum Ende-Text, bis zur Zeitgrenze oder (need > 0) bis need Bytes da sind.
func readUntil(c serialConn, until []byte, wait time.Duration, need func([]byte) int) []byte {
	end := time.Now().Add(wait)
	var buf []byte
	tmp := make([]byte, 256)
	for time.Now().Before(end) {
		n, err := c.Read(tmp) // kehrt nach spätestens 0,1 s zurück
		if n > 0 {
			buf = append(buf, tmp[:n]...)
			if len(until) > 0 && bytes.Contains(buf, until) {
				break
			}
			if need != nil {
				if k := need(buf); k > 0 && len(buf) >= k {
					break
				}
			}
		}
		if err != nil && !errors.Is(err, io.EOF) && n == 0 {
			time.Sleep(20 * time.Millisecond)
		}
	}
	return buf
}

func runSerial(d bridgeDev, x map[string]any, path string, pool *serialPool) (string, error) {
	c, err := pool.get(path, d.Config)
	if err != nil {
		return "", err
	}
	le := map[string]string{"crlf": "\r\n", "lf": "\n", "cr": "\r", "none": ""}[str2(d.Config, "line_end")]
	if str2(d.Config, "line_end") == "" {
		le = "\r\n"
	}
	c.flush()
	if send := unescapeText(str2(x, "send")); send != "" {
		if _, err := c.Write([]byte(send + le)); err != nil {
			pool.drop(path)
			return "", fmt.Errorf("Senden fehlgeschlagen: %v", err)
		}
	}
	read := str2(x, "read")
	if read == "none" {
		return "", nil
	}
	var until []byte
	if read == "line" || read == "" {
		until = []byte("\n")
	} else if read == "until" {
		until = []byte(unescapeText(str2(x, "until")))
	}
	wait := num2(x, "wait_ms", 0)
	if wait <= 0 {
		wait = num2(d.Config, "timeout_ms", 1500)
	}
	raw := readUntil(c, until, time.Duration(wait)*time.Millisecond, nil)
	if len(until) > 0 {
		if k := bytes.Index(raw, until); k >= 0 {
			raw = raw[:k+len(until)] // was danach kommt, gehört zur nächsten Antwort
		}
	}
	out := string(raw)
	if out == "" && read != "timeout" {
		return "", errors.New("keine Antwort")
	}
	return strings.TrimSuffix(strings.TrimSuffix(out, "\n"), "\r"), nil
}

// ---------------- Modbus RTU ----------------

func crc16(b []byte) []byte {
	crc := uint16(0xFFFF)
	for _, x := range b {
		crc ^= uint16(x)
		for i := 0; i < 8; i++ {
			if crc&1 != 0 {
				crc = crc>>1 ^ 0xA001
			} else {
				crc >>= 1
			}
		}
	}
	return []byte{byte(crc), byte(crc >> 8)}
}

// modbusFrame baut die Anfrage wie die Browser-Gerätebrücke.
func modbusFrame(d bridgeDev, x map[string]any) ([]byte, byte, error) {
	unit := int(num2(x, "unit", 0))
	if unit == 0 {
		unit = int(num2(d.Config, "unit", 1))
	}
	addr, err := strconv.Atoi(str2(x, "address"))
	if err != nil || addr < 0 || addr > 65535 {
		return nil, 0, errors.New("ungültige Adresse")
	}
	fn := map[string]byte{"read_holding": 3, "read_input": 4, "read_coils": 1, "read_discrete": 2, "write_register": 6, "write_coil": 5}[str2(x, "fn")]
	if fn == 0 {
		return nil, 0, errors.New("unbekannte Funktion")
	}
	typ := str2(x, "type")
	wide := typ == "uint32" || typ == "int32" || typ == "float32"
	count := int(num2(x, "count", 1))
	var pdu []byte
	switch fn {
	case 6:
		f, err := strconv.ParseFloat(strings.Replace(str2(x, "value"), ",", ".", 1), 64)
		if err != nil {
			return nil, 0, errors.New("ungültiger Wert")
		}
		scale := num2(x, "scale", 1)
		if scale == 0 {
			scale = 1
		}
		v := int(math.Round(f / scale))
		if v < 0 {
			v += 0x10000
		}
		pdu = []byte{byte(unit), 6, byte(addr >> 8), byte(addr), byte(v >> 8), byte(v)}
	case 5:
		on := map[string]bool{"1": true, "true": true, "on": true, "an": true, "ein": true}[strings.ToLower(strings.TrimSpace(str2(x, "value")))]
		val := byte(0)
		if on {
			val = 0xFF
		}
		pdu = []byte{byte(unit), 5, byte(addr >> 8), byte(addr), val, 0}
	default:
		n := count
		if (fn == 3 || fn == 4) && wide {
			n = count * 2
		}
		pdu = []byte{byte(unit), fn, byte(addr >> 8), byte(addr), byte(n >> 8), byte(n)}
	}
	return append(pdu, crc16(pdu)...), fn, nil
}

// modbusDecode wertet die Antwort aus (gleiche Ausgabe wie im Browser).
func modbusDecode(x map[string]any, fn byte, res []byte) (string, error) {
	if len(res) < 5 {
		return "", errors.New("keine Antwort")
	}
	body := res[:len(res)-2]
	if c := crc16(body); c[0] != res[len(res)-2] || c[1] != res[len(res)-1] {
		return "", errors.New("Prüfsumme falsch")
	}
	if res[1]&0x80 != 0 {
		return "", fmt.Errorf("Modbus-Ausnahme %d", res[2])
	}
	if fn >= 5 {
		return str2(x, "value"), nil
	}
	data := res[3 : 3+int(res[2])]
	count := int(num2(x, "count", 1))
	if fn <= 2 {
		bits := make([]int, 0, count)
		for i := 0; i < count && i>>3 < len(data); i++ {
			bits = append(bits, int(data[i>>3]>>(i&7))&1)
		}
		if len(bits) == 1 {
			return strconv.Itoa(bits[0]), nil
		}
		b, _ := json.Marshal(bits)
		return string(b), nil
	}
	typ := str2(x, "type")
	scale := num2(x, "scale", 1)
	if scale == 0 {
		scale = 1
	}
	var vals []float64
	for i := 0; i < count; i++ {
		var v float64
		switch typ {
		case "uint32", "int32", "float32":
			o := i * 4
			if o+4 > len(data) {
				return "", errors.New("Antwort zu kurz")
			}
			bs := []byte{data[o], data[o+1], data[o+2], data[o+3]}
			if str2(x, "word_order") == "le" {
				bs = []byte{data[o+2], data[o+3], data[o], data[o+1]}
			}
			u := binary.BigEndian.Uint32(bs)
			switch typ {
			case "float32":
				v = float64(math.Float32frombits(u))
			case "int32":
				v = float64(int32(u))
			default:
				v = float64(u)
			}
		default:
			o := i * 2
			if o+2 > len(data) {
				return "", errors.New("Antwort zu kurz")
			}
			u := binary.BigEndian.Uint16(data[o:])
			switch typ {
			case "bool":
				v = map[bool]float64{true: 1, false: 0}[u != 0]
			case "int16":
				v = float64(int16(u))
			default:
				v = float64(u)
			}
		}
		vals = append(vals, math.Round(v*scale*1e6)/1e6)
	}
	f := func(v float64) string { return strconv.FormatFloat(v, 'f', -1, 64) }
	if len(vals) == 1 {
		return f(vals[0]), nil
	}
	parts := make([]string, len(vals))
	for i, v := range vals {
		parts[i] = f(v)
	}
	return "[" + strings.Join(parts, ",") + "]", nil
}

func runModbus(d bridgeDev, x map[string]any, path string, pool *serialPool) (string, error) {
	frame, fn, err := modbusFrame(d, x)
	if err != nil {
		return "", err
	}
	c, err := pool.get(path, d.Config)
	if err != nil {
		return "", err
	}
	c.flush()
	if _, err := c.Write(frame); err != nil {
		pool.drop(path)
		return "", fmt.Errorf("Senden fehlgeschlagen: %v", err)
	}
	wait := num2(x, "wait_ms", 0)
	if wait <= 0 {
		wait = num2(d.Config, "timeout_ms", 1000)
	}
	res := readUntil(c, nil, time.Duration(wait)*time.Millisecond, func(b []byte) int {
		if len(b) >= 2 && b[1]&0x80 != 0 {
			return 5
		}
		if fn >= 5 {
			return 8
		}
		if len(b) >= 3 {
			return 5 + int(b[2])
		}
		return 0
	})
	return modbusDecode(x, fn, res)
}
