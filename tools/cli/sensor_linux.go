//go:build linux

package main

// Hardware des Raspberry Pi (nur Standardbibliothek):
//   - DS18B20: Kernel-Treiber w1-gpio → /sys/bus/w1/devices/28-…/temperature (bzw. w1_slave)
//   - I²C: /dev/i2c-1 mit ioctl I2C_SLAVE
//   - GPIO: Zeichenschnittstelle /dev/gpiochipN, ABI v2 (geht auf Pi 3/4/5, sysfs-GPIO ist veraltet)

import (
	"encoding/binary"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"syscall"
	"time"
	"unsafe"
)

type linuxHW struct {
	mu    sync.Mutex
	i2c   *os.File
	chip  *os.File
	lines map[int]*os.File // offene Leitungen (eine je Pin)
	modes map[int]uint64
}

func openHW() sensorHW { return &linuxHW{lines: map[int]*os.File{}, modes: map[int]uint64{}} }

func (h *linuxHW) Close() {
	h.mu.Lock()
	defer h.mu.Unlock()
	for _, f := range h.lines {
		f.Close()
	}
	if h.i2c != nil {
		h.i2c.Close()
	}
	if h.chip != nil {
		h.chip.Close()
	}
}

// ---------------- 1-Wire ----------------

var w1Base = "/sys/bus/w1/devices"

func (h *linuxHW) DS18B20() (map[string]float64, error) {
	return readW1(w1Base)
}

func readW1(base string) (map[string]float64, error) {
	dirs, _ := filepath.Glob(filepath.Join(base, "[21][80]-*")) // 28- (DS18B20), 10- (DS18S20/DS1820)
	out := map[string]float64{}
	for _, d := range dirs {
		id := strings.ReplaceAll(filepath.Base(d), "-", "")
		if b, err := os.ReadFile(filepath.Join(d, "temperature")); err == nil {
			if v, err := strconv.Atoi(strings.TrimSpace(string(b))); err == nil && v != 85000 {
				out[id] = float64(v) / 1000
				continue
			}
		}
		if b, err := os.ReadFile(filepath.Join(d, "w1_slave")); err == nil {
			if v, ok := parseW1Slave(string(b)); ok {
				out[id] = v
			}
		}
	}
	if len(dirs) == 0 {
		return out, errors.New("kein 1-Wire-Fühler (dtoverlay=w1-gpio?)")
	}
	return out, nil
}

// „… : crc=da YES\n… t=21437“
func parseW1Slave(s string) (float64, bool) {
	if !strings.Contains(s, "YES") {
		return 0, false
	}
	i := strings.LastIndex(s, "t=")
	if i < 0 {
		return 0, false
	}
	v, err := strconv.Atoi(strings.TrimSpace(s[i+2:]))
	if err != nil || v == 85000 {
		return 0, false
	}
	return float64(v) / 1000, true
}

// ---------------- I²C ----------------

const i2cSlave = 0x0703

func (h *linuxHW) I2C(addr uint16, write []byte, read int) ([]byte, error) {
	h.mu.Lock()
	defer h.mu.Unlock()
	if h.i2c == nil {
		f, err := os.OpenFile("/dev/i2c-1", os.O_RDWR, 0)
		if err != nil {
			return nil, fmt.Errorf("/dev/i2c-1: %v (dtparam=i2c_arm=on? Gruppe i2c?)", err)
		}
		h.i2c = f
	}
	if _, _, e := syscall.Syscall(syscall.SYS_IOCTL, h.i2c.Fd(), i2cSlave, uintptr(addr)); e != 0 {
		return nil, e
	}
	if len(write) > 0 {
		if _, err := h.i2c.Write(write); err != nil {
			return nil, err
		}
	}
	if read == 0 {
		return nil, nil
	}
	b := make([]byte, read)
	if _, err := h.i2c.Read(b); err != nil {
		return nil, err
	}
	return b, nil
}

// ---------------- GPIO (Zeichenschnittstelle, ABI v2) ----------------

const (
	gpioFlagInput    = 1 << 2
	gpioFlagOutput   = 1 << 3
	gpioFlagRising   = 1 << 4
	gpioFlagFalling  = 1 << 5
	gpioFlagPullUp   = 1 << 8
	gpioFlagBiasOff  = 1 << 10
	gpioGetChipInfo  = 0x8044B401 // _IOR(0xB4, 0x01, struct gpiochip_info) – 68 Byte
	gpioV2GetLine    = 0xC250B407 // _IOWR(0xB4, 0x07, struct gpio_v2_line_request) – 592 Byte
	gpioV2GetValues  = 0xC010B40E // _IOWR(0xB4, 0x0E, struct gpio_v2_line_values) – 16 Byte
	gpioV2SetValues  = 0xC010B40F
	gpioV2EventBytes = 48
)

// struct gpio_v2_line_request (linux/gpio.h)
type gpioLineRequest struct {
	Offsets         [64]uint32
	Consumer        [32]byte
	Flags           uint64 // config.flags
	NumAttrs        uint32
	CfgPad          [5]uint32
	Attrs           [10][3]uint64 // je 24 Byte, nicht genutzt
	NumLines        uint32
	EventBufferSize uint32
	Pad             [5]uint32
	Fd              int32
}

type gpioValues struct{ Bits, Mask uint64 }

func init() {
	if s := unsafe.Sizeof(gpioLineRequest{}); s != 592 {
		panic(fmt.Sprintf("gpio_v2_line_request hat %d statt 592 Byte", s))
	}
}

// Den gpiochip mit der Stiftleiste finden (Pi 5: pinctrl-rp1, sonst pinctrl-bcm2711/bcm2835).
func (h *linuxHW) openChip() error {
	if h.chip != nil {
		return nil
	}
	paths, _ := filepath.Glob("/dev/gpiochip*")
	for _, p := range paths {
		f, err := os.OpenFile(p, os.O_RDWR, 0)
		if err != nil {
			continue
		}
		var info [68]byte
		if _, _, e := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), gpioGetChipInfo, uintptr(unsafe.Pointer(&info[0]))); e == 0 {
			label := strings.TrimRight(string(info[32:64]), "\x00")
			if strings.HasPrefix(label, "pinctrl-") {
				h.chip = f
				return nil
			}
		}
		f.Close()
	}
	return errors.New("kein gpiochip der Stiftleiste gefunden (Gruppe gpio?)")
}

func (h *linuxHW) line(pin int, flags uint64) (*os.File, error) {
	if f, ok := h.lines[pin]; ok && h.modes[pin] == flags {
		return f, nil
	}
	if f, ok := h.lines[pin]; ok {
		f.Close()
		delete(h.lines, pin)
	}
	if err := h.openChip(); err != nil {
		return nil, err
	}
	var req gpioLineRequest
	req.Offsets[0] = uint32(pin)
	copy(req.Consumer[:], "machsdir")
	req.Flags = flags
	req.NumLines = 1
	if flags&(gpioFlagRising|gpioFlagFalling) != 0 {
		req.EventBufferSize = 16
	}
	if _, _, e := syscall.Syscall(syscall.SYS_IOCTL, h.chip.Fd(), gpioV2GetLine, uintptr(unsafe.Pointer(&req))); e != 0 {
		return nil, fmt.Errorf("GPIO %d: %v", pin, e)
	}
	f := os.NewFile(uintptr(req.Fd), fmt.Sprintf("gpio%d", pin))
	h.lines[pin] = f
	h.modes[pin] = flags
	return f, nil
}

func lineGet(f *os.File) (bool, error) {
	v := gpioValues{Mask: 1}
	if _, _, e := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), gpioV2GetValues, uintptr(unsafe.Pointer(&v))); e != 0 {
		return false, e
	}
	return v.Bits&1 == 1, nil
}

func lineSet(f *os.File, on bool) error {
	v := gpioValues{Mask: 1}
	if on {
		v.Bits = 1
	}
	if _, _, e := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), gpioV2SetValues, uintptr(unsafe.Pointer(&v))); e != 0 {
		return e
	}
	return nil
}

func (h *linuxHW) GPIOIn(pin int, pullUp bool) (bool, error) {
	h.mu.Lock()
	defer h.mu.Unlock()
	flags := uint64(gpioFlagInput)
	if pullUp {
		flags |= gpioFlagPullUp
	} else {
		flags |= gpioFlagBiasOff
	}
	f, err := h.line(pin, flags)
	if err != nil {
		return false, err
	}
	return lineGet(f)
}

// HC-SR04: 10 µs Impuls auf TRIG, Länge des ECHO-Impulses aus den Zeitstempeln des Kernels (Flanken-Ereignisse).
func (h *linuxHW) Ultrasonic(trig, echo int) (float64, error) {
	h.mu.Lock()
	defer h.mu.Unlock()
	t, err := h.line(trig, gpioFlagOutput)
	if err != nil {
		return 0, err
	}
	e, err := h.line(echo, gpioFlagInput|gpioFlagRising|gpioFlagFalling|gpioFlagBiasOff)
	if err != nil {
		return 0, err
	}
	fd := int(e.Fd())
	_ = syscall.SetNonblock(fd, true)
	drain := make([]byte, gpioV2EventBytes*16)
	for {
		if n, _ := syscall.Read(fd, drain); n <= 0 {
			break
		}
	}
	var res []float64
	for try := 0; try < 3; try++ {
		lineSet(t, true)
		time.Sleep(15 * time.Microsecond)
		lineSet(t, false)
		var rise, fall uint64
		deadline := time.Now().Add(40 * time.Millisecond)
		buf := make([]byte, gpioV2EventBytes)
		for time.Now().Before(deadline) && fall == 0 {
			n, _ := syscall.Read(fd, buf)
			if n != gpioV2EventBytes {
				time.Sleep(200 * time.Microsecond)
				continue
			}
			ts := binary.LittleEndian.Uint64(buf[0:8])
			id := binary.LittleEndian.Uint32(buf[8:12]) // 1 = steigend, 2 = fallend
			if id == 1 {
				rise = ts
			} else if id == 2 && rise != 0 {
				fall = ts
			}
		}
		if rise != 0 && fall > rise {
			res = append(res, float64(fall-rise)/1000/58)
		}
		time.Sleep(60 * time.Millisecond)
	}
	if len(res) == 0 {
		return 0, errors.New("kein Echo")
	}
	return median(res), nil
}

func median(v []float64) float64 {
	for i := 1; i < len(v); i++ {
		for j := i; j > 0 && v[j] < v[j-1]; j-- {
			v[j], v[j-1] = v[j-1], v[j]
		}
	}
	return v[len(v)/2]
}
