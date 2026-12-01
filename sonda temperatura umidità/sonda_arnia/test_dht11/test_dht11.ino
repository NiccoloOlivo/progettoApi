/*
  Test DHT11 + salvataggio su microSD
  Collegamenti DHT11:  S -> pin 7, + -> 5V, - -> GND
  Collegamenti microSD: VCC -> 5V, GND -> GND,
                        MOSI -> 11, MISO -> 12, SCK -> 13, CS -> 10

  Il file LOG.CSV contiene una riga per misura:
    secondi,temp_grezza_C,temp_corretta_C,umidita_pct
  "secondi" = tempo trascorso dall'accensione (senza orologio RTC non c'e' la data).

  Correzione:  T_corretta = BIAS_T + FATTORE_T * T_misurata
*/

#include <SPI.h>
#include <SD.h>
#include <DHT.h>

#define PIN_DHT   2
#define PIN_SD_CS 10

DHT dht(PIN_DHT, DHT11);

// ---------- Parametri (modificali tu) ----------
const float    BIAS_T        = 0.0;       // offset in gradi C
const float    FATTORE_T     = 1.0;       // 1.0 = nessuna correzione
const uint32_t INTERVALLO_MS = 1000UL;   // una misura ogni 10 secondi (per i test)
const char     FILE_LOG[]    = "LOG.CSV";
// -----------------------------------------------

bool sdOk = false;
uint32_t ultimaMisura = 0;

void setup() {
  Serial.begin(9600);
  dht.begin();

  sdOk = SD.begin(PIN_SD_CS);
  Serial.println(sdOk ? F("SD OK") : F("SD NON TROVATA: controlla scheda e collegamenti"));

  if (sdOk && !SD.exists(FILE_LOG)) {
    File f = SD.open(FILE_LOG, FILE_WRITE);
    if (f) {
      f.println(F("secondi,temp_grezza_C,temp_corretta_C,umidita_pct"));
      f.close();
    }
  }

  delay(2000);                              // il DHT11 ha bisogno di un attimo all'avvio
  ultimaMisura = millis() - INTERVALLO_MS;  // fa la prima misura subito
}

void loop() {
  if (millis() - ultimaMisura < INTERVALLO_MS) return;
  ultimaMisura = millis();

  float h = dht.readHumidity();
  float tGrezza = dht.readTemperature();
  if (isnan(h) || isnan(tGrezza)) {
    Serial.println(F("Errore di lettura DHT11"));
    return;
  }
  float tCorretta = BIAS_T + FATTORE_T * tGrezza;

  char tgBuf[10], tcBuf[10], hBuf[10];
  dtostrf(tGrezza, 1, 1, tgBuf);
  dtostrf(tCorretta, 1, 1, tcBuf);
  dtostrf(h, 1, 0, hBuf);

  char riga[48];
  snprintf(riga, sizeof(riga), "%lu,%s,%s,%s", millis() / 1000UL, tgBuf, tcBuf, hBuf);

  Serial.println(riga);

  Serial.print("Temperatura:");
  Serial.print(tCorretta);


  if (sdOk) {
    File f = SD.open(FILE_LOG, FILE_WRITE);
    if (f) {
      f.println(riga);
      f.close();            // chiudere ogni volta evita di perdere dati se manca la corrente
    } else {
      Serial.println(F("Errore scrittura su SD"));
    }
  }
}
