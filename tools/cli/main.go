// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// machsdir.io – Kommandozeile für die machsdir.io-API (https://machsdir.io).
//
// Nur Go-Standardbibliothek, eine Datei, keine Abhängigkeiten.
// Bauen: go build -trimpath -ldflags "-s -w" -o machsdir.io .
package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"time"
)

var version = "4.40.0"

const defaultURL = "https://api.machsdir.io/v1"

type config struct {
	URL   string `json:"url"`
	Token string `json:"token"`
}

func usage() {
	fmt.Fprint(os.Stderr, `machsdir `+version+` – Kommandozeile für machsdir.io

Aufruf: machsdir <befehl> [argumente] [--json] [--url URL] [--token TOKEN]

Konto
  login <token> [url]                   API-Schlüssel speichern (Konfigurationsdatei)
  login --system <token> [url]          … systemweit für die Dienste (/etc/machsdir/config.json, mit sudo)
  me                                    Zeigt dein Konto und Kontingent
  instances                             Deine Bausteine

Bausteine
  get <uuid> [aktion] [k=v ...]         Lesen (GET), z. B.: get 1a2b… stats
  call <uuid> <aktion> [k=v ...]        Schreiben (POST), z. B.: call 1a2b… add value=21.5
  push <uuid> <wert>                    Kurz für: call <uuid> add value=<wert>

Funk-Scanner
  scan --url <eingangsadresse>          LAN, WLAN und (Linux) Bluetooth LE melden – Details: machsdir scan --help

Selbstbau-Sensor (Raspberry Pi)
  sensor                                DS18B20, BH1750, BME280, PIR, Reed, HC-SR04 (+ ADS1115) melden, Weboberfläche Port 8780
  sensor --serial /dev/ttyACM0          Berichte eines Picos/STM32 über USB weiterleiten – Details: machsdir sensor --help

Gerätebrücke ohne Browser
  bridge [--name N] [--port ID=/dev/ttyUSB0] [--only 3,5]   Befehle ausführen (HTTP im LAN; seriell/Modbus unter Linux)
                                        Details: machsdir bridge --help

Geräte (Gerätebrücke im Browser)
  devices                               Geräte und Befehle
  run <geräte-id> <befehl> [k=v ...]    Befehl auslösen, z. B.: run 3 relais-schalten kanal=1 an=1
        --wait [sekunden]               auf das Ergebnis warten (Standard 30 s)
  job <auftrags-id>                     Status eines Auftrags

Sonstiges
  version                               Version anzeigen
  license                               Lizenz (MIT) und Hinweise zu verwendeter Software

Werte: k=v (Text/Zahl/true/false automatisch), k:='{"json":1}' für JSON, @datei für Inhalt aus Datei, - für stdin.
Umgebung: MACHSDIR_TOKEN, MACHSDIR_URL. Rückgabewert 0 = ok, 1 = Fehler, 2 = falscher Aufruf.
`)
}

// Lizenz – wird mit „machsdir license“ ausgegeben (Pflicht bei Weitergabe der Programmdateien).
const licenseText = `machsdir – Open Source unter der MIT-Lizenz
Quellcode: https://machsdir.io/opensource
Bei Weitergabe – auch veränderter Fassungen – bitte den Hinweis auf machsdir.io erhalten
(er ist Teil des Urheberrechtsvermerks, den die MIT-Lizenz verlangt).

MIT License

Copyright (c) 2026 Joachim Sicker – machsdir.io

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

-------------------------------------------------------------------------------
Enthaltene Software: Go-Standardbibliothek und Laufzeit (BSD-3-Clause)

Copyright 2009 The Go Authors.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

   * Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.
   * Redistributions in binary form must reproduce the above
copyright notice, this list of conditions and the following disclaimer
in the documentation and/or other materials provided with the
distribution.
   * Neither the name of Google LLC nor the names of its
contributors may be used to endorse or promote products derived from
this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
`

const systemCfg = "/etc/machsdir/config.json"

func cfgPath() string {
	if p := os.Getenv("MACHSDIR_CONFIG"); p != "" {
		return p
	}
	dir, err := os.UserConfigDir()
	if err != nil {
		dir = "."
	}
	own := filepath.Join(dir, "machsdir", "config.json")
	// Paketinstallation: ohne eigene Konfiguration die systemweite nehmen (falls lesbar)
	if _, err := os.Stat(own); err != nil {
		if f, err := os.Open(systemCfg); err == nil {
			f.Close()
			return systemCfg
		}
	}
	return own
}

func loadCfg() config {
	c := config{URL: defaultURL}
	if b, err := os.ReadFile(cfgPath()); err == nil {
		_ = json.Unmarshal(b, &c)
	}
	if v := os.Getenv("MACHSDIR_URL"); v != "" {
		c.URL = v
	}
	if v := os.Getenv("MACHSDIR_TOKEN"); v != "" {
		c.Token = v
	}
	if c.URL == "" {
		c.URL = defaultURL
	}
	return c
}

type client struct {
	cfg     config
	rawJSON bool
	http    *http.Client
}

type apiErr struct {
	Status int
	Msg    string
}

func (e *apiErr) Error() string { return fmt.Sprintf("HTTP %d: %s", e.Status, e.Msg) }

func (c *client) do(method, path string, query url.Values, body map[string]any) (map[string]any, error) {
	u := strings.TrimRight(c.cfg.URL, "/") + path
	if len(query) > 0 {
		u += "?" + query.Encode()
	}
	var rd io.Reader
	if body != nil {
		b, _ := json.Marshal(body)
		rd = bytes.NewReader(b)
	}
	req, err := http.NewRequest(method, u, rd)
	if err != nil {
		return nil, err
	}
	if c.cfg.Token != "" {
		req.Header.Set("Authorization", "Bearer "+c.cfg.Token)
	}
	req.Header.Set("Accept", "application/json")
	req.Header.Set("User-Agent", "machsdir-cli/"+version+" ("+runtime.GOOS+"/"+runtime.GOARCH+")")
	if body != nil {
		req.Header.Set("Content-Type", "application/json")
	}
	resp, err := c.http.Do(req)
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()
	raw, _ := io.ReadAll(io.LimitReader(resp.Body, 16<<20))
	var out map[string]any
	if err := json.Unmarshal(raw, &out); err != nil {
		if resp.StatusCode >= 400 {
			return nil, &apiErr{resp.StatusCode, strings.TrimSpace(string(raw))}
		}
		return map[string]any{"raw": string(raw)}, nil
	}
	if resp.StatusCode >= 400 {
		msg := ""
		if e, ok := out["error"].(map[string]any); ok {
			msg, _ = e["message"].(string)
		}
		if msg == "" {
			if s, ok := out["error"].(string); ok {
				msg = s
			}
		}
		if msg == "" {
			msg = strings.TrimSpace(string(raw))
		}
		return out, &apiErr{resp.StatusCode, msg}
	}
	return out, nil
}

// parseKV: k=v, k:=json, k=@datei, k=- (stdin)
func parseKV(args []string) (map[string]any, error) {
	out := map[string]any{}
	for _, a := range args {
		if i := strings.Index(a, ":="); i > 0 {
			var v any
			if err := json.Unmarshal([]byte(a[i+2:]), &v); err != nil {
				return nil, fmt.Errorf("%s: kein gültiges JSON", a[:i])
			}
			out[a[:i]] = v
			continue
		}
		i := strings.Index(a, "=")
		if i <= 0 {
			return nil, fmt.Errorf("„%s“: erwartet name=wert", a)
		}
		k, v := a[:i], a[i+1:]
		switch {
		case v == "-":
			b, err := io.ReadAll(os.Stdin)
			if err != nil {
				return nil, err
			}
			out[k] = strings.TrimRight(string(b), "\r\n")
		case strings.HasPrefix(v, "@") && len(v) > 1:
			b, err := os.ReadFile(v[1:])
			if err != nil {
				return nil, err
			}
			out[k] = string(b)
		default:
			out[k] = guess(v)
		}
	}
	return out, nil
}

func guess(v string) any {
	switch v {
	case "true":
		return true
	case "false":
		return false
	case "null":
		return nil
	}
	// führende Nullen (PLZ, IDs) bleiben Text
	d := strings.TrimPrefix(v, "-")
	if len(d) > 1 && d[0] == '0' && d[1] != '.' {
		return v
	}
	if n, err := strconv.ParseInt(v, 10, 64); err == nil {
		return n
	}
	if f, err := strconv.ParseFloat(v, 64); err == nil && !strings.ContainsAny(v, "eEnN") {
		return f
	}
	return v
}

func toQuery(m map[string]any) url.Values {
	q := url.Values{}
	for k, v := range m {
		switch t := v.(type) {
		case string:
			q.Set(k, t)
		default:
			b, _ := json.Marshal(t)
			q.Set(k, string(b))
		}
	}
	return q
}

func pretty(v any) {
	b, _ := json.MarshalIndent(v, "", "  ")
	fmt.Println(string(b))
}

func data(m map[string]any) any {
	if d, ok := m["data"]; ok {
		return d
	}
	return m
}

func str(v any) string {
	switch t := v.(type) {
	case nil:
		return "–"
	case string:
		return t
	case float64:
		return strconv.FormatFloat(t, 'f', -1, 64)
	case bool:
		if t {
			return "ja"
		}
		return "nein"
	default:
		b, _ := json.Marshal(t)
		return string(b)
	}
}

func main() {
	os.Exit(run(os.Args[1:]))
}

func run(argv []string) int {
	if len(argv) > 0 && argv[0] == "scan" {
		return scanCmd(argv[1:])
	}
	if len(argv) > 0 && argv[0] == "sensor" {
		return sensorCmd(argv[1:])
	}
	cfg := loadCfg()
	c := &client{cfg: cfg, http: &http.Client{Timeout: 60 * time.Second}}
	wait := -1
	var args []string
	for i := 0; i < len(argv); i++ {
		a := argv[i]
		switch {
		case a == "--json":
			c.rawJSON = true
		case a == "--url" && i+1 < len(argv):
			i++
			c.cfg.URL = argv[i]
		case strings.HasPrefix(a, "--url="):
			c.cfg.URL = a[6:]
		case a == "--token" && i+1 < len(argv):
			i++
			c.cfg.Token = argv[i]
		case strings.HasPrefix(a, "--token="):
			c.cfg.Token = a[8:]
		case a == "--wait":
			wait = 30
			if i+1 < len(argv) {
				if n, err := strconv.Atoi(argv[i+1]); err == nil {
					wait = n
					i++
				}
			}
		case (a == "-h" || a == "--help") && len(args) > 0:
			args = append(args, a) // Hilfe des Unterbefehls (z. B. bridge --help)
		case a == "-h" || a == "--help" || a == "help":
			usage()
			return 0
		case a == "--version" || a == "version":
			fmt.Println("machsdir " + version)
			return 0
		case a == "--license" || a == "license":
			fmt.Print(licenseText)
			return 0
		default:
			args = append(args, a)
		}
	}
	if len(args) == 0 {
		usage()
		return 2
	}
	cmd, rest := args[0], args[1:]
	if cmd == "bridge" {
		return bridgeCmd(c, rest)
	}
	if cmd == "login" {
		system := false
		var r2 []string
		for _, a := range rest {
			if a == "--system" {
				system = true
			} else {
				r2 = append(r2, a)
			}
		}
		rest = r2
		if system {
			_ = os.Setenv("MACHSDIR_CONFIG", systemCfg)
		}
		if len(rest) < 1 {
			usage()
			return 2
		}
		nc := config{Token: rest[0], URL: c.cfg.URL}
		if len(rest) > 1 {
			nc.URL = rest[1]
		}
		c.cfg = nc
		if _, err := c.do("GET", "/me", nil, nil); err != nil {
			fmt.Fprintln(os.Stderr, "Anmeldung fehlgeschlagen:", err)
			return 1
		}
		p := cfgPath()
		_ = os.MkdirAll(filepath.Dir(p), 0o700)
		b, _ := json.MarshalIndent(nc, "", "  ")
		mode := os.FileMode(0o600)
		if system {
			mode = 0o640
		}
		if err := os.WriteFile(p, b, mode); err != nil {
			fmt.Fprintln(os.Stderr, err)
			return 1
		}
		if system {
			shareWithServiceGroup(p)
		}
		fmt.Println("Gespeichert in", p)
		return 0
	}
	if c.cfg.Token == "" {
		fmt.Fprintln(os.Stderr, "Kein API-Schlüssel. Setz MACHSDIR_TOKEN oder führe „machsdir login <token>“ aus.")
		return 2
	}
	out, err := dispatch(c, cmd, rest, wait)
	if err != nil {
		var ae *apiErr
		if errors.As(err, &ae) && ae.Status == 0 {
			usage()
			return 2
		}
		if c.rawJSON && out != nil {
			pretty(out)
		}
		fmt.Fprintln(os.Stderr, "Fehler:", err)
		return 1
	}
	return 0
}

var errUsage = &apiErr{0, "usage"}

func dispatch(c *client, cmd string, rest []string, wait int) (map[string]any, error) {
	switch cmd {
	case "me":
		out, err := c.do("GET", "/me", nil, nil)
		if err != nil || c.rawJSON {
			if err == nil {
				pretty(data(out))
			}
			return out, err
		}
		d, _ := data(out).(map[string]any)
		for _, k := range []string{"email", "name", "plan", "credits"} {
			if v, ok := d[k]; ok {
				fmt.Printf("%-9s %s\n", k+":", str(v))
			}
		}
		if len(d) > 0 && d["email"] == nil {
			pretty(d)
		}
		return out, nil
	case "instances":
		out, err := c.do("GET", "/instances", nil, nil)
		if err != nil || c.rawJSON {
			if err == nil {
				pretty(data(out))
			}
			return out, err
		}
		list, _ := data(out).([]any)
		if m, ok := data(out).(map[string]any); ok {
			list, _ = m["instances"].([]any)
		}
		for _, it := range list {
			i, _ := it.(map[string]any)
			fmt.Printf("%-36s  %-20s  %s\n", str(i["uuid"]), str(i["module"]), str(i["title"]))
		}
		return out, nil
	case "get", "call", "push":
		if len(rest) < 1 || (cmd != "get" && len(rest) < 2) {
			return nil, errUsage
		}
		uuid := rest[0]
		action, kv := "", rest[1:]
		if len(kv) > 0 && !strings.Contains(kv[0], "=") {
			action, kv = kv[0], kv[1:]
		}
		var params map[string]any
		var err error
		if cmd == "push" {
			params = map[string]any{"value": guess(rest[1])}
			action = "add"
		} else if params, err = parseKV(kv); err != nil {
			return nil, err
		}
		path := "/i/" + url.PathEscape(uuid)
		if action != "" {
			path += "/" + url.PathEscape(action)
		}
		var out map[string]any
		if cmd == "get" {
			out, err = c.do("GET", path, toQuery(params), nil)
		} else {
			out, err = c.do("POST", path, nil, params)
		}
		if err == nil {
			pretty(data(out))
		}
		return out, err
	case "devices":
		out, err := c.do("GET", "/devices", nil, nil)
		if err != nil || c.rawJSON {
			if err == nil {
				pretty(data(out))
			}
			return out, err
		}
		d, _ := data(out).(map[string]any)
		devs, _ := d["devices"].([]any)
		if len(devs) == 0 {
			fmt.Println("Noch keine Geräte.")
		}
		for _, x := range devs {
			dv, _ := x.(map[string]any)
			on := "keine Gerätebrücke"
			if b, _ := dv["online"].(bool); b {
				on = "erreichbar"
			}
			fmt.Printf("#%s  %s  [%s, %s]\n", str(dv["id"]), str(dv["name"]), str(dv["kind"]), on)
			cmds, _ := dv["commands"].([]any)
			for _, y := range cmds {
				cm, _ := y.(map[string]any)
				ps := ""
				if p, _ := cm["params"].([]any); len(p) > 0 {
					names := make([]string, 0, len(p))
					for _, n := range p {
						names = append(names, str(n)+"=…")
					}
					ps = " " + strings.Join(names, " ")
				}
				last := ""
				if cm["last_at"] != nil {
					last = "  (zuletzt: " + str(cm["last_value"]) + ")"
				}
				fmt.Printf("    %-24s %s%s%s\n", str(cm["key"]), str(cm["label"]), ps, last)
			}
		}
		return out, nil
	case "run":
		if len(rest) < 2 {
			return nil, errUsage
		}
		params, err := parseKV(rest[2:])
		if err != nil {
			return nil, err
		}
		out, err := c.do("POST", "/devices/"+url.PathEscape(rest[0])+"/commands/"+url.PathEscape(rest[1]), nil, params)
		if err != nil {
			return out, err
		}
		j, _ := data(out).(map[string]any)
		if wait < 0 {
			if c.rawJSON {
				pretty(j)
			} else {
				fmt.Printf("Auftrag #%s: %s\n", str(j["id"]), str(j["status"]))
			}
			return out, nil
		}
		return c.waitJob(str(j["id"]), wait)
	case "job":
		if len(rest) < 1 {
			return nil, errUsage
		}
		return c.waitJob(rest[0], 0)
	}
	return nil, errUsage
}

func (c *client) waitJob(id string, seconds int) (map[string]any, error) {
	deadline := time.Now().Add(time.Duration(seconds) * time.Second)
	for {
		out, err := c.do("GET", "/device-jobs/"+url.PathEscape(id), nil, nil)
		if err != nil {
			return out, err
		}
		j, _ := data(out).(map[string]any)
		st := str(j["status"])
		final := st == "done" || st == "failed" || st == "expired" || st == "rejected"
		if final || time.Now().After(deadline) {
			if c.rawJSON {
				pretty(j)
			} else {
				fmt.Printf("Auftrag #%s: %s\n", str(j["id"]), st)
				if j["value"] != nil {
					fmt.Println("Wert:   ", str(j["value"]))
				}
				if j["error"] != nil {
					fmt.Println("Fehler: ", str(j["error"]))
				}
				if j["value"] == nil && j["result"] != nil {
					fmt.Println(str(j["result"]))
				}
			}
			if st == "failed" || st == "expired" || st == "rejected" {
				return out, fmt.Errorf("Auftrag %s", st)
			}
			return out, nil
		}
		time.Sleep(time.Second)
	}
}
