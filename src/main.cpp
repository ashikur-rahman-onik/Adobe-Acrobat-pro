#include "main_window.h"
#include <QApplication>

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("AcrobatX PDF Studio");
    app.setOrganizationName("AcrobatX");

    MainWindow w;
    w.show();
    QStringList files;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) files << args[i];   // double-click / "Open with" passes the path
    if (!files.isEmpty()) w.openFiles(files);
    return app.exec();
}
