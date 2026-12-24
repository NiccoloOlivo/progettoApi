SONDA PER ARNIA - TEMPERATURA E UMIDITA'
========================================

Progetto per misurare temperatura e umidita' all'interno di un'arnia con
Arduino, salvare le misure su microSD (formato CSV) e analizzarle sul PC
con Python.


1. STRUTTURA DELLA CARTELLA
---------------------------

sonda temperatura umidità/
|-- readme.txt                        questo file
|-- sonda_arnia/
|   |-- nano_temp_dht11/
|   |   `-- nano_temp_dht11.ino       sketch principale (Nano, DHT11, RTC, microSD)
|   `-- test_dht11/
|       `-- test_dht11.ino            sketch di prova (DHT11 e microSD, senza orologio)
|-- plotter/
|   |-- plot_dati.py                  grafici di temperatura e umidita'
|   `-- laucher da powershel.txt      comando di esempio per PowerShell
|-- consolidamento/
|   `-- duplex_consolidation.py       caricamento di due CSV (consolidamento da sviluppare)
`-- dati/
    |-- .gitignore                    esclude LOG.CSV dal repository
    `-- Scarica LOG_SONDA_2_FITTIZIO.CSV   dati fittizi di esempio


2. SKETCH PRINCIPALE: nano_temp_dht11.ino
-----------------------------------------

Scheda: Arduino Nano o compatibile.

Funzionamento:
- legge il DHT11 ogni 60 secondi (INTERVALLO_MS);
- corregge la temperatura: TEMP_BIAS + TEMP_FATTORE * misurata
  (valori attuali 0.0 e 1.0, cioe' nessuna correzione);
- legge data e ora dal modulo RTC (DS3231; DS1307 con USA_DS3231 = 0);
- aggiunge una riga a DATI.CSV, aprendo e chiudendo il file ogni volta;
- mostra misure ed errori sul monitor seriale (9600 baud);
- se la microSD non risponde, riprova alla misura successiva.

Collegamenti:
  DHT11 segnale   D2
  microSD MISO    D4
  microSD MOSI    D5
  microSD SCK     D6
  microSD CS      D7
  RTC SDA         A4
  RTC SCL         A5
  VCC e GND       5V e GND

Librerie: DHT sensor library e Adafruit Unified Sensor, RTClib, SdFat 2.x.

Configurazione necessaria: in SdFat/src/SdFatConfig.h impostare
  #define SPI_DRIVER_SELECT 2
altrimenti la compilazione si ferma con un errore.

Orologio: l'RTC viene impostato all'ora di compilazione solo se l'ha persa,
oppure a ogni avvio con FORZA_IMPOSTA_ORA = 1 (poi riportarlo a 0).

Formato di DATI.CSV:
  data_ora,temperatura_C,umidita_pct


3. SKETCH DI PROVA: test_dht11.ino
----------------------------------

Serve a verificare sensore e scheda SD senza orologio.

Collegamenti usati dal codice:
  DHT11 segnale   D2  (il commento iniziale indica 7: e' superato)
  microSD MOSI    11
  microSD MISO    12
  microSD SCK     13
  microSD CS      10

Librerie: SPI, SD, DHT.

Misura ogni secondo (INTERVALLO_MS = 1000; il commento dice 10 secondi)
e scrive in LOG.CSV:
  secondi,temp_grezza_C,temp_corretta_C,umidita_pct
"secondi" e' il tempo trascorso dall'accensione.


4. GRAFICI: plot_dati.py
------------------------

Requisiti: Python 3, pandas, matplotlib
  pip install pandas matplotlib

Uso:
  python plot_dati.py                         finestra di scelta file
  python plot_dati.py "cartella"              finestra aperta in quella cartella
  python plot_dati.py "LOG1.CSV"              un file
  python plot_dati.py "LOG1.CSV" "LOG2.CSV"   confronto tra due file

Produce due grafici (temperatura e umidita') e li salva come PNG nella
cartella dello script (es. grafico_LOG1_LOG2.png). Per confrontare due file
devono avere lo stesso formato temporale.

Limite noto: con i file dello sketch principale (colonna temperatura_C) la
temperatura non viene disegnata, perche' lo script cerca colonne che
iniziano con "temp_". Con i file dello sketch di prova funziona.


5. CONSOLIDAMENTO: duplex_consolidation.py
------------------------------------------

Fa scegliere esattamente due file CSV diversi, li carica con pandas,
controlla che contengano dati e stampa numero di righe e colonne.
Il calcolo di consolidamento non e' ancora presente.

Requisiti: Python 3, pandas, tkinter.


6. DATI
-------

LOG_SONDA_2_FITTIZIO contiene dati inventati per provare gli script, nel
formato dello sketch di prova. Contiene due serie di seguito: la prima con
una misura al secondo (da 2 a 203 s), la seconda ripartendo da 2 s con una
misura ogni 15 minuti. In un grafico le due serie risultano sovrapposte
nella parte iniziale.

Il file LOG.CSV reale non viene salvato nel repository (.gitignore).