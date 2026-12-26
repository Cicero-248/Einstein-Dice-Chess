#include "Save.h"
#include "Game.h"

#include "core/Rules.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <string>

namespace einstein::save {

bool isSavePath(const std::filesystem::path& path) {
    auto ext = path.extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return ext == ".einstein";
}

std::filesystem::path nextPath(const std::filesystem::path& directory) {
    for (unsigned i = 1; ; ++i) {
        auto path = directory / ("game-" + std::to_string(i) + ".einstein");
        std::error_code error;
        if (!std::filesystem::exists(path, error))
            return error ? std::filesystem::path{} : path;
    }
}

namespace {

char controllerCode(Controller player) {
    return player == Controller::Human ? 'H' : 'C';
}

bool readController(const std::string& code, Controller& player) {
    if (code == "H") {
        player = Controller::Human;
    } else if (code == "C") {
        player = Controller::Computer;
    } else {
        return false;
    }
    return true;
}

// 读和写共用同一套检查，防止写出自己无法读取的局面。
bool canContinue(const GameState& state) {
    if (!isValidSide(state.turn) || !state.players.isValid()) {
        return false;
    }
    if (!isValidDieRoll(state.dieRoll)) {
        return false;
    }

    return rules::isPlayablePosition(state.board);
}

// 初始双方到各自目标角的曼哈顿距离之和为 80。每步至少减少 1，吃子只会进一步减少。
constexpr std::size_t maxPositions = 81;

bool validHistory(const History& previous, const GameState& current) {
    if (previous.size() >= maxPositions) return false;
    const auto& first = previous.empty() ? current : previous.front();
    if (first.turn != Side::Red || !canContinue(first)) return false;
    for (Side side : {Side::Red, Side::Blue}) {
        for (auto pos : startingSquares(side)) {
            const auto& piece = first.board.at(pos);
            if (!piece || piece->side != side) return false;
        }
    }

    for (std::size_t i = 0; i < previous.size(); ++i) {
        const auto& from = previous[i];
        const auto& next = i + 1 == previous.size() ? current : previous[i + 1];
        if (!canContinue(next) || next.turn != opponent(from.turn)
            || from.players.red != next.players.red || from.players.blue != next.players.blue)
            return false;

        const auto record = matchMove(from, next.board);
        if (!record || record->winner) return false;
    }
    return true;
}

char sideCode(Side side) {
    return side == Side::Red ? 'R' : 'B';
}

bool readSide(const std::string& text, Side& side) {
    if (text == "R") {
        side = Side::Red;
    } else if (text == "B") {
        side = Side::Blue;
    } else {
        return false;
    }
    return true;
}

void writeState(std::ostream& out, const GameState& state) {
    out << "turn " << sideCode(state.turn) << '\n';
    out << "red " << controllerCode(state.players.red) << '\n';
    out << "blue " << controllerCode(state.players.blue) << '\n';
    out << "dieRoll " << state.dieRoll << '\n';

    for (int y = 1; y <= kBoardSize; ++y) {
        for (int x = 1; x <= kBoardSize; ++x) {
            const Cell& cell = state.board.at({x, y});
            if (cell) {
                out << sideCode(cell->side) << cell->number;
            } else {
                out << '.';
            }
            out << (x == kBoardSize ? '\n' : ' ');
        }
    }
}

Error readState(std::istream& in, GameState& state) {
    std::string key;
    std::string value;
    if (!(in >> key >> value) || key != "turn" || !readSide(value, state.turn)) {
        return Error::InvalidFormat;
    }
    if (!(in >> key >> value) || key != "red" || !readController(value, state.players.red)) {
        return Error::InvalidFormat;
    }
    if (!(in >> key >> value) || key != "blue" || !readController(value, state.players.blue)) {
        return Error::InvalidFormat;
    }
    if (!(in >> key >> value) || key != "dieRoll") {
        return Error::InvalidFormat;
    }
    if (value == "-") {
        return Error::InvalidState;
    }
    if (value.size() != 1 || value[0] < '0' || value[0] > '9') {
        return Error::InvalidFormat;
    }
    state.dieRoll = value[0] - '0';

    for (int y = 1; y <= kBoardSize; ++y) {
        for (int x = 1; x <= kBoardSize; ++x) {
            if (!(in >> value)) {
                return Error::InvalidFormat;
            }
            if (value == ".") {
                continue;
            }
            Side side;
            if (value.size() != 2 || !readSide(value.substr(0, 1), side)
                || value[1] < '0' || value[1] > '9') {
                return Error::InvalidFormat;
            }
            state.board.at({x, y}) = Piece{side, value[1] - '0'};
        }
    }
    return Error::None;
}

Error readHistory(std::istream& in, History& frames) {
    std::string key, value;
    if (!(in >> key >> value) || key != "EINSTEIN") return Error::InvalidFormat;
    if (value != "3") return Error::UnsupportedVersion;
    if (!(in >> key >> value) || key != "positions" || value.size() > 2
        || value.find_first_not_of("0123456789") != std::string::npos)
        return Error::InvalidFormat;
    const auto count = std::stoul(value);
    if (!count || count > maxPositions) return Error::InvalidFormat;
    frames.resize(count);
    for (auto& frame : frames) {
        const auto result = readState(in, frame);
        if (result != Error::None) return result;
    }
    if (in >> value) return Error::InvalidFormat;
    return Error::None;
}

}  // namespace

Error write(const std::filesystem::path& path, const GameState& state, const History& previous) {
    if (!isSavePath(path)) return Error::InvalidFormat;
    if (!validHistory(previous, state)) return Error::InvalidState;

    // 先写同目录的临时文件。写完并关闭成功后才替换旧档。
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    std::error_code error;
    if (std::filesystem::exists(temporary, error) || error) {
        return Error::OpenFailed;
    }
    std::ofstream out(temporary);
    if (!out) {
        return Error::OpenFailed;
    }
    out << "EINSTEIN 3\npositions " << previous.size() + 1 << '\n';
    for (const auto& frame : previous) writeState(out, frame);
    writeState(out, state);
    out.close();
    if (out) {
        std::filesystem::rename(temporary, path, error);
        if (!error) {
            return Error::None;
        }
    }
    std::filesystem::remove(temporary, error);
    return Error::WriteFailed;
}

Error read(const std::filesystem::path& path, GameState& state, History& previous) {
    if (!isSavePath(path)) return Error::InvalidFormat;
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return Error::OpenFailed;
    if (in.tellg() > 65536) return Error::InvalidFormat;
    if (!in.seekg(0)) return Error::ReadFailed;
    History frames;
    const auto result = readHistory(in, frames);
    if (in.bad()) return Error::ReadFailed;
    if (result != Error::None) return result;

    const auto current = frames.back();
    frames.pop_back();
    if (!validHistory(frames, current)) return Error::InvalidState;
    previous.swap(frames);
    state = current;
    return Error::None;
}

}  // namespace einstein::save
