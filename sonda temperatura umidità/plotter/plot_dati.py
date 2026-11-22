"""
Grafico dei dati salvati dalla sonda arnia sulla microSD.

Uso (da PowerShell):
    python plot_dati.py                    -> si apre una finestra per scegliere il file CSV
    python plot_dati.py "D:\\LOG.CSV"       -> usa direttamente il file indicato

Il grafico viene salvato come PNG nella cartella dello script, con il nome
del CSV (es. grafico_LOG.png), quindi non scrive mai sulla scheda SD.

Riconosce due formati:
  - secondi,temp_grezza_C,temp_corretta_C,umidita_pct   (sketch di test)
  - data_ora,temp_C,umidita_pct                         (sketch finale con orologio)
"""

import sys
from pathlib import Path

import matplotlib.pyplot as plt
import pandas as pd


def scegli_file() -> Path:
    """Usa il file passato da riga di comando; se manca (o e' una cartella) apre una finestra di selezione."""
    opzioni = {}
    if len(sys.argv) > 1:
        arg = Path(sys.argv[1])
        if not arg.is_dir():
            return arg
        opzioni["initialdir"] = str(arg)   # e' una cartella: la finestra si apre li'

    scelto = ""
    try:
        import tkinter as tk
        from tkinter import filedialog

        root = tk.Tk()
        root.withdraw()
        root.attributes("-topmost", True)
        scelto = filedialog.askopenfilename(
            title="Scegli il file CSV della sonda",
            filetypes=[("File CSV", "*.csv *.CSV"), ("Tutti i file", "*.*")],
            **opzioni,
        )
        root.destroy()
    except Exception:
        pass

    if not scelto:
        raise SystemExit("Nessun file selezionato. Indica il file: python plot_dati.py \"percorso\\LOG.CSV\"")
    return Path(scelto)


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
    percorso = scegli_file()
    if not percorso.exists():
        raise SystemExit(f"File non trovato: {percorso}")

    df, etichetta_x = carica(percorso)
    if df.empty:
        raise SystemExit("Il file non contiene misure da disegnare.")

    col_temp = [c for c in df.columns if c.startswith("temp_") and "grezza" not in c]
    col_umid = [c for c in df.columns if c.startswith("umidita")]

    fig, (ax_t, ax_u) = plt.subplots(2, 1, sharex=True, figsize=(10, 7))

    for col in col_temp:
        ax_t.plot(df["tempo"], df[col], marker="o", markersize=3, label=col)
    ax_t.set_ylabel("Temperatura (°C)")
    ax_t.set_title(f"Temperatura - {percorso.name}")
    ax_t.tick_params(labelbottom=True)    # mostra i valori del tempo anche sotto il grafico delle temperature
    ax_t.grid(True, alpha=0.3)
    ax_t.legend()

    for col in col_umid:
        ax_u.plot(df["tempo"], df[col], marker="o", markersize=3, color="tab:green", label=col)
    ax_u.set_ylabel("Umidità (%)")
    ax_u.set_xlabel(etichetta_x)
    ax_u.set_title("Umidità relativa")
    ax_u.grid(True, alpha=0.3)
    ax_u.legend()

    if etichetta_x == "Data e ora":
        for ax in (ax_t, ax_u):
            ax.tick_params(axis="x", labelrotation=30)

    fig.tight_layout()

    uscita = Path(__file__).resolve().parent / f"grafico_{percorso.stem}.png"
    fig.savefig(uscita, dpi=150)
    print(f"Grafico salvato in: {uscita}")
    plt.show()


if __name__ == "__main__":
    main()
