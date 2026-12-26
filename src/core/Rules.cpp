#include "Rules.h"
#include "MoveTables.h"

#include <algorithm>
#include <array>

namespace einstein::rules {

std::optional<Side> winner(const Board& board) {
    for (Side side : {Side::Red, Side::Blue}) {
        const Cell& corner = board.at(goal(side));
        if (corner && corner->side == side) {
            return side;
        }
    }

    bool hasRed = false;
    bool hasBlue = false;
    for (int y = 1; y <= kBoardSize; ++y) {
        for (int x = 1; x <= kBoardSize; ++x) {
            const Cell& cell = board.at({x, y});
            if (!cell) {
                continue;
            }
            if (cell->side == Side::Red) {
                hasRed = true;
            } else {
                hasBlue = true;
            }
            if (hasRed && hasBlue) {
                return std::nullopt;
            }
        }
    }
    if (hasRed) {
        return Side::Red;
    }
    if (hasBlue) {
        return Side::Blue;
    }
    return std::nullopt;
}

namespace {

// 存档、平台、AI 和直接走棋共用同一套检查。先验证编号，再用它查表。
MoveError positionError(const Board& board) {
    std::array<bool, kPieceCount + 1> redSeen{};
    std::array<bool, kPieceCount + 1> blueSeen{};
    bool hasPiece = false;
    for (int y = 1; y <= kBoardSize; ++y) {
        for (int x = 1; x <= kBoardSize; ++x) {
            const Cell& cell = board.at({x, y});
            if (!cell) {
                continue;
            }
            if (!isValidSide(cell->side)) {
                return MoveError::InvalidSide;
            }
            if (!cell->isValidNumber()) {
                return MoveError::InvalidPieceNumber;
            }
            auto& seen = cell->side == Side::Red ? redSeen : blueSeen;
            if (seen[cell->number]) {
                return MoveError::DuplicatePieceNumber;
            }
            seen[cell->number] = true;
            hasPiece = true;
        }
    }
    if (!hasPiece) {
        return MoveError::EmptyBoard;
    }
    // 只剩一方时，winner 也会判定终局。
    if (winner(board)) {
        return MoveError::GameOver;
    }
    return MoveError::None;
}

MoveError turnError(const Board& board, Side side, int dieRoll) {
    if (!isValidSide(side)) {
        return MoveError::InvalidSide;
    }
    const MoveError error = positionError(board);
    if (error != MoveError::None) {
        return error;
    }
    if (!isValidDieRoll(dieRoll)) {
        return MoveError::InvalidDie;
    }
    return MoveError::None;
}

struct Candidate {
    int number;
    Position pos;
};

std::vector<Candidate> candidates(const Board& board, Side side, int dieRoll) {
    unsigned mask = 0;
    std::array<Position, kPieceCount + 1> positions{};
    for (int y = 1; y <= kBoardSize; ++y) {
        for (int x = 1; x <= kBoardSize; ++x) {
            const Cell& cell = board.at({x, y});
            if (!cell || cell->side != side) {
                continue;
            }
            mask |= pieceBit(cell->number);
            positions[cell->number] = {x, y};
        }
    }

    const auto [first, second] = kChoices[mask][dieRoll];
    if (first == second) {
        return {{first, positions[first]}};
    }
    return {{first, positions[first]}, {second, positions[second]}};
}

}  // namespace

bool isPlayablePosition(const Board& board) {
    return positionError(board) == MoveError::None;
}

std::vector<int> selectableNumbers(const Board& board, Side side, int dieRoll) {
    std::vector<int> numbers;
    if (turnError(board, side, dieRoll) == MoveError::None) {
        for (const Candidate& piece : candidates(board, side, dieRoll)) {
            numbers.push_back(piece.number);
        }
    }
    return numbers;
}

std::vector<Move> legalMoves(const Board& board, Side side, int dieRoll) {
    std::vector<Move> moves;
    if (turnError(board, side, dieRoll) != MoveError::None) {
        return moves;
    }
    for (const Candidate& piece : candidates(board, side, dieRoll)) {
        for (Position to : targets(piece.pos, side)) {
            if (isOnBoard(to)) {
                moves.push_back({piece.pos, to});
            }
        }
    }
    return moves;
}

MoveError validateMove(const Board& board, Side side, int dieRoll, Move move) {
    const MoveError error = turnError(board, side, dieRoll);
    if (error != MoveError::None) {
        return error;
    }
    if (!isOnBoard(move.from) || !isOnBoard(move.to)) {
        return MoveError::OutOfBounds;
    }
    const Cell& source = board.at(move.from);
    if (!source) {
        return MoveError::EmptySource;
    }
    if (source->side != side) {
        return MoveError::WrongSide;
    }

    const auto choices = candidates(board, side, dieRoll);
    const auto selected = [move](const Candidate& piece) { return piece.pos == move.from; };
    if (std::none_of(choices.begin(), choices.end(), selected)) {
        return MoveError::NotSelectable;
    }
    const auto options = targets(move.from, side);
    if (std::find(options.begin(), options.end(), move.to) == options.end()) {
        return MoveError::InvalidStep;
    }
    return MoveError::None;
}

MoveResult applyMove(Board& board, Side side, int dieRoll, Move move) {
    const MoveError error = validateMove(board, side, dieRoll, move);
    if (error != MoveError::None) {
        return {error};
    }

    // 落点原有棋子无论阵营都被吃掉，覆盖前先留给界面或棋谱使用。
    const Cell captured = board.at(move.to);
    board.at(move.to) = board.at(move.from);
    board.at(move.from).reset();
    return {MoveError::None, captured, winner(board)};
}

}  // namespace einstein::rules
