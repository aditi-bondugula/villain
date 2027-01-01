// Learns how an opponent differs from equilibrium by watching them play.
//
// An opponent is described by three dials:
//   fold     how much they lean toward folding over calling. +1 multiplies the odds by e, about 2.7
//   bluff    the same for betting and raising with weak hands
//   careless how little the cost of a mistake puts them off, from 0 (careful) to 2
// All at zero is close to equilibrium. The profiler keeps a probability for every combination of
// settings and updates all of them with Bayes' rule after each hand. Usually the opponent's cards
// are never shown, so it adds up every hand they could have held.
#pragma once
#include <map>

#include "solver.hpp"

struct Dials {
    double fold = 0, bluff = 0;
    int careless = 0;
};

// The settings the profiler considers: fold and bluff from -3 to 3, at three levels of carelessness.
struct Grid {
    static constexpr int SIDE = 17, LEVELS = 3, CELLS = SIDE * SIDE * LEVELS;
    static constexpr double STEP = 0.375;
    static double setting(int i) { return (i - SIDE / 2) * STEP; }
    static Dials cell(int c) { return {setting(c / LEVELS / SIDE), setting(c / LEVELS % SIDE), c % LEVELS}; }
};

// One decision the opponent made: which node of the betting tree, and which action they took there.
using Decision = std::pair<int, int>;
using Line = std::vector<Decision>;
// How a player acts everywhere they might have to: node to [action * hands + hand].
using Strategy = std::map<int, std::vector<double>>;

// How an opponent in one seat of a solved spot plays, for any setting of the dials.
class OpponentModel {
public:
    OpponentModel(const Solver& solver, int seat);

    // Chance of each action with each hand at a node: [action * hands + hand].
    std::vector<double> play(int node, Dials dials) const;
    // Chance that each hand takes this line, for every cell of the grid: [cell * hands + hand].
    const std::vector<float>& line_chance(const Line& line) const;

    const std::vector<Hand>& hands() const { return solver_.spot().range[seat_]; }
    // Whether each hand is behind the range it is up against at a node, so that betting it is a bluff.
    const std::vector<char>& weak(int node) const { return nodes_.at(node).weak; }
    const Solver& solver() const { return solver_; }
    int seat() const { return seat_; }

private:
    struct NodeInfo {
        std::vector<double> usual, cost;  // equilibrium play, and what each action gives up in pots
        std::vector<char> weak;
    };
    const Solver& solver_;
    int seat_;
    std::map<int, NodeInfo> nodes_;
    mutable std::map<Line, std::vector<float>> seen_;  // lines worked out so far
};

enum class Leak { OVERFOLDS, CALLS_TOO_MUCH, NEVER_BLUFFS, BLUFFS_TOO_MUCH };
inline const Leak LEAKS[] = {Leak::OVERFOLDS, Leak::CALLS_TOO_MUCH, Leak::NEVER_BLUFFS, Leak::BLUFFS_TOO_MUCH};
std::string leak_name(Leak leak);

class Profiler {
public:
    // Starts from the belief that most players are near equilibrium. change_rates lists how often,
    // per hand, the opponent might switch to a new style. With more than one, the profiler learns
    // which rate fits this opponent. At zero, they never change and no evidence ever fades.
    explicit Profiler(std::vector<double> change_rates = {0});

    // Learn from one finished hand. ours is the hand we held. shown is the position of the
    // opponent's hand in their range, or -1 if we never saw it.
    void watch(const OpponentModel& model, const Line& line, const Hand& ours, int shown);

    // How sure we are of a leak: the chance that the dial is past 0.5 in that direction,
    // which means at least 1.6 times the usual odds.
    double chance(Leak leak) const;
    Dials average() const;  // fold and bluff only
    // The middle 90% of what we believe about the fold and bluff dials.
    void interval(Dials& low, Dials& high) const;
    // The hands the opponent could hold right now, given their actions so far this hand.
    std::vector<double> range(const OpponentModel& model, const Line& line, const Hand& ours) const;
    // Our best guess of how they play the whole spot, averaged over everything we still believe.
    Strategy strategy(const OpponentModel& model) const;
    // How much to rely on that guess, from 0 (no evidence yet) to 1 (certain): how far the evidence
    // has narrowed the dials down compared with where we started.
    double trust() const;

    const std::vector<double>& belief() const { return belief_; }  // one probability per grid cell

private:
    double spread() const;
    std::vector<double> rates_, start_;
    std::vector<std::vector<double>> by_rate_;  // what we believe under each rate. All of them together sum to 1
    std::vector<double> belief_;                // the same, added up over the rates
};
