// cardgame.h: Five Card Draw for two to five people (v1.29), the rules and how the guests play. No game calls in here: it's tried on its own.
// Ante, a round of betting, up to five cards changed, a second round, showdown. Fixed bets (one unit, then two), at most three raises a round.
// Whoever has too little for a bet puts in what they have and plays for the part of the pot they paid into.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace cardgame {
// a card: 0..51, rank = c / 4 (0: two ... 12: ace), suit = c % 4 (clubs, diamonds, hearts, spades)
using Hand = std::array<int, 5>;
inline int rankOf(int c) { return c / 4; }
inline int suitOf(int c) { return c % 4; }

// What a hand is worth: the kind in the top bits, then the ranks that decide between two of a kind, most telling first.
enum Kind { High, Pair, TwoPair, Three, Straight, Flush, FullHouse, Four, StraightFlush };
inline int kindOf(int score) { return score >> 20; }
inline int score(const Hand& h) {
    int n[13] = {}, r[5];
    for (int c : h) ++n[rankOf(c)];
    for (int k = 0; k < 5; ++k) r[k] = rankOf(h[size_t(k)]);
    std::sort(r, r + 5, [&](int a, int b) { return n[a] != n[b] ? n[a] > n[b] : a > b; });
    const bool flush = std::all_of(h.begin(), h.end(), [&](int c) { return suitOf(c) == suitOf(h[0]); });
    int top = -1;
    if (n[r[0]] == 1) {
        if (r[0] - r[4] == 4) top = r[0];
        else if (r[0] == 12 && r[1] == 3) top = 3;  // five, four, three, two, ace
    }
    const int kind = top >= 0 && flush ? StraightFlush : n[r[0]] == 4 ? Four : n[r[0]] == 3 && n[r[3]] == 2 ? FullHouse : flush ? Flush : top >= 0 ? Straight
                   : n[r[0]] == 3 ? Three : n[r[0]] == 2 && n[r[2]] == 2 ? TwoPair : n[r[0]] == 2 ? Pair : High;
    if (top >= 0) return kind << 20 | top << 16;
    return kind << 20 | r[0] << 16 | r[1] << 12 | r[2] << 8 | r[3] << 4 | r[4];
}
inline const char* kindName(int score) {
    static const char* const k[] = {"High Card", "A Pair", "Two Pair", "Three of a Kind", "A Straight", "A Flush", "A Full House", "Four of a Kind", "A Straight Flush"};
    return k[kindOf(score)];
}

struct Seat {
    std::string name;
    int64_t chips = 0, bet = 0, put = 0;  // bet: in this round, put: in this whole hand
    Hand hand{};
    bool in = false;                      // still in this hand
    bool acted = false;
    int drew = -1;                        // how many cards they changed, -1: not yet
    float bold = 0.5f;                    // 0 careful .. 1 plays anything and bluffs
    std::string did;                      // what they did last, for the page
    int64_t won = 0;
};
enum class Phase { Idle, First, Draw, Second, Done };

struct Table {
    std::vector<Seat> s;  // 0: you
    int dealer = 0, turn = 0, raises = 0, number = 0;
    int64_t unit = 0, high = 0;
    Phase phase = Phase::Idle;
    std::vector<int> deck;
    std::mt19937 rng{std::random_device{}()};
    bool shown = false;   // hands are on the table

    int64_t pot() const { int64_t p = 0; for (const Seat& x : s) p += x.put; return p; }
    int n() const { return int(s.size()); }
    int inHand() const { return int(std::count_if(s.begin(), s.end(), [](const Seat& x) { return x.in; })); }
    int64_t betNow() const { return phase == Phase::Second ? unit * 2 : unit; }
    int64_t toCall(int k) const { return std::min(high - s[size_t(k)].bet, s[size_t(k)].chips); }
    bool yourTurn() const { return (phase == Phase::First || phase == Phase::Second || phase == Phase::Draw) && turn == 0 && s[0].in; }
    bool canRaise(int k) const { return raises < 3 && s[size_t(k)].chips > high - s[size_t(k)].bet; }
    int draw() { const int c = deck.back(); deck.pop_back(); return c; }
    void pay(int k, int64_t v) { Seat& x = s[size_t(k)]; v = std::min(v, x.chips); x.chips -= v, x.bet += v, x.put += v; }
    float roll() { return std::uniform_real_distribution<float>(0.f, 1.f)(rng); }

    // A new hand: everybody with chips is in and puts in an ante of half a unit (what's left of it, when it's less).
    bool deal() {
        if (phase != Phase::Idle && phase != Phase::Done) return false;
        if (std::count_if(s.begin(), s.end(), [](const Seat& x) { return x.chips > 0; }) < 2 || s[0].chips <= 0) return false;
        deck.resize(52);
        for (int c = 0; c < 52; ++c) deck[size_t(c)] = c;
        std::shuffle(deck.begin(), deck.end(), rng);
        shown = false, raises = 0, high = 0, ++number;
        for (Seat& x : s) {
            x.in = x.chips > 0, x.bet = x.put = x.won = 0, x.drew = -1, x.acted = false, x.did.clear();
            if (x.in) for (int& c : x.hand) c = draw();
        }
        for (int k = 0; k < n(); ++k) if (s[size_t(k)].in) pay(k, std::max<int64_t>(1, unit / 2)), s[size_t(k)].bet = 0;
        do dealer = (dealer + 1) % n(); while (!s[size_t(dealer)].in);
        phase = Phase::First, turn = dealer;
        next();
        return true;
    }
    // Whose turn it is after this one; the round or the hand may be over with it.
    void next() {
        if (inHand() == 1) return finish();
        for (int k = 0; k < n(); ++k) {
            turn = (turn + 1) % n();
            const Seat& x = s[size_t(turn)];
            if (!x.in) continue;
            if (phase == Phase::Draw) { if (x.drew < 0) return; continue; }
            if (x.chips > 0 && (!x.acted || x.bet < high)) {
                // nobody left who could answer a bet: no use in asking
                const bool alone = std::none_of(s.begin(), s.end(), [&](const Seat& y) { return &y != &x && y.in && y.chips > 0; });
                if (!(alone && x.bet >= high)) return;
            }
        }
        if (phase == Phase::First) phase = Phase::Draw, turn = dealer, next();
        else if (phase == Phase::Draw) {
            for (Seat& x : s) x.bet = 0, x.acted = false;
            high = 0, raises = 0, phase = Phase::Second, turn = dealer, next();
        } else finish();
    }
    void fold(int k) { Seat& x = s[size_t(k)]; x.in = false, x.did = "Folded"; next(); }
    void call(int k) {
        Seat& x = s[size_t(k)];
        const int64_t v = toCall(k);
        pay(k, v), x.acted = true;
        x.did = !v ? "Checked" : !x.chips ? "All in" : "Called";
        next();
    }
    void raise(int k) {
        if (!canRaise(k)) return call(k);
        Seat& x = s[size_t(k)];
        const bool first = high == 0;
        pay(k, high - x.bet + betNow()), x.acted = true;
        high = std::max(high, x.bet), ++raises;
        for (int o = 0; o < n(); ++o) if (o != k) s[size_t(o)].acted = false;
        x.did = !x.chips ? "All in" : first ? "Bet" : "Raised";
        next();
    }
    void change(int k, int mask) {  // bit k: card k goes
        Seat& x = s[size_t(k)];
        x.drew = 0;
        for (int c = 0; c < 5; ++c) if (mask >> c & 1) x.hand[size_t(c)] = draw(), ++x.drew;  // (52 cards are enough: 5 x 5 + 5 x 5)
        x.did = !x.drew ? "Took no cards" : x.drew == 1 ? "Took 1 card" : "Took " + std::to_string(x.drew) + " cards";
        next();
    }
    // The pot, layer by layer: each part goes to the best hand among those who paid into it.
    void finish() {
        shown = inHand() > 1;
        std::vector<int64_t> steps;
        for (const Seat& x : s) if (x.put > 0) steps.push_back(x.put);
        std::sort(steps.begin(), steps.end());
        steps.erase(std::unique(steps.begin(), steps.end()), steps.end());
        int64_t below = 0, over = 0;
        for (const int64_t level : steps) {
            int64_t part = over;
            over = 0;
            for (const Seat& x : s) part += std::clamp<int64_t>(x.put - below, 0, level - below);
            std::vector<Seat*> best;
            for (Seat& x : s) {
                if (!x.in || x.put < level) continue;
                if (best.empty() || score(x.hand) > score(best[0]->hand)) best = {&x};
                else if (score(x.hand) == score(best[0]->hand)) best.push_back(&x);
            }
            if (best.empty()) over = part;  // all who paid this much folded: into the next part, or back to whoever is left
            else for (size_t b = 0; b < best.size(); ++b) best[b]->won += part / int64_t(best.size()) + (b < size_t(part % int64_t(best.size())) ? 1 : 0);
            below = level;
        }
        if (over) for (Seat& x : s) if (x.in) { x.won += over; break; }
        for (Seat& x : s) x.chips += x.won, x.bet = 0;
        phase = Phase::Done;
    }
    // ---- how the guests play ----
    float chance(int k) const {  // how often this hand beats one other
        const int sc = score(s[size_t(k)].hand), kind = kindOf(sc), top = sc >> 16 & 15;
        const float after = phase == Phase::Second ? 1.f : 0.f;  // hands get better by the draw: the same pair is worth less then
        switch (kind) {
        case High: return 0.02f + 0.035f * float(top) - 0.1f * after;
        case Pair: return 0.52f + 0.032f * float(top) - after * (0.30f - 0.006f * float(top));
        case TwoPair: return 0.93f - after * (0.18f - 0.008f * float(top));
        case Three: return 0.96f - after * 0.06f;
        default: return kind == Straight ? 0.96f : 0.99f;
        }
    }
    static int drawFor(const Hand& h) {  // which cards to change (bits)
        const int kind = kindOf(score(h));
        if (kind >= Straight && kind != Four) return 0;
        int n[13] = {}, suit[4] = {}, mask = 0;
        for (int c : h) ++n[rankOf(c)], ++suit[suitOf(c)];
        if (kind >= Pair) {
            for (int c = 0; c < 5; ++c) if (n[rankOf(h[size_t(c)])] == 1) mask |= 1 << c;
            return kind == Four ? 0 : mask;
        }
        for (int q = 0; q < 4; ++q) if (suit[q] == 4) { for (int c = 0; c < 5; ++c) if (suitOf(h[size_t(c)]) != q) return 1 << c; }  // four to a flush
        for (int low = 0; low + 3 < 12; ++low) {  // four in a row, open at both ends
            if (!(n[low] && n[low + 1] && n[low + 2] && n[low + 3])) continue;
            for (int c = 0; c < 5; ++c) if (rankOf(h[size_t(c)]) < low || rankOf(h[size_t(c)]) > low + 3) return 1 << c;
        }
        int top[2] = {-1, -1};  // keep the two best ones when they're high, else the best
        for (int r = 12; r >= 0; --r) if (n[r]) { if (top[0] < 0) top[0] = r; else if (top[1] < 0 && r >= 9) top[1] = r; }
        for (int c = 0; c < 5; ++c) if (const int r = rankOf(h[size_t(c)]); r != top[0] && r != top[1]) mask |= 1 << c;
        return mask;
    }
    void guest(int k) {
        const Seat& x = s[size_t(k)];
        if (phase == Phase::Draw) return change(k, drawFor(x.hand));
        const int64_t need = toCall(k);
        float win = 1.f;
        const float one = std::clamp(chance(k) + (roll() - 0.5f) * 0.1f, 0.01f, 0.99f);
        for (int o = 1; o < inHand(); ++o) win *= o == 1 ? one : 0.35f + 0.65f * one;  // the others aren't all as good as the first
        const float price = need > 0 ? float(need) / float(pot() + need) : 0.f;
        const bool bluff = roll() < 0.03f + 0.10f * x.bold * (raises ? 0.4f : 1.f);
        if (canRaise(k) && (win > 0.68f - 0.12f * x.bold || bluff) && roll() < 0.85f) return raise(k);
        if (need == 0 || win > price * (1.25f - 0.55f * x.bold)) return call(k);
        fold(k);
    }
    void play() { for (int t = 0; t < 200 && phase != Phase::Idle && phase != Phase::Done && !yourTurn(); ++t) guest(turn); }  // the guests, till it's your turn or over
};
}  // namespace cardgame
