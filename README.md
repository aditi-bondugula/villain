# villain

![Tests](https://github.com/aditi-bondugula/villain/actions/workflows/test.yml/badge.svg)

In poker, the villain is your opponent. This project learns how an opponent really plays and works out how to exploit it.

Standard poker solvers assume the opponent plays perfectly. Real people don't. The plan is to treat an opponent's strategy as something uncertain, update it with every hand, and move away from the perfect strategy only as far as the evidence supports.

**Status: step 1 of 6.** The river solver works. The opponent model comes next (see [Roadmap](#roadmap)).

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

## Roadmap

- [x] River solver, checked against an open-source solver
- [ ] Opponent profiler: Bayesian updates to a player's range and habits after every action
- [ ] Safe exploitation: deviate from equilibrium only as far as the evidence supports
- [ ] Tests against bots with known leaks: profit by number of hands played
- [ ] Starting beliefs learned from public hand histories
- [ ] Neural network trained on solved rivers, to solve turn spots quickly

## Limits

- Two players, river only, no rake
- You supply both ranges. The solver doesn't work out how players got to the river
- It is for research and simulated games, not for live help at a poker site
