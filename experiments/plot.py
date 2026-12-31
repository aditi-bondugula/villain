"""Draws profiler.png from the study's results. Run ./profile study first, then: python3 experiments/plot.py"""
import csv
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

HERE = Path(__file__).parent
BOTS = {"never-bluffs": ("Never bluffs", "#1d4e6b"), "calling-station": ("Calling station", "#4f9d69"),
        "overbluffer": ("Overbluffer", "#d9822b"), "overfolder": ("Overfolder", "#8e6bbf")}


def rows(name):
    with open(HERE / name) as f:
        return list(csv.DictReader(f))


fig, (left, right) = plt.subplots(1, 2, figsize=(11, 4.2), dpi=150)
leaks = [r for r in rows("leaks.csv") if float(r["strength"]) == 1]
for bot, (label, color) in BOTS.items():
    mine = [r for r in leaks if r["bot"] == bot]
    left.plot([int(r["hands"]) for r in mine], [100 * float(r["average_belief"]) for r in mine], color=color, lw=2, label=label)
left.set(title="How sure it is of the right leak", xlabel="Hands watched", ylabel="Average belief (%)", ylim=(0, 102), xlim=(0, 1000))
left.legend(frameon=False, loc="lower right")

error = rows("error.csv")
hands = [int(r["hands"]) for r in error]
right.plot(hands, [float(r["shown_only"]) for r in error], color="#d92f1c", lw=2, label="Learning only from hands that are shown")
right.plot(hands, [float(r["all_hands"]) for r in error], color="#1d4e6b", lw=2, label="Learning from every hand")
right.set(title="Typical error in its read of the opponent", xlabel="Hands watched", ylabel="Error (dial units)", xlim=(0, 1000), ylim=(0, 2.4))
right.legend(frameon=False, loc="upper left")
for ax in (left, right):
    ax.spines[["top", "right"]].set_visible(False)
    ax.grid(axis="y", alpha=0.25)
fig.tight_layout()
fig.savefig(HERE / "profiler.png")
