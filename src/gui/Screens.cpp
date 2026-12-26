#include "Gui.h"

#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace einstein::gui {
namespace {
constexpr double pi = 3.141592653589793;

double ease(double t) {
    const auto x = std::clamp(t,0.0,1.0);
    return 1-(1-x)*(1-x)*(1-x);
}

QFont song(int size) {
    return font(size,true,"SimSun");
}

QString name(Side side) {
    return side == Side::Red ? "红方" : "蓝方";
}

QString player(Controller controller) {
    return controller == Controller::Human ? "人类" : "AI";
}

QString coords(const TurnRecord& record) {
    const auto& m = record.move;
    return QString("(%1, %2)   →   (%3, %4)").arg(m.from.x).arg(m.from.y).arg(m.to.x).arg(m.to.y);
}

void symbol(QPainter& p, QPointF center, Symbol icon, QColor color) {
    p.save();
    p.translate(center);
    p.setPen(QPen(color,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    switch (icon) {
    case Symbol::Menu:
        for (int y : {-6,0,6}) p.drawLine(-9,y,9,y);
        break;
    case Symbol::Plus:
        p.drawLine(-8,0,8,0);
        p.drawLine(0,-8,0,8);
        break;
    case Symbol::Close:
        p.drawLine(-6,-6,6,6);
        p.drawLine(-6,6,6,-6);
        break;
    case Symbol::Folder:
        p.drawPolygon(QPolygonF{{-10,-7},{-3,-7},{0,-4},{10,-4},{10,8},{-10,8}});
        p.drawLine(-9,-1,9,-1);
        break;
    case Symbol::Save:
        p.drawPolygon(QPolygonF{{-8,-9},{4,-9},{9,-4},{9,9},{-8,9}});
        p.drawRect(-4,2,9,7);
        p.drawLine(-3,-8,-3,-4);
        p.drawLine(-3,-4,3,-4);
        break;
    case Symbol::Help:
        p.drawEllipse(QPointF(),9.5,9.5);
        label(p,{-9,-10,18,20},"?",font(15,true,"Georgia"),color);
        break;
    case Symbol::Exit:
        p.drawArc(-8,-8,16,16,130*16,280*16);
        p.drawLine(0,-10,0,-1);
        break;
    case Symbol::Next:
        p.drawLine(8,-8,8,8);
        [[fallthrough]];
    case Symbol::Play:
        p.setBrush(color);
        p.drawPolygon(QPolygonF{{-6,-7},{5,0},{-6,7}});
        break;
    case Symbol::Pause:
        p.drawLine(-4,-7,-4,7);
        p.drawLine(4,-7,4,7);
        break;
    case Symbol::Arrow:
        p.drawLine(-9,0,9,0);
        p.drawPolyline(QPolygonF{{3,-6},{9,0},{3,6}});
        break;
    case Symbol::None: break;
    }
    p.restore();
}
}  // namespace

void Gui::drawBoard(QPainter& p) {
    crest(p,{79,48},39);
    label(p,{114,23,157,52},"爱恩斯坦棋",song(25),ivory,Qt::AlignLeft|Qt::AlignVCenter);
    p.setPen(QPen(alpha(gold,125),1));
    p.drawLine(267,36,267,63);
    auto german = gui::font(23,false,"Georgia");
    german.setItalic(true);
    label(p,{293,23,423,52},title,german,gold,Qt::AlignLeft|Qt::AlignVCenter);
    art_.board(p,{58,100,648,648});
    const bool arranging = screen_ == Screen::Arrange;
    Board preview;
    if (arranging) {
        const auto& cells = startingSquares(arranging_);
        const auto& order = draft_.forSide(arranging_);
        for (int i = 0; i < kPieceCount; ++i) {
            if (order[i] && !(dragging_ && pressedPiece_ == order[i]))
                preview.at(cells[i]) = Piece{arranging_, order[i]};
        }
    }
    const bool reviewing = screen_ == Screen::Review;
    const auto& board = arranging ? preview :
        (reviewing ? game_.positionAt(reviewPly_).board : game_.state().board);
    const double pulse = 0.5+0.5*std::sin(double(clock_.elapsed())/290.0);
    const auto hover = squareAt(pointer_);
    const bool interactive = screen_ == Screen::Play && !moving();
    const double progress = ease(double(clock_.elapsed()-moveAt_)/290.0);

    // 终点来自 Rules。皇冠被棋子盖住时，四角的金色嵌饰仍然可见。
    for (Side side : {Side::Red,Side::Blue}) {
        const auto pos = rules::goal(side);
        const auto box = square(pos);
        const auto c = box.center();
        p.fillRect(box,alpha(enamel(side),22));
        p.setPen(QPen(QColor("#9b722a"),2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box.adjusted(5,5,-5,-5),4,4);
        for (int x : {-1,1}) {
            for (int y : {-1,1}) {
                const auto jewel = c+QPointF(44*x,44*y);
                diamond(p,jewel,7,QColor("#b18a40"));
                diamond(p,jewel,4,enamel(side));
            }
        }
        crown(p,c+QPointF(1,2),52,ivory);
        crown(p,c,52,alpha(enamel(side),hover == pos ? 220 : 125));
    }
    if (arranging) {
        const auto& cells = startingSquares(arranging_);
        for (int i = 0; i < kPieceCount; ++i) {
            const bool over = deploymentSlot(pointer_) == i && (dragging_ || picked_);
            if (!over && preview.at(cells[i])) continue;
            const auto box = square(cells[i]).adjusted(5,5,-5,-5);
            p.setBrush(QColor(13,154,127,over ? 126 : 43));
            p.setPen(QPen(QColor("#006451"),over ? 4 : 2,over ? Qt::SolidLine : Qt::DashLine));
            p.drawRoundedRect(box,7,7);
            if (!preview.at(cells[i])) diamond(p,box.center(),6,QColor("#006451"));
        }
    }
    const auto shown = reviewing ? game_.recordAt(reviewPly_) : last_;
    if (!arranging && shown) {
        const auto move = shown->move;
        for (Position pos : {move.from,move.to}) {
            p.fillRect(square(pos).adjusted(1,1,-1,-1),QColor(229,175,63,62));
        }
        if (moving() && last_->captured) {
            p.save();
            p.setOpacity(1-progress);
            art_.piece(p,square(move.to).center(),84*(1-progress*0.3),*last_->captured);
            p.restore();
        }
    }
    if (reviewing && shown) {
        p.setPen(QPen(gold,4));
        p.setBrush(Qt::NoBrush);
        p.drawRect(square(shown->move.to).adjusted(4,4,-4,-4));
        diamond(p,square(shown->move.from).center(),12,ink);
    }
    for (int y=1; y<=kBoardSize; ++y) {
        for (int x=1; x<=kBoardSize; ++x) {
            const Position pos{x,y};
            const auto& cell = board.at(pos);
            const auto box = square(pos);
            const auto c = box.center();
            const bool target = interactive && destination(pos);
            if (target) {
                p.fillRect(box,QColor(14,198,157,hover == pos ? 155 : 86));
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor("#00614f"),4.5));
                p.drawRect(box.adjusted(3,3,-3,-3));
                p.setPen(QPen(QColor("#baffed"),2));
                p.drawRect(box.adjusted(6,6,-6,-6));
                if (pos == rules::goal(game_.state().turn)) {
                    if (!cell) crown(p,c,52,enamel(game_.state().turn));
                    sparkle(p,c-QPointF(22,25),11+pulse*6,Qt::white);
                } else if (!cell) {
                    diamond(p,c,14,QColor("#006550"));
                    diamond(p,c,7,ivory);
                }
            }
            if (!cell || (moving() && last_->move.to == pos)) continue;
            const bool chosen = arranging ? (!dragging_ && picked_ == cell->number) : interactive && selected_ == pos;
            const bool eligible = arranging ? chosen : interactive && source(pos) && (!selected_ || chosen);
            const double lift = chosen ? 4 : (eligible && hover == pos ? 2 : 0);
            if (eligible) {
                const double radius = chosen ? 53 : 50+1.8*pulse;
                p.setPen(QPen(QColor("#905412"),7));
                p.setBrush(QColor(255,211,55,130));
                p.drawEllipse(c,radius,radius);
                p.setPen(QPen(QColor("#ffdf45"),5.5));
                p.drawEllipse(c,radius,radius);
                p.setPen(QPen(QColor("#fffde5"),2));
                p.drawEllipse(c,radius-1,radius-1);
            }
            art_.piece(p,c-QPointF(0,lift),chosen ? 92 : 84,*cell);
            if (eligible) {
                for (int s : {-1,1}) {
                    sparkle(p,c+QPointF(36*s,-36*s),10+pulse*3,QColor("#fff9b8"));
                }
            }
        }
    }
    if (moving()) {
        const auto start = square(last_->move.from).center();
        const auto end = square(last_->move.to).center();
        const auto position = start+(end-start)*progress-QPointF(0,18*std::sin(progress*pi));
        art_.piece(p,position,87,last_->piece);
    }
    if (screen_ == Screen::Play && last_ && last_->winner &&
        last_->move.to == rules::goal(*last_->winner)) {
        const auto center = square(last_->move.to).center();
        const double t = std::clamp((double(clock_.elapsed()-moveAt_)-210)/410,0.0,1.0);
        for (int i=0; i<12; ++i) {
            const double angle = i*pi/6;
            const auto offset = QPointF(std::sin(angle),std::cos(angle))*(39+34*t);
            sparkle(p,center+offset,12*std::sin(pi*t),ivory);
        }
    }
}

void Gui::drawReview(QPainter& p) {
    const auto total = game_.moveCount();
    const auto& state = game_.positionAt(reviewPly_);
    const auto record = game_.recordAt(reviewPly_);
    const auto side = record ? record->piece.side : state.turn;
    const auto roll = record ? record->dieRoll : state.dieRoll;
    frame(p,{758,100,384,648});
    label(p,{778,122,344,58},"棋局复盘",song(34),ivory);
    label(p,{778,184,344,36},QString("第 %1 手   /   共 %2 手").arg(reviewPly_).arg(total),gui::font(18),gold);
    p.fillRect(QRectF(806,236,288,4),alpha(gold,55));
    if (total) {
        const auto fraction = static_cast<double>(reviewPly_) / static_cast<double>(total);
        p.fillRect(QRectF(806,236,288*fraction,4),gold);
    }
    die(p,{875,315},78,roll);
    if (record) art_.piece(p,{1025,315},78,record->piece);
    else crown(p,{1025,315},52,enamel(side));
    label(p,{778,366,344,40},QString("%1   ·   %2   ·   %3 点")
          .arg(name(side),player(state.players.forSide(side))).arg(roll),gui::font(19,true),ivory);
    label(p,{778,408,344,46},record ? coords(*record) : "初始布阵",gui::font(22),gold);
    QString detail;
    if (!record) detail = "红方先手";
    if (record && record->captured) {
        const auto piece = *record->captured;
        detail = QString("吃掉%1 %2 号").arg(name(piece.side)).arg(piece.number);
    }
    if (record && record->winner) {
        if (!detail.isEmpty()) detail += "   ·   ";
        detail += name(*record->winner)+"获胜";
    } else if (detail.isEmpty()) {
        detail = QString("%1%2行动   ·   %3 点")
            .arg(reviewPly_ == total ? "当前由" : "下一手由",name(state.turn)).arg(state.dieRoll);
    }
    label(p,{774,459,352,36},detail,gui::font(17),ivory);
    divider(p,{950,519},300);
    label(p,{778,681,344,38},"只读复盘   ·   左右方向键切换",gui::font(16),muted);
}

void Gui::drawPanel(QPainter& p) {
    if (screen_ == Screen::Review) return drawReview(p);
    if (screen_ == Screen::Arrange) {
        frame(p,{758,100,384,648});
        const auto& order = draft_.forSide(arranging_);
        const bool ready = validOrder(order);
        label(p,{788,125,324,58},name(arranging_)+"自由布阵",song(33),ivory);
        divider(p,{950,199},246);
        if (!ready) {
            for (int n : initialOrder) {
                const auto c = trayCenter(n);
                const bool placed = std::find(order.begin(),order.end(),n) != order.end();
                const bool active = !dragging_ && (picked_ == n || (!placed && pieceAt(pointer_) == n));
                p.setBrush(QColor(0,18,16,106));
                p.setPen(QPen(active ? gold : alpha(gold,95),active ? 3 : 1));
                p.drawEllipse(c,43,43);
                if (placed || (dragging_ && pressedPiece_ == n))
                    label(p,{c.x()-25,c.y()-25,50,50},QString::number(n),gui::font(22),muted);
                else art_.piece(p,c,active ? 82 : 76,{arranging_,n});
            }
            label(p,{774,428,352,43},"拖动棋子或点选后放入高亮格",gui::font(18),ivory);
            const int count = kPieceCount - static_cast<int>(std::count(order.begin(),order.end(),0));
            label(p,{802,495,296,58},QString("已放置   %1 / 6").arg(count),gui::font(20,true),gold);
        } else {
            for (int i = 0; i < kPieceCount; ++i)
                art_.piece(p,{950.0+(i-2.5)*48,290},44,{arranging_,order[i]});
            label(p,{778,348,344,50},"布阵完成",song(28),gold);
            label(p,{778,405,344,43},"拖动或依次点击两枚棋子互换",gui::font(18),ivory);
        }
        label(p,{778,657,344,45},players_.forSide(opponent(arranging_)) == Controller::Computer
              ? "AI 将随机布阵" : "双方确认后，红方先手",gui::font(17),muted);
        return;
    }
    const auto& state = game_.state();
    const bool won = game_.phase() == GamePhase::Finished;
    const auto side = state.turn;
    const auto elapsed = clock_.elapsed()-moveAt_;
    frame(p,{758,100,384,648});
    label(p,{788,128,324,58},name(side)+(won ? "胜" : "回合"),song(35),ivory);
    for (int s : {-1,1}) {
        diamond(p,{950.0+s*106,158},8,gold);
        diamond(p,{950.0+s*106,158},6,enamel(side));
    }
    divider(p,{950,203},285);
    p.save();
    p.translate(873,284);
    if (!won && screen_ == Screen::Play) {
        const double t = ease(double(elapsed)/500.0);
        p.translate(0,-17*std::sin(t*pi));
        p.rotate(-8+57*(1-t));
    } else p.rotate(-8);
    die(p,{0,0},94,state.dieRoll);
    p.restore();
    const auto left = Qt::AlignLeft|Qt::AlignVCenter;
    label(p,{969,230,115,66},QString::number(state.dieRoll),gui::font(53,true,"Georgia"),ivory,left);
    label(p,{1017,251,75,42},"点",gui::font(22),gold,left);
    QStringList numbers;
    for (int n : game_.selectableNumbers()) numbers << QString::number(n);
    label(p,{971,297,149,36},won ? "本局结束" : "可选   "+numbers.join("  /  "),gui::font(19),ivory,left);
    if (!watching() || won) {
        QString hint = "请点击金环中的棋子";
        if (selected_) hint = "请点击青色方格落子";
        const auto hover = squareAt(pointer_);
        if (hover && destination(*hover)) {
            const auto& cell = state.board.at(*hover);
            if (*hover == rules::goal(side)) {
                hint = "抵达" + name(side) + "终点";
            } else if (cell) {
                hint = QString("将吃掉%1 %2 号").arg(cell->side == side ? "己方" : "对方").arg(cell->number);
            }
        }
        if (state.currentController() == Controller::Computer) hint = "AI 正在思考…";
        if (won) hint = "对局已结束";
        label(p,{775,366,350,49},hint,gui::font(18),selected_ ? QColor("#8ff7de") : gold);
    }
    divider(p,{950,441},324);
    for (int i : {0,1}) {
        const Side team = i ? Side::Blue : Side::Red;
        const double cy = 488+72*i;
        const bool active = team == side && !won;
        if (active) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(230,211,160,19));
            p.drawRoundedRect(QRectF(778,cy-30,344,60),8,8);
        }
        label(p,{792,cy-26,55,26},name(team),gui::font(17,true),active ? ivory : muted);
        label(p,{792,cy+1,55,23},player(state.players.forSide(team)),gui::font(14),gold);
        // 阵容仅是棋盘的可视化，不参与选子或判胜。
        std::array<bool,kPieceCount+1> present{};
        for (int y=1; y<=kBoardSize; ++y) {
            for (int x=1; x<=kBoardSize; ++x) {
                const auto& cell = state.board.at({x,y});
                if (cell && cell->side == team) present[cell->number] = true;
            }
        }
        for (int n=1; n<=kPieceCount; ++n) {
            const QPointF at{878.0+(n-1)*42,cy};
            if (present[n]) art_.piece(p,at,36,{team,n});
            else {
                p.setPen(QPen(alpha(muted,72),1));
                p.setBrush(QColor(0,0,0,33));
                p.drawEllipse(at,15,15);
                label(p,{at.x()-13,cy-15,26,30},QString::number(n),gui::font(17,false,"Georgia"),alpha(muted,128));
            }
        }
    }
    divider(p,{950,611},324);
    if (last_) {
        const auto& rec = *last_;
        const auto text = QString("上一步    %1 %2 号    ·    掷出 %3 点")
                             .arg(name(rec.piece.side)).arg(rec.piece.number).arg(rec.dieRoll);
        label(p,{778,633,344,38},text,gui::font(16),gold);
        label(p,{778,673,344,40},coords(rec),gui::font(22,false,"Georgia"),ivory);
    } else {
        label(p,{778,636,344,38},"本 地 对 弈",gui::font(16),gold);
        label(p,{778,674,344,38},loaded_ ? "已恢复存档   ·   骰点保留" :
              activeFormation_ == Formation::Free ? "自由布阵   ·   红方先手" : "随机布阵   ·   红方先手",gui::font(18),ivory);
    }
}

void Gui::drawResult(QPainter& p) {
    const double ms = double(clock_.elapsed()-screenAt_);
    const double t = ease(ms/680);
    const Side winner = *last_->winner;
    p.fillRect(transform().inverted().mapRect(QRectF(rect())),QColor(0,14,14,218));
    p.save();
    p.translate(600,266+(1-t)*38);
    QRadialGradient light(0,0,320);
    light.setColorAt(0,alpha(enamel(winner),160));
    light.setColorAt(1,alpha(enamel(winner),0));
    p.setBrush(light);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(),320,320);
    p.scale(0.5+0.5*t,0.5+0.5*t);
    for (int i=0; i<72; ++i) {
        p.setPen(QPen(alpha(gold,i%3 ? 74 : 160),i%3 ? 1 : 2));
        p.drawLine(0,-102,0,i%3 ? -117 : -152);
        p.rotate(5);
    }
    art_.piece(p,{0,0},170,last_->piece);
    crown(p,{0,-119},69,gold);
    p.restore();
    p.save();
    p.setOpacity(t);
    label(p,{290,370+30*(1-t),620,90},name(winner)+"胜",song(62),ivory);
    label(p,{300,458,600,46},QString("%1 %2 号     ·     %3").arg(name(winner))
          .arg(last_->piece.number).arg(coords(*last_)),gui::font(20),gold);
    p.restore();
    // 纸屑以不同的初速度向两侧散开，固定轨迹与对局随机数无关。
    for (int i=0; i<84; ++i) {
        const double u = (ms-(i%13)*42)/1000;
        if (u<0 || u>2.7) continue;
        const double dx = (i%2 ? -1 : 1)*(55+(i*113)%355);
        const double x = 600+dx*(u+0.4);
        const double y = 253-(90+(i*43)%450)*u+385*u*u;
        if (y>800) continue;
        p.save();
        p.translate(x,y);
        p.rotate(i*19+u*310);
        p.fillRect(QRectF(-2,-5,4,10),i%3 ? gold : enamel(winner));
        p.restore();
    }
}

// 绘制与点击共用同一张按钮表。
std::vector<Button> Gui::buttons() const {
    using A = Action;
    using S = Style;
    using I = Symbol;
    const bool paused = game_.phase() == GamePhase::Paused;
    const auto choice = [](bool yes) { return yes ? S::Chosen : S::Choice; };
    const auto addDifficulty = [&](std::vector<Button>& buttons, double x, double y) {
        const auto level = game_.difficulty();
        buttons.push_back({{x,y,81,44},A::Easy,"简单",choice(level == Difficulty::Easy)});
        buttons.push_back({{x+88,y,81,44},A::Normal,"普通",choice(level == Difficulty::Normal)});
        buttons.push_back({{x+176,y,81,44},A::Hard,"困难",choice(level == Difficulty::Hard)});
    };
    switch (screen_) {
    case Screen::Home:
        return {
            {{1036,40,113,45},A::Menu,"菜单",S::Outline,I::Menu},
            {{444,418,312,64},paused ? A::Resume : A::New,paused ? "继续游戏" : "新游戏",S::Gold,I::Play},
            {{444,500,312,62},A::Load,"读取存档",S::Outline,I::Folder},
            {{444,591,148,45},paused ? A::New : A::Help,paused ? "新游戏" : "玩法说明",S::Text,paused ? I::Plus : I::Help},
            {{610,591,146,45},A::Quit,"退出游戏",S::Text,I::Exit}
        };
    case Screen::Arrange: {
        std::vector<Button> controls{
            {{802,570,142,48},A::Reset,"重置",S::Outline},
            {{956,570,142,48},A::Back,"返回设置",S::Outline}
        };
        if (validOrder(draft_.forSide(arranging_)))
            controls.push_back({{802,495,296,58},A::Confirm,arranging_ == Side::Red && players_.blue == Controller::Human
                ? "确认并交给蓝方" : "确认并开始对局",S::Gold,I::Arrow});
        return controls;
    }
    case Screen::Setup: {
        const bool bothAI = players_.red == Controller::Computer && players_.blue == Controller::Computer;
        const bool free = !bothAI && setupFormation_ == Formation::Free;
        std::vector<Button> setup{
            {{801,173,44,44},A::Back,"",S::Text,I::Close},
            {{545,301,124,52},A::RedHuman,"人类",choice(players_.red == Controller::Human)},
            {{678,301,124,52},A::RedAI,"AI",choice(players_.red == Controller::Computer)},
            {{545,392,124,52},A::BlueHuman,"人类",choice(players_.blue == Controller::Human)},
            {{678,392,124,52},A::BlueAI,"AI",choice(players_.blue == Controller::Computer)},
            {{400,590,400,60},A::Start,free ? "进入布阵" : "开始对局",S::Gold,I::Arrow}
        };
        if (!bothAI) {
            setup.push_back({{545,455,124,48},A::Random,"随机",choice(!free)});
            setup.push_back({{678,455,124,48},A::Free,"自由",choice(free)});
        }
        addDifficulty(setup,545,519);
        return setup;
    }
    case Screen::Menu: {
        std::vector<Button> menu{
            {{772,111,46,46},A::Back,"",S::Text,I::Close},
            {{440,215,320,55},A::Resume,"继续游戏",S::Gold,I::Play},
            {{440,285,320,53},A::New,"新游戏",S::Outline,I::Plus},
            {{440,352,320,53},A::Save,"保存游戏",S::Outline,I::Save},
            {{440,419,320,53},A::Load,"读取存档",S::Outline,I::Folder},
            {{440,486,320,53},A::Help,"玩法说明",S::Outline,I::Help},
            {{439,560,154,50},A::Home,"回到首页",S::Text},
            {{607,560,154,50},A::Quit,"退出游戏",S::Text,I::Exit}
        };
        if (game_.phase() == GamePhase::Paused || game_.phase() == GamePhase::Finished) {
            for (auto& button : menu)
                if (button.action == A::Help) button.area.setWidth(154);
            menu.push_back({{606,486,154,53},A::Review,"棋局复盘",S::Outline});
        }
        addDifficulty(menu,520,628);
        return menu;
    }
    case Screen::Help:
        return {{{436,583,328,56},A::Back,"我知道了",S::Gold}};
    case Screen::Play: {
        if (game_.phase() == GamePhase::Finished) return {};
        std::vector<Button> list{
            {{766,26,114,46},A::Help,"玩法",S::Text,I::Help},
            {{886,26,114,46},A::Save,"保存",S::Text,I::Save},
            {{1014,26,128,46},A::Menu,"菜单",S::Outline,I::Menu}
        };
        if (watching()) {
            if (automatic_) list.push_back({{793,367,314,52},A::Auto,"暂停对战",S::Gold,I::Pause});
            else {
                list.push_back({{793,367,148,52},A::Step,"下一手",S::Outline,I::Next});
                list.push_back({{955,367,152,52},A::Auto,"自动对战",S::Gold,I::Play});
            }
        }
        return list;
    }
    case Screen::Result:
        return {{{398,537,192,57},A::Home,"回到首页",S::Outline},
                {{610,537,192,57},A::Again,"再来一局",S::Gold,I::Play},
                {{500,607,200,45},A::Review,"棋局复盘",S::Text}};
    case Screen::Review:
        return {{{980,26,162,46},A::Back,back_ == Screen::Result ? "返回结算" : "返回菜单",S::Outline},
                {{795,544,148,52},A::Previous,"上一手",S::Outline},
                {{957,544,148,52},A::Next,"下一手",S::Gold},
                {{795,611,148,46},A::First,"开局",S::Text},
                {{957,611,148,46},A::Latest,game_.phase() == GamePhase::Finished ? "终局" : "当前局面",S::Text}};
    case Screen::Intro: return {};
    }
    return {};
}

void Gui::drawButton(QPainter& p, const Button& button) {
    const bool hover = button.area.contains(pointer_);
    const bool down = hover && pressed_ == button.action;
    const bool goldButton = button.style == Style::Gold || button.style == Style::Chosen;
    const bool textOnly = button.style == Style::Text;
    const bool big = button.area.height() >= 56;
    const QRectF box = button.area.translated(0,down ? 2 : 0);
    const auto c = box.center();
    const auto color = goldButton ? ink : (hover ? ivory : (textOnly ? gold : ivory));
    p.save();
    if (goldButton) {
        QLinearGradient g(box.topLeft(),box.bottomLeft());
        g.setColorAt(0,hover ? QColor("#fff5cf") : QColor("#f8e2aa"));
        g.setColorAt(1,hover ? QColor("#ebcd88") : QColor("#d0a65e"));
        p.setBrush(QColor("#765329"));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(box.translated(0,down ? 0 : 3),8,8);
        p.setBrush(g);
        p.setPen(QPen(ivory,1));
        p.drawRoundedRect(box,8,8);
        p.setPen(QPen(alpha(ink,60),1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box.adjusted(4,4,-4,-4),5,5);
    } else if (!textOnly || hover) {
        p.setBrush(hover ? QColor(212,191,133,32) : QColor(6,30,27,158));
        p.setPen(QPen(alpha(gold, textOnly ? 0 : (hover ? 245 : 148)),1.25));
        p.drawRoundedRect(box,8,8);
    }
    const auto f = gui::font(big ? 21 : 17, goldButton);
    const bool hasSymbol = button.icon != Symbol::None;
    const double offset = hasSymbol && !button.label.isEmpty() ? 17 : 0;
    if (hasSymbol) {
        const double w = QFontMetricsF(f).horizontalAdvance(button.label);
        symbol(p,{c.x()-w/2-offset+2,c.y()},button.icon,goldButton ? ink : gold);
    }
    label(p,box.translated(offset,0),button.label,f,color);
    p.restore();
}

void Gui::drawHome(QPainter& p) {
    const bool intro = screen_ == Screen::Intro;
    const double ms = double(clock_.elapsed());
    const double appear = intro ? ease((ms-100)/760) : 1;
    const double slide = intro ? 1-ease((ms-870)/1130) : 0;
    if (slide < 1) art_.stillLife(p,slide);
    p.save();
    p.translate(600,184+slide*115);
    p.setOpacity(appear);
    p.rotate(-28*(1-appear));
    p.scale(0.67+appear*0.33,0.67+appear*0.33);
    for (int i=0; i<64; ++i) {
        p.setPen(QPen(alpha(gold,i%4 ? 95 : 190),1.1));
        p.drawLine(0,71,0,i%4 ? 76 : 85);
        p.rotate(360.0/64);
    }
    p.setPen(QPen(alpha(gold,155),1.2));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(),65,65);
    crest(p,{0,0},85);
    for (int side : {-1,1}) {
        p.save();
        p.scale(side,1);
        p.setPen(QPen(alpha(gold,130),1));
        p.drawLine(105,0,194,0);
        sparkle(p,{95,0},8,ivory);
        diamond(p,{200,0},3,gold);
        p.restore();
    }
    p.restore();
    p.save();
    p.setOpacity(intro ? ease((ms-250)/790) : 1);
    p.translate(0,slide*115);
    QFont german = gui::font(67,false,"Baskerville Old Face");
    const QRectF text(200,269,800,86);
    label(p,text.translated(1,3),title,german,QColor(1,8,6,120));
    label(p,text,title,german,ivory);
    QFont chinese = song(27);
    chinese.setLetterSpacing(QFont::AbsoluteSpacing,9);
    label(p,{403,350,403,45},"爱恩斯坦棋",chinese,gold);
    for (int i : {-1,1}) {
        p.setPen(QPen(alpha(gold,160),1));
        p.drawLine(600+i*112,373,600+i*175,373);
        diamond(p,{600.0+i*112,373},3.5,gold);
    }
    p.restore();
    if (!intro) {
        p.setPen(QPen(alpha(gold,110),1));
        p.drawLine(600,603,600,624);
        divider(p,{600,714},248);
    }
}

void Gui::drawDialog(QPainter& p) {
    p.fillRect(transform().inverted().mapRect(QRectF(rect())),QColor(0,12,11,165));
    if (screen_ == Screen::Setup) {
        frame(p,{331,150,538,558});
        label(p,{400,184,400,60},"新游戏",song(38),ivory);
        divider(p,{600,261},340);
        for (int i : {0,1}) {
            const double y = 327+i*91;
            art_.piece(p,{426,y},54,{i ? Side::Blue : Side::Red,1});
            label(p,{456,y-25,82,50},i ? "蓝方" : "红方",gui::font(21,true),ivory);
        }
        if (players_.red == Controller::Computer && players_.blue == Controller::Computer)
            label(p,{545,455,257,48},"自动随机布阵",gui::font(19),muted);
        label(p,{456,454,82,50},"布阵",gui::font(21,true),ivory);
        label(p,{410,519,128,44},"AI 难度",gui::font(20,true),ivory);
        label(p,{383,265,434,30},"红方先手，每回合自动掷骰",gui::font(16),muted);
        if (game_.phase() == GamePhase::Paused) {
            label(p,{360,659,480,34},"开局后将替换当前暂停的棋局",gui::font(15),gold);
        }
    } else if (screen_ == Screen::Menu) {
        frame(p,{370,90,460,620});
        label(p,{400,116,400,58},game_.phase()==GamePhase::Paused ? "对局暂停" : "游戏菜单",song(35),ivory);
        divider(p,{600,187},300);
        label(p,{416,628,100,44},"AI 难度",gui::font(17,true),ivory);
    } else {
        frame(p,{239,98,722,604});
        label(p,{400,130,400,60},"玩法说明",song(35),ivory);
        divider(p,{600,205},440);
        const QStringList lines{
            "红方向右、下或右下走一格，蓝方向左、上或左上走一格。",
            "到达对角皇冠格或吃光对手即可获胜。落点有棋必吃，包括己方。",
            "自由布阵时拖入棋子，摆满后可拖动或点选两枚互换。",
            "优先走同号棋子。若已出局，可选两侧各自最接近的编号。",
            "点击金环内的棋子，再点青色方格落子。右键可以取消选中。",
            "双 AI 对战用回车走一手，空格自动对战。按 P 或 Esc 暂停。",
            "按 S 另存为 .einstein 文件，读档会沿用原骰点。"
        };
        for (int i=0; i<lines.size(); ++i) {
            const double y = 254+i*43;
            diamond(p,{292,y},3,gold);
            label(p,{312,y-20,622,40},lines[i],gui::font(17),ivory,Qt::AlignVCenter|Qt::AlignLeft);
        }
    }
}

void Gui::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    p.setTransform(transform());
    const auto background = transform().inverted().mapRect(QRectF(rect())).adjusted(-1,-1,1,1);
    art_.felt(p,background);
    const bool modal = screen_ == Screen::Menu || screen_ == Screen::Help || screen_ == Screen::Setup;
    if (screen_ == Screen::Home || screen_ == Screen::Intro) {
        drawHome(p);
    } else if (modal && game_.phase() != GamePhase::Paused) {
        art_.stillLife(p,0);
    } else {
        drawBoard(p);
        drawPanel(p);
    }
    if (modal) drawDialog(p);
    if (screen_ == Screen::Result) drawResult(p);
    for (const auto& b : buttons()) drawButton(p,b);
    if (screen_ == Screen::Arrange && dragging_)
        art_.piece(p,pointer_,92,{arranging_,pressedPiece_});
    if (!message_.isEmpty()) {
        const auto f = gui::font(17,true);
        const double width = QFontMetricsF(f).horizontalAdvance(message_)+56;
        const QRectF toast((1200-width)/2,735,width,50);
        p.setBrush(QColor("#f5deb0"));
        p.setPen(QPen(ink,1));
        p.drawRoundedRect(toast,24,24);
        label(p,toast,message_,f,ink);
    }
}

}  // namespace einstein::gui
