"""
Titolo: Plotter dei dati della sonda di temperatura e umidità
Autori: Niccolò Olivo e Copilot
Data: 24/11/2026

Grafico dei dati salvati dalla sonda arnia sulla microSD.

Uso (da PowerShell):
    python plot_dati.py                              -> si apre una finestra per scegliere i file CSV
    python plot_dati.py "D:\\LOG1.CSV" "D:\\LOG2.CSV" -> confronta due file CSV

Il grafico viene salvato come PNG nella cartella dello script, con il nome
dei CSV (es. grafico_LOG1_LOG2.png), quindi non scrive mai sulla scheda SD.

Riconosce due formati:
  - secondi,temp_grezza_C,temp_corretta_C,umidita_pct   (sketch di test)
  - data_ora,temp_C,umidita_pct                         (sketch finale con orologio)
  - data_ora,temp1_C,umid1_pct,temp2_C,umid2_pct       (due sensori)
"""

import sys
from pathlib import Path

import matplotlib.pyplot as plt
import pandas as pd


def scegli_file() -> list[Path]:
    """Usa i file passati da riga di comando oppure apre una finestra di selezione."""
    opzioni = {}
    argomenti = sys.argv[1:]
    if len(argomenti) == 1 and Path(argomenti[0]).is_dir():
        arg = Path(argomenti[0])
        opzioni["initialdir"] = str(arg)   # e' una cartella: la finestra si apre li'
    elif argomenti:
        if len(argomenti) > 2:
            raise SystemExit("Indica al massimo due file CSV.")
        return [Path(argomento) for argomento in argomenti]

    scelti = ()
    try:
        import tkinter as tk
        from tkinter import filedialog

        root = tk.Tk()
        root.withdraw()
        root.attributes("-topmost", True)
        scelti = filedialog.askopenfilenames(
            title="Scegli uno o due file CSV della sonda",
            filetypes=[("File CSV", "*.csv *.CSV"), ("Tutti i file", "*.*")],
            **opzioni,
        )
        root.destroy()
    except Exception:
        pass

    if not scelti:
        raise SystemExit(
            "Nessun file selezionato. Indica uno o due file: "
            'python plot_dati.py "percorso\\LOG1.CSV" "percorso\\LOG2.CSV"'
        )
    if len(scelti) > 2:
        raise SystemExit("Seleziona al massimo due file CSV.")
    return [Path(scelto) for scelto in scelti]


def carica(percorso: Path) -> tuple[pd.DataFrame, str]:
    df = pd.read_csv(percorso)
    df.columns = [c.strip() for c in df.columns]

    if "data_ora" in df.columns:
        df["tempo"] = pd.to_datetime(df["data_ora"], errors="coerce")
        etichetta = "Data e ora"
    elif "secondi" in df.columns:
        df["secondi"] = pd.to_numeric(df["secondi"], errors="coerce")
        df["tempo"] = df["secondi"] / 60.0
        etichetta = "Minuti dall'accensione"
    else:
        raise SystemExit("Nel file non trovo la colonna 'secondi' o 'data_ora'.")

    # I valori "ERR" scritti dallo sketch diventano NaN e vengono saltati nel grafico
    for col in df.columns:
        if col not in ("data_ora", "tempo", "secondi"):
            df[col] = pd.to_numeric(df[col], errors="coerce")

    return df.dropna(subset=["tempo"]), etichetta


def main() -> None:
    percorsi = scegli_file()
    for percorso in percorsi:
        if not percorso.exists():
            raise SystemExit(f"File non trovato: {percorso}")

    dati = []
    for percorso in percorsi:
        df, etichetta_x = carica(percorso)
        if df.empty:
            raise SystemExit(f"Il file non contiene misure da disegnare: {percorso}")
        dati.append((percorso, df, etichetta_x))

    etichette_x = {etichetta for _, _, etichetta in dati}
    if len(etichette_x) > 1:
        raise SystemExit("I file devono usare lo stesso formato temporale per poterli confrontare.")
    etichetta_x = dati[0][2]

    piu_file = len(dati) > 1

    fig, (ax_t, ax_u) = plt.subplots(2, 1, sharex=True, figsize=(10, 7))

    for percorso, df, _ in dati:
        col_temp = [
            c for c in df.columns
            if (
                c.startswith("temp_")
                and "grezza" not in c
                and c not in ("temp_cons_C", "temp_valida")
            )
            or c in ("temp1_C", "temp2_C")
        ]
        col_umid = [
            c for c in df.columns
            if c.startswith("umidita") or c in ("umid1_pct", "umid2_pct")
        ]
        for col in col_temp:
            sensore = {"temp1_C": "Sensore 1", "temp2_C": "Sensore 2"}.get(col, col)
            etichetta = f"{percorso.stem} - {sensore}" if piu_file else sensore
            ax_t.plot(df["tempo"], df[col], marker="o", markersize=3, label=etichetta)
        for col in col_umid:
            sensore = {"umid1_pct": "Sensore 1", "umid2_pct": "Sensore 2"}.get(col, col)
            etichetta = f"{percorso.stem} - {sensore}" if piu_file else sensore
            ax_u.plot(df["tempo"], df[col], marker="o", markersize=3, label=etichetta)

    ax_t.set_ylabel("Temperatura (°C)")
    nomi_file = ", ".join(percorso.name for percorso, _, _ in dati)
    ax_t.set_title(f"Temperatura dei sensori - {nomi_file}")
    ax_t.tick_params(labelbottom=True)    # mostra i valori del tempo anche sotto il grafico delle temperature
    ax_t.grid(True, alpha=0.3)
    if ax_t.lines:
        ax_t.legend()

    ax_u.set_ylabel("Umidità (%)")
    ax_u.set_xlabel(etichetta_x)
    ax_u.set_title("Umidità relativa dei sensori")
    ax_u.grid(True, alpha=0.3)
    if ax_u.lines:
        ax_u.legend()

    if etichetta_x == "Data e ora":
        for ax in (ax_t, ax_u):
            ax.tick_params(axis="x", labelrotation=30)

    fig.tight_layout()

    nomi_csv = "_".join(percorso.stem for percorso, _, _ in dati)
    uscita = Path(__file__).resolve().parent / f"grafico_{nomi_csv}.png"
    fig.savefig(uscita, dpi=150)
    print(f"Grafico salvato in: {uscita}")
    plt.show()


if __name__ == "__main__":
    main()
