#include "board.h"

#include <cassert>
#include <cstring>
#include <iomanip>
#include <iostream>

namespace {

// For every starting pit and every stone count: how many stones each pocket gets,
// and where the last stone lands. Sowing n stones is then one table lookup and
// two 64-bit additions, whatever n is. Built at compile time; 15 KB, fits in L1.
struct sow_tables
{
    alignas(16) uint8_t add[13][kMaxInPocket + 1][16];
    uint8_t last[13][kMaxInPocket + 1];
};

constexpr sow_tables make_sow_tables()
{
    sow_tables t{};
    for (int from = 0; from < 13; from++) {
        if (from == kStore[0])
            continue;
        const int skip = kStore[1 - side_of(from)];
        t.last[from][0] = from;
        for (int n = 1; n <= kMaxInPocket; n++) {
            // n stones = the sowing of n - 1 stones plus one more in the next pocket
            int p = t.last[from][n - 1];
            do
                p = (p + 1) % 14;
            while (p == skip);
            for (int i = 0; i < 16; i++)
                t.add[from][n][i] = t.add[from][n - 1][i];
            t.add[from][n][p]++;
            t.last[from][n] = p;
        }
    }
    return t;
}

constexpr sow_tables kSow = make_sow_tables();

// Adds 16 pocket counts at once. No pocket can go over 72, so no byte
// carries into the next one, and two 64-bit additions do it exactly.
inline void add16(uint8_t* dst, const uint8_t* src)
{
    uint64_t a[2], b[2];
    std::memcpy(a, dst, 16);
    std::memcpy(b, src, 16);
    a[0] += b[0];
    a[1] += b[1];
    std::memcpy(dst, a, 16);
}

}  // namespace

board board::start()
{
    board b{};
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 6; i++)
            b.pockets[first_pit(side) + i] = kStonesPerPit;
    return b;
}

bool board::move(int pit, board& out) const
{
    assert(is_pit_of(pit, 0) || is_pit_of(pit, 1));
    if (pockets[pit] == 0)
        return false;

    const int side = side_of(pit);
    board b = *this;
    for (;;) {
        const int n = b.pockets[pit];
        b.pockets[pit] = 0;              // empty the pit first, so every table entry is >= 0
        add16(b.pockets, kSow.add[pit][n]);
        pit = kSow.last[pit][n];

        if (!is_pit_of(pit, side))       // ended in a store or on the other side
            break;
        if (b.pockets[pit] > 1)          // own pit that had stones: pick them up, keep sowing
            continue;

        const int across = 12 - pit;     // own empty pit: capture
        b.pockets[kStore[side]] += b.pockets[across] + 1;
        b.pockets[across] = 0;
        b.pockets[pit] = 0;
        break;
    }
    out = b;
    return true;
}

void board::print() const
{
    std::cout << "\n     ";
    for (int i = 12; i >= 7; i--)
        std::cout << std::setw(4) << i;
    std::cout << "    <- your pits\n     ";
    for (int i = 12; i >= 7; i--)
        std::cout << std::setw(4) << int(pockets[i]);
    std::cout << "\n" << std::setw(5) << int(pockets[kStore[1]]) << std::setw(28) << int(pockets[kStore[0]]) << "\n     ";
    for (int i = 0; i <= 5; i++)
        std::cout << std::setw(4) << int(pockets[i]);
    std::cout << "\n     ";
    for (int i = 0; i <= 5; i++)
        std::cout << std::setw(4) << i;
    std::cout << "    <- computer\n\n";
}
