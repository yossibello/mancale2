#include "board.h"

#include <cassert>
#include <cstring>
#include <iomanip>
#include <iostream>

// -DMANCALA_PORTABLE: plain C++ only (the tests build both ways)
#if defined(MANCALA_PORTABLE)
#elif defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#define MANCALA_NEON 1
#elif defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
#include <emmintrin.h>
#define MANCALA_SSE2 1
#endif

namespace {

// For every starting pit and every stone count: what to add to each pocket, and
// where the last stone lands. Sowing n stones is then one table lookup and one
// 16-byte addition, whatever n is. Built at compile time; 15 KB, fits in L1.
//
// The starting pit's entry is (stones it gets back on full laps) - n, stored mod 256,
// so the addition also empties the pit. That saves a 1-byte store right before the
// 16-byte load, which makes x86 CPUs wait.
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
        for (int n = 1; n <= kMaxInPocket; n++)
            t.add[from][n][from] = uint8_t(t.add[from][n][from] - n);
    }
    return t;
}

constexpr sow_tables kSow = make_sow_tables();

// Adds 16 bytes to 16 bytes, each byte on its own (mod 256, no carry between bytes).
inline void add16(uint8_t* dst, const uint8_t* src)
{
#if MANCALA_NEON
    vst1q_u8(dst, vaddq_u8(vld1q_u8(dst), vld1q_u8(src)));
#elif MANCALA_SSE2
    const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst));
    const __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst), _mm_add_epi8(a, b));
#else
    // Two 64-bit additions. Pockets never pass 72, so their top bit is 0 and only the
    // table's top bits need care: add the low 7 bits, then flip the top bits.
    constexpr uint64_t low7 = 0x7F7F7F7F7F7F7F7Full, top = 0x8080808080808080ull;
    uint64_t a[2], b[2];
    std::memcpy(a, dst, 16);
    std::memcpy(b, src, 16);
    a[0] = (a[0] + (b[0] & low7)) ^ (b[0] & top);
    a[1] = (a[1] + (b[1] & low7)) ^ (b[1] & top);
    std::memcpy(dst, a, 16);
#endif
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
    int n = pockets[pit];
    if (n == 0)
        return false;

    const int side = side_of(pit);
    board b = *this;
    bool own;
    for (;;) {
        add16(b.pockets, kSow.add[pit][n]);   // also empties the pit
        pit = kSow.last[pit][n];
        own = is_pit_of(pit, side);
        n = b.pockets[pit];
        if (!own || n == 1)   // ended in a store, on the other side, or in an own empty pit
            break;
        // own pit that had stones: pick them up and keep sowing
    }

    // Capture when the last stone made an own pit 1: that stone and the pit across go
    // to the store. Done without an if, which the CPU would often guess wrong: when
    // there is no capture, "across" and "here" are the spare bytes 14 and 15, which
    // are always 0, so nothing changes.
    const int across = own ? 12 - pit : 14;
    const int here = own ? pit : 15;
    b.pockets[kStore[side]] += b.pockets[across] + own;
    b.pockets[across] = 0;
    b.pockets[here] = 0;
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
