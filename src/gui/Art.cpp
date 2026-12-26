#include "Art.h"

#include <QPainterPath>
#include <cmath>

namespace einstein::gui {

QColor alpha(QColor color, int value) {
    color.setAlpha(value);
    return color;
}

QColor enamel(Side side) {
    return side == Side::Red ? QColor("#d03737") : QColor("#2564b1");
}

QFont font(int size, bool bold, QString family) {
    QFont f(family);
    f.setPixelSize(size);
    f.setBold(bold);
    return f;
}

void label(QPainter& p, QRectF area, const QString& text, const QFont& f, QColor color, int align) {
    p.setFont(f);
    p.setPen(color);
    p.drawText(area, align, text);
}

void diamond(QPainter& p, QPointF c, double r, QColor color) {
    p.setBrush(color);
    p.setPen(Qt::NoPen);
    p.drawPolygon(QPolygonF{c + QPointF(0,-r), c + QPointF(r,0),
                            c + QPointF(0,r), c + QPointF(-r,0)});
}

void sparkle(QPainter& p, QPointF c, double size, QColor color) {
    p.save();
    p.translate(c);
    p.scale(size, size);
    QPainterPath path;
    path.moveTo(0, -1.3);
    path.quadTo(0.07, -0.12, 1, 0);
    path.quadTo(0.07, 0.12, 0, 1.3);
    path.quadTo(-0.07, 0.12, -1, 0);
    path.quadTo(-0.07, -0.12, 0, -1.3);
    p.fillPath(path, color);
    p.restore();
}

void divider(QPainter& p, QPointF c, double width) {
    QLinearGradient g(c.x()-width/2, 0, c.x()+width/2, 0);
    g.setColorAt(0, alpha(gold, 0));
    g.setColorAt(0.5, alpha(gold, 185));
    g.setColorAt(1, alpha(gold, 0));
    p.setPen(QPen(g, 1));
    p.drawLine(c-QPointF(width/2,0), c-QPointF(10,0));
    p.drawLine(c+QPointF(10,0), c+QPointF(width/2,0));
    diamond(p, c, 4, gold);
}

void frame(QPainter& p, QRectF box) {
    p.save();
    QLinearGradient g(box.topLeft(), box.bottomRight());
    g.setColorAt(0, QColor("#16433a"));
    g.setColorAt(0.6, QColor("#0c302b"));
    g.setColorAt(1, QColor("#092622"));
    p.setBrush(g);
    p.setPen(QPen(alpha(gold, 155), 1.4));
    p.drawRoundedRect(box, 12, 12);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(alpha(gold, 55), 1));
    p.drawRoundedRect(box.adjusted(6,6,-6,-6), 8, 8);
    for (int i : {-1, 1}) {
        for (int j : {-1, 1}) {
            QPointF corner(box.center().x()+i*(box.width()/2-12),
                           box.center().y()+j*(box.height()/2-12));
            diamond(p, corner, 3, gold);
        }
    }
    p.restore();
}

void crown(QPainter& p, QPointF c, double size, QColor color) {
    p.save();
    p.translate(c);
    p.scale(size/100, size/100);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPolygon(QPolygonF{{-48,-25},{-20,-5},{0,-36},{20,-5},{48,-25},
                            {34,19},{-34,19}});
    p.drawRoundedRect(QRectF(-35,25,70,8), 3, 3);
    for (QPointF point : {QPointF(-48,-28), QPointF(0,-38), QPointF(48,-28)}) {
        p.drawEllipse(point, 5, 5);
    }
    p.restore();
}

// 骰面上的凹点只显示 Game 已经掷出的点数。
void die(QPainter& p, QPointF center, double size, int value) {
    p.save();
    p.translate(center);
    p.scale(size/100, size/100);
    const QRectF face(-49, -51, 98, 96);
    p.setPen(Qt::NoPen);
    for (int i = 12; i > 0; --i) {
        p.setBrush(QColor(0, 6, 6, 15));
        p.drawRoundedRect(face.adjusted(-i, -i, i, i).translated(3,10), 18+i, 18+i);
    }
    QLinearGradient base(-50,0,50,0);
    base.setColorAt(0, QColor("#826442"));
    base.setColorAt(0.15, QColor("#ddc599"));
    base.setColorAt(0.8, QColor("#aa8456"));
    base.setColorAt(1, QColor("#775434"));
    p.setBrush(base);
    p.drawRoundedRect(QRectF(-49,-47,98,99), 16, 16);
    QLinearGradient light(-25,-51,35,47);
    light.setColorAt(0, QColor("#fffff9"));
    light.setColorAt(0.7, QColor("#f8efd9"));
    light.setColorAt(1, QColor("#dbc39c"));
    p.setBrush(light);
    p.setPen(QPen(QColor("#fff5d6"), 1.5));
    p.drawRoundedRect(face, 16, 16);
    const auto pip = [&](int x, int y) {
        QPointF pos(x, y-3);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#fff9ec"));
        p.drawEllipse(pos + QPointF(0,1.4), 8, 8);
        QLinearGradient shade(0, pos.y()-8, 0, pos.y()+8);
        shade.setColorAt(0, value == 1 ? QColor("#721618") : QColor("#041815"));
        shade.setColorAt(1, value == 1 ? QColor("#c94332") : QColor("#34514d"));
        p.setBrush(shade);
        p.drawEllipse(pos, 8, 8);
    };
    if (value % 2) pip(0, 0);
    if (value >= 2) { pip(-26, -26); pip(26, 26); }
    if (value >= 4) { pip(26, -26); pip(-26, 26); }
    if (value == 6) { pip(-26, 0); pip(26, 0); }
    p.restore();
}

// 等轴视角的金色骰子，用在开屏和窗口图标上。
void crest(QPainter& p, QPointF c, double size) {
    p.save();
    p.translate(c);
    p.scale(size/100, size/100);
    const QPointF top(0,-51), left(-46,-27), right(46,-27), front(0,-3);
    const QPointF height(0,53);
    p.setPen(QPen(QColor("#ffedc7"), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QLinearGradient light(-26,-46,12,0);
    light.setColorAt(0, QColor("#ffffde"));
    light.setColorAt(1, QColor("#e1bf7a"));
    p.setBrush(light);
    p.drawPolygon(QPolygonF{top, left, front, right});
    p.setBrush(QColor("#d4ab62"));
    p.drawPolygon(QPolygonF{left, front, front+height, left+height});
    p.setBrush(QColor("#987039"));
    p.drawPolygon(QPolygonF{right, front, front+height, right+height});
    p.setBrush(ink);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(0,-27), 10, 5.5);
    for (int sign : {-1, 1}) {
        p.save();
        p.scale(sign, 1);
        p.shear(0, -24.0/46);
        for (int x : {12, 34}) {
            p.drawEllipse(QPointF(x,10), 4.8, 5.2);
            p.drawEllipse(QPointF(x,37), 4.8, 5.2);
        }
        if (sign == -1) p.drawEllipse(QPointF(23,23.5), 4.8, 5.2);
        p.restore();
    }
    p.restore();
}

QIcon appIcon() {
    QIcon icon;
    for (int size : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap pix(size, size);
        pix.fill(Qt::transparent);
        QPainter p(&pix);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size/100.0, size/100.0);
        QLinearGradient bg(12,0,95,90);
        bg.setColorAt(0, QColor("#175449"));
        bg.setColorAt(1, QColor("#071b1b"));
        p.setBrush(bg);
        p.setPen(QPen(gold, 2.5));
        p.drawRoundedRect(QRectF(2,2,96,96), 23, 23);
        if (size >= 32) {
            p.setPen(QPen(QColor("#8abfff"), 1.8));
            p.setBrush(enamel(Side::Blue));
            p.drawEllipse(QPointF(67,67), 24, 24);
            p.setPen(QPen(QColor("#ffa384"), 1.8));
            p.setBrush(enamel(Side::Red));
            p.drawEllipse(QPointF(33,67), 24, 24);
            crest(p, {50,40}, 64);
        } else {
            crest(p, {50,50}, 78);
        }
        p.end();
        icon.addPixmap(pix);
    }
    return icon;
}

}  // namespace einstein::gui
