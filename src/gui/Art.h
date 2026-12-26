#pragma once

#include "core/Types.h"

#include <QIcon>
#include <QPainter>

namespace einstein::gui {

inline const QColor gold{"#e0c28a"};
inline const QColor ivory{"#fff4d8"};
inline const QColor muted{"#adc3b8"};
inline const QColor ink{"#0b2b27"};
inline const QString title{"EinStein würfelt nicht!"};

QColor alpha(QColor color, int value);
QColor enamel(Side side);
QFont font(int size, bool bold = false, QString family = "Microsoft YaHei UI");
void label(QPainter& p, QRectF area, const QString& text, const QFont& font, QColor color,
           int alignment = Qt::AlignCenter);
void diamond(QPainter& p, QPointF center, double radius, QColor color);
void sparkle(QPainter& p, QPointF center, double size, QColor color);
void divider(QPainter& p, QPointF center, double width);
void frame(QPainter& p, QRectF box);
void crown(QPainter& p, QPointF center, double size, QColor color);
void die(QPainter& p, QPointF center, double size, int value);
void crest(QPainter& p, QPointF center, double size);
QIcon appIcon();

// 固定纹理只生成一次，所有局面复用同一块石板和同一组棋子图像。
class Art {
public:
    Art();
    void felt(QPainter& p, QRectF area) const;
    void board(QPainter& p, QRectF area) const;
    void piece(QPainter& p, QPointF center, double diameter, Piece piece) const;
    void stillLife(QPainter& p, double entrance) const;

private:
    QImage cloth_;
    QImage table_;
    struct CoinImages {
        QImage full;
        QImage normal;
        QImage mini;
    };
    CoinImages coins_[2][kPieceCount];
};

}  // namespace einstein::gui
