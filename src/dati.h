#pragma once
#include <Preferences.h>
#include <HTTPClient.h>
#include <cmath>
#include <cstring>
#include "wifi.h"

struct Misura {
  uint32_t previsto = 0, eseguito = 0, concluso = 0, primaDose = 0;
  int terrenoIniziale = -1, terrenoFinale = -1;
  float umiditaAria = NAN, temperatura = NAN;
  unsigned dosi = 0;
  char esito[24] = "active";
};

const unsigned POSTI_DISPONIBILI = 24;
struct Archivio {
  uint32_t versione = 2, ultimaFascia = 0, ultimoOrario = 0;
  unsigned numero = 0;
  bool pausa = false, blocco = false;
  Misura misure[POSTI_DISPONIBILI];
};
Archivio archivio;
Preferences memoria;
bool memoriaValida = true;

// Conserva nella memoria NVS la coda delle misure e le impostazioni del programma.
bool salvaDati() {
  if (!memoriaValida) return false;
  if (oraRete() > archivio.ultimoOrario) archivio.ultimoOrario = oraRete();
  memoriaValida = memoria.putBytes("dati", &archivio, sizeof(archivio)) == sizeof(archivio);
  return memoriaValida;
}

// Apre la memoria della v2 e recupera l'archivio verificandone il formato.
void apriDati() {
  memoriaValida = memoria.begin("ravlabv2", false);
  if (!memoriaValida) return;
  size_t dimensione = memoria.getBytesLength("dati");
  if (dimensione == 0) { salvaDati(); return; }
  memoriaValida = dimensione == sizeof(archivio) &&
    memoria.getBytes("dati", &archivio, sizeof(archivio)) == sizeof(archivio) &&
    archivio.versione == 2 && archivio.numero <= POSTI_DISPONIBILI;
  if (!memoriaValida) return;
  for (unsigned i = 0; i < archivio.numero; i++) {
    const Misura& m = archivio.misure[i];
    if (m.esito[23] != '\0' || m.dosi > 3 || !m.previsto || m.eseguito < m.previsto)
      memoriaValida = false;
  }
}

// Trova un controllo incompleto da chiudere dopo il ritorno di un'ora valida.
int controlloInterrotto() {
  for (unsigned i = 0; i < archivio.numero; i++)
    if (std::strcmp(archivio.misure[i].esito, "active") == 0) return i;
  return -1;
}

// Converte un numero in testo JSON oppure restituisce null se manca la misura.
String numeroONullo(float valore) {
  return std::isfinite(valore) ? String(valore, 2) : String("null");
}
// Prepara una registrazione nel formato JSON richiesto dal server.
String preparaJson(const Misura& m) {
  String testo = "{\"device_id\":\"";
  testo += DISPOSITIVO;
  testo += "\",\"scheduled_at\":"; testo += String(m.previsto);
  testo += ",\"checked_at\":"; testo += String(m.eseguito);
  testo += ",\"completed_at\":"; testo += String(m.concluso);
  testo += ",\"first_activation_at\":"; testo += m.primaDose ? String(m.primaDose) : String("null");
  testo += ",\"soil_initial\":"; testo += m.terrenoIniziale < 0 ? String("null") : String(m.terrenoIniziale);
  testo += ",\"soil_final\":"; testo += m.terrenoFinale < 0 ? String("null") : String(m.terrenoFinale);
  testo += ",\"air_humidity\":"; testo += numeroONullo(m.umiditaAria);
  testo += ",\"air_temperature\":"; testo += numeroONullo(m.temperatura);
  testo += ",\"watering_count\":"; testo += String(m.dosi);
  testo += ",\"status\":\""; testo += m.esito; testo += "\"}";
  return testo;
}

// Invia il record piu' vecchio e libera il posto solo dopo la conferma del server.
bool inviaDati() {
  if (!memoriaValida || !archivio.numero || WiFi.status() != WL_CONNECTED ||
      !INDIRIZZO_DATABASE[0] || !TOKEN_DATABASE[0]) return false;
  const Misura& m = archivio.misure[0];
  if (std::strcmp(m.esito, "active") == 0) return false;
  WiFiClient connessione;
  HTTPClient richiesta;
  richiesta.setConnectTimeout(1500);
  richiesta.setTimeout(1500);
  if (!richiesta.begin(connessione, INDIRIZZO_DATABASE)) return false;
  richiesta.addHeader("Content-Type", "application/json");
  String autorizzazione = "Bearer "; autorizzazione += TOKEN_DATABASE;
  richiesta.addHeader("Authorization", autorizzazione);
  int risposta = richiesta.POST(preparaJson(m));
  richiesta.end();
  if (risposta != 200 && risposta != 201) return false;

  for (unsigned i = 1; i < archivio.numero; i++) archivio.misure[i - 1] = archivio.misure[i];
  archivio.numero--;
  return salvaDati();
}
