// Run with: make test
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>

#include "solver.hpp"

int failed = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) failed++;
}
bool near(double a, double b, double by) { return std::abs(a - b) < by; }

std::vector<Card> cards(const std::string& text) {
    std::vector<Card> out;
    for (size_t i = 0; i < text.size(); i += 2) out.push_back(parse_card(text.substr(i, 2)));
    return out;
}
int best(const std::string& text) {
    auto c = cards(text);
    return strength(c.data(), int(c.size()));
}

// Deals every possible hand and counts each type. The right counts are well known.
void test_every_hand(int size, const std::vector<long>& expected) {
    std::vector<long> count(9, 0);
    Card c[7];
    std::function<void(int, int)> deal = [&](int depth, int from) {
        if (depth == size) { count[strength(c, size) >> 20]++; return; }
        for (c[depth] = from; c[depth] < 52; c[depth]++) deal(depth + 1, c[depth] + 1);
    };
    deal(0, 0);
    check(count == expected, "counts of all " + std::to_string(size) + "-card hands match the known totals");
}

void test_hand_order() {
    check(best("AhKhQhJhTh2c3d") > best("9h8h7h6h5hAcAd"), "a royal flush beats a lower straight flush");
    check(best("Ah2c3d4s5hKcQd") < best("2c3d4s5h6hKcQd"), "A2345 is the lowest straight");
    check(best("AhAcKdKsQh2c2d") == best("AsAdKhKcQd3s3h"), "a third pair doesn't matter");
    check(best("AhAcAdKsKh2c3d") > best("KdKcKsAhAc2c3d"), "aces full beats kings full");
}

void test_ranges() {
    auto size = [](const std::string& text) { return parse_range(text, {}).size(); };
    check(size("random") == 1326, "there are 1326 hands");
    check(parse_range("random", cards("Ks8d5c3h2d")).size() == 1081, "and 1081 once 5 board cards are out");
    check(size("QQ+") == 18 && size("AKs") == 4 && size("AKo") == 12 && size("AK") == 16, "hand types have the right sizes");
    check(size("A5s-A2s") == 16 && size("KTo+") == 36 && size("99-66") == 24, "spans have the right sizes");
    check(parse_range("AhKh:0.25", {})[0].weight == 0.25, "weights are read");
    int errors = 0;
    for (auto bad : {"AKz", "AhAh", "QQ:2", "ZZ", "A5s-K2s", "QQs"})
        try { parse_range(bad, {}); } catch (const std::invalid_argument&) { errors++; }
    check(errors == 6, "bad ranges are refused");
}

// The textbook spot: a bettor has either the best hand or nothing, the caller beats only the bluffs.
// With a pot-sized bet, theory says bluff once for every two value bets, and call half the time.
void test_textbook_bluffing() {
    Spot spot;
    spot.board = cards("KsKd8h5c2s");
    spot.pot = spot.stack = 100;
    spot.bets = {1};
    spot.range[0] = parse_range("KhKc,4h3h,4d3d", spot.board);
    spot.range[1] = parse_range("AcAd", spot.board);
    Solver s(spot);
    s.run(5000);
    auto bet = s.strategy(0);   // hands are sorted by card: 4d3d, 4h3h, KhKc
    int facing_bet = s.nodes()[0].next[1];
    auto call = s.strategy(facing_bet);
    check(near(bet[3 + 2], 1, 0.01), "always bets the best hand");
    check(near(bet[3 + 0] + bet[3 + 1], 0.5, 0.02), "bluffs once for every two value bets");
    check(near(call[1], 0.5, 0.02), "calls a pot-sized bet half the time");
    check(near(s.expected_value(0), 50, 0.5), "the bettor's profit matches theory");
}

// Recomputes the value of the strategy the slow, obvious way: every deal, one at a time.
double slow_value(const Solver& s, int id, size_t x, size_t y) {
    const Node& n = s.nodes()[id];
    double half = s.spot().pot / 2;
    if (n.kind == Node::FOLD) return (n.player == 0 ? -1 : 1) * (half + n.put_in[n.player]);
    const Hand hands[2] = {s.spot().range[0][x], s.spot().range[1][y]};
    if (n.kind == Node::SHOWDOWN) {
        int made[2];
        for (int p = 0; p < 2; p++) {
            Card c[7] = {hands[p].a, hands[p].b};
            std::copy(s.spot().board.begin(), s.spot().board.end(), c + 2);
            made[p] = strength(c, 7);
        }
        return made[0] == made[1] ? 0 : (made[0] > made[1] ? 1 : -1) * (half + n.put_in[0]);
    }
    auto play = s.strategy(id);
    size_t size = s.spot().range[n.player].size(), h = n.player ? y : x;
    double value = 0;
    for (size_t a = 0; a < n.actions.size(); a++) value += play[a * size + h] * slow_value(s, n.next[a], x, y);
    return value;
}

void test_fast_maths_matches_slow_maths() {
    std::mt19937 random(7);
    bool same = true, zero_sum = true, never_negative = true;
    for (int trial = 0; trial < 10; trial++) {
        Spot spot;
        while (spot.board.size() < 5) {
            Card c = int(random() % 52);
            if (std::find(spot.board.begin(), spot.board.end(), c) == spot.board.end()) spot.board.push_back(c);
        }
        spot.stack = 150;
        for (auto& range : spot.range)
            for (Hand h : parse_range("random", spot.board))
                if (random() % 40 == 0) h.weight = (1 + random() % 4) / 4.0, range.push_back(h);
        Solver s(spot);
        s.run(5);
        double sum = 0, total = 0;
        for (size_t x = 0; x < spot.range[0].size(); x++)
            for (size_t y = 0; y < spot.range[1].size(); y++) {
                Hand p = spot.range[0][x], q = spot.range[1][y];
                if (p.a == q.a || p.a == q.b || p.b == q.a || p.b == q.b) continue;
                sum += p.weight * q.weight * slow_value(s, 0, x, y);
                total += p.weight * q.weight;
            }
        same &= near(s.expected_value(0), 50 + sum / total, 1e-9);
        zero_sum &= near(s.expected_value(0) + s.expected_value(1), 100, 1e-9);
        never_negative &= s.exploitability() >= 0;
    }
    check(same, "fast showdown maths matches checking every deal, on 10 random spots");
    check(zero_sum, "the two players' shares add up to the pot");
    check(never_negative, "exploitability is never negative");
}

void test_full_ranges_converge() {
    Spot spot;
    spot.board = cards("Ks8d5c3h2d");
    for (auto& range : spot.range) range = parse_range("random", spot.board);
    Solver s(spot);
    s.run(20);
    double early = s.exploitability();
    s.run(280);
    check(s.exploitability() < early / 10, "more passes make it harder to exploit");
    check(s.exploitability() < 0.1, "all 1081 hands: exploitable for under 0.1% of the pot after 300 passes");
}

int main() {
    test_hand_order();
    test_every_hand(5, {1302540, 1098240, 123552, 54912, 10200, 5108, 3744, 624, 40});
    test_every_hand(7, {23294460, 58627800, 31433400, 6461620, 6180020, 4047644, 3473184, 224848, 41584});
    test_ranges();
    test_textbook_bluffing();
    test_fast_maths_matches_slow_maths();
    test_full_ranges_converge();
    std::printf("\n%s\n", failed ? "Some tests failed" : "All tests passed");
    return failed ? 1 : 0;
}
