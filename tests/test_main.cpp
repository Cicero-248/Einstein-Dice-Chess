#include "HistoryFixtures.h"
#include "app/Game.h"
#include "cli/Cli.h"
#include "core/AI.h"
#include "core/Evaluation.h"
#include "core/Rules.h"
#include "core/SearchBoard.h"
#include "core/Types.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace einstein;

// 与 assert 不同，Release 构建也会执行检查。可变参数允许写 Move{{...}, {...}}。
void check(bool passed, int line, const char* expression) {
    if (!passed) {
        throw std::runtime_error("line " + std::to_string(line) + ": " + expression);
    }
}

#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), __LINE__, #__VA_ARGS__)

void testBoardCoordinates() {
    Board board;
    for (int y = 1; y <= 5; ++y) {
        for (int x = 1; x <= 5; ++x) {
            CHECK(!board.at({x, y}));
            board.at({x, y}) = Piece{Side::Red, 1};
        }
    }
    board.at({2, 4}) = Piece{Side::Blue, 6};
    const Board& view = board;
    CHECK(view.at({2, 4}) == Piece{Side::Blue, 6});
    CHECK(view.at({4, 2}) == Piece{Side::Red, 1});
}

void testBoardBounds() {
    const Board board;
    for (Position pos : {Position{0, 1}, {6, 1}, {5, 0}, {1, 6}, {-1, 3}}) {
        CHECK(!isOnBoard(pos));
        bool rejected = false;
        try {
            board.at(pos);
        } catch (const std::out_of_range&) {
            rejected = true;
        }
        CHECK(rejected);
    }
}

void testPieceNumbers() {
    const Piece zero{Side::Red, 0};
    const Piece first{Side::Red, 1};
    const Piece last{Side::Blue, 6};
    const Piece seven{Side::Blue, 7};
    CHECK(!zero.isValidNumber());
    CHECK(first.isValidNumber());
    CHECK(last.isValidNumber());
    CHECK(!seven.isValidNumber());
}

void testDieRolls() {
    CHECK(!isValidDieRoll(0));
    CHECK(isValidDieRoll(1));
    CHECK(isValidDieRoll(6));
    CHECK(!isValidDieRoll(7));
}

void testStateCopy() {
    GameState game;
    game.players = {Controller::Computer, Controller::Human};
    game.turn = Side::Blue;
    game.dieRoll = 4;
    game.board.at({5, 3}) = Piece{Side::Blue, 4};
    CHECK(game.currentController() == Controller::Human);

    GameState copy = game;
    CHECK(copy.board == game.board && copy.dieRoll == 4);
    copy.board.at({5, 3}).reset();
    copy.turn = opponent(copy.turn);
    copy.dieRoll = 2;
    CHECK(game.board.at({5, 3}) == Piece{Side::Blue, 4});
    CHECK(game.turn == Side::Blue && game.dieRoll == 4);
}

void testSelectionExamples() {
    Board board;
    board.at({1, 1}) = Piece{Side::Red, 1};
    board.at({2, 2}) = Piece{Side::Red, 3};
    board.at({3, 2}) = Piece{Side::Red, 6};
    board.at({4, 4}) = Piece{Side::Blue, 4};
    CHECK(rules::selectableNumbers(board, Side::Red, 3) == std::vector<int>{3});
    CHECK(rules::selectableNumbers(board, Side::Red, 4) == std::vector<int>{3, 6});
    CHECK(rules::selectableNumbers(board, Side::Red, 5) == std::vector<int>{3, 6});
    CHECK(rules::legalMoves(board, Side::Red, 4).size() == 6);
    CHECK(rules::selectableNumbers(board, Side::Blue, 1) == std::vector<int>{4});
}

void testPieceAndDieErrors() {
    Board board;
    board.at({2, 2}) = Piece{Side::Red, 7};
    board.at({4, 4}) = Piece{Side::Blue, 1};
    const Move move{{2, 2}, {3, 3}};

    // 点数合法，但棋盘上的 7 号不能作为替代棋子参与选子。
    const Board before = board;
    const auto badPiece = rules::applyMove(board, Side::Red, 6, move);
    CHECK(badPiece.error == rules::MoveError::InvalidPieceNumber);
    CHECK(board == before);
    CHECK(rules::selectableNumbers(board, Side::Red, 6).empty());
    CHECK(rules::legalMoves(board, Side::Red, 6).empty());

    // 改正棋子编号后，分别尝试无效点数和有效点数。
    board.at({2, 2}) = Piece{Side::Red, 6};
    const Board corrected = board;
    const auto badRoll = rules::applyMove(board, Side::Red, 7, move);
    CHECK(badRoll.error == rules::MoveError::InvalidDie);
    CHECK(board == corrected);
    CHECK(rules::applyMove(board, Side::Red, 6, move).ok());
}

void testPositionChecks() {
    using rules::MoveError;
    Board board;
    const Move move{{1, 1}, {2, 2}};
    const auto reject = [&](Side side, MoveError error) {
        const Board before = board;
        CHECK(rules::selectableNumbers(board, side, 3).empty());
        CHECK(rules::legalMoves(board, side, 3).empty());
        CHECK(!ai::chooseMove(board, side, 3));
        CHECK(rules::validateMove(board, side, 3, move) == error);
        CHECK(rules::applyMove(board, side, 3, move).error == error);
        CHECK(board == before);
    };
    CHECK(!rules::isPlayablePosition(board));
    reject(Side::Red, MoveError::EmptyBoard);

    board.at({1, 1}) = Piece{Side::Red, 3};
    board.at({4, 4}) = Piece{Side::Blue, 3};
    CHECK(rules::isPlayablePosition(board));  // 对方的 3 号不算重号。
    reject(static_cast<Side>(99), MoveError::InvalidSide);
    for (Side side : {Side::Red, Side::Blue}) {
        board.at({2, 1}) = Piece{side, 3};
        CHECK(!rules::isPlayablePosition(board));
        reject(Side::Red, MoveError::DuplicatePieceNumber);
    }
    board.at({2, 1}) = Piece{static_cast<Side>(99), 4};
    CHECK(!rules::isPlayablePosition(board));
    reject(Side::Red, MoveError::InvalidSide);

    board.at({2, 1}).reset();
    CHECK(rules::applyMove(board, Side::Red, 3, move).ok());
}

// 直接从在场编号中向两侧查找，核对共享选子表的结果。
std::vector<int> expectedNumbers(const std::array<bool, 7>& present, int dieRoll) {
    if (present[dieRoll]) {
        return {dieRoll};
    }
    std::vector<int> result;
    for (int direction : {-1, 1}) {
        for (int n = dieRoll + direction; n >= 1 && n <= 6; n += direction) {
            if (present[n]) {
                result.push_back(n);
                break;
            }
        }
    }
    return result;
}

void testAllSelections() {
    // 六个二进制位分别表示 1 至 6 号是否在盘上，排除全空集合。
    for (Side side : {Side::Red, Side::Blue}) {
        for (int mask = 1; mask < (1 << 6); ++mask) {
            Board board;
            std::array<bool, 7> present{};
            for (int n = 1; n <= 6; ++n) {
                present[n] = (mask & (1 << (n - 1))) != 0;
                if (present[n]) {
                    board.at({2 + (n - 1) % 3, 2 + (n - 1) / 3}) = Piece{side, n};
                }
            }
            for (int dieRoll = 1; dieRoll <= 6; ++dieRoll) {
                board.at({4, 4}) = Piece{opponent(side), dieRoll};
                CHECK(rules::selectableNumbers(board, side, dieRoll) == expectedNumbers(present, dieRoll));
            }
        }
    }
}

std::vector<Position> squarePositions(int first, int last) {
    std::vector<Position> positions;
    for (int y = first; y <= last; ++y) {
        for (int x = first; x <= last; ++x) {
            positions.push_back({x, y});
        }
    }
    return positions;
}

void testStepGeometry() {
    // 每方 24 个未到终点的起点，终点遍历整盘和外围一圈。
    const auto destinations = squarePositions(0, 6);
    for (Side side : {Side::Red, Side::Blue}) {
        const int sign = side == Side::Red ? 1 : -1;
        for (Position from : squarePositions(1, 5)) {
            if (from == rules::goal(side)) {
                continue;
            }
            Board board;
            board.at(from) = Piece{side, 2};
            board.at(rules::goal(side)) = Piece{opponent(side), 1};
            const auto moves = rules::legalMoves(board, side, 2);
            for (Position to : destinations) {
                const Move move{from, to};
                const int dx = sign * (to.x - from.x);
                const int dy = sign * (to.y - from.y);
                const bool inside = to.x >= 1 && to.x <= 5 && to.y >= 1 && to.y <= 5;
                const bool step = dx >= 0 && dx <= 1 && dy >= 0 && dy <= 1 && dx + dy > 0;
                const bool legal = inside && step;
                CHECK(std::count(moves.begin(), moves.end(), move) == (legal ? 1 : 0));
                CHECK((rules::validateMove(board, side, 2, move) == rules::MoveError::None) == legal);
            }
        }
    }
}

void testRejectedMoves() {
    using rules::MoveError;
    GameState game;
    game.dieRoll = 4;
    game.board.at({2, 2}) = Piece{Side::Red, 1};
    game.board.at({5, 3}) = Piece{Side::Red, 4};
    game.board.at({4, 4}) = Piece{Side::Blue, 2};
    const Board before = game.board;
    const auto reject = [&](Move move, MoveError error) {
        const auto result = rules::applyMove(game.board, game.turn, game.dieRoll, move);
        CHECK(result.error == error && !result.captured && !result.winner);
        CHECK(game.board == before && game.turn == Side::Red && game.dieRoll == 4);
    };
    reject({{0, 1}, {1, 1}}, MoveError::OutOfBounds);
    reject({{5, 3}, {6, 3}}, MoveError::OutOfBounds);
    reject({{1, 1}, {1, 2}}, MoveError::EmptySource);
    reject({{4, 4}, {5, 4}}, MoveError::WrongSide);
    reject({{2, 2}, {3, 3}}, MoveError::NotSelectable);
    reject({{5, 3}, {4, 3}}, MoveError::InvalidStep);
    reject({{5, 3}, {5, 3}}, MoveError::InvalidStep);
    reject({{5, 3}, {5, 5}}, MoveError::InvalidStep);

    const Move valid{{5, 3}, {5, 4}};
    for (int dieRoll : {-1, 0, 7}) {
        CHECK(rules::selectableNumbers(game.board, game.turn, dieRoll).empty());
        CHECK(rules::legalMoves(game.board, game.turn, dieRoll).empty());
        const auto result = rules::applyMove(game.board, game.turn, dieRoll, valid);
        CHECK(result.error == MoveError::InvalidDie);
        CHECK(game.board == before);
    }
    CHECK(rules::applyMove(game.board, game.turn, game.dieRoll, valid).ok());
}

void testCaptures() {
    Board board;
    board.at({2, 2}) = Piece{Side::Red, 1};
    board.at({3, 2}) = Piece{Side::Red, 6};
    board.at({4, 3}) = Piece{Side::Blue, 6};
    board.at({5, 5}) = Piece{Side::Blue, 3};
    const auto own = rules::applyMove(board, Side::Red, 1, {{2, 2}, {3, 2}});
    CHECK(own.ok() && !own.winner && own.captured == Piece{Side::Red, 6});
    CHECK(!board.at({2, 2}) && board.at({3, 2}) == Piece{Side::Red, 1});
    CHECK(rules::selectableNumbers(board, Side::Red, 6) == std::vector<int>{1});

    const auto enemy = rules::applyMove(board, Side::Red, 6, {{3, 2}, {4, 3}});
    CHECK(enemy.ok() && !enemy.winner && enemy.captured == Piece{Side::Blue, 6});
    CHECK(!board.at({3, 2}) && board.at({4, 3}) == Piece{Side::Red, 1});
}

void testGoalAndGameOver() {
    CHECK(rules::goal(Side::Red) == Position{5, 5});
    CHECK(rules::goal(Side::Blue) == Position{1, 1});
    for (Side side : {Side::Red, Side::Blue}) {
        Board board;
        const Position start = side == Side::Red ? Position{4, 3} : Position{2, 3};
        const Position near = side == Side::Red ? Position{5, 4} : Position{1, 2};
        board.at(start) = Piece{side, 5};
        board.at({3, 3}) = Piece{opponent(side), 2};
        const auto first = rules::applyMove(board, side, 5, {start, near});
        CHECK(first.ok() && !first.captured && !first.winner);

        const auto last = rules::applyMove(board, side, 5, {near, rules::goal(side)});
        CHECK(last.ok() && last.winner == side && rules::winner(board) == side);
        const Board finished = board;
        CHECK(rules::selectableNumbers(board, opponent(side), 2).empty());
        CHECK(rules::legalMoves(board, side, 5).empty());
        const auto extra = rules::applyMove(board, opponent(side), 2, {{3, 3}, {2, 2}});
        CHECK(extra.error == rules::MoveError::GameOver && board == finished);
    }
}

void testElimination() {
    for (Side side : {Side::Red, Side::Blue}) {
        Board board;
        const Position start = side == Side::Red ? Position{2, 2} : Position{4, 4};
        board.at(start) = Piece{side, 1};
        board.at({3, 3}) = Piece{opponent(side), 6};
        const auto result = rules::applyMove(board, side, 3, {start, {3, 3}});
        CHECK(result.ok() && result.captured == Piece{opponent(side), 6});
        CHECK(result.winner == side && rules::legalMoves(board, opponent(side), 6).empty());
    }
}

void testAIImmediateWins() {
    for (Side side : {Side::Red, Side::Blue}) {
        const Position start = side == Side::Red ? Position{4, 4} : Position{2, 2};
        Board race;
        // 4 点有两个候选，只有 6 号能到角获胜。
        race.at(rules::goal(opponent(side))) = Piece{side, 3};
        race.at(start) = Piece{side, 6};
        race.at({3, 3}) = Piece{opponent(side), 5};
        CHECK(ai::chooseMove(race, side, 4) == Move{start, rules::goal(side)});

        Board capture;
        capture.at({3, 3}) = Piece{side, 5};
        capture.at(start) = Piece{opponent(side), 3};
        CHECK(ai::chooseMove(capture, side, 5) == Move{{3, 3}, start});
    }
}

void testAIRiskByDie() {
    Board board;
    board.at({1, 1}) = Piece{Side::Red, 3};
    board.at({2, 1}) = Piece{Side::Blue, 1};
    board.at({5, 5}) = Piece{Side::Blue, 2};
    board.at({1, 2}) = Piece{Side::Blue, 6};

    // 三步都无法完全防守。逐点数核对蓝方下一步能取胜的点数个数。
    const auto winningRolls = [&](Position to) {
        Board next = board;
        CHECK(rules::applyMove(next, Side::Red, 3, {{1, 1}, to}).ok());
        int count = 0;
        for (int dieRoll = 1; dieRoll <= 6; ++dieRoll) {
            for (Move reply : rules::legalMoves(next, Side::Blue, dieRoll)) {
                Board after = next;
                if (rules::applyMove(after, Side::Blue, dieRoll, reply).winner == Side::Blue) {
                    ++count;
                    break;
                }
            }
        }
        return count;
    };
    CHECK(winningRolls({2, 1}) == 4);
    CHECK(winningRolls({1, 2}) == 1);
    CHECK(winningRolls({2, 2}) == 5);
    CHECK(ai::chooseMove(board, Side::Red, 3) == Move{{1, 1}, {1, 2}});
}

void testAIFriendlyCapture() {
    for (Side side : {Side::Red, Side::Blue}) {
        const Position front = side == Side::Red ? Position{4, 4} : Position{2, 2};
        const Position enemy = side == Side::Red ? Position{3, 1} : Position{3, 5};
        Board board;
        board.at({3, 3}) = Piece{side, 2};
        board.at(front) = Piece{side, 1};
        board.at(enemy) = Piece{opponent(side), 3};
        // 对手两手后到角。主动吃掉己方 1 号，下一回合掷出任何点数都能走 2 号到角。
        CHECK(ai::chooseMove(board, side, 2) == Move{{3, 3}, front});
    }
}

void testAIRaceByDie() {
    const Move right{{3, 5}, {4, 5}};
    const Move down{{5, 3}, {5, 4}};
    for (int roll : {2, 5}) {
        Board board;
        board.at(right.from) = Piece{Side::Red, roll - 1};
        board.at(down.from) = Piece{Side::Red, roll + 1};
        board.at({3, 1}) = Piece{Side::Blue, 4};
        // 蓝棋第四手必到角。红方必须连续走同一枚棋子，第三手就取胜。
        // 1、3 号下一次能走的点数分别有 2、5 个，换成 4、6 号就反过来。
        CHECK(ai::chooseMove(board, Side::Red, roll) == (roll == 2 ? down : right));
    }
}

void testAISixPlyInterception() {
    for (Side side : {Side::Red, Side::Blue}) {
        const Position start = side == Side::Red ? Position{2, 2} : Position{4, 4};
        const Position enemy = side == Side::Red ? Position{5, 2} : Position{1, 4};
        Board board;
        board.at(start) = Piece{side, 1};
        board.at(rules::goal(opponent(side))) = Piece{side, 2};
        board.at(enemy) = Piece{opponent(side), 4};
        // 四手搜索会横走，双方随后最优时胜率仅 11/36。唯一必胜着是先占中心，
        // 此后能吃即吃，否则 1 号沿对角线冲刺，2 号沿底线拦截。
        CHECK(ai::search(board, side, 1, {}, {4}).move == Move{start, {3, start.y}});
        CHECK(ai::search(board, side, 1, {}, {5}).move == Move{start, {3, 3}});
        CHECK(ai::search(board, side, 1, {}, {6}).move == Move{start, {3, 3}});
        CHECK(ai::chooseMove(board, side, 1) == Move{start, {3, 3}});
        const auto deep = ai::search(board, side, 1, {}, {12});
        // 六手加上末端的战术延伸即可证明胜负。
        CHECK(deep.completedDepth == 6 && !deep.limited && !deep.cancelled);
        CHECK(deep.move == Move{start, {3, 3}});
    }
}

void testAIArrivalEstimate() {
    Board board;
    board.at({3, 1}) = Piece{Side::Blue, 4};
    for (int front : {1, 2}) {
        board.at({4, 4}) = Piece{Side::Red, front};
        board.at({1, 4}) = Piece{Side::Red, 3 - front};
        // 蓝棋两手到角，红棋两次掷骰至少有一次能走前子即可获胜。
        // 前子为 1 号时两次都错过的概率是 25/36，换成 2 号则是 1/36。
        const double expected = front == 1 ? 11.0 / 36 : 35.0 / 36;
        const ai::detail::SearchBoard position(board);
        CHECK(std::abs(ai::detail::estimateWinProbability(position, Side::Red) - expected) < 1e-10);
    }
}

void testAIEliminationEstimate() {
    Board board;
    board.at({2, 2}) = Piece{Side::Blue, 4};
    board.at({1, 2}) = Piece{Side::Red, 1};
    board.at({2, 1}) = Piece{Side::Red, 3};
    board.at({4, 4}) = Piece{Side::Red, 5};
    board.at({3, 3}) = Piece{Side::Red, 6};
    // 蓝方下一手就能到角。红 1、3 可分别在 {1,2}、{2,3,4} 吃光，红 5 在 {4,5} 到角。
    // 2 点两子都能吃，4 点既可吃又可到角，均只能计一次。只有 6 点输。
    const ai::detail::SearchBoard position(board);
    CHECK(std::abs(ai::detail::estimateWinProbability(position, Side::Red) - 5.0 / 6) < 1e-10);
}

void testAIContactEstimate() {
    // 等距离换位。红 3 能以 2～6 点拦下蓝 1，加入红 1 后只多一个点数。
    const auto threat = [](Position one, Position three) {
        Board board;
        board.at(one) = Piece{Side::Red, 1};
        board.at(three) = Piece{Side::Red, 3};
        board.at({2, 2}) = Piece{Side::Blue, 1};
        board.at({5, 5}) = Piece{Side::Blue, 2};
        return ai::detail::estimateWinProbability(ai::detail::SearchBoard(board), Side::Red);
    };
    const double quiet = threat({4, 1}, {1, 4});
    const double five = threat({4, 1}, {2, 1});
    const double six = threat({1, 2}, {2, 1});
    CHECK(quiet < five && five < six && six <= 1);
    CHECK(std::abs(6 * (five - quiet) - 5 * (six - quiet)) < 1e-10);

    // 同样只改变接触关系。红 1 可以吃掉红 3，从而集中骰点。
    Board board;
    board.at({5, 5}) = Piece{Side::Blue, 2};
    board.at({2, 5}) = Piece{Side::Blue, 1};
    board.at({1, 2}) = Piece{Side::Red, 3};
    board.at({3, 1}) = Piece{Side::Red, 1};
    const ai::detail::SearchBoard apart(board);
    std::swap(board.at({3, 1}), board.at({1, 1}));
    const ai::detail::SearchBoard adjacent(board);
    CHECK(apart.team(Side::Red).distanceKey == adjacent.team(Side::Red).distanceKey);
    for (Side side : {Side::Red, Side::Blue}) {
        const double a = ai::detail::estimateWinProbability(apart, side);
        const double b = ai::detail::estimateWinProbability(adjacent, side);
        CHECK(side == Side::Red ? b > a : b < a);
    }
}

void testAITacticalExtension() {
    // 红 4 走到 (1,3) 后，蓝独子被迫吃它。红 1 每回合都能走，先到角。
    // 三个根走法各有一个延伸节点，预算只够两个时不能提交半轮的判断。
    Board board;
    board.at({1, 2}) = Piece{Side::Red, 4};
    board.at({3, 3}) = Piece{Side::Red, 1};
    board.at({1, 4}) = Piece{Side::Blue, 4};
    ai::SearchLimits limits{1};
    limits.maxNodes = 2;
    const auto partial = ai::search(board, Side::Red, 4, {}, limits);
    CHECK(partial.limited && partial.completedDepth == 0);
    CHECK(partial.move == Move{{1, 2}, {2, 2}});
    limits.maxNodes = 3;
    const auto complete = ai::search(board, Side::Red, 4, {}, limits);
    CHECK(!complete.limited && complete.completedDepth == 1);
    CHECK(complete.move == Move{{1, 2}, {1, 3}});
}

void testAIReachableSquares() {
    for (Side side : {Side::Red, Side::Blue}) {
        for (int i = 0; i < ai::detail::kSquares; ++i) {
            const auto& steps = ai::detail::geometry(side, i);
            unsigned expected = 0;
            for (int j = 0; j < steps.count; ++j) expected |= 1u << steps.destinations[j];
            CHECK(ai::detail::destinations(side, 1u << i) == expected);
        }
    }
}

// 双方各剩一枚时点数无关紧要。只用 Rules 递归到终局，先试斜走以缩短验证时间。
bool canWinDuel(const Board& board, Side side) {
    const auto moves = rules::legalMoves(board, side, 4);
    return std::any_of(moves.rbegin(), moves.rend(), [&](Move move) {
        Board next = board;
        const auto result = rules::applyMove(next, side, 4, move);
        CHECK(result.ok());
        return result.winner == side || !canWinDuel(next, opponent(side));
    });
}

void testAISinglePieceEndgames() {
    const auto squares = squarePositions(1, 5);
    for (Side side : {Side::Red, Side::Blue}) {
        int positions = 0;
        int forcedWins = 0;
        for (Position red : squares) {
            for (Position blue : squares) {
                if (red == blue || red == rules::goal(Side::Red) || blue == rules::goal(Side::Blue)) {
                    continue;
                }
                Board board;
                board.at(red) = Piece{Side::Red, 1};
                board.at(blue) = Piece{Side::Blue, 6};
                const bool winning = canWinDuel(board, side);
                ++positions;
                if (winning) ++forcedWins;

                const auto move = ai::chooseMove(board, side, 4);
                CHECK(move);
                const auto result = rules::applyMove(board, side, 4, *move);
                CHECK(result.ok());
                CHECK((result.winner == side || !canWinDuel(board, opponent(side))) == winning);
            }
        }
        CHECK(positions == 553 && forcedWins == 370);
    }
}

void testAIProgressAndRepeatability() {
    Board board;
    board.at({1, 1}) = Piece{Side::Red, 3};
    board.at({5, 5}) = Piece{Side::Blue, 2};
    const Board before = board;
    const auto move = ai::chooseMove(board, Side::Red, 4);
    CHECK(move == Move{{1, 1}, {2, 2}});
    CHECK(ai::chooseMove(board, Side::Red, 4) == move);
    CHECK(board == before);
}

void testAINoMove() {
    Board board;
    board.at({2, 3}) = Piece{Side::Blue, 3};
    board.at({3, 4}) = Piece{Side::Red, 2};
    CHECK(!ai::chooseMove(board, Side::Blue, -1));
    CHECK(!ai::chooseMove(board, Side::Blue, 0));
    CHECK(!ai::chooseMove(board, Side::Blue, 7));
    board.at({2, 3}).reset();
    CHECK(!ai::chooseMove(board, Side::Blue, 3));
    CHECK(!ai::chooseMove(board, Side::Red, 2));
}

Board exampleOpening() {
    const std::array<Position, 6> red{{{1, 1}, {2, 1}, {3, 1}, {1, 2}, {2, 2}, {1, 3}}};
    Board board;
    for (int i = 0; i < 6; ++i) {
        const Position pos = red[i];
        board.at(pos) = Piece{Side::Red, i + 1};
        board.at({6 - pos.x, 6 - pos.y}) = Piece{Side::Blue, i + 1};
    }
    return board;
}

void testAIAdaptiveDepth() {
    Board board = exampleOpening();
    const auto depth = [&]() {
        const auto result = ai::search(board, Side::Red, 1, {});
        CHECK(result.move && !result.cancelled && !result.limited);
        return result.completedDepth;
    };
    CHECK(depth() == 6);
    board.at({5, 3}).reset();
    board.at({1, 3}).reset();
    board.at({4, 4}).reset();
    CHECK(depth() == 6);  // 九子
    board.at({2, 2}).reset();
    CHECK(depth() == 7);  // 八子
    board.at({5, 4}).reset();
    // 这个七子局面中，战术延伸也消耗节点。默认预算只够完整算完七手。
    const auto capped = ai::search(board, Side::Red, 1, {});
    CHECK(capped.limited && capped.completedDepth == 7);
    CHECK(capped.move == ai::search(board, Side::Red, 1, {}, {7}).move);
    ai::SearchLimits larger;
    larger.maxNodes = 500'000;
    const auto eight = ai::search(board, Side::Red, 1, {}, larger);
    CHECK(!eight.limited && eight.completedDepth == 8);
    board.at({1, 2}).reset();
    CHECK(depth() == 8);  // 六子

    Board endgame;
    endgame.at({1, 2}) = Piece{Side::Red, 4};
    endgame.at({3, 1}) = Piece{Side::Blue, 1};
    endgame.at({5, 5}) = Piece{Side::Blue, 2};
    const auto deep = ai::search(endgame, Side::Red, 4, {});
    CHECK(deep.completedDepth == 12 && !deep.limited);
    CHECK(deep.move == Move{{1, 2}, {2, 3}});
    CHECK(ai::search(endgame, Side::Red, 4, {}, {5}).move == Move{{1, 2}, {1, 3}});
    CHECK(ai::search(endgame, Side::Red, 4, {}, {6}).move == deep.move);
}

void testAIAdaptiveEndgame() {
    // 实战五子局面及其旋转换色。双方后续最优时，横走胜率约 60.03%，斜走约 31.63%。
    for (Side side : {Side::Blue, Side::Red}) {
        const auto square = [side](int x, int y) {
            return side == Side::Blue ? Position{x, y} : Position{6 - x, 6 - y};
        };
        Board board;
        board.at(square(2, 2)) = Piece{opponent(side), 5};
        board.at(square(3, 2)) = Piece{opponent(side), 6};
        board.at(square(3, 5)) = Piece{opponent(side), 3};
        board.at(square(3, 4)) = Piece{side, 6};
        board.at(square(5, 5)) = Piece{side, 1};
        const auto five = ai::search(board, side, 6, {}, {5});
        CHECK(five.completedDepth == 5 && five.move == Move{square(3, 4), square(2, 3)});
        const auto six = ai::search(board, side, 6, {}, {6});
        CHECK(six.completedDepth == 6 && six.move == Move{square(3, 4), square(2, 4)});
        const auto automatic = ai::search(board, side, 6, {});
        CHECK(automatic.completedDepth == 10 && !automatic.limited);
        CHECK(automatic.move == Move{square(3, 4), square(2, 4)});
        CHECK(ai::chooseMove(board, side, 6) == automatic.move);

        // 用户指定的节点预算优先，未完成的加深轮次不能影响落子。
        ai::SearchLimits limits;
        limits.maxNodes = 5'000;
        const auto limited = ai::search(board, side, 6, {}, limits);
        CHECK(limited.limited && limited.completedDepth == 6 && limited.move == six.move);
    }
}

void testSearchCancellation() {
    const Board board = exampleOpening();
    const Board original = board;
    const auto invalid = ai::search(board, Side::Red, 0, {});
    CHECK(!invalid.cancelled && !invalid.move);
    int totalChecks = 0;
    const auto complete = ai::search(board, Side::Red, 4, [&]() {
        ++totalChecks;
        return false;
    });
    CHECK(!complete.cancelled && complete.move && totalChecks > 3);
    CHECK(complete.move == ai::chooseMove(board, Side::Red, 4));

    // 分别在搜索初期和最后一次检查时取消，即使已经评过其他走法也不能返回候选。
    for (int stopAt : {3, totalChecks}) {
        int checks = 0;
        const auto stopped = ai::search(board, Side::Red, 4, [&]() {
            return ++checks == stopAt;
        });
        CHECK(stopped.cancelled && !stopped.move && checks == stopAt);
        CHECK(board == original);
    }
}

void testSearchBudget() {
    const Board board = exampleOpening();
    const auto firstPass = ai::search(board, Side::Red, 4, {}, {4});
    CHECK(firstPass.move && firstPass.completedDepth == 4 && !firstPass.limited);
    // 三个根走法。每个掷骰节点最多展开 6 枚棋子各 3 个落点。
    // 允许完整算完四手，但不足以算完五手，以节点数模拟预算耗尽。
    ai::SearchLimits limits;
    limits.maxNodes = 3 * (1 + 18 + 18 * 18);
    const auto limited = ai::search(board, Side::Red, 4, {}, limits);
    CHECK(limited.limited && !limited.cancelled && limited.completedDepth == 4);
    CHECK(limited.move == firstPass.move);

    // 已过截止时刻，仍需提供合法兜底，直接胜着优先。
    limits.deadline = std::chrono::steady_clock::time_point::min();
    const auto expired = ai::search(board, Side::Red, 4, {}, limits);
    CHECK(expired.limited && !expired.cancelled && expired.completedDepth == 0);
    CHECK(expired.move == rules::legalMoves(board, Side::Red, 4).front());
    Board race;
    race.at({4, 4}) = Piece{Side::Red, 3};
    race.at({3, 2}) = Piece{Side::Blue, 2};
    CHECK(ai::search(race, Side::Red, 3, {}, limits).move == Move{{4, 4}, {5, 5}});
    const auto stopped = ai::search(board, Side::Red, 4, [] { return true; }, limits);
    CHECK(stopped.cancelled && !stopped.move && !stopped.limited);

    // 机器快慢会影响完成深度。只核对限时结果确实来自最近的完整轮次。
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(20);
    const auto timed = ai::search(board, Side::Red, 4, {}, {6, deadline});
    CHECK(timed.move && !timed.cancelled && timed.limited == (timed.completedDepth < 6));
    if (timed.completedDepth == 0) {
        CHECK(timed.move == expired.move);
    } else {
        CHECK(timed.completedDepth >= 4 && timed.completedDepth <= 6);
        CHECK(timed.move == ai::search(board, Side::Red, 4, {}, {timed.completedDepth}).move);
    }
}

void testSearchSnapshot() {
    Board board = exampleOpening();
    const auto expected = ai::chooseMove(board, Side::Red, 4);
    CHECK(expected);
    // 模拟外部调用方替换了自己的棋盘。AI 应始终使用进入搜索时的那一份。
    const auto choice = ai::search(board, Side::Red, 4, [&]() {
        board = Board{};
        return false;
    });
    CHECK(board == Board{});
    CHECK(!choice.cancelled && choice.move == expected);
}

void testSearchPositionKey() {
    Board board;
    board.at({2, 3}) = Piece{Side::Red, 4};
    board.at({2, 4}) = Piece{Side::Blue, 6};
    board.at({4, 2}) = Piece{Side::Blue, 1};
    const ai::detail::SearchBoard before(board);
    // 两枚蓝棋距角都是三步。交换编号后，掷 6 点就不能立即吃光红棋了。
    std::swap(board.at({2, 4}), board.at({4, 2}));
    const ai::detail::SearchBoard after(board);
    CHECK(before.team(Side::Blue).distanceKey == after.team(Side::Blue).distanceKey);
    CHECK(before.positionKey() != after.positionKey());
}

void checkSearchBoard(const ai::detail::SearchBoard& actual, const Board& board) {
    const ai::detail::SearchBoard expected(board);
    CHECK(actual.positionKey() == expected.positionKey());
    for (Side side : {Side::Red, Side::Blue}) {
        const auto& team = actual.team(side);
        const auto& reference = expected.team(side);
        CHECK(team.mask == reference.mask && team.distanceKey == reference.distanceKey);
        CHECK(team.occupied == reference.occupied);
        for (int n = 1; n <= kPieceCount; ++n) {
            if (team.mask & rules::pieceBit(n)) CHECK(team.square[n] == reference.square[n]);
        }
    }
}

void testAISelfPlay() {
    // 固定点数序列便于复现。12 枚棋子各自最多走 8 步，96 步内必定结束。
    const std::array<int, 12> rolls{4, 1, 6, 2, 3, 5, 1, 6, 5, 3, 2, 4};
    for (Side first : {Side::Red, Side::Blue}) {
        for (int offset = 0; offset < 6; ++offset) {
            Board board = exampleOpening();
            ai::detail::SearchBoard compact(board);
            Side side = first;
            for (int step = 0; step < 96; ++step) {
                const int dieRoll = rolls[(step + offset) % rolls.size()];
                const auto legal = rules::legalMoves(board, side, dieRoll);
                const Board before = board;
                const auto choice = ai::chooseMove(board, side, dieRoll);
                CHECK(board == before);
                CHECK(choice && std::find(legal.begin(), legal.end(), *choice) != legal.end());
                const int number = board.at(choice->from)->number;
                const auto result = rules::applyMove(board, side, dieRoll, *choice);
                CHECK(result.ok());
                const bool won = compact.play(side, number, ai::detail::squareOf(choice->to));
                CHECK(won == (result.winner == side));
                checkSearchBoard(compact, board);
                if (result.winner) {
                    CHECK(result.winner == side);
                    break;
                }
                side = opponent(side);
            }
            CHECK(rules::winner(board) == side);
        }
    }
}

// 本地对局
void checkSameState(const GameState& actual, const GameState& expected) {
    CHECK(actual.board == expected.board);
    CHECK(actual.turn == expected.turn);
    CHECK(actual.players.red == expected.players.red);
    CHECK(actual.players.blue == expected.players.blue);
    CHECK(actual.dieRoll == expected.dieRoll);
}

void testOpening() {
    Game game(42);
    for (int i = 0; i < 20; ++i) {
        CHECK(game.startNewGame({Controller::Computer, Controller::Human}));
        const auto& state = game.state();
        CHECK(game.phase() == GamePhase::Playing);
        CHECK(state.turn == Side::Red);
        CHECK(isValidDieRoll(state.dieRoll) && state.players.red == Controller::Computer);
        CHECK(!rules::legalMoves(state.board, state.turn, state.dieRoll).empty());
        std::array<bool, 7> red{};
        std::array<bool, 7> blue{};
        for (Position pos : squarePositions(1, 5)) {
            const Cell& cell = state.board.at(pos);
            if (pos.x + pos.y <= 4) {
                CHECK(cell && cell->side == Side::Red && cell->isValidNumber());
                CHECK(!red[cell->number]);
                red[cell->number] = true;
            } else if (pos.x + pos.y >= 8) {
                CHECK(cell && cell->side == Side::Blue && cell->isValidNumber());
                CHECK(!blue[cell->number]);
                blue[cell->number] = true;
            } else {
                CHECK(!cell);
            }
        }
        CHECK(game.pause());
    }
}

void testPauseAndRoll() {
    Game game(11);
    const Move invalid{{1, 1}, {0, 0}};
    CHECK(game.phase() == GamePhase::NotStarted);
    CHECK(game.legalMoves().empty() && game.selectableNumbers().empty());
    CHECK(!game.pause() && !game.resume());
    CHECK(game.playComputer().error == TurnError::NotPlaying);
    CHECK(game.startNewGame({Controller::Human, Controller::Computer}));
    const GameState before = game.state();
    const auto choices = game.legalMoves();
    CHECK(!choices.empty() && choices == rules::legalMoves(before.board, before.turn, before.dieRoll));
    CHECK(game.selectableNumbers() == rules::selectableNumbers(before.board, before.turn, before.dieRoll));
    CHECK(isValidDieRoll(before.dieRoll));
    CHECK(game.playComputer().error == TurnError::WrongPlayer);
    checkSameState(game.state(), before);
    const auto rejected = game.playHuman(invalid);
    CHECK(rejected.error == TurnError::IllegalMove && !rejected.record);
    CHECK(rejected.moveError == rules::MoveError::OutOfBounds);
    checkSameState(game.state(), before);
    CHECK(game.pause() && !game.pause());
    CHECK(game.legalMoves().empty() && game.selectableNumbers().empty());
    CHECK(game.playHuman(invalid).error == TurnError::NotPlaying);
    CHECK(game.resume() && !game.resume());
    CHECK(game.legalMoves() == choices);
    checkSameState(game.state(), before);
}

void testTurnRecords() {
    Game game(19);
    CHECK(game.startNewGame({Controller::Computer, Controller::Human}));
    const GameState before = game.state();
    CHECK(isValidDieRoll(before.dieRoll));
    CHECK(game.playHuman({{1, 1}, {2, 2}}).error == TurnError::WrongPlayer);
    checkSameState(game.state(), before);
    const auto computer = game.playComputer();
    CHECK(computer.ok() && computer.record);
    const auto& record = *computer.record;
    CHECK(record.dieRoll == before.dieRoll && record.piece.side == Side::Red);
    CHECK(before.board.at(record.move.from) == record.piece);
    CHECK(before.board.at(record.move.to) == record.captured);
    CHECK(game.state().board.at(record.move.to) == record.piece);
    CHECK(game.state().turn == Side::Blue && isValidDieRoll(game.state().dieRoll));

    const int roll = game.state().dieRoll;
    const auto moves = rules::legalMoves(game.state().board, Side::Blue, roll);
    CHECK(!moves.empty());
    const auto human = game.playHuman(moves.front());
    CHECK(human.ok() && human.record && human.record->dieRoll == roll);
    CHECK(game.state().turn == Side::Red && isValidDieRoll(game.state().dieRoll));
}

void testGameToFinish() {
    Game opening(42);
    const Players humans{Controller::Human, Controller::Human};
    Layout custom{{6,5,4,3,2,1}, {2,3,4,5,6,1}};
    CHECK(opening.startNewGame(humans, Formation::Free, custom));
    const Board arranged = opening.state().board;
    int number = 1;
    for (int y = 1; y <= 3; ++y) {
        for (int x = 1; x <= 4 - y; ++x) {
            CHECK((arranged.at({x, y}) == Piece{Side::Red, custom.red[number-1]}));
            CHECK((arranged.at({6-x, 6-y}) == Piece{Side::Blue, custom.blue[number-1]}));
            ++number;
        }
    }
    custom.blue[0] = 3;
    CHECK(!opening.startNewGame(humans, Formation::Free, custom));
    CHECK(opening.state().board == arranged);
    Game reference(42), random(42);
    CHECK(random.startNewGame(humans));
    CHECK(reference.startNewGame(humans, Formation::Random));
    checkSameState(random.state(), reference.state());

    const Players modes[] = {
        {Controller::Human, Controller::Computer},
        {Controller::Computer, Controller::Human},
        {Controller::Human, Controller::Human},
        {Controller::Computer, Controller::Computer}
    };
    for (Players players : modes) {
        Game game(21);
        CHECK(game.startNewGame(players));
        CHECK(game.state().turn == Side::Red);
        for (int step = 0; step < 96 && game.phase() == GamePhase::Playing; ++step) {
            const auto& state = game.state();
            CHECK(isValidDieRoll(state.dieRoll));
            if (players.forSide(state.turn) == Controller::Human) {
                CHECK(game.playComputer().error == TurnError::WrongPlayer);
                const auto moves = rules::legalMoves(state.board, state.turn, state.dieRoll);
                CHECK(!moves.empty() && game.playHuman(moves.front()).ok());
            } else {
                CHECK(game.playHuman({{1, 1}, {2, 2}}).error == TurnError::WrongPlayer);
                CHECK(game.playComputer().ok());
            }
        }
        CHECK(game.phase() == GamePhase::Finished);
        CHECK(game.legalMoves().empty() && game.selectableNumbers().empty());
        const GameState finished = game.state();
        CHECK(rules::winner(finished.board) == finished.turn && isValidDieRoll(finished.dieRoll));
        CHECK(!game.pause() && !game.resume());
        CHECK(game.playComputer().error == TurnError::NotPlaying);
        CHECK(game.playHuman({{1, 1}, {2, 2}}).error == TurnError::NotPlaying);
        checkSameState(game.state(), finished);
        CHECK(game.startNewGame(players));
        CHECK(game.state().turn == Side::Red);
        CHECK(game.phase() == GamePhase::Playing && isValidDieRoll(game.state().dieRoll));
    }
}

// 存档测试使用单独创建的目录，不读取或覆盖玩家的文件。
struct TestSlot {
    std::filesystem::path directory;
    std::filesystem::path path;

    TestSlot() {
        directory = std::filesystem::temp_directory_path()
                    / ("einstein-test-" + std::to_string(std::random_device{}()));
        CHECK(std::filesystem::create_directory(directory));
        path = directory / "game-1.einstein";
    }

    void put(const std::string& contents) const {
        std::ofstream file(path);
        file << contents;
        file.close();
        CHECK(file);
    }

    ~TestSlot() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        std::filesystem::remove(directory / "game-2.einstein", ignored);
        std::filesystem::remove(directory / "game-1.einstein.tmp", ignored);
        std::filesystem::remove(directory, ignored);
    }
};

void testInvalidGameSettings() {
    Game game(16);
    Game reference(16);
    const Side badSide = static_cast<Side>(99);
    const Controller badPlayer = static_cast<Controller>(99);
    CHECK(!game.startNewGame({badPlayer, Controller::Human}));
    CHECK(game.phase() == GamePhase::NotStarted);

    CHECK(game.startNewGame({}));
    CHECK(reference.startNewGame({}));
    checkSameState(game.state(), reference.state());
    const GameState before = game.state();
    CHECK(!game.startNewGame({badPlayer, Controller::Computer}));
    CHECK(!game.startNewGame({Controller::Human, badPlayer}));
    CHECK(game.phase() == GamePhase::Playing);
    checkSameState(game.state(), before);
    CHECK(game.pause());
    CHECK(!game.startNewGame({Controller::Computer, badPlayer}));
    CHECK(game.phase() == GamePhase::Paused);
    checkSameState(game.state(), before);

    TestSlot slot;
    GameState invalid = before;
    invalid.players.blue = badPlayer;
    CHECK(save::write(slot.path, invalid) == save::Error::InvalidState);
    invalid = before;
    invalid.turn = badSide;
    CHECK(save::write(slot.path, invalid) == save::Error::InvalidState);
    CHECK(!std::filesystem::exists(slot.path));
    // 失败的开局不能额外洗牌或消耗随机数。
    CHECK(game.startNewGame({}));
    CHECK(reference.startNewGame({}));
    checkSameState(game.state(), reference.state());
}

void testStaleSearch() {
    TestSlot slot;
    const Players computers{Controller::Computer, Controller::Computer};
    Game game(42);
    CHECK(game.startNewGame(computers));
    const GameState opening = game.state();
    CHECK(game.saveTo(slot.path) == save::Error::None);

    // 即使回调直接暂停却返回 false，也不能在暂停后落子。
    const auto paused = game.playComputer([&]() {
        CHECK(game.pause());
        return false;
    });
    CHECK(paused.error == TurnError::Interrupted && !paused.record);
    CHECK(game.phase() == GamePhase::Paused);
    checkSameState(game.state(), opening);
    CHECK(game.resume());

    // 读回相同存档时，颜色、骰点和棋盘都没变，但旧计算已经失效。
    const auto loaded = game.playComputer([&]() {
        CHECK(game.loadFrom(slot.path) == save::Error::None);
        return false;
    });
    CHECK(loaded.error == TurnError::Interrupted && !loaded.record);
    CHECK(game.phase() == GamePhase::Playing);
    checkSameState(game.state(), opening);

    // 旧请求也不能把新开的一盘棋暂停。
    GameState newOpening;
    const auto replaced = game.playComputer([&]() {
        CHECK(game.startNewGame(computers));
        newOpening = game.state();
        return true;
    });
    CHECK(replaced.error == TurnError::Interrupted && !replaced.record);
    CHECK(game.phase() == GamePhase::Playing);
    checkSameState(game.state(), newOpening);
    CHECK(game.playComputer().ok());
}

void testComputerInterruption() {
    TestSlot slot;
    const Players players{Controller::Computer, Controller::Computer};
    Game game(42);
    Game reference(42);
    CHECK(game.startNewGame(players));
    CHECK(reference.startNewGame(players));
    const GameState before = game.state();

    // 先测出完整搜索要检查几次。再多一次就是 Game 落子前的最后一次检查。
    int searchChecks = 0;
    const auto plan = ai::search(before.board, before.turn, before.dieRoll, [&]() {
        ++searchChecks;
        return false;
    });
    CHECK(plan.move && searchChecks > 3);
    for (int stopAt : {1, 3, searchChecks + 1}) {
        int checks = 0;
        const auto result = game.playComputer([&]() {
            ++checks;
            return checks == stopAt;
        });
        CHECK(result.error == TurnError::Interrupted && !result.record);
        CHECK(game.phase() == GamePhase::Paused);
        CHECK(game.playComputer().error == TurnError::NotPlaying);
        checkSameState(game.state(), before);
        CHECK(game.saveTo(slot.path) == save::Error::None);
        Game loaded(17);
        CHECK(loaded.loadFrom(slot.path) == save::Error::None);
        checkSameState(loaded.state(), before);
        CHECK(game.resume());
    }

    // 对照局从未暂停，双方下一手和后续的掷骰序列仍应一致。
    for (int i = 0; i < 4; ++i) {
        const auto actual = game.playComputer();
        const auto expected = reference.playComputer();
        CHECK(actual.ok() && expected.ok() && actual.record->move == expected.record->move);
        checkSameState(game.state(), reference.state());
    }
}

void testSaveRoundTrip() {
    TestSlot slot;
    Game game(12);
    CHECK(game.saveTo(slot.path) == save::Error::NoActiveGame);
    CHECK(!std::filesystem::exists(slot.path));
    CHECK(game.startNewGame({Controller::Computer, Controller::Human}));
    CHECK(game.saveTo(slot.path) == save::Error::None);
    Game loaded(34);
    CHECK(loaded.loadFrom(slot.path) == save::Error::None);
    checkSameState(loaded.state(), game.state());
    const int roll = game.state().dieRoll;
    CHECK(isValidDieRoll(roll));
    const auto computer = loaded.playComputer();
    CHECK(computer.ok() && computer.record && computer.record->dieRoll == roll);
    CHECK(loaded.state().turn == Side::Blue && isValidDieRoll(loaded.state().dieRoll));

    // 换手后立刻暂停保存，读档时玩家直接使用已确定的点数。
    CHECK(loaded.pause());
    CHECK(loaded.saveTo(slot.path) == save::Error::None);
    CHECK(loaded.phase() == GamePhase::Paused);
    CHECK(game.loadFrom(slot.path) == save::Error::None);
    CHECK(game.phase() == GamePhase::Playing);
    checkSameState(game.state(), loaded.state());
    const int humanRoll = loaded.state().dieRoll;
    const auto moves = rules::legalMoves(game.state().board, Side::Blue, humanRoll);
    CHECK(!moves.empty());
    const auto human = game.playHuman(moves.front());
    CHECK(human.ok() && human.record && human.record->dieRoll == humanRoll);
}

const std::string savedHeader = "EINSTEIN 3\npositions 1\nturn R\nred H\nblue C\ndieRoll 4\n";
const std::string savedBoard =
    ". . . . .\n"
    ". . . . .\n"
    ". B3 . . .\n"
    ". . . R3 .\n"
    ". . . . .\n";

void testAutomaticRollSequence() {
    TestSlot slot;
    slot.put(fixtures::redNearGoal());
    Game game(42);
    // 从已知存档开始，跳过随机布阵。对照组只在应当换手时取一次点数。
    std::mt19937 reference(42);
    std::uniform_int_distribution<int> roll(1, kDieSides);
    for (int round = 0; round < 5; ++round) {
        CHECK(game.loadFrom(slot.path) == save::Error::None);
        CHECK(game.pause() && game.resume());
        CHECK(!game.playHuman({{4, 4}, {6, 4}}).ok());
        CHECK(game.state().dieRoll == 4);

        // 红方绕开终点，蓝方走一步后仍无法到角，双方各触发一次换手。
        CHECK(game.playHuman({{4, 4}, {5, 4}}).ok());
        const int blueRoll = roll(reference);
        CHECK(game.state().dieRoll == blueRoll);
        const auto blue = game.playComputer();
        CHECK(blue.ok() && blue.record && blue.record->dieRoll == blueRoll);
        const int redRoll = roll(reference);
        CHECK(game.state().dieRoll == redRoll);

        CHECK(game.playHuman({{5, 4}, {5, 5}}).ok());
        CHECK(game.phase() == GamePhase::Finished && game.state().dieRoll == redRoll);
    }
}

void testPlayerSaves() {
    TestSlot slot;
    Game game(13);
    slot.put(fixtures::redNearGoal("CH"));
    for (auto level : {Difficulty::Easy, Difficulty::Normal, Difficulty::Hard}) {
        game.setDifficulty(level);
        CHECK(game.loadFrom(slot.path) == save::Error::None);
        CHECK(game.difficulty() == level);
        const auto moves = game.legalMoves();
        const auto result = game.playComputer();
        CHECK(result.ok() && result.record && result.record->dieRoll == 4);
        CHECK(std::find(moves.begin(), moves.end(), result.record->move) != moves.end());
        if (level != Difficulty::Easy) CHECK(result.record->winner == Side::Red);
    }
    for (Controller controller : {Controller::Human, Controller::Computer}) {
        CHECK(game.startNewGame({controller, controller}));
        CHECK(game.saveTo(slot.path) == save::Error::None);
        Game loaded(11);
        CHECK(loaded.loadFrom(slot.path) == save::Error::None);
        checkSameState(game.state(), loaded.state());
    }
    slot.put(fixtures::redNearGoal("CH"));
    CHECK(game.loadFrom(slot.path) == save::Error::None);
    CHECK(game.state().players.red == Controller::Computer);
    CHECK(game.state().players.blue == Controller::Human);
    CHECK(game.state().dieRoll == 4);
}

void testSavedWinningTurn() {
    TestSlot slot;
    slot.put(fixtures::redNearGoal());
    Game game(7);
    CHECK(game.loadFrom(slot.path) == save::Error::None);
    CHECK(game.state().board.at({2, 3}) == Piece{Side::Blue, 3});
    CHECK(game.state().dieRoll == 4);
    const auto result = game.playHuman({{4, 4}, {5, 5}});
    CHECK(result.ok() && result.record && result.record->winner == Side::Red);
    CHECK(result.record->dieRoll == 4 && result.record->piece.number == 3);
    CHECK(game.phase() == GamePhase::Finished && game.state().turn == Side::Red);
    CHECK(game.state().dieRoll == 4);
    CHECK(game.saveTo(slot.path) == save::Error::NoActiveGame);
    CHECK(game.loadFrom(slot.path) == save::Error::None);
    CHECK(game.state().dieRoll == 4 && game.phase() == GamePhase::Playing);
}

void testHistory() {
    TestSlot slot;
    Game game(7);
    const auto valid = fixtures::redNearGoal();
    slot.put(valid);
    CHECK(game.loadFrom(slot.path) == save::Error::None);
    CHECK(!game.playHuman({{4,4},{3,3}}).ok());
    CHECK(game.pause());
    const auto before = game.state();
    auto reject = [&](std::string text, const std::string& key, const std::string& replacement) {
        text.replace(text.find(key), key.size(), replacement);
        slot.put(text);
        CHECK(game.loadFrom(slot.path) != save::Error::None);
        CHECK(game.phase() == GamePhase::Paused);
        checkSameState(before, game.state());
    };
    auto opening = fixtures::history("123456", "123456", "HC", 1, {});
    reject(opening, "turn R", "turn B");
    reject(opening, "R3 . .", ". R3 .");
    reject(valid, "positions 17", "positions 0");
    reject(valid, "positions 17", "positions 82");
    reject(valid, "positions 17", "positions 16");
    reject(valid, "positions 17", "positions 18");
    reject(valid, "turn B", "turn R");
    reject(valid, "dieRoll 1", "dieRoll 2");
    reject(valid, "B3 . . .\n. . . R3", ". B3 . .\n. . . R3");
    reject(valid, "dieRoll 3", "dieRoll 6");
    reject(valid, "turn B\nred H", "turn B\nred C");
    reject(valid, "R1 R3 . . .", "R1 . R3 . .");
    reject(valid, "R1 R3 . . .", "R1 . . . .");
    reject(opening, "positions 1", "positions 2");
    auto repeatedBoard = opening.substr(opening.find("turn R"));
    repeatedBoard.replace(0, 6, "turn B");
    auto duplicate = opening + repeatedBoard;
    reject(duplicate, "positions 1", "positions 2");
    CHECK(game.resume());
    CHECK(game.playHuman({{4,4},{5,4}}).ok());
    CHECK(game.saveTo(slot.path) == save::Error::None);
    GameState current;
    save::History prior;
    CHECK(save::read(slot.path, current, prior) == save::Error::None);
    CHECK(prior.size() == 17);
    checkSameState(prior.back(), before);
    checkSameState(current, game.state());
    prior[5].turn = Side::Red;
    CHECK(save::write(slot.path, current, prior) == save::Error::InvalidState);
    CHECK(game.startNewGame({}));
    CHECK(game.saveTo(slot.path) == save::Error::None);
    CHECK(save::read(slot.path, current, prior) == save::Error::None);
    CHECK(prior.empty());
}

void testBadSaves() {
    TestSlot slot;
    Game game(9);
    CHECK(game.startNewGame({Controller::Computer, Controller::Human}));
    const GameState before = game.state();
    CHECK(game.loadFrom(slot.path) == save::Error::OpenFailed);
    CHECK(game.phase() == GamePhase::Playing);
    checkSameState(game.state(), before);
    CHECK(game.pause());
    const auto reject = [&](const std::string& text, save::Error expected) {
        slot.put(text);
        CHECK(game.loadFrom(slot.path) == expected);
        CHECK(game.phase() == GamePhase::Paused);
        checkSameState(game.state(), before);
    };
    const auto oldPath = slot.directory / "einstein.sav";
    std::ofstream(oldPath) << savedHeader << savedBoard;
    CHECK(game.loadFrom(oldPath) == save::Error::InvalidFormat);
    CHECK(game.saveTo(oldPath) == save::Error::InvalidFormat);
    checkSameState(game.state(), before);
    std::filesystem::remove(oldPath);
    reject("EINSTEIN 1 turn R human B dieRoll 4 " + savedBoard, save::Error::UnsupportedVersion);
    reject("", save::Error::InvalidFormat);
    reject("EINSTEIN 2\nturn R red H blue C dieRoll 4\n" + savedBoard, save::Error::UnsupportedVersion);
    reject("EINSTEIN 3 positions 1 turn R red X blue H dieRoll 4 " + savedBoard, save::Error::InvalidFormat);
    reject("EINSTEIN 3 positions 1 turn R red C blue X dieRoll 4 " + savedBoard, save::Error::InvalidFormat);
    reject("EINSTEIN 3 positions 1 turn G red C blue H dieRoll 2 " + savedBoard, save::Error::InvalidFormat);
    reject("EINSTEIN 3 positions 1 turn B red C blue H " + savedBoard, save::Error::InvalidFormat);
    reject("EINSTEIN 3 positions 1 turn B red C blue H dieRoll - " + savedBoard, save::Error::InvalidState);
    reject("EINSTEIN 3 positions 1 turn B red C blue H dieRoll 0 " + savedBoard, save::Error::InvalidState);
    reject("EINSTEIN 3 positions 1 turn B red C blue H dieRoll 7 " + savedBoard, save::Error::InvalidState);
    reject(savedHeader + "R1 .", save::Error::InvalidFormat);
    reject(savedHeader + savedBoard + "extra", save::Error::InvalidFormat);
    reject(savedHeader + "X4" + savedBoard.substr(1), save::Error::InvalidFormat);
    reject(savedHeader + "R7" + savedBoard.substr(1), save::Error::InvalidState);
    reject(savedHeader + "R3" + savedBoard.substr(1), save::Error::InvalidState);
    reject(savedHeader + "B1" + savedBoard.substr(1), save::Error::InvalidState);
    std::string missingBlue = savedBoard;
    missingBlue.replace(missingBlue.find("B3"), 2, ".");
    reject(savedHeader + missingBlue, save::Error::InvalidState);
}

void testProtectOldSave() {
    TestSlot slot;
    Game game(17);
    CHECK(game.startNewGame({Controller::Computer, Controller::Human}));
    CHECK(game.saveTo(slot.path) == save::Error::None);
    const GameState original = game.state();
    GameState corrupt = original;
    corrupt.dieRoll = 0;
    CHECK(save::write(slot.path, corrupt) == save::Error::InvalidState);
    corrupt.dieRoll = 7;
    CHECK(save::write(slot.path, corrupt) == save::Error::InvalidState);
    CHECK(game.startNewGame({Controller::Human, Controller::Computer}));
    // 模拟同名临时文件已被占用，原存档必须仍可读。
    std::ofstream busy(slot.directory / "game-1.einstein.tmp");
    CHECK(busy);
    busy.close();
    CHECK(game.saveTo(slot.path) == save::Error::OpenFailed);
    CHECK(game.loadFrom(slot.path) == save::Error::None);
    checkSameState(game.state(), original);
}

// 用字符串模拟键盘和屏幕，仍然经过正式的菜单、对局和存档代码。
std::string runCli(Game& game, const TestSlot& slot, const std::string& commands) {
    std::istringstream input(commands);
    std::ostringstream output;
    Cli cli(game, input, output, slot.directory);
    cli.run();
    return output.str();
}

void testCliMenu() {
    Game game(1);
    TestSlot slot;
    const auto text = runCli(game, slot, "10\n1 abc\n2\n3\n4\n5\n6\n");
    CHECK(text.find("请输入 1 到 9") != std::string::npos);
    CHECK(game.difficulty() == Difficulty::Hard);
    runCli(game, slot, "8\n1\n6\n");
    CHECK(game.difficulty() == Difficulty::Easy);
    runCli(game, slot, "8\n2\n8\n0\n6\n");
    CHECK(game.difficulty() == Difficulty::Normal);
    runCli(game, slot, "8\n3\n6\n");
    CHECK(game.difficulty() == Difficulty::Hard);
    CHECK(text.find("没有可继续的对局") != std::string::npos);
    CHECK(text.find("没有可保存的对局") != std::string::npos);
    CHECK(text.find("读档失败") != std::string::npos);
    CHECK(text.find("坐标先列后行") != std::string::npos);
    CHECK(game.phase() == GamePhase::NotStarted && !std::filesystem::exists(slot.path));

    // 设置红方或蓝方时均可取消，不能覆盖已暂停的对局。
    CHECK(game.startNewGame({Controller::Computer, Controller::Human}));
    CHECK(game.pause());
    const GameState before = game.state();
    for (const auto* commands : {"1\n0\n6\n", "1\n2\n0\n6\n"}) {
        runCli(game, slot, commands);
        CHECK(game.phase() == GamePhase::Paused);
        checkSameState(game.state(), before);
    }
    const auto setup = runCli(game, slot, "1\n4\n1\n3\n1\nm\n6\n");
    CHECK(setup.find("红方  1 人类  2 AI") != std::string::npos);
    CHECK(setup.find("蓝方  1 人类  2 AI") != std::string::npos);
    CHECK(setup.find("先手  1 红方") == std::string::npos);
    CHECK(setup.find("随机布阵。红方先手") != std::string::npos);
    CHECK(game.state().turn == Side::Red);
    CHECK(setup.find("请输入 0 到 2") != std::string::npos);
    CHECK(game.state().players.red == Controller::Human);
    CHECK(game.state().players.blue == Controller::Human);
    CHECK(game.phase() == GamePhase::Paused);
    const auto saved = game.state();
    runCli(game, slot, "7\n1\n1\n123456\n0\n6\n");
    checkSameState(game.state(), saved);
    const auto custom = runCli(game, slot, "7\n1\n1\n111111\n621345\n3 2 1 4 5 6\nm\n6\n");
    CHECK(custom.find("自由布阵。红方先手") != std::string::npos);
    CHECK(game.state().board.at({1,1})->number == 6);
    CHECK(game.state().board.at({5,5})->number == 3);
}

void testCliInvalidInput() {
    TestSlot slot;
    slot.put(fixtures::redNearGoal());
    Game game(4);
    GameState before;
    save::History prior;
    CHECK(save::read(slot.path, before, prior) == save::Error::None);
    for (const std::string line : {"", "4 4 5", "4 4 5 5 0", "x 4 5 5",
                                   "4 4 5 5.0", "4+4 5 5", "4444444444444 4 5 5"}) {
        const auto text = runCli(game, slot, "4\n1\n" + line + "\nm\n6\n");
        CHECK(text.find("格式错误") != std::string::npos);
        CHECK(game.phase() == GamePhase::Paused);
        checkSameState(game.state(), before);
    }
    const auto text = runCli(game, slot, "2\n4 4 6 4\n1 1 2 2\n2 3 3 3\n4 4 3 4\n?\nm\n6\n");
    CHECK(text.find("坐标越界") != std::string::npos);
    CHECK(text.find("起点没有棋子") != std::string::npos);
    CHECK(text.find("起点是对方的棋子") != std::string::npos);
    CHECK(text.find("方向或距离不对") != std::string::npos);
    CHECK(text.find("4 点  可选 R3") != std::string::npos);
    CHECK(text.find("4 4 5 5") != std::string::npos);
    checkSameState(game.state(), before);
}

void testCliSaveAndResume() {
    TestSlot slot;
    Game game(42);
    const auto text = runCli(game, slot, "1\n1\n2\ns\nm\n2\nm\n1\n1\n1\nm\n3\n6\n");
    CHECK(text.find("红方先手") != std::string::npos);
    CHECK(text.find("已保存至") != std::string::npos);
    CHECK(game.phase() == GamePhase::Paused);
    const GameState original = game.state();
    CHECK(std::filesystem::exists(slot.directory / "game-2.einstein"));
    Game restored(15);
    runCli(restored, slot, "4\n1\nm\n6\n");
    CHECK(restored.state().players.blue == Controller::Computer);
    runCli(restored, slot, "4\n2\nm\n6\n");
    checkSameState(restored.state(), original);
    slot.put("broken");
    const auto failed = runCli(restored, slot, "4\n1\n2\nm\n6\n");
    CHECK(failed.find("读档失败") != std::string::npos);
    CHECK(restored.phase() == GamePhase::Paused);
    checkSameState(restored.state(), original);
}

void testCliComputerFirst() {
    TestSlot slot;
    Game game(16);
    Game expected(16);
    CHECK(expected.startNewGame({Controller::Computer, Controller::Human}));
    CHECK(expected.playComputer().ok());
    const auto text = runCli(game, slot, "1\n2\n1\nm\n6\n");
    CHECK(text.find("红方 (R)  AI    蓝方 (B)  人类") != std::string::npos);
    CHECK(text.find("AI  R") != std::string::npos);
    CHECK(text.find("蓝方（人类）") != std::string::npos);
    checkSameState(game.state(), expected.state());
}

void testCliTwoHumans() {
    TestSlot slot;
    Game game(42);
    Game expected(42);
    CHECK(expected.startNewGame({Controller::Human, Controller::Human}));
    std::ostringstream commands;
    commands << "1\n1\n1\n";
    for (int i = 0; i < 2; ++i) {
        const auto& state = expected.state();
        const auto moves = rules::legalMoves(state.board, state.turn, state.dieRoll);
        CHECK(!moves.empty());
        const Move move = moves.front();
        commands << move.from.x << ' ' << move.from.y << ' '
                 << move.to.x << ' ' << move.to.y << '\n';
        CHECK(expected.playHuman(move).ok());
    }
    const auto text = runCli(game, slot, commands.str() + "m\n6\n");
    CHECK(text.find("人类  R") != std::string::npos);
    CHECK(text.find("人类  B") != std::string::npos);
    CHECK(game.phase() == GamePhase::Paused);
    checkSameState(game.state(), expected.state());
}

void testCliSpectator() {
    TestSlot slot;
    Game game(42);
    Game expected(42);
    CHECK(expected.startNewGame({Controller::Computer, Controller::Computer}));
    CHECK(expected.playComputer().ok());
    const auto text = runCli(game, slot, "1\n2\n2\n?\n5 5 4 4\n\ns\nm\n6\n");
    CHECK(text.find("不能手动落子") != std::string::npos);
    CHECK(text.find("AI  R") != std::string::npos);
    CHECK(game.state().turn == Side::Blue);
    CHECK(game.phase() == GamePhase::Paused);
    checkSameState(game.state(), expected.state());
    Game restored(9);
    const auto finish = runCli(restored, slot, "4\n1\na\n6\n");
    CHECK(finish.find("AI  B") != std::string::npos);
    CHECK(finish.find("（AI）获胜") != std::string::npos);
    CHECK(restored.phase() == GamePhase::Finished);
}

void testCliAutoPause() {
    TestSlot slot;
    Game game(42);
    Game expected(42);
    CHECK(expected.startNewGame({Controller::Computer, Controller::Computer}));
    // 自动观战时按暂停，保存后继续。继续时应等待回车，不自动走下一手。
    std::istringstream input("1\n2\n2\na\n3\n2\np\n6\n");
    std::ostringstream output;
    int polls = 0;
    Cli cli(game, input, output, slot.directory, [&]() {
        ++polls;
        return true;
    });
    cli.run();
    CHECK(polls == 1 && game.phase() == GamePhase::Paused);
    CHECK(output.str().find("已保存至") != std::string::npos);
    CHECK(output.str().find("AI  R") == std::string::npos);
    checkSameState(game.state(), expected.state());
    Game loaded(7);
    CHECK(loaded.loadFrom(slot.path) == save::Error::None);
    checkSameState(loaded.state(), expected.state());
}

void testCliPauseInSearch() {
    TestSlot slot;
    Game game(42);
    Game expected(42);
    CHECK(expected.startNewGame({Controller::Computer, Controller::Computer}));
    CHECK(expected.playComputer().ok());
    // 红方先走一手，蓝方试走期间请求暂停。只应有红方的记录。
    std::istringstream input("1\n2\n2\n\n\n6\n");
    std::ostringstream output;
    int blueChecks = 0;
    Cli cli(game, input, output, slot.directory, [&]() {
        if (game.state().turn == Side::Blue) {
            ++blueChecks;
        }
        return blueChecks == 3;
    });
    cli.run();
    CHECK(blueChecks == 3 && game.phase() == GamePhase::Paused);
    CHECK(output.str().find("AI  R") != std::string::npos);
    CHECK(output.str().find("AI  B") == std::string::npos);
    CHECK(output.str().find("无法完成此回合") == std::string::npos);
    checkSameState(game.state(), expected.state());
}

void testCliFinish() {
    TestSlot slot;
    slot.put(fixtures::redNearGoal());
    Game game(1);
    const auto human = runCli(game, slot, "4\n1\n 4  4\t5 5  \n2\n6\n");
    CHECK(human.find("R3  4 点  (4,4) -> (5,5)") != std::string::npos);
    CHECK(human.find("红方（人类）获胜") != std::string::npos);
    CHECK(human.find("没有可继续的对局") != std::string::npos);
    CHECK(human.find("AI  B") == std::string::npos);
    const auto finished = game.state();
    const auto replay = runCli(game, slot, "9\n1\n2\n4\n2\n1\n3\n0\n6\n");
    CHECK(replay.find("第 0 手 / 共 17 手") != std::string::npos);
    CHECK(replay.find("第 16 手 / 共 17 手") != std::string::npos);
    CHECK(replay.find("R3  4 点  (4,4) -> (5,5)") != std::string::npos);
    CHECK(replay.find("吃己方 R4") != std::string::npos);
    checkSameState(finished, game.state());
    CHECK(game.phase() == GamePhase::Finished);

    slot.put(fixtures::history("523416", "132456", "HC", 2,
        {1112,5554,3132,4544,2232,5453,2132,5343,3243,4443,1323,4333,2333,3534,1213,3433,1323}));
    const auto computer = runCli(game, slot, "4\n1\n6\n");
    CHECK(computer.find("AI  B2  2 点  (3,3) -> (2,3)  吃对方 R5") != std::string::npos);
    CHECK(computer.find("蓝方（AI）获胜") != std::string::npos);
    CHECK(game.phase() == GamePhase::Finished);
}

struct TestCase {
    const char* group;
    const char* name;
    void (*run)();
};

const TestCase tests[] = {
    {"types", "board coordinates", testBoardCoordinates},
    {"types", "board bounds", testBoardBounds},
    {"types", "piece number range", testPieceNumbers},
    {"types", "die roll range", testDieRolls},
    {"types", "independent game state copy", testStateCopy},
    {"rules", "selection examples", testSelectionExamples},
    {"rules", "different errors for piece number and die roll", testPieceAndDieErrors},
    {"rules", "direct move, AI and position checks agree on malformed input", testPositionChecks},
    {"rules", "all 756 selections", testAllSelections},
    {"rules", "2352 origin and destination checks", testStepGeometry},
    {"rules", "rejected moves preserve state", testRejectedMoves},
    {"rules", "friendly and enemy captures", testCaptures},
    {"rules", "only the goal corner wins and ends play", testGoalAndGameOver},
    {"rules", "last opponent captured", testElimination},
    {"ai", "immediate goal and capture wins for both sides", testAIImmediateWins},
    {"ai", "distinguish threats by winning dice", testAIRiskByDie},
    {"ai", "capture a friendly piece to guarantee arrival", testAIFriendlyCapture},
    {"ai", "choose the likelier runner in a four-ply race", testAIRaceByDie},
    {"ai", "find the unique forced win at six plies for both sides", testAISixPlyInterception},
    {"ai", "increase the default search depth as pieces leave the board", testAIAdaptiveDepth},
    {"ai", "deepen a five-piece race and honor a smaller node budget", testAIAdaptiveEndgame},
    {"ai", "arrival probabilities reflect the runner's number", testAIArrivalEstimate},
    {"ai", "count overlapping capture and goal chances once", testAIEliminationEstimate},
    {"ai", "value interceptions, overlapping dice and friendly captures", testAIContactEstimate},
    {"ai", "count one tactical reply against the node budget", testAITacticalExtension},
    {"ai", "capture masks match legal directions at every edge", testAIReachableSquares},
    {"ai", "preserve every forced win with one piece each", testAISinglePieceEndgames},
    {"ai", "progress and repeatable decision without mutation", testAIProgressAndRepeatability},
    {"ai", "no decision without a legal move", testAINoMove},
    {"ai", "cancel inside reply search without returning a partial move", testSearchCancellation},
    {"ai", "budget keeps the last complete depth, cancellation discards it", testSearchBudget},
    {"ai", "search uses a stable board snapshot", testSearchSnapshot},
    {"ai", "position key distinguishes equally distant pieces", testSearchPositionKey},
    {"ai", "12 legal games with matching search and rules boards", testAISelfPlay},
    {"game", "20 legal openings and new game reset", testOpening},
    {"game", "roll once across invalid moves and pause", testPauseAndRoll},
    {"game", "player roles, handover and move records", testTurnRecords},
    {"game", "one random roll per handover, none on reload or victory", testAutomaticRollSequence},
    {"game", "play both colors to completion and block extra turns", testGameToFinish},
    {"game", "pause before, during and after AI search without spending the turn", testComputerInterruption},
    {"game", "reject invalid settings before resetting or shuffling", testInvalidGameSettings},
    {"game", "ignore old AI results after pause, reload or restart", testStaleSearch},
    {"save", "save at opening and after handover, resume both players", testSaveRoundTrip},
    {"save", "keep 4, play 3 and win after load", testSavedWinningTurn},
    {"save", "validate each position and continue history", testHistory},
    {"save", "missing and damaged files preserve the current game", testBadSaves},
    {"save", "failed write keeps previous save", testProtectOldSave},
    {"save", "two players, two computers and blue human player", testPlayerSaves},
    {"cli", "two humans alternate moves", testCliTwoHumans},
    {"cli", "spectator step, save, load and automatic finish", testCliSpectator},
    {"cli", "pause automatic play, save and return to stepping", testCliAutoPause},
    {"cli", "interrupt thinking after a completed move", testCliPauseInSearch},
    {"cli", "menu, help and cancellation without a game", testCliMenu},
    {"cli", "malformed and illegal moves preserve the turn", testCliInvalidInput},
    {"cli", "quick save, pause, resume, load and damaged save", testCliSaveAndResume},
    {"cli", "computer first and player as blue", testCliComputerFirst},
    {"cli", "player goal and computer capture end play", testCliFinish},
};

}  // namespace

int main(int argc, char* argv[]) {
    int passed = 0;
    int failed = 0;
    for (const auto& test : tests) {
        if (argc > 1 && std::string(argv[1]) != test.group) {
            continue;
        }
        try {
            test.run();
            ++passed;
            std::cout << "[PASS] " << test.name << '\n';
        } catch (const std::exception& error) {
            ++failed;
            std::cerr << "[FAIL] " << test.name << " - " << error.what() << '\n';
        }
    }
    std::cout << passed << " passed, " << failed << " failed\n";
    return passed > 0 && failed == 0 ? 0 : 1;
}
