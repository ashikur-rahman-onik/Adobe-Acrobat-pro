#include "main_window.h"
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

// Single-instance: a second launch (e.g. double-clicking another PDF) hands its file(s) to the
// running window, which opens them as new tabs instead of starting another window.
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("AcrobatX PDF Studio");
    app.setOrganizationName("AcrobatX");

    QStringList files;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i)
        if (!args[i].startsWith('-')) files << QFileInfo(args[i]).absoluteFilePath();

    const QString key = QStringLiteral("AcrobatXPDFStudio-instance-") + qEnvironmentVariable("USERNAME");
    {
        QLocalSocket sock;
        sock.connectToServer(key);
        if (sock.waitForConnected(300)) {
#ifdef Q_OS_WIN
            AllowSetForegroundWindow(ASFW_ANY);
#endif
            QByteArray msg = files.join('\n').toUtf8();
            if (msg.isEmpty()) msg = "ACTIVATE";
            sock.write(msg);
            sock.waitForBytesWritten(1000);
            sock.disconnectFromServer();
            return 0;
        }
    }

    MainWindow w;
    QLocalServer server;
    QLocalServer::removeServer(key);
    server.listen(key);
    QObject::connect(&server, &QLocalServer::newConnection, &w, [&] {
        while (QLocalSocket* s = server.nextPendingConnection()) {
            s->waitForReadyRead(500);
            const QString text = QString::fromUtf8(s->readAll());
            s->deleteLater();
            if (text != "ACTIVATE" && !text.isEmpty()) w.openFiles(text.split('\n', Qt::SkipEmptyParts));
            w.bringToFront();
        }
    });

    w.show();
    if (!files.isEmpty()) w.openFiles(files);
    return app.exec();
}
