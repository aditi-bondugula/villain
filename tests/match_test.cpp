// Tests for playing full matches. Run with: make test
#include <cmath>
#include <cstdio>
#include <numeric>

#include "bots.hpp"
#include "villain.hpp"

int failed = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) failed++;
}
bool near(double a, double b, double by) { return std::abs(a - b) < by; }

int main() {
    Spot spot;
    for (auto card : {"Ks", "8d", "5c", "3h", "2d"}) spot.board.push_back(parse_card(card));
    spot.range[0] = parse_range("22+,A9s+,KTs+,QTs+,JTs,T9s,98s,76s,AJo+", spot.board);
    spot.range[1] = parse_range("22+,A8s+,K9s+,QTs+,J9s+,T9s,97s,64s,ATo+", spot.board);
    Solver solver(spot);
    solver.run(500);
    OpponentModel model(solver, 1);
    Table table(model);
    auto bot = [&](Bot b) { return full_strategy(model, [&](int node) { return bot_play(b, model, node); }); };
    Strategy station = bot(Bot::CALLING_STATION), folder = bot(Bot::OVERFOLDER);

    // The dealer and the exact maths are separate code, so they check each other
    std::mt19937 random(1);
    Strategy ours = respond(solver, 1, station, 1, 300);
    const int HANDS = 200000;
    double sum = 0, squares = 0;
    for (int i = 0; i < HANDS; i++) {
        double won = table.play(station, random, &ours).won;
        sum += won, squares += won * won;
    }
    double mean = sum / HANDS, error = std::sqrt((squares / HANDS - mean * mean) / HANDS);
    check(near(spot.pot / 2 + mean, value(solver, 0, ours, station), 4 * error), "chips won over 200,000 dealt hands match the exact value");

    auto watch = [&](Profiler& profiler, const Strategy& opponent, int hands) {
        for (int i = 0; i < hands; i++) {
            PlayedHand h = table.play(opponent, random);
            profiler.watch(model, h.line, h.ours, h.shown ? h.theirs : -1);
        }
    };
    Profiler stubborn, flexible(Villain::usual_rates());
    check(near(flexible.trust(), 0, 1e-9), "allowing for changes doesn't affect the starting belief");
    watch(stubborn, station, 1000);
    // An odd hand can look like a change of style, so judge it on the average and not on one moment
    watch(flexible, station, 300);
    double sure = 0;
    for (int i = 0; i < 70; i++) {
        watch(flexible, station, 10);
        sure += flexible.chance(Leak::CALLS_TOO_MUCH) / 70;
    }
    check(sure > 0.8, "still finds a calling station when they might change");
    watch(stubborn, folder, 300);
    watch(flexible, folder, 300);
    check(flexible.chance(Leak::CALLS_TOO_MUCH) < 0.5, "drops the old read after the opponent changes style");
    check(flexible.average().fold > stubborn.average().fold, "adapts faster than a profiler that never forgets");
    const auto& belief = flexible.belief();
    check(near(std::accumulate(belief.begin(), belief.end(), 0.0), 1, 1e-9), "beliefs still add up to 1");

    Villain villain;
    check(near(value(solver, 0, villain.play(model), folder), value(solver, 0, equilibrium(solver, 0), folder), 0.5),
          "villain starts out playing equilibrium");
    double wins = 0;
    for (int i = 1; i <= 1000; i++) {
        PlayedHand h = table.play(station, random);
        villain.watch(model, h.line, h.ours, h.shown ? h.theirs : -1);
        if (i % 50 == 0) wins += value(solver, 0, villain.play(model), station) / 20;
    }
    check(wins > value(solver, 0, equilibrium(solver, 0), station) + 1, "and wins more than equilibrium over a match");

    std::printf("\n%s\n", failed ? "Some tests failed" : "All match tests passed");
    return failed ? 1 : 0;
}
