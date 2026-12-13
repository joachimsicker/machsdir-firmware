//go:build !linux

package main

import "errors"

// Außerhalb von Linux gibt es keine Pi-Hardware – `machsdir sensor --serial` (Weiterleitung) geht trotzdem.
type noHW struct{}

var errNoHW = errors.New("nur auf Linux (Raspberry Pi) verfügbar")

func openHW() sensorHW                                               { return noHW{} }
func (noHW) DS18B20() (map[string]float64, error)                    { return nil, errNoHW }
func (noHW) I2C(addr uint16, write []byte, read int) ([]byte, error) { return nil, errNoHW }
func (noHW) GPIOIn(pin int, pullUp bool) (bool, error)               { return false, errNoHW }
func (noHW) Ultrasonic(trig, echo int) (float64, error)              { return 0, errNoHW }
func (noHW) Close()                                                  {}
