//go:build linux

package main

// Bluetooth LE unter Linux direkt über einen HCI-Socket (ohne BlueZ-Bibliotheken, wie „hcitool lescan“).
// Braucht root oder CAP_NET_RAW + CAP_NET_ADMIN.

import (
	"fmt"
	"syscall"
	"time"
	"unsafe"
)

const (
	afBluetooth = 31
	btprotoHCI  = 1
	solHCI      = 0
	hciFilter   = 2
)

func hciCmd(fd int, opcode uint16, params []byte) error {
	pkt := append([]byte{0x01, byte(opcode), byte(opcode >> 8), byte(len(params))}, params...)
	_, err := syscall.Write(fd, pkt)
	return err
}

func startBLE(dev int) (*bleScanner, error) {
	fd, err := syscall.Socket(afBluetooth, syscall.SOCK_RAW|syscall.SOCK_CLOEXEC, btprotoHCI)
	if err != nil {
		return nil, fmt.Errorf("kein Bluetooth-Socket (%v)", err)
	}
	// sockaddr_hci { family, dev, channel=RAW }
	sa := [6]byte{afBluetooth, 0, byte(dev), byte(dev >> 8), 0, 0}
	if _, _, e := syscall.RawSyscall(syscall.SYS_BIND, uintptr(fd), uintptr(unsafe.Pointer(&sa[0])), 6); e != 0 {
		syscall.Close(fd)
		return nil, fmt.Errorf("hci%d nicht verfügbar (%v) – Adapter an? Rechte (root/setcap)?", dev, e)
	}
	// Filter: nur Ereignisse „Command Complete/Status“ und „LE Meta“
	var flt [14]byte
	// struct hci_filter { uint32 type_mask; uint32 event_mask[2]; uint16 opcode } (Little Endian)
	flt[0] = 1 << 4      // type_mask: HCI_EVENT_PKT (0x04)
	flt[5] = 1<<6 | 1<<7 // event_mask[0]: 0x0E, 0x0F → Bits 14, 15
	flt[11] = 1 << 6     // event_mask[1]: 0x3E → Bit 62 = Bit 30 im zweiten Wort
	if _, _, e := syscall.RawSyscall6(syscall.SYS_SETSOCKOPT, uintptr(fd), solHCI, hciFilter, uintptr(unsafe.Pointer(&flt[0])), 14, 0); e != 0 {
		syscall.Close(fd)
		return nil, fmt.Errorf("HCI-Filter (%v)", e)
	}
	tv := syscall.Timeval{Sec: 1}
	_ = syscall.SetsockoptTimeval(fd, syscall.SOL_SOCKET, syscall.SO_RCVTIMEO, &tv)

	_ = hciCmd(fd, 0x200C, []byte{0x00, 0x00}) // evtl. laufende Suche beenden
	// LE Set Scan Parameters: aktiv (Namen aus Scan-Antworten), 30 ms Intervall/Fenster, öffentliche Adresse, kein Filter
	if err := hciCmd(fd, 0x200B, []byte{0x01, 0x30, 0x00, 0x30, 0x00, 0x00, 0x00}); err != nil {
		syscall.Close(fd)
		return nil, err
	}
	time.Sleep(50 * time.Millisecond)
	if err := hciCmd(fd, 0x200C, []byte{0x01, 0x00}); err != nil { // Suche an, Duplikate nicht filtern
		syscall.Close(fd)
		return nil, err
	}
	b := &bleScanner{seen: map[string]*bleSeen{}}
	done := make(chan struct{})
	b.stop = func() {
		close(done)
		_ = hciCmd(fd, 0x200C, []byte{0x00, 0x00})
		syscall.Close(fd)
	}
	go func() {
		buf := make([]byte, 1024)
		for {
			select {
			case <-done:
				return
			default:
			}
			n, err := syscall.Read(fd, buf)
			if err != nil || n <= 0 {
				continue // Zeitüberschreitung (1 s) → Schleife prüft „done“
			}
			parseLEReport(buf[:n], b.add)
		}
	}()
	return b, nil
}
