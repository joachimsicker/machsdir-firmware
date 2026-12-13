//go:build !linux

package main

import (
	"fmt"
	"runtime"
)

func openSerial(path string, baud, dataBits, stopBits int, parity string) (serialConn, error) {
	return nil, fmt.Errorf("serielle Geräte gibt es in machsdir bridge nur unter Linux (hier: %s) – nimm die Gerätebrücke im Browser", runtime.GOOS)
}
