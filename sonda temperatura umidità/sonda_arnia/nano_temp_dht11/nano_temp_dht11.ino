/*
  File:        sonda_arnia.ino
  Data:        26/11/2026
  Ora:         20:43
  Autori:      olivo e Claude
  Descrizione: Sonda per arnia su Arduino Nano (o compatibile).
               Ogni intervallo di tempo legge temperatura e umidita'
               dal sensore DHT11, applica la correzione della temperatura
               (temperatura = bias + fattore * temperatura misurata),
               legge data e ora dal modulo RTC e salva una riga CSV
               sulla microSD (SPI software sui pin D4-D7).

  Collegamenti (Arduino Nano):
    DHT11 segnale  -> D2
    microSD MISO   -> D4
    microSD MOSI   -> D5
    microSD SCK    -> D6
    microSD CS     -> D7
    RTC SDA        -> A4
    RTC SCL        -> A5
    VCC di tutti i moduli -> 5V, GND di tutti i moduli -> GND

  Librerie da installare (Gestione librerie):
    - DHT sensor library (Adafruit) + Adafruit Unified Sensor
    - RTClib (Adafruit)
    - SdFat (Bill Greiman), versione 2.x

  IMPORTANTE: la SPI software di SdFat va abilitata UNA VOLTA nel file
  SdFatConfig.h della libreria (cartella Documenti\Arduino\libraries\SdFat\src):
  cambiare la riga   #define SPI_DRIVER_SELECT 0   in   #define SPI_DRIVER_SELECT 2
*/

#include <Wire.h>
#include <RTClib.h>
#include <DHT.h>
#include "SdFat.h"

// ---------------------------------------------------------------
// IMPOSTAZIONI
// ---------------------------------------------------------------

// Sensore DHT11
const uint8_t DHT_PIN = 2;
#define DHT_TIPO DHT11

// Correzione temperatura: temperatura = TEMP_BIAS + TEMP_FATTORE * misurata
const float TEMP_BIAS = 0.0;
const float TEMP_FATTORE = 1.0;

// Intervallo tra due misure (millisecondi). Il DHT11 non va letto piu' di 1 volta al secondo.
const unsigned long INTERVALLO_MS = 60000UL;

// Modulo RTC: 1 = DS3231, 0 = DS1307
#define USA_DS3231 1

// Se messo a 1, a ogni avvio l'RTC viene impostato all'ora di compilazione.
// Normalmente lasciare 0: l'ora viene impostata solo se l'RTC l'ha persa.
#define FORZA_IMPOSTA_ORA 0

// microSD: pin SPI software
const uint8_t SOFT_MISO_PIN = 4;
const uint8_t SOFT_MOSI_PIN = 5;
const uint8_t SOFT_SCK_PIN = 6;
const uint8_t SD_CS_PIN = 7;

// Nome del file sulla scheda (formato 8.3)
const char NOME_FILE[] = "DATI.CSV";

// ---------------------------------------------------------------
// OGGETTI
// ---------------------------------------------------------------

#if SPI_DRIVER_SELECT != 2
#error "In SdFat/src/SdFatConfig.h imposta: #define SPI_DRIVER_SELECT 2"
#endif

SoftSpiDriver<SOFT_MISO_PIN, SOFT_MOSI_PIN, SOFT_SCK_PIN> softSpi;
#define SD_CONFIG SdSpiConfig(SD_CS_PIN, SHARED_SPI, SD_SCK_MHZ(0), &softSpi)

SdFat32 sd;
File32 file;

DHT dht(DHT_PIN, DHT_TIPO);

#if USA_DS3231
RTC_DS3231 rtc;
#else
RTC_DS1307 rtc;
#endif

bool sdPronta = false;
unsigned long ultimaMisura = 0;

// ---------------------------------------------------------------
// FUNZIONI
// ---------------------------------------------------------------

bool rtcDaImpostare() {
#if USA_DS3231
  return rtc.lostPower();
#else
  return !rtc.isrunning();
#endif
}

// Apre la SD e crea il file con l'intestazione se non esiste
bool avviaSD() {
  if (!sd.begin(SD_CONFIG)) {
    Serial.println(F("ERRORE: microSD non trovata (controlla i fili D4-D7 e la scheda)"));
    return false;
  }
  if (!sd.exists(NOME_FILE)) {
    if (!file.open(NOME_FILE, O_WRONLY | O_CREAT)) {
      Serial.println(F("ERRORE: impossibile creare il file"));
      return false;
    }
    file.println(F("data_ora,temperatura_C,umidita_pct"));
    file.close();
  }
  Serial.println(F("microSD OK"));
  return true;
}

// Scrive una riga di dati sulla SD (apre e chiude il file ogni volta
// per non perdere dati se l'alimentazione si interrompe)
bool scriviRiga(const char* dataOra, float temperatura, float umidita) {
  if (!file.open(NOME_FILE, O_WRONLY | O_CREAT | O_APPEND)) {
    return false;
  }
  file.print(dataOra);
  file.print(',');
  file.print(temperatura, 1);
  file.print(',');
  file.println(umidita, 1);
  file.close();
  return true;
}

// ---------------------------------------------------------------
// SETUP
// ---------------------------------------------------------------

void setup() {
  Serial.begin(9600);
  Serial.println(F("Sonda arnia - avvio"));

  dht.begin();

  Wire.begin();
  if (!rtc.begin()) {
    Serial.println(F("ERRORE: RTC non trovato (controlla SDA su A4 e SCL su A5)"));
  } else if (FORZA_IMPOSTA_ORA || rtcDaImpostare()) {
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    Serial.println(F("RTC impostato all'ora di compilazione"));
  }

  sdPronta = avviaSD();
}

// ---------------------------------------------------------------
// LOOP
// ---------------------------------------------------------------

void loop() {
  unsigned long adesso = millis();
  if (adesso - ultimaMisura < INTERVALLO_MS && ultimaMisura != 0) {
    return;
  }
  ultimaMisura = adesso;
  if (ultimaMisura == 0) ultimaMisura = 1;

  float umidita = dht.readHumidity();
  float tempMisurata = dht.readTemperature();

  if (isnan(umidita) || isnan(tempMisurata)) {
    Serial.println(F("ERRORE: lettura DHT11 non riuscita"));
    return;
  }

  float temperatura = TEMP_BIAS + TEMP_FATTORE * tempMisurata;

  DateTime ora = rtc.now();
  char dataOra[20];
  snprintf(dataOra, sizeof(dataOra), "%04u-%02u-%02u %02u:%02u:%02u",
           ora.year(), ora.month(), ora.day(), ora.hour(), ora.minute(), ora.second());

  Serial.print(dataOra);
  Serial.print(F("  T="));
  Serial.print(temperatura, 1);
  Serial.print(F(" C  (misurata "));
  Serial.print(tempMisurata, 1);
  Serial.print(F(")  U="));
  Serial.print(umidita, 1);
  Serial.println(F(" %"));

  if (!sdPronta) {
    sdPronta = avviaSD();
  }
  if (sdPronta && !scriviRiga(dataOra, temperatura, umidita)) {
    Serial.println(F("ERRORE: scrittura su SD non riuscita"));
    sdPronta = false;
  }
}