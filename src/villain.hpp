// villain as a player: it watches every hand, and keeps adjusting how it plays.
#pragma once
#include "exploit.hpp"

class Villain {
public:
    // It doesn't know whether an opponent ever switches style: never, or about every 1,000 hands.
    // Adding faster rates made it mistake odd hands for a switch more often, and barely noticed real ones sooner.
    static std::vector<double> usual_rates() { return {0, 0.001}; }

    // Going all in ignores how sure it is of its read, and is only here to compare against.
    explicit Villain(std::vector<double> change_rates = usual_rates(), bool all_in = false)
        : profiler_(std::move(change_rates)), all_in_(all_in) {}

    void watch(const OpponentModel& opponent, const Line& line, const Hand& ours, int shown) { profiler_.watch(opponent, line, ours, shown); }

    // How it wants to play this spot, given everything it has seen so far.
    Strategy play(const OpponentModel& opponent, int passes = 200) const {
        return respond(opponent.solver(), opponent.seat(), profiler_.strategy(opponent), all_in_ ? 1 : profiler_.trust(), passes);
    }

    const Profiler& profiler() const { return profiler_; }

private:
    Profiler profiler_;
    bool all_in_;
};
