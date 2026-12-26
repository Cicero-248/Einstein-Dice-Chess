#include "Game.h"

#include "core/AI.h"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace einstein {
namespace {

// 自由布阵按下列顺序读取编号，蓝方旋转 180 度对应红方。
const std::array<Position, kPieceCount> redStart{{
    {1, 1}, {2, 1}, {3, 1},
    {1, 2}, {2, 2},
    {1, 3}
}};
const std::array<Position, kPieceCount> blueStart{{
    {5, 5}, {4, 5}, {3, 5},
    {5, 4}, {4, 4},
    {5, 3}
}};

void placePieces(Board& board, Side side, Order numbers, bool shuffle, std::mt19937& random) {
    const auto& squares = startingSquares(side);
    if (shuffle) {
        std::shuffle(numbers.begin(), numbers.end(), random);
    }
    for (int i = 0; i < kPieceCount; ++i) {
        board.at(squares[i]) = Piece{side, numbers[i]};
    }
}

}  // namespace

const std::array<Position, kPieceCount>& startingSquares(Side side) {
    return side == Side::Red ? redStart : blueStart;
}

bool validOrder(const Order& order) {
    return std::is_permutation(order.begin(), order.end(), initialOrder.begin());
}

std::optional<TurnRecord> matchMove(const GameState& from, const Board& target) {
    for (auto move : rules::legalMoves(from.board, from.turn, from.dieRoll)) {
        auto board = from.board;
        const auto result = rules::applyMove(board, from.turn, from.dieRoll, move);
        if (result.ok() && board == target) {
            return TurnRecord{*board.at(move.to), from.dieRoll, move, result.captured, result.winner};
        }
    }
    return std::nullopt;
}

std::optional<TurnRecord> Game::recordAt(std::size_t ply) const {
    if (!ply || ply > moveCount()) return std::nullopt;
    return matchMove(positionAt(ply - 1), positionAt(ply).board);
}

Game::Game() : Game(std::random_device{}()) {}

Game::Game(unsigned seed) : random_(seed), moveRandom_(seed ^ 0x9e3779b9u) {}

void Game::setDifficulty(Difficulty difficulty) {
    if (difficulty_ == difficulty) return;
    difficulty_ = difficulty;
    ++revision_;
}

bool Game::startNewGame(Players players, Formation formation, Layout layout) {
    if (!players.isValid() || (formation != Formation::Free && formation != Formation::Random)) {
        return false;
    }
    const auto randomize = [&](Side side) {
        return formation == Formation::Random || players.forSide(side) == Controller::Computer;
    };
    for (Side side : {Side::Red, Side::Blue}) {
        if (!randomize(side) && !validOrder(layout.forSide(side))) return false;
    }
    previous_.clear();
    state_ = GameState{};
    for (Side side : {Side::Red, Side::Blue}) {
        const bool shuffle = randomize(side);
        placePieces(state_.board, side, shuffle ? initialOrder : layout.forSide(side), shuffle, random_);
    }
    state_.players = players;
    beginTurn(Side::Red);
    phase_ = GamePhase::Playing;
    ++revision_;
    return true;
}

// 只有开局和成功换手会开始新回合。暂停恢复、读档都沿用原点数。
void Game::beginTurn(Side side) {
    state_.turn = side;
    state_.dieRoll = rollDie();
}

int Game::rollDie() {
    std::uniform_int_distribution<int> roll(1, kDieSides);
    return roll(random_);
}

bool Game::pause() {
    if (phase_ != GamePhase::Playing) {
        return false;
    }
    phase_ = GamePhase::Paused;
    ++revision_;
    return true;
}

bool Game::resume() {
    if (phase_ != GamePhase::Paused) {
        return false;
    }
    phase_ = GamePhase::Playing;
    ++revision_;
    return true;
}

save::Error Game::saveTo(const std::filesystem::path& path) const {
    if (phase_ != GamePhase::Playing && phase_ != GamePhase::Paused) {
        return save::Error::NoActiveGame;
    }
    return save::write(path, state_, previous_);
}

save::Error Game::loadFrom(const std::filesystem::path& path) {
    const auto error = save::read(path, state_, previous_);
    if (error == save::Error::None) {
        phase_ = GamePhase::Playing;
        ++revision_;
    }
    return error;
}

std::vector<int> Game::selectableNumbers() const {
    if (phase_ != GamePhase::Playing) {
        return {};
    }
    return rules::selectableNumbers(state_.board, state_.turn, state_.dieRoll);
}

std::vector<Move> Game::legalMoves() const {
    if (phase_ != GamePhase::Playing) {
        return {};
    }
    return rules::legalMoves(state_.board, state_.turn, state_.dieRoll);
}

TurnError Game::checkTurn(Controller expected) const {
    if (phase_ != GamePhase::Playing) {
        return TurnError::NotPlaying;
    }
    if (state_.currentController() != expected) {
        return TurnError::WrongPlayer;
    }
    return TurnError::None;
}

TurnResult Game::playHuman(Move move) {
    const auto error = checkTurn(Controller::Human);
    if (error != TurnError::None) {
        return {error};
    }
    return makeMove(move);
}

TurnResult Game::playComputer(const std::function<bool()>& pauseRequested) {
    const auto error = checkTurn(Controller::Computer);
    if (error != TurnError::None) {
        return {error};
    }

    // 回调可能触发其他界面操作。即使重新读入相同局面，旧搜索也应失效。
    const auto startRevision = revision_;
    const auto shouldStop = [&]() {
        const bool requested = pauseRequested && pauseRequested();
        return requested || revision_ != startRevision;
    };
    const auto choose = [&]() -> ai::SearchResult {
        if (difficulty_ == Difficulty::Hard)
            return ai::search(state_.board, state_.turn, state_.dieRoll, shouldStop);
        if (shouldStop()) return {std::nullopt, true};
        const auto moves = legalMoves();
        if (moves.empty()) return {};
        if (difficulty_ == Difficulty::Easy) {
            std::uniform_int_distribution<std::size_t> pick(0, moves.size()-1);
            return {moves[pick(moveRandom_)]};
        }

        // 普通难度只看当前一步。优先取胜、吃敌子、向目标靠近，尽量避免自吃。
        Move best = moves.front();
        int bestScore = -100;
        for (const Move move : moves) {
            Board board = state_.board;
            const auto result = rules::applyMove(board, state_.turn, state_.dieRoll, move);
            if (result.winner == state_.turn) return {move};
            const auto goal = rules::goal(state_.turn);
            int score = -std::abs(goal.x - move.to.x) - std::abs(goal.y - move.to.y);
            if (result.captured) score += result.captured->side == state_.turn ? -10 : 10;
            if (score > bestScore) {
                best = move;
                bestScore = score;
            }
        }
        return {best};
    };
    const auto choice = choose();
    if (choice.cancelled || shouldStop()) {
        if (revision_ == startRevision) {
            pause();  // 只暂停本次搜索所属的对局。
        }
        return {TurnError::Interrupted};
    }
    if (!choice.move) {
        return {TurnError::NoLegalMove};
    }
    return makeMove(*choice.move);
}

TurnResult Game::makeMove(Move move) {
    const auto before = state_;
    const auto result = rules::applyMove(state_.board, state_.turn, state_.dieRoll, move);
    if (!result.ok()) {
        return {TurnError::IllegalMove, result.error};
    }

    previous_.push_back(before);
    // 成功后棋子已在终点。先保留本手信息，再决定是否换手。
    const TurnRecord record{*state_.board.at(move.to), state_.dieRoll, move,
                            result.captured, result.winner};
    if (result.winner) {
        phase_ = GamePhase::Finished;
    } else {
        beginTurn(opponent(state_.turn));
    }
    ++revision_;
    return {TurnError::None, rules::MoveError::None, record};
}

}  // namespace einstein
