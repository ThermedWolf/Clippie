#include "settings.h"

#include "hex_color.h"
#include "shortcut_keys.h"

namespace {

constexpr QLatin1StringView CardName("card");

// Letters for any other text, such as the style of a newer Clippie.
Settings::FlightStyle styleFrom(const QVariant &saved) {
    return saved.toString() == CardName ? Settings::Card : Settings::Letters;
}

// In one fixed order, so the same keys always compare equal. Empty when they are too few.
QStringList heldKeys(const QStringList &names) {
    QStringList ordered;
    for (const QString &name : {QStringLiteral("SUPER"), QStringLiteral("CTRL"), QStringLiteral("ALT"), QStringLiteral("SHIFT")})
        if (names.contains(name))
            ordered << name;
    return ordered.size() >= Settings::FewestModifiers ? ordered : QStringList();
}

} // namespace

Settings::Settings(const QString &path, const QString &barKey, QObject *parent)
    : QObject(parent), m_file(path, QSettings::IniFormat), m_barKey(barKey) {
    setBarColor(m_file.value("barColor").toString());
    setAccentColor(m_file.value("accentColor").toString());
    setBarSide(BarSide::fromName(m_file.value("barSide").toString()));
    setAnimateBar(m_file.value("animateBar", m_animateBar).toBool());
    setAnimateCopy(m_file.value("animateCopy", m_animateCopy).toBool());
    setAnimateTyping(m_file.value("animateTyping", m_animateTyping).toBool());
    setAnimatePaste(m_file.value("animatePaste", m_animatePaste).toBool());
    setCopyStyle(styleFrom(m_file.value("copyStyle")));
    setPasteStyle(styleFrom(m_file.value("pasteStyle")));
    setShowHints(m_file.value("showHints", m_showHints).toBool());
    setLanguage(m_file.value("language").toString());
    // Read first: the line after it saves other ones when the default would clash.
    const QStringList savedShareModifiers = m_file.value("shareModifiers", m_shareModifiers).toStringList();
    setModifiers(m_file.value("modifiers", m_modifiers).toStringList());
    setShareModifiers(savedShareModifiers);
    // Both at once: after a swap, each on its own would clash with the default of the other.
    const QString savedBarKey = ShortcutKeys::canonical(m_file.value("barKey", m_barKey).toString());
    const QString savedHistoryKey = ShortcutKeys::canonical(m_file.value("historyKey", m_historyKey).toString());
    if (!savedBarKey.isEmpty() && !savedHistoryKey.isEmpty() && savedBarKey != savedHistoryKey) {
        m_barKey = savedBarKey;
        m_historyKey = savedHistoryKey;
    }
    setDiscoverable(m_file.value("discoverable", m_discoverable).toBool());
    setSharePrivate(m_file.value("sharePrivate", m_sharePrivate).toBool());
    setShareFiles(m_file.value("shareFiles", m_shareFiles).toBool());
    setKeepPrivate(m_file.value("keepPrivate", m_keepPrivate).toBool());
    setShowPrivateLength(m_file.value("showPrivateLength", m_showPrivateLength).toBool());
    setCopyEveryDrag(m_file.value("copyEveryDrag", m_copyEveryDrag).toBool());
}

void Settings::setBarColor(const QString &color) {
    const QString valid = HexColor::normalized(color);
    if (color.isEmpty() || !valid.isEmpty())
        store(m_barColor, valid, "barColor");
}

void Settings::setAccentColor(const QString &color) {
    const QString valid = HexColor::normalized(color);
    if (color.isEmpty() || !valid.isEmpty())
        store(m_accentColor, valid, "accentColor");
}

void Settings::setBarSide(Qt::Edge side) {
    store(m_barSide, BarSide::nameOf(side), "barSide");
}

void Settings::setAnimateBar(bool animate) {
    store(m_animateBar, animate, "animateBar");
}

void Settings::setAnimateCopy(bool animate) {
    store(m_animateCopy, animate, "animateCopy");
}

void Settings::setAnimateTyping(bool animate) {
    store(m_animateTyping, animate, "animateTyping");
}

void Settings::setAnimatePaste(bool animate) {
    store(m_animatePaste, animate, "animatePaste");
}

void Settings::setCopyStyle(FlightStyle style) {
    storeStyle(m_copyStyle, style, "copyStyle");
}

void Settings::setPasteStyle(FlightStyle style) {
    storeStyle(m_pasteStyle, style, "pasteStyle");
}

void Settings::setShowHints(bool show) {
    store(m_showHints, show, "showHints");
}

void Settings::setLanguage(const QString &language) {
    if (language.isEmpty() || language == QLatin1String("nl") || language == QLatin1String("en"))
        store(m_language, language, "language");
}

void Settings::setModifiers(const QStringList &modifiers) {
    const QStringList held = heldKeys(modifiers);
    if (held.isEmpty())
        return;
    if (held == m_shareModifiers) {
        const QStringList usual{QStringLiteral("CTRL"), QStringLiteral("ALT"), QStringLiteral("SHIFT")};
        const QStringList other{QStringLiteral("SUPER"), QStringLiteral("CTRL"), QStringLiteral("ALT")};
        store(m_shareModifiers, held == usual ? other : usual, "shareModifiers");
    }
    store(m_modifiers, held, "modifiers");
}

void Settings::setShareModifiers(const QStringList &modifiers) {
    const QStringList held = heldKeys(modifiers);
    if (!held.isEmpty() && held != m_modifiers)
        store(m_shareModifiers, held, "shareModifiers");
}

void Settings::setBarKey(const QString &key) {
    const QString name = ShortcutKeys::canonical(key);
    if (!name.isEmpty() && name != m_historyKey)
        store(m_barKey, name, "barKey");
}

void Settings::setHistoryKey(const QString &key) {
    const QString name = ShortcutKeys::canonical(key);
    if (!name.isEmpty() && name != m_barKey)
        store(m_historyKey, name, "historyKey");
}

void Settings::setSharePrivate(bool share) {
    store(m_sharePrivate, share, "sharePrivate");
}

void Settings::setShareFiles(bool share) {
    store(m_shareFiles, share, "shareFiles");
}

void Settings::setKeepPrivate(bool keep) {
    store(m_keepPrivate, keep, "keepPrivate");
}

void Settings::setShowPrivateLength(bool show) {
    store(m_showPrivateLength, show, "showPrivateLength");
}

void Settings::setCopyEveryDrag(bool copy) {
    store(m_copyEveryDrag, copy, "copyEveryDrag");
}

void Settings::setDiscoverable(bool discoverable) {
    store(m_discoverable, discoverable, "discoverable");
}

bool Settings::takeFirstStart() {
    if (m_file.value("started").toBool())
        return false;
    m_file.setValue("started", true);
    return true;
}

// Saved by name, so the file does not depend on the order of the enum.
void Settings::storeStyle(FlightStyle &member, FlightStyle style, const char *key) {
    if (member == style)
        return;
    member = style;
    m_file.setValue(key, style == Card ? CardName : QLatin1StringView("letters"));
    emit changed();
}

template <typename Value> void Settings::store(Value &member, const Value &value, const char *key) {
    if (member == value)
        return;
    member = value;
    m_file.setValue(key, value);
    emit changed();
}
