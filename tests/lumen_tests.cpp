#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "battery.h"
#include "cli.h"
#include "hidpp.h"
#include "lighting.h"
#include "theme.h"
#include "translator.h"

class LumenTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // No test may reach the real keyboard or microphone.
        QVERIFY(m_noDevices.isValid());
        qputenv("LUMEN_HIDRAW_ROOT", m_noDevices.path().toUtf8());
        qputenv("LUMEN_POWER_SUPPLY_ROOT", m_noDevices.path().toUtf8());
    }

    void brightnessScalesTheColor()
    {
        QCOMPARE(Lighting::scaled("#ff8000", 100), QString("ff8000"));
        QCOMPARE(Lighting::scaled("#ff8000", 50), QString("804000"));
        QCOMPARE(Lighting::scaled("#ff8000", 0), QString("000000"));
        QCOMPARE(Lighting::scaled("#ff8000", 140), QString("ff8000"));
    }

    void namesAreForgiving()
    {
        QCOMPARE(Lighting::normalizeMode("static"), QString("fixed"));
        QCOMPARE(Lighting::normalizeMode("Color Cycle"), QString("color-cycle"));
        QCOMPARE(Lighting::normalizeMode("breathing"), QString("pulse"));
        QVERIFY(Lighting::normalizeMode("disco").isEmpty());
        QCOMPARE(Lighting::normalizeColor("FF5500"), QString("#ff5500"));
        QCOMPARE(Lighting::normalizeColor("red"), QString("#ff0000"));
        QVERIFY(Lighting::normalizeColor("nope").isEmpty());
        QCOMPARE(Lighting::normalizeDevice("kb"), QString("keyboard"));
        QCOMPARE(Lighting::normalizeDevice("Microphone"), QString("mic"));
        QCOMPARE(Lighting::normalizeDevice("strip"), QString("board"));
        QVERIFY(Lighting::normalizeDevice("mouse").isEmpty());
    }

    void devicesFallBackToTheNearestEffect()
    {
        QCOMPARE(Lighting::effectiveMode("board", "flash"), QString("flash"));
        QCOMPARE(Lighting::effectiveMode("keyboard", "flash"), QString("pulse"));
        QCOMPARE(Lighting::effectiveMode("mic", "double-flash"), QString("pulse"));
        QCOMPARE(Lighting::effectiveMode("board", "wave"), QString("color-cycle"));
        QCOMPARE(Lighting::effectiveMode("mic", "ripple"), QString("fixed"));
        QCOMPARE(Lighting::effectiveMode("keyboard", "ripple"), QString("ripple"));
    }

    void accentNamesBecomeYaruColors()
    {
        QCOMPARE(Theme::accentColor("teal"), QString("#308280"));
        // As gsettings prints it.
        QCOMPARE(Theme::accentColor("'blue'\n"), QString("#0073e5"));
        // Unknown, or no GNOME at all: Ubuntu's orange.
        QCOMPARE(Theme::accentColor("chartreuse"), QString("#e95420"));
        QCOMPARE(Theme::accentColor(""), QString("#e95420"));
        QCOMPARE(Theme::accentNames().size(), 10);
        QCOMPARE(Theme::accentPalette().size(), 10);
        for (const QString &name : Theme::accentNames())
            QVERIFY(Theme::accentPalette().contains(Theme::accentColor(name)));
    }

    void boardArgumentsDescribeEachMode()
    {
        Fixture f;
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        lighting.setTarget("board");
        auto args = [&] { return lighting.boardArguments(lighting.state("board")).mid(4); };
        QCOMPARE(args(), QStringList({"color", "fixed", "0073e5"}));
        lighting.setMode("pulse");
        lighting.setSpeed("fastest");
        QCOMPARE(args(), QStringList({"color", "pulse", "0073e5", "--speed", "fastest"}));
        lighting.setMode("color-cycle");
        QCOMPARE(args(), QStringList({"color", "color-cycle", "--speed", "fastest"}));
        lighting.setMode("ripple");
        QCOMPARE(args(), QStringList({"color", "fixed", "0073e5"}));
        lighting.setOn(false);
        QCOMPARE(args(), QStringList({"color", "off"}));
    }

    void eachDeviceKeepsItsOwnState()
    {
        Fixture f;
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        lighting.setTarget("keyboard");
        lighting.setMode("wave");
        lighting.setTarget("mic");
        lighting.setOn(false);
        QCOMPARE(lighting.state("keyboard").mode, QString("wave"));
        QCOMPARE(lighting.state("board").mode, QString("fixed"));
        QVERIFY(lighting.state("board").on);
        QVERIFY(!lighting.state("mic").on);

        // "All" changes every device at once.
        lighting.setTarget("all");
        lighting.setColor("#abcdef");
        for (const QString &id : Lighting::deviceIds()) {
            QCOMPARE(lighting.state(id).color, QString("#abcdef"));
            QVERIFY(lighting.state(id).on);
        }
        QCOMPARE(lighting.state("keyboard").mode, QString("fixed"));

        Lighting reopened(f.state(), f.gsettings(), f.liquidctl());
        QCOMPARE(reopened.state("mic").color, QString("#abcdef"));
    }

    void theFirstVersionsStateCarriesOver()
    {
        Fixture f;
        QDir().mkpath(QFileInfo(f.state()).absolutePath());
        write(f.state(), "{\"on\": false, \"mode\": \"pulse\", \"color\": \"#ff5500\", \"followTheme\": false}");
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        for (const QString &id : Lighting::deviceIds()) {
            QVERIFY(!lighting.state(id).on);
            QCOMPARE(lighting.state(id).mode, QString("pulse"));
            QCOMPARE(lighting.state(id).color, QString("#ff5500"));
        }
    }

    void pickingAColorStopsFollowingTheTheme()
    {
        Fixture f;
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        QVERIFY(lighting.followTheme());
        QCOMPARE(lighting.baseColor(), QString("#0073e5"));
        lighting.setMode("color-cycle");
        lighting.setColor("#abcdef");
        QVERIFY(!lighting.followTheme());
        QCOMPARE(lighting.baseColor(), QString("#abcdef"));
        QCOMPARE(lighting.mode(), QString("fixed"));
        lighting.setFollowTheme(true);
        QCOMPARE(lighting.baseColor(), QString("#0073e5"));
        QCOMPARE(lighting.color(), QString("#abcdef"));
    }

    void applyRunsLiquidctl()
    {
        Fixture f;
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        QVERIFY(lighting.applyNow({"board"}));
        QCOMPARE(f.calls(), QStringList({"--match RGB Fusion set sync color fixed 0073e5"}));
    }

    void applyInitializesWhenAsked()
    {
        Fixture f;
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        QVERIFY(lighting.applyNow({"board"}, true));
        QCOMPARE(f.calls().value(0), QString("--match RGB Fusion initialize"));
        QCOMPARE(f.calls().size(), 2);
    }

    void aFailedWriteIsRetriedAfterInitializing()
    {
        Fixture f;
        f.failNextSet("ERROR: device not initialized");
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        QVERIFY(lighting.applyNow({"board"}));
        QCOMPARE(f.calls().size(), 3);
        QCOMPARE(f.calls().value(1), QString("--match RGB Fusion initialize"));
    }

    void missingDevicesAreSkippedNotFailed()
    {
        Fixture f;
        f.noDevice();
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        QStringList missing;
        QVERIFY(lighting.applyNow(Lighting::deviceIds(), false, &missing));
        QCOMPARE(missing, Lighting::deviceIds());
        // No point initializing a controller that isn't there.
        QCOMPARE(f.calls().size(), 1);
    }

    void aMissingLiquidctlIsReported()
    {
        Fixture f;
        Lighting lighting(f.state(), f.gsettings(), f.dir.path() + "/no-such-liquidctl");
        QVERIFY(!lighting.applyNow({"board"}));
        QVERIFY(!lighting.deviceError("board").isEmpty());
    }

    void liveChangesCoalesce()
    {
        Fixture f;
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        lighting.setTarget("board");
        lighting.setLive(true);
        for (int i = 0; i < 40; ++i)
            lighting.setColor(QColor::fromHsv(i * 9, 255, 255).name());
        const QString last = Lighting::scaled(QColor::fromHsv(39 * 9, 255, 255).name(), 100);
        QTRY_VERIFY(f.calls().value(f.calls().size() - 1).endsWith(last));
        QVERIFY(f.calls().size() < 10);
    }

    void probeFindsTheController()
    {
        Fixture f;
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        lighting.probe();
        auto boardFound = [&] { return lighting.devices().value(0).toMap().value("found").toBool(); };
        QTRY_VERIFY(boardFound());
        QVERIFY(!lighting.devices().value(1).toMap().value("found").toBool());
    }

    void hidppInterfacesAreFoundByDescriptor()
    {
        // The G515's HID++ interface: vendor page 0xFF00 with reports 0x10 and 0x11.
        const QByteArray keyboard = QByteArray::fromHex("0600ff0901a1018510750895061500 26ff0009018100090191008511950809018100090191 00c0");
        // Its boot keyboard interface: no vendor page.
        const QByteArray boot = QByteArray::fromHex("05010906a101050719e029e71500250175019508810295017508810195057501050819012905910295017503910195067508150026ff00050719002aff008100c0");
        QVERIFY(HidppLight::isHidppDescriptor(keyboard));
        QVERIFY(!HidppLight::isHidppDescriptor(boot));

        QTemporaryDir sys;
        auto device = [&](const QString &node, const QString &name, const QByteArray &descriptor) {
            QDir(sys.path()).mkpath(node + "/device");
            write(sys.path() + "/" + node + "/device/uevent", ("HID_ID=0003:0000046D:0000C363\nHID_NAME=" + name + "\n").toUtf8());
            write(sys.path() + "/" + node + "/device/report_descriptor", descriptor);
        };
        device("hidraw9", "Logitech G515 RAPID TKL", boot);
        device("hidraw11", "Logitech G515 RAPID TKL", keyboard);
        QCOMPARE(HidppLight::find("G515", sys.path()), QString("/dev/hidraw11"));
        QVERIFY(HidppLight::find("Yeti Orb", sys.path()).isEmpty());
    }

    void effectParametersFollowEachLayout()
    {
        const QColor c(0x12, 0x34, 0x56);
        QCOMPARE(HidppLight::effectParameters(HidppLight::Static, c, 0, 100).toHex(), QByteArray("12345600000000000000"));
        // Breathe: color, period (big endian) at 3, intensity at 6.
        QCOMPARE(HidppLight::effectParameters(HidppLight::Breathe, c, 4000, 100).toHex(), QByteArray("1234560fa00064000000"));
        // The microphone's cycle: period at 5, intensity at 7.
        QCOMPARE(HidppLight::effectParameters(HidppLight::Cycle, c, 12000, 40).toHex(), QByteArray("00000000002ee0280000"));
        // The keyboard's cycle: full saturation at 1, period at 6, intensity at 8.
        QCOMPARE(HidppLight::effectParameters(HidppLight::CycleSaturated, c, 12000, 100).toHex(), QByteArray("00ff000000002ee06400"));
        QCOMPARE(HidppLight::effectParameters(HidppLight::Disabled, c, 0, 0).toHex(), QByteArray("00000000000000000000"));
    }

    void speedsBecomePeriods()
    {
        QCOMPARE(Lighting::periodMs("pulse", "normal"), 4000);
        QVERIFY(Lighting::periodMs("pulse", "slowest") > Lighting::periodMs("pulse", "ludicrous"));
        QVERIFY(Lighting::periodMs("color-cycle", "slower") > Lighting::periodMs("color-cycle", "faster"));
    }

    void cliRejectsBadInputWithoutSavingAnything()
    {
        Fixture f;
        QCOMPARE(Cli::run({"mode", "pulse", "--speed", "fast"}, f.state(), f.gsettings(), f.liquidctl()), 1);
        QCOMPARE(Cli::run({"on", "--device", "mouse"}, f.state(), f.gsettings(), f.liquidctl()), 1);
        QVERIFY(!QFileInfo::exists(f.state()));
        QVERIFY(f.calls().isEmpty());
    }

    void cliOffAndOn()
    {
        Fixture f;
        QCOMPARE(Cli::run({"color", "ff5500", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 0);
        QCOMPARE(Cli::run({"off", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 0);
        QCOMPARE(Cli::run({"on", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 0);
        QCOMPARE(f.calls().mid(1), QStringList({"--match RGB Fusion set sync color off",
                                                 "--match RGB Fusion set sync color fixed ff5500"}));
    }

    void cliChangesOnlyTheChosenDevice()
    {
        Fixture f;
        QCOMPARE(Cli::run({"mode", "pulse", "--device", "keyboard", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 1);
        // The keyboard isn't plugged in here, so naming it alone fails, but its state is saved.
        Lighting lighting(f.state(), f.gsettings(), f.liquidctl());
        QCOMPARE(lighting.state("keyboard").mode, QString("pulse"));
        QCOMPARE(lighting.state("board").mode, QString("fixed"));
        QVERIFY(f.calls().isEmpty());

        QCOMPARE(Cli::run({"off", "--device", "board", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 0);
        QCOMPARE(f.calls(), QStringList({"--match RGB Fusion set sync color off"}));
    }

    void anAccentChangeOnlyChangesFollowingDevices()
    {
        Fixture f;
        QCOMPARE(Cli::run({"color", "ff5500", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 0);
        QCOMPARE(Cli::run({"apply", "--if-following", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 0);
        QCOMPARE(f.calls().size(), 1);

        QCOMPARE(Cli::run({"accent", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 0);
        f.setAccent("teal");
        QCOMPARE(Cli::run({"apply", "--if-following", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 0);
        QVERIFY(f.calls().last().endsWith("fixed 308280"));

        // Lights that are off stay off when the accent changes.
        QCOMPARE(Cli::run({"off", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 0);
        const int before = f.calls().size();
        QCOMPARE(Cli::run({"apply", "--if-following", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 0);
        QCOMPARE(f.calls().size(), before);
    }

    void batteriesAreReadFromTheKernel()
    {
        QTemporaryDir sys;
        powerSupply(sys.path(), "hidpp_battery_0", "PRO X 2", "Logitech", "Device", "54", "Discharging", "1");
        powerSupply(sys.path(), "hidpp_battery_1", "G915", "Logitech", "Device", "80", "Discharging", "0");
        // A laptop's own battery belongs to GNOME, not Lumen.
        powerSupply(sys.path(), "BAT0", "Laptop", "", "System", "90", "Charging", "");
        const QList<BatteryInfo> batteries = Batteries::read(sys.path());
        QCOMPARE(batteries.size(), 2);
        QCOMPARE(batteries[0].displayName(), QString("Logitech PRO X 2"));
        QCOMPARE(batteries[0].capacity, 54);
        QVERIFY(batteries[0].online);
        QVERIFY(!batteries[1].online);
    }

    void alertsFireOncePerDropAndResetOnCharge()
    {
        BatteryInfo mouse;
        mouse.name = "PRO X 2";
        mouse.status = "Discharging";
        mouse.online = true;
        QString title, body;
        auto check = [&](int capacity, int last) {
            title.clear();
            mouse.capacity = capacity;
            return Batteries::alertLevel(mouse, last, &title, &body);
        };
        QCOMPARE(check(50, 0), 0);
        QVERIFY(title.isEmpty());
        QCOMPARE(check(15, 0), int(Batteries::kAlert));
        QVERIFY(title.contains("low"));
        QVERIFY(body.contains("15%"));
        QCOMPARE(check(12, Batteries::kAlert), int(Batteries::kAlert));
        QVERIFY(title.isEmpty());
        QCOMPARE(check(5, Batteries::kAlert), int(Batteries::kAlertCritical));
        QVERIFY(title.contains("critical"));
        QCOMPARE(check(3, Batteries::kAlertCritical), int(Batteries::kAlertCritical));
        QVERIFY(title.isEmpty());
        mouse.status = "Charging";
        QCOMPARE(check(4, Batteries::kAlertCritical), 0);
        QVERIFY(title.isEmpty());
    }

    void checkNotifiesOnceThroughNotifySend()
    {
        QTemporaryDir dir;
        powerSupply(dir.path() + "/sys", "hidpp_battery_0", "PRO X 2", "Logitech", "Device", "12", "Discharging", "1");
        QDir(dir.path()).mkpath("bin");
        write(dir.path() + "/bin/notify-send", ("#!/bin/sh\necho \"$*\" >> '" + dir.path() + "/notified'\n").toUtf8());
        QFile::setPermissions(dir.path() + "/bin/notify-send", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", dir.path().toUtf8() + "/bin:" + path);
        qputenv("LUMEN_POWER_SUPPLY_ROOT", (dir.path() + "/sys").toUtf8());

        QCOMPARE(Cli::checkBatteries(dir.path() + "/state/alerts.json", true), 0);
        QCOMPARE(Cli::checkBatteries(dir.path() + "/state/alerts.json", true), 0);

        qputenv("PATH", path);
        qputenv("LUMEN_POWER_SUPPLY_ROOT", m_noDevices.path().toUtf8());
        const QStringList notified = QString::fromUtf8(readAll(dir.path() + "/notified")).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(notified.size(), 1);
        QVERIFY(notified.first().contains("PRO X 2 battery low"));
    }

    void syncTakesOnOrOff()
    {
        // Checked before systemctl runs, so this never touches the session.
        Fixture f;
        QCOMPARE(Cli::run({"sync", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 1);
        QCOMPARE(Cli::run({"sync", "maybe", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 1);
        QCOMPARE(Cli::run({"battery", "alerts", "--quiet"}, f.state(), f.gsettings(), f.liquidctl()), 1);
    }

    void themeFallsBackWithoutGnome()
    {
        QTemporaryDir dir;
        Theme theme(dir.path() + "/no-such-gsettings");
        QCOMPARE(theme.accent(), QString("#e95420"));
    }

    void themeFollowsTheAccent()
    {
        Fixture f;
        Theme theme(f.gsettings());
        QCOMPARE(theme.accent(), QString("#0073e5"));
        QSignalSpy changed(&theme, &Theme::changed);
        f.announceAccent("yellow");
        QTRY_COMPARE(theme.accent(), QString("#a86800"));
        QCOMPARE(changed.size(), 1);
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator("C", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void languagesComeFromLocaleNames()
    {
        QCOMPARE(Translator::normalizeLanguage("pt_BR.UTF-8"), QString("pt-BR"));
        QCOMPARE(Translator::normalizeLanguage("de_DE@euro"), QString("de-DE"));
        QCOMPARE(Translator::normalizeLanguage("ru"), QString("ru"));
        QCOMPARE(Translator::normalizeLanguage("C"), QString("en"));
        QCOMPARE(Translator::normalizeLanguage(""), QString("en"));
    }

    void translatorFollowsTheLanguage()
    {
        QTemporaryDir dir;
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator("pt_BR", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"}})");
        write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})");

        Translator translator("ru_RU.UTF-8", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
        QCOMPARE(Translator::pluralCategory("zh-TW", 1), QString("other"));
        QCOMPARE(Translator::pluralCategory("pt-BR", 0), QString("one"));
        QCOMPARE(Translator::pluralCategory("pt-PT", 0), QString("other"));
    }

private:
    // A temp state path, a fake gsettings with a blue accent, and a fake
    // liquidctl that logs its arguments and can be told to fail, so tests
    // never touch real hardware or the desktop's settings.
    struct Fixture {
        QTemporaryDir dir;
        Fixture()
        {
            setAccent("blue");
            // `monitor` prints one change once announceAccent() asks for it.
            write(gsettings(),
                  "#!/bin/sh\n"
                  "D='" + dir.path().toUtf8() + "'\n"
                  "case \"$1\" in\n"
                  "  get) cat \"$D/accent\";;\n"
                  "  monitor)\n"
                  "    while [ ! -e \"$D/announce\" ]; do sleep 0.05; done\n"
                  "    echo \"accent-color: $(cat \"$D/announce\")\"\n"
                  "    exec sleep 60;;\n"
                  "  *) exit 1;;\n"
                  "esac\n");
            QFile::setPermissions(gsettings(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            write(liquidctl(),
                  "#!/bin/sh\n"
                  "D='" + dir.path().toUtf8() + "'\n"
                  "echo \"$*\" >> \"$D/calls\"\n"
                  "if [ -e \"$D/nodevice\" ]; then\n"
                  "  case \"$*\" in *list*) echo '[]'; exit 0;; esac\n"
                  "  echo 'ERROR: no device matches available drivers and selection criteria' >&2; exit 1\n"
                  "fi\n"
                  "case \"$*\" in *list*) echo '[{\"description\": \"Gigabyte RGB Fusion 2.0 5702 Controller\"}]'; exit 0;; esac\n"
                  "if [ -e \"$D/failset\" ]; then case \"$*\" in *set*) cat \"$D/failset\" >&2; rm \"$D/failset\"; exit 1;; esac; fi\n"
                  "exit 0\n");
            QFile::setPermissions(liquidctl(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        }
        QString state() const { return dir.path() + "/config/lumen/state.json"; }
        QString gsettings() const { return dir.path() + "/gsettings"; }
        void setAccent(const QByteArray &name) { write(dir.path() + "/accent", "'" + name + "'\n"); }
        // Appears in one step, so the fake monitor never reads it half written.
        void announceAccent(const QByteArray &name)
        {
            write(dir.path() + "/announce.tmp", "'" + name + "'");
            QVERIFY(QFile::rename(dir.path() + "/announce.tmp", dir.path() + "/announce"));
        }
        QString liquidctl() const { return dir.path() + "/liquidctl"; }
        QStringList calls() const
        {
            return QString::fromUtf8(readAll(dir.path() + "/calls")).split('\n', Qt::SkipEmptyParts);
        }
        void noDevice() { write(dir.path() + "/nodevice", ""); }
        void failNextSet(const QByteArray &message) { write(dir.path() + "/failset", message); }
    };

    QTemporaryDir m_noDevices;

    static void powerSupply(const QString &root, const QString &node, const QByteArray &model, const QByteArray &maker,
                            const QByteArray &scope, const QByteArray &capacity, const QByteArray &status,
                            const QByteArray &online)
    {
        const QString dir = root + "/" + node;
        QDir().mkpath(dir);
        write(dir + "/type", "Battery\n");
        write(dir + "/scope", scope + "\n");
        write(dir + "/model_name", model + "\n");
        if (!maker.isEmpty()) write(dir + "/manufacturer", maker + "\n");
        write(dir + "/capacity", capacity + "\n");
        write(dir + "/status", status + "\n");
        if (!online.isEmpty()) write(dir + "/online", online + "\n");
    }

    static QByteArray readAll(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(LumenTests)
#include "lumen_tests.moc"
