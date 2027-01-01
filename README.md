# villain

![Tests](https://github.com/aditi-bondugula/villain/actions/workflows/test.yml/badge.svg)

In poker, the villain is your opponent. This project learns how an opponent really plays and works out how to exploit it.

Standard poker solvers assume the opponent plays perfectly. Real people don't. The plan is to treat an opponent's strategy as something uncertain, update it with every hand, and move away from the perfect strategy only as far as the evidence supports.

**Status: step 4 of 7.** It can solve a spot, learn how an opponent plays, adjust to win more from them, and keep up when they change. A version you can play in the browser comes next (see [Roadmap](#roadmap)).

**Main result:** after watching 1,000 hands, villain wins 6.0% of the pot per hand from players with a leak, on average. Equilibrium wins 0.9%. Going all in on the read wins 10.0%, but could lose 65% of the pot to a perfect opponent, against 8% for villain.

## Full matches

villain plays 1,000 hands, learning and adjusting as it goes. Real opponents change, so it never assumes they won't: before each hand it allows a small chance that the opponent has just become a different player. It also learns whether that fits the person it is facing, so old evidence fades mostly when it stops making sense.

![villain recovers when an opponent switches style or fakes a leak, and a version that never forgets doesn't](experiments/match.png)

Average of 5 matches per opponent on 6 spots, in % of the pot per hand. "Never forgets" is villain with style changes turned off:

| Opponent | Equilibrium: hands 1-500 | 501-1000 | Never forgets: 1-500 | 501-1000 | villain: 1-500 | 501-1000 |
|---|---|---|---|---|---|---|
| overfolder | 1.1 | 1.1 | 1.3 | 2.7 | 1.2 | 2.2 |
| calling-station | 1.4 | 1.4 | 11.2 | 17.4 | 9.3 | 14.4 |
| never-bluffs | 0.2 | 0.2 | 0.8 | 2.1 | 0.6 | 1.6 |
| overbluffer | 0.6 | 0.6 | 1.1 | 1.7 | 1.0 | 1.2 |
| balanced | 0.0 | 0.0 | 0.0 | 0.0 | -0.1 | 0.0 |
| calling-station, then overfolder | 1.4 | 1.1 | 11.2 | -2.8 | 9.3 | 0.8 |
| never-bluffs, then overbluffer | 0.2 | 0.6 | 0.8 | 0.1 | 0.6 | 0.8 |
| trap: fakes a calling-station | 1.4 | 0.0 | 11.2 | -11.1 | 9.3 | -1.3 |

- **The trap** is the hardest test. It fakes a leak for 500 hands, then plays the most damaging strategy possible against villain, updated every time villain adjusts. villain still comes out ahead over the match (+4.0 per hand), and the version that never forgets roughly breaks even
- **Flexibility has a price.** Against opponents who never change, villain wins less than the version that never forgets, because it sometimes mistakes a few odd hands for a change of style and starts over. That hurts most against the calling station, which fits the profiler's dials least well
- villain adjusts every 50 hands, so a switch can cost it up to 50 hands before it reacts
- I chose how often it expects changes by testing on these bots, with different random matches from the ones in the table

## Safe exploitation

A read on an opponent can be wrong, and a strategy built to punish one mistake is usually easy to punish back. So villain prepares for an opponent who follows its read with some probability, and otherwise plays perfectly against it. This is called a restricted Nash response. That probability is how much it trusts the read: how far the evidence has narrowed down the opponent's dials. With no evidence, it plays equilibrium.

![Winnings by hands watched, and how much more trust wins and risks](experiments/exploit.png)

After watching 1,000 hands, averaged over 4 matches per bot on 12 spots. Everything is in % of the pot per hand, compared with equilibrium against equilibrium:

| Bot | Equilibrium wins | villain wins | All in wins | Best possible | villain could lose | All in could lose |
|---|---|---|---|---|---|---|
| overfolder | 1.1 | 2.4 | 13.1 | 16.5 | 2.6 | 91.7 |
| calling-station | 1.4 | 16.7 | 16.8 | 17.8 | 14.3 | 30.6 |
| never-bluffs | 0.2 | 2.7 | 6.6 | 8.5 | 5.3 | 73.3 |
| overbluffer | 0.8 | 2.4 | 3.3 | 7.6 | 9.9 | 64.1 |
| balanced | 0.0 | 0.0 | -1.1 | 0.0 | 0.4 | 60.6 |

- **"Could lose"** is against an opponent who plays perfectly against that exact strategy. It is the worst case, not what happens against these bots
- **Balanced players:** going all in loses money even when there is nothing to exploit, because small errors in the read get treated as real leaks. villain breaks even
- **Most of the gain comes from the calling station.** Against the other three bots, villain is cautious and wins about 2.5%
- **More trust would win more.** The right chart shows the trade: a fixed trust of 0.9 would win 8.5% on average and risk about 20%
- These numbers are worked out exactly from the strategies, so they contain no card luck. They measure a strategy after watching. Full matches are above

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
./profile study                   # the full profiler study, about 2 minutes

make exploit
./exploit                         # the profit and risk study, about 3 minutes

make match
./match watch calling-station overfolder   # watch one match where the opponent switches halfway
./match study                     # the full match study, about 5 minutes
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
| `src/exploit.cpp` | Safe exploitation, and exact profit and worst case for any strategy |
| `src/villain.hpp` | villain as a player: watches, updates, adjusts |
| `src/bots.hpp` | Bots with planted leaks, and a dealer |
| `experiments/` | The three studies, their results and charts |

## Roadmap

- [x] River solver, checked against an open-source solver
- [x] Opponent profiler: Bayesian updates to a player's range and habits after every hand
- [x] Safe exploitation: deviate from equilibrium only as far as the evidence supports
- [x] Full matches: adjust while playing, including against opponents who change their style
- [ ] Play against it in the browser
- [ ] Starting beliefs learned from public hand histories
- [ ] Neural network trained on solved rivers, to solve turn spots quickly

## Limits

- Two players, river only, no rake
- You supply both ranges. Neither the solver nor the profiler works out how players got to the river
- It has only been tested on simulated players
- It is for research and simulated games, not for live help at a poker site
