#include "core/AI.h"
#include "core/Rules.h"

#if __has_include("jsoncpp/json.h")
#include "jsoncpp/json.h"
#else
#include <json/json.h>
#endif

#include <chrono>
#include <iostream>
#include <string>

namespace {

using namespace einstein;

// 普通回合按 1 秒计算，预留约 300 毫秒给进程启动、调度、输出与退出。
constexpr auto kMoveBudget = std::chrono::milliseconds(700);

bool readBoard(const Json::Value& rows, Board& board) {
    if (!rows.isArray() || rows.size() != kBoardSize) {
        return false;
    }
    for (int row = 0; row < kBoardSize; ++row) {
        if (!rows[row].isArray() || rows[row].size() != kBoardSize) {
            return false;
        }
        for (int col = 0; col < kBoardSize; ++col) {
            const auto& value = rows[row][col];
            if (!value.isInt()) {
                return false;
            }
            const int code = value.asInt();
            if (code == 0) {
                continue;
            }
            if (code < -kPieceCount || code > kPieceCount) {
                return false;
            }
            // 平台从 0 开始，先行后列。本地从 1 开始，先列后行。
            const Position pos{col + 1, row + 1};
            if (code > 0) {
                board.at(pos) = Piece{Side::Red, code};
            } else {
                board.at(pos) = Piece{Side::Blue, -code};
            }
        }
    }
    return rules::isPlayablePosition(board);
}

bool respond(const Json::Value& request, Json::Value& response,
             std::chrono::steady_clock::time_point deadline) {
    if (!request.isObject() || !request["phase"].isString() || !request["color"].isInt()) {
        return false;
    }
    const int color = request["color"].asInt();
    if (color != 0 && color != 1) {
        return false;
    }
    const std::string phase = request["phase"].asString();
    if (phase == "layout") {
        // 按裁判 region 的顺序依次放 1 至 6 号，蓝方也提交正数。
        for (int number = 1; number <= kPieceCount; ++number) {
            response["layout"].append(number);
        }
        return true;
    }
    if (phase != "move" || !request["dice"].isInt()) {
        return false;
    }

    const Side side = color == 0 ? Side::Red : Side::Blue;
    const int dieRoll = request["dice"].asInt();
    Board board;
    if (!isValidDieRoll(dieRoll) || !readBoard(request["board"], board)) {
        return false;
    }
    const auto move = ai::search(board, side, dieRoll, {}, {ai::kMaxSearchDepth, deadline}).move;
    if (!move) {
        return false;
    }
    // 平台 x 表示行，y 表示列。红蓝都使用同一套绝对坐标。
    response["x0"] = move->from.y - 1;
    response["y0"] = move->from.x - 1;
    response["x1"] = move->to.y - 1;
    response["y1"] = move->to.x - 1;
    return true;
}

}  // namespace

int main() {
    // 读入和解析也要从本回合的预算里扣除。
    const auto deadline = std::chrono::steady_clock::now() + kMoveBudget;
    std::string line;
    Json::Reader reader;
    Json::Value input;
    if (!std::getline(std::cin, line) || !reader.parse(line, input) || !input.isObject()) {
        return 1;
    }
    const auto& requests = input["requests"];
    const auto& responses = input["responses"];
    if (!requests.isArray() || !responses.isArray() || requests.size() != responses.size() + 1) {
        return 1;
    }
    // 最新请求包含完整棋盘。历史记录仅用于定位当前请求。
    const auto& current = requests[responses.size()];
    Json::Value output;
    if (!respond(current, output["response"], deadline)) {
        return 1;
    }
    Json::FastWriter writer;
    std::cout << writer.write(output);
    return 0;
}
