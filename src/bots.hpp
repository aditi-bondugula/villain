// Opponents with planted leaks, and a dealer that plays hands against them.
//
// The bots follow simple rules of their own, not the dials the profiler thinks in. Otherwise the
// profiler would be tested only on opponents that match its assumptions.
#pragma once
#include <algorithm>
#include <random>

#include "profiler.hpp"

enum class Bot { BALANCED, OVERFOLDER, CALLING_STATION, NEVER_BLUFFS, OVERBLUFFER };
inline const std::pair<Bot, std::string> BOTS[] = {{Bot::OVERFOLDER, "overfolder"},
                                                   {Bot::CALLING_STATION, "calling-station"},
                                                   {Bot::NEVER_BLUFFS, "never-bluffs"},
                                                   {Bot::OVERBLUFFER, "overbluffer"},
                                                   {Bot::BALANCED, "balanced"}};

// How a bot plays at a node: [action * hands + hand]. A strength of 0.5 makes the leak half as big.
inline std::vector<double> bot_play(Bot bot, const OpponentModel& model, int id, double strength = 1) {
    const Node& node = model.solver().nodes()[id];
    auto play = model.solver().strategy(id);
    auto equity = model.solver().equity(id);
    size_t size = model.hands().size(), actions = node.actions.size();
    bool facing_bet = node.actions[0] == "fold";
    auto move = [&](size_t h, size_t from, size_t to, double share) {
        double amount = strength * share * play[from * size + h];
        play[from * size + h] -= amount;
        play[to * size + h] += amount;
    };
    for (size_t h = 0; h < size; h++) {
        bool weak = equity[h] < 0.5;
        if (bot == Bot::OVERFOLDER && facing_bet && equity[h] < 0.8)
            for (size_t a = 1; a < actions; a++) move(h, a, 0, 0.4);  // gives up 40% of the hands it should play on
        if (bot == Bot::CALLING_STATION && facing_bet) move(h, 0, 1, 0.4);  // calls with 40% of the hands it should fold
        if (bot == Bot::NEVER_BLUFFS && weak)
            for (size_t a = facing_bet ? 2 : 1; a < actions; a++) move(h, a, 0, 1);
        if (bot == Bot::OVERBLUFFER && weak && !facing_bet) move(h, 0, 1, 0.3);  // bets 30% of the weak hands it should check
    }
    return play;
}

struct PlayedHand {
    Line line;   // the opponent's decisions
    Hand ours;
    int theirs;  // position in the opponent's range
    bool shown;  // whether it got to showdown
    double won;  // chips we won, counting half the starting pot as ours
};

// Deals hands in one spot. We play equilibrium unless given another strategy.
class Table {
public:
    explicit Table(const OpponentModel& model) : model_(model) {
        const auto& nodes = model.solver().nodes();
        for (size_t id = 0; id < nodes.size(); id++)
            if (nodes[id].kind == Node::DECISION && nodes[id].player != model.seat()) us_[int(id)] = model.solver().strategy(int(id));
        for (int p = 0; p < 2; p++) {
            std::vector<double> w;
            for (const Hand& h : model.solver().spot().range[p]) w.push_back(h.weight);
            deal_[p] = std::discrete_distribution<int>(w.begin(), w.end());
        }
    }

    PlayedHand play(const Strategy& opponent, std::mt19937& random, const Strategy* ours = nullptr) {
        const Spot& spot = model_.solver().spot();
        int seat = model_.seat(), held[2];
        const Hand *x, *y;
        do {
            for (int p = 0; p < 2; p++) held[p] = deal_[p](random);
            x = &spot.range[0][held[0]], y = &spot.range[1][held[1]];
        } while (x->a == y->a || x->a == y->b || x->b == y->a || x->b == y->b);

        PlayedHand out{{}, spot.range[1 - seat][held[1 - seat]], held[seat], false, 0};
        const auto& nodes = model_.solver().nodes();
        int id = 0;
        while (nodes[id].kind == Node::DECISION) {
            const Node& node = nodes[id];
            const auto& strategy = node.player == seat ? opponent.at(id) : (ours ? *ours : us_).at(id);
            size_t size = spot.range[node.player].size(), action = 0;
            double pick = std::uniform_real_distribution<double>()(random);
            while (action + 1 < node.actions.size() && (pick -= strategy[action * size + held[node.player]]) >= 0) action++;
            if (node.player == seat) out.line.push_back({id, int(action)});
            id = node.next[action];
        }
        const Node& end = nodes[id];
        out.shown = end.kind == Node::SHOWDOWN;
        if (out.shown) {
            int made[2];
            for (int p = 0; p < 2; p++) {
                Card seven[7] = {spot.range[p][held[p]].a, spot.range[p][held[p]].b};
                std::copy(spot.board.begin(), spot.board.end(), seven + 2);
                made[p] = strength(seven, 7);
            }
            int better = made[1 - seat] - made[seat];
            out.won = (better > 0 ? 1 : better < 0 ? -1 : 0) * (spot.pot / 2 + end.put_in[0]);
        } else {
            out.won = (end.player == seat ? 1 : -1) * (spot.pot / 2 + end.put_in[end.player]);
        }
        return out;
    }

private:
    const OpponentModel& model_;
    Strategy us_;
    std::discrete_distribution<int> deal_[2];
};

// A full strategy, one entry for every node where the opponent acts.
template <class PlayAt>
Strategy full_strategy(const OpponentModel& model, PlayAt play_at) {
    Strategy all;
    const auto& nodes = model.solver().nodes();
    for (size_t id = 0; id < nodes.size(); id++)
        if (nodes[id].kind == Node::DECISION && nodes[id].player == model.seat()) all[int(id)] = play_at(int(id));
    return all;
}
