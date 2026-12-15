#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QTimer>

// Follows the Omarchy accent live, hands QML a readable color to put on it,
// and tracks Hyprland's window rounding as radius. The shell's shared chrome
// tokens ([app] in shell.toml: radius, border-width, shadow) arrive live too,
// and win over the Hyprland rounding whenever the theme ships them.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(int appRadius READ appRadius NOTIFY changed)
    Q_PROPERTY(int appBorderWidth READ appBorderWidth NOTIFY changed)
    Q_PROPERTY(bool appShadow READ appShadow NOTIFY changed)

public:
    // The [app] section of an Omarchy shell.toml. `present` is false when the
    // file or the section is missing, and the app keeps today's behavior.
    struct AppChrome {
        int radius = 0;
        int borderWidth = 0;
        bool shadow = true;
        bool present = false;
    };

    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QString accent() const { return m_accent; }
    QString accentForeground() const;
    int radius() const { return m_radius; }
    int appRadius() const { return m_appRadius; }
    int appBorderWidth() const { return m_appBorderWidth; }
    bool appShadow() const { return m_appShadow; }

    static QString readAccent(const QString &path);
    static AppChrome readAppChrome(const QString &path);

signals:
    void changed();

private:
    void reload();
    void refreshRounding();

    QString m_directory;
    QString m_accent = "#FFD60A";
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    AppChrome m_app;
    int m_appRadius = 0;
    int m_appBorderWidth = 0;
    bool m_appShadow = true;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll, m_roundingTimeout;
};
