//go:build linux

package main

// Serielle Schnittstelle unter Linux über termios (nur Standardbibliothek).

import (
	"fmt"
	"syscall"
	"unsafe"
)

type linuxSerial struct{ fd int }

func (s *linuxSerial) Read(p []byte) (int, error) {
	n, err := syscall.Read(s.fd, p)
	if n < 0 {
		n = 0
	}
	return n, err
}

func (s *linuxSerial) Write(p []byte) (int, error) { return syscall.Write(s.fd, p) }
func (s *linuxSerial) Close() error                { return syscall.Close(s.fd) }

// flush verwirft noch nicht gelesene Eingaben (TCFLSH, TCIFLUSH).
func (s *linuxSerial) flush() {
	_, _, _ = syscall.Syscall(syscall.SYS_IOCTL, uintptr(s.fd), uintptr(0x540B), 0)
}

var bauds = map[int]uint32{
	1200: syscall.B1200, 2400: syscall.B2400, 4800: syscall.B4800, 9600: syscall.B9600, 19200: syscall.B19200, 38400: syscall.B38400,
	57600: syscall.B57600, 115200: syscall.B115200, 230400: syscall.B230400, 460800: syscall.B460800, 921600: syscall.B921600,
}

func openSerial(path string, baud, dataBits, stopBits int, parity string) (serialConn, error) {
	b, ok := bauds[baud]
	if !ok {
		return nil, fmt.Errorf("Baudrate %d nicht unterstützt", baud)
	}
	fd, err := syscall.Open(path, syscall.O_RDWR|syscall.O_NOCTTY|syscall.O_NONBLOCK|syscall.O_CLOEXEC, 0)
	if err != nil {
		return nil, fmt.Errorf("%s: %v (Benutzer in Gruppe „dialout“?)", path, err)
	}
	var t syscall.Termios
	if _, _, e := syscall.Syscall(syscall.SYS_IOCTL, uintptr(fd), syscall.TCGETS, uintptr(unsafe.Pointer(&t))); e != 0 {
		syscall.Close(fd)
		return nil, fmt.Errorf("%s ist keine serielle Schnittstelle (%v)", path, e)
	}
	// Rohmodus: keine Zeichenumwandlung, kein Echo, keine Flusskontrolle
	t.Iflag = 0
	t.Oflag = 0
	t.Lflag = 0
	t.Cflag = syscall.CREAD | syscall.CLOCAL | b
	if dataBits == 7 {
		t.Cflag |= syscall.CS7
	} else {
		t.Cflag |= syscall.CS8
	}
	if stopBits == 2 {
		t.Cflag |= syscall.CSTOPB
	}
	switch parity {
	case "even":
		t.Cflag |= syscall.PARENB
	case "odd":
		t.Cflag |= syscall.PARENB | syscall.PARODD
	}
	t.Ispeed = b
	t.Ospeed = b
	t.Cc[syscall.VMIN] = 0
	t.Cc[syscall.VTIME] = 1 // Lesen kehrt nach spätestens 0,1 s zurück
	if _, _, e := syscall.Syscall(syscall.SYS_IOCTL, uintptr(fd), syscall.TCSETS, uintptr(unsafe.Pointer(&t))); e != 0 {
		syscall.Close(fd)
		return nil, fmt.Errorf("%s: Einstellungen nicht übernommen (%v)", path, e)
	}
	if err := syscall.SetNonblock(fd, false); err != nil {
		syscall.Close(fd)
		return nil, err
	}
	return &linuxSerial{fd: fd}, nil
}
