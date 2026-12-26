#pragma once

#include "SearchBoard.h"

namespace einstein::ai::detail {

// 双方各剩一子且尚未终局时，行动方能否强制获胜。
bool winsDuel(const SearchBoard& board, Side side);

}  // namespace einstein::ai::detail
