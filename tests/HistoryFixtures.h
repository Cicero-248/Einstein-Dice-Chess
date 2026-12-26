#pragma once

#include "app/Game.h"

#include <initializer_list>
#include <sstream>
#include <string>

namespace fixtures {

// 每手以起点 xy 和终点 xy 表示。独立生成每盘文本，交给正式读档器检查。
inline std::string history(std::string red, std::string blue, std::string controllers,
                           int lastRoll, std::initializer_list<int> moves) {
    using namespace einstein;
    std::string cells[56];
    for (Side side : {Side::Red, Side::Blue}) {
        int i = 0;
        for (auto pos : startingSquares(side)) {
            cells[pos.x * 10 + pos.y] = side == Side::Red
                ? std::string("R") + red.at(i++) : std::string("B") + blue.at(i++);
        }
    }
    std::ostringstream out;
    out << "EINSTEIN 3\npositions " << moves.size() + 1 << '\n';
    char turn = 'R';
    auto frame = [&](int die) {
        out << "turn " << turn << "\nred " << controllers.at(0) << "\nblue "
            << controllers.at(1) << "\ndieRoll " << die << '\n';
        for (int y = 1; y <= 5; ++y) {
            for (int x = 1; x <= 5; ++x) {
                const auto& cell = cells[10*x+y];
                out << (cell.empty() ? "." : cell) << (x == 5 ? '\n' : ' ');
            }
        }
    };
    for (int move : moves) {
        auto& from = cells[move / 100];
        frame(from.at(1) - '0');
        cells[move % 100] = from;
        from.clear();
        turn = turn == 'R' ? 'B' : 'R';
    }
    frame(lastRoll);
    return out.str();
}

inline std::string redNearGoal(std::string controllers = "HC") {
    return history("125436", "132456", controllers, 4,
                   {1112,4544,1213,5554,2132,5443,3132,5343,2232,3524,3243,4434,1324,3424,4344,2423});
}

}  // namespace fixtures
