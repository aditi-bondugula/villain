// Finds the equilibrium (GTO) strategy for a heads-up river spot with CFR+.
//
// Player 0 is out of position (acts first), player 1 is in position.
// Money is measured from the middle: each player is treated as owning half the starting pot,
// so the game is zero-sum. expected_value() adds that half back.
#pragma once
#include "range.hpp"

struct Spot {
    std::vector<Card> board;             // the 5 board cards
    double pot = 100, stack = 200;       // chips in the middle, and chips each player has left
    std::vector<double> bets{0.5, 1.0};  // bet and raise sizes, as a share of the pot
    bool all_in = true;                  // also allow all-in at any time
    std::vector<Hand> range[2];
};

struct Node {
    enum Kind { DECISION, FOLD, SHOWDOWN } kind;
    int player;        // who acts. At a FOLD, who folded
    double put_in[2];  // chips each player has added on the river so far
    std::vector<std::string> actions;
    std::vector<int> next;                  // the node each action leads to
    std::vector<double> regret, total;      // [action * hands + hand]
};

class Solver {
public:
    explicit Solver(Spot spot);

    void run(int iterations);

    // How many chips per hand a perfect opponent could win from this strategy, averaged over both
    // seats. This is computed exactly. Zero means equilibrium.
    double exploitability() const;

    // Average chips a player collects per hand when both follow the strategy.
    double expected_value(int player) const;
    // The same for each hand in the range, given the opponent's cards can't overlap with it.
    std::vector<double> expected_values(int player) const;

    // The final strategy at a node: [action * hands + hand], and the actions of each hand sum to 1.
    std::vector<double> strategy(int node) const;
    // How often a player's whole range takes each action, given how it reaches the node.
    std::vector<double> action_frequency(int node) const;

    // What each action is worth to each hand at a node, in chips measured from the middle, when
    // everyone follows the strategy afterwards: [action * hands + hand].
    std::vector<double> action_values(int node) const;
    // Each hand's chance of winning at showdown against the hands the opponent gets to this node with.
    std::vector<double> equity(int node) const;

    // Building blocks for playing other strategies on the same tree (see exploit.cpp).
    // What each hand is worth where the hand ends, times the chance the opponent gets there.
    std::vector<double> leaf_values(int node, int player, const std::vector<double>& theirs) const;
    std::vector<double> weights(int player) const;  // the weight of each hand in a range
    double total_weight() const;                    // the weight of every possible deal

    const std::vector<Node>& nodes() const { return nodes_; }
    const Spot& spot() const { return spot_; }

private:
    using Values = std::vector<double>;  // one number per hand

    int build(int player, double mine, double theirs, bool can_check_back);
    Values regret_matching(const Node& node) const;
    Values update(int node, int player, const Values& mine, const Values& theirs);
    enum Mode { BEST_RESPONSE, FOLLOW };
    Values evaluate(int node, int player, const Values& theirs, Mode mode) const;
    Values possible(int player, const Values& theirs) const;
    Values fold_values(const Node& node, int player, const Values& theirs) const;
    Values showdown_values(const Node& node, int player, const Values& theirs) const;
    bool find_reach(int from, int target, Values reach[2]) const;

    Spot spot_;
    std::vector<Node> nodes_;
    std::vector<int> strength_[2];  // strength of each hand on this board
    std::vector<int> order_[2];     // hands from weakest to strongest
    std::vector<int> same_[2];      // position of the identical hand in the other range, or -1
    int iteration_ = 0;
};
