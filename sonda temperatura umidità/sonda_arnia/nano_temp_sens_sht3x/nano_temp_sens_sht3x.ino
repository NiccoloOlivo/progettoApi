/*
  File:        sonda_arnia_sht3x.ino
  Data:        10/12/2026
  Ora:         --:--  (inserisci l'ora della modifica)
  Autori:      olivo e Claude
  Descrizione: Sonda per arnia su Arduino Nano (o compatibile) con UN sensore
               SHT3x (temperatura e umidita', collegato via I2C). Ogni
               intervallo di tempo legge temperatura e umidita', applica la
               correzione della temperatura (temperatura = bias + fattore *
               temperatura misurata), legge data e ora dal modulo RTC e salva
               una riga CSV sulla microSD (SPI software sui pin D4-D7).

  Formato della riga CSV:
    data_ora,temp_C,umid_pct

  Collegamenti (Arduino Nano):
    SHT3x SDA     -> A4  (stesso bus I2C dell'RTC)
    SHT3x SCL     -> A5  (stesso bus I2C dell'RTC)
    RTC SDA       -> A4
    RTC SCL       -> A5
    microSD MISO  -> D4
    microSD MOSI  -> D5
    microSD SCK   -> D6
    microSD CS    -> D7
    VCC di tutti i moduli -> 5V (o 3.3V se il modulo SHT3x lo richiede),
    GND di tutti i moduli -> GND

  Indirizzi I2C: SHT3x = 0x44 (0x45 se il pin ADDR e' collegato a VCC),
                 RTC DS3231/DS1307 = 0x68. Sono diversi, quindi possono
                 stare sugli stessi due fili senza disturbarsi.

  Librerie da installare (Gestione librerie):
    - Adafruit SHT31 Library (funziona anche con SHT30/SHT35) + Adafruit BusIO
    - RTClib (Adafruit)
    - SdFat (Bill Greiman), versione 2.x

  IMPORTANTE: la SPI software di SdFat va abilitata UNA VOLTA nel file
  SdFatConfig.h della libreria (cartella Documenti\Arduino\libraries\SdFat\src):
  cambiare la riga   #define SPI_DRIVER_SELECT 0   in   #define SPI_DRIVER_SELECT 2

  ATTENZIONE: il formato del CSV e' cambiato (ora ci sono 3 colonne).
  Se sulla microSD esiste ancora un vecchio DATI.CSV, cancellalo o rinominalo
  prima di avviare questo sketch, altrimenti le nuove righe finiscono sotto
  la vecchia intestazione e le colonne non corrispondono.
*/

// Libreria per la comunicazione I2C (serve a SHT3x e RTC, pin A4/A5)
#include <Wire.h>
// Libreria per il modulo orologio RTC
#include <RTClib.h>
// Libreria per il sensore SHT3x
#include <Adafruit_SHT31.h>
// Libreria per la microSD
#include "SdFat.h"

// ---------------------------------------------------------------
// IMPOSTAZIONI
// ---------------------------------------------------------------

// Indirizzo I2C del sensore SHT3x: 0x44 (predefinito) oppure 0x45
const uint8_t SHT_INDIRIZZO = 0x44;

// Correzione temperatura: temperatura = BIAS + FATTORE * misurata
// (con 0.0 e 1.0 la temperatura non viene modificata)
const float TEMP_BIAS = 0.0;
const float TEMP_FATTORE = 1.0;

// Intervallo tra due misure (millisecondi)
const unsigned long INTERVALLO_MS = 1000UL;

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

// Controllo di sicurezza: se la SPI software non e' stata abilitata in
// SdFatConfig.h, la compilazione si ferma con questo messaggio
#if SPI_DRIVER_SELECT != 2
#error "In SdFat/src/SdFatConfig.h imposta: #define SPI_DRIVER_SELECT 2"
#endif

// Driver SPI software: usa i pin D4-D6 come MISO, MOSI, SCK
SoftSpiDriver<SOFT_MISO_PIN, SOFT_MOSI_PIN, SOFT_SCK_PIN> softSpi;
// Configurazione della SD: pin CS, SPI condivisa, velocita' gestita dal software
#define SD_CONFIG SdSpiConfig(SD_CS_PIN, SHARED_SPI, SD_SCK_MHZ(0), &softSpi)

SdFat32 sd;      // oggetto che rappresenta la scheda SD
File32 file;     // oggetto che rappresenta il file aperto sulla SD

// Oggetto per il sensore SHT3x
Adafruit_SHT31 sht = Adafruit_SHT31();

// Oggetto RTC: tipo diverso a seconda del modulo scelto sopra
#if USA_DS3231
RTC_DS3231 rtc;
#else
RTC_DS1307 rtc;
#endif

bool sdPronta = false;              // true se la SD e' stata inizializzata correttamente
unsigned long ultimaMisura = 0;     // istante (in ms) dell'ultima misura eseguita

// ---------------------------------------------------------------
// FUNZIONI
// ---------------------------------------------------------------

// Dice se l'RTC va impostato (ha perso l'ora, ad esempio con pila scarica)
bool rtcDaImpostare() {
#if USA_DS3231
  return rtc.lostPower();       // il DS3231 sa dire se ha perso l'alimentazione
#else
  return !rtc.isrunning();      // il DS1307 si controlla vedendo se sta contando
#endif
}

// Apre la SD e crea il file con l'intestazione se non esiste
bool avviaSD() {
  // Inizializza la scheda; se fallisce, segnala e riprova alla prossima misura
  if (!sd.begin(SD_CONFIG)) {
    Serial.println(F("ERRORE: microSD non trovata (controlla i fili D4-D7 e la scheda)"));
    return false;
  }
  // Se il file non esiste ancora, lo crea e scrive la riga di intestazione
  if (!sd.exists(NOME_FILE)) {
    if (!file.open(NOME_FILE, O_WRONLY | O_CREAT)) {
      Serial.println(F("ERRORE: impossibile creare il file"));
      return false;
    }
    // Intestazione con le 3 colonne: data/ora, temperatura, umidita'
    file.println(F("data_ora,temp_C,umid_pct"));
    file.close();
  }
  Serial.println(F("microSD OK"));
  return true;
}

// Scrive una riga di dati sulla SD (apre e chiude il file ogni volta
// per non perdere dati se l'alimentazione si interrompe)
bool scriviRiga(const char* dataOra, float temperatura, float umidita) {
  // Apre il file in aggiunta (append) in fondo al contenuto esistente
  if (!file.open(NOME_FILE, O_WRONLY | O_CREAT | O_APPEND)) {
    return false;
  }
  file.print(dataOra);          // colonna 1: data e ora
  file.print(',');
  file.print(temperatura, 1);   // colonna 2: temperatura corretta (1 decimale)
  file.print(',');
  file.print(umidita, 1);       // colonna 3: umidita' relativa (1 decimale)
  file.println();               // fine riga
  file.close();                 // chiude per salvare davvero i dati
  return true;
}

// ---------------------------------------------------------------
// SETUP
// ---------------------------------------------------------------

void setup() {
  // Avvia la porta seriale per i messaggi sul monitor seriale (9600 baud)
  Serial.begin(9600);
  Serial.println(F("Sonda arnia - avvio (sensore SHT3x)"));

  // Avvia il bus I2C (usato sia dall'SHT3x sia dall'RTC)
  Wire.begin();
#if defined(WIRE_HAS_TIMEOUT)
  // Timeout sul bus I2C (3000 microsecondi): se SDA o SCL restano bloccati
  // (filo staccato o in corto) la comunicazione si interrompe con un errore
  // invece di bloccare per sempre tutto lo sketch.
  Wire.setWireTimeout(3000, true);
#endif

  // Avvia il sensore SHT3x all'indirizzo impostato
  if (!sht.begin(SHT_INDIRIZZO)) {
    Serial.println(F("ERRORE: SHT3x non trovato (controlla SDA su A4, SCL su A5 e l'indirizzo)"));
  } else {
    Serial.println(F("SHT3x OK"));
  }

  // Avvia l'RTC e lo imposta se ha perso l'ora
  if (!rtc.begin()) {
    Serial.println(F("ERRORE: RTC non trovato (controlla SDA su A4 e SCL su A5)"));
  } else if (FORZA_IMPOSTA_ORA || rtcDaImpostare()) {
    // Imposta l'RTC all'ora in cui e' stato compilato lo sketch
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    Serial.println(F("RTC impostato all'ora di compilazione"));
  }

  // Prova subito ad avviare la microSD
  sdPronta = avviaSD();
}

// ---------------------------------------------------------------
// LOOP
// ---------------------------------------------------------------

void loop() {
  // Se non e' ancora passato l'intervallo dall'ultima misura, esce e ripassa dopo.
  // (ultimaMisura != 0 permette di fare la primissima misura subito all'avvio)
  unsigned long adesso = millis();
  if (adesso - ultimaMisura < INTERVALLO_MS && ultimaMisura != 0) {
    return;
  }
  ultimaMisura = adesso;
  if (ultimaMisura == 0) ultimaMisura = 1;   // evita che 0 venga scambiato per "mai misurato"

  // PASSO 1 - Legge temperatura (gradi C) e umidita' (%) dall'SHT3x
  float tempMis = sht.readTemperature();
  float umidita = sht.readHumidity();

  // Se la libreria non riesce a leggere restituisce NAN ("not a number"):
  // in quel caso salta il giro per non scrivere "nan" nel CSV
  if (isnan(tempMis) || isnan(umidita)) {
    Serial.println(F("ERRORE: lettura SHT3x non riuscita"));
    return;
  }

  // PASSO 2 - Applica la correzione alla temperatura
  float temperatura = TEMP_BIAS + TEMP_FATTORE * tempMis;

  // PASSO 3 - Legge data e ora dall'RTC e le trasforma in testo "AAAA-MM-GG HH:MM:SS"
  DateTime ora = rtc.now();
  char dataOra[20];
  snprintf(dataOra, sizeof(dataOra), "%04u-%02u-%02u %02u:%02u:%02u",
           ora.year(), ora.month(), ora.day(), ora.hour(), ora.minute(), ora.second());

  // PASSO 4 - Stampa tutto sul monitor seriale
  Serial.print(dataOra);
  Serial.print(F("  T="));
  Serial.print(temperatura, 1);
  Serial.print(F(" C (misurata "));
  Serial.print(tempMis, 1);
  Serial.print(F(")  U="));
  Serial.print(umidita, 1);
  Serial.println(F(" %"));

  // PASSO 5 - Se la SD non era pronta (ad esempio scheda tolta), riprova a inizializzarla
  if (!sdPronta) {
    sdPronta = avviaSD();
  }
  // Salva la riga; se la scrittura fallisce, segna la SD come non pronta
  // cosi' al giro successivo viene reinizializzata
  if (sdPronta && !scriviRiga(dataOra, temperatura, umidita)) {
    Serial.println(F("ERRORE: scrittura su SD non riuscita"));
    sdPronta = false;
  }
}
