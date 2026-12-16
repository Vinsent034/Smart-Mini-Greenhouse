# Ravanello Lab v2

Firmware ESP32 per monitorare terreno e aria e irrigare una piccola serra.
I tre file dell'applicazione mantengono soltanto un breve commento sopra ogni
funzione. Le librerie esterne conservano le proprie note e licenze.

## Struttura

```text
src/
├── main.cpp        Controlli della serra e comandi della pompa
├── wifi.h          Connessione Wi-Fi e sincronizzazione dell'ora
└── dati.h          Coda persistente delle misure e invio HTTP
lib/
└── BoundedDHT/     Driver del sensore aria, incluso con licenza MIT
platformio.ini     Configurazione della scheda e della compilazione
```

Il driver è incluso nel repository: la compilazione non dipende da altre
cartelle del progetto precedente. Serve PlatformIO con il supporto ESP32.

## Configurazione locale

Le credenziali reali non sono presenti nella copia da pubblicare. Prima di
usare la scheda, crea `src/credenziali.h` con questo contenuto e inserisci i
valori della tua rete e del tuo server:

```cpp
#pragma once
#define LAB_WIFI_SSID "NOME_DELLA_RETE"
#define LAB_WIFI_PASSWORD "PASSWORD_DELLA_RETE"
#define LAB_API_URL "http://IP_DEL_PC:8080/api/checks"
#define LAB_API_TOKEN "TOKEN_DEL_SERVER_DI_ALMENO_16_CARATTERI"
```

Questo file è escluso da Git tramite `.gitignore`. `wifi.h` resta invece nel
repository perché contiene il codice della connessione. Senza configurazione
locale il firmware compila, ma attende rete e ora e non avvia l'irrigazione.

L'identificativo inviato al server è `ravanello-v2`. Il server HTTP deve
ricevere una POST su `/api/checks`, accettare il token Bearer e confermare il
salvataggio con HTTP 200 o 201. Il server SQLite del progetto Bamboo-monitor
è compatibile e può essere riutilizzato; viene eseguito separatamente sul PC.

## Funzionamento

- Quattro controlli al giorno alle 00:00, 06:00, 12:00 e 18:00 italiane.
- Irrigazione possibile soltanto nei controlli delle 00:00 e delle 12:00.
- Acqua solo con `1800 < ADC < 2000`; a 1800 o meno oppure da 2000 in su non irriga.
- Massimo tre dosi da tre secondi, ognuna seguita da un minuto e una nuova lettura.
- Ventiquattro registrazioni conservate nella memoria NVS finché il server non conferma il salvataggio.
- Tentativi di riconnessione Wi-Fi ogni cinque minuti e recupero della sola scadenza più recente.
- `x` ferma la pompa e conserva la pausa; `a` riabilita l'automatico.

La memoria della versione v2 è `ravlabv2`: alla prima esecuzione non importa
lo storico R9. Dopo la sincronizzazione NTP può recuperare la scadenza attuale;
ai successivi riavvii rispetta quella già eseguita e chiude i controlli interrotti.

## Collegamenti

| Modulo | Collegamento |
| --- | --- |
| Sensore terreno AO | GPIO34; alimentazione 3V3 e GND |
| DHT11 DATA | GPIO27; alimentazione 3V3 e GND |
| Relè IN | GPIO26; polarità HIGH acceso e LOW spento |

Mantieni alimentazione della pompa e contatti del relè secondo il cablaggio
già verificato per il dispositivo.

## Compilazione

Apri questa cartella con Visual Studio Code e PlatformIO, poi seleziona
**Build**. Per installare sulla scheda usa **Upload** e apri il monitor
a **115200 baud**. Dal terminale della cartella:

```bash
pio run
pio run -t upload
pio device monitor
```

## Repository Git

`.gitignore` esclude credenziali locali, file compilati, cache e database.
Per preparare il primo commit:

```bash
git add .
git status
git commit -m "Prima versione Ravanello Lab v2"
```

Il collegamento a GitHub e il push possono essere eseguiti dopo aver creato
la repository remota. In questa cartella non sono stati eseguiti commit o push.

## Libreria del sensore

`BoundedDHT` deriva dalla libreria Adafruit DHT ed è distribuita con la licenza
originale in `lib/BoundedDHT/LICENSE`. Include il limite alle attese di lettura
che evita il precedente blocco del watchdog ESP32. Le note originali della
libreria sono conservate insieme ai sorgenti.
