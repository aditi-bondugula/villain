// Full matches: villain plays, learns and adjusts as it goes, and the opponent may change style.
//   ./match watch calling-station overfolder   watch one match where the opponent switches halfway
//   ./match study                              every match-up, saved for the chart. About 5 minutes
//
// Hands are dealt and played for real, and villain only knows what it has seen. Every 50 hands we
// work out exactly how much its current strategy wins on average, so lucky cards don't blur it.
#include <cstdio>
#include <functional>
#include <fstream>
#include <iostream>

#include "room.hpp"
#include "villain.hpp"

const int HANDS = 1000, ADJUST_EVERY = 50, PASSES = 150;

// Given the phase (0 before the switch, 1 after) and our current strategies, how the opponent plays.
using Opponent = std::function<std::vector<Strategy>(int phase, const std::vector<Strategy>& ours)>;

struct Moment {
    int hand;
    double wins;  // % of the pot per hand, compared with equilibrium against equilibrium
    Profiler profiler;
};

// Plays one match. With no villain, we play equilibrium throughout.
std::vector<Moment> play_match(Room& room, const Opponent& opponent, Villain* villain, unsigned seed) {
    std::mt19937 random(seed);
    std::vector<Moment> moments;
    std::vector<Strategy> ours(room.models.size()), theirs;
    for (int hand = 0; hand < HANDS; hand++) {
        if (hand % ADJUST_EVERY == 0) {
            double wins = 0;
            for (size_t i = 0; i < ours.size(); i++) {
                const OpponentModel& model = *room.models[i];
                ours[i] = villain ? villain->play(model, PASSES) : equilibrium(model.solver(), 1 - model.seat());
            }
            theirs = opponent(hand >= HANDS / 2, ours);
            for (size_t i = 0; i < ours.size(); i++) {
                const Solver& s = room.models[i]->solver();
                int us = 1 - room.models[i]->seat();
                wins += (value(s, us, ours[i], theirs[i]) - s.expected_value(us)) / double(ours.size());  // the pot is 100
            }
            moments.push_back({hand, wins, villain ? villain->profiler() : Profiler()});
        }
        size_t t = random() % room.tables.size();
        PlayedHand h = room.tables[t].play(theirs[t], random, &ours[t]);
        if (villain) villain->watch(*room.models[t], h.line, h.ours, h.shown ? h.theirs : -1);
    }
    return moments;
}

std::vector<Strategy> bots(const Room& room, Bot bot) {
    return room.strategies([&](const OpponentModel& m, int node) { return bot_play(bot, m, node); });
}

Opponent switcher(const Room& room, Bot first, Bot second) {
    return [a = bots(room, first), b = bots(room, second)](int phase, const std::vector<Strategy>&) { return phase ? b : a; };
}

// Fakes a leak for half the match, then plays the most damaging strategy there is against us, and
// keeps updating it every time we adjust. No real opponent could do this: it reads our mind.
Opponent trap(const Room& room, Bot bait) {
    return [&room, a = bots(room, bait)](int phase, const std::vector<Strategy>& ours) {
        if (!phase) return a;
        std::vector<Strategy> out;
        for (size_t i = 0; i < ours.size(); i++) out.push_back(respond(room.models[i]->solver(), 1 - room.models[i]->seat(), ours[i], 1, PASSES));
        return out;
    };
}

Bot find(const std::string& name) {
    for (auto& [bot, its_name] : BOTS)
        if (its_name == name) return bot;
    throw std::invalid_argument("bots are: overfolder, calling-station, never-bluffs, overbluffer, balanced");
}

void watch(const std::string& first, const std::string& second) {
    Room room(3, 1);
    Villain villain;
    auto moments = play_match(room, switcher(room, find(first), find(second)), &villain, std::random_device{}());
    std::printf("%s for %d hands, then %s\n\n%-7s%-12s%-9sWhat villain is at least 80%% sure of\n", first.c_str(), HANDS / 2, second.c_str(), "hand", "wins/hand", "trust");
    for (auto& m : moments) {
        if (m.hand % 100) continue;
        if (m.hand == HANDS / 2) std::printf("------ the opponent switches style ------\n");
        std::string sure;
        for (Leak leak : LEAKS)
            if (m.profiler.chance(leak) >= 0.8) sure += (sure.empty() ? "" : ", ") + leak_name(leak);
        std::printf("%-7d%6.1f%%     %-9.2f%s\n", m.hand, m.wins, m.profiler.trust(), sure.empty() ? "nothing yet" : sure.c_str());
    }
}

void study() {
    const int MATCHES = 5;
    Room room(3, 1);
    struct MatchUp {
        std::string name;
        Opponent opponent;
    };
    std::vector<MatchUp> all;
    for (auto& [bot, name] : BOTS) all.push_back({name, switcher(room, bot, bot)});
    all.push_back({"calling-station, then overfolder", switcher(room, Bot::CALLING_STATION, Bot::OVERFOLDER)});
    all.push_back({"never-bluffs, then overbluffer", switcher(room, Bot::NEVER_BLUFFS, Bot::OVERBLUFFER)});
    all.push_back({"trap: fakes a calling-station", trap(room, Bot::CALLING_STATION)});

    std::ofstream out("experiments/match.csv");
    out << "opponent,player,hand,wins\n";
    std::printf("| Opponent | Equilibrium: hands 1-500 | 501-1000 | Never forgets: 1-500 | 501-1000 | villain: 1-500 | 501-1000 |\n|---|---|---|---|---|---|---|\n");
    for (auto& [name, opponent] : all) {
        std::printf("| %s |", name.c_str());
        for (std::string player : {"equilibrium", "never_forgets", "villain"}) {
            std::vector<double> wins(HANDS / ADJUST_EVERY, 0);
            int matches = player == "equilibrium" ? 1 : MATCHES;  // equilibrium never adjusts, so every match is the same
            for (int match = 0; match < matches; match++) {
                Villain villain(player == "villain" ? Villain::usual_rates() : std::vector<double>{0});
                auto moments = play_match(room, opponent, player == "equilibrium" ? nullptr : &villain, 3000 + match);
                for (size_t i = 0; i < wins.size(); i++) wins[i] += moments[i].wins / matches;
            }
            double half[2] = {0, 0};
            for (size_t i = 0; i < wins.size(); i++) {
                half[i >= wins.size() / 2] += wins[i] / (double(wins.size()) / 2);
                out << "\"" << name << "\"," << player << "," << i * ADJUST_EVERY << "," << wins[i] << "\n";
            }
            std::printf(" %.1f | %.1f |", half[0], half[1]);
            std::fflush(stdout);
        }
        std::printf("\n");
    }
}

int main(int argc, char** argv) try {
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "watch") watch(argc > 2 ? argv[2] : "calling-station", argc > 3 ? argv[3] : "overfolder");
    else if (mode == "study") study();
    else std::printf("./match watch FIRST SECOND, or ./match study\n");
} catch (const std::exception& error) {
    std::cerr << "Error: " << error.what() << "\n";
    return 1;
}
