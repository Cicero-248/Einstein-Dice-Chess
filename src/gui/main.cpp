#include "Gui.h"

#include <QApplication>
#include <QScreen>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("EinStein");
    app.setWindowIcon(einstein::gui::appIcon());
    einstein::Game game;
    einstein::gui::Gui window(game);
    const auto desktop = app.primaryScreen()->availableGeometry();
    window.resize(QSize(1200, 800).scaled(desktop.size() * 0.88, Qt::KeepAspectRatio)
                      .boundedTo(QSize(1320, 880)));
    window.show();
    return app.exec();
}
