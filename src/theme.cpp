#include "theme.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTextStream>
#include <cmath>

namespace {
const QString kDefaultAccent = QStringLiteral("#FFD60A");
}

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprctl)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Corners follow Hyprland's effective rounding, which themes and personal
    // overrides can both set, so ask hyprctl rather than reading its config.
    // Without Hyprland the corners stay sharp, like Omarchy's default.
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl
              : directory.isEmpty() && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")
                  ? QStandardPaths::findExecutable("hyprctl") : QString();
    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value("int");
        if (code != 0 || status != QProcess::NormalExit || !value.isDouble() || value.toInt(-1) < 0)
            return;
        if (value.toInt() != m_radius) {
            m_radius = value.toInt();
            // Without the theme's own [app] tokens the chrome keeps following
            // Hyprland's rounding.
            if (!m_app.present)
                m_appRadius = m_radius;
            emit changed();
        }
    });
    m_roundingPoll.setInterval(1000);
    connect(&m_roundingPoll, &QTimer::timeout, this, &Theme::refreshRounding);
    if (!m_hyprctl.isEmpty())
        m_roundingPoll.start();
    reload();
}

Theme::~Theme() {
    m_roundingProcess.disconnect(this);
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding() {
    if (m_hyprctl.isEmpty() || m_roundingProcess.state() != QProcess::NotRunning)
        return;
    m_roundingProcess.start(m_hyprctl, {"-j", "getoption", "decoration:rounding"});
    m_roundingTimeout.start();
}

// The accent from an Omarchy colors.toml, or the fallback when the file is
// missing or holds no usable accent, which keeps the app working without Omarchy.
QString Theme::readAccent(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return kDefaultAccent;

    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;

        const int equals = line.indexOf(QLatin1Char('='));
        if (equals < 0 || line.left(equals).trimmed() != QStringLiteral("accent"))
            continue;

        QString value = line.mid(equals + 1).trimmed();

        // A value can carry a trailing comment. Inside quotes the '#' belongs
        // to the string; outside them it starts one -- except the leading '#'
        // of a bare hex colour, which is the value itself.
        if (value.startsWith(QLatin1Char('"')) || value.startsWith(QLatin1Char('\''))) {
            const QChar quote = value.front();
            const int closing = value.indexOf(quote, 1);
            value = closing > 0 ? value.mid(1, closing - 1) : value.mid(1);
        } else {
            const int comment =
                value.indexOf(QLatin1Char('#'), value.startsWith(QLatin1Char('#')) ? 1 : 0);
            if (comment >= 0)
                value = value.left(comment).trimmed();
        }

        return QColor::fromString(value).isValid() ? value : kDefaultAccent;
    }
    return kDefaultAccent;
}

// The shell's shared chrome tokens: [app] in an Omarchy shell.toml. Quoted,
// bare and commented values all count, as in colors.toml. A section that
// names none of the keys counts as absent, and the app keeps the fallback.
Theme::AppChrome Theme::readAppChrome(const QString &path) {
    AppChrome chrome;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return chrome;

    bool inApp = false;
    bool seen = false;
    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('['))) {
            inApp = line == QStringLiteral("[app]");
            continue;
        }
        if (!inApp)
            continue;

        const int equals = line.indexOf(QLatin1Char('='));
        if (equals < 0)
            continue;
        const QString key = line.left(equals).trimmed();
        QString value = line.mid(equals + 1).trimmed();

        // A value can carry a trailing comment. Inside quotes the '#' belongs
        // to the string; outside them it starts one.
        if (value.startsWith(QLatin1Char('"')) || value.startsWith(QLatin1Char('\''))) {
            const QChar quote = value.front();
            const int closing = value.indexOf(quote, 1);
            value = closing > 0 ? value.mid(1, closing - 1) : value.mid(1);
        } else if (const int comment = value.indexOf(QLatin1Char('#')); comment >= 0) {
            value = value.left(comment).trimmed();
        }

        if (key == QStringLiteral("radius")) {
            bool ok = false;
            const int radius = value.toInt(&ok);
            if (ok && radius >= 0) {
                chrome.radius = radius;
                seen = true;
            }
        } else if (key == QStringLiteral("border-width")) {
            bool ok = false;
            const int width = value.toInt(&ok);
            if (ok && width >= 0) {
                chrome.borderWidth = width;
                seen = true;
            }
        } else if (key == QStringLiteral("shadow")) {
            const QString flag = value.toLower();
            if (flag == QStringLiteral("true") || flag == QStringLiteral("false")) {
                chrome.shadow = flag == QStringLiteral("true");
                seen = true;
            }
        }
    }
    chrome.present = seen;
    return chrome;
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QString Theme::accentForeground() const {
    const QColor c = QColor::fromString(m_accent);
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    const double luminance = .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
    return luminance > .179 ? "black" : "white";
}

void Theme::reload() {
    refreshRounding();
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    // A theme switch replaces symlinks and files, so watch the parents too and
    // re-arm after every change. Watching the nearest existing ancestor means
    // installing Omarchy later works without restarting the app.
    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_directory,
                           m_directory + "/theme", m_directory + "/theme/colors.toml",
                           m_directory + "/theme/shell.toml"};
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);

    const auto accent = readAccent(m_directory + "/theme/colors.toml");
    if (accent != m_accent) {
        m_accent = accent;
        emit changed();
    }

    // The shell's chrome tokens win whenever the theme ships them; without
    // the section the chrome keeps today's behavior, radius included.
    m_app = readAppChrome(m_directory + "/theme/shell.toml");
    const int appRadius = m_app.present ? m_app.radius : m_radius;
    const int appBorderWidth = m_app.present ? m_app.borderWidth : 0;
    const bool appShadow = m_app.present ? m_app.shadow : true;
    if (appRadius != m_appRadius || appBorderWidth != m_appBorderWidth || appShadow != m_appShadow) {
        m_appRadius = appRadius;
        m_appBorderWidth = appBorderWidth;
        m_appShadow = appShadow;
        emit changed();
    }
}
