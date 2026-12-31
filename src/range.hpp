// A range: every two-card hand a player might hold, each with a weight from 0 to 1.
#pragma once
#include "cards.hpp"

struct Hand {
    Card a, b;  // a is the higher card
    double weight = 1;
    std::string name() const { return card_name(a) + card_name(b); }
};

// Reads text like "QQ+, AKs, A5s-A2s, KTo+, 7h6h, 55:0.5" (":0.5" means held half the time).
// "random" means any two cards. Hands that use a board card are left out.
std::vector<Hand> parse_range(const std::string& text, const std::vector<Card>& board);
