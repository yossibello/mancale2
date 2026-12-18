#include "search.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace {

using clock_type = std::chrono::steady_clock;
constexpr int kInfinity = 1 << 20;

int sign(int side) { return side == 0 ? 1 : -1; }

// board::score() at the end of the search; a finished game also gets +-kWin.
int leaf_score(const board& b, bool over)
{
    const int s = b.score();
    if (!over)
        return s;
    return s > 0 ? s + kWin : s < 0 ? s - kWin : 0;
}

// The boards after each move of `side`, the most stones banked first: alpha-beta
// then meets good moves early and can skip more of the others.
int ordered_moves(const board& b, int side, board out[6])
{
    int key[6];
    int n = 0;
    for (int pit = first_pit(side); pit < first_pit(side) + 6; pit++) {
        if (!b.move(pit, out[n]))
            continue;
        key[n] = sign(side) * out[n].score();
        for (int i = n; i > 0 && key[i] > key[i - 1]; i--) {
            std::swap(key[i], key[i - 1]);
            std::swap(out[i], out[i - 1]);
        }
        n++;
    }
    return n;
}

// Threads started once, sleeping until given a job. Starting an OS thread for
// every job costs tens of microseconds, more than many jobs take.
class thread_pool
{
public:
    explicit thread_pool(int size)
    {
        for (int i = 0; i < size; i++)
            slots_.push_back(std::make_unique<slot>());
        for (auto& s : slots_)
            s->thread = std::thread([p = s.get()] { run(*p); });
    }

    ~thread_pool()
    {
        for (auto& s : slots_) {
            std::lock_guard<std::mutex> lock(s->mutex);
            s->quit = true;
            s->wake.notify_one();
        }
        for (auto& s : slots_)
            s->thread.join();
    }

    // Gives the job to a sleeping thread. False if every thread is busy.
    bool try_run(std::function<void()> job)
    {
        for (auto& s : slots_) {
            bool expected = false;
            if (!s->busy.compare_exchange_strong(expected, true))
                continue;
            std::lock_guard<std::mutex> lock(s->mutex);
            s->job = std::move(job);
            s->wake.notify_one();
            return true;
        }
        return false;
    }

private:
    struct slot
    {
        std::atomic<bool> busy{ false };
        std::mutex mutex;
        std::condition_variable wake;
        std::function<void()> job;
        bool quit = false;
        std::thread thread;
    };

    static void run(slot& s)
    {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(s.mutex);
                s.wake.wait(lock, [&] { return s.quit || s.job; });
                if (!s.job)
                    return;   // quit
                job = std::move(s.job);
                s.job = nullptr;
            }
            job();
            s.busy = false;
        }
    }

    std::vector<std::unique_ptr<slot>> slots_;
};

// ---------------------------------------------------------------------------
// Parallel alpha-beta ("young brothers wait").
//
// At a node, the first (best-looking) move is searched alone. Its score gives the
// bound the other moves need, so they can be searched quickly. Only then may the
// other moves be shared: if a thread is free, it takes moves from the same list
// as this thread; if not, this thread does them all itself.
//
// - free_threads counts how many more threads may run. Taking one is a single
//   atomic step, and it is given back as soon as that thread's work ends.
// - A thread waiting for its helpers gives its place back while it waits.
// - When one move proves the opponent will not allow this node (score >= beta),
//   every search below the node stops at once.
// ---------------------------------------------------------------------------

struct shared_state
{
    thread_pool* pool = nullptr;
    int min_split_depth = 0;   // smaller jobs would cost more to hand over than they save
    std::atomic<bool> stop{ false };   // time is up: the whole depth is thrown away
    std::atomic<int> free_threads{ 0 };
    const clock_type::time_point* deadline = nullptr;
    std::atomic<long long> nodes{ 0 };
};

bool take_thread(shared_state& sh)
{
    int n = sh.free_threads.load();
    while (n > 0)
        if (sh.free_threads.compare_exchange_weak(n, n - 1))
            return true;
    return false;
}

// A node whose moves several threads are searching.
struct split_node
{
    const split_node* parent;   // the closest such node above, or nullptr
    const int beta;
    std::atomic<int> alpha;
    std::atomic<bool> cutoff{ false };
    std::atomic<int> next{ 1 };   // the next move to hand out (move 0 is done)

    std::mutex mutex;             // guards the fields below
    int best;
    int best_index = 0;
    int helpers = 0;              // helper threads still working here
    std::condition_variable helpers_done;

    split_node(const split_node* p, int a, int b, int first_score) : parent(p), beta(b), alpha(a), best(first_score) {}
};

// True when this search's result is no longer needed.
bool aborted(const shared_state& sh, const split_node* sp)
{
    if (sh.stop.load(std::memory_order_relaxed))
        return true;
    for (; sp; sp = sp->parent)
        if (sp->cutoff.load(std::memory_order_relaxed))
            return true;
    return false;
}

struct worker
{
    shared_state& sh;
    long long nodes = 0;
    long long next_clock_check = 4096;

    explicit worker(shared_state& s) : sh(s) {}
    ~worker() { sh.nodes += nodes; }

    // The score from `side`'s point of view (sign(side) * board score) when it lies
    // inside (alpha, beta). Otherwise a bound past the same edge of the window:
    // <= alpha means "no better than alpha", >= beta means "at least beta".
    int search(const board& b, int side, int depth, int alpha, int beta, const split_node* sp)
    {
        if (++nodes >= next_clock_check) {
            next_clock_check = nodes + 4096;
            if (sh.deadline && clock_type::now() > *sh.deadline)
                sh.stop = true;
        }
        if (aborted(sh, sp))
            return 0;   // nobody will use it

        const bool over = b.game_over();
        if (over || depth == 0)
            return sign(side) * leaf_score(b, over);
        if (!b.has_moves(side))
            return -search(b, 1 - side, depth - 1, -beta, -alpha, sp);

        if (depth == 1) {
            // The boards after these moves are the last ones looked at: take their scores
            // right here, without sorting and without calls, and stop at the first one
            // that is good enough. (Most positions searched are of this kind.)
            int best = -kInfinity;
            board next;
            for (int pit = first_pit(side); pit < first_pit(side) + 6; pit++) {
                if (!b.move(pit, next))
                    continue;
                nodes++;
                const int s = sign(side) * leaf_score(next, next.game_over());
                if (s > best) {
                    best = s;
                    if (s >= beta)
                        break;
                }
            }
            return best;
        }

        board children[6];
        const int n = ordered_moves(b, side, children);
        int best, best_index;
        search_moves(children, n, side, depth, alpha, beta, sp, best, best_index);
        return best;
    }

    // The best of n moves of `side` (children = the boards after them), scored like
    // search(). Also gives which move it was.
    void search_moves(const board* children, int n, int side, int depth, int alpha, int beta,
                      const split_node* sp, int& best, int& best_index)
    {
        best = -search(children[0], 1 - side, depth - 1, -beta, -alpha, sp);
        best_index = 0;
        if (best > alpha)
            alpha = best;
        if (alpha >= beta || n == 1 || aborted(sh, sp))
            return;

        if (depth < sh.min_split_depth || n < 3 || !share_moves(children, n, side, depth, alpha, beta, sp, best, best_index)) {
            for (int i = 1; i < n; i++) {
                const int s = -search(children[i], 1 - side, depth - 1, -beta, -alpha, sp);
                if (aborted(sh, sp))
                    return;
                if (s > best) {
                    best = s;
                    best_index = i;
                    if (s > alpha) {
                        alpha = s;
                        if (alpha >= beta)
                            return;
                    }
                }
            }
        }
    }

    // search_moves for moves 1..n-1 together with helper threads.
    // False (nothing done) if no thread is free.
    bool share_moves(const board* children, int n, int side, int depth, int alpha, int beta,
                     const split_node* sp, int& best, int& best_index)
    {
        split_node node(sp, alpha, beta, best);
        auto take_moves = [&](worker& w) {
            for (int i; (i = node.next.fetch_add(1)) < n && !aborted(sh, &node);) {
                const int a = node.alpha.load();
                const int s = -w.search(children[i], 1 - side, depth - 1, -beta, -a, &node);
                if (aborted(sh, &node))
                    break;
                std::lock_guard<std::mutex> lock(node.mutex);
                if (s > node.best) {
                    node.best = s;
                    node.best_index = i;
                }
                if (s > node.alpha) {
                    node.alpha = s;
                    if (s >= beta)
                        node.cutoff = true;   // stops the other moves of this node
                }
            }
        };
        auto helper = [&] {
            {
                worker w(sh);
                take_moves(w);
            }
            sh.free_threads++;
            std::lock_guard<std::mutex> lock(node.mutex);   // notify under the lock: node is gone right after
            node.helpers--;
            node.helpers_done.notify_one();
        };

        // up to n - 2 helpers: this thread takes moves too
        for (int started = 0; started < n - 2 && take_thread(sh); started++) {
            {
                std::lock_guard<std::mutex> lock(node.mutex);
                node.helpers++;
            }
            if (!sh.pool->try_run(helper)) {
                sh.free_threads++;
                std::lock_guard<std::mutex> lock(node.mutex);
                node.helpers--;
                break;
            }
        }
        {
            std::lock_guard<std::mutex> lock(node.mutex);
            if (node.helpers == 0 && node.next.load() == 1)
                return false;   // nobody came: the caller searches alone
        }

        take_moves(*this);
        sh.free_threads++;   // only waiting now: another thread may run in our place
        {
            std::unique_lock<std::mutex> lock(node.mutex);
            node.helpers_done.wait(lock, [&] { return node.helpers == 0; });
        }
        sh.free_threads--;

        best = node.best;
        best_index = node.best_index;
        return true;
    }
};

}  // namespace

int minimax(const board& b, int side, int depth)
{
    const bool over = b.game_over();
    if (over || depth == 0)
        return leaf_score(b, over);
    if (!b.has_moves(side))
        return minimax(b, 1 - side, depth - 1);

    int best = -sign(side) * kInfinity;
    board next;
    for (int pit = first_pit(side); pit < first_pit(side) + 6; pit++) {
        if (!b.move(pit, next))
            continue;
        const int s = minimax(next, 1 - side, depth - 1);
        best = side == 0 ? std::max(best, s) : std::min(best, s);
    }
    return best;
}

move_choice best_move(const board& b, int side, int max_depth, const search_options& options)
{
    move_choice result{ -1, 0, 0, 0 };
    if (!b.has_moves(side))
        return result;
    const int threads = options.threads > 0 ? options.threads : int(std::max(1u, std::thread::hardware_concurrency()));
    const double seconds = options.seconds;

    const auto deadline = clock_type::now() +
                          std::chrono::duration_cast<clock_type::duration>(std::chrono::duration<double>(seconds));
    // More pool threads than may run at once: threads waiting for helpers sleep
    // and give their place to others.
    thread_pool pool(threads > 1 && max_depth >= options.min_split_depth ? 4 * threads : 0);
    shared_state sh;
    sh.pool = &pool;
    sh.min_split_depth = options.min_split_depth;

    int pits[6], n = 0;
    board children[6];
    for (int pit = first_pit(side); pit < first_pit(side) + 6; pit++)
        if (b.move(pit, children[n]))
            pits[n++] = pit;

    for (int depth = 1; depth <= max_depth; depth++) {
        sh.free_threads = threads - 1;
        sh.deadline = depth > 1 && seconds > 0 ? &deadline : nullptr;   // depth 1 always finishes
        int best, i;
        {
            worker w(sh);
            w.search_moves(children, n, side, depth, -kInfinity, kInfinity, nullptr, best, i);
        }
        if (sh.stop)
            break;
        result = { pits[i], sign(side) * best, depth, 0 };

        // next depth: this depth's best move first
        std::rotate(pits, pits + i, pits + i + 1);
        std::rotate(children, children + i, children + i + 1);
        if (std::abs(result.score) >= kWin)
            break;   // a forced win or loss: looking deeper cannot change it
    }
    result.nodes = sh.nodes;
    return result;
}
