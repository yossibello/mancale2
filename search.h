#pragma once

#include "board.h"

// Added to board::score() when the game is over, so a sure win beats any lead.
constexpr int kWin = 1000;

struct move_choice
{
    int pit;          // -1 if the side has no move
    int score;        // the board::score() expected with best play (+-kWin if the game ends)
    int depth;        // plies looked ahead
    long long nodes;  // positions visited
};

// Plain minimax, the slow reference the tests compare against. Side 0 wants a high
// score, side 1 a low one. A side with no stones passes, which uses up one ply.
int minimax(const board& b, int side, int depth);

struct search_options
{
    int threads = 0;            // 0 = one per core
    double seconds = 0;         // stop going deeper after this long; 0 = no time limit
    int min_split_depth = 8;    // nodes with fewer plies left are never shared between threads
};

// Alpha-beta, one ply deeper at a time until max_depth or until the time is up.
// The score always equals minimax at the depth reached. When several moves are
// equally good, which one is picked can depend on thread timing.
move_choice best_move(const board& b, int side, int max_depth, const search_options& options = {});
