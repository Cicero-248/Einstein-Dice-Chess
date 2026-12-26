#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <stdexcept>

namespace einstein {

inline constexpr int kBoardSize = 5;
inline constexpr int kPieceCount = 6;  // 每方棋子数，编号从 1 开始。
inline constexpr int kDieSides = 6;    // 骰子的面数。

enum class Side { Red, Blue };

constexpr bool isValidSide(Side side) {
    return side == Side::Red || side == Side::Blue;
}

constexpr Side opponent(Side side) {
    return side == Side::Red ? Side::Blue : Side::Red;
}

constexpr bool isValidDieRoll(int roll) {
    return roll >= 1 && roll <= kDieSides;
}

struct Position {
    int x;  // 列，从左向右，1 到 5
    int y;  // 行，从上向下，1 到 5
};

constexpr bool operator==(Position a, Position b) {
    return a.x == b.x && a.y == b.y;
}

constexpr bool isOnBoard(Position pos) {
    return pos.x >= 1 && pos.x <= kBoardSize && pos.y >= 1 && pos.y <= kBoardSize;
}

struct Piece {
    Side side;
    int number;

    bool isValidNumber() const {
        return number >= 1 && number <= kPieceCount;
    }
};

constexpr bool operator==(Piece a, Piece b) {
    return a.side == b.side && a.number == b.number;
}

struct Move {
    Position from;
    Position to;
};

constexpr bool operator==(Move a, Move b) {
    return a.from == b.from && a.to == b.to;
}

using Cell = std::optional<Piece>;  // 空格为 std::nullopt。

class Board {
public:
    Cell& at(Position pos) {
        return cells_[index(pos)];
    }

    const Cell& at(Position pos) const {
        return cells_[index(pos)];
    }

    // 仅检查单枚棋子的编号范围。整个局面能否行棋由 Rules 判断。
    bool hasValidPieceNumbers() const {
        for (const Cell& cell : cells_) {
            if (cell && !cell->isValidNumber()) {
                return false;
            }
        }
        return true;
    }

    bool operator==(const Board& other) const {
        return cells_ == other.cells_;
    }

private:
    // 先分别检查行、列，再按行展开，防止 (6, 1) 被误当作 (1, 2)。
    static std::size_t index(Position pos) {
        if (!isOnBoard(pos)) {
            throw std::out_of_range("Position outside the board");
        }
        return static_cast<std::size_t>((pos.y - 1) * kBoardSize + (pos.x - 1));
    }

    std::array<Cell, kBoardSize * kBoardSize> cells_{};
};

enum class Controller { Human, Computer };

constexpr bool isValidController(Controller controller) {
    return controller == Controller::Human || controller == Controller::Computer;
}

// 红蓝各自指定控制者。Game 开局时固定红方先手。
struct Players {
    Controller red = Controller::Human;
    Controller blue = Controller::Computer;

    bool isValid() const {
        return isValidController(red) && isValidController(blue);
    }

    Controller forSide(Side side) const {
        return side == Side::Red ? red : blue;
    }
};

struct GameState {
    Board board;
    Side turn = Side::Red;
    Players players;
    int dieRoll = 0;  // 构造时的占位值。开局后每个回合都有 1 至 6 的点数。

    Controller currentController() const {
        return players.forSide(turn);
    }
};

}  // namespace einstein
