#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>

// Follows the Omarchy theme live: its whole palette, whether it is light or
// dark, Hyprland's window rounding as radius, and the desktop's text size.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    // Quieter text that still reads: the foreground faded toward the background
    // only as far as its contrast allows, whatever the theme.
    Q_PROPERTY(QColor secondaryText READ secondaryText NOTIFY changed)
    Q_PROPERTY(QColor mutedText READ mutedText NOTIFY changed)
    // The outline of what can be pressed or written on, found the same way.
    Q_PROPERTY(QColor outline READ outline NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(int textSize READ textSize NOTIFY changed)

public:
    // Tests pass a temp directory, a fake hyprctl, their own event socket, and
    // their own shell.toml.
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {},
                   const QString &hyprlandEvents = {}, const QString &shellConfig = {});
    ~Theme() override;

    QColor accent() const { return color("accent"); }
    QColor accentForeground() const;
    QColor background() const { return color("background"); }
    QColor foreground() const { return color("foreground"); }
    QColor secondaryText() const { return fadedForeground(0.70, 6.5); }
    QColor mutedText() const { return fadedForeground(0.48, 5.0); }
    QColor outline() const { return fadedForeground(0.30, 3.4); }
    QVariantMap colors() const;
    bool light() const { return m_light; }
    int radius() const { return m_radius; }
    int textSize() const { return m_textSize; }

    struct Palette {
        QHash<QString, QColor> colors;
        bool light = false;
    };
    static Palette readThemeColors(const QString &path);
    // The [font] base-size in a shell.toml, or 0 when it sets none.
    static int readTextSize(const QString &path);
    static double contrast(const QColor &a, const QColor &b);

signals:
    void changed();

private:
    QColor color(const QString &key) const;
    QColor fadedForeground(double opacity, double wantedContrast) const;
    void reload();
    void refreshRounding();

    QString m_directory;
    QString m_shellConfig;
    int m_textSize = 12;
    QHash<QString, QColor> m_colors;
    bool m_light = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    bool m_roundingAgain = false;
    QProcess m_roundingProcess;
    QTimer m_roundingTimeout;
    QLocalSocket m_events;
    QTimer m_reconnect;
};
