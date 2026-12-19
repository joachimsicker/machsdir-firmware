// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// MQTT-Selbstdiagnose (1.18.6). Eigene Datei, weil Arduino für Funktionen im Sketch Prototypen ganz oben erzeugt –
// mit dem eigenen Typ MqDiag in der Signatur bräche das Kompilieren ab („MqDiag was not declared“).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// MQTT-Selbstdiagnose (1.18.6): seit wann verbunden, Abbrüche seit dem Start, letzter Fehler (PubSubClient-Status) und wann.
// Geht mit jedem Bericht an machsdir.io („mqd“) und in die Weboberfläche – damit sieht man, warum Befehle mal per HTTP kamen.
struct MqDiag {
  uint32_t since = 0;   // millis() beim Verbinden (0 = getrennt)
  uint16_t drops = 0;   // Abbrüche einer bestehenden Verbindung
  uint16_t fails = 0;   // fehlgeschlagene Anmeldungen
  int err = 0;          // letzter Fehler (-4 Zeitüberschreitung, -3 getrennt, -2 nicht erreichbar, 4/5 Anmeldung abgelehnt …)
  uint32_t errAt = 0;   // millis() des letzten Fehlers
  bool was = false;
};
static MqDiag mqD, mq2D;
static uint32_t actFastUntil = 0;  // nach einem Abbruch: Befehle 60 s lang alle 2 s per HTTP abholen
// Zustand prüfen; true = Verbindung ist gerade abgebrochen
static bool mqDiagTick(MqDiag& d, bool up, int state) {
  bool drop = false;
  if (up && !d.was) d.since = millis();
  if (!up && d.was) {
    d.since = 0;
    d.drops++;
    d.err = state;
    d.errAt = millis();
    actFastUntil = millis() + 60000;
    drop = true;
  }
  d.was = up;
  return drop;
}
static void mqDiagFail(MqDiag& d, int state) {
  d.fails++;
  d.err = state;
  d.errAt = millis();
  if (!actFastUntil || (int32_t)(millis() - actFastUntil) > 0) actFastUntil = millis() + 60000;
}
static void mqDiagJson(JsonObject o, const MqDiag& d) {
  o["up"] = d.since ? (millis() - d.since) / 1000 : 0;
  o["dr"] = d.drops;
  o["fa"] = d.fails;
  o["e"] = d.err;
  if (d.errAt) o["ea"] = (millis() - d.errAt) / 1000;
}
