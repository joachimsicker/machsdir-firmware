// machsdir scan – Funk-Scanner: meldet LAN-Geräte, WLAN-Netze und (unter Linux) Bluetooth LE an eine machsdir.io-Schnittstelle.
package main

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"os/exec"
	"regexp"
	"runtime"
	"sort"
	"strconv"
	"strings"
	"sync"
	"time"
)

const scanHelp = `machsdir scan – Funk-Scanner für machsdir.io

Aufruf: machsdir scan --url <eingangsadresse> [optionen]

  --url URL         Eingangsadresse der Schnittstelle „Funk-Scanner“ (…/v1/in/…)
  --name NAME       Name dieses Scanners (Standard: Rechnername)
  --interval SEK    Bericht alle SEK Sekunden (Standard 30, mindestens 10)
  --secret TEXT     Geheimnis, falls in der Schnittstelle eingetragen
  --no-ble          kein Bluetooth LE      --no-wifi   keine WLAN-Netze
  --no-lan          keine LAN-Geräte        --hci N     Bluetooth-Adapter hciN (Standard 0)
  --once            einen Bericht senden und beenden
  --dry-run         Bericht nur anzeigen, nicht senden

Was gemeldet wird
  LAN    Geräte im eigenen Netz (ARP-Tabelle, vorher kurzer Weckruf an alle Adressen im /24)
  WLAN   Netze in Reichweite (Linux: nmcli, Windows: netsh)
  BLE    nur Linux, z. B. Raspberry Pi: braucht root oder
         sudo setcap cap_net_raw,cap_net_admin+eip ./machsdir
Fremde Geräte zählt machsdir.io nur – gespeichert wird, was du in machsdir.io als eigenes Gerät übernimmst.
BLE-Befehle der Gerätebrücke führt nur der ESP32-Scanner aus.

Als Dienst (systemd), z. B. /etc/systemd/system/machsdir-scan.service:

  [Unit]
  Description=machsdir Funk-Scanner
  After=network-online.target bluetooth.target
  Wants=network-online.target

  [Service]
  ExecStart=/usr/local/bin/machsdir scan --url https://api.machsdir.io/v1/in/DEIN-SCHLÜSSEL --name keller
  Restart=always
  RestartSec=10
  AmbientCapabilities=CAP_NET_RAW CAP_NET_ADMIN

  [Install]
  WantedBy=multi-user.target

  sudo systemctl enable --now machsdir-scan
`

type scanOpts struct {
	url, name, secret         string
	interval, hci             int
	ble, wifi, lan, once, dry bool
}

type bleSeen struct {
	MAC  string            `json:"mac"`
	Name string            `json:"name,omitempty"`
	RSSI int               `json:"rssi"`
	Svc  map[string]string `json:"svc,omitempty"`
	Mfr  map[string]string `json:"mfr,omitempty"`
}

type wifiSeen struct {
	BSSID string `json:"bssid"`
	SSID  string `json:"ssid,omitempty"`
	RSSI  int    `json:"rssi"`
	Ch    int    `json:"ch,omitempty"`
}

type lanSeen struct {
	MAC  string `json:"mac"`
	IP   string `json:"ip"`
	Name string `json:"name,omitempty"`
}

func scanCmd(argv []string) int {
	o := scanOpts{interval: 30, ble: true, wifi: true, lan: true}
	if h, err := os.Hostname(); err == nil {
		o.name = strings.Split(h, ".")[0]
	}
	for i := 0; i < len(argv); i++ {
		a := argv[i]
		val := func() string {
			if k := strings.IndexByte(a, '='); k > 0 {
				return a[k+1:]
			}
			if i+1 < len(argv) {
				i++
				return argv[i]
			}
			return ""
		}
		switch {
		case a == "-h" || a == "--help":
			fmt.Print(scanHelp)
			return 0
		case strings.HasPrefix(a, "--url"):
			o.url = val()
		case strings.HasPrefix(a, "--name"):
			if v := val(); v != "" {
				o.name = v // leer (z. B. aus der Dienst-Konfiguration) = Rechnername
			}
		case strings.HasPrefix(a, "--secret"):
			o.secret = val()
		case strings.HasPrefix(a, "--interval"):
			o.interval, _ = strconv.Atoi(val())
		case strings.HasPrefix(a, "--hci"):
			o.hci, _ = strconv.Atoi(val())
		case a == "--no-ble":
			o.ble = false
		case a == "--no-wifi":
			o.wifi = false
		case a == "--no-lan":
			o.lan = false
		case a == "--once":
			o.once = true
		case a == "--dry-run":
			o.dry = true
		default:
			fmt.Fprintln(os.Stderr, "Unbekannte Option:", a)
			fmt.Fprint(os.Stderr, scanHelp)
			return 2
		}
	}
	if o.url == "" && !o.dry {
		fmt.Fprint(os.Stderr, scanHelp)
		return 2
	}
	if o.interval < 10 {
		o.interval = 10
	}
	if o.name == "" {
		o.name = "scanner"
	}

	var ble *bleScanner
	if o.ble {
		b, err := startBLE(o.hci)
		if err != nil {
			fmt.Fprintln(os.Stderr, "Bluetooth LE aus:", err)
		} else {
			ble = b
			defer ble.Close()
		}
	}
	fmt.Printf("machsdir scan %s – Scanner „%s“, Bericht alle %d s (BLE %s, WLAN %s, LAN %s)\n", version, o.name, o.interval,
		onOff(ble != nil), onOff(o.wifi), onOff(o.lan))

	hc := &http.Client{Timeout: 20 * time.Second}
	names := newNameCache()
	fails := 0
	if ble != nil {
		time.Sleep(8 * time.Second) // erste Werbepakete sammeln; danach sammelt BLE im Hintergrund über das ganze Intervall
	}
	for {
		start := time.Now()
		rep := map[string]any{"scanner": o.name, "fw": "machsdir-cli/" + version + " (" + runtime.GOOS + "/" + runtime.GOARCH + ")"}
		if ble != nil {
			rep["ble"] = ble.Snapshot()
		}
		if o.wifi {
			if w, err := scanWifi(); err == nil {
				rep["wifi"] = w
			} else if fails == 0 {
				fmt.Fprintln(os.Stderr, "WLAN:", err)
			}
		}
		if o.lan {
			rep["lan"] = scanLAN(names)
		}
		body, _ := json.Marshal(rep)
		if o.dry {
			var pb bytes.Buffer
			_ = json.Indent(&pb, body, "", "  ")
			fmt.Println(pb.String())
		} else {
			msg, err := postReport(hc, o, body)
			if err != nil {
				fails++
				fmt.Fprintf(os.Stderr, "%s ✗ %v\n", time.Now().Format("15:04:05"), err)
			} else {
				fails = 0
				fmt.Printf("%s ✓ %s\n", time.Now().Format("15:04:05"), msg)
			}
		}
		if o.once {
			if fails > 0 {
				return 1
			}
			return 0
		}
		wait := time.Duration(o.interval)*time.Second - time.Since(start)
		if fails > 0 { // bei Fehlern langsamer werden (max. 5 Minuten)
			wait = time.Duration(min(300, o.interval*(1<<min(fails, 4)))) * time.Second
		}
		if wait > 0 {
			time.Sleep(wait)
		}
	}
}

func onOff(b bool) string {
	if b {
		return "an"
	}
	return "aus"
}

func postReport(hc *http.Client, o scanOpts, body []byte) (string, error) {
	req, err := http.NewRequest("POST", o.url, bytes.NewReader(body))
	if err != nil {
		return "", err
	}
	req.Header.Set("Content-Type", "application/json")
	req.Header.Set("User-Agent", "machsdir-cli/"+version)
	if o.secret != "" {
		req.Header.Set("X-Machsdir-Secret", o.secret)
	}
	res, err := hc.Do(req)
	if err != nil {
		return "", err
	}
	defer res.Body.Close()
	b, _ := io.ReadAll(io.LimitReader(res.Body, 1<<20))
	var out struct {
		OK    bool `json:"ok"`
		Error struct {
			Message string `json:"message"`
		} `json:"error"`
		Data struct {
			Sensors int            `json:"sensors"`
			Counted map[string]int `json:"counted"`
			Applied int            `json:"applied"`
			Absent  int            `json:"absent"`
			Errors  []string       `json:"errors"`
		} `json:"data"`
	}
	if json.Unmarshal(b, &out) != nil {
		return "", fmt.Errorf("HTTP %d", res.StatusCode)
	}
	if !out.OK {
		return "", fmt.Errorf("HTTP %d: %s", res.StatusCode, out.Error.Message)
	}
	d := out.Data
	msg := fmt.Sprintf("%d Sensoren · gezählt: %d BLE, %d WLAN, %d LAN · %d Werte weitergegeben", d.Sensors, d.Counted["ble"], d.Counted["wifi"], d.Counted["lan"], d.Applied)
	if d.Absent > 0 {
		msg += fmt.Sprintf(" · %d weg", d.Absent)
	}
	if len(d.Errors) > 0 {
		msg += " · Fehler: " + strings.Join(d.Errors, "; ")
	}
	return msg, nil
}

// ---------------- LAN ----------------

var (
	reIPv4 = regexp.MustCompile(`\b(\d{1,3}(?:\.\d{1,3}){3})\b`)
	reMAC  = regexp.MustCompile(`\b([0-9a-fA-F]{1,2}(?:[:-][0-9a-fA-F]{1,2}){5})\b`)
)

// normMAC: „3c-a6-2f-1-2-3“ → „3C:A6:2F:01:02:03“; leere/Broadcast-Adressen → "".
func normMAC(s string) string {
	parts := strings.FieldsFunc(s, func(r rune) bool { return r == ':' || r == '-' })
	if len(parts) != 6 {
		return ""
	}
	for i, p := range parts {
		if len(p) == 1 {
			p = "0" + p
		}
		parts[i] = strings.ToUpper(p)
	}
	m := strings.Join(parts, ":")
	if m == "00:00:00:00:00:00" || m == "FF:FF:FF:FF:FF:FF" || strings.HasPrefix(m, "01:00:5E") || strings.HasPrefix(m, "33:33") {
		return ""
	}
	return m
}

// parseARP liest /proc/net/arp (Linux) oder die Ausgabe von „arp -a“ (Windows, macOS).
func parseARP(txt string) []lanSeen {
	seen := map[string]lanSeen{}
	sc := bufio.NewScanner(strings.NewReader(txt))
	for sc.Scan() {
		line := sc.Text()
		if f := strings.Fields(line); len(f) >= 6 && f[1] == "0x1" { // /proc/net/arp: IP, HW-Typ, Flags, MAC, Maske, Gerät
			if f[2] != "0x2" && f[2] != "0x6" {
				continue // unvollständig
			}
		}
		ip := reIPv4.FindString(line)
		mm := reMAC.FindString(line)
		if ip == "" || mm == "" || strings.Contains(strings.ToLower(line), "incomplete") {
			continue
		}
		mac := normMAC(mm)
		if mac == "" || strings.HasSuffix(ip, ".255") || strings.HasPrefix(ip, "224.") || strings.HasPrefix(ip, "239.") {
			continue
		}
		seen[mac] = lanSeen{MAC: mac, IP: ip}
	}
	out := make([]lanSeen, 0, len(seen))
	for _, v := range seen {
		out = append(out, v)
	}
	sort.Slice(out, func(i, j int) bool { return out[i].IP < out[j].IP })
	return out
}

// wakeSubnets schickt je ein kleines UDP-Paket an alle Adressen der eigenen /24-Netze, damit die ARP-Tabelle aktuell ist.
func wakeSubnets() {
	ifs, _ := net.Interfaces()
	conn, err := net.ListenUDP("udp4", nil)
	if err != nil {
		return
	}
	defer conn.Close()
	for _, ifc := range ifs {
		if ifc.Flags&net.FlagUp == 0 || ifc.Flags&net.FlagLoopback != 0 {
			continue
		}
		addrs, _ := ifc.Addrs()
		for _, a := range addrs {
			ipn, ok := a.(*net.IPNet)
			if !ok || ipn.IP.To4() == nil {
				continue
			}
			ones, _ := ipn.Mask.Size()
			if ones < 22 { // höchstens ~1000 Adressen
				ones = 24
			}
			base := ipn.IP.To4().Mask(net.CIDRMask(ones, 32))
			n := 1 << (32 - ones)
			for k := 1; k < n-1; k++ {
				ip := net.IPv4(base[0], base[1], base[2]+byte(k>>8), base[3]+byte(k&0xff))
				_, _ = conn.WriteToUDP([]byte{0}, &net.UDPAddr{IP: ip, Port: 9})
			}
		}
	}
}

func scanLAN(names *nameCache) []lanSeen {
	wakeSubnets()
	time.Sleep(1500 * time.Millisecond)
	var txt string
	if runtime.GOOS == "linux" {
		b, _ := os.ReadFile("/proc/net/arp")
		txt = string(b)
	} else {
		args := []string{"-a"}
		if runtime.GOOS != "windows" {
			args = []string{"-an"}
		}
		b, _ := exec.Command("arp", args...).Output()
		txt = string(b)
	}
	out := parseARP(txt)
	for i := range out {
		out[i].Name = names.get(out[i].IP)
	}
	return out
}

type nameCache struct {
	mu sync.Mutex
	m  map[string]string
}

func newNameCache() *nameCache { return &nameCache{m: map[string]string{}} }

func (c *nameCache) get(ip string) string {
	c.mu.Lock()
	if v, ok := c.m[ip]; ok {
		c.mu.Unlock()
		return v
	}
	c.mu.Unlock()
	ctx, cancel := context.WithTimeout(context.Background(), 400*time.Millisecond)
	defer cancel()
	n := ""
	if r, err := net.DefaultResolver.LookupAddr(ctx, ip); err == nil && len(r) > 0 {
		n = strings.TrimSuffix(strings.Split(r[0], ".")[0], ".")
	}
	c.mu.Lock()
	c.m[ip] = n
	c.mu.Unlock()
	return n
}

// ---------------- WLAN ----------------

func scanWifi() ([]wifiSeen, error) {
	switch runtime.GOOS {
	case "linux":
		b, err := exec.Command("nmcli", "-t", "-f", "BSSID,SSID,CHAN,SIGNAL", "dev", "wifi", "list", "--rescan", "auto").Output()
		if err != nil {
			return nil, fmt.Errorf("nmcli nicht verfügbar (NetworkManager)")
		}
		return parseNmcli(string(b)), nil
	case "windows":
		b, err := exec.Command("netsh", "wlan", "show", "networks", "mode=bssid").Output()
		if err != nil {
			return nil, fmt.Errorf("netsh: %v", err)
		}
		return parseNetsh(string(b)), nil
	}
	return nil, fmt.Errorf("WLAN-Suche auf %s nicht verfügbar", runtime.GOOS)
}

// nmcli -t: Doppelpunkte im Wert sind mit „\:“ maskiert.
func parseNmcli(txt string) []wifiSeen {
	var out []wifiSeen
	for _, line := range strings.Split(txt, "\n") {
		line = strings.TrimSpace(line)
		if line == "" {
			continue
		}
		var f []string
		var cur strings.Builder
		for i := 0; i < len(line); i++ {
			if line[i] == '\\' && i+1 < len(line) {
				cur.WriteByte(line[i+1])
				i++
			} else if line[i] == ':' {
				f = append(f, cur.String())
				cur.Reset()
			} else {
				cur.WriteByte(line[i])
			}
		}
		f = append(f, cur.String())
		if len(f) < 4 {
			continue
		}
		mac := normMAC(f[0])
		if mac == "" {
			continue
		}
		ch, _ := strconv.Atoi(f[2])
		sig, _ := strconv.Atoi(f[3])
		out = append(out, wifiSeen{BSSID: mac, SSID: f[1], Ch: ch, RSSI: sig/2 - 100})
	}
	return out
}

// netsh wlan show networks mode=bssid (deutsch oder englisch).
func parseNetsh(txt string) []wifiSeen {
	var out []wifiSeen
	ssid := ""
	var cur *wifiSeen
	flush := func() {
		if cur != nil {
			out = append(out, *cur)
			cur = nil
		}
	}
	for _, raw := range strings.Split(txt, "\n") {
		line := strings.TrimSpace(raw)
		k, v, ok := strings.Cut(line, ":")
		if !ok {
			continue
		}
		k = strings.ToLower(strings.TrimSpace(k))
		v = strings.TrimSpace(v)
		switch {
		case strings.HasPrefix(k, "ssid"):
			flush()
			ssid = v
		case strings.HasPrefix(k, "bssid"):
			flush()
			if m := normMAC(strings.TrimSpace(line[strings.Index(line, ":")+1:])); m != "" {
				cur = &wifiSeen{BSSID: m, SSID: ssid, RSSI: -100}
			}
		case cur != nil && strings.HasPrefix(k, "sign"):
			p, _ := strconv.Atoi(strings.TrimSuffix(strings.TrimSpace(v), "%"))
			cur.RSSI = p/2 - 100
		case cur != nil && (strings.HasPrefix(k, "channel") || strings.HasPrefix(k, "kanal")):
			cur.Ch, _ = strconv.Atoi(strings.Fields(v + " 0")[0])
		}
	}
	flush()
	return out
}

// ---------------- Bluetooth LE: Auswertung (alle Systeme) ----------------

type bleScanner struct {
	mu   sync.Mutex
	seen map[string]*bleSeen
	stop func()
}

func (b *bleScanner) add(mac string, rssi int, ad []byte) {
	b.mu.Lock()
	defer b.mu.Unlock()
	s := b.seen[mac]
	if s == nil {
		if len(b.seen) >= 300 {
			return
		}
		s = &bleSeen{MAC: mac, RSSI: rssi}
		b.seen[mac] = s
	} else if rssi > s.RSSI {
		s.RSSI = rssi
	}
	name, svc, mfr := parseAD(ad)
	if name != "" {
		s.Name = name
	}
	for k, v := range svc {
		if s.Svc == nil {
			s.Svc = map[string]string{}
		}
		s.Svc[k] = v
	}
	for k, v := range mfr {
		if s.Mfr == nil {
			s.Mfr = map[string]string{}
		}
		s.Mfr[k] = v
	}
}

// Snapshot gibt alles seit dem letzten Aufruf Gesehene zurück und leert die Liste.
func (b *bleScanner) Snapshot() []bleSeen {
	b.mu.Lock()
	defer b.mu.Unlock()
	out := make([]bleSeen, 0, len(b.seen))
	for _, s := range b.seen {
		out = append(out, *s)
	}
	b.seen = map[string]*bleSeen{}
	sort.Slice(out, func(i, j int) bool { return out[i].RSSI > out[j].RSSI })
	return out
}

func (b *bleScanner) Close() {
	if b.stop != nil {
		b.stop()
	}
}

// parseAD zerlegt Werbedaten: Name (0x08/0x09), Dienstdaten 16 Bit (0x16), Herstellerdaten (0xFF).
func parseAD(ad []byte) (name string, svc, mfr map[string]string) {
	for i := 0; i < len(ad); {
		l := int(ad[i])
		if l == 0 || i+1+l > len(ad) {
			break
		}
		typ, data := ad[i+1], ad[i+2:i+1+l]
		switch typ {
		case 0x08, 0x09:
			name = strings.ToValidUTF8(string(data), "")
		case 0x16:
			if len(data) >= 2 {
				if svc == nil {
					svc = map[string]string{}
				}
				svc[fmt.Sprintf("%02x%02x", data[1], data[0])] = fmt.Sprintf("%x", data[2:])
			}
		case 0xFF:
			if len(data) >= 2 {
				if mfr == nil {
					mfr = map[string]string{}
				}
				mfr[fmt.Sprintf("%02x%02x", data[1], data[0])] = fmt.Sprintf("%x", data[2:])
			}
		}
		i += 1 + l
	}
	return
}

// parseLEReport liest ein HCI-Ereignis „LE Advertising Report“ (04 3E len 02 n …) – wie BlueZ, Berichte hintereinander.
func parseLEReport(pkt []byte, fn func(mac string, rssi int, ad []byte)) {
	if len(pkt) < 5 || pkt[0] != 0x04 || pkt[1] != 0x3E || pkt[3] != 0x02 {
		return
	}
	n := int(pkt[4])
	p := pkt[5:]
	for r := 0; r < n; r++ {
		if len(p) < 9 {
			return
		}
		addr := p[2:8]
		dl := int(p[8])
		if len(p) < 9+dl+1 {
			return
		}
		ad := p[9 : 9+dl]
		rssi := int(int8(p[9+dl]))
		mac := fmt.Sprintf("%02X:%02X:%02X:%02X:%02X:%02X", addr[5], addr[4], addr[3], addr[2], addr[1], addr[0])
		fn(mac, rssi, ad)
		p = p[9+dl+1:]
	}
}
