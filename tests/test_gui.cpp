#include "HistoryFixtures.h"
#include "gui/Gui.h"
#include "cli/Cli.h"

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QTest>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace einstein;
using namespace einstein::gui;

#define REQUIRE(...) do { if (!(__VA_ARGS__)) { std::cerr << "Failed at line " << __LINE__ \
    << ": " << #__VA_ARGS__ << '\n'; return 1; } } while (false)

int main(int argc, char** argv) {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc,argv);
    QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const auto path = std::filesystem::path(folder.filePath("game-1.einstein").toStdU16String());
    Game game(42);
    Gui window(game,path.parent_path());
    const auto choose = [&](QString name) {
        QTimer::singleShot(50, &window, [name] {
            auto dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if (!dialog) qFatal("Expected file dialog");
            if (name.isEmpty()) return dialog->reject();
            dialog->findChild<QLineEdit*>("fileNameEdit")->setText(name);
            static_cast<QDialog*>(dialog)->accept();
        });
    };
    window.resize(1200,800);
    window.show();
    const auto click = [&](int x,int y) {
        QTest::mouseClick(&window,Qt::LeftButton,Qt::NoModifier,QPoint(x,y));
    };
    const auto tile = [&](Position pos) {
        const auto at = square(pos).center().toPoint();
        click(at.x(),at.y());
    };
    const auto capture = [&](const QString& name) {
        if (qEnvironmentVariableIsSet("EINSTEIN_PREVIEW")) {
            QDir().mkpath("preview");
            window.grab().save("preview/"+name+".png");
        }
    };
    if (qEnvironmentVariableIsSet("EINSTEIN_PREVIEW")) {
        QDir().mkpath("preview");
        appIcon().pixmap(256,256).save("preview/icon.png");
        QTest::qWait(845);
        capture("intro");
    }
    REQUIRE(window.screen() == Screen::Intro);
    click(600,400);
    REQUIRE(window.screen() == Screen::Home);
    capture("home");
    choose({});
    click(600,530);
    REQUIRE(window.screen() == Screen::Home && game.phase() == GamePhase::NotStarted);
    click(600,450);
    REQUIRE(window.screen() == Screen::Setup);
    capture("setup");
    click(580,540);
    REQUIRE(game.difficulty() == Difficulty::Easy);
    click(600,420);
    click(740,480);
    click(600,620);
    REQUIRE(window.screen() == Screen::Arrange && game.phase() == GamePhase::NotStarted);
    const auto drag = [&](QPointF from, Position to) {
        const auto end = square(to).center().toPoint();
        QTest::mousePress(&window,Qt::LeftButton,Qt::NoModifier,from.toPoint());
        QTest::mouseMove(&window,end);
        QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,end);
    };
    capture("arrange");
    drag(trayCenter(1),{5,5});
    drag(trayCenter(3),{1,1});
    drag(trayCenter(2),{1,1});
    click(950,520);
    QTest::keyClick(&window,Qt::Key_Return);
    REQUIRE(window.screen() == Screen::Arrange && game.phase() == GamePhase::NotStarted);
    click(870,590);
    for (int i = 0; i < 5; ++i)
        drag(trayCenter(i+1),startingSquares(Side::Red)[i]);
    drag(square({1,1}).center(),{2,1});
    capture("arrange-ready");
    drag(square({1,1}).center(),{4,4});
    click(950,520);
    REQUIRE(window.screen() == Screen::Arrange && game.phase() == GamePhase::NotStarted);
    for (int i = 0; i < 5; ++i) {
        const auto c = trayCenter(i+1).toPoint();
        click(c.x(),c.y());
        tile(startingSquares(Side::Blue)[i]);
    }
    tile({5,5});
    tile({5,3});
    click(950,520);
    REQUIRE(game.state().players.blue == Controller::Human && game.state().turn == Side::Red);
    QTest::qWait(525);
    capture("opening");
    const auto initial = game.state();
    REQUIRE(initial.board.at({1,1}) == Piece{Side::Red,2});
    REQUIRE(initial.board.at({5,3}) == Piece{Side::Blue,1});
    REQUIRE(initial.board.at({1,3}) == Piece{Side::Red,6});
    REQUIRE(initial.board.at({5,5}) == Piece{Side::Blue,6});
    const auto move = game.legalMoves().at(0);
    tile(move.from);
    REQUIRE(window.selected() == move.from);
    capture("selected");
    click(678,550);
    tile({5,5});
    REQUIRE(game.state().board == initial.board && game.state().dieRoll == initial.dieRoll);
    REQUIRE(window.selected() == move.from);
    tile(move.from);
    REQUIRE(!window.selected());
    tile(move.from);
    tile(move.to);
    REQUIRE(game.state().turn == Side::Blue && game.state().board.at(move.to) == initial.board.at(move.from));
    const auto blue = game.state();
    QTest::qWait(305);
    click(1070,45);
    REQUIRE(game.phase() == GamePhase::Paused);
    capture("pause");
    click(645,650);
    REQUIRE(game.difficulty() == Difficulty::Normal && game.state().dieRoll == blue.dieRoll);
    click(733,650);
    REQUIRE(game.difficulty() == Difficulty::Hard);
    click(690,510);
    REQUIRE(window.screen() == Screen::Review && window.reviewPly() == 0);
    REQUIRE(game.positionAt(0).board == initial.board);
    tile(move.from);
    tile(move.to);
    click(1030,570);
    REQUIRE(window.reviewPly() == 1);
    click(870,570);
    REQUIRE(window.reviewPly() == 0);
    QTest::keyClick(&window,Qt::Key_Escape);
    REQUIRE(window.screen() == Screen::Menu && game.phase() == GamePhase::Paused);
    REQUIRE(game.state().board == blue.board && game.state().dieRoll == blue.dieRoll);
    click(510,510);
    REQUIRE(window.screen() == Screen::Help);
    capture("help");
    click(600,610);
    choose("game-1");
    click(600,379);
    REQUIRE(std::filesystem::exists(path));

    // 图形版保存、终端版读取并重存，图形版接着走蓝方。
    Game cliGame(38);
    std::istringstream input("4\n1\ns\nm\n6\n");
    std::ostringstream output;
    Cli cli(cliGame,input,output,path.parent_path());
    cli.run();
    REQUIRE(std::filesystem::exists(path.parent_path() / "game-2.einstein"));
    REQUIRE(cliGame.state().board == blue.board && cliGame.state().turn == Side::Blue);
    choose("game-2.einstein");
    click(600,445);
    REQUIRE(game.state().turn == Side::Blue && game.state().dieRoll == blue.dieRoll);
    REQUIRE(window.screen() == Screen::Play && !window.selected());
    click(1070,45);
    std::ofstream(path) << "bad";
    choose("game-1.einstein");
    click(600,445);
    REQUIRE(game.state().board == blue.board && game.phase() == GamePhase::Paused);
    click(600,240);
    REQUIRE(game.phase() == GamePhase::Playing);
    REQUIRE(game.state().dieRoll == blue.dieRoll && game.state().turn == Side::Blue);

    // 同时可选 3、6，且 6 所在格是 3 的合法目标。
    const auto load = [&](const std::string& state) {
        std::ofstream(path) << state;
        if (window.screen() == Screen::Play) click(1070,45);
        choose("game-1.einstein");
        click(600,445);
    };
    load(fixtures::history("146235", "123456", "HH", 4, {1121,5545,1213,4535,3132,5453}));
    REQUIRE(game.selectableNumbers().size() == 2);
    tile({2,2});
    tile({3,2});
    REQUIRE(game.state().board.at({3,2}) == Piece{Side::Red,3} && game.state().turn == Side::Blue);
    load(fixtures::history("123456", "123456", "HH", 4,
                           {1324,5342,3142,3524,1112,5554,1222,5444,2122,4544,4243,2423,4344,2322}));
    tile({4,4});
    capture("goal");
    tile({5,5});
    REQUIRE(game.phase() == GamePhase::Finished && game.state().turn == Side::Red);
    QTest::qWait(1480);
    REQUIRE(window.screen() == Screen::Result);
    capture("victory");
    click(600,629);
    REQUIRE(window.screen() == Screen::Review && window.reviewPly() == 0);
    REQUIRE(game.moveCount() == 15);
    QTest::keyClick(&window,Qt::Key_Left);
    REQUIRE(window.reviewPly() == 0);
    QTest::keyClick(&window,Qt::Key_Right);
    REQUIRE(window.reviewPly() == 1);
    capture("review");
    QTest::keyClick(&window,Qt::Key_End);
    click(1030,570);
    REQUIRE(window.reviewPly() == 15 && game.recordAt(15)->winner == Side::Red);
    QTest::keyClick(&window,Qt::Key_Home);
    REQUIRE(window.reviewPly() == 0 && game.phase() == GamePhase::Finished);
    click(1030,44);
    REQUIRE(window.screen() == Screen::Result);
    click(702,560);
    REQUIRE(game.state().turn == Side::Red && game.phase() == GamePhase::Playing);
    load(fixtures::history("123654", "523416", "HC", 5,
                           {1112,3524,1324,4544,2122,5554,1222,5453,2232,5342,3132,4232,2434,3222,3444}));
    QTest::qWait(1900);
    REQUIRE(game.state().turn == Side::Blue && window.screen() == Screen::Result);
    if (qEnvironmentVariableIsSet("EINSTEIN_PREVIEW")) {
        QTest::qWait(740);
        capture("blue-victory");
    }
    click(489,560);
    click(600,450);
    click(717,328);
    click(719,414);
    click(740,480);
    click(600,620);
    REQUIRE(!(game.state().board == initial.board));
    REQUIRE(game.state().players.red == Controller::Computer && game.state().players.blue == Controller::Computer);
    click(858,396);
    REQUIRE(game.state().turn == Side::Blue);
    QTest::qWait(510);
    capture("watch");
    click(1015,396);
    click(933,396);
    REQUIRE(game.phase() == GamePhase::Paused && game.state().turn == Side::Blue);
    click(600,240);
    QTest::qWait(1240);
    REQUIRE(game.state().turn == Side::Blue);
    window.resize(900,600);
    click(761,295);
    QTest::qWait(1240);
    REQUIRE(game.state().turn == Side::Red);
    QTest::keyClick(&window,Qt::Key_P);
    REQUIRE(window.screen() == Screen::Menu && game.phase() == GamePhase::Paused);
    REQUIRE(!squareAt({grid.right(),grid.bottom()}) && !squareAt({grid.left()-0.1,200}));
    std::cout << "GUI interaction, both winners, spectator and CLI save exchange passed\n";
    return 0;
}
