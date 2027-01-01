"""Draws match.png from the results. Run ./match study first, then: python3 experiments/plot_match.py"""
import csv
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

HERE = Path(__file__).parent
PLAYERS = [("never_forgets", "Never forgets", "#d92f1c"), ("villain", "villain", "#1d4e6b"), ("equilibrium", "Equilibrium", "#4f9d69")]
MATCHES = [("calling-station, then overfolder", "Opponent switches from calling too much to folding too much"),
           ("trap: fakes a calling-station", "Opponent fakes a leak, then plays perfectly against us")]

with open(HERE / "match.csv") as f:
    rows = list(csv.DictReader(f))
fig, axes = plt.subplots(1, 2, figsize=(11, 4.2), dpi=150, sharey=True)
for ax, (opponent, title) in zip(axes, MATCHES):
    for player, label, color in PLAYERS:
        mine = [r for r in rows if r["opponent"] == opponent and r["player"] == player]
        ax.plot([int(r["hand"]) for r in mine], [float(r["wins"]) for r in mine], color=color, lw=2, label=label)
    ax.axvline(500, color="#888", lw=1, ls="--")
    ax.axhline(0, color="#888", lw=1)
    ax.set_title(title, fontsize=11)
    ax.set(xlabel="Hand", xlim=(0, 950))
    ax.spines[["top", "right"]].set_visible(False)
    ax.grid(axis="y", alpha=0.25)
axes[0].set_ylabel("Wins per hand (% of the pot)")
axes[0].legend(frameon=False, loc="upper right")
fig.tight_layout()
fig.savefig(HERE / "match.png")
