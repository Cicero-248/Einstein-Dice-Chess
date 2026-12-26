#include "Cli.h"

#include <algorithm>
#include <chrono>
#include <vector>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <utility>

namespace einstein {
namespace {

const char* sideName(Side side) {
    return side == Side::Red ? "红方" : "蓝方";
}

const char* controllerName(Controller controller) {
    return controller == Controller::Human ? "人类" : "AI";
}

std::string pieceName(Piece piece) {
    const std::string color = piece.side == Side::Red ? "R" : "B";
    return color + std::to_string(piece.number);
}

const char* moveMessage(rules::MoveError error) {
    switch (error) {
        case rules::MoveError::OutOfBounds: return "坐标越界，列和行都必须在 1 到 5 之间。";
        case rules::MoveError::EmptySource: return "起点没有棋子。";
        case rules::MoveError::WrongSide: return "起点是对方的棋子。";
        case rules::MoveError::NotSelectable: return "该棋子不在本回合的可选范围内。";
        case rules::MoveError::InvalidStep: return "方向或距离不对，请沿允许的方向走一格。";
        case rules::MoveError::InvalidPieceNumber: return "棋盘上的棋子编号无效。";
        case rules::MoveError::InvalidSide: return "行动方或棋子阵营无效。";
        case rules::MoveError::DuplicatePieceNumber: return "同一阵营出现了重复编号。";
        case rules::MoveError::EmptyBoard: return "棋盘为空，无法走棋。";
        case rules::MoveError::GameOver: return "本局已结束。";
        case rules::MoveError::InvalidDie: return "本回合的骰子点数无效。";
        case rules::MoveError::None: return "";
    }
    return "走法无效。";
}

const char* saveMessage(save::Error error) {
    switch (error) {
        case save::Error::NoActiveGame: return "没有可保存的对局。";
        case save::Error::OpenFailed: return "无法打开文件，请检查路径、权限或临时文件。";
        case save::Error::ReadFailed: return "读取文件失败。";
        case save::Error::WriteFailed: return "写入文件失败。";
        case save::Error::UnsupportedVersion: return "仅支持含完整历史的第 3 版存档。";
        case save::Error::InvalidFormat: return "存档格式错误或内容不完整。";
        case save::Error::InvalidState: return "开局、骰点或走棋历史不合法。";
        case save::Error::None: return "";
    }
    return "存档操作失败。";
}

// 整行读取，任意字段出错都只影响这一行。
std::string trim(const std::string& line) {
    const auto first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        return "";
    }
    const auto last = line.find_last_not_of(" \t\r");
    return line.substr(first, last - first + 1);
}

bool parseMove(const std::string& line, Move& move) {
    std::istringstream fields(line);
    int coordinates[4];
    for (int& coordinate : coordinates) {
        std::string field;
        if (!(fields >> field)) {
            return false;
        }
        std::istringstream number(field);
        if (!(number >> coordinate) || !number.eof()) {
            return false;
        }
    }
    std::string extra;
    if (fields >> extra) {
        return false;
    }
    move = {{coordinates[0], coordinates[1]}, {coordinates[2], coordinates[3]}};
    return true;
}

}  // namespace

Cli::Cli(Game& game, std::istream& input, std::ostream& output,
         const std::filesystem::path& directory, std::function<bool()> pauseRequested)
    : game_(game), in_(input), out_(output), directory_(directory),
      pauseRequested_(std::move(pauseRequested)) {}

void Cli::run() {
    out_ << "爱恩斯坦棋  /  本地对弈\n";
    while (in_ && menu()) {
        if (game_.phase() == GamePhase::Playing) {
            play();
        }
    }
}

int Cli::readChoice(const char* prompt, int first, int last) {
    std::string line;
    while (true) {
        out_ << prompt << std::flush;
        if (!std::getline(in_, line)) {
            return -1;
        }
        line = trim(line);
        int choice;
        std::istringstream value(line);
        if ((value >> choice) && value.eof() && choice >= first && choice <= last) {
            return choice;
        }
        out_ << "请输入 " << first << " 到 " << last << " 之间的选项。\n";
    }
}

bool Cli::menu() {
    out_ << "\n──────────── 主菜单 ────────────\n"
         << "  1  随机布阵新局   2  继续游戏\n"
         << "  3  保存游戏       4  读取存档\n"
         << "  5  查看操作说明   6  退出程序\n"
         << "  7  自由布阵新局   8  AI 难度（"
         << (game_.difficulty() == Difficulty::Easy ? "简单" :
             game_.difficulty() == Difficulty::Normal ? "普通" : "困难") << "）\n"
         << "  9  棋局复盘\n";
    if (game_.phase() == GamePhase::Paused) {
        out_ << "已暂停  " << sideName(game_.state().turn) << "  " << game_.state().dieRoll
             << " 点。新局或成功读档将替换当前对局。\n";
    }
    switch (readChoice("选择 > ", 1, 9)) {
        case 9:
            review();
            break;
        case 8: {
            const int level = readChoice("AI 难度  1 简单（随机）  2 普通（看一步）  3 困难（多步搜索）  0 返回 > ", 0, 3);
            if (level > 0)
                game_.setDifficulty(level == 1 ? Difficulty::Easy :
                                    level == 2 ? Difficulty::Normal : Difficulty::Hard);
            break;
        }
        case 7:
            newGame(Formation::Free);
            break;
        case 1:
            newGame(Formation::Random);
            break;
        case 2:
            if (!game_.resume()) {
                out_ << "没有可继续的对局。请开始新局或读取存档。\n";
            }
            break;
        case 3:
            saveGame();
            break;
        case 4:
            loadGame();
            break;
        case 5:
            out_ << "\n操作说明\n"
                 << "分别设置红方和蓝方（1 人类，2 AI），新局由红方先手。\n"
                 << "双方都是 AI 时，按回车走一手，a 自动对战。\n"
                 << "终端观战时可用 p 暂停，菜单选 2 回到逐手模式。\n"
                 << "R 是红棋，B 是蓝棋，数字为编号，. 表示空格。\n"
                 << "坐标先列后行，左上角为 (1,1)。输入 x1 y1 x2 y2，例如 2 2 3 2。\n"
                 << "每回合自动掷骰。同号优先，否则可选较小和较大编号中各自最近的一枚。\n"
                 << "红棋向右、下、右下走一格。蓝棋向左、上、左上走一格。\n"
                 << "落点有棋必吃，包括己方。红到 (5,5)、蓝到 (1,1) 或吃光对方即胜。\n"
                 << "? 查看合法走法，m 暂停回菜单，s 保存。退出前请自行保存。\n"
                 << "每次保存都会在当前目录新建 .einstein 文件，菜单选 4 按编号读档。\n";
            break;
        default:  // 6 或输入结束
            return false;
    }
    return true;
}

void Cli::newGame(Formation formation) {
    const int red = readChoice("红方  1 人类  2 AI  0 返回 > ", 0, 2);
    if (red <= 0) {
        return;
    }
    const int blue = readChoice("蓝方  1 人类  2 AI  0 返回 > ", 0, 2);
    if (blue <= 0) {
        return;
    }
    Players players;
    players.red = red == 1 ? Controller::Human : Controller::Computer;
    players.blue = blue == 1 ? Controller::Human : Controller::Computer;

    Layout layout;
    if (formation == Formation::Free) {
        if (red == 2 && blue == 2) formation = Formation::Random;
        out_ << "AI 自动随机布阵。人类按坐标顺序输入 1 至 6 的排列，例如 321654。\n";
        for (Side side : {Side::Red, Side::Blue}) {
            if (players.forSide(side) == Controller::Computer) continue;
            out_ << sideName(side);
            for (auto pos : startingSquares(side)) out_ << " (" << pos.x << "," << pos.y << ")";
            auto& order = layout.forSide(side);
            while (true) {
                out_ << "\n输入六个编号，0 返回 > " << std::flush;
                std::string line;
                if (!std::getline(in_, line) || trim(line) == "0") return;
                std::istringstream input(line);
                char digit;
                int count = 0;
                while (count < kPieceCount && input >> digit) order[count++] = digit - '0';
                if (count == kPieceCount && !(input >> digit) && validOrder(order)) break;
                out_ << "编号必须为 1 至 6，各出现一次。";
            }
        }
    }
    if (!game_.startNewGame(players, formation, layout)) {
        out_ << "对局配置无效，已保留原局。\n";
        return;
    }
    out_ << (formation == Formation::Free ? "\n自由布阵。" : "\n随机布阵。")
         << sideName(game_.state().turn) << "先手。\n";
}

void Cli::loadGame() {
    namespace fs = std::filesystem;
    std::vector<fs::path> files;
    std::error_code ec;
    for (fs::directory_iterator it(directory_, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code ignored;
        if (save::isSavePath(it->path()) && it->is_regular_file(ignored))
            files.push_back(it->path());
    }
    if (ec || files.empty()) {
        out_ << (ec ? "读档失败，无法读取目录。\n" : "读档失败，当前目录没有存档。\n");
        return;
    }
    std::sort(files.begin(), files.end());
    for (std::size_t i = 0; i < files.size(); ++i)
        out_ << i+1 << "  " << files[i].filename().u8string() << '\n';
    const int index = readChoice("选择存档编号，0 返回 > ", 0, static_cast<int>(files.size()));
    if (index <= 0) return;
    const auto error = game_.loadFrom(files[index-1]);
    if (error == save::Error::None)
        out_ << "读档成功，沿用存档中的点数。\n";
    else
        out_ << "读档失败  " << saveMessage(error) << '\n';
}

void Cli::saveGame() {
    const auto path = save::nextPath(directory_);
    const auto error = path.empty() ? save::Error::OpenFailed : game_.saveTo(path);
    if (error == save::Error::None) {
        out_ << "已保存至 " << path.u8string() << "，保留本轮 "
             << game_.state().dieRoll << " 点。\n";
    } else {
        out_ << saveMessage(error) << '\n';
    }
}

void Cli::review() {
    if (game_.phase() == GamePhase::NotStarted) {
        out_ << "暂无可复盘的对局。\n";
        return;
    }
    std::size_t ply = 0;
    const auto total = game_.moveCount();
    while (true) {
        const auto& state = game_.positionAt(ply);
        out_ << "\n只读复盘  第 " << ply << " 手 / 共 " << total << " 手\n";
        showBoard(state.board);
        const auto record = game_.recordAt(ply);
        if (record) showRecord(*record);
        if (record && record->winner)
            out_ << sideName(*record->winner) << "获胜\n";
        else
            out_ << "轮到" << sideName(state.turn) << "  " << state.dieRoll << " 点\n";
        switch (readChoice("1 上一手  2 下一手  3 开局  4 最后一手  0 返回 > ", 0, 4)) {
            case 1: if (ply) --ply; break;
            case 2: if (ply < total) ++ply; break;
            case 3: ply = 0; break;
            case 4: ply = total; break;
            default: return;
        }
    }
}

void Cli::showBoard(const Board& board) const {
    out_ << "\n       1    2    3    4    5    x\n"
         << "    +----+----+----+----+----+\n";
    for (int y = 1; y <= kBoardSize; ++y) {
        out_ << "  " << y << " |";
        for (int x = 1; x <= kBoardSize; ++x) {
            const Cell& cell = board.at({x, y});
            out_ << ' ' << std::setw(2) << (cell ? pieceName(*cell) : ".") << " |";
        }
        out_ << "\n    +----+----+----+----+----+\n";
    }
    out_ << "  y\n";
}

void Cli::showTurn() const {
    const auto& state = game_.state();
    out_ << sideName(state.turn) << "（" << controllerName(state.currentController()) << "）"
         << "  " << state.dieRoll << " 点  可选";
    for (int number : game_.selectableNumbers()) {
        out_ << ' ' << pieceName({state.turn, number});
    }
    out_ << '\n';
}

void Cli::showMoves() const {
    const auto& state = game_.state();
    out_ << "合法走法  每行中间的四个数字可直接输入\n";
    for (Move move : game_.legalMoves()) {
        out_ << "  " << pieceName(*state.board.at(move.from)) << "   "
             << move.from.x << ' ' << move.from.y << ' ' << move.to.x << ' ' << move.to.y;
        const Cell& target = state.board.at(move.to);
        if (target) {
            out_ << (target->side == state.turn ? "   吃己方 " : "   吃对方 ") << pieceName(*target);
        }
        out_ << '\n';
    }
}

void Cli::showRecord(const TurnRecord& record) const {
    const Move move = record.move;
    out_ << controllerName(game_.state().players.forSide(record.piece.side))
         << "  " << pieceName(record.piece) << "  " << record.dieRoll << " 点  "
         << '(' << move.from.x << ',' << move.from.y << ") -> ("
         << move.to.x << ',' << move.to.y << ')';
    if (record.captured) {
        out_ << (record.captured->side == record.piece.side ? "  吃己方 " : "  吃对方 ")
             << pieceName(*record.captured);
    }
    out_ << '\n';
}

TurnResult Cli::watchComputer(bool automatic) {
    if (!pauseRequested_) {
        return game_.playComputer();  // 文件或管道输入，直接复盘。
    }
#ifdef _WIN32
    out_ << "按 P 暂停，无需回车。\n" << std::flush;
#else
    out_ << "输入 p 并回车暂停。\n" << std::flush;
#endif
    if (automatic) {
        // 留时间看棋。分段等待，期间按暂停无需等到下一次搜索。
        using namespace std::chrono;
        const auto until = steady_clock::now() + milliseconds(650);
        while (steady_clock::now() < until) {
            if (pauseRequested_()) {
                game_.pause();
                return {TurnError::Interrupted};
            }
            std::this_thread::sleep_for(milliseconds(15));
        }
    }
    return game_.playComputer(pauseRequested_);
}

void Cli::play() {
    const Players players = game_.state().players;
    out_ << "红方 (R)  " << controllerName(players.red)
         << "    蓝方 (B)  " << controllerName(players.blue) << '\n';
    const bool watching = players.red == Controller::Computer && players.blue == Controller::Computer;
    bool automatic = false;
    showBoard(game_.state().board);
    while (game_.phase() == GamePhase::Playing) {
        showTurn();
        const bool human = game_.state().currentController() == Controller::Human;
        Move move{};
        if (human || (watching && !automatic)) {
            if (human) {
                out_ << "走棋 x1 y1 x2 y2";
            } else {
                out_ << "观战 [回车 下一手 / a 自动对战 / p 暂停]";
            }
            out_ << "   [? 合法走法 / s 保存 / m 菜单] > " << std::flush;
            std::string line;
            if (!std::getline(in_, line)) {
                return;
            }
            line = trim(line);
            if (line == "m" || line == "M" || (watching && (line == "p" || line == "P"))) {
                game_.pause();
                return;
            }
            if (line == "s" || line == "S") {
                saveGame();
                continue;
            }
            if (line == "?") {
                showMoves();
                continue;
            }
            if (watching) {
                if (line == "a" || line == "A") {
                    automatic = true;
                } else if (!line.empty()) {
                    out_ << "AI 对战不能手动落子，请按回车继续。\n";
                    continue;
                }
            } else if (!parseMove(line, move)) {
                out_ << "格式错误，请输入四个用空格分隔的整数。\n";
                continue;
            }
        }

        TurnResult result;
        if (human) {
            result = game_.playHuman(move);
        } else if (watching) {
            result = watchComputer(automatic);
        } else {
            result = game_.playComputer();
        }
        if (result.error == TurnError::Interrupted) {
            return;  // 本次搜索已中断，无走棋记录。
        }
        if (!result.ok()) {
            if (human && result.error == TurnError::IllegalMove) {
                out_ << moveMessage(result.moveError) << '\n';
                continue;
            }
            out_ << "无法完成此回合，已暂停并保留当前局面。\n";
            game_.pause();
            return;
        }
        showRecord(*result.record);
        showBoard(game_.state().board);
        if (result.record->winner) {
            out_ << "\n本局结束  " << sideName(*result.record->winner)
                 << "（" << controllerName(players.forSide(*result.record->winner)) << "）获胜！\n";
        }
    }
}

}  // namespace einstein
