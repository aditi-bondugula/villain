// Command line for the river solver. Run ./villain --help to see the options.
#include <chrono>
#include <cstdio>
#include <iostream>
#include <map>
#include <sstream>

#include "solver.hpp"

const char* HELP = R"(Solves a heads-up river spot and prints the equilibrium strategy.

  --board  "Ks 8d 5c 3h 2d"   the 5 board cards
  --oop    "QQ+,AKs,76s"      range of the player who acts first (default: random)
  --ip     "88+,KQo"          range of the player who acts second (default: random)
  --pot    100                chips in the pot
  --stack  200                chips each player has left
  --bets   "0.5,1"            bet and raise sizes, as a share of the pot. All-in is always allowed
  --line   "check,bet 50"     show the strategy after these actions (default: the first decision)
  --iters  1000               most passes of CFR+ to run
  --target 0.1                stop once exploitability is below this % of the pot
  --hands  30                 how many hands to print, strongest first
  --json                      print everything for this decision as JSON instead
)";

std::vector<std::string> split(const std::string& text, char at) {
    std::vector<std::string> parts;
    std::string part;
    for (std::istringstream in(text); std::getline(in, part, at);) {
        size_t start = part.find_first_not_of(' ');
        if (start != std::string::npos) parts.push_back(part.substr(start, part.find_last_not_of(' ') - start + 1));
    }
    return parts;
}

double number(const std::string& text) {
    size_t used = 0;
    double value = 0;
    try { value = std::stod(text, &used); } catch (const std::exception&) {}
    if (used == 0 || used != text.size()) throw std::invalid_argument("not a number: '" + text + "'");
    return value;
}

int follow(const Solver& s, const std::string& line) {
    int id = 0;
    for (const std::string& action : split(line, ',')) {
        const Node& node = s.nodes()[id];
        int next = -1;
        for (size_t a = 0; a < node.actions.size(); a++)
            if (node.actions[a] == action) next = node.next[a];
        if (next < 0 || s.nodes()[next].kind != Node::DECISION) {
            std::string options;
            for (auto& a : node.actions) options += "\n  " + a;
            throw std::invalid_argument("'" + action + "' doesn't lead to a decision. Actions here are:" + options);
        }
        id = next;
    }
    return id;
}

void print_table(const Solver& s, int id, size_t limit) {
    const Node& node = s.nodes()[id];
    const auto& hands = s.spot().range[node.player];
    auto play = s.strategy(id), often = s.action_frequency(id);

    std::printf("\n%s to act\n\n%-10s", node.player ? "In position" : "Out of position", "");
    for (auto& a : node.actions) std::printf("%14s", a.c_str());
    std::printf("\n%-10s", "all hands");
    for (double f : often) std::printf("%13.1f%%", 100 * f);
    std::printf("\n");

    std::multimap<int, size_t, std::greater<int>> strongest;
    for (size_t h = 0; h < hands.size(); h++) {
        Card seven[7] = {hands[h].a, hands[h].b};
        std::copy(s.spot().board.begin(), s.spot().board.end(), seven + 2);
        strongest.emplace(strength(seven, 7), h);
    }
    size_t shown = 0;
    for (auto [_, h] : strongest) {
        if (shown++ == limit) break;
        std::printf("%-10s", hands[h].name().c_str());
        for (size_t a = 0; a < node.actions.size(); a++) std::printf("%13.1f%%", 100 * play[a * hands.size() + h]);
        std::printf("\n");
    }
    if (hands.size() > limit) std::printf("... and %zu weaker hands (use --hands to see more)\n", hands.size() - limit);
}

void print_json(const Solver& s, int id) {
    const Node& node = s.nodes()[id];
    const auto& hands = s.spot().range[node.player];
    auto play = s.strategy(id), often = s.action_frequency(id);
    std::printf("{\"player\":%d,\"exploitability\":%.9g,\"ev\":[%.9g,%.9g],\"actions\":[", node.player, s.exploitability(),
                s.expected_value(0), s.expected_value(1));
    for (size_t a = 0; a < node.actions.size(); a++)
        std::printf("%s{\"name\":\"%s\",\"frequency\":%.9g}", a ? "," : "", node.actions[a].c_str(), often[a]);
    std::printf("],\"hands\":{");
    for (size_t h = 0; h < hands.size(); h++) {
        std::printf("%s\"%s\":[", h ? "," : "", hands[h].name().c_str());
        for (size_t a = 0; a < node.actions.size(); a++) std::printf("%s%.6g", a ? "," : "", play[a * hands.size() + h]);
        std::printf("]");
    }
    std::printf("}");
    for (int p = 0; p < 2; p++) {
        auto ev = s.expected_values(p);
        std::printf(",\"hand_ev_%s\":{", p ? "ip" : "oop");
        for (size_t h = 0; h < ev.size(); h++)
            std::printf("%s\"%s\":%.9g", h ? "," : "", s.spot().range[p][h].name().c_str(), ev[h]);
        std::printf("}");
    }
    std::printf("}\n");
}

int main(int argc, char** argv) try {
    std::map<std::string, std::string> args{{"--board", ""}, {"--oop", "random"}, {"--ip", "random"}, {"--pot", "100"},
                                            {"--stack", "200"}, {"--bets", "0.5,1"}, {"--line", ""}, {"--iters", "1000"},
                                            {"--target", "0.1"}, {"--hands", "30"}};
    bool json = false;
    for (int i = 1; i < argc; i++) {
        std::string name = argv[i];
        if (name == "--help") return std::printf("%s", HELP), 0;
        if (name == "--json") { json = true; continue; }
        if (!args.count(name)) throw std::invalid_argument("unknown option " + name + ". Try --help");
        if (++i == argc) throw std::invalid_argument(name + " needs a value");
        args[name] = argv[i];
    }
    if (args["--board"].empty()) return std::printf("%s", HELP), 1;

    Spot spot;
    std::string cards;
    for (char c : args["--board"])
        if (c != ' ') cards += c;
    for (size_t i = 0; i < cards.size(); i += 2) spot.board.push_back(parse_card(cards.substr(i, 2)));
    spot.range[0] = parse_range(args["--oop"], spot.board);
    spot.range[1] = parse_range(args["--ip"], spot.board);
    spot.pot = number(args["--pot"]);
    spot.stack = number(args["--stack"]);
    spot.bets.clear();
    for (auto& b : split(args["--bets"], ',')) spot.bets.push_back(number(b));

    Solver solver(spot);
    int node = follow(solver, args["--line"]);
    int most = int(number(args["--iters"]));
    double target = number(args["--target"]);
    if (!json)
        std::printf("%zu hands against %zu, %zu nodes in the betting tree\n\n", spot.range[0].size(), spot.range[1].size(),
                    solver.nodes().size());
    auto start = std::chrono::steady_clock::now();
    for (int done = 0; done < most;) {
        int batch = std::min(most - done, done < 100 ? 25 : 100);
        solver.run(batch);
        done += batch;
        double share = 100 * solver.exploitability() / spot.pot;
        double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        if (!json) std::printf("pass %5d   exploitable for %.4f%% of the pot   %.2fs\n", done, share, seconds);
        if (share < target) break;
    }
    if (json) return print_json(solver, node), 0;
    std::printf("\nExpected chips from the pot of %g: out of position %.2f, in position %.2f\n", spot.pot,
                solver.expected_value(0), solver.expected_value(1));
    size_t limit = size_t(std::max(0.0, number(args["--hands"])));
    print_table(solver, node, limit);
} catch (const std::exception& error) {
    std::cerr << "Error: " << error.what() << "\n";
    return 1;
}
