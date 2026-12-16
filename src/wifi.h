#pragma once
#include <WiFi.h>
#include <esp_sntp.h>
#include <atomic>
#include <time.h>

#if __has_include("credenziali.h")
#include "credenziali.h"
#endif
#ifndef LAB_WIFI_SSID
#define LAB_WIFI_SSID ""
#endif
#ifndef LAB_WIFI_PASSWORD
#define LAB_WIFI_PASSWORD ""
#endif
#ifndef LAB_API_URL
#define LAB_API_URL ""
#endif
#ifndef LAB_API_TOKEN
#define LAB_API_TOKEN ""
#endif

const char* NOME_WIFI = LAB_WIFI_SSID;
const char* PASSWORD_WIFI = LAB_WIFI_PASSWORD;
const char* INDIRIZZO_DATABASE = LAB_API_URL;
const char* TOKEN_DATABASE = LAB_API_TOKEN;
const char* DISPOSITIVO = "ravanello-v2";

std::atomic<bool> oraSincronizzata(false);
bool reteAvviata = false, eraConnesso = false;
uint32_t ultimoTentativoWifi = 0, ultimoTentativoNtp = 0;
const uint32_t TENTATIVO_RETE_MS = 300000;
const char* FUSO_ITALIANO = "CET-1CEST,M3.5.0,M10.5.0/3";

// Segnala l'arrivo di una risposta dal servizio orario NTP.
void riceviOra(struct timeval*) { oraSincronizzata.store(true); }
// Restituisce l'ora sincronizzata oppure zero se non e' ancora utilizzabile.
time_t oraRete() {
  time_t adesso = time(nullptr);
  return oraSincronizzata.load() && adesso >= 1704067200LL && adesso < 4102444800LL ? adesso : 0;
}

// Configura il fuso italiano e avvia la connessione con le credenziali locali.
void avviaWifi() {
  setenv("TZ", FUSO_ITALIANO, 1);
  tzset();
  if (!NOME_WIFI[0] || !PASSWORD_WIFI[0]) return;
  oraSincronizzata.store(false);
  sntp_set_time_sync_notification_cb(riceviOra);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.begin(NOME_WIFI, PASSWORD_WIFI);
  ultimoTentativoWifi = millis();
  reteAvviata = true;
}

// Gestisce riconnessione Wi-Fi e richieste NTP con tentativi ogni cinque minuti.
void aggiornaWifi() {
  if (!reteAvviata) return;
  if (WiFi.status() == WL_CONNECTED) {
    if (!eraConnesso || (!oraRete() && millis() - ultimoTentativoNtp >= TENTATIVO_RETE_MS)) {
      configTzTime(FUSO_ITALIANO, "pool.ntp.org", "time.nist.gov");
      ultimoTentativoNtp = millis();
    }
    eraConnesso = true;
  } else {
    if (eraConnesso) ultimoTentativoWifi = millis();
    eraConnesso = false;
    if (millis() - ultimoTentativoWifi >= TENTATIVO_RETE_MS) {
      WiFi.reconnect();
      ultimoTentativoWifi = millis();
    }
  }
}
