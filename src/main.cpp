// lumen — controls RGB lighting on a Gigabyte motherboard, a Logitech G515, and a Yeti Orb.

#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "battery.h"
#include "cli.h"
#include "lighting.h"
#include "theme.h"
#include "translator.h"

static int openWindow(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("lumen");
    app.setApplicationVersion(LUMEN_VERSION);

    // Matches the window to lumen.desktop, so GNOME Shell (by Wayland app_id)
    // shows the installed icon and name in the dash and the app switcher.
    app.setDesktopFileName("lumen");
    app.setWindowIcon(QIcon::fromTheme("lumen"));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated. Right-to-left languages mirror
    // the window.
    Translator translator;
    app.installTranslator(&translator);
    app.setLayoutDirection(QLocale(translator.language()).textDirection());

    Theme theme;
    Lighting lighting;
    lighting.setLive(true);
    QObject::connect(&theme, &Theme::changed, &lighting, &Lighting::refreshTheme);
    BatteryMonitor batteries;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("lighting", &lighting);
    engine.rootContext()->setContextProperty("batteries", &batteries);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // Say right away when the controller isn't there, rather than on the first change.
    lighting.probe();
    return app.exec();
}

int main(int argc, char *argv[]) {
    if (argc > 1 && QByteArray(argv[1]) == "open")
        return openWindow(argc, argv);

    // Everything else is a command, which needs no display.
    QCoreApplication app(argc, argv);
    app.setApplicationName("lumen");
    QStringList arguments = app.arguments();
    arguments.removeFirst();
    return Cli::run(arguments);
}
