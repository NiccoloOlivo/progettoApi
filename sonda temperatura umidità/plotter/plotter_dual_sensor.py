"""Crea i grafici di temperatura e umidità dei due sensori."""

import sys
from pathlib import Path

import matplotlib.pyplot as plt
import pandas as pd
from matplotlib.widgets import Slider


def main() -> None:
    if len(sys.argv) > 2:
        raise SystemExit("Indica al massimo un file CSV.")

    percorso = (
        Path(sys.argv[1])
        if len(sys.argv) == 2
        else Path(__file__).resolve().parent.parent / "dati" / "DATI.CSV"
    )
    if not percorso.is_file():
        raise SystemExit(f"File non trovato: {percorso}")

    df = pd.read_csv(percorso)
    df.columns = [col.strip() for col in df.columns]
    colonne_sensori = ("temp1_C", "umid1_pct", "temp2_C", "umid2_pct")
    mancanti = [col for col in ("data_ora", *colonne_sensori) if col not in df.columns]
    if mancanti:
        raise SystemExit(
            "Nel CSV mancano le colonne necessarie: " + ", ".join(mancanti)
        )

    df["tempo"] = pd.to_datetime(df["data_ora"], errors="coerce")
    for col in colonne_sensori:
        df[col] = pd.to_numeric(df[col], errors="coerce")
    df = df.dropna(subset=["tempo"]).sort_values("tempo")
    if df.empty:
        raise SystemExit(f"Il file non contiene misure con data e ora valide: {percorso}")
    if df[list(colonne_sensori)].notna().sum().sum() == 0:
        raise SystemExit(f"Il file non contiene valori validi dei sensori: {percorso}")

    fig, (ax_t, ax_u) = plt.subplots(2, 1, sharex=True, figsize=(10, 7))
    linee_t = [
        ax_t.plot(df["tempo"], df["temp1_C"], label="Sensore 1", marker="o", markersize=2)[0],
        ax_t.plot(df["tempo"], df["temp2_C"], label="Sensore 2", marker="o", markersize=2)[0],
    ]
    ax_t.set_title(f"Temperatura dei sensori - {percorso.name}")
    ax_t.set_ylabel("Temperatura (°C)")
    ax_t.grid(True, alpha=0.3)
    ax_t.legend()

    linee_u = [
        ax_u.plot(df["tempo"], df["umid1_pct"], label="Sensore 1", marker="o", markersize=2)[0],
        ax_u.plot(df["tempo"], df["umid2_pct"], label="Sensore 2", marker="o", markersize=2)[0],
    ]
    ax_u.set_title("Umidità relativa dei sensori")
    ax_u.set_ylabel("Umidità (%)")
    ax_u.set_xlabel("Data e ora")
    ax_u.grid(True, alpha=0.3)
    ax_u.legend()

    for ax in (ax_t, ax_u):
        ax.tick_params(axis="x", labelrotation=30)
    fig.tight_layout()

    uscita = Path(__file__).resolve().parent / f"grafico_{percorso.stem}_due_sensori.png"
    fig.savefig(uscita, dpi=150)
    print(f"Grafico salvato in: {uscita}")

    fig.subplots_adjust(bottom=0.24)
    punti = []
    for ax, linee, colonne, unita in (
        (ax_t, linee_t, ("temp1_C", "temp2_C"), "°C"),
        (ax_u, linee_u, ("umid1_pct", "umid2_pct"), "%"),
    ):
        for indice_sensore, (linea, colonna) in enumerate(zip(linee, colonne)):
            punto = ax.plot(
                [],
                [],
                marker="o",
                markersize=10,
                markerfacecolor="none",
                markeredgecolor=linea.get_color(),
                markeredgewidth=2,
                linestyle="None",
                zorder=5,
            )[0]
            etichetta = ax.annotate(
                "",
                xy=(0, 0),
                xytext=(8, 10 if indice_sensore == 0 else -20),
                textcoords="offset points",
                color=linea.get_color(),
                bbox={
                    "boxstyle": "round,pad=0.25",
                    "facecolor": "white",
                    "edgecolor": linea.get_color(),
                    "alpha": 0.9,
                },
                zorder=6,
            )
            etichetta.set_visible(False)
            punti.append((punto, etichetta, colonna, unita))

    ax_slider = fig.add_axes((0.2, 0.07, 0.6, 0.035))
    slider = Slider(
        ax_slider,
        "Tempo",
        0,
        len(df) - 1,
        valinit=0,
        valstep=1,
        valfmt="%0.0f",
    )

    def evidenzia_punti(indice: float) -> None:
        riga = df.iloc[int(indice)]
        for punto, etichetta, colonna, unita in punti:
            valore = riga[colonna]
            if pd.notna(valore):
                posizione = (riga["tempo"], valore)
                punto.set_data([posizione[0]], [posizione[1]])
                etichetta.xy = posizione
                etichetta.set_text(f"{valore:.1f} {unita}")
                etichetta.set_visible(True)
            else:
                punto.set_data([], [])
                etichetta.set_visible(False)
        slider.valtext.set_text(riga["tempo"].strftime("%d/%m/%Y %H:%M:%S"))
        fig.canvas.draw_idle()

    slider.on_changed(evidenzia_punti)
    evidenzia_punti(0)
    plt.show()


if __name__ == "__main__":
    main()
