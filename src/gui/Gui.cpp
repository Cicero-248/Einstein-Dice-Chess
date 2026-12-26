#include "Gui.h"

#include <QApplication>
#include <QCloseEvent>
#include <QFileDialog>
#include <QMessageBox>
#include <QKeyEvent>
#include <QMouseEvent>
#include <algorithm>

namespace einstein::gui {

QRectF square(Position pos) {
    const double size = grid.width()/kBoardSize;
    return {grid.x()+(pos.x-1)*size, grid.y()+(pos.y-1)*size, size, size};
}

std::optional<Position> squareAt(QPointF point) {
    if (!grid.contains(point)) return std::nullopt;
    const double size = grid.width()/kBoardSize;
    Position pos{1+int((point.x()-grid.x())/size), 1+int((point.y()-grid.y())/size)};
    if (!isOnBoard(pos)) return std::nullopt;
    return pos;
}

Gui::Gui(Game& game, std::filesystem::path directory)
    : game_(game), directory_(std::move(directory)) {
    setWindowTitle("爱恩斯坦棋   ·   " + title);
    setMinimumSize(780,520);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
    clock_.start();
    connect(&frames_, &QTimer::timeout, this, &Gui::updateFrame);
    frames_.start(16);
}

QTransform Gui::transform() const {
    const auto scale = std::min(width()/canvas.width(), height()/canvas.height());
    QTransform view;
    view.translate((width()-canvas.width()*scale)/2, (height()-canvas.height()*scale)/2);
    view.scale(scale,scale);
    return view;
}

bool Gui::watching() const {
    const auto& players = game_.state().players;
    return players.red == Controller::Computer && players.blue == Controller::Computer;
}

bool Gui::moving() const {
    return screen_ == Screen::Play && last_ && clock_.elapsed()-moveAt_ < 290;
}

bool Gui::source(Position pos) const {
    for (const Move& move : moves_) {
        if (move.from == pos) return true;
    }
    return false;
}

bool Gui::destination(Position pos) const {
    for (const Move& move : moves_) {
        if (selected_ == move.from && move.to == pos) return true;
    }
    return false;
}

void Gui::showScreen(Screen next) {
    clearGesture();
    screen_ = next;
    screenAt_ = clock_.elapsed();
    message_.clear();
    pressed_ = Action::None;
    pressedSquare_.reset();
    unsetCursor();
    update();
}

void Gui::notice(const QString& text) {
    message_ = text;
    messageUntil_ = clock_.elapsed()+2300;
    update();
}

void Gui::enterPlay(Action action) {
    if (action != Action::Resume) {
        last_.reset();
        selected_.reset();
        moveAt_ = action == Action::Start ? clock_.elapsed() : -1000;
        loaded_ = action == Action::Load;
    }
    automatic_ = false;
    turnAt_ = clock_.elapsed();
    moves_ = game_.legalMoves();
    showScreen(Screen::Play);
}

void Gui::act(Action action) {
    // 搜索中只记下交互请求，等 Game 完成中断后才切换界面。
    if (thinking_) {
        if (action == Action::Menu || action == Action::Auto || action == Action::Help) {
            pending_ = Action::Menu;
        } else if (action == Action::Save) {
            pending_ = Action::Save;
        }
        return;
    }
    switch (action) {
    case Action::New:
        back_ = screen_;
        if (game_.phase() != GamePhase::NotStarted) players_ = game_.state().players;
        setupFormation_ = Formation::Random;
        showScreen(Screen::Setup);
        break;
    case Action::RedHuman: players_.red = Controller::Human; break;
    case Action::RedAI: players_.red = Controller::Computer; break;
    case Action::BlueHuman: players_.blue = Controller::Human; break;
    case Action::BlueAI: players_.blue = Controller::Computer; break;
    case Action::Easy: game_.setDifficulty(Difficulty::Easy); break;
    case Action::Normal: game_.setDifficulty(Difficulty::Normal); break;
    case Action::Hard: game_.setDifficulty(Difficulty::Hard); break;
    case Action::Free: setupFormation_ = Formation::Free; break;
    case Action::Random: setupFormation_ = Formation::Random; break;
    case Action::Again:
        setupFormation_ = loaded_ ? Formation::Random : activeFormation_;
        players_ = game_.state().players;
        [[fallthrough]];
    case Action::Start:
        draft_ = Layout{Order{}, Order{}};
        clearGesture();
        if (players_.red == Controller::Computer && players_.blue == Controller::Computer)
            setupFormation_ = Formation::Random;
        if (setupFormation_ == Formation::Free) {
            arranging_ = players_.red == Controller::Human ? Side::Red : Side::Blue;
            showScreen(Screen::Arrange);
        } else startMatch();
        break;
    case Action::Reset:
        draft_.forSide(arranging_).fill(0);
        clearGesture();
        break;
    case Action::Confirm:
        if (!validOrder(draft_.forSide(arranging_))) return;
        clearGesture();
        if (arranging_ == Side::Red && players_.blue == Controller::Human)
            arranging_ = Side::Blue;
        else startMatch();
        break;
    case Action::Save: {
        // 文件对话框会运行嵌套事件循环，选文件期间不能让 AI 走棋。
        frames_.stop();
        const auto suggested = save::nextPath(directory_);
        auto file = QFileDialog::getSaveFileName(this, "保存游戏",
            QString::fromStdU16String(suggested.u16string()), "爱恩斯坦棋存档 (*.einstein)");
        if (!file.isEmpty() && !file.endsWith(".einstein", Qt::CaseInsensitive)) {
            file += ".einstein";
            if (QFileInfo::exists(file) && QMessageBox::question(this, "覆盖存档",
                    file + " 已存在，是否覆盖？", QMessageBox::Yes | QMessageBox::No,
                    QMessageBox::No) != QMessageBox::Yes) file.clear();
        }
        frames_.start();
        if (file.isEmpty()) break;
        const std::filesystem::path path(file.toStdU16String());
        directory_ = path.parent_path();
        const auto error = game_.saveTo(path);
        if (error == save::Error::None) notice("已保存至 " + QFileInfo(file).fileName());
        else if (error == save::Error::NoActiveGame) notice("当前没有可以保存的对局");
        else notice("无法保存，请检查文件和目录权限");
        break;
    }
    case Action::Load: {
        const auto file = QFileDialog::getOpenFileName(this, "读取存档",
            QString::fromStdU16String(directory_.u16string()), "爱恩斯坦棋存档 (*.einstein)");
        if (file.isEmpty()) break;
        const std::filesystem::path path(file.toStdU16String());
        directory_ = path.parent_path();
        const auto error = game_.loadFrom(path);
        if (error == save::Error::None) {
            enterPlay(Action::Load);
            notice("已读档，保留原回合与骰点");
        } else if (error == save::Error::OpenFailed) {
            notice("未找到或无法打开所选存档");
        } else if (error == save::Error::UnsupportedVersion) {
            notice("仅支持含完整历史的第 3 版存档");
        } else if (error == save::Error::InvalidState) {
            notice("开局、骰点或走棋历史不合法");
        } else {
            notice("存档无效或不完整，无法读取");
        }
        break;
    }
    case Action::Menu:
        menuFromPlay_ = screen_ == Screen::Play;
        if (game_.phase() == GamePhase::Finished && screen_ == Screen::Play) {
            showScreen(Screen::Result);
            break;
        }
        if (game_.phase() == GamePhase::Playing) game_.pause();
        automatic_ = false;
        showScreen(Screen::Menu);
        break;
    case Action::Resume:
        if (game_.resume()) enterPlay(Action::Resume);
        else notice("当前没有可以继续的对局");
        break;
    case Action::Home: showScreen(Screen::Home); break;
    case Action::Help:
        back_ = screen_;
        if (screen_ == Screen::Play) game_.pause();
        showScreen(Screen::Help);
        break;
    case Action::Back:
        if (screen_ == Screen::Arrange) {
            showScreen(Screen::Setup);
        } else if (screen_ == Screen::Menu) {
            if (menuFromPlay_ && game_.phase() == GamePhase::Paused) act(Action::Resume);
            else showScreen(Screen::Home);
        } else if (back_ == Screen::Play) {
            act(Action::Resume);
        } else {
            showScreen(back_);
        }
        break;
    case Action::Auto:
        if (automatic_) act(Action::Menu);
        else {
            automatic_ = true;
            turnAt_ = clock_.elapsed();
        }
        break;
    case Action::Step:
        if (!moving() && !automatic_) computerMove();
        break;
    case Action::Review:
        back_ = screen_;
        reviewPly_ = 0;
        showScreen(Screen::Review);
        break;
    case Action::First: reviewPly_ = 0; break;
    case Action::Previous:
        if (reviewPly_) --reviewPly_;
        break;
    case Action::Next:
        if (reviewPly_ < game_.moveCount()) ++reviewPly_;
        break;
    case Action::Latest: reviewPly_ = game_.moveCount(); break;
    case Action::Quit: close(); break;
    case Action::None: return;
    }
    update();
}

void Gui::startMatch() {
    if (game_.startNewGame(players_, setupFormation_, draft_)) {
        activeFormation_ = setupFormation_;
        enterPlay(Action::Start);
    } else notice("对局设置无效，已保留原局");
}

QPointF trayCenter(int number) {
    return {850.0 + (number-1)%3 * 100, 272.0 + (number-1)/3 * 96};
}

int Gui::deploymentSlot(QPointF point) const {
    const auto pos = squareAt(point);
    const auto& cells = startingSquares(arranging_);
    for (int i = 0; i < kPieceCount; ++i)
        if (pos == cells[i]) return i;
    return -1;
}

int Gui::pieceAt(QPointF point) const {
    const auto& order = draft_.forSide(arranging_);
    const int slot = deploymentSlot(point);
    if (slot >= 0) return order[slot];
    for (int n : initialOrder) {
        if (QLineF(point, trayCenter(n)).length() <= 44 &&
            std::find(order.begin(), order.end(), n) == order.end()) return n;
    }
    return 0;
}

void Gui::clearGesture() {
    picked_ = pressedPiece_ = 0;
    dragging_ = false;
}

void Gui::placeDraft(int number, int slot) {
    auto& order = draft_.forSide(arranging_);
    const auto from = std::find(order.begin(), order.end(), number);
    // 从托盘覆盖棋子时，原棋子自动回到托盘。棋盘内移动则交换两格。
    if (from == order.end()) order[slot] = number;
    else std::swap(*from, order[slot]);
    if (std::count(order.begin(), order.end(), 0) == 1) {
        for (int n : initialOrder) {
            if (std::find(order.begin(), order.end(), n) == order.end()) {
                *std::find(order.begin(), order.end(), 0) = n;
                break;
            }
        }
    }
}

void Gui::clickSquare(Position pos) {
    if (moving() || thinking_ || game_.phase() != GamePhase::Playing) return;
    if (game_.state().currentController() != Controller::Human) {
        notice("当前由 AI 行棋");
        return;
    }
    message_.clear();
    if (selected_ == pos) {
        selected_.reset();
    } else if (source(pos) && !destination(pos)) {
        // 目标格也可能有另一枚可选棋子。此时优先落子，允许吃己方棋子。
        selected_ = pos;
    } else if (selected_) {
        afterMove(game_.playHuman({*selected_,pos}));
    } else if (pos == rules::goal(Side::Red) || pos == rules::goal(Side::Blue)) {
        notice(pos == rules::goal(Side::Red) ? "红方终点 · 请先选择金环中的棋子" :
                                             "蓝方终点 · 请先选择金环中的棋子");
    } else {
        notice("这个位置无法起步，请点击金环中的棋子");
    }
    update();
}

void Gui::computerMove() {
    if (thinking_ || game_.phase() != GamePhase::Playing) return;
    thinking_ = true;
    pending_ = Action::None;
    QElapsedTimer poll;
    poll.start();
    const auto result = game_.playComputer([&]() {
        if (poll.elapsed() >= 12) {
            QApplication::processEvents(QEventLoop::AllEvents, 3);
            poll.restart();
        }
        return closing_ || pending_ != Action::None;
    });
    thinking_ = false;
    if (closing_) {
        close();
    } else if (result.error == TurnError::Interrupted) {
        act(Action::Menu);
        if (pending_ == Action::Save) act(Action::Save);
    } else {
        afterMove(result);
    }
}

void Gui::afterMove(const TurnResult& result) {
    if (!result.ok()) {
        if (result.error == TurnError::IllegalMove) {
            notice(result.moveError == rules::MoveError::InvalidStep ?
                   "方向或距离不符，请选择高亮方格" : "这一步无效，请重新选择");
        } else {
            act(Action::Menu);
            notice("本回合暂时无法完成，棋局已保留");
        }
        return;
    }
    last_ = result.record;
    selected_.reset();
    moves_ = game_.legalMoves();
    turnAt_ = moveAt_ = clock_.elapsed();
    message_.clear();
    update();
}

void Gui::updateFrame() {
    const auto now = clock_.elapsed();
    if (!message_.isEmpty() && now >= messageUntil_) {
        message_.clear();
        update();
    }
    if (screen_ == Screen::Intro) {
        if (now >= 2000) showScreen(Screen::Home);
        update();
    } else if (screen_ == Screen::Result && now-screenAt_ < 3600) {
        update();
    } else if (screen_ == Screen::Play) {
        if (game_.phase() == GamePhase::Finished) {
            if (now-moveAt_ >= 620) showScreen(Screen::Result);
        } else if (!thinking_ && now-turnAt_ >= 1150 &&
                   game_.state().currentController() == Controller::Computer &&
                   (!watching() || automatic_)) {
            computerMove();
        }
        if (now-moveAt_ < 700 || game_.phase() == GamePhase::Finished) {
            update();
        } else {
            // 等待落子时只有金环和终点星光在动，避免一帧重绘整个窗口。
            for (const auto& move : moves_) {
                if (selected_ && !(selected_ == move.from)) continue;
                update(transform().mapRect(square(move.from)).toAlignedRect().adjusted(-3,-3,3,3));
                if (selected_ && move.to == rules::goal(game_.state().turn)) {
                    update(transform().mapRect(square(move.to)).toAlignedRect());
                }
            }
        }
    }
}

Action Gui::hit(QPointF point) const {
    for (const auto& button : buttons()) {
        if (button.area.contains(point)) return button.action;
    }
    return Action::None;
}

void Gui::mouseMoveEvent(QMouseEvent* event) {
    pointer_ = transform().inverted().map(event->position());
    const auto tile = squareAt(pointer_);
    const bool playable = screen_ == Screen::Play && tile &&
        game_.state().currentController() == Controller::Human && (source(*tile) || destination(*tile));
    if (screen_ == Screen::Arrange && pressedPiece_ &&
        QLineF(pressPoint_, pointer_).length() >= 5) dragging_ = true;
    if (dragging_) setCursor(Qt::ClosedHandCursor);
    else if (screen_ == Screen::Arrange && pieceAt(pointer_)) setCursor(Qt::OpenHandCursor);
    else setCursor((screen_ == Screen::Arrange && picked_ && deploymentSlot(pointer_) >= 0) || hit(pointer_) != Action::None || playable ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void Gui::leaveEvent(QEvent*) {
    pointer_ = {-1,-1};
    update();
}

void Gui::mousePressEvent(QMouseEvent* event) {
    if (screen_ == Screen::Intro) {
        showScreen(Screen::Home);
        return;
    }
    if (event->button() == Qt::RightButton && screen_ == Screen::Arrange) {
        clearGesture();
        update();
        return;
    }
    if (event->button() == Qt::RightButton && screen_ == Screen::Play) {
        selected_.reset();
        update();
        return;
    }
    if (event->button() != Qt::LeftButton) return;
    pointer_ = transform().inverted().map(event->position());
    pressed_ = hit(pointer_);
    if (screen_ == Screen::Arrange) {
        pressPoint_ = pointer_;
        pressedPiece_ = pieceAt(pointer_);
    }
    if (screen_ == Screen::Play && !moving() && !thinking_ &&
        game_.state().currentController() == Controller::Human) {
        pressedSquare_ = squareAt(pointer_);
        if (!pressedSquare_ && selected_ && pressed_ == Action::None) {
            notice("棋盘外无法落子，请点击高亮方格");
        }
    }
    update();
}

void Gui::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) return;
    pointer_ = transform().inverted().map(event->position());
    if (pressed_ != Action::None && hit(pointer_) == pressed_) {
        act(pressed_);
    } else if (screen_ == Screen::Arrange && pressed_ == Action::None) {
        const int slot = deploymentSlot(pointer_);
        if (pressedPiece_ && (dragging_ || QLineF(pressPoint_, pointer_).length() >= 5)) {
            if (slot >= 0) placeDraft(pressedPiece_, slot);
            clearGesture();
        } else if (picked_ && slot >= 0 && slot == deploymentSlot(pressPoint_)) {
            placeDraft(picked_, slot);
            clearGesture();
        } else {
            picked_ = picked_ == pressedPiece_ ? 0 : pressedPiece_;
            pressedPiece_ = 0;
        }
        unsetCursor();
    } else if (screen_ == Screen::Play && pressedSquare_ && squareAt(pointer_) == pressedSquare_) {
        clickSquare(*pressedSquare_);
    }
    pressed_ = Action::None;
    pressedSquare_.reset();
    update();
}

void Gui::keyPressEvent(QKeyEvent* event) {
    if (event->isAutoRepeat()) return;
    const int key = event->key();
    if (screen_ == Screen::Intro) showScreen(Screen::Home);
    else if (key == Qt::Key_Escape && screen_ == Screen::Arrange && (picked_ || pressedPiece_)) {
        clearGesture();
        update();
    } else if (key == Qt::Key_Escape) {
        if (screen_ == Screen::Play || screen_ == Screen::Home) act(Action::Menu);
        else if (screen_ == Screen::Result) act(Action::Home);
        else act(Action::Back);
    } else if (screen_ == Screen::Review) {
        if (key == Qt::Key_Left) act(Action::Previous);
        if (key == Qt::Key_Right) act(Action::Next);
        if (key == Qt::Key_Home) act(Action::First);
        if (key == Qt::Key_End) act(Action::Latest);
    } else if (screen_ == Screen::Play && game_.phase() == GamePhase::Playing) {
        if (key == Qt::Key_P) act(Action::Menu);
        if (key == Qt::Key_S) act(Action::Save);
        if (key == Qt::Key_F1) act(Action::Help);
        if (watching() && key == Qt::Key_Space) act(Action::Auto);
        if (watching() && key == Qt::Key_Return) act(Action::Step);
    } else if (key == Qt::Key_Return && screen_ == Screen::Arrange) {
        act(Action::Confirm);
    } else if (key == Qt::Key_Return && screen_ == Screen::Setup) {
        act(Action::Start);
    }
}

void Gui::closeEvent(QCloseEvent* event) {
    if (thinking_) {
        closing_ = true;
        event->ignore();
    } else event->accept();
}

}  // namespace einstein::gui
