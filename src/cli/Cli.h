#pragma once

#include "app/Game.h"

#include <filesystem>
#include <functional>
#include <iosfwd>

namespace einstein {

class Cli {
public:
    Cli(Game& game, std::istream& input, std::ostream& output,
        const std::filesystem::path& directory, std::function<bool()> pauseRequested = {});
    void run();

private:
    int readChoice(const char* prompt, int first, int last);
    bool menu();
    void newGame(Formation formation);
    void saveGame();
    void loadGame();
    void play();
    TurnResult watchComputer(bool automatic);
    void review();
    void showBoard(const Board& board) const;
    void showTurn() const;
    void showMoves() const;
    void showRecord(const TurnRecord& record) const;

    Game& game_;
    std::istream& in_;
    std::ostream& out_;
    std::filesystem::path directory_;
    std::function<bool()> pauseRequested_;
};

}  // namespace einstein
