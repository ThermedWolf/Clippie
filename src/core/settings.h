#pragma once

#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

#include "bar_side.h"

// The user's choices, saved as soon as they change. Unusable values, such as
// from a hand-edited file, are ignored and leave the previous choice in place.
class Settings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    // Empty colors follow the desktop theme.
    Q_PROPERTY(QString barColor READ barColor WRITE setBarColor NOTIFY changed)
    Q_PROPERTY(QString accentColor READ accentColor WRITE setAccentColor NOTIFY changed)
    // The edge of the screen the bar sits on.
    Q_PROPERTY(Qt::Edge barSide READ barSide WRITE setBarSide NOTIFY changed)
    Q_PROPERTY(bool animateBar READ animateBar WRITE setAnimateBar NOTIFY changed)
    Q_PROPERTY(bool animateCopy READ animateCopy WRITE setAnimateCopy NOTIFY changed)
    // What such a copy or paste looks like while it is on its way.
    Q_PROPERTY(FlightStyle copyStyle READ copyStyle WRITE setCopyStyle NOTIFY changed)
    Q_PROPERTY(FlightStyle pasteStyle READ pasteStyle WRITE setPasteStyle NOTIFY changed)
    Q_PROPERTY(bool animateTyping READ animateTyping WRITE setAnimateTyping NOTIFY changed)
    Q_PROPERTY(bool animatePaste READ animatePaste WRITE setAnimatePaste NOTIFY changed)
    // Whether holding the shortcut keys shows the latest copies and what to press.
    Q_PROPERTY(bool showHints READ showHints WRITE setShowHints NOTIFY changed)
    // "nl", "en", or empty for the system language.
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY changed)
    // The keys held for every shortcut, as Hyprland names them.
    Q_PROPERTY(QStringList modifiers READ modifiers WRITE setModifiers NOTIFY changed)
    // The keys held to share a copy with a friend's device. Never the same as `modifiers`.
    Q_PROPERTY(QStringList shareModifiers READ shareModifiers WRITE setShareModifiers NOTIFY changed)
    // Whether other devices on the network can see this one.
    Q_PROPERTY(bool discoverable READ discoverable WRITE setDiscoverable NOTIFY changed)
    // Whether passwords and other private copies go to the user's devices.
    Q_PROPERTY(bool sharePrivate READ sharePrivate WRITE setSharePrivate NOTIFY changed)
    // Whether copied files are sent to the user's devices.
    Q_PROPERTY(bool shareFiles READ shareFiles WRITE setShareFiles NOTIFY changed)
    // Whether private copies made here stay in the history until Clippie ends.
    Q_PROPERTY(bool keepPrivate READ keepPrivate WRITE setKeepPrivate NOTIFY changed)
    // Whether the history tells how many characters a private copy has.
    Q_PROPERTY(bool showPrivateLength READ showPrivateLength WRITE setShowPrivateLength NOTIFY changed)
    // Whether dragging over text copies it without the keys held.
    Q_PROPERTY(bool copyEveryDrag READ copyEveryDrag WRITE setCopyEveryDrag NOTIFY changed)
    // The key that opens the bar and the one that opens the history, together with the
    // held ones. Named as in ShortcutKeys, and never the same.
    Q_PROPERTY(QString barKey READ barKey WRITE setBarKey NOTIFY changed)
    Q_PROPERTY(QString historyKey READ historyKey WRITE setHistoryKey NOTIFY changed)

public:
    static constexpr int FewestModifiers = 2;

    // Every letter on its own, or one card with the text.
    enum FlightStyle { Letters, Card };
    Q_ENUM(FlightStyle)

    // `barKey` opens the bar until the user picks another key.
    explicit Settings(const QString &path, const QString &barKey = QStringLiteral("Down"), QObject *parent = nullptr);

    QString barColor() const { return m_barColor; }
    void setBarColor(const QString &color);
    QString accentColor() const { return m_accentColor; }
    void setAccentColor(const QString &color);
    Qt::Edge barSide() const { return BarSide::fromName(m_barSide); }
    void setBarSide(Qt::Edge side);
    bool animateBar() const { return m_animateBar; }
    void setAnimateBar(bool animate);
    bool animateCopy() const { return m_animateCopy; }
    void setAnimateCopy(bool animate);
    bool animateTyping() const { return m_animateTyping; }
    void setAnimateTyping(bool animate);
    bool animatePaste() const { return m_animatePaste; }
    void setAnimatePaste(bool animate);
    FlightStyle copyStyle() const { return m_copyStyle; }
    void setCopyStyle(FlightStyle style);
    FlightStyle pasteStyle() const { return m_pasteStyle; }
    void setPasteStyle(FlightStyle style);
    bool showHints() const { return m_showHints; }
    void setShowHints(bool show);
    QString language() const { return m_language; }
    void setLanguage(const QString &language);
    QStringList modifiers() const { return m_modifiers; }
    // The keys for sharing make way when they are the same.
    void setModifiers(const QStringList &modifiers);
    QStringList shareModifiers() const { return m_shareModifiers; }
    void setShareModifiers(const QStringList &modifiers);
    QString barKey() const { return m_barKey; }
    void setBarKey(const QString &key);
    QString historyKey() const { return m_historyKey; }
    void setHistoryKey(const QString &key);
    bool discoverable() const { return m_discoverable; }
    void setDiscoverable(bool discoverable);
    bool sharePrivate() const { return m_sharePrivate; }
    void setSharePrivate(bool share);
    bool shareFiles() const { return m_shareFiles; }
    void setShareFiles(bool share);
    bool keepPrivate() const { return m_keepPrivate; }
    void setKeepPrivate(bool keep);
    bool showPrivateLength() const { return m_showPrivateLength; }
    void setShowPrivateLength(bool show);
    bool copyEveryDrag() const { return m_copyEveryDrag; }
    void setCopyEveryDrag(bool copy);

    // Whether the user already answered the question about the firewall.
    bool firewallAnswered() const { return m_file.value("firewallAnswered").toBool(); }
    void setFirewallAnswered() { m_file.setValue("firewallAnswered", true); }
    // After that, one that is off was turned off by the user.
    bool gnomeExtensionTurnedOn() const { return m_file.value("gnomeExtensionTurnedOn").toBool(); }
    void setGnomeExtensionTurnedOn() { m_file.setValue("gnomeExtensionTurnedOn", true); }
    // True once, on the first start: that is when start on boot gets its default.
    bool takeFirstStart();

signals:
    void changed();

private:
    void storeStyle(FlightStyle &member, FlightStyle style, const char *key);
    template <typename Value> void store(Value &member, const Value &value, const char *key);

    QSettings m_file;
    QString m_barColor;
    QString m_accentColor;
    QString m_barSide = BarSide::nameOf(Qt::TopEdge);
    bool m_animateBar = true;
    bool m_animateCopy = true;
    bool m_animateTyping = true;
    bool m_animatePaste = true;
    FlightStyle m_copyStyle = Letters;
    FlightStyle m_pasteStyle = Letters;
    bool m_showHints = true;
    QString m_language;
    QStringList m_modifiers{QStringLiteral("CTRL"), QStringLiteral("ALT")};
    QStringList m_shareModifiers{QStringLiteral("CTRL"), QStringLiteral("ALT"), QStringLiteral("SHIFT")};
    QString m_barKey;
    QString m_historyKey = QStringLiteral("V");
    bool m_discoverable = true;
    bool m_sharePrivate = false;
    bool m_shareFiles = false;
    bool m_keepPrivate = true;
    bool m_showPrivateLength = true;
    bool m_copyEveryDrag = false;
};
