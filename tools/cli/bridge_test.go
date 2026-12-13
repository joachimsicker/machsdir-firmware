package main

import (
	"bytes"
	"encoding/hex"
	"io"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
	"time"
)

func TestModbusFrameKnown(t *testing.T) {
	d := bridgeDev{Kind: "modbus", Config: map[string]any{"unit": float64(1)}}
	f, fn, err := modbusFrame(d, map[string]any{"fn": "read_holding", "address": "0", "count": float64(2), "type": "uint16"})
	if err != nil || fn != 3 || hex.EncodeToString(f) != "010300000002c40b" {
		t.Fatalf("frame %x fn %d err %v", f, fn, err)
	}
	// write_register mit Skalierung 0,1: 21,5 → 215
	f, _, _ = modbusFrame(d, map[string]any{"fn": "write_register", "address": "10", "value": "21,5", "scale": 0.1})
	if hex.EncodeToString(f[:6]) != "0106000a00d7" {
		t.Fatalf("write %x", f)
	}
	f, _, _ = modbusFrame(d, map[string]any{"fn": "read_input", "address": "1", "count": float64(2), "type": "float32"})
	if f[5] != 4 {
		t.Fatalf("float32 braucht 2 Register je Wert: %x", f)
	}
}

func withCRC(b ...byte) []byte { return append(b, crc16(b)...) }

func TestModbusDecode(t *testing.T) {
	x := map[string]any{"count": float64(2), "type": "int16", "scale": 0.1}
	got, err := modbusDecode(x, 3, withCRC(1, 3, 4, 0x00, 0xD7, 0xFF, 0xF6))
	if err != nil || got != "[21.5,-1]" {
		t.Fatalf("int16: %q %v", got, err)
	}
	// float32 21.5 = 0x41AC0000, Wortreihenfolge le
	got, _ = modbusDecode(map[string]any{"count": float64(1), "type": "float32", "word_order": "le"}, 4, withCRC(1, 4, 4, 0x00, 0x00, 0x41, 0xAC))
	if got != "21.5" {
		t.Fatalf("float32 le: %q", got)
	}
	got, _ = modbusDecode(map[string]any{"count": float64(3)}, 1, withCRC(1, 1, 1, 0b101))
	if got != "[1,0,1]" {
		t.Fatalf("coils: %q", got)
	}
	if _, err := modbusDecode(x, 3, []byte{1, 3, 4, 0, 1, 0, 2, 0, 0}); err == nil || !strings.Contains(err.Error(), "Prüfsumme") {
		t.Fatal("CRC nicht geprüft")
	}
	if _, err := modbusDecode(x, 3, withCRC(1, 0x83, 2)); err == nil || !strings.Contains(err.Error(), "Ausnahme 2") {
		t.Fatal("Ausnahme nicht erkannt")
	}
	if got, _ := modbusDecode(map[string]any{"value": "1"}, 5, withCRC(1, 5, 0, 1, 0xFF, 0)); got != "1" {
		t.Fatal("write_coil")
	}
}

func TestUnescape(t *testing.T) {
	if unescapeText(`AT\r\nX\x41\\`) != "AT\r\nXA\\" {
		t.Fatal(unescapeText(`AT\r\nX\x41\\`))
	}
}

func TestRunHTTP(t *testing.T) {
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		b, _ := io.ReadAll(r.Body)
		if r.URL.Path == "/fail" {
			w.WriteHeader(503)
			_, _ = w.Write([]byte("weg"))
			return
		}
		_, _ = w.Write([]byte(r.Method + " " + r.URL.Path + " " + r.Header.Get("X-Token") + " " + r.Header.Get("Content-Type") + " " + string(b)))
	}))
	defer srv.Close()
	d := bridgeDev{Kind: "http", Config: map[string]any{"base_url": srv.URL, "headers": map[string]any{"X-Token": "abc"}, "timeout_ms": float64(2000)}}
	got, err := runHTTP(d, map[string]any{"method": "POST", "path": "relay/1", "body": `{"on":1}`})
	if err != nil || got != `POST /relay/1 abc application/json {"on":1}` {
		t.Fatalf("%q %v", got, err)
	}
	if _, err := runHTTP(d, map[string]any{"method": "GET", "path": "/fail"}); err == nil || !strings.Contains(err.Error(), "HTTP 503") {
		t.Fatalf("Fehler nicht gemeldet: %v", err)
	}
	// Headers als leere Liste (PHP []) dürfen nicht stören
	d.Config["headers"] = []any{}
	if _, err := runHTTP(d, map[string]any{"path": "/x"}); err != nil {
		t.Fatal(err)
	}
}

// fakeSerial: antwortet auf jede Zeile mit vorgegebenem Text.
type fakeSerial struct {
	in, out bytes.Buffer
	answer  string
}

func (f *fakeSerial) Write(p []byte) (int, error) {
	f.in.Write(p)
	f.out.WriteString(f.answer)
	return len(p), nil
}
func (f *fakeSerial) Read(p []byte) (int, error) {
	if f.out.Len() == 0 {
		time.Sleep(5 * time.Millisecond)
		return 0, nil
	}
	return f.out.Read(p)
}
func (f *fakeSerial) Close() error { return nil }
func (f *fakeSerial) flush()       {}

func TestRunSerialAndModbus(t *testing.T) {
	pool := newSerialPool()
	fs := &fakeSerial{answer: "T=21.5\r\nREST"}
	pool.open["/dev/fake"] = fs
	d := bridgeDev{Kind: "serial", Config: map[string]any{"line_end": "lf", "timeout_ms": float64(300)}}
	got, err := runSerial(d, map[string]any{"send": `READ\tT`, "read": "line"}, "/dev/fake", pool)
	if err != nil || got != "T=21.5" || fs.in.String() != "READ\tT\n" {
		t.Fatalf("%q %v %q", got, err, fs.in.String())
	}
	fs.answer = ""
	fs.out.Reset()
	if _, err := runSerial(d, map[string]any{"send": "X", "read": "line"}, "/dev/fake", pool); err == nil {
		t.Fatal("keine Antwort nicht erkannt")
	}
	mb := &fakeSerial{answer: string(withCRC(1, 3, 2, 0x01, 0x2C))}
	pool.open["/dev/mb"] = mb
	got, err = runModbus(bridgeDev{Kind: "modbus", Config: map[string]any{"unit": float64(1)}}, map[string]any{"fn": "read_holding", "address": "5", "count": float64(1), "type": "uint16"}, "/dev/mb", pool)
	if err != nil || got != "300" {
		t.Fatalf("modbus %q %v", got, err)
	}
}

func TestPortFor(t *testing.T) {
	if portFor(bridgeDev{ID: 3}, map[int]string{3: "/dev/ttyACM0"}) != "/dev/ttyACM0" {
		t.Fatal("--port")
	}
	if portFor(bridgeDev{ID: 4, Config: map[string]any{}}, nil) != "" {
		t.Fatal("ohne Angabe kein Anschluss")
	}
}
