#include "Endgame.h"

#include <array>

namespace einstein::ai::detail {
namespace {

// 统一从向右下走的行动方看棋盘。换手时旋转 180 度并交换双方。
constexpr int rotate(int square) { return kSquares - 1 - square; }

class DuelTable {
public:
    DuelTable() {
        for (int us = 0; us < kSquares - 1; ++us) {
            for (int them = 1; them < kSquares; ++them) {
                if (us != them) solve(us, them);
            }
        }
    }

    bool wins(int us, int them) const { return outcomes_[us][them] == Win; }

private:
    enum Outcome { Unknown, Win, Loss };
    std::array<std::array<Outcome, kSquares>, kSquares> outcomes_{};

    // 双方到角的横纵距离之和每步严格减少，不存在循环局面。
    Outcome solve(int us, int them) {
        auto& result = outcomes_[us][them];
        if (result != Unknown) return result;
        const auto& steps = geometry(Side::Red, us);
        for (int i = 0; i < steps.count; ++i) {
            const int to = steps.destinations[i];
            if (to == kSquares - 1 || to == them || solve(rotate(them), rotate(to)) == Loss) {
                return result = Win;
            }
        }
        return result = Loss;
    }
};

}  // namespace

bool winsDuel(const SearchBoard& board, Side side) {
    static const DuelTable table;
    const int us = board.team(side).onlySquare();
    const int them = board.team(opponent(side)).onlySquare();
    return side == Side::Red ? table.wins(us, them) : table.wins(rotate(us), rotate(them));
}

}  // namespace einstein::ai::detail
