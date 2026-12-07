#pragma once

#include <QString>
#include <QStringList>

// Every command except `open` runs here, without a display, so the lights
// can be driven from a keyboard shortcut, a script, or an agent.
namespace Cli {

// Runs one command and returns the process exit code: 0 on success, 1 on
// failure with the reason on stderr. The paths are overridable for tests.
int run(const QStringList &arguments, const QString &statePath = {}, const QString &gsettings = {},
        const QString &liquidctl = {});

QString usage();

// Sends a notification for each battery that just went low or critical, and
// remembers it in statePath so the same drop isn't announced twice.
int checkBatteries(const QString &statePath, bool quiet);

}
