#pragma once

#include "app/Game.h"
#include "Art.h"

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

namespace einstein::gui {

// 全部布局使用同一套设计坐标。绘制和鼠标命中采用互为逆变换的缩放。
inline const QSizeF canvas{1200, 800};
inline const QRectF grid{92, 134, 580, 580};
QRectF square(Position pos);
QPointF trayCenter(int number);
std::optional<Position> squareAt(QPointF point);

enum class Screen { Intro, Home, Setup, Arrange, Play, Menu, Help, Result, Review };
enum class Action {
    None, New, Start, RedHuman, RedAI, BlueHuman, BlueAI, Free, Random, Confirm, Reset, Back, Home,
    Easy, Normal, Hard, Save, Load, Resume, Menu, Help, Quit, Auto, Step, Again, Review, First, Previous, Next, Latest
};
enum class Style { Gold, Outline, Text, Choice, Chosen };
enum class Symbol { None, Menu, Help, Save, Play, Pause, Folder, Close, Exit, Plus, Next, Arrow };

struct Button {
    QRectF area;
    Action action;
    QString label;
    Style style;
    Symbol icon = Symbol::None;
};

class Gui : public QWidget {
public:
    explicit Gui(Game& game, std::filesystem::path directory = ".");
    std::size_t reviewPly() const { return reviewPly_; }
    Screen screen() const { return screen_; }
    std::optional<Position> selected() const { return selected_; }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void closeEvent(QCloseEvent*) override;

private:
    QTransform transform() const;
    std::vector<Button> buttons() const;
    Action hit(QPointF point) const;
    void act(Action action);
    void showScreen(Screen screen);
    void notice(const QString& message);
    void enterPlay(Action action);
    void updateFrame();
    bool watching() const;
    bool moving() const;
    bool source(Position pos) const;
    bool destination(Position pos) const;
    void clickSquare(Position pos);
    void computerMove();
    void afterMove(const TurnResult& result);

    void drawHome(QPainter& p);
    void drawBoard(QPainter& p);
    void drawReview(QPainter& p);
    void drawPanel(QPainter& p);
    void drawDialog(QPainter& p);
    void drawResult(QPainter& p);
    void drawButton(QPainter& p, const Button& button);

    Game& game_;
    std::filesystem::path directory_;
    Art art_;
    Screen screen_ = Screen::Intro;
    std::size_t reviewPly_ = 0;
    Screen back_ = Screen::Home;
    Players players_;
    Formation setupFormation_ = Formation::Random;
    Formation activeFormation_ = Formation::Random;
    Layout draft_;
    Side arranging_ = Side::Red;
    int picked_ = 0;
    int pressedPiece_ = 0;
    QPointF pressPoint_;
    bool dragging_ = false;
    int pieceAt(QPointF point) const;
    int deploymentSlot(QPointF point) const;
    void placeDraft(int number, int slot);
    void clearGesture();
    void startMatch();
    std::optional<Position> selected_;
    std::optional<TurnRecord> last_;
    std::vector<Move> moves_; // 仅供绘制和选中，最终由 Game 检查落子。
    bool automatic_ = false;
    bool loaded_ = false;
    bool menuFromPlay_ = false;
    bool thinking_ = false;
    bool closing_ = false;
    Action pending_ = Action::None;
    QPointF pointer_{-1, -1};
    Action pressed_ = Action::None;
    std::optional<Position> pressedSquare_;
    QElapsedTimer clock_;
    QTimer frames_;
    qint64 screenAt_ = 0;
    qint64 turnAt_ = 0;
    qint64 moveAt_ = -1000;
    qint64 messageUntil_ = 0;
    QString message_;
};

}  // namespace einstein::gui
