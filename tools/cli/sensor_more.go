package main

// Weitere I²C- und Analog-Sensoren für `machsdir sensor` auf dem Raspberry Pi (ab 4.20).
// Gleiche Schlüssel und Felder wie die Firmware (tools/firmware/common/sensors.h).
// Nicht auf dem Pi: DHT, HX711, MAX6675/MAX31865, UART-Sensoren, VL53, SGP, Impulse – dafür einen Pico über USB nehmen.

import (
	"errors"
	"math"
	"time"
)

func crc8(d []byte) byte {
	c := byte(0xFF)
	for _, x := range d {
		c ^= x
		for i := 0; i < 8; i++ {
			if c&0x80 != 0 {
				c = c<<1 ^ 0x31
			} else {
				c <<= 1
			}
		}
	}
	return c
}

// Sensirion: Befehl senden, warten, n Wörter (je 2 Byte + CRC) lesen
func sensirion(hw sensorHW, addr uint16, cmd []byte, wait time.Duration, n int) ([]uint16, error) {
	if _, err := hw.I2C(addr, cmd, 0); err != nil {
		return nil, err
	}
	time.Sleep(wait)
	if n == 0 {
		return nil, nil
	}
	b, err := hw.I2C(addr, nil, n*3)
	if err != nil {
		return nil, err
	}
	return sensirionWords(b, n)
}

func sensirionWords(b []byte, n int) ([]uint16, error) {
	if len(b) < n*3 {
		return nil, errors.New("zu kurz")
	}
	w := make([]uint16, n)
	for i := 0; i < n; i++ {
		if crc8(b[i*3:i*3+2]) != b[i*3+2] {
			return nil, errors.New("CRC")
		}
		w[i] = uint16(b[i*3])<<8 | uint16(b[i*3+1])
	}
	return w, nil
}

// SHT3x (0x2400) oder SHT4x (0xFD) auf 0x44/0x45
func readSHT(hw sensorHW) (t, h float64, model string, err error) {
	for _, addr := range []uint16{0x44, 0x45, 0x46} {
		if w, e := sensirion(hw, addr, []byte{0x24, 0x00}, 16*time.Millisecond, 2); e == nil {
			return -45 + 175*float64(w[0])/65535, 100 * float64(w[1]) / 65535, "SHT3x", nil
		}
		if w, e := sensirion(hw, addr, []byte{0xFD}, 10*time.Millisecond, 2); e == nil {
			return -45 + 175*float64(w[0])/65535, math.Max(0, math.Min(100, -6+125*float64(w[1])/65535)), "SHT4x", nil
		}
	}
	return 0, 0, "", errors.New("SHT nicht gefunden")
}

func readAHT(hw sensorHW) (t, h float64, err error) {
	st, err := hw.I2C(0x38, nil, 1)
	if err != nil {
		return 0, 0, err
	}
	if st[0]&0x08 == 0 {
		hw.I2C(0x38, []byte{0xBE, 0x08, 0x00}, 0)
		time.Sleep(15 * time.Millisecond)
	}
	if _, err = hw.I2C(0x38, []byte{0xAC, 0x33, 0x00}, 0); err != nil {
		return 0, 0, err
	}
	time.Sleep(85 * time.Millisecond)
	d, err := hw.I2C(0x38, nil, 6)
	if err != nil {
		return 0, 0, err
	}
	return ahtParse(d)
}

func ahtParse(d []byte) (t, h float64, err error) {
	if d[0]&0x80 != 0 {
		return 0, 0, errors.New("beschäftigt")
	}
	rh := uint32(d[1])<<12 | uint32(d[2])<<4 | uint32(d[3])>>4
	rt := uint32(d[3]&0x0F)<<16 | uint32(d[4])<<8 | uint32(d[5])
	return float64(rt)*200/1048576 - 50, float64(rh) * 100 / 1048576, nil
}

// SCD40/41: einmal Dauermessung starten, dann Werte abholen, wenn bereit
func (a *sensorApp) readSCD() (co2, t, h float64, err error) {
	if !a.scd {
		a.hw.I2C(0x62, []byte{0x3F, 0x86}, 0)
		time.Sleep(500 * time.Millisecond)
		if _, err = a.hw.I2C(0x62, []byte{0x21, 0xB1}, 0); err != nil {
			return
		}
		a.scd = true
		time.Sleep(5200 * time.Millisecond)
	}
	w, err := sensirion(a.hw, 0x62, []byte{0xEC, 0x05}, 2*time.Millisecond, 3)
	if err != nil || w[0] == 0 {
		return 0, 0, 0, errors.New("noch kein Wert")
	}
	return float64(w[0]), -45 + 175*float64(w[1])/65535, 100 * float64(w[2]) / 65535, nil
}

// INA219 / INA226 auf 0x40/0x41
func readINA(hw sensorHW, shuntMilliOhm int) (v, i float64, model string, err error) {
	if shuntMilliOhm <= 0 {
		shuntMilliOhm = 100
	}
	for _, addr := range []uint16{0x40, 0x41} {
		sh, e := hw.I2C(addr, []byte{0x01}, 2)
		if e != nil {
			continue
		}
		bv, e := hw.I2C(addr, []byte{0x02}, 2)
		if e != nil {
			continue
		}
		id, _ := hw.I2C(addr, []byte{0xFE}, 2)
		s := float64(int16(uint16(sh[0])<<8 | uint16(sh[1])))
		b := uint16(bv[0])<<8 | uint16(bv[1])
		if len(id) == 2 && id[0] == 0x54 && id[1] == 0x49 {
			return float64(b) * 0.00125, s * 0.0025 / float64(shuntMilliOhm), "INA226", nil
		}
		return float64(b>>3) * 0.004, s * 0.01 / float64(shuntMilliOhm), "INA219", nil
	}
	return 0, 0, "", errors.New("INA nicht gefunden")
}

// TSL2591: mittlere Verstärkung (25×), 100 ms
func readTSL(hw sensorHW) (float64, error) {
	id, err := hw.I2C(0x29, []byte{0xB2}, 1)
	if err != nil || id[0] != 0x50 {
		return 0, errors.New("TSL2591 nicht gefunden")
	}
	hw.I2C(0x29, []byte{0xA1, 0x10}, 0)
	hw.I2C(0x29, []byte{0xA0, 0x03}, 0)
	time.Sleep(120 * time.Millisecond)
	d, err := hw.I2C(0x29, []byte{0xB4}, 4)
	if err != nil {
		return 0, err
	}
	return tslLux(float64(uint16(d[0])|uint16(d[1])<<8), float64(uint16(d[2])|uint16(d[3])<<8), 25), nil
}

func tslLux(c0, c1, gain float64) float64 {
	if c0 <= 0 {
		return 0
	}
	lx := (c0 - c1) * (1 - c1/c0) / (100 * gain / 408)
	return math.Max(0, lx)
}

// MPU6050: Neigung aus der Beschleunigung
func readMPU(hw sensorHW) (pitch, roll float64, err error) {
	for _, addr := range []uint16{0x68, 0x69} {
		id, e := hw.I2C(addr, []byte{0x75}, 1)
		if e != nil || (id[0] != 0x68 && id[0] != 0x70 && id[0] != 0x71 && id[0] != 0x73) {
			continue
		}
		hw.I2C(addr, []byte{0x6B, 0x00}, 0)
		time.Sleep(20 * time.Millisecond)
		d, e := hw.I2C(addr, []byte{0x3B}, 6)
		if e != nil {
			return 0, 0, e
		}
		x := float64(int16(uint16(d[0])<<8|uint16(d[1]))) / 16384
		y := float64(int16(uint16(d[2])<<8|uint16(d[3]))) / 16384
		z := float64(int16(uint16(d[4])<<8|uint16(d[5]))) / 16384
		return math.Atan2(-x, math.Sqrt(y*y+z*z)) * 180 / math.Pi, math.Atan2(y, z) * 180 / math.Pi, nil
	}
	return 0, 0, errors.New("MPU6050 nicht gefunden")
}

// BME680: Temperatur, Feuchte, Druck, Gaswiderstand (Bosch-BME68x-API, Gleitkomma)
func readBME680(hw sensorHW) (t, p, h, gas float64, err error) {
	var addr uint16
	for _, a := range []uint16{0x77, 0x76} {
		if id, e := hw.I2C(a, []byte{0xD0}, 1); e == nil && id[0] == 0x61 {
			addr = a
			break
		}
	}
	if addr == 0 {
		return 0, 0, 0, 0, errors.New("BME680 nicht gefunden")
	}
	c1, e1 := hw.I2C(addr, []byte{0x8A}, 23)
	c2, e2 := hw.I2C(addr, []byte{0xE1}, 14)
	c3, e3 := hw.I2C(addr, []byte{0x00}, 5)
	if e1 != nil || e2 != nil || e3 != nil {
		return 0, 0, 0, 0, errors.New("BME680 Kalibrierung")
	}
	c := append(append(append([]byte{}, c1...), c2...), c3...)
	u := func(m, l int) float64 { return float64(uint16(c[m])<<8 | uint16(c[l])) }
	s := func(m, l int) float64 { return float64(int16(uint16(c[m])<<8 | uint16(c[l]))) }
	i8 := func(i int) float64 { return float64(int8(c[i])) }
	T1, T2, T3 := u(32, 31), s(1, 0), i8(2)
	P1, P2, P3, P4, P5, P6, P7, P8, P9, P10 := u(5, 4), s(7, 6), i8(8), s(11, 10), s(13, 12), i8(15), i8(14), s(19, 18), s(21, 20), float64(c[22])
	H1 := float64(uint16(c[25])<<4 | uint16(c[24]&0x0F))
	H2 := float64(uint16(c[23])<<4 | uint16(c[24]>>4))
	H3, H4, H5, H6, H7 := i8(26), i8(27), i8(28), float64(c[29]), i8(30)
	G2, G1, G3 := s(34, 33), i8(35), i8(36)
	heatVal, heatRange, swErr := float64(c[37]), float64((c[39]&0x30)>>4), float64(int8(c[41]&0xF0)/16)
	v1, v2, v3 := G1/16+49, G2/32768*0.0005+0.00235, G3/1024
	heat := byte(3.4 * ((v1*(1+v2*320)+v3*25)*(4/(4+heatRange))*(1/(1+heatVal*0.002)) - 25))
	for _, w := range [][]byte{{0x5A, heat}, {0x64, 0x59}, {0x71, 0x10}, {0x72, 0x01}, {0x75, 0x00}, {0x74, 2<<5 | 5<<2 | 1}} {
		hw.I2C(addr, w, 0)
	}
	time.Sleep(200 * time.Millisecond)
	d, err := hw.I2C(addr, []byte{0x1D}, 15)
	if err != nil || d[0]&0x80 == 0 {
		return 0, 0, 0, 0, errors.New("BME680 keine Messung")
	}
	aP := float64(uint32(d[2])<<12 | uint32(d[3])<<4 | uint32(d[4])>>4)
	aT := float64(uint32(d[5])<<12 | uint32(d[6])<<4 | uint32(d[7])>>4)
	aH := float64(uint16(d[8])<<8 | uint16(d[9]))
	aG := float64(uint16(d[13])<<2 | uint16(d[14])>>6)
	gr := int(d[14] & 0x0F)
	x1 := (aT/16384 - T1/1024) * T2
	x2 := aT/131072 - T1/8192
	fine := x1 + x2*x2*T3*16
	t = fine / 5120
	x1 = fine/2 - 64000
	x2 = x1*x1*(P6/131072) + x1*P5*2
	x2 = x2/4 + P4*65536
	x1 = (P3*x1*x1/16384 + P2*x1) / 524288
	x1 = (1 + x1/32768) * P1
	p = math.NaN()
	if x1 != 0 {
		pr := ((1048576 - aP) - x2/4096) * 6250 / x1
		p = (pr + (P9*pr*pr/2147483648+pr*(P8/32768)+math.Pow(pr/256, 3)*(P10/131072)+P7*128)/16) / 100
	}
	hv1 := aH - (H1*16 + H3/2*t)
	hv2 := hv1 * (H2 / 262144 * (1 + H4/16384*t + H5/1048576*t*t))
	h = math.Max(0, math.Min(100, hv2+(H6/16384+H7/2097152*t)*hv2*hv2))
	k1 := []float64{0, 0, 0, 0, 0, -1, 0, -0.8, 0, 0, -0.2, -0.5, 0, -1, 0, 0}
	k2 := []float64{0, 0, 0, 0, 0.1, 0.7, 0, -0.8, -0.1, 0, 0, 0, 0, 0, 0, 0}
	gas = math.NaN()
	if d[14]&0x30 == 0x30 {
		g1 := (1340 + 5*swErr) * (1 + k1[gr]/100)
		gas = 1 / ((1 + k2[gr]/100) * 0.000000125 * float64(uint32(1)<<gr) * ((aG-512)/g1 + 1)) / 1000
	}
	return t, p, h, gas, nil
}

func (a *sensorApp) readMore(m sensorMods, live map[string]map[string]any, found map[string]any) {
	if m.SHT {
		if t, h, model, err := readSHT(a.hw); err == nil {
			live[map[string]string{"SHT3x": "sht3x:0", "SHT4x": "sht4x:0"}[model]] = map[string]any{"temperature": round(t, 2), "humidity": round(h, 1)}
			found["sht"] = model
		} else {
			found["sht"] = ""
		}
	}
	if m.AHT {
		t, h, err := readAHT(a.hw)
		if err == nil {
			live["aht20:0"] = map[string]any{"temperature": round(t, 2), "humidity": round(h, 1)}
		}
		found["aht20"] = map[bool]int{true: 1, false: 0}[err == nil]
	}
	if m.B68 {
		t, p, h, g, err := readBME680(a.hw)
		if err == nil {
			f := map[string]any{"temperature": round(t, 2), "humidity": round(h, 1)}
			if !math.IsNaN(p) {
				f["pressure"] = round(p, 1)
			}
			if !math.IsNaN(g) {
				f["gas_resistance"] = round(g, 1)
			}
			live["bme680:0"] = f
		}
		found["bme680"] = map[bool]int{true: 1, false: 0}[err == nil]
	}
	if m.SCD {
		co2, t, h, err := a.readSCD()
		if err == nil {
			live["scd4x:0"] = map[string]any{"co2": int(co2), "temperature": round(t, 2), "humidity": round(h, 1)}
		}
		found["scd4x"] = map[bool]int{true: 1, false: 0}[a.scd]
	}
	if m.INA {
		if v, i, model, err := readINA(a.hw, m.INAShunt); err == nil {
			live[map[string]string{"INA219": "ina219:0", "INA226": "ina226:0"}[model]] = map[string]any{"voltage": round(v, 3), "current": round(i, 3), "power": round(v*i, 2)}
			found["ina"] = model
		} else {
			found["ina"] = ""
		}
	}
	if m.TSL {
		lx, err := readTSL(a.hw)
		if err == nil {
			live["tsl2591:0"] = map[string]any{"illuminance": round(lx, 1)}
		}
		found["tsl2591"] = map[bool]int{true: 1, false: 0}[err == nil]
	}
	if m.MPU {
		pi, ro, err := readMPU(a.hw)
		if err == nil {
			live["mpu6050:0"] = map[string]any{"pitch": round(pi, 1), "roll": round(ro, 1)}
		}
		found["mpu6050"] = map[bool]int{true: 1, false: 0}[err == nil]
	}
	if m.Leak {
		if v, err := a.hw.GPIOIn(m.LeakPin, true); err == nil {
			live["leak:0"] = map[string]any{"water": !v != m.LeakInv}
		}
	}
	if m.ACS { // ADS1115-Kanal; über den Teiler 10 kΩ/20 kΩ (× 2/3)
		if mv, err := readADS(a.hw, m.ACSPin); err == nil {
			zero, sens := m.ACSZero, m.ACSSens
			if zero <= 0 {
				zero = 1667
			}
			if sens <= 0 {
				sens = 185
			}
			live["acs712:0"] = map[string]any{"current": round(float64(mv-zero)*1.5/float64(sens), 2), "raw_mv": mv}
		}
	}
	if m.MQ {
		if mv, err := readADS(a.hw, m.MQPin); err == nil {
			live["mq:0"] = map[string]any{"gas": math.Round(math.Max(0, math.Min(100, float64(mv)*100/3300))), "raw_mv": mv}
		}
	}
}
