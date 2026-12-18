// make test
#include "board.h"
#include "search.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <random>

namespace {

int failures = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            failures++;                                                   \
        }                                                                 \
    } while (0)

// The same rules as board::move, one stone at a time.
bool slow_move(const board& in, int pit, board& out)
{
    if (in.pockets[pit] == 0)
        return false;
    out = in;
    const int side = side_of(pit);
    for (;;) {
        int n = out.pockets[pit];
        out.pockets[pit] = 0;
        while (n > 0) {
            pit = (pit + 1) % 14;
            if (pit == kStore[1 - side])
                continue;
            out.pockets[pit]++;
            n--;
        }
        if (!is_pit_of(pit, side))
            break;
        if (out.pockets[pit] > 1)
            continue;
        out.pockets[kStore[side]] += out.pockets[12 - pit] + 1;
        out.pockets[12 - pit] = 0;
        out.pockets[pit] = 0;
        break;
    }
    return true;
}

bool same(const board& a, const board& b) { return std::memcmp(a.pockets, b.pockets, 16) == 0; }

board make(std::initializer_list<int> pockets)
{
    board b{};
    int i = 0;
    for (int n : pockets)
        b.pockets[i++] = uint8_t(n);
    return b;
}

long long tree_moves = 0;

void compare_tree(const board& b, int side, int depth)
{
    if (depth == 0 || b.game_over())
        return;
    for (int pit = first_pit(side); pit < first_pit(side) + 6; pit++) {
        board fast, slow;
        const bool ok = b.move(pit, fast);
        CHECK(ok == slow_move(b, pit, slow));
        tree_moves++;
        if (!ok)
            continue;
        CHECK(same(fast, slow));
        compare_tree(fast, 1 - side, depth - 1);
    }
    if (!b.has_moves(side))
        compare_tree(b, 1 - side, depth - 1);
}

void test_move_matches_slow_move()
{
    compare_tree(board::start(), 0, 8);

    // random boards, including pits far bigger than real games make
    std::mt19937 rng(1);
    for (int t = 0; t < 1000000; t++) {
        board b{};
        int left = kTotalStones;
        while (left > 0) {
            const int pos = rng() % 14, n = 1 + rng() % left;
            b.pockets[pos] = uint8_t(b.pockets[pos] + n);
            left -= n;
        }
        const int pit = (rng() % 2) * 7 + rng() % 6;
        board fast, slow;
        CHECK(b.move(pit, fast) == slow_move(b, pit, slow));
        CHECK(same(fast, slow));
        CHECK(fast.pockets[14] == 0 && fast.pockets[15] == 0);
    }
    std::printf("move == slow_move on a %lld-move tree and 1M random boards\n", tree_moves);
}

void test_examples()
{
    board out;
    //                 0  1  2  3  4  5  6   7  8  9 10 11 12 13
    // plain sowing over your own store onto the other side
    CHECK(board::start().move(2, out));
    CHECK(same(out, make({ 6, 6, 0, 7, 7, 7, 1, 7, 7, 6, 6, 6, 6, 0 })));
    // relay: lands on pit 2 (3 stones), picks up 4, ends in the store
    CHECK(make({ 2, 0, 3 }).move(0, out));
    CHECK(same(out, make({ 0, 1, 0, 1, 1, 1, 1 })));
    // capture
    CHECK(make({ 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5 }).move(0, out));
    CHECK(same(out, make({ 0, 0, 0, 0, 0, 0, 6 })));
    // capture with nothing across still banks the last stone
    CHECK(make({ 1 }).move(0, out));
    CHECK(same(out, make({ 0, 0, 0, 0, 0, 0, 1 })));
    // skips the other side's store, then captures
    CHECK(make({ 0, 0, 0, 0, 0, 9 }).move(5, out));
    CHECK(same(out, make({ 1, 0, 0, 0, 0, 0, 3, 1, 1, 1, 1, 0, 1, 0 })));
    // 13 stones: a full lap ends in the emptied starting pit, which captures
    CHECK(make({ 13 }).move(0, out));
    CHECK(same(out, make({ 0, 1, 1, 1, 1, 1, 3, 1, 1, 1, 1, 1, 0, 0 })));
    // side 1 skips store 6
    CHECK(make({ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9 }).move(12, out));
    CHECK(out.pockets[6] == 0 && out.pockets[13] >= 1);
    // empty pit
    CHECK(!make({ 0, 1 }).move(0, out));
}

void test_game_over()
{
    CHECK(!board::start().game_over());
    CHECK(make({ 0, 0, 0, 0, 0, 0, 36, 0, 0, 0, 0, 0, 0, 36 }).game_over());   // draw, no stones left
    CHECK(make({ 1, 0, 0, 0, 0, 0, 37, 0, 0, 0, 0, 0, 0, 34 }).game_over());   // more than half
    CHECK(!make({ 1, 0, 0, 0, 0, 0, 36, 0, 0, 0, 0, 0, 0, 35 }).game_over());
    CHECK(make({ 1, 0, 0, 0, 0, 0, 36, 0, 0, 0, 0, 0, 0, 35 }).has_moves(0));
    CHECK(!make({ 1, 0, 0, 0, 0, 0, 36, 0, 0, 0, 0, 0, 0, 35 }).has_moves(1));
}

void test_search()
{
    // side 0 can capture 10 stones with pit 0; anything else gives them away
    const board b = make({ 1, 0, 0, 0, 0, 2, 20, 1, 1, 1, 1, 10, 1, 34 });
    CHECK(best_move(b, 0, 1).pit == 0);
    CHECK(best_move(b, 0, 1).score == 20 + 11 - 34);

    // pit 0 captures into 37 stones: a win the search must see
    const board win = make({ 1, 0, 0, 0, 0, 1, 26, 1, 1, 1, 1, 10, 0, 30 });
    CHECK(best_move(win, 0, 6).pit == 0);
    CHECK(best_move(win, 0, 6).score == 37 - 30 + kWin);

    // the computer has no stones: no move, and no crash
    CHECK(best_move(make({ 0, 0, 0, 0, 0, 0, 26, 3, 0, 2, 0, 4, 1, 36 }), 0, 5).pit == -1);

    // with a time limit there is always a move
    const move_choice timed = best_move(board::start(), 0, 60, { 0, 0.05 });
    CHECK(is_pit_of(timed.pit, 0) && timed.depth >= 1);

    // alpha-beta on any number of threads gives the minimax score, and the
    // move it picks really has that score
    std::mt19937 rng(2);
    board pos = board::start();
    int side = 0, checked = 0;
    for (int ply = 0; ply < 600; ply++) {
        if (pos.game_over()) {
            pos = board::start();
            side = 0;
        }
        if (pos.has_moves(side)) {
            const int depth = 1 + ply % 7;
            for (int threads : { 1, 2, 8 }) {
                // split even tiny nodes, so the parallel code is exercised at these depths
                const move_choice m = best_move(pos, side, depth, { threads, 0, 2 });
                // it stops early only on a sure win or loss, which a deeper look cannot undo
                CHECK(m.depth == depth || (m.depth < depth && std::abs(m.score) >= kWin));
                const int expected = minimax(pos, side, m.depth);
                board after;
                CHECK(m.score == expected);
                CHECK(pos.move(m.pit, after) && minimax(after, 1 - side, m.depth - 1) == expected);
                CHECK(std::abs(m.score) < kWin || (m.score > 0) == (minimax(pos, side, depth) > 0));
                checked++;
            }
            int pit;
            do
                pit = first_pit(side) + rng() % 6;
            while (pos.pockets[pit] == 0);
            pos.move(pit, pos);
        }
        side = 1 - side;
    }
    std::printf("alpha-beta == minimax on %d searches (depth 1-7, 1/2/8 threads, shared from 2 plies left)\n", checked);
}

}  // namespace

int main()
{
    test_move_matches_slow_move();
    test_examples();
    test_game_over();
    test_search();
    if (failures) {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("all tests passed\n");
}
