# villain

![Tests](https://github.com/aditi-bondugula/villain/actions/workflows/test.yml/badge.svg)

In poker, the villain is your opponent. This project learns how an opponent really plays and works out how to exploit it.

Standard poker solvers assume the opponent plays perfectly. Real people don't. The plan is to treat an opponent's strategy as something uncertain, update it with every hand, and move away from the perfect strategy only as far as the evidence supports.

**Status: step 2 of 6.** The river solver and the opponent profiler work. Using what the profiler learns to win more comes next (see [Roadmap](#roadmap)).

## The opponent profiler

It watches someone play and works out how they differ from equilibrium. Each opponent is described by how much they lean toward folding, how much they lean toward bluffing, and how careless they are about costly mistakes. The profiler keeps a probability for 867 combinations of those and updates all of them with Bayes' rule after every hand.

![How fast the profiler finds each leak, and why hidden hands matter](experiments/profiler.png)

**It learns from hands it never sees.** Most hands end before the cards are shown. Learning only from the ones that are shown gets worse with more hands, not better, because the hands that reach a showdown aren't a fair sample. Adding up every hand the opponent could have held fixes that (right chart).

**Tested on bots with planted leaks.** The bots follow simple rules of their own, not the profiler's dials. 100 matches of 1,000 hands per bot, on six random boards:

| Bot | Typical hands to be 95% sure | Found within 100 | within 300 | within 1000 | Ever 95% sure of a wrong leak |
|---|---|---|---|---|---|
| overfolder | 461 | 1% | 29% | 81% | 3% |
| calling-station | 69 | 76% | 99% | 100% | 64% |
| never-bluffs | 36 | 97% | 100% | 100% | 5% |
| overbluffer | 300 | 9% | 50% | 89% | 2% |
| balanced | | | | | 2% |
| overfolder, half strength | over 1000 | 0% | 6% | 15% | 2% |
| calling-station, half strength | 226 | 22% | 63% | 100% | 27% |
| never-bluffs, half strength | 101 | 48% | 100% | 100% | 1% |
| overbluffer, half strength | over 1000 | 1% | 7% | 15% | 0% |

- **Balanced players are rarely accused:** only 2 of 100, even though the profiler was checked after every one of 1,000 hands
- **Known weakness:** at some point in most matches it also decides that a calling station bluffs too little. The bot's rule doesn't fit the profiler's dials exactly, and the bluff dial picks up the difference
- **Small leaks take a long time:** at half strength, overfolding and overbluffing usually aren't found within 1,000 hands
- I adjusted the model twice while testing on the full-strength bots, so their results are a little flattering. The half-strength bots came in with the last change

**Its confidence can be trusted.** For 300 opponents with random dials, the true setting should land inside its 90% range about 90% of the time:

| Hands watched | Truth inside its 90% range | Typical error, all hands | Typical error, shown hands only |
|---|---|---|---|
| 50 | 94% | 0.71 | 0.97 |
| 200 | 93% | 0.46 | 1.36 |
| 1000 | 95% | 0.22 | 1.85 |

## The river solver

It finds the equilibrium (GTO) strategy for a heads-up Texas Hold'em spot on the river, when all five board cards are out. It is written in C++ from scratch with no libraries.

- **Every hand:** each player can hold any of 1,081 hands, with no grouping of similar hands
- **Fast:** a full 1,081 vs 1,081 spot gets within 0.1% of the pot of perfect in under 0.2 seconds on one core
- **Measured exactly:** it reports exploitability, the most a perfect opponent could win from its strategy

## Checked against an open-source solver

`compare/` solves the same six spots with this solver and with [postflop-solver](https://github.com/b-inary/postflop-solver), a separate open-source solver written in Rust. Both run until they are exploitable for under 0.01% of the pot.

| Spot | Hands | Out of position wins: villain | postflop-solver | How often it bets: villain | postflop-solver |
|---|---|---|---|---|---|
| Any two cards | 1081 vs 1081 | 46.616% | 46.619% | 25.7% | 25.8% |
| Dry king high | 219 vs 341 | 51.770% | 51.771% | 29.1% | 29.0% |
| Flush possible | 205 vs 274 | 49.401% | 49.402% | 25.6% | 25.7% |
| Paired board | 62 vs 63 | 78.142% | 78.143% | 63.5% | 63.3% |
| Straight on board | 1081 vs 57 | 28.058% | 28.058% | 61.1% | 61.1% |
| Short stacks | 117 vs 118 | 79.939% | 79.939% | 83.1% | 83.0% |

"Wins" is the player's average share of the pot. The biggest gap is 0.0032% of the pot. Betting frequencies can differ a little because a spot can have more than one equilibrium, but what each player wins can't.

## Other tests

- Deals all 2,598,960 five-card and 133,784,560 seven-card hands and matches the known count of each type
- Finds the textbook answer: with a pot-sized bet, bluff once for every two value bets, and call half the time
- Matches a slow version that checks every deal one at a time, on 10 random spots

## Run it

You need a C++ compiler and `make`.

```
make
./villain --board "Ks 8d 5c 3h 2d" --oop "AhAd,KhQh,7h6h,QhJh" --ip "KdTd,KcJc,8h8c"
make test

make profile
./profile watch overfolder 500    # or calling-station, never-bluffs, overbluffer, balanced
./profile study                   # the full study above, about 2 minutes
```

Add `--line "bet 100"` to see how the other player should respond, or `--help` for every option. To rerun the comparison, install Rust, then run `cargo run --release` inside `compare`.

## How it works

1. **Betting tree:** every check, bet, call, raise and fold for the bet sizes you choose, plus all-in.
2. **CFR+:** both players start with random play and practice against each other. After each pass, each hand shifts toward the actions it regrets not taking. The average strategy moves toward equilibrium.
3. **Fast showdowns:** comparing every pair of hands takes about 1.2 million steps. Sorting hands by strength and keeping running totals takes a few thousand. The totals are corrected for shared cards, since two players can't hold the same card.

| File | What it does |
|---|---|
| `src/cards.hpp` | Cards and hand strength |
| `src/range.cpp` | Reads ranges like `QQ+, A5s-A2s` |
| `src/solver.cpp` | Betting tree, CFR+ and exploitability |
| `src/main.cpp` | Command line |
| `src/profiler.cpp` | Opponent model and Bayesian updates |
| `src/bots.hpp` | Bots with planted leaks, and a dealer |
| `experiments/profile.cpp` | The profiler study |

## Roadmap

- [x] River solver, checked against an open-source solver
- [x] Opponent profiler: Bayesian updates to a player's range and habits after every hand
- [ ] Safe exploitation: deviate from equilibrium only as far as the evidence supports
- [ ] Tests against bots with known leaks: profit by number of hands played
- [ ] Starting beliefs learned from public hand histories
- [ ] Neural network trained on solved rivers, to solve turn spots quickly

## Limits

- Two players, river only, no rake
- You supply both ranges. Neither the solver nor the profiler works out how players got to the river
- The profiler has only been tested on simulated players, and assumes their habits don't change
- It is for research and simulated games, not for live help at a poker site
