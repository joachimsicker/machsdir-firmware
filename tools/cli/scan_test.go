package main

import "testing"

func TestParseARPLinux(t *testing.T) {
	txt := `IP address       HW type     Flags       HW address            Mask     Device
192.168.1.1      0x1         0x2         3c:a6:2f:11:22:33     *        wlan0
192.168.1.20     0x1         0x2         aa:bb:cc:00:11:22     *        wlan0
192.168.1.77     0x1         0x0         00:00:00:00:00:00     *        wlan0
`
	got := parseARP(txt)
	if len(got) != 2 || got[0].IP != "192.168.1.1" || got[0].MAC != "3C:A6:2F:11:22:33" || got[1].MAC != "AA:BB:CC:00:11:22" {
		t.Fatalf("linux arp: %+v", got)
	}
}

func TestParseARPWindowsMac(t *testing.T) {
	win := `
Schnittstelle: 192.168.1.50 --- 0x6
  Internetadresse       Physische Adresse     Typ
  192.168.1.1           3c-a6-2f-11-22-33     dynamisch
  192.168.1.255         ff-ff-ff-ff-ff-ff     statisch
  224.0.0.22            01-00-5e-00-00-16     statisch
`
	got := parseARP(win)
	if len(got) != 1 || got[0].MAC != "3C:A6:2F:11:22:33" {
		t.Fatalf("windows arp: %+v", got)
	}
	mac := `? (192.168.1.1) at 3c:a6:2f:1:2:3 on en0 ifscope [ethernet]
? (192.168.1.9) at (incomplete) on en0 ifscope [ethernet]
`
	got = parseARP(mac)
	if len(got) != 1 || got[0].MAC != "3C:A6:2F:01:02:03" {
		t.Fatalf("mac arp: %+v", got)
	}
}

func TestParseNmcli(t *testing.T) {
	got := parseNmcli("3C\\:A6\\:2F\\:11\\:22\\:33:Zuhause:6:80\n98\\:9B\\:CB\\:44\\:55\\:66:Mein\\:Netz:11:30\n")
	if len(got) != 2 || got[0].BSSID != "3C:A6:2F:11:22:33" || got[0].RSSI != -60 || got[0].Ch != 6 || got[1].SSID != "Mein:Netz" {
		t.Fatalf("nmcli: %+v", got)
	}
}

func TestParseNetsh(t *testing.T) {
	txt := `
SSID 1 : Zuhause
    Netzwerktyp             : Infrastruktur
    Authentifizierung       : WPA2-Personal
    BSSID 1                 : 3c:a6:2f:11:22:33
         Signal             : 90%
         Funktyp            : 802.11ax
         Kanal              : 36
    BSSID 2                 : 3c:a6:2f:11:22:34
         Signal             : 40%
         Kanal              : 6
SSID 2 : Gast
    BSSID 1                 : 98:9b:cb:44:55:66
         Signal             : 20%
         Channel            : 11
`
	got := parseNetsh(txt)
	if len(got) != 3 || got[0].SSID != "Zuhause" || got[0].RSSI != -55 || got[0].Ch != 36 || got[1].Ch != 6 || got[2].SSID != "Gast" || got[2].Ch != 11 {
		t.Fatalf("netsh: %+v", got)
	}
}

func TestParseLEReport(t *testing.T) {
	// AD: Flags, Name „ATC_1“, Dienstdaten 0x181A, Herstellerdaten 0x0499
	ad := []byte{0x02, 0x01, 0x06, 0x06, 0x09, 'A', 'T', 'C', '_', '1', 0x05, 0x16, 0x1a, 0x18, 0xa4, 0xc1, 0x04, 0xff, 0x99, 0x04, 0x05}
	addr := []byte{0x56, 0x34, 0x12, 0x38, 0xc1, 0xa4} // Little Endian → A4:C1:38:12:34:56
	rep := append([]byte{0x00, 0x00}, addr...)
	rep = append(rep, byte(len(ad)))
	rep = append(rep, ad...)
	rep = append(rep, 0xC4) // -60 dBm
	pkt := append([]byte{0x04, 0x3E, byte(2 + len(rep)), 0x02, 0x01}, rep...)
	b := &bleScanner{seen: map[string]*bleSeen{}}
	parseLEReport(pkt, b.add)
	parseLEReport(append([]byte{}, pkt[:len(pkt)-1]...), b.add) // abgeschnitten → ignoriert
	s := b.Snapshot()
	if len(s) != 1 {
		t.Fatalf("reports: %+v", s)
	}
	g := s[0]
	if g.MAC != "A4:C1:38:12:34:56" || g.RSSI != -60 || g.Name != "ATC_1" || g.Svc["181a"] != "a4c1" || g.Mfr["0499"] != "05" {
		t.Fatalf("report: %+v", g)
	}
	if len(b.Snapshot()) != 0 {
		t.Fatal("Snapshot leert nicht")
	}
}

func TestNormMAC(t *testing.T) {
	for in, want := range map[string]string{"3c-a6-2f-1-2-3": "3C:A6:2F:01:02:03", "ff:ff:ff:ff:ff:ff": "", "01:00:5e:00:00:16": "", "x": ""} {
		if got := normMAC(in); got != want {
			t.Errorf("%s → %q, want %q", in, got, want)
		}
	}
}
