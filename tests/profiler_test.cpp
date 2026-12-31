// Tests for the opponent profiler. Run with: make test
#include <cmath>
#include <cstdio>
#include <numeric>

#include "bots.hpp"

int failed = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) failed++;
}
bool near(double a, double b, double by) { return std::abs(a - b) < by; }
double total(const std::vector<double>& v) { return std::accumulate(v.begin(), v.end(), 0.0); }
bool overlap(const Hand& x, const Hand& y) { return x.a == y.a || x.a == y.b || x.b == y.a || x.b == y.b; }

Spot small_spot() {
    Spot spot;
    for (auto card : {"Ks", "8d", "5c", "3h", "2d"}) spot.board.push_back(parse_card(card));
    spot.range[0] = parse_range("22+,A9s+,KTs+,QTs+,JTs,T9s,98s,76s,AJo+", spot.board);
    spot.range[1] = parse_range("22+,A8s+,K9s+,QTs+,J9s+,T9s,97s,64s,ATo+", spot.board);
    return spot;
}

void test_values_and_equity(const Solver& s) {
    // At the first decision, playing the strategy must be worth exactly what the solver says it is
    auto value = s.action_values(0), play = s.strategy(0), ev = s.expected_values(0);
    auto equity = s.equity(0);
    size_t size = ev.size();
    bool same = true, right = true;
    for (size_t h = 0; h < size; h++) {
        double sum = s.spot().pot / 2;
        for (size_t a = 0; a < s.nodes()[0].actions.size(); a++) sum += play[a * size + h] * value[a * size + h];
        same &= near(sum, ev[h], 1e-6);

        double won = 0, possible = 0;  // count the showdowns one at a time
        const Hand& x = s.spot().range[0][h];
        auto made = [&](const Hand& hand) {
            Card c[7] = {hand.a, hand.b};
            std::copy(s.spot().board.begin(), s.spot().board.end(), c + 2);
            return strength(c, 7);
        };
        for (const Hand& y : s.spot().range[1]) {
            if (overlap(x, y)) continue;
            possible += y.weight;
            won += y.weight * (made(x) > made(y) ? 1 : made(x) == made(y) ? 0.5 : 0);
        }
        right &= near(equity[h], won / possible, 1e-9);
    }
    check(same, "action values add up to each hand's expected value");
    check(right, "equity matches counting every showdown");
}

void test_model(const OpponentModel& model) {
    int facing_bet = model.solver().nodes()[0].next[1];
    size_t size = model.hands().size();
    auto often = [&](Dials d, bool weak_only) {  // how often they fold, or how often weak hands raise
        auto p = model.play(facing_bet, d);
        double sum = 0;
        for (size_t h = 0; h < size; h++) {
            if (!weak_only) sum += p[h];
            else if (model.weak(facing_bet)[h])
                for (size_t i = 2 * size + h; i < p.size(); i += size) sum += p[i];
        }
        return sum;
    };
    bool sums = true;
    for (int c = 0; c < Grid::CELLS; c += 50) {
        auto p = model.play(facing_bet, Grid::cell(c));
        for (size_t h = 0; h < size; h++) {
            double sum = 0;
            for (size_t i = h; i < p.size(); i += size) sum += p[i];
            sums &= near(sum, 1, 1e-9);
        }
    }
    check(sums, "every hand's action chances add up to 1");
    check(often({2, 0, 0}, false) > often({0, 0, 0}, false) && often({-2, 0, 0}, false) < often({0, 0, 0}, false), "the fold dial changes folding");
    check(often({0, 2, 0}, true) > often({0, 0, 0}, true) && often({0, -2, 0}, true) < often({0, 0, 0}, true), "the bluff dial changes bluffing");
}

Profiler after(Bot bot, const OpponentModel& model, int hands) {
    auto play = full_strategy(model, [&](int node) { return bot_play(bot, model, node); });
    Table table(model);
    std::mt19937 random(3);
    Profiler profiler;
    for (int i = 0; i < hands; i++) {
        PlayedHand h = table.play(play, random);
        profiler.watch(model, h.line, h.ours, h.shown ? h.theirs : -1);
    }
    return profiler;
}

void test_bayes(const OpponentModel& model) {
    // Check one update against Bayes' rule written out in full
    Line line{{model.solver().nodes()[0].next[1], 0}};  // facing the smallest bet, they fold
    Hand ours = model.solver().spot().range[0][0];
    Profiler before, profiler;
    profiler.watch(model, line, ours, -1);
    std::vector<double> right(Grid::CELLS, 0);
    for (int c = 0; c < Grid::CELLS; c++) {
        auto p = model.play(line[0].first, Grid::cell(c));
        for (size_t h = 0; h < model.hands().size(); h++)
            if (!overlap(model.hands()[h], ours)) right[c] += before.belief()[c] * model.hands()[h].weight * p[h];
    }
    double sum = total(right);
    bool same = true;
    for (int c = 0; c < Grid::CELLS; c++) same &= near(profiler.belief()[c], right[c] / sum, 1e-6);
    check(same, "one update matches Bayes' rule written out in full");
    check(near(total(profiler.belief()), 1, 1e-9), "beliefs add up to 1");
    check(profiler.chance(Leak::OVERFOLDS) > before.chance(Leak::OVERFOLDS), "seeing a fold makes overfolding more likely");
}

void test_range(const OpponentModel& model) {
    Line bet{{model.solver().nodes()[0].next[0], 1}};  // we check, they make the smallest bet
    Hand ours = model.solver().spot().range[0][0];
    auto weak_share = [&](const Profiler& profiler) {
        auto range = profiler.range(model, bet, ours);
        double sum = 0;
        for (size_t h = 0; h < range.size(); h++) sum += model.weak(bet[0].first)[h] ? range[h] : 0;
        return sum;
    };
    auto range = Profiler().range(model, bet, ours);
    bool blocked = true;
    for (size_t h = 0; h < range.size(); h++) blocked &= !overlap(model.hands()[h], ours) || range[h] == 0;
    check(near(total(range), 1, 1e-9) && blocked, "the range adds up to 1 and never uses our cards");
    check(weak_share(after(Bot::NEVER_BLUFFS, model, 300)) < weak_share(Profiler()) / 2, "a bet from someone who never bluffs means a stronger range");
}

int main() {
    Solver solver(small_spot());
    solver.run(500);
    OpponentModel model(solver, 1);
    test_values_and_equity(solver);
    test_model(model);
    test_bayes(model);
    test_range(model);
    check(after(Bot::OVERFOLDER, model, 3000).chance(Leak::OVERFOLDS) > 0.95, "finds the overfolder");
    check(after(Bot::CALLING_STATION, model, 1000).chance(Leak::CALLS_TOO_MUCH) > 0.95, "finds the calling station");
    check(after(Bot::NEVER_BLUFFS, model, 1000).chance(Leak::NEVER_BLUFFS) > 0.95, "finds the player who never bluffs");
    check(after(Bot::OVERBLUFFER, model, 3000).chance(Leak::BLUFFS_TOO_MUCH) > 0.95, "finds the overbluffer");
    std::printf("\n%s\n", failed ? "Some tests failed" : "All profiler tests passed");
    return failed ? 1 : 0;
}
