#include <Arduino.h>
#include <BoundedDHT.h>
#include "wifi.h"
#include "dati.h"

const int PIN_TERRENO = 34, PIN_RELE = 26, PIN_ARIA = 27;
const int SOGLIA_UMIDA = 1800, SOGLIA_ESCLUSIONE = 2000;
const unsigned MASSIMO_DOSI = 3;
const uint32_t DOSE_MS = 3000, ASSORBIMENTO_MS = 60000;
BoundedDHT sensoreAria(PIN_ARIA, DHT11);
uint32_t ultimoStato = 0, ultimoInvio = 0, attesaInvio = 1000;
bool pompaAccesa = false;

// Comanda il rele' della pompa e memorizza il comando dato.
void pompa(bool accesa) {
  digitalWrite(PIN_RELE, accesa ? HIGH : LOW);
  pompaAccesa = accesa;
}

// Verifica che l'ora sia disponibile e non preceda l'ultimo istante salvato.
bool oraCorretta() { return oraRete() && oraRete() >= archivio.ultimoOrario; }

// Indica se il terreno richiede acqua secondo le soglie impostate.
bool richiedeAcqua(int adc) { return adc > SOGLIA_UMIDA && adc < SOGLIA_ESCLUSIONE; }

// Legge terreno, umidita' dell'aria e temperatura, verificando i valori ricevuti.
void leggiSensori(Misura& m) {
  int somma = 0, minimo = 4095, massimo = 0;
  for (int i = 0; i < 32; i++) {
    int valore = analogRead(PIN_TERRENO);
    somma += valore;
    if (valore < minimo) minimo = valore;
    if (valore > massimo) massimo = valore;
    delayMicroseconds(250);
  }
  int media = (somma + 16) / 32;

  m.terrenoFinale = media >= 16 && media <= 4079 && massimo - minimo <= 300 ? media : -1;
  m.umiditaAria = sensoreAria.readHumidity();
  m.temperatura = sensoreAria.readTemperature();

  if (!std::isfinite(m.umiditaAria) || m.umiditaAria < 0 || m.umiditaAria > 100) m.umiditaAria = NAN;

  if (!std::isfinite(m.temperatura) || m.temperatura < -40 || m.temperatura > 80) m.temperatura = NAN;
}

// Calcola l'ultima scadenza prevista tra le 00, 06, 12 e 18.
uint32_t fasciaAttuale(time_t adesso) {
  struct tm locale;

  if (!adesso || !localtime_r(&adesso, &locale)) return 0;
  locale.tm_hour = (locale.tm_hour / 6) * 6;
  locale.tm_min = locale.tm_sec = 0;
  locale.tm_isdst = -1;
  return static_cast<uint32_t>(mktime(&locale));
}

// Verifica se la scadenza consente irrigazione: mezzanotte o mezzogiorno.
bool orarioAcqua(uint32_t previsto) {
  time_t istante = previsto;
  struct tm locale;

  return localtime_r(&istante, &locale) && (locale.tm_hour == 0 || locale.tm_hour == 12);
}

// Attende il tempo richiesto gestendo lo stop, l'orologio e la rete a pompa spenta.
bool aspetta(uint32_t durata) {
  uint32_t inizio = millis();
  while (millis() - inizio < durata) {

    if (!pompaAccesa) aggiornaWifi();

    while (Serial.available()) {
      char comando = Serial.read();

      if (comando == 'x' || comando == 'X') {
        pompa(false);
        archivio.pausa = true;
      }
    }

    if (archivio.pausa || !oraCorretta()) { pompa(false); return false; }
    delay(2);
  }
  return true;
}

// Completa la registrazione con orario ed esito e la salva nella memoria della scheda.
void concludi(Misura& m, const char* esito) {

  if (!oraCorretta()) { salvaDati(); return; }
  m.concluso = static_cast<uint32_t>(oraRete());
  std::strcpy(m.esito, esito);
  salvaDati();
  Serial.printf("Controllo concluso: ADC %d -> %d, dosi %u, %s.\n",
                m.terrenoIniziale, m.terrenoFinale, m.dosi, m.esito);
}

// Esegue un controllo dei sensori e, quando consentito, fino a tre dosi d'acqua.
void controllaSerra(uint32_t previsto) {

  if (archivio.numero == POSTI_DISPONIBILI) return;
  Misura nuova;
  leggiSensori(nuova);

  if (!oraCorretta() || WiFi.status() != WL_CONNECTED || previsto != fasciaAttuale(oraRete())) return;
  nuova.previsto = previsto;
  nuova.eseguito = static_cast<uint32_t>(oraRete());
  nuova.terrenoIniziale = nuova.terrenoFinale;
  unsigned indice = archivio.numero++;
  archivio.misure[indice] = nuova;
  archivio.ultimaFascia = previsto;

  if (!salvaDati()) return;
  Misura& m = archivio.misure[indice];

  while (orarioAcqua(previsto) && richiedeAcqua(m.terrenoFinale) && m.dosi < MASSIMO_DOSI) {

    if (!aspetta(1)) break;
    m.dosi++;

    if (!m.primaDose) m.primaDose = static_cast<uint32_t>(oraRete());

    if (!salvaDati()) return;
    Serial.printf("Dose %u: pompa 3 secondi, poi un minuto di assorbimento.\n", m.dosi);

    if (!oraCorretta()) break;
    pompa(true);
    bool doseTerminata = aspetta(DOSE_MS);
    pompa(false);

    if (!doseTerminata || !aspetta(ASSORBIMENTO_MS)) break;
    leggiSensori(m);
  }
  pompa(false);

  if (archivio.pausa || !oraCorretta()) {
    leggiSensori(m);
    concludi(m, "paused");

  } else if (m.terrenoFinale < 0) {
    archivio.blocco = true;
    concludi(m, "soil_sensor_error");

  } else if (m.terrenoFinale >= SOGLIA_ESCLUSIONE) concludi(m, "outside_watering_range");

  else if (m.dosi == MASSIMO_DOSI && richiedeAcqua(m.terrenoFinale)) concludi(m, "dose_limit");

  else concludi(m, "completed");
}

// Prepara pin, sensori, memoria persistente e connessione Wi-Fi all'avvio.
void setup() {
  digitalWrite(PIN_RELE, LOW);
  pinMode(PIN_RELE, OUTPUT);
  pompa(false);
  Serial.begin(115200);
  pinMode(PIN_TERRENO, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_TERRENO, ADC_11db);
  sensoreAria.begin();
  apriDati();

  if (!memoriaValida) Serial.println("Errore memoria: pompa disabilitata. Verificare e riavviare.");
  avviaWifi();

  ultimoStato = millis() - 30000;
  ultimoInvio = millis() - 30000;
  Serial.println("RAVANELLO-LAB V2 | Dati: 00/06/12/18. Acqua: 00/12, ADC tra 1800 e 2000.");
  Serial.println("Comandi: x = stop e pausa; a = abilita. Monitor 115200 baud.");
}

// Gestisce comandi, recupero dei controlli, nuove scadenze, invio dei dati e monitor.
void loop() {
  aggiornaWifi();
  while (Serial.available()) {
    char comando = Serial.read();

    if (comando == 'x' || comando == 'X') { pompa(false); archivio.pausa = true; salvaDati(); }

    if (comando == 'a' || comando == 'A') { archivio.pausa = archivio.blocco = false; salvaDati(); }
  }

  if (!memoriaValida) { pompa(false); delay(50); return; }
  int interrotto = controlloInterrotto();

  if (oraCorretta() && interrotto >= 0) {
    Misura& m = archivio.misure[interrotto];
    leggiSensori(m);
    concludi(m, archivio.pausa ? "paused" : "interrupted");
  }

  uint32_t fascia = oraCorretta() ? fasciaAttuale(oraRete()) : 0;

  if (!archivio.pausa && !archivio.blocco && WiFi.status() == WL_CONNECTED &&
      fascia > archivio.ultimaFascia && archivio.numero < POSTI_DISPONIBILI && controlloInterrotto() < 0)
    controllaSerra(fascia);

  if (millis() - ultimoInvio >= attesaInvio) {
    ultimoInvio = millis();

    attesaInvio = inviaDati() ? 1000 : 30000;
  }

  if (millis() - ultimoStato >= 30000) {
    ultimoStato = millis();
    Misura attuale; leggiSensori(attuale);

    Serial.printf("Wi-Fi: %s | Ora: %s | ADC: %d | Aria: %.1f %%RH, %.1f C | Coda: %u/24 | %s\n",
      WiFi.status() == WL_CONNECTED ? "OK" : "attesa", oraCorretta() ? "OK" : "attendo NTP",
      attuale.terrenoFinale, attuale.umiditaAria, attuale.temperatura, archivio.numero,
      archivio.pausa || archivio.blocco ? "PAUSA/BLOCCO" : "AUTO");
  }
  delay(10);
}
