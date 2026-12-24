/*
  File:        sonda_arnia.ino
  Data:        01/12/2026
  Ora:         --:--  (inserisci l'ora della modifica)
  Autori:      olivo e Claude
  Descrizione: Sonda per arnia su Arduino Nano (o compatibile) con DUE sensori
               DHT11. Ogni intervallo di tempo legge temperatura e umidita'
               da entrambi i sensori, applica a ciascuno la propria correzione
               della temperatura (temperatura = bias + fattore * temperatura
               misurata), calcola la temperatura CONSOLIDATA "duplex" dei due
               sensori e la sua validita', legge data e ora dal modulo RTC e
               salva una riga CSV sulla microSD (SPI software sui pin D4-D7).

  Logica di consolidamento duplex (usa le temperature GIA' CORRETTE):
    - T consolidata = (T1 + T2) / 2
    - T valida      = true  solo se ENTRAMBI i DHT11 hanno risposto
                      E abs(T1 - T2) <= SOGLIA_DIFF_T_C (1.0 C)
    - T valida      = false se un sensore non funziona oppure se i due
                      sensori differiscono di piu' della soglia
    - Se un sensore non funziona la T consolidata non puo' essere calcolata:
      il campo resta vuoto nel CSV e la validita' e' 0.

  Formato della riga CSV:
    data_ora,temp1_C,umid1_pct,temp2_C,umid2_pct,temp_cons_C,temp_valida
    (temp_valida: 1 = valida, 0 = non valida)

  Collegamenti (Arduino Nano):
    DHT11 numero 1 segnale -> D2
    DHT11 numero 2 segnale -> D3
    microSD MISO           -> D4
    microSD MOSI           -> D5
    microSD SCK            -> D6
    microSD CS             -> D7
    RTC SDA                -> A4
    RTC SCL                -> A5
    VCC di tutti i moduli -> 5V, GND di tutti i moduli -> GND

  Librerie da installare (Gestione librerie):
    - DHT sensor library (Adafruit) + Adafruit Unified Sensor
    - RTClib (Adafruit)
    - SdFat (Bill Greiman), versione 2.x

  IMPORTANTE: la SPI software di SdFat va abilitata UNA VOLTA nel file
  SdFatConfig.h della libreria (cartella Documenti\Arduino\libraries\SdFat\src):
  cambiare la riga   #define SPI_DRIVER_SELECT 0   in   #define SPI_DRIVER_SELECT 2

  ATTENZIONE: il formato del CSV e' cambiato (ora ci sono 7 colonne).
  Se sulla microSD esiste ancora un vecchio DATI.CSV, cancellalo o rinominalo
  prima di avviare questo sketch, altrimenti le nuove righe finiscono sotto
  la vecchia intestazione e le colonne non corrispondono.
*/

// Libreria per la comunicazione I2C (serve all'RTC, pin A4/A5)
#include <Wire.h>
// Libreria per il modulo orologio RTC
#include <RTClib.h>
// Libreria per i sensori DHT (la stessa libreria gestisce piu' sensori)
#include <DHT.h>
// Libreria per la microSD
#include "SdFat.h"

// ---------------------------------------------------------------
// IMPOSTAZIONI
// ---------------------------------------------------------------

// Pin di segnale dei due sensori DHT11
const uint8_t DHT1_PIN = 2;   // sensore numero 1
const uint8_t DHT2_PIN = 3;   // sensore numero 2

// Tipo di sensore (uguale per entrambi): DHT11
#define DHT_TIPO DHT11

// Correzione temperatura del sensore 1: temperatura = BIAS + FATTORE * misurata
const float TEMP1_BIAS = 0.0;
const float TEMP1_FATTORE = 1.0;

// Correzione temperatura del sensore 2 (impostabile separatamente, perche'
// due DHT11 diversi di solito hanno errori diversi)
const float TEMP2_BIAS = 0.0;
const float TEMP2_FATTORE = 1.0;

// Consolidamento duplex: soglia massima di differenza tra le due temperature
// corrette (in gradi C). Se abs(T1 - T2) supera questo valore, la temperatura
// consolidata viene marcata NON VALIDA.
const float SOGLIA_DIFF_T_C = 1.0;

// Intervallo tra due misure (millisecondi): 5 minuti = 5 * 60 secondi * 1000 ms = 300000 ms.
// (UL = "unsigned long": serve perche' 300000 e' troppo grande per un numero int normale.)
// Il DHT11 non va letto piu' di 1 volta al secondo: con 5 minuti siamo ampiamente nei limiti.
// Il tempo e' lo stesso per entrambi i sensori, che vengono letti uno dopo l'altro.
const unsigned long INTERVALLO_MS = 5UL * 60UL * 1000UL;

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

// Un oggetto DHT per ciascun sensore: ognuno sa su quale pin leggere
DHT dht1(DHT1_PIN, DHT_TIPO);
DHT dht2(DHT2_PIN, DHT_TIPO);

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

// Legge UN sensore DHT e applica la correzione alla temperatura.
//   sensore  : l'oggetto DHT da leggere (dht1 o dht2)
//   bias     : termine costante della correzione
//   fattore  : fattore moltiplicativo della correzione
//   tempCorr : (uscita) temperatura corretta
//   tempMis  : (uscita) temperatura misurata, prima della correzione
//   umidita  : (uscita) umidita' relativa in %
// Restituisce true se la lettura e' valida, false se il sensore non ha risposto.
bool leggiSensore(DHT &sensore, float bias, float fattore,
                  float &tempCorr, float &tempMis, float &umidita) {
  umidita = sensore.readHumidity();        // lettura umidita'
  tempMis = sensore.readTemperature();     // lettura temperatura (in gradi C)

  // isnan = "not a number": il DHT restituisce questo valore se la lettura fallisce
  if (isnan(umidita) || isnan(tempMis)) {
    return false;
  }

  tempCorr = bias + fattore * tempMis;     // applica la correzione
  return true;
}

// Stampa sul monitor seriale i dati di un sensore (oppure l'errore)
//   numero : 1 o 2, serve solo per riconoscere il sensore nel messaggio
void stampaSensore(uint8_t numero, bool ok, float tempCorr, float tempMis, float umidita) {
  Serial.print(F("  S"));
  Serial.print(numero);
  if (!ok) {
    Serial.print(F(": ERRORE lettura"));
    return;
  }
  Serial.print(F(": T="));
  Serial.print(tempCorr, 1);
  Serial.print(F(" C (misurata "));
  Serial.print(tempMis, 1);
  Serial.print(F(") U="));
  Serial.print(umidita, 1);
  Serial.print(F(" %"));
}

// Consolidamento duplex della temperatura dei due sensori.
//   ok1, t1    : esito e temperatura corretta del sensore 1
//   ok2, t2    : esito e temperatura corretta del sensore 2
//   tCons      : (uscita) temperatura consolidata = media di t1 e t2;
//                vale NAN (= "non disponibile") se manca uno dei due sensori
//   T_validity : (uscita) validita' della temperatura consolidata:
//                  true  = entrambi i sensori funzionano e abs(t1 - t2) <= soglia
//                  false = un sensore non funziona, oppure la differenza supera la soglia
void consolidaTemperatura(bool ok1, float t1, bool ok2, float t2,
                          float &tCons, bool &T_validity) {
  // Se manca anche uno solo dei due sensori non si puo' fare la media:
  // niente valore consolidato (NAN) e validita' = false
  if (!ok1 || !ok2) {
    tCons = NAN;
    T_validity = false;
    return;
  }

  // Da qui in poi sappiamo che ENTRAMBI i sensori hanno risposto.

  // PASSO 1 - Temperatura consolidata: media delle due temperature corrette.
  // Esempio: T1 = 20.0 e T2 = 21.0  ->  tCons = (20.0 + 21.0) / 2 = 20.5
  tCons = (t1 + t2) / 2.0;

  // PASSO 2 - Differenza tra i due sensori, sempre positiva.
  // fabs() toglie il segno: sia T1 - T2 = -1.5 sia +1.5 danno 1.5.
  float differenza = fabs(t1 - t2);

  // PASSO 3 - Validita': confronto della differenza con la soglia (1.0 C).
  //   differenza > soglia  -> i sensori NON concordano -> T_validity = false
  //   differenza <= soglia -> i sensori concordano     -> T_validity = true
  // Esempi: T1 = 20.0, T2 = 20.8 -> differenza 0.8 -> VALIDA
  //         T1 = 20.0, T2 = 21.5 -> differenza 1.5 -> NON VALIDA
  // (in quest'ultimo caso tCons viene comunque salvata,
  //  ma nel CSV la colonna temp_valida vale 0)
  if (differenza > SOGLIA_DIFF_T_C) {
    T_validity = false;   // fuori soglia
  } else {
    T_validity = true;    // dentro soglia
  }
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
    // Intestazione con le 7 colonne: data/ora, 2 coppie temperatura/umidita',
    // temperatura consolidata e sua validita' (1 = valida, 0 = non valida)
    file.println(F("data_ora,temp1_C,umid1_pct,temp2_C,umid2_pct,temp_cons_C,temp_valida"));
    file.close();
  }
  Serial.println(F("microSD OK"));
  return true;
}

// Scrive nel file i due valori di un sensore, ciascuno preceduto da una virgola.
// Se il sensore non ha dato una lettura valida, lascia i due campi VUOTI
// (la riga resta con 5 colonne e Python/Excel leggono "valore mancante").
void scriviCampiSensore(bool ok, float temperatura, float umidita) {
  file.print(',');
  if (ok) file.print(temperatura, 1);   // temperatura solo se valida
  file.print(',');
  if (ok) file.print(umidita, 1);       // umidita' solo se valida
}

// Scrive una riga di dati sulla SD (apre e chiude il file ogni volta
// per non perdere dati se l'alimentazione si interrompe)
bool scriviRiga(const char* dataOra,
                bool ok1, float temp1, float umid1,
                bool ok2, float temp2, float umid2,
                float tCons, bool T_validity) {
  // Apre il file in aggiunta (append) in fondo al contenuto esistente
  if (!file.open(NOME_FILE, O_WRONLY | O_CREAT | O_APPEND)) {
    return false;
  }
  file.print(dataOra);                       // prima colonna: data e ora
  scriviCampiSensore(ok1, temp1, umid1);     // colonne 2 e 3: sensore 1
  scriviCampiSensore(ok2, temp2, umid2);     // colonne 4 e 5: sensore 2
  file.print(',');
  if (!isnan(tCons)) file.print(tCons, 1);   // colonna 6: T consolidata (vuota se NAN, cioe' non disponibile)
  file.print(',');
  file.print(T_validity ? 1 : 0);            // colonna 7: validita' (1 = valida, 0 = non valida)
  file.println();                            // fine riga
  file.close();                              // chiude per salvare davvero i dati
  return true;
}

// ---------------------------------------------------------------
// SETUP
// ---------------------------------------------------------------

void setup() {
  // Avvia la porta seriale per i messaggi sul monitor seriale (9600 baud)
  Serial.begin(9600);
  Serial.println(F("Sonda arnia - avvio (2 sensori DHT11, consolidamento duplex)"));

  // Avvia entrambi i sensori
  dht1.begin();
  dht2.begin();
  Serial.println(F("setup 1/4: DHT11 avviati"));   // DIAGNOSI: se non compare, il blocco e' qui

  // Avvia il bus I2C e l'RTC
  Wire.begin();
#if defined(WIRE_HAS_TIMEOUT)
  // Timeout sul bus I2C (3000 microsecondi): se SDA o SCL restano bloccati
  // (filo staccato o in corto, modulo che non risponde) la comunicazione si
  // interrompe con un errore invece di bloccare per sempre tutto lo sketch.
  // Il secondo parametro 'true' resetta il bus I2C dopo un timeout.
  Wire.setWireTimeout(3000, true);
#endif
  Serial.println(F("setup 2/4: bus I2C avviato"));   // DIAGNOSI
  bool rtcTrovato = rtc.begin();
  Serial.println(F("setup 2b: rtc.begin() terminato"));   // DIAGNOSI: se non compare, si blocca rtc.begin()
  if (!rtcTrovato) {
    Serial.println(F("ERRORE: RTC non trovato (controlla SDA su A4 e SCL su A5)"));
  } else if (FORZA_IMPOSTA_ORA || rtcDaImpostare()) {
    // Imposta l'RTC all'ora in cui e' stato compilato lo sketch
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    Serial.println(F("RTC impostato all'ora di compilazione"));
  }

  Serial.println(F("setup 3/4: RTC controllato"));   // DIAGNOSI
  // Prova subito ad avviare la microSD
  sdPronta = avviaSD();
  Serial.println(F("setup 4/4: fine setup, parte il loop"));   // DIAGNOSI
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

  // Variabili dove finiscono i risultati dei due sensori
  float temp1, tempMis1, umid1;
  float temp2, tempMis2, umid2;

  // Legge i due sensori uno dopo l'altro, ognuno con la sua correzione
  bool ok1 = leggiSensore(dht1, TEMP1_BIAS, TEMP1_FATTORE, temp1, tempMis1, umid1);
  bool ok2 = leggiSensore(dht2, TEMP2_BIAS, TEMP2_FATTORE, temp2, tempMis2, umid2);

  // Se entrambi hanno fallito non c'e' nulla da salvare: segnala e salta il giro.
  // Se ha fallito uno solo, si va avanti e si salva l'altro.
  if (!ok1 && !ok2) {
    Serial.println(F("ERRORE: lettura di entrambi i DHT11 non riuscita"));
    return;
  }

  // Consolidamento duplex: media delle due temperature corrette e sua validita'
  float tCons;            // temperatura consolidata (NAN se non disponibile)
  bool T_validity;        // validita' della temperatura consolidata
  consolidaTemperatura(ok1, temp1, ok2, temp2, tCons, T_validity);

  // Legge data e ora dall'RTC e le trasforma in testo "AAAA-MM-GG HH:MM:SS"
  DateTime ora = rtc.now();
  char dataOra[20];
  snprintf(dataOra, sizeof(dataOra), "%04u-%02u-%02u %02u:%02u:%02u",
           ora.year(), ora.month(), ora.day(), ora.hour(), ora.minute(), ora.second());

  // Stampa tutto sul monitor seriale (una riga con data/ora + i due sensori)
  Serial.print(dataOra);
  stampaSensore(1, ok1, temp1, tempMis1, umid1);
  stampaSensore(2, ok2, temp2, tempMis2, umid2);
  // Temperatura consolidata e sua validita'
  Serial.print(F("  Tcons="));
  if (!isnan(tCons)) {
    Serial.print(tCons, 1);
    Serial.print(F(" C"));
  } else {
    Serial.print(F("n.d."));        // non disponibile: manca un sensore
  }
  // Validita' della temperatura consolidata, scritta come True / False
  Serial.print(F("  T Validity="));
  Serial.print(T_validity ? F("True") : F("False"));
  Serial.println();

  // Se la SD non era pronta (ad esempio scheda tolta), riprova a inizializzarla
  if (!sdPronta) {
    sdPronta = avviaSD();
  }
  // Salva la riga; se la scrittura fallisce, segna la SD come non pronta
  // cosi' al giro successivo viene reinizializzata
  if (sdPronta && !scriviRiga(dataOra, ok1, temp1, umid1, ok2, temp2, umid2,
                                    tCons, T_validity)) {
    Serial.println(F("ERRORE: scrittura su SD non riuscita"));
    sdPronta = false;
  }
}