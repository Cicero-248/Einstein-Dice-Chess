#pragma once

#include "core/Types.h"

#include <filesystem>

namespace einstein::save {

enum class Error {
    None,
    NoActiveGame,
    OpenFailed,
    ReadFailed,
    WriteFailed,
    UnsupportedVersion,
    InvalidFormat,
    InvalidState
};

[[nodiscard]] bool isSavePath(const std::filesystem::path& path);

// 返回目录中未使用的默认文件名，查询失败时返回空路径。
std::filesystem::path nextPath(const std::filesystem::path& directory);

// 存档只表示可继续的对局。读档失败时，传入的 state 保持原样。
[[nodiscard]] Error write(const std::filesystem::path& path, const GameState& state);
[[nodiscard]] Error read(const std::filesystem::path& path, GameState& state);

}  // namespace einstein::save
