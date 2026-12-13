//go:build !linux

package main

import (
	"fmt"
	"runtime"
)

func startBLE(dev int) (*bleScanner, error) {
	return nil, fmt.Errorf("Bluetooth LE gibt es in machsdir scan nur unter Linux (hier: %s) – nimm einen ESP32 oder Raspberry Pi", runtime.GOOS)
}
