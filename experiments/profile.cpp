// Tests the opponent profiler on bots with planted leaks.
//   ./profile watch overfolder 500   watch one bot for 500 hands and print what the profiler believes
//   ./profile study                  the full test: many matches against every bot, saved for the charts
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <memory>

#include "bots.hpp"

const char* OOP = "22+,A2s+,K9s+,QTs+,JTs,T9s,98s,87s,76s,ATo+,KJo+,QJo";
const char* IP = "22+,A2s+,K2s+,Q8s+,J8s+,T8s+,97s+,86s+,75s+,65s,A7o+,K9o+,QTo+,JTo";

// A mix of random boards with the opponent in both seats, so what it learns isn't about one board.
struct Room {
    std::vector<std::unique_ptr<Solver>> solvers;
    std::vector<std::unique_ptr<OpponentModel>> models;
    std::vector<Table> tables;

    Room(int boards, unsigned seed) {
        std::mt19937 random(seed);
        for (int b = 0; b < boards; b++) {
            Spot spot;
            while (spot.board.size() < 5) {
                Card c = int(random() % 52);
                if (std::find(spot.board.begin(), spot.board.end(), c) == spot.board.end()) spot.board.push_back(c);
            }
            spot.range[0] = parse_range(OOP, spot.board);
            spot.range[1] = parse_range(IP, spot.board);
            solvers.push_back(std::make_unique<Solver>(spot));
            solvers.back()->run(500);
            for (int seat = 0; seat < 2; seat++) {
                models.push_back(std::make_unique<OpponentModel>(*solvers.back(), seat));
                tables.emplace_back(*models.back());
            }
        }
    }

    template <class PlayAt>
    std::vector<Table::Strategy> strategies(PlayAt play_at) const {
        std::vector<Table::Strategy> all;
        for (auto& m : models) all.push_back(full_strategy(*m, [&](int node) { return play_at(*m, node); }));
        return all;
    }
};

Leak planted(Bot bot) {
    return bot == Bot::OVERFOLDER        ? Leak::OVERFOLDS
           : bot == Bot::CALLING_STATION ? Leak::CALLS_TOO_MUCH
           : bot == Bot::NEVER_BLUFFS    ? Leak::NEVER_BLUFFS
                                         : Leak::BLUFFS_TOO_MUCH;
}

void watch(const std::string& name, int hands) {
    auto bot = std::find_if(std::begin(BOTS), std::end(BOTS), [&](auto& b) { return b.second == name; });
    if (bot == std::end(BOTS)) throw std::invalid_argument("bots are: overfolder, calling-station, never-bluffs, overbluffer, balanced");
    Room room(6, 1);
    auto play = room.strategies([&](const OpponentModel& m, int node) { return bot_play(bot->first, m, node); });
    std::mt19937 random(std::random_device{}());
    Profiler profiler;
    std::printf("Watching: %s\n\n%-8s", name.c_str(), "hands");
    for (Leak leak : LEAKS) std::printf("%20s", leak_name(leak).c_str());
    std::printf("\n");
    for (int i = 0; i <= hands; i++) {
        if (i == 0 || i == 10 || i == 25 || i % 50 == 0 || i == hands) {
            std::printf("%-8d", i);
            for (Leak leak : LEAKS) std::printf("%19.1f%%", 100 * profiler.chance(leak));
            std::printf("\n");
        }
        size_t t = random() % room.tables.size();
        PlayedHand h = room.tables[t].play(play[t], random);
        profiler.watch(*room.models[t], h.line, h.ours, h.shown ? h.theirs : -1);
    }
}

void study() {
    const int MATCHES = 100, HANDS = 1000;
    const double SURE = 0.95;
    Room room(6, 1);

    // 1. Bots with planted leaks. How many hands until the profiler is 95% sure of the right leak?
    std::ofstream leaks("experiments/leaks.csv");
    leaks << "bot,strength,hands,average_belief\n";
    std::printf("| Bot | Typical hands to be 95%% sure | Found within 100 | within 300 | within 1000 | Ever 95%% sure of a wrong leak |\n|---|---|---|---|---|---|\n");
    for (double strength : {1.0, 0.5}) for (auto& [bot, plain_name] : BOTS) {
        if (bot == Bot::BALANCED && strength < 1) continue;
        std::string name = plain_name + (strength < 1 ? ", half strength" : "");
        auto play = room.strategies([&, b = bot, s = strength](const OpponentModel& m, int node) { return bot_play(b, m, node, s); });
        std::vector<double> belief(HANDS + 1, 0);
        std::vector<int> found;
        int wrong = 0;
        for (int match = 0; match < MATCHES; match++) {
            std::mt19937 random(1000 + match);
            Profiler profiler;
            int when = HANDS + 1;
            bool mistaken = false;
            for (int i = 1; i <= HANDS; i++) {
                size_t t = random() % room.tables.size();
                PlayedHand h = room.tables[t].play(play[t], random);
                profiler.watch(*room.models[t], h.line, h.ours, h.shown ? h.theirs : -1);
                for (Leak leak : LEAKS) {
                    double sure = profiler.chance(leak);
                    if (bot != Bot::BALANCED && leak == planted(bot)) {
                        belief[i] += sure / MATCHES;
                        if (sure >= SURE) when = std::min(when, i);
                    } else if (sure >= SURE) mistaken = true;
                }
            }
            found.push_back(when);
            wrong += mistaken;
        }
        if (bot == Bot::BALANCED) {
            std::printf("| %s | | | | | %d%% |\n", name.c_str(), 100 * wrong / MATCHES);
            continue;
        }
        std::sort(found.begin(), found.end());
        auto by = [&](int hands) { return int(100 * (std::upper_bound(found.begin(), found.end(), hands) - found.begin()) / MATCHES); };
        int typical = found[MATCHES / 2 - 1];
        std::string hands = typical > HANDS ? "over " + std::to_string(HANDS) : std::to_string(typical);
        std::printf("| %s | %s | %d%% | %d%% | %d%% | %d%% |\n", name.c_str(), hands.c_str(), by(100), by(300), by(1000), 100 * wrong / MATCHES);
        for (int i = 10; i <= HANDS; i += 10) leaks << plain_name << "," << strength << "," << i << "," << belief[i] << "\n";
        std::fflush(stdout);
    }

    // 2. Opponents with random dials. Is it as sure as it should be, and does counting hidden hands help?
    const int PLAYERS = 300;
    std::ofstream error("experiments/error.csv");
    error << "hands,all_hands,shown_only\n";
    std::vector<double> squared[2] = {std::vector<double>(HANDS + 1, 0), std::vector<double>(HANDS + 1, 0)};
    std::vector<int> checks{50, 200, 1000};
    std::map<int, int> inside;
    std::mt19937 random(5);
    std::normal_distribution<double> usual(0, 1);
    auto draw = [&] { double d; do d = usual(random); while (std::abs(d) > 3); return d; };
    for (int player = 0; player < PLAYERS; player++) {
        Dials truth{draw(), draw(), int(random() % Grid::LEVELS)};
        auto play = room.strategies([&](const OpponentModel& m, int node) { return m.play(node, truth); });
        Profiler all, shown;
        for (int i = 1; i <= HANDS; i++) {
            size_t t = random() % room.tables.size();
            PlayedHand h = room.tables[t].play(play[t], random);
            all.watch(*room.models[t], h.line, h.ours, h.shown ? h.theirs : -1);
            if (h.shown) shown.watch(*room.models[t], h.line, h.ours, h.theirs);
            for (int k = 0; k < 2; k++) {
                Dials guess = (k ? shown : all).average();
                squared[k][i] += (std::pow(guess.fold - truth.fold, 2) + std::pow(guess.bluff - truth.bluff, 2)) / 2 / PLAYERS;
            }
            if (std::count(checks.begin(), checks.end(), i)) {
                Dials low, high;
                all.interval(low, high);
                // A setting on the grid stands for everything within half a step of it
                const double HALF = Grid::STEP / 2;
                inside[i] += truth.fold >= low.fold - HALF && truth.fold <= high.fold + HALF;
                inside[i] += truth.bluff >= low.bluff - HALF && truth.bluff <= high.bluff + HALF;
            }
        }
    }
    std::printf("\n| Hands watched | Truth inside its 90%% range | Typical error, all hands | Typical error, shown hands only |\n|---|---|---|---|\n");
    for (int i : checks)
        std::printf("| %d | %.0f%% | %.2f | %.2f |\n", i, 100.0 * inside[i] / (2 * PLAYERS), std::sqrt(squared[0][i]), std::sqrt(squared[1][i]));
    for (int i = 10; i <= HANDS; i += 10) error << i << "," << std::sqrt(squared[0][i]) << "," << std::sqrt(squared[1][i]) << "\n";
}

int main(int argc, char** argv) try {
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "watch") watch(argc > 2 ? argv[2] : "overfolder", argc > 3 ? std::stoi(argv[3]) : 500);
    else if (mode == "study") study();
    else std::printf("./profile watch BOT HANDS, or ./profile study\n");
} catch (const std::exception& error) {
    std::cerr << "Error: " << error.what() << "\n";
    return 1;
}
