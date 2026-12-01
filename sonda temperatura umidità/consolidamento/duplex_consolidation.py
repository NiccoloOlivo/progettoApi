"""
Titolo: Consolidamento duplex dei dati della sonda
Autori: Niccolò Olivo e Copilot
Data: 24/11/2026
Descrizione: Seleziona e carica due file CSV come sorgenti per il consolidamento duplex.
"""

# ============================== IMPORTAZIONI ==============================

from pathlib import Path
import tkinter as tk
from tkinter import filedialog

import pandas as pd


# ============================== CONFIGURAZIONE =============================

NUMERO_SORGENTI = 2
TIPO_FILE = ("File CSV", "*.csv *.CSV")


# ========================== SELEZIONE DEI DATI =============================

def seleziona_file_sorgente() -> tuple[Path, Path]:
    """Seleziona i due file CSV da usare come sorgenti del consolidamento."""
    root = tk.Tk()
    root.withdraw()
    root.attributes("-topmost", True)
    try:
        selezionati = filedialog.askopenfilenames(
            title="Seleziona i due file CSV da consolidare",
            filetypes=[TIPO_FILE, ("Tutti i file", "*.*")],
        )
    finally:
        root.destroy()

    if not selezionati:
        raise SystemExit("Selezione annullata: scegli due file CSV per continuare.")
    if len(selezionati) != NUMERO_SORGENTI:
        raise SystemExit("Per il consolidamento duplex devi selezionare esattamente due file.")

    percorsi = tuple(Path(percorso) for percorso in selezionati)
    for percorso in percorsi:
        if percorso.suffix.lower() != ".csv":
            raise SystemExit(f"Il file selezionato non è un CSV: {percorso}")
        if not percorso.is_file():
            raise SystemExit(f"File non trovato: {percorso}")

    if percorsi[0].resolve() == percorsi[1].resolve():
        raise SystemExit("Seleziona due file diversi.")

    return percorsi[0], percorsi[1]


# ============================ CARICAMENTO DATI =============================

def carica_dati(
    percorsi: tuple[Path, Path],
) -> tuple[pd.DataFrame, pd.DataFrame]:
    """Carica i due CSV selezionati, mantenendoli separati per il consolidamento."""
    primo = pd.read_csv(percorsi[0])
    secondo = pd.read_csv(percorsi[1])
    return primo, secondo


# =========================== VERIFICA DEL CARICAMENTO =======================

def verifica_dati_caricati(
    percorsi: tuple[Path, Path],
    dati: tuple[pd.DataFrame, pd.DataFrame],
) -> None:
    """Interrompe l'esecuzione se uno dei CSV non contiene dati utilizzabili."""
    for percorso, dataframe in zip(percorsi, dati):
        if dataframe.empty or dataframe.dropna(how="all").empty:
            raise SystemExit(f"Il file è stato letto ma non contiene dati: {percorso}")
        print(
            f"Caricamento verificato: {percorso.name} "
            f"({len(dataframe)} righe, {len(dataframe.columns)} colonne)."
        )


# ================================ AVVIO ====================================

def main() -> None:
    percorsi = seleziona_file_sorgente()
    dati = carica_dati(percorsi)
    verifica_dati_caricati(percorsi, dati)


if __name__ == "__main__":
    main()