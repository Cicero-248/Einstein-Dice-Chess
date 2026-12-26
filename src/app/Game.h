#pragma once

#include "Save.h"
#include "core/Rules.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <random>
#include <vector>

namespace einstein {

enum class Formation { Random, Free };
enum class Difficulty { Easy, Normal, Hard };
using Order = std::array<int, kPieceCount>;
inline constexpr Order initialOrder{1, 2, 3, 4, 5, 6};

struct Layout {
    Order red = initialOrder;
    Order blue = initialOrder;

    Order& forSide(Side side) { return side == Side::Red ? red : blue; }
    const Order& forSide(Side side) const { return side == Side::Red ? red : blue; }
};

const std::array<Position, kPieceCount>& startingSquares(Side side);
bool validOrder(const Order& order);

enum class GamePhase { NotStarted, Playing, Paused, Finished };
enum class TurnError { None, NotPlaying, WrongPlayer, IllegalMove, NoLegalMove, Interrupted };

// 换手后仍能向界面说明刚才是谁掷了几点、走了哪一步。
struct TurnRecord {
    Piece piece;
    int dieRoll;
    Move move;
    Cell captured;
    std::optional<Side> winner;
};

// 读档校验和复盘共用同一套走法还原逻辑。
std::optional<TurnRecord> matchMove(const GameState& from, const Board& target);

struct TurnResult {
    TurnError error;
    rules::MoveError moveError = rules::MoveError::None;
    std::optional<TurnRecord> record = std::nullopt;

    bool ok() const { return error == TurnError::None; }
};

class Game {
public:
    Game();
    explicit Game(unsigned seed);  // 固定种子可复现测试局面。

    // 本地新局固定红方先手。配置无效时返回 false，保留原局和随机数序列。
    [[nodiscard]] bool startNewGame(Players players, Formation formation = Formation::Random, Layout layout = {});
    bool pause();
    bool resume();
    [[nodiscard]] save::Error saveTo(const std::filesystem::path& path) const;
    [[nodiscard]] save::Error loadFrom(const std::filesystem::path& path);

    GamePhase phase() const { return phase_; }
    const GameState& state() const { return state_; }
    // 第 0 盘是开局，第 moveCount() 盘是当前盘。浏览不会改变对局。
    std::size_t moveCount() const { return previous_.size(); }
    const GameState& positionAt(std::size_t ply) const {
        return ply == moveCount() ? state_ : previous_.at(ply);
    }
    std::optional<TurnRecord> recordAt(std::size_t ply) const;
    Difficulty difficulty() const { return difficulty_; }
    void setDifficulty(Difficulty difficulty);

    // 只查询当前回合。暂停、未开始和终局都不接受落子。
    std::vector<int> selectableNumbers() const;
    std::vector<Move> legalMoves() const;

    [[nodiscard]] TurnResult playHuman(Move move);
    // 回调只负责查询暂停请求。搜索期间对局发生变化时，旧走法自动失效。
    [[nodiscard]] TurnResult playComputer(const std::function<bool()>& pauseRequested = {});

private:
    void beginTurn(Side side);
    int rollDie();
    TurnError checkTurn(Controller expected) const;
    TurnResult makeMove(Move move);

    GameState state_;
    save::History previous_;
    GamePhase phase_ = GamePhase::NotStarted;
    std::mt19937 random_;
    // 难度是本次运行的偏好。简单模式选步不消耗布阵和骰子的随机序列。
    Difficulty difficulty_ = Difficulty::Hard;
    std::mt19937 moveRandom_;
    std::uint64_t revision_ = 0;  // 每次成功修改对局后递增，仅用于识别过期的搜索。
};

}  // namespace einstein
