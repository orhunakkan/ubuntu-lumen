#include "theme.h"

#include <QStandardPaths>

namespace {

// Yaru's selection color for each accent, the hue Ubuntu shows it in.
struct Accent {
    const char *name;
    const char *color;
};
constexpr Accent kAccents[] = {
    {"red", "#da3450"},    {"orange", "#e95420"}, {"yellow", "#a86800"}, {"green", "#4b8501"},
    {"teal", "#308280"},   {"blue", "#0073e5"},   {"purple", "#7764d8"}, {"pink", "#b34cb3"},
    {"brown", "#927050"},  {"slate", "#657b69"},
};
constexpr const char *kDefaultAccent = "#e95420";

const char *kSchema = "org.gnome.desktop.interface";
const char *kKey = "accent-color";

}

Theme::Theme(const QString &gsettings, QObject *parent)
    : QObject(parent),
      m_gsettings(gsettings.isEmpty() ? findGsettings() : gsettings),
      m_accent(readAccent(m_gsettings)) {
    if (m_gsettings.isEmpty())
        return;
    // gsettings prints "accent-color: 'teal'" each time the accent changes.
    connect(&m_monitor, &QProcess::readyReadStandardOutput, this, [this] {
        while (m_monitor.canReadLine()) {
            const QString line = QString::fromUtf8(m_monitor.readLine()).trimmed();
            if (line.startsWith(QLatin1String(kKey)))
                reload(line.section(':', 1));
        }
    });
    m_monitor.start(m_gsettings, {"monitor", kSchema, kKey});
}

Theme::~Theme() {
    if (m_monitor.state() != QProcess::NotRunning) {
        m_monitor.kill();
        m_monitor.waitForFinished(1000);
    }
}

QString Theme::findGsettings() {
    return QStandardPaths::findExecutable("gsettings");
}

QStringList Theme::accentNames() {
    QStringList names;
    for (const Accent &a : kAccents)
        names << a.name;
    return names;
}

QStringList Theme::accentPalette() {
    QStringList colors;
    for (const Accent &a : kAccents)
        colors << a.color;
    return colors;
}

QString Theme::accentColor(const QString &name) {
    QString bare = name.trimmed();
    bare.remove('\'');
    for (const Accent &a : kAccents)
        if (bare == QLatin1String(a.name))
            return a.color;
    return kDefaultAccent;
}

QString Theme::readAccent(const QString &gsettings) {
    const QString program = gsettings.isEmpty() ? findGsettings() : gsettings;
    if (program.isEmpty())
        return kDefaultAccent;
    QProcess process;
    process.start(program, {"get", kSchema, kKey});
    if (!process.waitForFinished(3000) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return kDefaultAccent;
    return accentColor(QString::fromUtf8(process.readAllStandardOutput()));
}

void Theme::reload(const QString &name) {
    const QString accent = accentColor(name);
    if (accent != m_accent) {
        m_accent = accent;
        emit changed();
    }
}
