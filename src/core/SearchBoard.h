#pragma once

#include "MoveTables.h"
#include "Rules.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>

namespace einstein::ai::detail {

inline constexpr int kSquares = kBoardSize * kBoardSize;

constexpr int squareOf(Position pos) {
    return (pos.y - 1) * kBoardSize + pos.x - 1;
}

struct SquareInfo {
    std::array<int, 3> destinations{};
    int count = 0;
    int distance = 0;
};

// 按照 Rules 的移动方向预先过滤边界。每个未到角的棋子至少有一步。
inline constexpr auto kGeometry = [] {
    std::array<std::array<SquareInfo, kSquares>, 2> table{};
    for (Side side : {Side::Red, Side::Blue}) {
        for (int i = 0; i < kSquares; ++i) {
            const Position pos{i % kBoardSize + 1, i / kBoardSize + 1};
            auto& entry = table[static_cast<int>(side)][i];
            for (Position to : rules::targets(pos, side)) {
                if (isOnBoard(to)) {
                    entry.destinations[entry.count++] = squareOf(to);
                }
            }
            const int dx = side == Side::Red ? kBoardSize - pos.x : pos.x - 1;
            const int dy = side == Side::Red ? kBoardSize - pos.y : pos.y - 1;
            entry.distance = std::max(dx, dy);
        }
    }
    return table;
}();

constexpr const SquareInfo& geometry(Side side, int square) {
    return kGeometry[static_cast<int>(side)][square];
}

// 六个五进制位，低位是 1 号。出局记 0，存活记最快到角步数。
inline constexpr auto kPlace = [] {
    std::array<int, kPieceCount + 2> place{};
    place[1] = 1;
    for (int i = 2; i <= kPieceCount + 1; ++i) place[i] = place[i - 1] * kBoardSize;
    return place;
}();

struct Team {
    unsigned mask = 0;
    unsigned occupied = 0;  // 第 i 位表示第 i 格有本方棋子
    int distanceKey = 0;
    std::array<std::uint8_t, kPieceCount + 1> square{};

    bool single() const {
        return mask != 0 && (mask & (mask - 1)) == 0;
    }

    int onlySquare() const {
        assert(single());
        return square[rules::kChoices[mask][1].first];
    }
};

// 同时求一组棋子的全部落点。先屏蔽左右边界，避免跨行。
inline constexpr unsigned kLeftFile = [] {
    unsigned file = 0;
    for (int i = 0; i < kSquares; i += kBoardSize) file |= 1u << i;
    return file;
}();

constexpr unsigned destinations(Side side, unsigned squares) {
    if (side == Side::Red) {
        const unsigned right = (squares & ~(kLeftFile << (kBoardSize - 1))) << 1;
        return (right | ((squares | right) << kBoardSize)) & ((1u << kSquares) - 1);
    }
    const unsigned left = (squares & ~kLeftFile) >> 1;
    return left | ((squares | left) >> kBoardSize);
}

// 仅从通过 Rules 校验的局面构造。正数为红子，负数为蓝子，0 为空。
// 每个分支复制整个小棋盘，移动时只更新涉及的棋子和对应的距离位。
class SearchBoard {
public:
    explicit SearchBoard(const Board& board) {
        for (int y = 1; y <= kBoardSize; ++y) {
            for (int x = 1; x <= kBoardSize; ++x) {
                if (const auto& cell = board.at({x, y})) {
                    put(cell->side, cell->number, squareOf({x, y}));
                }
            }
        }
    }

    const Team& team(Side side) const { return teams_[static_cast<int>(side)]; }
    int pieceAt(int square) const { return cells_[square]; }  // 红正蓝负，空格为 0

    // 按阵营和编号给每枚棋子分配 5 位。0 表示出局，其余 1..25 对应棋盘格。
    // 距角距离相同的棋子可能处在不同格，不能只按 distanceKey 复用搜索结果。
    std::uint64_t positionKey() const { return key_; }

    // 只接收已生成的走法。吃己方和对方都要移除落点原棋子。
    // 返回 true 表示到角或吃光对手，调用方须立即结束该分支。
    bool play(Side side, int number, int to) {
        const int captured = cells_[to];
        if (captured > 0) remove(Side::Red, captured);
        if (captured < 0) remove(Side::Blue, -captured);
        remove(side, number);
        put(side, number, to);
        return to == squareOf(rules::goal(side)) || team(opponent(side)).mask == 0;
    }

private:
    std::array<Team, 2> teams_{};
    std::array<std::int8_t, kSquares> cells_{};
    std::uint64_t key_ = 0;

    static constexpr int shift(Side side, int number) {
        return 5 * (static_cast<int>(side) * kPieceCount + number - 1);
    }

    void put(Side side, int number, int to) {
        Team& t = teams_[static_cast<int>(side)];
        t.mask |= rules::pieceBit(number);
        t.occupied |= 1u << to;
        t.square[number] = static_cast<std::uint8_t>(to);
        t.distanceKey += kPlace[number] * geometry(side, to).distance;
        cells_[to] = static_cast<std::int8_t>(side == Side::Red ? number : -number);
        key_ |= static_cast<std::uint64_t>(to + 1) << shift(side, number);
    }

    void remove(Side side, int number) {
        Team& t = teams_[static_cast<int>(side)];
        const int from = t.square[number];
        t.mask &= ~rules::pieceBit(number);
        t.occupied &= ~(1u << from);
        t.distanceKey -= kPlace[number] * geometry(side, from).distance;
        cells_[from] = 0;
        key_ &= ~(std::uint64_t{31} << shift(side, number));
    }
};

}  // namespace einstein::ai::detail
