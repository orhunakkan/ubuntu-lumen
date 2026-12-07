#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>

// Follows Ubuntu's accent color, picked under Settings > Appearance and kept
// in GSettings as org.gnome.desktop.interface accent-color. The window takes
// its accent from it, the palette offers every accent Ubuntu has, and lights
// that follow the theme show it.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground CONSTANT)
    Q_PROPERTY(int radius READ radius CONSTANT)
    Q_PROPERTY(QStringList palette READ palette CONSTANT)

public:
    // gsettings is the program to ask; empty finds it on PATH. Tests pass a fake.
    explicit Theme(const QString &gsettings = {}, QObject *parent = nullptr);
    ~Theme() override;

    QString accent() const { return m_accent; }
    // Yaru writes white on every accent.
    QString accentForeground() const { return "white"; }
    // Matches the rounded corners of Ubuntu's windows and controls.
    int radius() const { return 8; }
    QStringList palette() const { return accentPalette(); }

    // Ubuntu's accents, in hue order, as Yaru draws them.
    static QStringList accentNames();
    static QStringList accentPalette();
    // "blue" or "'blue'" (as gsettings prints it) to its color; anything
    // else is Ubuntu's default, orange.
    static QString accentColor(const QString &name);
    // Asks gsettings for the current accent. Without GNOME, it's orange.
    static QString readAccent(const QString &gsettings = {});
    static QString findGsettings();

signals:
    void changed();

private:
    void reload(const QString &name);

    QString m_gsettings;
    QString m_accent;
    QProcess m_monitor;
};
