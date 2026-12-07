#include "cli.h"

#include "battery.h"
#include "lighting.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QTextStream>

namespace {

QTextStream &out() {
    static QTextStream stream(stdout);
    return stream;
}

QTextStream &err() {
    static QTextStream stream(stderr);
    return stream;
}

// Runs systemctl --user and says why when it fails.
bool systemctl(const QStringList &arguments, QString *error) {
    QProcess process;
    process.start("systemctl", QStringList{"--user"} + arguments);
    if (!process.waitForFinished(15000) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString reason = QString::fromUtf8(process.readAllStandardError()).trimmed();
        *error = "systemctl failed: " + (reason.isEmpty() ? process.errorString() : reason);
        return false;
    }
    return true;
}

// Turns one of the user services that ship with the package on or off. The
// package may have just been installed, so systemd re-reads its units first.
bool setUserUnit(const QString &unit, bool on, QString *error) {
    return systemctl({"daemon-reload"}, error)
        && systemctl({on ? "enable" : "disable", "--now", unit}, error);
}

QString alertStatePath() {
    const QString base = qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + "/.local/state");
    return base + "/lumen/battery-alerts.json";
}

QString describeBattery(const BatteryInfo &b) {
    if (!b.online || b.capacity < 0)
        return "not connected";
    return QString("%1%, %2").arg(b.capacity).arg(b.status.toLower());
}

QString describe(const Lighting &lighting, const QString &id) {
    const LightState state = lighting.state(id);
    if (!state.on)
        return "off";
    const QString mode = Lighting::effectiveMode(id, state.mode);
    QString line;
    QTextStream s(&line);
    s << mode;
    if (mode != state.mode)
        s << " (for " << state.mode << ")";
    if (Lighting::modeTakesColor(mode))
        s << " " << lighting.baseColor(state) << (state.followTheme ? " (accent)" : "");
    if (Lighting::modeTakesSpeed(mode))
        s << ", speed " << state.speed;
    s << ", brightness " << state.brightness << "%";
    return line;
}

}

QString Cli::usage() {
    return QStringLiteral(
        "Lumen controls RGB lighting: a Gigabyte RGB Fusion 2.0 motherboard strip,\n"
        "a Logitech G515 keyboard, and a Logitech Yeti Orb microphone.\n"
        "\n"
        "Usage: lumen <command> [--device board|keyboard|mic] [options]\n"
        "\n"
        "  open                       Open the window\n"
        "  status                     Show what each device is set to\n"
        "  on | off | toggle          Turn the lights on (as last set) or off\n"
        "  color <hex|name>           Show a static color, e.g. lumen color ff5500\n"
        "  mode <mode> [--speed S]    fixed, pulse, flash, double-flash, color-cycle,\n"
        "                             wave, ripple (devices without one use the nearest)\n"
        "  speed <speed>              slowest, slower, normal, faster, fastest, ludicrous\n"
        "  brightness <0-100>         Dim the lights\n"
        "  accent [on|off]            Follow Ubuntu's accent color (default: on)\n"
        "  apply [--init]             Put the saved state back on the devices\n"
        "  release                    Hand Logitech lighting back to the device firmware\n"
        "  sync on|off                Restore after login and suspend, follow the accent\n"
        "\n"
        "  battery                    Show wireless device batteries (the mouse)\n"
        "  battery check              Notify if a battery is low (run by the alert timer)\n"
        "  battery alerts on|off      Low-battery notifications, checked every 5 minutes\n"
        "\n"
        "Without --device, a command changes every device. --device takes a\n"
        "comma-separated list and can repeat.\n"
        "Options: --json for machine-readable output, --quiet for none.\n");
}

int Cli::checkBatteries(const QString &statePath, bool quiet) {
    QFile file(statePath);
    QJsonObject last;
    if (file.open(QIODevice::ReadOnly))
        last = QJsonDocument::fromJson(file.readAll()).object();
    file.close();

    QJsonObject next;
    for (const BatteryInfo &b : Batteries::read()) {
        QString title, body;
        const int level = Batteries::alertLevel(b, last.value(b.node).toInt(0), &title, &body);
        if (level)
            next.insert(b.node, level);
        if (title.isEmpty())
            continue;
        const QString urgency = level == Batteries::kAlertCritical ? "critical" : "normal";
        QProcess::execute("notify-send", {"--app-name=Lumen", "--icon=input-mouse", "--urgency=" + urgency, title, body});
        if (!quiet)
            out() << title << ": " << body << "\n";
    }
    if (next != last) {
        QDir().mkpath(QFileInfo(statePath).absolutePath());
        QSaveFile save(statePath);
        if (save.open(QIODevice::WriteOnly)) {
            save.write(QJsonDocument(next).toJson(QJsonDocument::Compact));
            save.commit();
        }
    }
    return 0;
}

int Cli::run(const QStringList &arguments, const QString &statePath, const QString &gsettings,
             const QString &liquidctl) {
    QStringList args = arguments;
    const bool json = args.removeAll("--json") > 0;
    const bool quiet = args.removeAll("--quiet") > 0;
    const bool initialize = args.removeAll("--init") > 0;
    const bool ifFollowing = args.removeAll("--if-following") > 0;

    auto takeOption = [&args](const QString &name, QStringList *values) {
        bool present = false;
        for (int i = args.indexOf(name); i >= 0; i = args.indexOf(name)) {
            present = true;
            if (i + 1 < args.size())
                *values << args.value(i + 1);
            args.remove(i, std::min<qsizetype>(2, args.size() - i));
        }
        return present;
    };
    QStringList speedValues, deviceValues;
    const bool speedGiven = takeOption("--speed", &speedValues);
    const bool deviceGiven = takeOption("--device", &deviceValues);
    QString speed = speedValues.value(0);

    const QString command = args.value(0);
    const QString value = args.value(1);
    auto fail = [&](const QString &message) {
        if (json)
            out() << QJsonDocument(QJsonObject{{"ok", false}, {"error", message}}).toJson(QJsonDocument::Compact) << "\n";
        err() << "lumen: " << message << "\n";
        return 1;
    };

    // Checked before anything changes, so a typo never saves half a command.
    if (speedGiven && !Lighting::speeds().contains(speed))
        return fail(QString("\"%1\" isn't a speed. Use one of: %2.").arg(speed, Lighting::speeds().join(", ")));
    QStringList ids;
    for (const QString &value : deviceValues) {
        for (const QString &name : value.split(',', Qt::SkipEmptyParts)) {
            const QString id = Lighting::normalizeDevice(name);
            if (id.isEmpty())
                return fail(QString("\"%1\" isn't a device. Use board, keyboard, or mic.").arg(name));
            if (id == "all")
                ids = Lighting::deviceIds();
            else if (!ids.contains(id))
                ids << id;
        }
    }
    if (deviceGiven && ids.isEmpty())
        return fail("Give a device: board, keyboard, or mic.");
    if (ids.isEmpty())
        ids = Lighting::deviceIds();

    if (command.isEmpty() || command == "help" || command == "--help" || command == "-h") {
        out() << usage();
        return command.isEmpty() ? 1 : 0;
    }
    if (command == "--version" || command == "version") {
        out() << "lumen " LUMEN_VERSION "\n";
        return 0;
    }

    if (command == "sync") {
        if (value != "on" && value != "off")
            return fail("Use `lumen sync on` or `lumen sync off`.");
        QString error;
        if (!setUserUnit("lumen-sync.service", value == "on", &error))
            return fail(error);
        if (json)
            out() << QJsonDocument(QJsonObject{{"ok", true}, {"sync", value == "on"}}).toJson(QJsonDocument::Compact) << "\n";
        else if (!quiet)
            out() << (value == "on" ? "The lights now come back at login and after suspend, and follow the accent color.\n"
                                    : "The lights no longer come back by themselves or follow the accent color.\n");
        return 0;
    }

    if (command == "battery") {
        const QString action = args.value(1), state = args.value(2);
        if (action.isEmpty()) {
            const QList<BatteryInfo> batteries = Batteries::read();
            if (json) {
                QJsonArray list;
                for (const BatteryInfo &b : batteries)
                    list << b.toJson();
                out() << QJsonDocument(QJsonObject{{"ok", true}, {"batteries", list}}).toJson(QJsonDocument::Compact) << "\n";
            } else if (!quiet) {
                if (batteries.isEmpty())
                    out() << "No wireless device reports a battery.\n";
                for (const BatteryInfo &b : batteries)
                    out() << b.displayName() << ": " << describeBattery(b) << "\n";
            }
            return 0;
        }
        if (action == "check")
            return checkBatteries(alertStatePath(), quiet);
        if (action == "alerts") {
            if (state != "on" && state != "off")
                return fail("Use `lumen battery alerts on` or `lumen battery alerts off`.");
            // The timer and its service ship with the package.
            QString error;
            if (!setUserUnit("lumen-battery.timer", state == "on", &error))
                return fail(error);
            if (!quiet)
                out() << (state == "on" ? "Low-battery alerts are on: checked every 5 minutes, at 15% and 5%.\n"
                                        : "Low-battery alerts are off.\n");
            return 0;
        }
        return fail(QString("Unknown battery command \"%1\". Run `lumen help`.").arg(action));
    }

    Lighting lighting(statePath, gsettings, liquidctl);

    // Prints each device's state; "not connected" for the ones that weren't there.
    auto report = [&](const QStringList &missing) {
        if (json) {
            QJsonObject devices;
            for (const QString &id : ids) {
                QJsonObject state = lighting.state(id).toJson();
                state.insert("connected", !missing.contains(id));
                state.insert("effectiveMode", Lighting::effectiveMode(id, lighting.state(id).mode));
                devices.insert(id, state);
            }
            out() << QJsonDocument(QJsonObject{{"ok", true}, {"themeColor", lighting.themeColor()}, {"devices", devices}})
                         .toJson(QJsonDocument::Compact) << "\n";
        } else if (!quiet) {
            for (const QString &id : ids)
                out() << QString("%1:").arg(Lighting::deviceName(id)).leftJustified(13)
                      << (missing.contains(id) ? "not connected" : describe(lighting, id)) << "\n";
        }
    };

    if (command == "status") {
        QStringList missing;
        for (const QString &id : ids)
            if (!lighting.isConnected(id))
                missing << id;
        report(missing);
        return 0;
    }

    if (command == "release") {
        // Only the Logitech devices have firmware lighting to hand back to.
        QStringList released, errors;
        for (const QString &id : deviceGiven ? ids : QStringList{"keyboard", "mic"}) {
            if (!Lighting::isLogitech(id)) {
                if (deviceGiven)
                    errors << QString("%1 has no firmware lighting to hand back.").arg(Lighting::deviceName(id));
                continue;
            }
            if (lighting.release(id))
                released << Lighting::deviceName(id);
            else if (deviceGiven || lighting.isConnected(id))
                errors << Lighting::deviceName(id) + ": " + lighting.deviceError(id);
        }
        if (!errors.isEmpty())
            return fail(errors.join("\n"));
        if (!quiet && !json)
            out() << (released.isEmpty() ? QString("No Logitech device is connected.")
                                         : "Handed back to firmware: " + released.join(", ")) << "\n";
        if (json)
            out() << QJsonDocument(QJsonObject{{"ok", true}, {"released", QJsonArray::fromStringList(released)}})
                         .toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }

    // Changes go to the chosen devices only.
    lighting.setTarget(ids.size() == 1 ? ids.first() : "all");
    auto forEach = [&](auto &&apply) {
        if (ids.size() == 1 || ids == Lighting::deviceIds()) {
            apply();
            return;
        }
        for (const QString &id : ids) {
            lighting.setTarget(id);
            apply();
        }
    };

    if (command == "on") {
        forEach([&] { lighting.setOn(true); });
    } else if (command == "off") {
        forEach([&] { lighting.setOn(false); });
    } else if (command == "toggle") {
        // One answer for all: if anything chosen is lit, turn everything off.
        bool anyOn = false;
        for (const QString &id : ids)
            anyOn = anyOn || lighting.state(id).on;
        forEach([&] { lighting.setOn(!anyOn); });
    } else if (command == "color" || command == "colour") {
        if (Lighting::normalizeColor(value).isEmpty())
            return fail(value.isEmpty() ? "Give a color, like `lumen color ff5500`."
                                        : QString("\"%1\" isn't a color. Use hex, like ff5500, or a name, like teal.").arg(value));
        forEach([&] { lighting.setColor(value); });
    } else if (command == "mode") {
        if (value == "off") {
            forEach([&] { lighting.setOn(false); });
        } else {
            if (Lighting::normalizeMode(value).isEmpty())
                return fail(QString("\"%1\" isn't a mode. Use one of: %2.").arg(value, Lighting::allModes().join(", ")));
            forEach([&] { lighting.setMode(value); });
        }
    } else if (command == "speed") {
        speed = value;
        if (!Lighting::speeds().contains(speed))
            return fail(QString("Give a speed: %1.").arg(Lighting::speeds().join(", ")));
    } else if (command == "brightness") {
        bool number = false;
        const int brightness = QString(value).remove('%').toInt(&number);
        if (!number || brightness < 0 || brightness > 100)
            return fail("Give a brightness from 0 to 100.");
        forEach([&] { lighting.setBrightness(brightness); lighting.setOn(true); });
    } else if (command == "accent" || command == "theme") {
        if (!value.isEmpty() && value != "on" && value != "off")
            return fail("Use `lumen accent on` or `lumen accent off`.");
        forEach([&] {
            lighting.setFollowTheme(value != "off");
            if (value != "off")
                lighting.setOn(true);
        });
    } else if (command == "apply") {
        // `lumen sync` asks for this when the accent changes: only devices that
        // are on and following it with an effect that shows a color change.
        if (ifFollowing) {
            QStringList following;
            for (const QString &id : ids) {
                const LightState s = lighting.state(id);
                if (s.followTheme && s.on && Lighting::modeTakesColor(Lighting::effectiveMode(id, s.mode)))
                    following << id;
            }
            ids = following;
            if (ids.isEmpty())
                return 0;
        }
    } else {
        return fail(QString("Unknown command \"%1\". Run `lumen help`.").arg(command));
    }

    if (!speed.isEmpty())
        forEach([&] { lighting.setSpeed(speed); });

    QStringList missing;
    if (!lighting.applyNow(ids, initialize, &missing)) {
        QStringList errors;
        for (const QString &id : ids)
            if (!lighting.deviceError(id).isEmpty())
                errors << Lighting::deviceName(id) + ": " + lighting.deviceError(id);
        return fail(errors.join("\n"));
    }
    // Asking for one device by name that isn't there is worth failing on.
    if (deviceGiven && missing.size() == ids.size())
        return fail(QString("%1 isn't connected.").arg(Lighting::deviceName(missing.first())));
    report(missing);
    return 0;
}
