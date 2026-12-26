#include "Evaluation.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>

namespace einstein::ai::detail {
namespace {

// 简化模型每次必使某一枚棋子的距离减一。最慢时先全部走到距角一步。
constexpr int kLastTurn = 1 + kPieceCount * (kBoardSize - 2);

struct Arrival {
    double mean = 0;
    int last = 0;
    std::array<double, kLastTurn + 1> probability{};  // P(T = t)
    std::array<double, kLastTurn + 1> tail{};         // P(T >= t)
    std::array<int, kDieSides + 1> next{};           // 各点数选定的后继
};

class ArrivalTable {
public:
    ArrivalTable() {
        // 键 0 专指已经到角。真实棋局中无子或到角都会直接判胜，不会查表。
        rows_[0].probability[0] = 1;
        rows_[0].tail[0] = 1;
        for (int key = 1; key < kPlace[kPieceCount + 1]; ++key) {
            build(key);
        }
    }

    // 同样需要 t 个己方回合时，先行动的一方先到角。
    double race(int first, int second) const {
        const Arrival& a = rows_[first];
        const Arrival& b = rows_[second];
        double probability = 0;
        for (int t = 1; t <= std::min(a.last, b.last); ++t) {
            probability += a.probability[t] * b.tail[t];
        }
        return probability;
    }

    int next(int key, int die) const { return rows_[key].next[die]; }
    double winNow(int key) const { return rows_[key].probability[1]; }

private:
    std::array<Arrival, kPlace[kPieceCount + 1]> rows_{};

    void build(int key) {
        unsigned mask = 0;
        std::array<int, kPieceCount + 1> after{};
        for (int n = 1; n <= kPieceCount; ++n) {
            const int distance = key / kPlace[n] % kBoardSize;
            if (distance == 0) continue;
            mask |= rules::pieceBit(n);
            after[n] = distance == 1 ? 0 : key - kPlace[n];
        }

        // 每个后继的键都更小。按最小期望回合数选子，平分保留较小编号。
        // 分布也按同一策略累计，每个点数贡献一次，不能把两个候选的机会相加。
        Arrival& row = rows_[key];
        for (int die = 1; die <= kDieSides; ++die) {
            const auto [low, high] = rules::kChoices[mask][die];
            const int a = after[low];
            const int b = after[high];
            const int nextKey = rows_[b].mean < rows_[a].mean - 1e-12 ? b : a;
            row.next[die] = nextKey;
            const Arrival& child = rows_[nextKey];
            row.last = std::max(row.last, child.last + 1);
            assert(row.last <= kLastTurn);
            for (int t = 0; t <= child.last; ++t) {
                row.probability[t + 1] += child.probability[t] / kDieSides;
            }
        }
        double tail = 0;
        for (int t = row.last; t >= 1; --t) {
            tail += row.probability[t];
            row.tail[t] = tail;
            row.mean += t * row.probability[t];
        }
        assert(std::abs(tail - 1) < 1e-10);
    }
};

// 每个存活编号能被哪些点数选中。点数允许二选一时，两枚棋子都要登记。
constexpr auto kRolls = [] {
    std::array<std::array<unsigned, kPieceCount + 1>, 1u << kPieceCount> rolls{};
    for (unsigned mask = 1; mask < rolls.size(); ++mask) {
        for (int die = 1; die <= kDieSides; ++die) {
            const auto [low, high] = rules::kChoices[mask][die];
            rolls[mask][low] |= 1u << (die - 1);
            rolls[mask][high] |= 1u << (die - 1);
        }
    }
    return rolls;
}();

// 取出非空集合中最低的一位，返回从 0 开始的下标。
int takeFirst(unsigned& bits) {
    assert(bits != 0);
#if defined(__GNUC__) || defined(__clang__)
    const int index = __builtin_ctz(bits);
#else
    int index = 0;
    for (unsigned value = bits; !(value & 1u); value >>= 1) ++index;
#endif
    bits &= bits - 1;
    return index;
}

unsigned captureRolls(const SearchBoard& board, Side side, int target) {
    const Team& team = board.team(side);
    // 从目标格沿反方向走一步，即可找到所有攻击者。
    unsigned sources = destinations(opponent(side), 1u << target) & team.occupied;
    unsigned dice = 0;
    while (sources) {
        const int number = std::abs(board.pieceAt(takeFirst(sources)));
        dice |= kRolls[team.mask][number];
    }
    return dice;
}

double contactEstimate(const SearchBoard& board, Side side, const ArrivalTable& table, double race) {
    const Team& us = board.team(side);
    const Team& them = board.team(opponent(side));
    unsigned targets = (destinations(side, us.occupied) | destinations(opponent(side), them.occupied))
                       & (us.occupied | them.occupied);
    if (!targets) return race;

    // 根据目标出局前后的到角概率差估计它的价值。此处只移除目标，走子、应手由搜索处理。
    // 下一方有机会先撤离或反吃，因此给对方的潜在威胁较小的权重。
    constexpr double attackWeight = 0.85;
    constexpr double threatWeight = 0.60;
    constexpr double sacrificeWeight = 0.70;
    std::array<double, kDieSides> gain{}, risk{};
    while (targets) {
        const int to = takeFirst(targets);
        const int piece = board.pieceAt(to);
        const bool ours = (piece > 0) == (side == Side::Red);
        const Side owner = ours ? side : opponent(side);
        const int removed = board.team(owner).distanceKey
                            - geometry(owner, to).distance * kPlace[std::abs(piece)];
        const double after = ours ? table.race(removed, them.distanceKey)
                                  : table.race(us.distanceKey, removed);
        const double change = after - race;
        if (change == 0) continue;

        // 只计对行动方有利的机会。吃掉慢子可能让同伴更容易被选中。
        const Side attacker = change > 0 ? side : opponent(side);
        unsigned dice = captureRolls(board, attacker, to);
        const double value = std::abs(change) * (attacker == owner ? sacrificeWeight : 1.0);
        auto& best = change > 0 ? gain : risk;
        while (dice) {
            const int d = takeFirst(dice);
            best[d] = std::max(best[d], value);  // 同一点数只能走一步
        }
    }
    double correction = 0;
    for (int d = 0; d < kDieSides; ++d) {
        correction += gain[d] * attackWeight - risk[d] * threatWeight;
    }
    // 已能直接到角的点数不会受下一手威胁影响。
    return std::clamp(race + correction / kDieSides, table.winNow(us.distanceKey), 1.0);
}

}  // namespace

double estimateWinProbability(const SearchBoard& board, Side side) {
    // 首次需要时原地构造一次，后续搜索共享只读表，不占用递归栈。
    static const ArrivalTable table;
    const Team& us = board.team(side);
    const Team& them = board.team(opponent(side));
    double probability = table.race(us.distanceKey, them.distanceKey);
    if (!us.single() && !them.single()) return contactEstimate(board, side, table, probability);
    if (them.single()) {
        unsigned captures = captureRolls(board, side, them.onlySquare());
        while (captures) {
            const int die = takeFirst(captures) + 1;
            // 该点数可以吃光，胜率应为 1。只补回原估计中对方会赢的部分；
            // 原本就能到角的点数不再加分。
            const int next = table.next(us.distanceKey, die);
            if (next != 0) probability += table.race(them.distanceKey, next) / kDieSides;
        }
    }
    return std::clamp(probability, 0.0, 1.0);
}

}  // namespace einstein::ai::detail
