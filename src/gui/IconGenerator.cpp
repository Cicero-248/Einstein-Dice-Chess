// 构建时将窗口图标写成多尺寸 ICO，供 Windows 资源编译器嵌入 exe。
#include "Art.h"

#include <QBuffer>
#include <QApplication>
#include <QDataStream>
#include <QFile>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const auto icon = einstein::gui::appIcon();
    const auto sizes = icon.availableSizes();
    QFile file(app.arguments().at(1));
    if (!file.open(QIODevice::WriteOnly)) return 1;
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    out << quint16(0) << quint16(1) << quint16(sizes.size());
    quint32 offset = 6 + 16 * quint32(sizes.size());
    QByteArray images;
    for (QSize size : sizes) {
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (!icon.pixmap(size).save(&buffer, "PNG")) return 1;
        out << quint8(size.width()) << quint8(size.height()) << quint16(0)
            << quint16(1) << quint16(32) << quint32(png.size()) << offset;
        images += png;
        offset += quint32(png.size());
    }
    return file.write(images) == images.size() && file.flush() ? 0 : 1;
}
