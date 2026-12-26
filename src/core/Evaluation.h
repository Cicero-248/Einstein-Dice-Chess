#pragma once

#include "SearchBoard.h"

namespace einstein::ai::detail {

// 非终局，side 即将掷骰。在到角估值上修正吃光、拦截风险和主动吃己子的机会。
double estimateWinProbability(const SearchBoard& board, Side side);

}  // namespace einstein::ai::detail
