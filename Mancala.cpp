// Mancala: you (side 1, pits 7-12) against the computer (side 0, pits 0-5). You move first.

#include "board.h"
#include "search.h"

#include <chrono>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr int kComputer = 0;
constexpr int kHuman = 1;
constexpr double kThinkSeconds = 1.0;   // the computer looks deeper until this time is used
constexpr int kMaxDepth = 60;

// Asks until the human types one of their non-empty pits, or -N to undo
// their last N moves (N <= max_undo). Returns false at end of input.
bool read_command(const board& b, int max_undo, int& command)
{
    for (;;) {
        std::cout << "your move (pit 7-12, or -N to undo N moves): " << std::flush;
        std::string line;
        if (!std::getline(std::cin, line))
            return false;

        std::istringstream in(line);
        int n;
        std::string rest;
        if (!(in >> n) || (in >> rest)) {
            std::cout << "please type one number\n";
            continue;
        }
        if (n < 0) {
            if (-n > max_undo) {
                std::cout << "you can undo at most " << max_undo << " move(s)\n";
                continue;
            }
        } else if (!is_pit_of(n, kHuman)) {
            std::cout << "your pits are 7 to 12\n";
            continue;
        } else if (b.pockets[n] == 0) {
            std::cout << "pit " << n << " is empty\n";
            continue;
        }
        command = n;
        return true;
    }
}

void computer_turn(board& b)
{
    if (!b.has_moves(kComputer)) {
        std::cout << "the computer has no stones and passes\n";
        return;
    }
    const auto t0 = std::chrono::steady_clock::now();
    const move_choice m = best_move(b, kComputer, kMaxDepth, { 0, kThinkSeconds });
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - t0;

    // score() is computer minus you; kWin is added when the game ends
    std::string expects;
    if (m.score >= kWin)
        expects = "it will win by " + std::to_string(m.score - kWin);
    else if (m.score <= -kWin)
        expects = "you can win by " + std::to_string(-m.score - kWin);
    else
        expects = "expects " + std::string(m.score > 0 ? "+" : "") + std::to_string(m.score) + " for it";
    std::cout << "computer plays pit " << m.pit << "  (" << expects << ", " << m.depth << " plies ahead, "
              << m.nodes / 1000000 << "M positions in " << took.count() << " s)\n";
    b.move(m.pit, b);
}

void play()
{
    board b = board::start();
    std::vector<board> history;   // the board at the start of each of your turns, for undo

    while (!b.game_over()) {
        b.print();
        if (!b.has_moves(kHuman)) {
            std::cout << "you have no stones and pass\n";
        } else {
            int command;
            if (!read_command(b, int(history.size()), command))
                return;
            if (command < 0) {
                b = history[history.size() + command];
                history.resize(history.size() + command);
                continue;
            }
            history.push_back(b);
            b.move(command, b);
            if (b.game_over())
                break;
        }
        computer_turn(b);
    }

    b.print();
    const int you = b.pockets[kStore[kHuman]], computer = b.pockets[kStore[kComputer]];
    std::cout << "*** game over: you " << you << ", computer " << computer << " - "
              << (you > computer ? "you win" : you < computer ? "the computer wins" : "a draw") << " ***\n";
}

}  // namespace

int main()
{
    play();
}
