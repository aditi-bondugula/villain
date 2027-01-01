#include "profiler.hpp"

#include <algorithm>
#include <cmath>

namespace {
// For each level of carelessness: the mistake size, in pots, that is made about a third as often as
// a free one, and how much of the time the player acts at random before cost comes into it.
const double TEMPTED[] = {0.05, 0.15, 0.4}, RANDOM[] = {0.05, 0.15, 0.3};
const double SPREAD = 1;     // how far the dials usually are from zero, before we see any hands
const double MATTERS = 0.5;  // smaller leans than this aren't called a leak

bool overlap(const Hand& x, const Hand& y) { return x.a == y.a || x.a == y.b || x.b == y.a || x.b == y.b; }
}  // namespace

OpponentModel::OpponentModel(const Solver& solver, int seat) : solver_(solver), seat_(seat) {
    for (size_t id = 0; id < solver.nodes().size(); id++) {
        const Node& node = solver.nodes()[id];
        if (node.kind != Node::DECISION || node.player != seat) continue;
        NodeInfo info{solver.strategy(int(id)), solver.action_values(int(id)), {}};
        size_t size = hands().size();
        for (size_t h = 0; h < size; h++) {
            double best = -1e300;
            for (size_t a = 0; a < node.actions.size(); a++) best = std::max(best, info.cost[a * size + h]);
            for (size_t a = 0; a < node.actions.size(); a++)
                info.cost[a * size + h] = (best - info.cost[a * size + h]) / solver.spot().pot;
        }
        for (double e : solver.equity(int(id))) info.weak.push_back(e < 0.5);
        nodes_[int(id)] = info;
    }
}

// Start from equilibrium play mixed with a little randomness, make costly mistakes rarer, then lean
// by the dials. So an overfolder gives up close decisions far more than ones that cost a lot.
std::vector<double> OpponentModel::play(int id, Dials dials) const {
    const NodeInfo& info = nodes_.at(id);
    const Node& node = solver_.nodes()[id];
    size_t size = hands().size(), actions = node.actions.size();
    bool facing_bet = node.actions[0] == "fold";
    double tempted = TEMPTED[dials.careless], random = RANDOM[dials.careless];
    double fold = std::exp(dials.fold / 2), bluff = std::exp(dials.bluff);
    std::vector<double> chance(actions * size);
    for (size_t h = 0; h < size; h++) {
        double sum = 0;
        for (size_t a = 0; a < actions; a++) {
            size_t i = a * size + h;
            double odds = ((1 - random) * info.usual[i] + random / double(actions)) * std::exp(-info.cost[i] / tempted);
            if (facing_bet && a == 0) odds *= fold;  // together these two shift fold against call
            if (facing_bet && a == 1) odds /= fold;
            if (a >= (facing_bet ? 2u : 1u) && info.weak[h]) odds *= bluff;
            sum += chance[i] = odds;
        }
        for (size_t a = 0; a < actions; a++) chance[a * size + h] /= sum;
    }
    return chance;
}

const std::vector<float>& OpponentModel::line_chance(const Line& line) const {
    auto found = seen_.find(line);
    if (found != seen_.end()) return found->second;
    size_t size = hands().size();
    std::vector<float> chance(Grid::CELLS * size, 1);
    for (int c = 0; c < Grid::CELLS; c++)
        for (auto [node, action] : line) {
            auto p = play(node, Grid::cell(c));
            for (size_t h = 0; h < size; h++) chance[c * size + h] *= float(p[action * size + h]);
        }
    return seen_[line] = std::move(chance);
}

std::string leak_name(Leak leak) {
    switch (leak) {
        case Leak::OVERFOLDS: return "overfolds";
        case Leak::CALLS_TOO_MUCH: return "calls too much";
        case Leak::NEVER_BLUFFS: return "bluffs too little";
        default: return "bluffs too much";
    }
}

Profiler::Profiler(std::vector<double> change_rates) : rates_(std::move(change_rates)), belief_(Grid::CELLS) {
    double sum = 0;
    for (int c = 0; c < Grid::CELLS; c++) {
        Dials d = Grid::cell(c);
        sum += belief_[c] = std::exp(-(d.fold * d.fold + d.bluff * d.bluff) / (2 * SPREAD * SPREAD));
    }
    for (double& b : belief_) b /= sum;
    start_ = belief_;
    for (double& b : belief_) b /= double(rates_.size());
    by_rate_.assign(rates_.size(), belief_);  // every rate is equally likely to begin with
    belief_ = start_;
}

// Bayes' rule: multiply each belief by how likely it made what we just saw. This also deals with
// seeing only the hands that reach showdown, because hands we don't see still count as evidence.
void Profiler::watch(const OpponentModel& model, const Line& line, const Hand& ours, int shown) {
    const auto& chance = model.line_chance(line);
    const auto& hands = model.hands();
    std::vector<float> weight(hands.size(), 0);
    for (size_t h = 0; h < hands.size(); h++)
        if ((shown < 0 || int(h) == shown) && !overlap(hands[h], ours)) weight[h] = float(hands[h].weight);
    std::vector<float> likely(Grid::CELLS, 0);
    for (int c = 0; c < Grid::CELLS; c++) {
        const float* p = &chance[c * hands.size()];
        if (shown >= 0) likely[c] = weight[shown] * p[shown];
        else for (size_t h = 0; h < hands.size(); h++) likely[c] += weight[h] * p[h];
    }
    double sum = 0;
    auto next = by_rate_;
    for (size_t r = 0; r < rates_.size(); r++) {
        double share = 0;
        for (double b : next[r]) share += b;
        for (int c = 0; c < Grid::CELLS; c++) {
            next[r][c] += rates_[r] * (share * start_[c] - next[r][c]);  // they may have just changed
            sum += next[r][c] *= likely[c];
        }
    }
    if (!(sum > 0)) return;  // impossible under every setting, so there is nothing to learn
    std::fill(belief_.begin(), belief_.end(), 0);
    for (auto& one : next)
        for (int c = 0; c < Grid::CELLS; c++) belief_[c] += one[c] /= sum;
    by_rate_ = next;
}

double Profiler::chance(Leak leak) const {
    double sum = 0;
    for (int c = 0; c < Grid::CELLS; c++) {
        Dials d = Grid::cell(c);
        double past = leak == Leak::OVERFOLDS        ? d.fold
                      : leak == Leak::CALLS_TOO_MUCH ? -d.fold
                      : leak == Leak::NEVER_BLUFFS   ? -d.bluff
                                                     : d.bluff;
        if (past > MATTERS + 1e-9) sum += belief_[c];
    }
    return sum;
}

Dials Profiler::average() const {
    Dials mean;
    for (int c = 0; c < Grid::CELLS; c++) {
        mean.fold += belief_[c] * Grid::cell(c).fold;
        mean.bluff += belief_[c] * Grid::cell(c).bluff;
    }
    return mean;
}

void Profiler::interval(Dials& low, Dials& high) const {
    std::vector<double> one[2] = {std::vector<double>(Grid::SIDE), std::vector<double>(Grid::SIDE)};
    for (int c = 0; c < Grid::CELLS; c++) {
        one[0][c / Grid::LEVELS / Grid::SIDE] += belief_[c];
        one[1][c / Grid::LEVELS % Grid::SIDE] += belief_[c];
    }
    auto point = [](const std::vector<double>& p, double at) {
        double sum = 0;
        for (int i = 0; i < Grid::SIDE; i++)
            if ((sum += p[i]) >= at) return Grid::setting(i);
        return Grid::setting(Grid::SIDE - 1);
    };
    low = {point(one[0], 0.05), point(one[1], 0.05)};
    high = {point(one[0], 0.95), point(one[1], 0.95)};
}

std::vector<double> Profiler::range(const OpponentModel& model, const Line& line, const Hand& ours) const {
    const auto& chance = model.line_chance(line);
    const auto& hands = model.hands();
    std::vector<double> out(hands.size(), 0);
    double sum = 0;
    for (size_t h = 0; h < hands.size(); h++) {
        if (overlap(hands[h], ours)) continue;
        for (int c = 0; c < Grid::CELLS; c++) out[h] += belief_[c] * chance[c * hands.size() + h];
        sum += out[h] *= hands[h].weight;
    }
    if (sum > 0)
        for (double& p : out) p /= sum;
    return out;
}

// Someone who has already bet is more likely to be a player who bets a lot. So the guess at each node
// weighs the beliefs by how well they explain the actions that lead there.
Strategy Profiler::strategy(const OpponentModel& model) const {
    const auto& nodes = model.solver().nodes();
    size_t size = model.hands().size();
    auto chance = [&](const Line& line) {
        std::vector<double> sum(size, 0);
        const auto& p = model.line_chance(line);
        for (int c = 0; c < Grid::CELLS; c++)
            for (size_t h = 0; h < size; h++) sum[h] += belief_[c] * p[c * size + h];
        return sum;
    };
    Strategy all;
    std::vector<std::pair<int, Line>> todo{{0, {}}};
    while (!todo.empty()) {
        auto [id, line] = todo.back();
        todo.pop_back();
        const Node& node = nodes[id];
        if (node.kind != Node::DECISION) continue;
        auto before = node.player == model.seat() ? chance(line) : std::vector<double>();
        for (size_t a = 0; a < node.actions.size(); a++) {
            Line next = line;
            if (node.player == model.seat()) {
                next.push_back({id, int(a)});
                auto after = chance(next);
                for (size_t h = 0; h < size; h++) all[id].push_back(after[h] / before[h]);
            }
            todo.push_back({node.next[a], next});
        }
    }
    return all;
}

double Profiler::spread() const {
    Dials mean = average();
    double sum = 0;
    for (int c = 0; c < Grid::CELLS; c++) {
        Dials d = Grid::cell(c);
        sum += belief_[c] * ((d.fold - mean.fold) * (d.fold - mean.fold) + (d.bluff - mean.bluff) * (d.bluff - mean.bluff));
    }
    return std::sqrt(sum);
}

double Profiler::trust() const {
    static const double start = Profiler().spread();
    return std::max(0.0, 1 - spread() / start);
}
