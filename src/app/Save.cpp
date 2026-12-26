#include "Save.h"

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
    out << "EINSTEIN 2\n";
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
    if (!(in >> key >> value) || key != "EINSTEIN") {
        return Error::InvalidFormat;
    }
    if (value != "2") {
        return Error::UnsupportedVersion;
    }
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
    if (in >> value) {
        return Error::InvalidFormat;  // 第 25 格之后只允许有空白。
    }
    if (!canContinue(state)) {
        return Error::InvalidState;
    }
    return Error::None;
}

}  // namespace

Error write(const std::filesystem::path& path, const GameState& state) {
    if (!isSavePath(path)) return Error::InvalidFormat;
    if (!canContinue(state)) {
        return Error::InvalidState;
    }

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

Error read(const std::filesystem::path& path, GameState& state) {
    if (!isSavePath(path)) return Error::InvalidFormat;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return Error::OpenFailed;
    }
    GameState candidate;
    const Error result = readState(in, candidate);
    if (in.bad()) {
        return Error::ReadFailed;
    }
    if (result == Error::None) {
        state = candidate;
    }
    return result;
}

}  // namespace einstein::save
