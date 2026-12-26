#pragma once

#include "Types.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>

namespace einstein::ai {

inline constexpr int kMaxSearchDepth = 12;

struct SearchLimits {
    int maxDepth = 0;  // 0 按剩余棋子总数选深度，显式指定时限制在 1 至 12 手（含本手）
    std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::time_point::max();
    std::uint64_t maxNodes = 0;  // 0 使用默认预算，显式指定深度时默认不限节点
};

struct SearchResult {
    std::optional<Move> move;
    bool cancelled = false;
    int completedDepth = 0;  // 完整迭代的常规深度，不计局部多搜的一手
    bool limited = false;  // 预算耗尽或预计剩余时间不足，保留上一次完整迭代的走法
};

// 按值取得局面快照。首轮最多四手，之后逐手加深。默认从开局的六手上限逐步提高到十二手。
// 预算耗尽时若还没完成第一轮，就返回预先确认的合法走法。
// shouldStop 请求停止时丢弃本次搜索的全部候选，返回空走法及 cancelled=true。
[[nodiscard]] SearchResult search(Board board, Side side, int dieRoll,
                                  const std::function<bool()>& shouldStop,
                                  SearchLimits limits = {});

// 使用调用方已掷出的点数。只在棋盘副本上试走，无合法走法时返回空值。
std::optional<Move> chooseMove(const Board& board, Side side, int dieRoll);

}  // namespace einstein::ai
