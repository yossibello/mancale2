#pragma once

#include <cstdint>
#include <cstring>

// Pocket numbers, counter-clockwise:
//
//        12  11  10   9   8   7      side 1 (human)
//    13                          6
//         0   1   2   3   4   5      side 0 (computer)
//
// 6 is side 0's store, 13 is side 1's store.
//
// Rules:
// - Sow one stone per pocket counter-clockwise, skipping the other side's store.
//   With 13 or more stones the starting pit gets a stone on each lap.
// - Last stone in one of your own pits that was not empty: pick them all up and keep sowing.
// - Last stone in one of your own empty pits: that stone and the pit across go to your store
//   (even when the pit across is empty).
// - Last stone in a store or on the other side: the move ends. There are no extra turns.
// - A side with no stones passes.
// - The game ends when a store has more than half of the stones, or when no stones are left in any pit.
//
// A board always holds exactly kTotalStones stones (game_over() relies on it).

constexpr int kStore[2] = { 6, 13 };
constexpr int kStonesPerPit = 6;
constexpr int kTotalStones = 12 * kStonesPerPit;   // 72
constexpr int kMaxInPocket = kTotalStones;          // no pocket can hold more than this

constexpr int first_pit(int side) { return 7 * side; }        // a side's pits: first_pit .. first_pit + 5
constexpr int side_of(int pit) { return pit < 7 ? 0 : 1; }
constexpr bool is_pit_of(int pos, int side) { return pos >= first_pit(side) && pos < first_pit(side) + 6; }

struct alignas(16) board
{
    // 0..13 are used. 14 and 15 always stay 0: they make the board 16 bytes, so one
    // sowing is a single 16-byte addition, and move() uses them to capture without an if.
    uint8_t pockets[16];

    static board start();

    bool move(int pit, board& out) const;   // false if the pit is empty; out may be *this
    void print() const;

    bool has_moves(int side) const
    {
        uint64_t six_pits = 0;   // the side's 6 pits read at once
        std::memcpy(&six_pits, pockets + first_pit(side), 6);
        return six_pits != 0;
    }

    bool game_over() const
    {
        // The board always holds all 72 stones, so "no stones left in any pit"
        // is the same as "the two stores hold all of them".
        const int s0 = pockets[kStore[0]], s1 = pockets[kStore[1]];
        return s0 > kTotalStones / 2 || s1 > kTotalStones / 2 || s0 + s1 == kTotalStones;
    }

    int score() const { return int(pockets[kStore[0]]) - int(pockets[kStore[1]]); }   // side 0's store minus side 1's
};
