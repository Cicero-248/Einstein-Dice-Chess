#include "Gui.h"

#include <QPainterPath>
#include <cmath>
#include <random>

namespace einstein::gui {
namespace {

// 材质使用独立的固定种子，绝不消费 Game 的随机数。
QImage cloth() {
    QImage image(384, 384, QImage::Format_RGB32);
    std::mt19937 random(1234);
    for (int y = 0; y < image.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const int v = int(random() % 19) - 9 + ((x+y)%3 == 0 ? 3 : 0);
            line[x] = qRgb(15+v, 56+v, 49+v);
        }
    }
    return image;
}

// 用平滑插值把小块随机数变成连续的石纹，再叠加越来越细的纹理。
class Veins {
public:
    Veins() {
        std::mt19937 random(875);
        for (auto& row : values_) {
            for (double& v : row) v = (random()%2001)/1000.0-1;
        }
    }

    double sample(double x, double y) const {
        const int i = int(x) % 64;
        const int j = int(y) % 64;
        const int nextX = (i+1)%64;
        const int nextY = (j+1)%64;
        double u = x-int(x);
        double v = y-int(y);
        u *= u*(3-2*u);
        v *= v*(3-2*v);
        const double a = values_[j][i]*(1-u) + values_[j][nextX]*u;
        const double b = values_[nextY][i]*(1-u) + values_[nextY][nextX]*u;
        return a*(1-v) + b*v;
    }

    double noise(double x, double y) const {
        double sum = 0;
        double strength = 1;
        for (int i = 0; i < 7; ++i) {
            sum += sample(x, y)*strength;
            strength *= 0.51;
            x *= 2.06;
            y *= 2.06;
        }
        return sum;
    }

private:
    double values_[64][64];
};

QImage marble() {
    QImage stone(900, 900, QImage::Format_RGB32);
    Veins pattern;
    for (int y = 0; y < stone.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(stone.scanLine(y));
        for (int x = 0; x < stone.width(); ++x) {
            const double a = x/156.0;
            const double b = y/171.0;
            const double cloud = pattern.noise(a, b);
            const double warp = pattern.noise(9+a*1.6, 2+b*1.2);
            const double vein = std::abs(std::sin(a*3.3+b*2.2 + warp*1.8+cloud));
            const double lineLight = 1/(1+vein*vein*500);
            const int shade = int(11*cloud + 6*warp - 33*lineLight - 10/(1+vein*vein*25));
            const bool pale = (x/180+y/180)%2 == 0;
            QColor base = pale ? QColor("#f5ecd7") : QColor("#bac6bc");
            line[x] = qRgb(std::min(255, base.red()+shade), std::min(255, base.green()+shade),
                           std::min(255, base.blue()+shade));
        }
    }
    return stone;
}

QLinearGradient brass(QPointF a, QPointF b) {
    QLinearGradient g(a,b);
    g.setColorAt(0, QColor("#84521f"));
    g.setColorAt(0.15, QColor("#fff4bd"));
    g.setColorAt(0.42, QColor("#ac7332"));
    g.setColorAt(0.66, QColor("#f4d695"));
    g.setColorAt(0.85, QColor("#fff3c3"));
    g.setColorAt(1, QColor("#845421"));
    return g;
}

// 在固定大小的透明画布上依次画投影、厚度、黄铜边、珐琅面和压印数字。
QImage coin(Piece piece) {
    QImage image(328, 328, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(164,164);
    p.scale(2.5,2.5);
    p.setPen(Qt::NoPen);
    for (int i=10; i>=0; --i) {
        p.setBrush(QColor(16,10,4,16));
        p.drawEllipse(QPointF(1.5,6), 48+i,48+i);
    }
    const bool red = piece.side == Side::Red;
    const QColor mid = red ? QColor("#b11725") : QColor("#15498c");
    const QColor dark = red ? QColor("#490c12") : QColor("#061b47");
    const QColor bright = red ? QColor("#fc6050") : QColor("#468df4");
    const auto disk = [&](double radius, const QBrush& brush, double y = -2) {
        p.setBrush(brush);
        p.drawEllipse(QPointF(0,y), radius,radius);
    };
    disk(49.6, QColor("#49280e"), 2.9);
    disk(49.6, brass({-50,0},{50,0}), 1.8);
    disk(49.8, dark, 0);
    disk(50, brass({-30,-40},{30,45}));
    disk(47.6, dark);
    QLinearGradient rim(-5,-49,13,46);
    rim.setColorAt(0, QColor("#fff5db"));
    rim.setColorAt(0.08, bright);
    rim.setColorAt(0.35, mid);
    rim.setColorAt(0.89, dark);
    rim.setColorAt(1, bright);
    disk(46.8, rim);
    disk(41.1, brass({-5,40},{4,-45}));
    disk(39.6, dark);
    QRadialGradient face(-13,-22,68);
    face.setColorAt(0, bright);
    face.setColorAt(0.52, mid);
    face.setColorAt(1, dark);
    disk(38.5, face);
    QPainterPath spec;
    spec.moveTo(-36,-9);
    spec.cubicTo(-28,-42,15,-50,34,-17);
    spec.cubicTo(11,-29,-14,-14,-36,-9);
    QLinearGradient shine(0,-40,0,-9);
    shine.setColorAt(0, QColor(255,255,246,103));
    shine.setColorAt(1, QColor(255,255,250,0));
    p.fillPath(spec, shine);
    QPainterPath numeral;
    numeral.addText(0,0,font(69,true,"Times New Roman"),QString::number(piece.number));
    numeral.translate(QPointF(0,-1)-numeral.boundingRect().center());
    p.fillPath(numeral.translated(1.1,2), dark);
    p.fillPath(numeral.translated(0,-0.8), QColor("#fffcdf"));
    QLinearGradient edge(0,-23,0,21);
    edge.setColorAt(0, QColor("#fffdf4"));
    edge.setColorAt(0.75, QColor("#fff4d9"));
    edge.setColorAt(1, QColor("#e8cb99"));
    p.fillPath(numeral,edge);
    return image;
}

QImage gameTable(const QImage& stone) {
    QImage image(1296,1296,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.scale(2,2);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto border = [&](int inset, int round, const QBrush& brush) {
        p.setPen(Qt::NoPen);
        p.setBrush(brush);
        p.drawRoundedRect(QRectF(inset,inset,648-2*inset,648-2*inset),round,round);
    };
    border(0,14,brass({0,0},{628,648}));
    border(4,10,QColor("#443724"));
    border(6,9,brass({490,640},{80,0}));
    QLinearGradient jade(0,0,110,640);
    jade.setColorAt(0,QColor("#254b41"));
    jade.setColorAt(0.5,QColor("#13372f"));
    jade.setColorAt(1,QColor("#0a2924"));
    border(7,8,jade);
    border(29,3,brass({46,180},{650,460}));
    border(32,1,QColor("#3b3325"));
    p.drawImage(QRectF(34,34,580,580),stone);
    for (int i=0; i<kBoardSize; ++i) {
        const int c = 92+116*i;
        for (int edge : {18,630}) {
            for (QPointF point : {QPointF(edge,c), QPointF(c,edge)}) {
                label(p,QRectF(point-QPointF(12,12),QSizeF(24,24)),
                      QString::number(i+1),font(17,true,"Georgia"),gold);
            }
        }
        for (int j=0; j<kBoardSize; ++j) {
            const QRectF cell(34+116*i,34+116*j,116,116);
            p.setPen(QPen(QColor(55,38,13,110),1));
            p.drawLine(cell.bottomLeft(),cell.bottomRight());
            p.drawLine(cell.topRight(),cell.bottomRight());
            p.setPen(QPen(QColor(255,255,240,140),1));
            p.drawLine(cell.topLeft()+QPointF(1,1),cell.bottomLeft()+QPointF(1,-1));
            p.drawLine(cell.topLeft()+QPointF(1,1),cell.topRight()+QPointF(-1,1));
        }
    }
    for (int x : {18,630}) {
        for (int y : {18,630}) {
            sparkle(p,{double(x),double(y)},7,gold);
        }
    }
    return image;
}
}  // namespace

Art::Art() : cloth_(cloth()), table_(gameTable(marble())) {
    for (int side : {0,1}) {
        for (int i=0; i<kPieceCount; ++i) {
            auto& images = coins_[side][i];
            images.full = coin({side ? Side::Blue : Side::Red,i+1});
            images.normal = images.full.scaledToWidth(150, Qt::SmoothTransformation);
            images.mini = images.full.scaledToWidth(64, Qt::SmoothTransformation);
        }
    }
}

void Art::felt(QPainter& p, QRectF area) const {
    p.fillRect(area, QBrush(cloth_));
    QRadialGradient g(500,210,820);
    g.setColorAt(0, QColor(32,133,107,75));
    g.setColorAt(0.52, QColor(2,28,24,45));
    g.setColorAt(1, QColor(2,12,14,202));
    p.fillRect(area,g);
}

void Art::board(QPainter& p, QRectF area) const {
    p.setPen(Qt::NoPen);
    for (int i=22; i>0; i-=2) {
        p.setBrush(QColor(0,4,4,14));
        p.drawRoundedRect(area.adjusted(-i,-i,i,i).translated(2,10),14+i,14+i);
    }
    p.drawImage(area,table_);
}

void Art::piece(QPainter& p, QPointF center, double diameter, Piece pc) const {
    const double edge = diameter * 1.312;
    const auto& images = coins_[pc.side == Side::Red ? 0 : 1][pc.number-1];
    const double pixels = edge * p.deviceTransform().m11();
    const auto& image = pixels < 78 ? images.mini : (pixels < 176 ? images.normal : images.full);
    p.drawImage(QRectF(center-QPointF(edge/2,edge/2),QSizeF(edge,edge)),image);
}

void Art::stillLife(QPainter& p, double entrance) const {
    for (int sign : {-1,1}) {
        p.save();
        p.translate(600+sign*(353+entrance*260),400+sign*42);
        p.rotate(-23+entrance*8);
        const bool red = sign == -1;
        const double edge = 930;
        const double corner = red ? -edge : 0;
        board(p,{corner,corner,edge,edge});
        const Side side = red ? Side::Red : Side::Blue;
        piece(p,QPointF(132,132)*sign,137,{side,red ? 3 : 5});
        piece(p,QPointF(299,132)*sign,137,{side,red ? 6 : 1});
        piece(p,QPointF(132,299)*sign,137,{side,red ? 1 : 4});
        piece(p,QPointF(299,299)*sign,137,{side,red ? 4 : 2});
        p.restore();
    }
    p.save();
    p.translate(168-entrance*190,652);
    p.rotate(14);
    piece(p,{0,0},148,{Side::Red,5});
    p.restore();
    p.save();
    p.translate(974+entrance*360,162);
    p.rotate(17);
    piece(p,{0,0},150,{Side::Blue,2});
    p.restore();
    p.save();
    p.translate(278-entrance*390,566);
    p.rotate(-16+entrance*56);
    die(p,{0,0},90,5);
    p.restore();
}

}  // namespace einstein::gui
