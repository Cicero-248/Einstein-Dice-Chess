#include "AI.h"

#include "Endgame.h"
#include "Evaluation.h"
#include "Rules.h"
#include "SearchBoard.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <vector>

namespace einstein::ai {
namespace {

using Score = std::int64_t;
using Clock = std::chrono::steady_clock;
using detail::SearchBoard;
constexpr Score kWin = 10000;

// 只在常规深度耗尽时检查。独子可能被迫吃子，另两种情况可以当手吃光或拦下即将到角的棋子。
bool needsExtension(const SearchBoard& board, Side side) {
    const auto& us = board.team(side);
    if (us.single()) return true;
    const auto& them = board.team(opponent(side));
    const unsigned goal = 1u << detail::squareOf(rules::goal(opponent(side)));
    const unsigned runners = them.occupied & detail::destinations(side, goal);
    const unsigned targets = them.single() ? them.occupied : runners;
    return targets && (detail::destinations(side, us.occupied) & targets);
}

// 每次选步只在根局面定一次深度，保证同一轮所有候选的分数使用相同的分母。
int localDepth(int pieces) {
    if (pieces >= 9) return 6;
    if (pieces == 8) return 7;
    if (pieces >= 6) return 8;
    if (pieces == 5) return 10;
    return kMaxSearchDepth;
}

// 为最多一手的战术延伸预留一层分母。延伸后的叶子 remaining = -1，
// 普通叶子和提前终局的分支也要补齐相同倍数，才能在同一轮比较。
constexpr Score winScore(int remaining) {
    Score value = kWin * kDieSides;
    for (int i = -1; i < remaining; ++i) value *= kDieSides;
    return value;
}
static_assert(winScore(kMaxSearchDepth - 1) > 0);
static_assert(kMaxSearchDepth <= 16 && 2 * kPieceCount * 5 == 60 && detail::kSquares <= 31);

// 只在限时搜索中估算下一轮。首轮包含冷启动，等两轮完整结果后再预测。
// 取节点增长倍数的一半，限制在 1～6 倍，给下一轮出现大量终局或缓存命中留余地。
constexpr bool timeForNextDepth(Clock::duration left, Clock::duration elapsed,
                                std::uint64_t nodes, std::uint64_t previousNodes) {
    if (left <= Clock::duration::zero()) return false;
    if (!previousNodes) return true;
    const double growth = std::clamp(0.5 * nodes / previousNodes, 1.0, 6.0);
    return left > elapsed * growth;
}
// 本轮耗时 10 个时钟单位，展开数为上轮的 8 倍。剩余 40 个单位时不冒险开新一轮。
static_assert(!timeForNextDepth(Clock::duration{40}, Clock::duration{10}, 800, 100));
static_assert(timeForNextDepth(Clock::duration{41}, Clock::duration{10}, 800, 100));

struct Entry {
    std::uint64_t key = 0;
    Score score = 0;
};

class Search {
public:
    Search(const std::function<bool()>& stop, SearchLimits limits, int pieces)
        : stop_(stop), limits_(limits), timed_(limits.deadline != Clock::time_point::max()),
          bits_(limits.maxDepth <= 6 || pieces <= 4 ? 15 : 18),
          cache_(2u << bits_) {}

    SearchResult run(const Board& board, Side side, const std::vector<Move>& moves,
                     const SearchBoard& position) {
        SearchResult result{moves.front()};
        std::uint64_t previousNodes = 0;
        // 先取得完整的四手基准，再逐手加深。中途停止时不能比较只算了一部分的分数。
        for (int depth = std::min(4, limits_.maxDepth); depth <= limits_.maxDepth; ++depth) {
            const auto start = timed_ ? Clock::now() : Clock::time_point{};
            const auto nodesAtStart = nodes_;
            const Score bound = winScore(depth - 1);
            Score best = -bound - 1;
            Move candidate = moves.front();
            for (Move move : moves) {
                if (interrupted()) return onInterrupt(result);
                auto next = position;
                next.play(side, board.at(move.from)->number, detail::squareOf(move.to));
                const auto reply = beforeRoll(next, opponent(side), depth - 1);
                if (!reply) return onInterrupt(result);
                // 同分时优先保留上一轮的最佳走法，第一次按 Rules 的生成顺序。
                if (-*reply > best || (-*reply == best && result.move == move)) {
                    best = -*reply;
                    candidate = move;
                }
            }
            result.move = candidate;
            result.completedDepth = depth;
            if (best == bound || best == -bound) break;  // 已证必胜或必败
            if (timed_ && depth < limits_.maxDepth) {
                const auto now = Clock::now();
                const auto expanded = nodes_ - nodesAtStart;
                if (!timeForNextDepth(limits_.deadline - now, now - start, expanded, previousNodes)) {
                    return onInterrupt(result);
                }
                previousNodes = expanded;
            }
        }
        return result;
    }

private:
    const std::function<bool()>& stop_;
    SearchLimits limits_;
    const bool timed_;
    unsigned bits_;
    std::vector<Entry> cache_;
    std::uint64_t nodes_ = 0;
    bool cancelled_ = false;

    bool interrupted() {
        cancelled_ = stop_ && stop_();
        return cancelled_ || (timed_ && Clock::now() >= limits_.deadline);
    }

    SearchResult onInterrupt(SearchResult completed) const {
        if (cancelled_) return {std::nullopt, true};
        completed.limited = true;
        return completed;
    }

    // 只缓存尚未掷骰的节点。键的低 60 位为完整棋盘，高 4 位为剩余手数。
    // 红蓝使用不相交的槽位。散列冲突时覆盖旧值，命中必须比较完整键。
    Entry& slot(std::uint64_t key, Side side) {
        const auto mixed = (key ^ (key >> 32)) * 0x9e3779b97f4a7c15ULL;
        const auto index = mixed >> (64 - bits_);
        return cache_[2 * index + static_cast<unsigned>(side)];
    }

    // 分数始终从当前行动方的角度看，换手取反。
    std::optional<Score> beforeRoll(const SearchBoard& board, Side side, int remaining) {
        const auto& us = board.team(side);
        const Side them = opponent(side);
        if (us.single() && board.team(them).single()) {
            const Score value = winScore(remaining);
            return detail::winsDuel(board, side) ? value : -value;
        }
        // 延伸时沿用完整的逐点数选步、节点预算和暂停检查，也允许避让或主动吃己子。
        if (remaining < 0 || (remaining == 0 && !needsExtension(board, side))) {
            const double p = detail::estimateWinProbability(board, side);
            const Score estimate = std::llround((2 * p - 1) * kDieSides * (kWin - 1));
            return remaining < 0 ? estimate : estimate * kDieSides;
        }

        const auto key = board.positionKey() | (static_cast<std::uint64_t>(remaining) << 60);
        Entry& entry = slot(key, side);
        if (entry.key == key) return entry.score;
        // 限时对局更频繁地检查截止时刻。战术延伸也计入展开次数。
        const bool poll = timed_ ? nodes_ % 32 == 0 : nodes_ % 128 == 0;
        if ((poll && interrupted()) ||
            (limits_.maxNodes && nodes_ >= limits_.maxNodes)) {
            return std::nullopt;
        }
        ++nodes_;

        std::array<Score, kPieceCount + 1> best{};
        const Score won = winScore(remaining - 1);
        for (int n = 1; n <= kPieceCount; ++n) {
            if (!(us.mask & rules::pieceBit(n))) continue;
            const auto& steps = detail::geometry(side, us.square[n]);
            if (steps.distance == 1) {
                best[n] = won;  // 允许吃己子，到角的一步一定合法。
                continue;
            }
            best[n] = -won;
            for (int i = 0; i < steps.count; ++i) {
                auto next = board;
                if (next.play(side, n, steps.destinations[i])) {
                    best[n] = won;
                    break;
                }
                const auto reply = beforeRoll(next, them, remaining - 1);
                if (!reply) return std::nullopt;
                best[n] = std::max(best[n], -*reply);
                if (best[n] == won) break;
            }
        }

        // 先知道骰点再选子。每枚棋子的最佳分数可以供多个点数复用。
        Score sum = 0;
        for (int die = 1; die <= kDieSides; ++die) {
            const auto [a, b] = rules::kChoices[us.mask][die];
            sum += std::max(best[a], best[b]);
        }
        entry = {key, sum};  // 不缓存被取消或超时打断的结果
        return sum;
    }
};

}  // namespace

SearchResult search(const Board board, Side side, int dieRoll,
                    const std::function<bool()>& shouldStop, SearchLimits limits) {
    const auto moves = rules::legalMoves(board, side, dieRoll);
    if (moves.empty()) return {};
    if (shouldStop && shouldStop()) return {std::nullopt, true};
    if (moves.size() == 1) return {moves.front()};

    // 即使预算很小，也先检查全部直接胜着。
    const SearchBoard position(board);
    const bool duel = position.team(side).single() && position.team(opponent(side)).single();
    std::optional<Move> forcedWin;
    for (Move move : moves) {
        auto next = position;
        if (next.play(side, board.at(move.from)->number, detail::squareOf(move.to))) return {move};
        if (duel && !forcedWin && !detail::winsDuel(next, opponent(side))) forcedWin = move;
    }
    if (duel) return {forcedWin.value_or(moves.front())};
    if (limits.deadline != Clock::time_point::max() && Clock::now() >= limits.deadline) {
        return {moves.front(), false, 0, true};
    }
    const std::bitset<kPieceCount> red(position.team(Side::Red).mask);
    const std::bitset<kPieceCount> blue(position.team(Side::Blue).mask);
    const int pieces = static_cast<int>(red.count() + blue.count());
    if (limits.maxDepth == 0) {
        limits.maxDepth = localDepth(pieces);
        // 防止少子却分支很多的局面耗时过长。固定节点预算让本地复盘不受机器快慢影响。
        if (limits.maxDepth > 6 && !limits.maxNodes) limits.maxNodes = 250'000;
    } else {
        limits.maxDepth = std::clamp(limits.maxDepth, 1, kMaxSearchDepth);
    }
    return Search(shouldStop, limits, pieces).run(board, side, moves, position);
}

std::optional<Move> chooseMove(const Board& board, Side side, int dieRoll) {
    return search(board, side, dieRoll, {}).move;
}

}  // namespace einstein::ai
