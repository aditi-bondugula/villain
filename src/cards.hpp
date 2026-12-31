// Cards and hand strength.
// A card is a number from 0 to 51: rank * 4 + suit, where rank 0 is a two and rank 12 is an ace.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

using Card = int;
inline const std::string RANKS = "23456789TJQKA", SUITS = "cdhs";

inline Card parse_card(const std::string& text) {
    if (text.size() == 2) {
        auto rank = RANKS.find(text[0]), suit = SUITS.find(text[1]);
        if (rank != std::string::npos && suit != std::string::npos) return int(rank * 4 + suit);
    }
    throw std::invalid_argument("not a card: '" + text + "' (write it like Ah or Td)");
}

inline std::string card_name(Card c) { return {RANKS[c / 4], SUITS[c % 4]}; }

enum Category { HIGH_CARD, PAIR, TWO_PAIR, TRIPS, STRAIGHT, FLUSH, FULL_HOUSE, QUADS, STRAIGHT_FLUSH };

namespace detail {
inline int top_bit(int mask) { return 31 - __builtin_clz(unsigned(mask)); }

// The highest card of the best straight in a set of ranks, or -1. An ace also counts as a one.
inline int straight_top(int ranks) {
    int with_low_ace = (ranks << 1) | (ranks >> 12 & 1);
    int run = with_low_ace & with_low_ace << 1 & with_low_ace << 2 & with_low_ace << 3 & with_low_ace << 4;
    return run ? top_bit(run) - 1 : -1;
}

// Pack the best `count` ranks into a number, best first, so that bigger always means better.
inline int best_ranks(int mask, int count) {
    int packed = 0;
    for (; count > 0; count--) {
        int r = mask ? top_bit(mask) : 0;
        packed = packed << 4 | r;
        mask &= ~(1 << r);
    }
    return packed;
}
}  // namespace detail

// Strength of the best 5-card hand in 5 to 7 cards. Bigger wins, equal ties.
inline int strength(const Card* cards, int n) {
    using namespace detail;
    int suit_ranks[4] = {}, count[13] = {};
    for (int i = 0; i < n; i++) {
        suit_ranks[cards[i] % 4] |= 1 << (cards[i] / 4);
        count[cards[i] / 4]++;
    }
    auto score = [](int category, int ranks) { return category << 20 | ranks; };

    int flush = 0;
    for (int ranks : suit_ranks)
        if (__builtin_popcount(unsigned(ranks)) >= 5) flush = ranks;
    if (flush) {
        int top = straight_top(flush);
        if (top >= 0) return score(STRAIGHT_FLUSH, top);
    }

    int any = 0, pairs = 0, trips = 0, quads = 0;  // sets of ranks held at least 1, 2, 3 and 4 times
    for (int r = 0; r < 13; r++) {
        if (count[r] >= 1) any |= 1 << r;
        if (count[r] >= 2) pairs |= 1 << r;
        if (count[r] >= 3) trips |= 1 << r;
        if (count[r] == 4) quads |= 1 << r;
    }
    if (quads) {
        int q = top_bit(quads);
        return score(QUADS, q << 4 | best_ranks(any & ~(1 << q), 1));
    }
    if (trips) {
        int t = top_bit(trips), rest = pairs & ~(1 << t);
        if (rest) return score(FULL_HOUSE, t << 4 | top_bit(rest));
    }
    if (flush) return score(FLUSH, best_ranks(flush, 5));
    int top = straight_top(any);
    if (top >= 0) return score(STRAIGHT, top);
    if (trips) {
        int t = top_bit(trips);
        return score(TRIPS, t << 8 | best_ranks(any & ~(1 << t), 2));
    }
    if (pairs) {
        int high = top_bit(pairs), rest = pairs & ~(1 << high);
        if (!rest) return score(PAIR, high << 12 | best_ranks(any & ~(1 << high), 3));
        int low = top_bit(rest);
        return score(TWO_PAIR, high << 8 | low << 4 | best_ranks(any & ~(1 << high) & ~(1 << low), 1));
    }
    return score(HIGH_CARD, best_ranks(any, 5));
}
