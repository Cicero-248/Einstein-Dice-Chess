#pragma once

#include "Types.h"

#include <optional>
#include <vector>

namespace einstein::rules {

constexpr Position goal(Side side) {
    return side == Side::Red ? Position{kBoardSize, kBoardSize} : Position{1, 1};
}

std::optional<Side> winner(const Board& board);

// 棋盘必须双方有子、同色编号不重复，且尚未终局。
bool isPlayablePosition(const Board& board);

// 棋盘、行动方或点数无效时，两种查询都返回空集合。
std::vector<int> selectableNumbers(const Board& board, Side side, int dieRoll);
std::vector<Move> legalMoves(const Board& board, Side side, int dieRoll);

enum class MoveError {
    None,
    InvalidPieceNumber,
    GameOver,
    InvalidDie,
    OutOfBounds,
    EmptySource,
    WrongSide,
    NotSelectable,
    InvalidStep,
    InvalidSide,
    DuplicatePieceNumber,
    EmptyBoard
};

struct MoveResult {
    MoveError error;
    Cell captured = std::nullopt;  // 包括吃掉己方棋子的情况。
    std::optional<Side> winner = std::nullopt;  // 仅成功落子后填写胜方。

    bool ok() const { return error == MoveError::None; }
};

MoveError validateMove(const Board& board, Side side, int dieRoll, Move move);

// 失败时棋盘保持原样。成功后由 Game 根据胜负决定是否开始下一回合。
[[nodiscard]] MoveResult applyMove(Board& board, Side side, int dieRoll, Move move);

}  // namespace einstein::rules
