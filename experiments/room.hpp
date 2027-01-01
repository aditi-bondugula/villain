// The spots every experiment is played on: random boards, with the opponent in both seats.
#pragma once
#include <algorithm>
#include <memory>

#include "bots.hpp"

inline const char* OOP = "22+,A2s+,K9s+,QTs+,JTs,T9s,98s,87s,76s,ATo+,KJo+,QJo";
inline const char* IP = "22+,A2s+,K2s+,Q8s+,J8s+,T8s+,97s+,86s+,75s+,65s,A7o+,K9o+,QTo+,JTo";

// A mix of random boards with the opponent in both seats, so what it learns isn't about one board.
struct Room {
    std::vector<std::unique_ptr<Solver>> solvers;
    std::vector<std::unique_ptr<OpponentModel>> models;
    std::vector<Table> tables;

    Room(int boards, unsigned seed) {
        std::mt19937 random(seed);
        for (int b = 0; b < boards; b++) {
            Spot spot;
            while (spot.board.size() < 5) {
                Card c = int(random() % 52);
                if (std::find(spot.board.begin(), spot.board.end(), c) == spot.board.end()) spot.board.push_back(c);
            }
            spot.range[0] = parse_range(OOP, spot.board);
            spot.range[1] = parse_range(IP, spot.board);
            solvers.push_back(std::make_unique<Solver>(spot));
            solvers.back()->run(500);
            for (int seat = 0; seat < 2; seat++) {
                models.push_back(std::make_unique<OpponentModel>(*solvers.back(), seat));
                tables.emplace_back(*models.back());
            }
        }
    }

    template <class PlayAt>
    std::vector<Strategy> strategies(PlayAt play_at) const {
        std::vector<Strategy> all;
        for (auto& m : models) all.push_back(full_strategy(*m, [&](int node) { return play_at(*m, node); }));
        return all;
    }
};
