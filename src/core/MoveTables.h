#pragma once

#include "Types.h"

#include <array>

// 棋规和搜索共用。只处理已校验的编号、点数和非空存活集合。
namespace einstein::rules {

constexpr unsigned pieceBit(int number) {
    return 1u << (number - 1);
}

struct Choices {
    int first;
    int second;  // 只有一种选择时与 first 相同。
};

// mask 的低六位依次表示 1 至 6 号是否存活。编号和点数都从 1 开始。
inline constexpr auto kChoices = [] {
    std::array<std::array<Choices, kDieSides + 1>, 1u << kPieceCount> table{};
    for (unsigned mask = 1; mask < table.size(); ++mask) {
        for (int die = 1; die <= kDieSides; ++die) {
            int low = die;
            int high = die;
            while (low > 0 && !(mask & pieceBit(low))) --low;
            while (high <= kPieceCount && !(mask & pieceBit(high))) ++high;
            table[mask][die] = {low > 0 ? low : high, high <= kPieceCount ? high : low};
        }
    }
    return table;
}();

// 顺序也决定 AI 同分时的选择。由调用方过滤越界的目标格。
constexpr std::array<Position, 3> targets(Position from, Side side) {
    const int step = side == Side::Red ? 1 : -1;
    return {Position{from.x + step, from.y},
            Position{from.x, from.y + step},
            Position{from.x + step, from.y + step}};
}

}  // namespace einstein::rules
