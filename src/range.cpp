#include "range.hpp"

#include <array>
#include <sstream>

namespace {

using Weights = std::array<std::array<double, 52>, 52>;  // [higher card][lower card]

// Two ranks and a type: 's' suited, 'o' offsuit, 'x' both. A pair has high == low.
struct Class {
    int high, low;
    char type;
};

[[noreturn]] void bad(const std::string& text) { throw std::invalid_argument("can't read this part of the range: '" + text + "'"); }

Class parse_class(const std::string& text) {
    if (text.size() < 2 || text.size() > 3) bad(text);
    auto high = RANKS.find(text[0]), low = RANKS.find(text[1]);
    char type = text.size() == 3 ? text[2] : 'x';
    if (high == std::string::npos || low == std::string::npos || (type != 's' && type != 'o' && type != 'x')) bad(text);
    if (high == low && text.size() == 3) bad(text);
    if (high < low) std::swap(high, low);
    return {int(high), int(low), type};
}

void add(Weights& w, Class c, double weight) {
    for (int s = 0; s < 4; s++)
        for (int t = 0; t < 4; t++) {
            if (c.high == c.low ? s <= t : (c.type == 's' && s != t) || (c.type == 'o' && s == t)) continue;
            w[c.high * 4 + s][c.low * 4 + t] = weight;
        }
}

void add_token(Weights& w, std::string token) {
    double weight = 1;
    if (auto colon = token.find(':'); colon != std::string::npos) {
        size_t used = 0;
        std::string number = token.substr(colon + 1);
        try { weight = std::stod(number, &used); } catch (const std::exception&) { bad(token); }
        if (used != number.size() || !(weight >= 0 && weight <= 1)) bad(token);
        token = token.substr(0, colon);
    }
    if (token == "random") {
        for (auto& row : w) row.fill(weight);
    } else if (token.size() == 4 && SUITS.find(token[1]) != std::string::npos) {  // one exact hand, like AhKh
        Card a = parse_card(token.substr(0, 2)), b = parse_card(token.substr(2));
        if (a == b) bad(token);
        w[std::max(a, b)][std::min(a, b)] = weight;
    } else if (auto dash = token.find('-'); dash != std::string::npos) {  // A5s-A2s or 99-66
        Class from = parse_class(token.substr(0, dash)), to = parse_class(token.substr(dash + 1));
        if (from.low < to.low) std::swap(from, to);
        bool pairs = from.high == from.low && to.high == to.low;
        if (from.type != to.type || (!pairs && (from.high != to.high || from.high == from.low))) bad(token);
        for (int low = to.low; low <= from.low; low++) add(w, {pairs ? low : from.high, low, from.type}, weight);
    } else if (!token.empty() && token.back() == '+') {  // QQ+ means QQ to AA, KTo+ means KTo to KQo
        Class c = parse_class(token.substr(0, token.size() - 1));
        bool pair = c.high == c.low;
        for (int low = c.low; low < (pair ? 13 : c.high); low++) add(w, {pair ? low : c.high, low, c.type}, weight);
    } else {
        add(w, parse_class(token), weight);
    }
}

}  // namespace

std::vector<Hand> parse_range(const std::string& text, const std::vector<Card>& board) {
    Weights w{};
    std::string clean = text, token;
    for (char& c : clean)
        if (c == ',') c = ' ';
    for (std::istringstream in(clean); in >> token;) add_token(w, token);

    for (Card c : board)
        for (int other = 0; other < 52; other++) w[std::max(c, other)][std::min(c, other)] = 0;
    std::vector<Hand> hands;
    for (Card a = 0; a < 52; a++)
        for (Card b = 0; b < a; b++)
            if (w[a][b] > 0) hands.push_back({a, b, w[a][b]});
    return hands;
}
