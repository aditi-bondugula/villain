#include "solver.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <sstream>

namespace {
std::string chips(double amount) {
    std::ostringstream out;
    out << amount;
    return out.str();
}
}  // namespace

Solver::Solver(Spot spot) : spot_(std::move(spot)) {
    if (spot_.board.size() != 5) throw std::invalid_argument("the river needs exactly 5 board cards");
    for (int i = 0; i < 5; i++)
        for (int j = 0; j < i; j++)
            if (spot_.board[i] == spot_.board[j]) throw std::invalid_argument("the board has the same card twice");
    if (!(spot_.pot > 0) || !(spot_.stack > 0) || !std::isfinite(spot_.pot + spot_.stack))
        throw std::invalid_argument("pot and stack must be more than 0");
    for (double b : spot_.bets)
        if (!(b >= 0.05) || !std::isfinite(b)) throw std::invalid_argument("bet sizes must be at least 0.05 of the pot");

    for (int p = 0; p < 2; p++) {
        const auto& hands = spot_.range[p];
        for (const Hand& h : hands) {
            Card seven[7] = {h.a, h.b};
            std::copy(spot_.board.begin(), spot_.board.end(), seven + 2);
            strength_[p].push_back(strength(seven, 7));
            int match = -1;
            for (size_t j = 0; j < spot_.range[1 - p].size(); j++)
                if (spot_.range[1 - p][j].a == h.a && spot_.range[1 - p][j].b == h.b) match = int(j);
            same_[p].push_back(match);
        }
        order_[p].resize(hands.size());
        std::iota(order_[p].begin(), order_[p].end(), 0);
        std::sort(order_[p].begin(), order_[p].end(), [&](int i, int j) { return strength_[p][i] < strength_[p][j]; });
    }
    if (!(total_weight() > 0)) throw std::invalid_argument("the two ranges leave no possible deal on this board");
    build(0, 0, 0, true);
}

// Builds the betting tree. mine and theirs are the chips added so far by the player to act and the other.
int Solver::build(int player, double mine, double theirs, bool can_check_back) {
    int id = int(nodes_.size());
    Node node{Node::DECISION, player, {}, {}, {}, {}, {}};
    node.put_in[player] = mine;
    node.put_in[1 - player] = theirs;
    nodes_.push_back(node);

    auto end = [&](Node::Kind kind, double my_total) {
        Node leaf{kind, player, {}, {}, {}, {}, {}};
        leaf.put_in[player] = my_total;
        leaf.put_in[1 - player] = theirs;
        nodes_.push_back(leaf);
        return int(nodes_.size()) - 1;
    };
    auto add = [&](const std::string& name, int next) {
        nodes_[id].actions.push_back(name);
        nodes_[id].next.push_back(next);
    };

    double to_call = theirs - mine;
    if (to_call > 0) {
        add("fold", end(Node::FOLD, mine));
        add("call", end(Node::SHOWDOWN, theirs));
    } else {
        add("check", can_check_back ? build(1 - player, theirs, mine, false) : end(Node::SHOWDOWN, mine));
    }

    if (theirs < spot_.stack) {
        // A raise is sized from the pot after calling, and must be at least as big as the last bet
        std::vector<double> totals;
        double pot_after_call = spot_.pot + 2 * theirs;
        for (double b : spot_.bets) totals.push_back(std::min(spot_.stack, theirs + std::max(b * pot_after_call, to_call)));
        if (spot_.all_in) totals.push_back(spot_.stack);
        std::sort(totals.begin(), totals.end());
        totals.erase(std::unique(totals.begin(), totals.end(), [](double x, double y) { return y - x < 1e-9; }), totals.end());
        for (double t : totals) {
            std::string verb = to_call > 0 ? "raise to " : "bet ";
            add(t == spot_.stack ? "all-in " + chips(t) : verb + chips(t), build(1 - player, theirs, t, false));
        }
    }
    size_t size = nodes_[id].actions.size() * spot_.range[player].size();
    nodes_[id].regret.assign(size, 0);
    nodes_[id].total.assign(size, 0);
    return id;
}

void Solver::run(int iterations) {
    for (int i = 0; i < iterations; i++) {
        iteration_++;
        for (int player = 0; player < 2; player++) update(0, player, weights(player), weights(1 - player));
    }
}

// Play each action in proportion to how much we regret not playing it.
Solver::Values Solver::regret_matching(const Node& node) const {
    size_t actions = node.actions.size(), hands = spot_.range[node.player].size();
    Values play(node.regret), sum(hands, 0);
    for (size_t a = 0; a < actions; a++)
        for (size_t h = 0; h < hands; h++) sum[h] += play[a * hands + h];
    for (size_t a = 0; a < actions; a++)
        for (size_t h = 0; h < hands; h++)
            play[a * hands + h] = sum[h] > 0 ? play[a * hands + h] / sum[h] : 1.0 / double(actions);
    return play;
}

// One CFR+ pass for one player. mine and theirs say how likely each hand is to get here.
// Returns what each of the player's hands is worth, times the chance the opponent gets here.
Solver::Values Solver::update(int id, int player, const Values& mine, const Values& theirs) {
    Node& node = nodes_[id];
    if (node.kind == Node::FOLD) return fold_values(node, player, theirs);
    if (node.kind == Node::SHOWDOWN) return showdown_values(node, player, theirs);

    size_t actions = node.actions.size(), hands = spot_.range[node.player].size();
    Values play = regret_matching(node), value(mine.size(), 0), reach(hands);

    if (node.player != player) {
        for (size_t a = 0; a < actions; a++) {
            for (size_t h = 0; h < hands; h++) reach[h] = theirs[h] * play[a * hands + h];
            Values v = update(node.next[a], player, mine, reach);
            for (size_t h = 0; h < v.size(); h++) value[h] += v[h];
        }
        return value;
    }

    std::vector<Values> by_action(actions);
    for (size_t a = 0; a < actions; a++) {
        for (size_t h = 0; h < hands; h++) reach[h] = mine[h] * play[a * hands + h];
        by_action[a] = update(node.next[a], player, reach, theirs);
        for (size_t h = 0; h < hands; h++) value[h] += play[a * hands + h] * by_action[a][h];
    }
    for (size_t a = 0; a < actions; a++)
        for (size_t h = 0; h < hands; h++) {
            size_t i = a * hands + h;
            // The "+" in CFR+: regret never drops below zero, and later strategies count for more
            node.regret[i] = std::max(0.0, node.regret[i] + by_action[a][h] - value[h]);
            node.total[i] += iteration_ * mine[h] * play[i];
        }
    return value;
}

// What each hand is worth against the opponent's final strategy, either by following our own final
// strategy or by playing the best possible response to theirs.
Solver::Values Solver::evaluate(int id, int player, const Values& theirs, Mode mode) const {
    const Node& node = nodes_[id];
    if (node.kind == Node::FOLD) return fold_values(node, player, theirs);
    if (node.kind == Node::SHOWDOWN) return showdown_values(node, player, theirs);

    size_t actions = node.actions.size(), hands = spot_.range[node.player].size();
    Values play = strategy(id), value(spot_.range[player].size(), 0), reach(hands);
    for (size_t a = 0; a < actions; a++) {
        if (node.player != player) {
            for (size_t h = 0; h < hands; h++) reach[h] = theirs[h] * play[a * hands + h];
            Values v = evaluate(node.next[a], player, reach, mode);
            for (size_t h = 0; h < v.size(); h++) value[h] += v[h];
        } else {
            Values v = evaluate(node.next[a], player, theirs, mode);
            for (size_t h = 0; h < hands; h++) {
                if (mode == FOLLOW) value[h] += play[a * hands + h] * v[h];
                else value[h] = a == 0 ? v[h] : std::max(value[h], v[h]);
            }
        }
    }
    return value;
}

// For each of our hands, the total weight of the opponent hands that don't share a card with it:
// add up all their hands and take away the ones that do.
Solver::Values Solver::possible(int player, const Values& theirs) const {
    const auto &us = spot_.range[player], &them = spot_.range[1 - player];
    double all = 0, with_card[52] = {};
    for (size_t j = 0; j < them.size(); j++) {
        all += theirs[j];
        with_card[them[j].a] += theirs[j];
        with_card[them[j].b] += theirs[j];
    }
    Values weight(us.size());
    for (size_t h = 0; h < us.size(); h++) {
        // The identical hand was taken away twice, once for each card, so add it back
        double twice = same_[player][h] >= 0 ? theirs[same_[player][h]] : 0;
        weight[h] = all - with_card[us[h].a] - with_card[us[h].b] + twice;
    }
    return weight;
}

// Someone folded, so each of our hands wins or loses the same amount against every opponent hand.
Solver::Values Solver::fold_values(const Node& node, int player, const Values& theirs) const {
    double amount = spot_.pot / 2 + node.put_in[node.player];  // what the folder gives up
    if (node.player == player) amount = -amount;
    Values value = possible(player, theirs);
    for (double& v : value) v *= amount;
    return value;
}

// Cards are shown. Comparing every pair of hands would take 1081 x 1081 steps. Instead, walk both
// ranges from weakest to strongest while keeping a running total of the hands we beat, then walk
// back from the strongest for the hands that beat us.
Solver::Values Solver::showdown_values(const Node& node, int player, const Values& theirs) const {
    const auto &us = spot_.range[player], &them = spot_.range[1 - player];
    const auto &our_order = order_[player], &their_order = order_[1 - player];
    const auto &ours = strength_[player], &other = strength_[1 - player];
    double amount = spot_.pot / 2 + node.put_in[0];  // both players have put in the same
    Values value(us.size(), 0);

    auto walk = [&](auto ours_begin, auto ours_end, auto theirs_begin, auto theirs_end, int sign) {
        double all = 0, with_card[52] = {};
        auto j = theirs_begin;
        for (auto i = ours_begin; i != ours_end; ++i) {
            for (; j != theirs_end && sign * (ours[*i] - other[*j]) > 0; ++j) {
                all += theirs[*j];
                with_card[them[*j].a] += theirs[*j];
                with_card[them[*j].b] += theirs[*j];
            }
            // The identical hand always ties, so it is never in these totals
            value[*i] += sign * amount * (all - with_card[us[*i].a] - with_card[us[*i].b]);
        }
    };
    walk(our_order.begin(), our_order.end(), their_order.begin(), their_order.end(), 1);
    walk(our_order.rbegin(), our_order.rend(), their_order.rbegin(), their_order.rend(), -1);
    return value;
}

Solver::Values Solver::weights(int player) const {
    Values w;
    for (const Hand& h : spot_.range[player]) w.push_back(h.weight);
    return w;
}

// Total weight of every possible deal, leaving out deals where both players hold the same card.
double Solver::total_weight() const {
    double total = 0;
    for (const Hand& x : spot_.range[0])
        for (const Hand& y : spot_.range[1])
            if (x.a != y.a && x.a != y.b && x.b != y.a && x.b != y.b) total += x.weight * y.weight;
    return total;
}

double Solver::exploitability() const {
    double sum = 0;
    for (int p = 0; p < 2; p++) {
        Values best = evaluate(0, p, weights(1 - p), BEST_RESPONSE), w = weights(p);
        sum += std::inner_product(best.begin(), best.end(), w.begin(), 0.0);
    }
    return sum / total_weight() / 2;
}

double Solver::expected_value(int player) const {
    Values v = evaluate(0, player, weights(1 - player), FOLLOW), w = weights(player);
    return spot_.pot / 2 + std::inner_product(v.begin(), v.end(), w.begin(), 0.0) / total_weight();
}

std::vector<double> Solver::expected_values(int player) const {
    Values v = evaluate(0, player, weights(1 - player), FOLLOW);
    for (size_t h = 0; h < v.size(); h++) {
        const Hand& x = spot_.range[player][h];
        double possible = 0;
        for (const Hand& y : spot_.range[1 - player])
            if (x.a != y.a && x.a != y.b && x.b != y.a && x.b != y.b) possible += y.weight;
        v[h] = possible > 0 ? spot_.pot / 2 + v[h] / possible : 0;
    }
    return v;
}

std::vector<double> Solver::strategy(int id) const {
    const Node& node = nodes_[id];
    size_t actions = node.actions.size(), hands = spot_.range[node.player].size();
    Values play(node.total);
    for (size_t h = 0; h < hands; h++) {
        double sum = 0;
        for (size_t a = 0; a < actions; a++) sum += play[a * hands + h];
        for (size_t a = 0; a < actions; a++)
            play[a * hands + h] = sum > 0 ? play[a * hands + h] / sum : 1.0 / double(actions);
    }
    return play;
}

// Finds how likely each hand of each player is to reach a node.
bool Solver::find_reach(int from, int target, Values reach[2]) const {
    if (from == target) return true;
    const Node& node = nodes_[from];
    if (node.kind != Node::DECISION) return false;
    Values play = strategy(from), before = reach[node.player];
    for (size_t a = 0; a < node.actions.size(); a++) {
        for (size_t h = 0; h < before.size(); h++) reach[node.player][h] = before[h] * play[a * before.size() + h];
        if (find_reach(node.next[a], target, reach)) return true;
    }
    reach[node.player] = before;
    return false;
}

std::vector<double> Solver::action_frequency(int id) const {
    const Node& node = nodes_[id];
    Values reach[2] = {weights(0), weights(1)}, play = strategy(id), often(node.actions.size(), 0);
    find_reach(0, id, reach);
    const auto &us = spot_.range[node.player], &them = spot_.range[1 - node.player];
    double sum = 0;
    for (size_t h = 0; h < us.size(); h++) {
        double possible = 0;  // opponent hands that don't overlap with this one
        for (size_t j = 0; j < them.size(); j++)
            if (us[h].a != them[j].a && us[h].a != them[j].b && us[h].b != them[j].a && us[h].b != them[j].b)
                possible += reach[1 - node.player][j];
        double w = reach[node.player][h] * possible;
        sum += w;
        for (size_t a = 0; a < often.size(); a++) often[a] += w * play[a * us.size() + h];
    }
    for (double& f : often) f = sum > 0 ? f / sum : 0;
    return often;
}

std::vector<double> Solver::action_values(int id) const {
    const Node& node = nodes_[id];
    Values reach[2] = {weights(0), weights(1)}, all;
    find_reach(0, id, reach);
    const Values& theirs = reach[1 - node.player];
    Values weight = possible(node.player, theirs);
    for (int next : node.next) {
        Values v = evaluate(next, node.player, theirs, FOLLOW);
        for (size_t h = 0; h < v.size(); h++) all.push_back(weight[h] > 1e-12 ? v[h] / weight[h] : 0);
    }
    return all;
}

std::vector<double> Solver::equity(int id) const {
    int player = nodes_[id].player;
    Values reach[2] = {weights(0), weights(1)};
    find_reach(0, id, reach);
    const Values& theirs = reach[1 - player];
    Node showdown{Node::SHOWDOWN, player, {0, 0}, {}, {}, {}, {}};
    Values weight = possible(player, theirs), chance = showdown_values(showdown, player, theirs);
    for (size_t h = 0; h < chance.size(); h++)
        chance[h] = weight[h] > 1e-12 ? 0.5 + chance[h] / weight[h] / spot_.pot : 0.5;
    return chance;
}

std::vector<double> Solver::leaf_values(int id, int player, const std::vector<double>& theirs) const {
    const Node& node = nodes_[id];
    return node.kind == Node::FOLD ? fold_values(node, player, theirs) : showdown_values(node, player, theirs);
}
