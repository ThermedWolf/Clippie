#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QSettings>
#include <QTemporaryDir>
#include <QtQml/qqmlextensionplugin.h>
#include <QtTest>
#include <functional>
#include <memory>

#include "image_previews.h"
#include "pictures.h"
#include "bar_controller.h"
#include "clipboard_monitor.h"
#include "device_sync.h"
#include "share_picker.h"
#include "fake_github.h"
#include "firewall.h"
#include "history_model.h"
#include "history_store.h"
#include "overlay_window.h"
#include "autostart.h"
#include "settings.h"
#include "shortcuts.h"
#include "text_paster.h"
#include "theme.h"
#include "updater.h"

Q_IMPORT_QML_PLUGIN(ClippiePlugin)

// These suites test the window, so nothing may touch the real desktop's keys.
class NoShortcuts : public Shortcuts {
    void applyKeys() override {}

public:
    void take(const QStringList &keys) { setTakenKeys(keys); }
};
class NoPaster : public TextPaster {
    using TextPaster::TextPaster;
    void deliver(const QString &) override { finish(); }
};

// Everything the real bar needs, with temporary storage and no desktop.
struct Bar {
    QTemporaryDir directory;
    HistoryStore store;
    std::unique_ptr<HistoryModel> history;
    BarController controller{10};
    ClipboardMonitor clipboard;
    NoShortcuts shortcuts;
    NoPaster paster{clipboard};
    Theme theme{directory.path()};
    Settings settings{directory.filePath("settings.ini")};
#ifdef Q_OS_WIN
    Autostart autostart{"HKEY_CURRENT_USER\\Software\\ClippieUiTest", "C:/clippie.exe"};
    ~Bar() { QSettings("HKEY_CURRENT_USER\\Software", QSettings::NativeFormat).remove("ClippieUiTest"); }
#else
    Autostart autostart{directory.filePath("autostart"), "/usr/bin/clippie"};
#endif
    DeviceSync devices{{directory.path(), "Orko", 0, false}};
    std::unique_ptr<SharePicker> sharePicker;
    // Agreeing runs "false", so it always fails here.
    Firewall firewall{47653, directory.path(), "false"};
    FakeGitHub github{"v2.0.0", "clippie" + Updater::fileSuffix(), "new"};
    Updater updater{{.currentVersion = "1.0.0", .folder = directory.filePath("update"), .latestRelease = github.url("/latest")}};
    QStringList warnings;
    QQmlApplicationEngine engine;
    OverlayWindow *window = nullptr;

    // Without `load` the caller can first bring everything in a state, as main.cpp does.
    explicit Bar(int clips, bool load = true) {
        store.open(directory.filePath("history.db"), [](bool) { return QByteArray(HistoryCipher::KeyLength, 'k'); });
        for (int i = 1; i <= clips; ++i)
            store.add(QStringLiteral("clip %1").arg(i));
        history = std::make_unique<HistoryModel>(store);
        sharePicker = std::make_unique<SharePicker>(*history, devices, 100);
        controller.setClipCount(history->count());
        QObject::connect(history.get(), &HistoryModel::countChanged, &controller,
                         [this] { controller.setClipCount(history->count()); });
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &errors) {
            for (const QQmlError &error : errors)
                warnings << error.toString();
        });
        engine.addImageProvider(QLatin1StringView(ImagePreviews::Name), new ImagePreviews(store));
        engine.setInitialProperties({
            {"history", QVariant::fromValue(history.get())},
            {"controller", QVariant::fromValue(&controller)},
            {"clipboard", QVariant::fromValue(&clipboard)},
            {"shortcuts", QVariant::fromValue<Shortcuts *>(&shortcuts)},
            {"paster", QVariant::fromValue<TextPaster *>(&paster)},
            {"theme", QVariant::fromValue(&theme)},
            {"settings", QVariant::fromValue(&settings)},
            {"autostart", QVariant::fromValue(&autostart)},
            {"devices", QVariant::fromValue(&devices)},
            {"sharePicker", QVariant::fromValue(sharePicker.get())},
            {"firewall", QVariant::fromValue(&firewall)},
            {"updater", QVariant::fromValue(&updater)},
        });
        if (load)
            loadWindow();
    }

    void loadWindow() {
        engine.loadFromModule("Clippie", "Main");
        if (!engine.rootObjects().isEmpty())
            window = qobject_cast<OverlayWindow *>(engine.rootObjects().constFirst());
    }

    QQuickItem *item(const char *name) const { return window->findChild<QQuickItem *>(name); }
    // All questions have the same parts.
    QQuickItem *question(const char *name, const char *part) const { return item(name)->findChild<QQuickItem *>(part); }
    QQuickWindow *settingsWindow() const {
        auto *loader = item("settingsLoader");
        return loader ? qobject_cast<QQuickWindow *>(loader->property("item").value<QObject *>()) : nullptr;
    }
    void click(const char *name) const { click(window, item(name)); }
    static void click(QQuickWindow *window, QQuickItem *target) {
        const QPointF centre = target->mapToScene({target->width() / 2, target->height() / 2});
        QTest::mouseClick(window, Qt::LeftButton, {}, centre.toPoint());
    }
};

// Items made by a Repeater are only reachable through their visual parent.
static QQuickItem *findVisual(QQuickItem *parent, const char *name) {
    const auto children = parent->childItems();
    for (QQuickItem *child : children) {
        if (child->objectName() == QLatin1String(name))
            return child;
        if (QQuickItem *found = findVisual(child, name))
            return found;
    }
    return nullptr;
}

static QList<QQuickItem *> allVisual(QQuickItem *parent, const char *name) {
    QList<QQuickItem *> found;
    const auto children = parent->childItems();
    for (QQuickItem *child : children) {
        if (child->objectName() == QLatin1String(name))
            found << child;
        found << allVisual(child, name);
    }
    return found;
}

// Waits until the page is laid out, so its controls can be clicked.
static void openTab(QQuickWindow *window, const char *name) {
    Bar::click(window, findVisual(window->contentItem(), name));
    QTest::qWait(50);
}

class BarUiTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { qunsetenv("HYPRLAND_INSTANCE_SIGNATURE"); }

    void restsAsAThinStripThatLetsClicksThrough() {
        Bar bar(3);
        QVERIFY(bar.window);
        QCOMPARE(bar.item("panel")->height(), 6.0);
        QCOMPARE(bar.window->inputArea().size(), QSize(120, 6));
        QCOMPARE(bar.warnings, QStringList());
    }

    void hoverShowsWorkingButtons() {
        Bar bar(3);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        bar.controller.setHovered(true);
        QTRY_COMPARE(bar.item("panel")->height(), double(bar.window->inputArea().height()));
        QTRY_COMPARE(bar.item("panel")->width(), double(bar.window->inputArea().width()));
        bar.click("pauseButton");
        QVERIFY(bar.clipboard.paused());
        QCOMPARE(bar.item("pauseButton")->property("text").toString(), QStringLiteral("Resume saving"));
        bar.click("clearButton");
        QCOMPARE(bar.history->count(), 0);
        bar.click("clearButton");
        QCOMPARE(bar.history->count(), 3);
        bar.click("historyButton");
        QCOMPARE(bar.controller.mode(), BarController::Row);
        QCOMPARE(bar.warnings, QStringList());
    }

    void keysWorkOnTheHoveredButtons() {
        Bar bar(3);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        bar.controller.setHovered(true);
        QVERIFY(!bar.window->grabsKeyboard()); // The user may still be typing elsewhere.
        bar.controller.moveRight(); // As the shortcuts report it.
        QVERIFY(bar.window->grabsKeyboard());
        QVERIFY(bar.item("pauseButton")->property("active").toBool());
        bar.window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(bar.window));
        QTest::keyClick(bar.window, Qt::Key_Return);
        QVERIFY(bar.clipboard.paused());
        QKeyEvent repeat(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, {}, true);
        QCoreApplication::sendEvent(bar.window, &repeat);
        QVERIFY(bar.clipboard.paused());
        QTest::keyClick(bar.window, Qt::Key_Escape);
        QCOMPARE(bar.controller.mode(), BarController::Strip);

        QSignalSpy chosen(&bar.controller, &BarController::chosen);
        bar.controller.setHovered(true);
        bar.controller.moveLeft();
        QTest::keyClick(bar.window, Qt::Key_Return);
        QCOMPARE(bar.controller.mode(), BarController::Row);
        bar.window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(bar.window));
        QCoreApplication::sendEvent(bar.window, &repeat);
        QCOMPARE(bar.controller.mode(), BarController::Row);
        QCOMPARE(chosen.count(), 0); // Pastes nothing yet.
        QTest::keyClick(bar.window, Qt::Key_Escape);
        QVERIFY(!bar.window->grabsKeyboard() && !bar.item("pauseButton")->property("active").toBool());
        QCOMPARE(bar.warnings, QStringList());
    }

    void theShortcutOpensTheBarForTheKeyboard() {
        Bar bar(3);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        emit bar.shortcuts.keysHeld({});
        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        QVERIFY(findVisual(hints->contentItem(), "hintBar")->isVisible());
        bar.controller.toggleButtons();
        QVERIFY(bar.window->grabsKeyboard() && bar.item("historyButton")->property("active").toBool());
        QVERIFY(bar.window->findChild<OverlayWindow *>("clickAway")->isVisible()); // No pointer has to leave it.
        QTRY_VERIFY(!hints->isVisible());
        emit bar.shortcuts.keysHeld({});
        QVERIFY(!hints->isVisible());
        bar.window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(bar.window));
        QTest::keyClick(bar.window, Qt::Key_Escape);
        QCOMPARE(bar.controller.mode(), BarController::Strip);
        QVERIFY(!bar.window->grabsKeyboard() && !bar.window->findChild<OverlayWindow *>("clickAway")->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void everySideHasItsOwnLayout_data() {
        QTest::addColumn<Qt::Edge>("side");
        QTest::newRow("top") << Qt::TopEdge;
        QTest::newRow("left") << Qt::LeftEdge;
        QTest::newRow("right") << Qt::RightEdge;
        QTest::newRow("bottom") << Qt::BottomEdge;
    }

    void everySideHasItsOwnLayout() {
        QFETCH(Qt::Edge, side);
        const bool upright = side == Qt::LeftEdge || side == Qt::RightEdge;
        Bar bar(20);
        bar.settings.setAnimateBar(false);
        bar.settings.setBarSide(side);
        bar.controller.setSide(side); // As main.cpp does.
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        QCOMPARE(bar.window->edge(), side);
        const QSizeF size = bar.window->size();
        // How far something is from the bar's own edge of an area of `outer`.
        const auto gap = [side](const QRectF &inner, const QSizeF &outer) {
            if (side == Qt::LeftEdge)
                return inner.left();
            if (side == Qt::RightEdge)
                return outer.width() - inner.right();
            return side == Qt::TopEdge ? inner.top() : outer.height() - inner.bottom();
        };
        const auto placeOf = [](QQuickItem *item) { return item->mapRectToScene({0, 0, item->width(), item->height()}); };

        QTRY_COMPARE(placeOf(bar.item("panel")), QRectF(bar.window->inputArea()));
        QCOMPARE(bar.window->inputArea().size(), upright ? QSize(8, 120) : QSize(120, 6));
        QCOMPARE(gap(placeOf(bar.item("panel")), size), 0.0);

        bar.controller.setHovered(true);
        QTRY_COMPARE(placeOf(bar.item("panel")), QRectF(bar.window->inputArea()));
        QCOMPARE(gap(placeOf(bar.item("panel")), size), 0.0);
        const QRectF first = placeOf(bar.item("historyButton")), last = placeOf(bar.item("settingsButton"));
        QVERIFY(upright ? first.bottom() < last.top() && first.left() == last.left() : first.right() < last.left());
        QVERIFY(bar.item("panel")->boundingRect().height() >= first.height());
        // Only an icon on the sides, but it still has a name for a screen reader.
        const auto part = [&bar](const char *button, const char *name) { return bar.item(button)->findChild<QQuickItem *>(name); };
        QCOMPARE(part("historyButton", "buttonText")->isVisible(), !upright);
        QCOMPARE(part("pauseButton", "buttonText")->isVisible(), !upright);
        QCOMPARE(part("pauseButton", "buttonIcon")->isVisible(), upright);
        // The history has its icon on every side, in front of the text.
        QVERIFY(part("historyButton", "buttonIcon")->isVisible());
        QTRY_VERIFY(first.contains(placeOf(part("historyButton", "buttonIcon")))); // Laid out with the next frame.
        if (!upright) {
            const QRectF text = placeOf(part("historyButton", "buttonText"));
            QVERIFY(first.contains(text) && placeOf(part("historyButton", "buttonIcon")).right() < text.left());
        }
        QCOMPARE(bar.item("historyButton")->property("text").toString(), QStringLiteral("History"));
        bar.click("pauseButton");
        QVERIFY(bar.clipboard.paused());

        bar.controller.toggleHistory();
        auto *list = bar.item("rowList");
        QTRY_COMPARE(placeOf(bar.item("panel")), QRectF(bar.window->inputArea()));
        QVERIFY(QRectF({}, size).contains(placeOf(bar.item("panel"))));
        QCOMPARE(gap(placeOf(bar.item("panel")), size), 0.0);
        QCOMPARE(list->property("orientation").toInt(), int(upright ? Qt::Vertical : Qt::Horizontal));
        bar.window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(bar.window));
        const auto keyOf = [](Qt::Edge edge) {
            return edge == Qt::LeftEdge ? Qt::Key_Left : edge == Qt::RightEdge ? Qt::Key_Right : edge == Qt::TopEdge ? Qt::Key_Up : Qt::Key_Down;
        };
        const Qt::Edge away = side == Qt::LeftEdge ? Qt::RightEdge : side == Qt::RightEdge ? Qt::LeftEdge
                            : side == Qt::TopEdge ? Qt::BottomEdge : Qt::TopEdge;
        QTest::keyClick(bar.window, keyOf(away));
        auto *grid = bar.item("gridList");
        QTRY_VERIFY(grid->isVisible());
        QTRY_COMPARE(placeOf(bar.item("panel")), QRectF(bar.window->inputArea()));
        QVERIFY(QRectF({}, size).contains(placeOf(bar.item("panel"))));
        // Every further row is further from the bar, and the first one touches the list's side.
        const auto card = [&](int index) {
            QQuickItem *cell = nullptr;
            QMetaObject::invokeMethod(grid, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, cell), Q_ARG(int, index));
            return cell ? grid->mapRectFromItem(cell->childItems().constFirst(), cell->childItems().constFirst()->boundingRect()) : QRectF();
        };
        const QSizeF seen(grid->width() - (upright ? 0 : 8), grid->height() - (upright ? 8 : 0));
        QCOMPARE(gap(card(0), seen), 0.0);
        QVERIFY(gap(card(5), seen) > gap(card(4), seen) && gap(card(10), seen) > gap(card(5), seen));
        for (int i = 0; i < 15; ++i)
            QVERIFY(QRectF({}, seen).contains(card(i)));
        QTest::keyClick(bar.window, keyOf(side)); // Back to the row, and closed.
        QTest::keyClick(bar.window, keyOf(side));
        QCOMPARE(bar.controller.mode(), BarController::Strip);
        QCOMPARE(bar.warnings, QStringList());
    }

    void theWheelScrollsListsThatGoSideways_data() { everySideHasItsOwnLayout_data(); }

    // Qt itself scrolls the ones that go up and down.
    void theWheelScrollsListsThatGoSideways() {
        QFETCH(Qt::Edge, side);
        const bool upright = side == Qt::LeftEdge || side == Qt::RightEdge;
        Bar bar(60);
        bar.settings.setAnimateBar(false);
        bar.settings.setBarSide(side);
        bar.controller.setSide(side);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        bar.controller.toggleHistory();
        if (side == Qt::LeftEdge)
            bar.controller.moveRight();
        else if (side == Qt::RightEdge)
            bar.controller.moveLeft();
        QQuickItem *list = bar.item(upright ? "gridList" : "rowList");
        const auto turn = [&](int notches) {
            const QPointF middle = list->mapToScene({list->width() / 2, list->height() / 2});
            QWheelEvent wheel(middle, bar.window->mapToGlobal(middle), {}, {0, notches * 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(bar.window, &wheel);
        };
        const auto isShown = [&](int index) {
            QQuickItem *cell = nullptr;
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, cell), Q_ARG(int, index));
            return cell && list->boundingRect().contains(list->mapFromItem(cell, {cell->width() / 2, cell->height() / 2}));
        };
        QTRY_VERIFY(list->isVisible() && isShown(0));
        for (int i = 0; i < 100; ++i)
            turn(-1);
        QTRY_VERIFY(isShown(59) && !isShown(0)); // Down goes to the oldest copy, and no further.
        for (int i = 0; i < 100; ++i)
            turn(1);
        QTRY_VERIFY(isShown(0) && !isShown(59));
        QCOMPARE(bar.warnings, QStringList());
    }

    void whatMovesGoesToTheBarOnEverySide_data() { everySideHasItsOwnLayout_data(); }

    void whatMovesGoesToTheBarOnEverySide() {
        QFETCH(Qt::Edge, side);
        const bool upright = side == Qt::LeftEdge || side == Qt::RightEdge;
        Bar bar(6);
        bar.settings.setBarSide(side);
        bar.controller.setSide(side);
        const QSizeF screen = bar.window->screen()->size();
        const auto nearBar = [&](QPointF point, double reach) {
            if (side == Qt::LeftEdge)
                return point.x() < reach;
            if (side == Qt::RightEdge)
                return point.x() > screen.width() - reach;
            return side == Qt::TopEdge ? point.y() < reach : point.y() > screen.height() - reach;
        };
        auto *flight = bar.window->findChild<OverlayWindow *>("copyFlight");
        emit bar.clipboard.selectionCopied("dragged", QRect(300, 300, 200, 40));
        QVERIFY(flight->isVisible());
        auto *mouth = findVisual(flight->contentItem(), "mouth");
        QCOMPARE(mouth->size(), upright ? QSizeF(8, 168) : QSizeF(168, 6));
        QVERIFY(nearBar(QRectF(mouth->position(), mouth->size()).center(), 60));
        QTRY_VERIFY(!flight->isVisible());

        bar.settings.setCopyStyle(Settings::Card);
        emit bar.clipboard.selectionCopied("dragged", QRect(300, 300, 200, 40));
        auto *copyCard = findVisual(flight->contentItem(), "flightCard");
        QTRY_COMPARE(copyCard->size(), upright ? QSizeF(8, 168) : QSizeF(168, 6));
        QVERIFY(nearBar(QRectF(copyCard->position(), copyCard->size()).center(), 60));
        QTRY_VERIFY(!flight->isVisible());

        auto *arrival = bar.window->findChild<OverlayWindow *>("copyArrival");
        QCOMPARE(arrival->edge(), side);
        emit bar.devices.copyReceived("from the phone", false, DeviceKind::Phone, side, QString(), QString());
        auto *card = arrival->findChild<QQuickItem *>("arrivalCard");
        QTRY_COMPARE(card->size(), QSizeF(72, 48));
        QVERIFY(QRectF({}, arrival->size()).contains(QRectF(card->position(), card->size())));
        QTRY_VERIFY(!arrival->isVisible());

        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        emit bar.shortcuts.keysHeld({});
        auto *panel = findVisual(hints->contentItem(), "hintsPanel");
        QTRY_COMPARE(panel->opacity(), 1.0);
        const QRectF place(panel->position(), panel->size());
        QVERIFY(QRectF({}, screen).contains(place));
        QVERIFY(nearBar(place.center(), upright ? screen.width() / 2 : screen.height() / 2));
        const auto *one = findVisual(panel, "hint-1"), *two = findVisual(panel, "hint-2");
        QVERIFY(upright ? two->y() > one->y() && two->x() == one->x() : two->x() > one->x());

        emit bar.shortcuts.dragMoved();
        emit bar.shortcuts.keysReleased();
        auto *pulse = bar.item("copyPulse");
        QTRY_VERIFY((upright ? pulse->y() : pulse->x()) > 100);
        QCOMPARE(upright ? pulse->x() : pulse->y(), 0.0);
        emit bar.shortcuts.dragEnded();
        QCOMPARE(bar.warnings, QStringList());
    }

    void keysBrowseAndChoose() {
        Bar bar(12);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        QSignalSpy chosen(&bar.controller, &BarController::chosen);
        bar.controller.toggleHistory();
        QVERIFY(bar.window->grabsKeyboard());
        bar.window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(bar.window));
        for (int i = 0; i < 6; ++i)
            QTest::keyClick(bar.window, Qt::Key_Right);
        QCOMPARE(bar.item("rowList")->property("currentIndex").toInt(), 6);
        QTRY_VERIFY(bar.item("rowList")->property("contentX").toReal() > 0); // Scrolled to the older copy.
        QTest::keyClick(bar.window, Qt::Key_Down);
        QTRY_VERIFY(bar.item("gridList")->isVisible());
        QTest::keyClick(bar.window, Qt::Key_Return);
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.at(0).at(0).toInt(), 6);
        QVERIFY(!bar.window->grabsKeyboard());
        QCOMPARE(bar.warnings, QStringList());
    }

    void fiveCardsFitTheRow() {
        Bar bar(6);
        bar.controller.toggleHistory();
        auto *list = bar.item("rowList");
        const double cards = (list->property("contentWidth").toReal() + 8) / 6;
        QVERIFY(5 * cards - 8 <= list->width());
        QVERIFY(6 * cards - 8 > list->width());
    }

    void savingACopyStretchesTheStripBriefly() {
        Bar bar(1);
        bar.history->add("new");
        QCOMPARE(bar.window->inputArea().width(), 168);
        QTRY_COMPARE(bar.window->inputArea().width(), 120);
    }

    void aPulseInTheHighlightColorMovesOverTheBarDuringADrag() {
        Bar bar(1);
        const QColor highlight("#E85D9E");
        bar.settings.setAccentColor(highlight.name());
        QQuickItem *pulse = bar.item("copyPulse");
        QObject *gradient = pulse->property("gradient").value<QJSValue>().toQObject();
        QVERIFY(gradient);
        QCOMPARE(QQmlListReference(gradient, "stops").at(1)->property("color").value<QColor>(), highlight);
        emit bar.shortcuts.dragStarted(); // Still only a press, as with every click.
        QVERIFY(!pulse->isVisible());
        QCOMPARE(bar.window->inputArea().width(), 120);

        emit bar.shortcuts.dragMoved();
        QVERIFY(pulse->isVisible());
        QCOMPARE(bar.window->inputArea().width(), 168);
        QTRY_VERIFY(pulse->x() > 100); // To the right,
        QTRY_VERIFY(pulse->x() < 0);   // and back.
        emit bar.shortcuts.dragEnded();
        QVERIFY(!pulse->isVisible());
        QCOMPARE(bar.window->inputArea().width(), 120);

        // Without animations the bar itself lights up.
        bar.settings.setAnimateCopy(false);
        emit bar.shortcuts.dragMoved();
        QVERIFY(!pulse->isVisible());
        QTRY_COMPARE(bar.item("panel")->property("color").value<QColor>(), highlight);
        emit bar.shortcuts.dragEnded();
        QCOMPARE(bar.warnings, QStringList());
    }

    void theBarEatsADraggedCopyLetterByLetter() {
        Bar bar(1);
        auto *flight = bar.window->findChild<OverlayWindow *>("copyFlight");
        QVERIFY(flight && !flight->isVisible() && flight->ignoresPointer());
        emit bar.clipboard.selectionCopied("two words", QRect(100, 300, 180, 0));
        QVERIFY(flight->isVisible());
        QCOMPARE(bar.window->inputArea().width(), 168);
        const QList<QQuickItem *> letters = allVisual(flight->contentItem(), "flyingLetter");
        QCOMPARE(letters.size(), 8);
        const auto middle = [&](int i) { return letters.at(i)->mapToScene({letters.at(i)->width() / 2, letters.at(i)->height() / 2}); };
        // Each one starts where it is in the text, and they leave one after the other.
        QCOMPARE(middle(0), QPointF(110, 300));
        QCOMPARE(middle(7), QPointF(270, 300));
        QCOMPARE(letters.at(7)->opacity(), 0.0);
        auto *mouth = findVisual(flight->contentItem(), "mouth");
        QVERIFY(!mouth->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(middle(0).y() < middle(7).y(), 1000);
        QTRY_VERIFY(mouth->isVisible() && mouth->height() > 6);
        QCOMPARE(bar.window->inputArea().width(), 168);
        QTRY_VERIFY(!flight->isVisible());
        QCOMPARE(flight->property("text").toString(), QString());
        QVERIFY(!findVisual(flight->contentItem(), "flyingLetter"));

        // A next copy takes over from the one that still flies, and ends as usual.
        emit bar.clipboard.selectionCopied(QString(5000, 'x'), QRect(100, 300, 180, 200));
        QCOMPARE(allVisual(flight->contentItem(), "flyingLetter").size(), 60);
        emit bar.clipboard.selectionCopied("next", QRect(100, 300, 180, 0));
        QVERIFY(flight->isVisible());
        QTRY_VERIFY(!flight->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void draggedCopyFliesToTheBarAsACard() {
        Bar bar(1);
        bar.settings.setCopyStyle(Settings::Card);
        auto *flight = bar.window->findChild<OverlayWindow *>("copyFlight");
        QVERIFY(flight && !flight->isVisible() && flight->ignoresPointer());
        emit bar.clipboard.selectionCopied("dragged", QRect(100, 300, 200, 40));
        QVERIFY(flight->isVisible());
        auto *card = findVisual(flight->contentItem(), "flightCard");
        QCOMPARE(card->position(), QPointF(100, 300));
        QTRY_COMPARE(card->y(), 26.0);
        QTRY_VERIFY(!flight->isVisible());
        QCOMPARE(flight->property("text").toString(), QString());
        QCOMPARE(bar.warnings, QStringList());
    }

    void aCopyFromAnotherDeviceDropsOutOfTheBarAndMergesBack() {
        Bar bar(1);
        auto *arrival = bar.window->findChild<OverlayWindow *>("copyArrival");
        QVERIFY(arrival && !arrival->isVisible() && arrival->ignoresPointer());
        emit bar.devices.copyReceived("from the phone", false, DeviceKind::Phone, Qt::LeftEdge, "#E85D9E", QString());
        QVERIFY(arrival->isVisible());
        auto *picture = arrival->findChild<QQuickItem *>("arrivalPicture");
        QCOMPARE(picture->property("kind").toInt(), int(DeviceKind::Phone));
        // Its little bar stays at the top, wherever that phone has its handle.
        auto *pictureBar = arrival->findChild<QQuickItem *>("pictureBar");
        QVERIFY(pictureBar->width() > pictureBar->height() && pictureBar->y() < pictureBar->parentItem()->height() / 3);
        // And in the color of that phone.
        QCOMPARE(pictureBar->property("color").value<QColor>(), QColor("#E85D9E"));
        auto *card = arrival->findChild<QQuickItem *>("arrivalCard");
        QTRY_COMPARE(card->y(), 14.0);
        // The bar stays lit all the time, also as the card merges.
        QSignalSpy resized(bar.window, &OverlayWindow::inputAreaChanged);
        QCOMPARE(bar.window->inputArea().width(), 168);
        QTRY_VERIFY(!arrival->isVisible());
        QCOMPARE(bar.window->inputArea().width(), 168);
        QCOMPARE(resized.count(), 0);
        QTRY_COMPARE(bar.window->inputArea().width(), 120);

        emit bar.devices.privateCopyReceived("secret", DeviceKind::Laptop, Qt::TopEdge, QString(), QString());
        QVERIFY(arrival->isVisible());
        QCOMPARE(picture->property("kind").toInt(), int(DeviceKind::Laptop));
        // An older Clippie tells no color, so it gets the one of this device.
        QCOMPARE(pictureBar->property("color").value<QColor>(), bar.theme.accent());
        bar.controller.toggleHistory();
        QVERIFY(!arrival->isVisible()); // The bar it came out of is gone.
        bar.controller.close();

        // Of a friend's device the name matters, also for a copy that waited.
        emit bar.devices.copyReceived("from a friend", true, DeviceKind::Laptop, Qt::TopEdge, QString(), "Sam's laptop");
        QVERIFY(arrival->isVisible());
        QCOMPARE(arrival->findChild<QQuickItem *>("arrivalName")->property("text").toString(), QStringLiteral("Sam's laptop"));
        QTRY_VERIFY(card->width() > 72 && card->width() <= 240);
        QTRY_VERIFY(!arrival->isVisible());
        emit bar.devices.copyReceived("from the phone", false, DeviceKind::Phone, Qt::TopEdge, QString(), QString());
        QTRY_COMPARE(card->width(), 72.0);
        QCOMPARE(bar.warnings.join(u' '), QString());
    }

    void aCopyFromAnotherDeviceSlidesIntoTheOpenHistory_data() { everySideHasItsOwnLayout_data(); }
    void aCopyFromAnotherDeviceSlidesIntoTheOpenHistory() {
        QFETCH(Qt::Edge, side);
        Bar bar(6);
        bar.settings.setBarSide(side);
        bar.controller.setSide(side);
        bar.controller.toggleHistory();
        auto *arrival = bar.window->findChild<OverlayWindow *>("copyArrival");
        auto *card = arrival->findChild<QQuickItem *>("arrivalCard");
        auto *panel = bar.item("panel");
        QTRY_COMPARE(panel->size(), QSizeF(bar.window->inputArea().size()));
        emit bar.devices.copyReceived("from the phone", false, DeviceKind::Phone, side, QString(), QString());
        QVERIFY(arrival->isVisible());

        // Both windows are docked in the middle of the same edge.
        const auto placeOnEdge = [&](const OverlayWindow *window, const QQuickItem *item) {
            QPointF corner(window->width() / 2.0, window->height() / 2.0);
            if (side == Qt::LeftEdge)
                corner.setX(0);
            else if (side == Qt::RightEdge)
                corner.setX(window->width());
            else
                corner.setY(side == Qt::TopEdge ? 0 : window->height());
            return QRectF(item->position() - corner, item->size());
        };
        const auto isAtRest = [&] {
            const QRectF history = placeOnEdge(bar.window, panel), place = placeOnEdge(arrival, card);
            const double gap = side == Qt::RightEdge ? history.left() - place.right() : place.left() - history.right();
            // The offscreen screen is too narrow for a history along the edge with a card beside it.
            const bool touchesScreen = card->x() + card->width() == arrival->width();
            return card->width() == 72 && (gap == 8 || touchesScreen) && qAbs(place.center().y() - history.center().y()) <= 1;
        };
        QTRY_VERIFY(isAtRest());
        QVERIFY(QRectF({}, arrival->size()).contains(QRectF(card->position(), card->size())));

        // It follows the history when that shows more, and leaves with it.
        side == Qt::TopEdge      ? bar.controller.moveDown()
            : side == Qt::BottomEdge ? bar.controller.moveUp()
            : side == Qt::LeftEdge   ? bar.controller.moveRight()
                                     : bar.controller.moveLeft();
        QCOMPARE(bar.controller.mode(), BarController::Grid);
        QVERIFY(arrival->isVisible());
        QTRY_COMPARE(panel->size(), QSizeF(bar.window->inputArea().size()));
        QTRY_VERIFY(isAtRest());
        QTRY_VERIFY(!arrival->isVisible());
        QVERIFY(bar.controller.browsing());

        emit bar.devices.largeCopyArrived(DeviceKind::Phone, side, QString(), QString()); // An image.
        QVERIFY(arrival->isVisible());
        bar.controller.close();
        QVERIFY(!arrival->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void onlyACopyThatCanBePastedIsAnnounced() {
        Bar bar(1);
        auto *arrival = bar.window->findChild<OverlayWindow *>("copyArrival");
        emit bar.devices.copyReceived("missed while away", true, DeviceKind::Phone, Qt::TopEdge, QString(), QString());
        bar.clipboard.setPaused(true);
        emit bar.devices.copyReceived("while paused", false, DeviceKind::Phone, Qt::TopEdge, QString(), QString());
        bar.clipboard.setPaused(false);
        bar.settings.setAnimateCopy(false);
        emit bar.devices.copyReceived("without animations", false, DeviceKind::Phone, Qt::TopEdge, QString(), QString());
        QVERIFY(!arrival->isVisible());
        bar.settings.setAnimateCopy(true);
        emit bar.devices.copyReceived("from an unknown device", false, DeviceKind::Unknown, Qt::TopEdge, QString(), QString());
        QVERIFY(arrival->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void addsAFriendsDeviceInTheSettings() {
        QTemporaryDir folder;
        DeviceSync friendly({folder.path(), "Friend", 0, false, DeviceKind::Laptop});
        Bar bar(1);
        for (DeviceSync *device : {&bar.devices, &friendly})
            device->setDiscoverable(true);
        bar.controller.openSettings();
        QQuickWindow *settings = bar.settingsWindow();
        settings->resize(600, 2000);
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        openTab(settings, "tab-devices");
        const auto find = [&](const char *name) { return findVisual(settings->contentItem(), name); };
        QVERIFY(find("friendsText")->property("text").toString().startsWith("None yet"));
        bar.devices.deviceFound({friendly.id(), "Friend", QHostAddress::LocalHost, friendly.port()});
        QTRY_VERIFY(find("nearby-Friend") && find("nearbyAdd")->width() > 0);
        QTest::qWait(50);
        Bar::click(settings, find("nearbyAdd"));
        QTRY_VERIFY(find("nearbyFriend")->isVisible() && find("nearbyFriend")->width() > 0);
        QTest::qWait(50);
        Bar::click(settings, find("nearbyFriend"));
        QTRY_COMPARE(friendly.requestName(), QStringLiteral("Orko"));
        QVERIFY(friendly.pairingFriend());
        friendly.acceptRequest();
        QTRY_VERIFY(bar.devices.confirming());
        bar.devices.confirmAdding();
        QTRY_VERIFY(find("friend-Friend") && find("friendStatus")->property("text").toString() == "Connected");
        QCOMPARE(bar.devices.yours()->count(), 0);
        QVERIFY(find("friendsText")->property("text").toString().contains("Ctrl+Alt+Shift"));

        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        emit bar.shortcuts.keysHeld({});
        QVERIFY(findVisual(hints->contentItem(), "hintShare")->isVisible());
        emit bar.shortcuts.keysReleased();

        QTest::qWait(50);
        Bar::click(settings, find("friendRemove"));
        QCOMPARE(bar.devices.friends()->count(), 1); // It asks first.
        QTest::qWait(50);
        Bar::click(settings, find("friendRemove"));
        QCOMPARE(bar.devices.friends()->count(), 0);
        QCOMPARE(bar.warnings, QStringList());
    }

    void holdingTheKeysShowsWhatTheyDo() {
        Bar bar(7);
        bar.shortcuts.take({"2", "V"});
        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        QVERIFY(hints && !hints->isVisible() && hints->ignoresPointer() && !hints->grabsKeyboard());
        const auto find = [&](const char *name) { return findVisual(hints->contentItem(), name); };
        emit bar.shortcuts.keysHeld({});
        QVERIFY(hints->isVisible());
        QCOMPARE(find("hint-1")->property("preview").toString(), QStringLiteral("clip 7"));
        QCOMPARE(find("hint-5")->property("preview").toString(), QStringLiteral("clip 3"));
        QVERIFY(!find("hint-2") && !find("hint-6")); // One is used elsewhere, the other does not fit.
        QCOMPARE(find("hintOlder")->property("key").toString(), QStringLiteral("6–7"));
        QVERIFY(find("hintDrag")->isVisible() && !find("hintHistory")->isVisible());
        QVERIFY(!find("hintShare")->isVisible()); // Nobody to share with.
        QTRY_COMPARE(find("hintsPanel")->opacity(), 1.0);
        QVERIFY(find("hintsPanel")->x() >= 0);
        bar.history->add("just arrived");
        QCOMPARE(find("hint-1")->property("preview").toString(), QStringLiteral("just arrived"));
        emit bar.shortcuts.keysReleased();
        QTRY_VERIFY(!hints->isVisible());
        QVERIFY(!find("hint-1")); // No text is kept.

        emit bar.shortcuts.keysHeld({});
        bar.controller.toggleHistory(); // Shows the same copies.
        QTRY_VERIFY(!hints->isVisible());
        emit bar.shortcuts.keysHeld({});
        QVERIFY(!hints->isVisible());
        bar.controller.close();
        bar.settings.setShowHints(false);
        emit bar.shortcuts.keysHeld({});
        QVERIFY(!hints->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void holdingTheShareKeysShowsWhatCanBeShared() {
        Bar bar(7);
        bar.shortcuts.take({"1", Shortcuts::shareName(2)});
        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        const auto find = [&](const char *name) { return findVisual(hints->contentItem(), name); };
        emit bar.shortcuts.shareKeysHeld({});
        QVERIFY(hints->isVisible() && find("hintSharing")->isVisible());
        QVERIFY(find("hint-1") && !find("hint-2")); // Only what is taken for sharing counts here.
        QCOMPARE(find("hintOlder")->property("key").toString(), QStringLiteral("6–7"));
        for (const char *other : {"hintBar", "hintHistory", "hintDrag", "hintShare"})
            QVERIFY(!find(other)->isVisible());
        emit bar.shortcuts.keysReleased();
        QTRY_VERIFY(!hints->isVisible());

        emit bar.shortcuts.shareKeysHeld({});
        emit bar.shortcuts.shareRequested(8); // No such copy, and nobody tells of the keys any more.
        QTRY_VERIFY(!hints->isVisible());

        // The usual keys show the usual pop-up again.
        emit bar.shortcuts.shareKeysHeld({});
        emit bar.shortcuts.keysReleased();
        emit bar.shortcuts.keysHeld({});
        QVERIFY(!find("hintSharing")->isVisible() && find("hintBar")->isVisible());
        QVERIFY(!find("hint-1") && find("hint-2"));
        emit bar.shortcuts.keysReleased();
        QTRY_VERIFY(!hints->isVisible());

        bar.controller.openShare(); // The devices are on the screen already.
        emit bar.shortcuts.shareKeysHeld({});
        QVERIFY(!hints->isVisible());
        bar.controller.close();
        bar.settings.setShowHints(false);
        emit bar.shortcuts.shareKeysHeld({});
        QVERIFY(!hints->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void privateCopiesStayHiddenEverywhere() {
        Bar bar(1);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        bar.history->addPrivate("hunter2");
        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        const auto hint = [&] { return findVisual(hints->contentItem(), "hint-1"); };
        const auto details = [](QQuickItem *card) { return findVisual(card, "copyDetails")->property("text").toString(); };
        // Everything written on a card, whether it shows or not.
        const std::function<QString(QQuickItem *)> textsOf = [&](QQuickItem *item) {
            QString texts = item->property("text").toString() + item->property("preview").toString();
            for (QQuickItem *child : item->childItems())
                texts += u'|' + textsOf(child);
            return texts;
        };

        emit bar.shortcuts.keysHeld({});
        QVERIFY(findVisual(hint(), "hiddenText")->isVisible());
        QVERIFY(details(hint()).startsWith("7 characters · "));
        QVERIFY(!textsOf(hints->contentItem()).contains("hunter2"));
        emit bar.shortcuts.pasteRequested(0, QRect(100, 200, 400, 300));
        QVERIFY(!findVisual(hints->contentItem(), "pasteLetters")); // Its letters are for nobody to see.
        QVERIFY(findVisual(hints->contentItem(), "pasteFlight")->property("numberOnly").toBool());
        QTRY_VERIFY(!hints->isVisible());

        const auto firstCard = [&](const char *list) {
            QQuickItem *card = nullptr;
            QMetaObject::invokeMethod(bar.item(list), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, card), Q_ARG(int, 0));
            return card;
        };
        bar.controller.toggleHistory();
        QTRY_VERIFY(firstCard("rowList") && findVisual(firstCard("rowList"), "hiddenText")->isVisible());
        QVERIFY(details(firstCard("rowList")).startsWith("7 characters · "));
        bar.settings.setShowPrivateLength(false);
        QVERIFY(!details(firstCard("rowList")).contains("character") && !details(firstCard("rowList")).isEmpty());
        QVERIFY(!textsOf(bar.window->contentItem()).contains("hunter2"));
        bar.controller.moveDown();
        QTRY_VERIFY(firstCard("gridList") && findVisual(firstCard("gridList"), "hiddenText")->isVisible());
        QVERIFY(!details(firstCard("gridList")).contains("character"));
        bar.controller.close();
        emit bar.shortcuts.keysHeld({});
        QVERIFY(!details(hint()).contains("character") && !details(hint()).isEmpty());
        QCOMPARE(bar.warnings, QStringList());
    }

    void imagesShowTheirPreview() {
        Bar bar(1);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        bar.history->addImage(*ClipImage::check(Pictures::plain(300, 200)));
        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        const auto details = [](QQuickItem *card) { return findVisual(card, "copyDetails")->property("text").toString(); };
        const auto isShown = [](QQuickItem *card) {
            QQuickItem *preview = findVisual(card, "imagePreview");
            return preview->isVisible() && preview->implicitWidth() == 300;
        };
        emit bar.shortcuts.keysHeld({});
        QVERIFY(isShown(findVisual(hints->contentItem(), "hint-1")));
        QVERIFY(!findVisual(findVisual(hints->contentItem(), "hint-2"), "imagePreview")->isVisible());
        // It has no letters, so it flies as the card itself.
        emit bar.shortcuts.pasteRequested(0, QRect(100, 200, 400, 300));
        QVERIFY(!findVisual(hints->contentItem(), "pasteLetters"));
        QVERIFY(isShown(findVisual(hints->contentItem(), "pasteFlight")));
        QTRY_VERIFY(!hints->isVisible());

        const auto card = [&](const char *list, int index) {
            QQuickItem *found = nullptr;
            QMetaObject::invokeMethod(bar.item(list), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, found), Q_ARG(int, index));
            return found;
        };
        bar.controller.toggleHistory();
        QTRY_VERIFY(card("rowList", 0) && isShown(card("rowList", 0)));
        QVERIFY(details(card("rowList", 0)).startsWith("300 × 200 · "));
        QVERIFY(!findVisual(card("rowList", 1), "imagePreview")->isVisible());
        bar.controller.moveDown();
        QTRY_VERIFY(card("gridList", 0) && isShown(card("gridList", 0)));
        QCOMPARE(bar.warnings, QStringList());
    }

    void filesShowTheirNamesAndSize() {
        Bar bar(1);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        QLocale::setDefault(QLocale::C);
#ifdef Q_OS_WIN
        const QString folder = "C:/Users/me/";
#else
        const QString folder = "/home/me/";
#endif
        ClipFiles files = *ClipFiles::fromPaths({folder + "&amp; a.txt", folder + "b.txt"});
        files.size = 1536;
        bar.history->addFiles(files);
        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        const auto details = [](QQuickItem *card) { return findVisual(card, "copyDetails")->property("text").toString(); };
        const auto isShown = [](QQuickItem *card) {
            return findVisual(card, "fileSymbol")->isVisible() && card->property("preview").toString() == "&amp; a.txt\nb.txt";
        };
        emit bar.shortcuts.keysHeld({});
        QVERIFY(isShown(findVisual(hints->contentItem(), "hint-1")));
        QVERIFY(!findVisual(findVisual(hints->contentItem(), "hint-2"), "fileSymbol")->isVisible());
        // The files are pasted and not their names, so no letters fly.
        emit bar.shortcuts.pasteRequested(0, QRect(100, 200, 400, 300));
        QVERIFY(!findVisual(hints->contentItem(), "pasteLetters"));
        QVERIFY(isShown(findVisual(hints->contentItem(), "pasteFlight")));
        QTRY_VERIFY(!hints->isVisible());

        const auto card = [&](const char *list) {
            QQuickItem *found = nullptr;
            QMetaObject::invokeMethod(bar.item(list), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, found), Q_ARG(int, 0));
            return found;
        };
        bar.controller.toggleHistory();
        QTRY_VERIFY(card("rowList") && isShown(card("rowList")));
        QVERIFY2(details(card("rowList")).startsWith("2 files · 1.5 kB · "), qPrintable(details(card("rowList"))));
        bar.controller.moveDown();
        QTRY_VERIFY(card("gridList") && isShown(card("gridList")));
        QCOMPARE(bar.warnings, QStringList());
    }

    void withoutCopiesTheHeldKeysStillExplainThemselves() {
        Bar bar(0);
        emit bar.shortcuts.keysHeld({});
        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        QVERIFY(hints->isVisible() && findVisual(hints->contentItem(), "hintsEmpty")->isVisible());
        QVERIFY(findVisual(hints->contentItem(), "hintHistory")->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void aPasteFliesInLetterByLetter() {
        Bar bar(3);
        const QRect target(100, 200, 400, 300);
        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        const auto letters = [&] { return allVisual(hints->contentItem(), "flyingLetter"); };
        const auto middle = [](QQuickItem *letter) { return letter->mapToScene({letter->width() / 2, letter->height() / 2}); };
        // Out of the bar, to the middle of the window.
        emit bar.shortcuts.pasteRequested(1, target);
        QVERIFY(hints->isVisible() && !findVisual(hints->contentItem(), "pasteFlight"));
        QCOMPARE(letters().size(), 5); // "clip 2"
        QCOMPARE(letters().constLast()->property("text").toString(), QStringLiteral("2"));
        QCOMPARE(middle(letters().constFirst()), QPointF(hints->width() / 2, 29));
        QTRY_COMPARE(middle(letters().constFirst()), QPointF(300, 350));
        QTRY_VERIFY(!hints->isVisible());

        // Out of its card in the pop-up.
        emit bar.shortcuts.keysHeld(target);
        QTRY_COMPARE(findVisual(hints->contentItem(), "hintsPanel")->opacity(), 1.0);
        QQuickItem *card = findVisual(hints->contentItem(), "hint-1");
        const QRectF place = card->mapRectToScene(card->property("textArea").toRectF());
        emit bar.shortcuts.pasteRequested(0, target);
        QCOMPARE(letters().size(), 5);
        for (QQuickItem *letter : letters())
            QVERIFY(place.adjusted(-1, -1, 1, 1).contains(middle(letter)));
        emit bar.shortcuts.pasteRequested(1, target); // A second one, without letting go.
        QCOMPARE(letters().size(), 10);
        QTRY_VERIFY(!hints->isVisible());
        QVERIFY(letters().isEmpty());

        // The pop-up stays until the last letter of a long text has left it.
        bar.history->add("x");
        bar.history->add(QString(300, 'x'));
        emit bar.shortcuts.keysHeld(target);
        QTRY_COMPARE(findVisual(hints->contentItem(), "hintsPanel")->opacity(), 1.0);
        card = findVisual(hints->contentItem(), "hint-1");
        const QRectF cardPlace(card->mapToScene({0, 0}), card->size());
        emit bar.shortcuts.pasteRequested(0, target);
        // Only what the card shows of it flies.
        QVERIFY(letters().size() > 30 && letters().size() <= 60);
        for (QQuickItem *letter : letters())
            QVERIFY(cardPlace.contains(middle(letter)));
        QTRY_VERIFY(letters().at(letters().size() / 2)->opacity() > 0);
        QCOMPARE(findVisual(hints->contentItem(), "hintsPanel")->opacity(), 1.0);
        QTRY_VERIFY(letters().constLast()->opacity() > 0);
        QTRY_COMPARE(findVisual(hints->contentItem(), "hintsPanel")->opacity(), 0.0);
        QTRY_VERIFY(!hints->isVisible());

        // A short text is done before a long one that left earlier.
        emit bar.shortcuts.pasteRequested(0, target);
        emit bar.shortcuts.pasteRequested(1, target);
        QCOMPARE(letters().size(), 61);
        QTRY_COMPARE(letters().size(), 60);
        QTRY_VERIFY(!hints->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void aPasteFliesIntoTheWindowAsACard() {
        Bar bar(3);
        bar.settings.setPasteStyle(Settings::Card);
        const QRect target(100, 200, 400, 300);
        auto *hints = bar.window->findChild<OverlayWindow *>("keyHints");
        const auto flight = [&] { return findVisual(hints->contentItem(), "pasteFlight"); };
        const auto middle = [&] { return flight()->mapToScene({flight()->width() / 2, flight()->height() / 2}); };
        // Before the pop-up: only the number, out of the bar.
        emit bar.shortcuts.pasteRequested(1, target);
        QVERIFY(hints->isVisible() && flight());
        QCOMPARE(flight()->property("number").toInt(), 2);
        QCOMPARE(flight()->property("preview").toString(), QString());
        QCOMPARE(findVisual(hints->contentItem(), "hintsPanel")->opacity(), 0.0);
        QCOMPARE(bar.window->inputArea().width(), 168);
        QVERIFY(middle().y() < 60);
        QCOMPARE(middle().x(), hints->width() / 2.0); // Also the first time the window shows.
        QTRY_COMPARE(middle(), QPointF(300, 350));
        QTRY_VERIFY(!hints->isVisible());

        // From the pop-up: the card itself.
        emit bar.shortcuts.keysHeld(target);
        QTRY_COMPARE(findVisual(hints->contentItem(), "hintsPanel")->opacity(), 1.0);
        QQuickItem *card = findVisual(hints->contentItem(), "hint-1");
        const QPointF place = card->mapToScene({0, 0});
        emit bar.shortcuts.pasteRequested(0, target);
        QCOMPARE(flight()->property("preview").toString(), QStringLiteral("clip 3"));
        QCOMPARE(flight()->property("from").toRectF().topLeft(), place);
        QCOMPARE(card->opacity(), 0.0);
        emit bar.shortcuts.pasteRequested(1, target);
        QTRY_VERIFY(!hints->isVisible());
        QVERIFY(!flight());

        emit bar.shortcuts.pasteRequested(5, target); // There is no sixth copy.
        emit bar.shortcuts.pasteRequested(0, {}); // No window to fly to.
        bar.settings.setAnimatePaste(false);
        emit bar.shortcuts.pasteRequested(0, target);
        QVERIFY(!hints->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void withoutAnimationsTheBarJumpsAndNothingFlies() {
        Bar bar(1);
        bar.settings.setAnimateBar(false);
        bar.settings.setAnimateCopy(false);
        bar.controller.setHovered(true);
        QTRY_COMPARE_WITH_TIMEOUT(bar.item("panel")->height(), double(bar.window->inputArea().height()), 60);
        emit bar.clipboard.selectionCopied("dragged", QRect(100, 300, 200, 40));
        QVERIFY(!bar.window->findChild<OverlayWindow *>("copyFlight")->isVisible());
    }

    void settingsWindowChangesEverySetting() {
        Bar bar(1);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        bar.controller.setHovered(true);
        QTRY_COMPARE(bar.item("panel")->width(), double(bar.window->inputArea().width()));
        bar.click("settingsButton");
        QCOMPARE(bar.controller.mode(), BarController::Strip);
        QQuickWindow *window = bar.settingsWindow();
        QVERIFY(window && window->isVisible() && !window->transientParent());
        window->resize(600, 2000); // Everything in view, so every control can be clicked.
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const auto find = [window](const char *name) {
            auto *item = window->findChild<QQuickItem *>(name);
            return item ? item : findVisual(window->contentItem(), name);
        };
        Bar::click(window, find("language-nl"));
        QCOMPARE(bar.settings.language(), QStringLiteral("nl"));
        Bar::click(window, find("autostartSwitch"));
        QVERIFY(bar.autostart.enabled());
        Bar::click(window, find("showPrivateLengthSwitch"));
        QVERIFY(!bar.settings.showPrivateLength());
        Bar::click(window, find("keepPrivateSwitch"));
        QVERIFY(!bar.settings.keepPrivate() && !find("showPrivateLengthSwitch")->isEnabled());
        openTab(window, "tab-appearance");
        // The line slides along and ends centered under the opened tab.
        const auto center = [&](const char *name) {
            QQuickItem *item = findVisual(window->contentItem(), name);
            return item->mapToScene(QPointF(item->width() / 2, 0)).x();
        };
        QTRY_VERIFY(qAbs(center("slidingLine") - center("tab-appearance")) < 1);
        Bar::click(window, find("barSide-right"));
        QCOMPARE(bar.settings.barSide(), Qt::RightEdge);
        QCOMPARE(bar.window->edge(), Qt::RightEdge);
        Bar::click(window, find("barSide-top"));
        QCOMPARE(bar.window->edge(), Qt::TopEdge);
        for (const char *flies : {"copyStyle", "pasteStyle"}) {
            for (const char *style : {"style-card", "style-letters", "style-card"}) {
                QQuickItem *choice = findVisual(find(flies), style);
                Bar::click(window, choice);
                QVERIFY(choice->property("chosen").toBool());
                // The example plays, and stops by itself once the pointer is elsewhere.
                QVERIFY(findVisual(choice, "previewFlight")->property("active").toBool());
            }
        }
        QCOMPARE(bar.settings.copyStyle(), Settings::Card);
        QCOMPARE(bar.settings.pasteStyle(), Settings::Card);
        QTest::mouseMove(window, QPoint(1, 1));
        for (QQuickItem *example : allVisual(window->contentItem(), "previewFlight"))
            QTRY_VERIFY(!example->property("active").toBool());
        QTest::qWait(1100);
        for (QQuickItem *example : allVisual(window->contentItem(), "previewFlight"))
            QVERIFY(!example->property("active").toBool());
        Bar::click(window, find("animateBarSwitch"));
        Bar::click(window, find("animateCopySwitch"));
        Bar::click(window, find("animatePasteSwitch"));
        Bar::click(window, find("animateTypingSwitch"));
        QVERIFY(!bar.settings.animateBar() && !bar.settings.animateCopy() && !bar.settings.animateTyping());
        QVERIFY(!bar.settings.animatePaste());
        QVERIFY(!findVisual(find("copyStyle"), "style-letters")->isEnabled());

        openTab(window, "tab-shortcuts");
        QVERIFY(!find("modifier-CTRL")->isEnabled()); // Two keys is the minimum.
        Bar::click(window, find("modifier-SUPER"));
        Bar::click(window, find("modifier-CTRL"));
        QCOMPARE(bar.settings.modifiers(), QStringList({"SUPER", "ALT"}));
        QVERIFY(find("shortcutSummary")->property("text").toString().contains("+Alt+V"));
        Bar::click(window, find("showHintsSwitch"));
        QVERIFY(!bar.settings.showHints());
        QVERIFY(!bar.settings.copyEveryDrag()); // Replaces the clipboard often, so the user has to choose it.
        Bar::click(window, find("copyEveryDragSwitch"));
        QVERIFY(bar.settings.copyEveryDrag());

        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        // Both keys have the same pop-up, and only the open one is in the window.
        const auto popup = [&](const char *name) { return findVisual(window->contentItem(), name); };
        const auto open = [&](const char *picker) {
            Bar::click(window, findVisual(find(picker), "keyButton"));
            QTRY_VERIFY(popup("keyCatcher") && popup("keyCatcher")->hasActiveFocus());
        };
        const auto closed = [&] { return !popup("keyCatcher") || !popup("keyCatcher")->isVisible(); };
        open("historyKey");
        for (const int unusable : {Qt::Key_1, Qt::Key_F5, Qt::Key_Tab, Qt::Key_Down}) { // The last one opens the bar.
            QTest::keyClick(window, Qt::Key(unusable));
            QVERIFY(popup("keyProblem")->property("text").toString().startsWith(u'⚠') && !closed());
        }
        QTest::keyClick(window, Qt::Key_Control);
        QVERIFY(!closed());
        QCOMPARE(bar.settings.historyKey(), QStringLiteral("V"));
        QTest::keyClick(window, Qt::Key_B);
        QCOMPARE(bar.settings.historyKey(), QStringLiteral("B"));
        QTRY_VERIFY(closed());
        open("barKey");
        QTest::keyClick(window, Qt::Key_Space);
        QCOMPARE(bar.settings.barKey(), QStringLiteral("Space"));
        QTest::qWait(50);
        QVERIFY(closed()); // Letting go of Space does not press the button again.
        QCOMPARE(findVisual(find("barKey"), "keyButton")->property("text").toString(), bar.shortcuts.keyLabel("Space"));
        open("barKey");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(closed());
        open("barKey");
        Bar::click(window, popup("keyCancel"));
        QTRY_VERIFY(closed());
        QVERIFY(window->isVisible());
        QCOMPARE(bar.settings.barKey(), QStringLiteral("Space"));

        openTab(window, "tab-appearance");
        QQuickItem *color = findVisual(find("barColor"), "customColor");
        Bar::click(window, color);
        for (const char key : QByteArray("#12ab"))
            QTest::keyClick(window, key);
        QCOMPARE(bar.settings.barColor(), QString());
        QVERIFY(!findVisual(find("barColor"), "colorError")->isVisible()); // Not while still typing.
        QTest::keyClick(window, Qt::Key_Tab);
        QTRY_VERIFY(findVisual(find("barColor"), "colorError")->isVisible());
        Bar::click(window, color);
        QTest::keyClick(window, Qt::Key_End);
        for (const char key : QByteArray("34"))
            QTest::keyClick(window, key);
        QCOMPARE(bar.settings.barColor(), QStringLiteral("#12AB34"));
        QCOMPARE(bar.item("panel")->property("color").value<QColor>(), QColor("#12AB34"));
        // The list shows the typed color as custom, and offers the theme's color again.
        QQuickItem *dropdown = findVisual(find("barColor"), "colorDropdown");
        QCOMPARE(dropdown->property("currentIndex").toInt(), -1);
        Bar::click(window, dropdown);
        QTRY_VERIFY(findVisual(window->contentItem(), "themeColor"));
        QTest::qWait(50);
        // One step of the wheel moves the list as far as a page, and back.
        QQuickItem *list = findVisual(window->contentItem(), "colorList");
        const QPoint over = list->mapToScene(QPointF(list->width() / 2, list->height() / 2)).toPoint();
        const qreal top = list->property("contentY").toReal();
        QTest::wheelEvent(window, over, {0, -120});
        QTRY_COMPARE(list->property("contentY").toReal(), top + 120);
        QTest::wheelEvent(window, over, {0, 120});
        QTRY_COMPARE(list->property("contentY").toReal(), top);
        Bar::click(window, findVisual(window->contentItem(), "themeColor"));
        QCOMPARE(bar.settings.barColor(), QString());
        QCOMPARE(color->property("text").toString(), QString());

        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!bar.settingsWindow());
        bar.controller.openSettings();
        QVERIFY(bar.settingsWindow());
        QCOMPARE(bar.warnings, QStringList());
    }

    void theSettingsShowTheInstalledVersion() {
        QCoreApplication::setApplicationVersion(QStringLiteral("9.8.7"));
        Bar bar(1);
        bar.controller.openSettings();
        QQuickWindow *window = bar.settingsWindow();
        QVERIFY(window);
        QCOMPARE(findVisual(window->contentItem(), "versionText")->property("text").toString(),
                 QStringLiteral("Version 9.8.7"));
        QCOMPARE(bar.warnings, QStringList());
    }

    void theSettingsCanQuitClippie() {
        Bar bar(1);
        // Clippie itself ends on this signal, and the test must not.
        QObject::disconnect(&bar.engine, &QQmlEngine::quit, nullptr, nullptr);
        QSignalSpy quit(&bar.engine, &QQmlEngine::quit);
        bar.controller.openSettings();
        QQuickWindow *window = bar.settingsWindow();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        Bar::click(window, findVisual(window->contentItem(), "quitButton"));
        QCOMPARE(quit.count(), 1);
        QCOMPARE(bar.warnings, QStringList());
    }

    void theArrowKeysGoAlongTheTabs() {
        Bar bar(1);
        bar.controller.openSettings();
        QQuickWindow *window = bar.settingsWindow();
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        const auto find = [&](const char *name) { return findVisual(window->contentItem(), name); };
        QVERIFY(find("autostartSwitch") && !find("shortcutSummary"));
        QTest::keyClick(window, Qt::Key_Tab);
        QVERIFY(find("tab-general")->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Left); // Around to the last one.
        QVERIFY(find("tab-shortcuts")->hasActiveFocus());
        QVERIFY(find("shortcutSummary") && !find("autostartSwitch"));
        QTest::keyClick(window, Qt::Key_Tab); // Into the page, past the other tabs.
        QVERIFY(find("modifier-SUPER")->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!bar.settingsWindow());
        QCOMPARE(bar.warnings, QStringList());
    }

    void aTabIsMarkedWhileItNeedsAttention() {
        QTemporaryDir folder;
        DeviceSync wiz({folder.path(), "Wiz", 0, false});
        Bar orko(1);
        for (DeviceSync *device : {&orko.devices, &wiz})
            device->setDiscoverable(true);
        orko.controller.openSettings();
        QQuickWindow *settings = orko.settingsWindow();
        settings->resize(600, 2000);
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        const auto find = [&](const char *name) { return findVisual(settings->contentItem(), name); };
        const auto marked = [&](const char *tab) { return findVisual(find(tab), "tabMarker")->isVisible(); };
        const auto askFromAnotherTab = [&] {
            openTab(settings, "tab-devices");
            orko.devices.deviceFound({wiz.id(), "Wiz", QHostAddress::LocalHost, wiz.port()});
            orko.devices.add(wiz.id());
            openTab(settings, "tab-general");
        };

        askFromAnotherTab();
        QTRY_COMPARE(wiz.requestName(), QStringLiteral("Orko"));
        QVERIFY(!marked("tab-devices")); // It is the other device's turn.
        wiz.acceptRequest();
        QTRY_VERIFY(marked("tab-devices"));
        QVERIFY(find("tab-devices")->property("marked").toBool() && !marked("tab-shortcuts"));
        openTab(settings, "tab-devices");
        QVERIFY(!marked("tab-devices")); // The page itself shows it now.
        QTRY_VERIFY(find("nearbyConfirm") && find("nearbyConfirm")->isVisible());
        Bar::click(settings, find("nearbyConfirm"));
        QTRY_COMPARE(orko.devices.yours()->count(), 1);

        orko.devices.remove(wiz.id());
        QTRY_COMPARE(wiz.yours()->count(), 0);
        askFromAnotherTab();
        QTRY_COMPARE(wiz.requestName(), QStringLiteral("Orko"));
        wiz.declineRequest();
        QTRY_VERIFY(marked("tab-devices"));
        openTab(settings, "tab-devices");
        openTab(settings, "tab-general");
        QVERIFY(!marked("tab-devices")); // Seen, though the text is still there.
        QCOMPARE(orko.warnings, QStringList());
    }

    void theSettingsScrollTheFullDistance() {
        Bar bar(1);
        bar.controller.openSettings();
        QQuickWindow *window = bar.settingsWindow();
        window->resize(600, 320);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        openTab(window, "tab-appearance");
        QQuickItem *page = findVisual(window->contentItem(), "settingsPage");
        const auto place = [page] { return page->property("contentY").toReal(); };
        const QPointF pointer(300, 160);
        for (int step = 0; step < 3; ++step) // Faster than the page can follow.
            QTest::wheelEvent(window, pointer, {0, -50});
        QTRY_COMPARE(place(), 150.0);
        QTest::wheelEvent(window, pointer, {0, 60});
        QTRY_COMPARE(place(), 90.0);
        QTest::wheelEvent(window, pointer, {0, 12000});
        QTRY_COMPARE(place(), 0.0);
        QTest::wheelEvent(window, pointer, {0, -120000});
        QTRY_COMPARE(place(), page->property("contentHeight").toReal() - page->height());
        openTab(window, "tab-shortcuts");
        QCOMPARE(place(), 0.0); // Another page starts at its top.
        QCOMPARE(bar.warnings, QStringList());
    }

    void addsAndManagesADeviceInTheSettings() {
        QTemporaryDir folder;
        DeviceSync wiz({folder.path(), "Wiz", 0, false, DeviceKind::Laptop});
        Bar orko(1);
        for (DeviceSync *device : {&orko.devices, &wiz})
            device->setDiscoverable(true);
        orko.controller.openSettings();
        QQuickWindow *settings = orko.settingsWindow();
        settings->resize(600, 2000);
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        openTab(settings, "tab-devices");
        const auto find = [&](const char *name) { return findVisual(settings->contentItem(), name); };
        const auto text = [&](const char *name) { return find(name) ? find(name)->property("text").toString() : QString(); };

        orko.devices.deviceFound({wiz.id(), "Wiz", QHostAddress::LocalHost, wiz.port()});
        QTRY_VERIFY(find("nearby-Wiz") && find("nearbyAdd")->width() > 0);
        QTest::qWait(50);
        Bar::click(settings, find("nearbyAdd"));
        QTRY_VERIFY(find("nearbyMine")->isVisible());
        QVERIFY(wiz.requestName().isEmpty()); // First it has to know whose it is.
        QTest::qWait(50);
        Bar::click(settings, find("nearbyMine"));
        QTRY_COMPARE(wiz.requestName(), QStringLiteral("Orko"));
        QTRY_VERIFY(text("nearbyCode").contains(wiz.pairingCode()));

        wiz.acceptRequest();
        QTRY_VERIFY(find("nearbyConfirm") && find("nearbyConfirm")->isVisible());
        QVERIFY(text("nearbyCode").contains("Does it really show " + wiz.pairingCode()));
        QVERIFY(text("nearbyCode").contains(wiz.pairingFriend() ? "only what you share" : "everything you copy"));
        QCOMPARE(orko.devices.yours()->count() + wiz.yours()->count(), 0);
        QTest::qWait(50);
        Bar::click(settings, find("nearbyConfirm"));
        QTRY_COMPARE(text("deviceStatus"), QStringLiteral("Connected"));
        QCOMPARE(find("devicePicture")->property("kind").toInt(), int(DeviceKind::Laptop));
        QVERIFY(find("devicePicture")->property("lit").toBool());
        wiz.setAccent("#3FB97F");
        QTRY_COMPARE(find("pictureBar")->property("color").value<QColor>(), QColor("#3FB97F"));
        const auto middle = [&](const char *name) { return find(name)->mapToScene({0, find(name)->height() / 2}).y(); };
        QTRY_COMPARE(middle("deviceRemove"), middle("deviceSync"));
        QCOMPARE(middle("devicePicture"), middle("deviceSync"));
        QVERIFY(!orko.settings.sharePrivate() && !find("deviceSharesPrivate")->isVisible());
        QVERIFY(find("sharePrivateText")->property("text").toString().contains(
            QString::number(ClipboardMonitor::PrivateTextMs / 1000)));
        QTest::qWait(50);
        Bar::click(settings, find("sharePrivateSwitch"));
        QVERIFY(orko.settings.sharePrivate());
        QTRY_VERIFY(find("deviceSharesPrivate")->isVisible());
        QTest::qWait(50);
        Bar::click(settings, find("deviceSharesPrivate"));
        const auto yours = orko.devices.yours();
        QCOMPARE(yours->data(yours->index(0), DeviceList::SharesPrivateRole), QVariant(false));
        QVERIFY(!orko.settings.shareFiles());
        QVERIFY(text("shareFilesText").contains(QStringLiteral("%1 MB").arg(FilesReader::MaxBytes / 1024 / 1024))
                && text("shareFilesText").contains(QStringLiteral("%1 hours").arg(ReceivedFiles::KeptHours)));
        QTest::qWait(50);
        Bar::click(settings, find("shareFilesSwitch"));
        QVERIFY(orko.settings.shareFiles());
        Bar::click(settings, find("deviceSync"));
        QTRY_COMPARE(wiz.yours()->data(wiz.yours()->index(0), DeviceList::StatusRole).toInt(), int(DeviceList::TurnedOffThere));
        QCOMPARE(text("deviceStatus"), QStringLiteral("Sync is turned off"));
        Bar::click(settings, find("deviceRemove"));
        QCOMPARE(orko.devices.yours()->count(), 1); // It asks first.
        QTest::qWait(50);
        Bar::click(settings, find("deviceRemove"));
        QCOMPARE(orko.devices.yours()->count(), 0);
        QCOMPARE(orko.warnings, QStringList());
    }

    // Has `friendly` as a friend's device of `bar`, and connected.
    static void befriend(Bar &bar, DeviceSync &friendly, const QString &name = QStringLiteral("Friend")) {
        for (DeviceSync *device : {&bar.devices, &friendly})
            device->setDiscoverable(true);
        bar.devices.deviceFound({friendly.id(), name, QHostAddress::LocalHost, friendly.port()});
        bar.devices.addFriend(friendly.id());
        QTRY_COMPARE(friendly.requestName(), QStringLiteral("Orko"));
        friendly.acceptRequest();
        QTRY_VERIFY(bar.devices.confirming());
        bar.devices.confirmAdding();
        const auto connected = [](DeviceSync &device) {
            const QList<DeviceEntry> &friends = device.friends()->devices();
            return !friends.isEmpty() && std::all_of(friends.begin(), friends.end(), [](const DeviceEntry &entry) {
                return entry.status == DeviceList::Connected;
            });
        };
        QTRY_VERIFY(connected(bar.devices) && connected(friendly));
    }

    void aNumberKeepsMeaningTheSameDevice() {
        QTemporaryDir folder, otherFolder;
        DeviceSync friendly({folder.path(), "Friend", 0, false}), anna({otherFolder.path(), "Anna", 0, false});
        QSignalSpy received(&friendly, &DeviceSync::copyReceived), receivedByAnna(&anna, &DeviceSync::copyReceived);
        Bar bar(1);
        befriend(bar, friendly);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        QVERIFY(bar.sharePicker->start(0));
        bar.controller.openShare();
        befriend(bar, anna, "Anna");
        QCOMPARE(bar.devices.friends()->devices().at(0).name, QStringLiteral("Anna")); // By name in the settings.
        const auto lines = [&bar] { return bar.sharePicker->devices()->devices(); };
        QCOMPARE(lines().size(), 2);
        QCOMPARE(lines().at(0).id, friendly.id());
        QCOMPARE(lines().at(1).id, anna.id());

        friendly.remove(bar.devices.id());
        QTRY_COMPARE(bar.devices.friends()->count(), 1);
        QCOMPARE(lines().at(0).status, int(DeviceList::Gone));
        const auto part = [&bar](const char *name) { return findVisual(bar.window->contentItem(), name); };
        QTRY_VERIFY(part("share-Friend") && !part("share-Friend")->isEnabled());
        QCOMPARE(findVisual(part("share-Friend"), "shareState")->property("text").toString(), QStringLiteral("Removed"));
        bar.sharePicker->sendTo(0); // Nobody gets it, and certainly not Anna.
        QCOMPARE(bar.sharePicker->sentTo(), -1);
        bar.sharePicker->sendTo(1);
        QTRY_COMPARE(receivedByAnna.count(), 1);
        QCOMPARE(received.count(), 0);
        QVERIFY(bar.sharePicker->start(0));
        QCOMPARE(lines().size(), 1);
        QCOMPARE(bar.warnings, QStringList());
    }

    void sharesACopyWithTheChosenDevice() {
        QTemporaryDir folder;
        DeviceSync friendly({folder.path(), "Friend", 0, false, DeviceKind::Laptop});
        QSignalSpy received(&friendly, &DeviceSync::copyReceived);
        QSignalSpy receivedPrivate(&friendly, &DeviceSync::privateCopyReceived);
        Bar bar(3);
        QVERIFY(!bar.sharePicker->start(0)); // Nobody to share with.
        befriend(bar, friendly);
        QObject::connect(bar.sharePicker.get(), &SharePicker::finished, &bar.controller, &BarController::close);
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        const auto open = [&bar](int index) {
            QVERIFY(bar.sharePicker->start(index));
            bar.controller.openShare();
            QVERIFY(bar.window->grabsKeyboard());
            bar.window->requestActivate();
            QVERIFY(QTest::qWaitForWindowActive(bar.window));
        };
        const auto part = [&bar](const char *name) { return findVisual(bar.window->contentItem(), name); };

        open(1);
        QCOMPARE(part("shareCard")->property("preview").toString(), QStringLiteral("clip 2"));
        QCOMPARE(part("shareCard")->property("number").toInt(), 2);
        QTRY_COMPARE(bar.item("panel")->height(), double(bar.window->inputArea().height()));
        QVERIFY(QRectF({}, bar.window->size()).contains(bar.window->inputArea()));
        // A new copy moves the others along, but not the one that is about to be shared.
        bar.history->add("copied meanwhile");
        QCOMPARE(part("shareCard")->property("preview").toString(), QStringLiteral("clip 2"));
        QKeyEvent repeat(QEvent::KeyPress, Qt::Key_1, Qt::NoModifier, {}, true);
        QCoreApplication::sendEvent(bar.window, &repeat);
        QTest::keyClick(bar.window, Qt::Key_2); // There is only one.
        QCOMPARE(bar.sharePicker->sentTo(), -1);
        QTest::keyClick(bar.window, Qt::Key_1);
        QVERIFY(!bar.window->grabsKeyboard()); // The app has it back at once.
        QCOMPARE(part("shareState")->property("text").toString(), QStringLiteral("Sent"));
        QTRY_COMPARE(received.count(), 1);
        QCOMPARE(received.at(0).at(0).toString(), QStringLiteral("clip 2"));
        QCOMPARE(received.at(0).at(5).toString(), QStringLiteral("Orko"));
        QTRY_COMPARE(bar.controller.mode(), BarController::Strip);
        QTRY_VERIFY(!bar.item("shareView")->isVisible());
        QVERIFY(bar.sharePicker->copy().isEmpty()); // Nothing of it stays in memory.

        open(0);
        QTest::keyClick(bar.window, Qt::Key_Return);
        QTRY_COMPARE(received.count(), 2);
        QTRY_COMPARE(bar.controller.mode(), BarController::Strip);
        open(0);
        QTRY_VERIFY(part("share-Friend"));
        QTRY_COMPARE(bar.item("panel")->height(), double(bar.window->inputArea().height()));
        Bar::click(bar.window, part("share-Friend"));
        QTRY_COMPARE(received.count(), 3);
        QTRY_COMPARE(bar.controller.mode(), BarController::Strip);

        // The setting for private copies is about the user's own devices.
        QVERIFY(!bar.settings.sharePrivate());
        bar.history->addPrivate("secret");
        open(0);
        QVERIFY(findVisual(part("shareCard"), "hiddenText")->isVisible());
        QCOMPARE(part("shareCard")->property("preview").toString(), QString());
        QTest::keyClick(bar.window, Qt::Key_1);
        QTRY_COMPARE(receivedPrivate.count(), 1);
        QCOMPARE(receivedPrivate.at(0).at(0).toString(), QStringLiteral("secret"));
        QTRY_COMPARE(bar.controller.mode(), BarController::Strip);

        open(2);
        QTest::keyClick(bar.window, Qt::Key_Escape);
        QCOMPARE(bar.controller.mode(), BarController::Strip);
        QCOMPARE(received.count(), 3);
        QCOMPARE(bar.warnings, QStringList());
    }

    void aFriendWhoIsAwayGetsOnlyWhatCanWait() {
        Bar bar(1);
        auto folder = std::make_unique<QTemporaryDir>();
        auto friendly = std::make_unique<DeviceSync>(DeviceSync::Options{folder->path(), "Friend", 0, false});
        befriend(bar, *friendly);
        friendly.reset();
        const auto friends = bar.devices.friends();
        QTRY_COMPARE(friends->data(friends->index(0), DeviceList::StatusRole).toInt(), int(DeviceList::NotConnected));
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        const auto part = [&bar](const char *name) { return findVisual(bar.window->contentItem(), name); };
        const auto state = [&] { return part("shareState")->property("text").toString(); };

        bar.history->addPrivate("secret");
        QVERIFY(bar.sharePicker->start(0));
        bar.controller.openShare();
        QTRY_VERIFY(part("share-Friend") && !part("share-Friend")->isEnabled());
        QCOMPARE(state(), QStringLiteral("Away: cannot get this"));
        bar.sharePicker->sendToSelected();
        QCOMPARE(bar.sharePicker->sentTo(), -1);
        QVERIFY(bar.sharePicker->start(1));
        QVERIFY(part("share-Friend")->isEnabled());
        QCOMPARE(state(), QStringLiteral("Away: gets it later"));
        bar.sharePicker->sendToSelected();
        QCOMPARE(state(), QStringLiteral("Sent once it is back"));
        QCOMPARE(bar.warnings, QStringList());
    }

    void asksInTheBarBeforeAcceptingADevice() {
        QTemporaryDir folder;
        DeviceSync orko({folder.path(), "Orko 2", 0, false});
        Bar wiz(1);
        for (DeviceSync *device : {&wiz.devices, &orko})
            device->setDiscoverable(true);
        QObject::connect(&wiz.devices, &DeviceSync::pairingChanged, &wiz.controller,
                         [&] { wiz.controller.setQuestionWaiting(!wiz.devices.requestName().isEmpty()); });
        orko.deviceFound({wiz.devices.id(), "Wiz", QHostAddress::LocalHost, wiz.devices.port()});
        orko.add(wiz.devices.id());
        QTRY_COMPARE(wiz.controller.mode(), BarController::Question);
        QVERIFY(wiz.question("deviceRequest", "questionTitle")->property("text").toString().contains("Orko 2"));
        QVERIFY(wiz.question("deviceRequest", "questionDetail")->property("text").toString().contains(orko.pairingCode()));
        QTRY_COMPARE(wiz.item("panel")->height(), double(wiz.window->inputArea().height()));
        QTRY_COMPARE(wiz.item("panel")->width(), double(wiz.window->inputArea().width()));

        QQuickItem *accept = wiz.question("deviceRequest", "acceptButton");
        Bar::click(wiz.window, accept); // Too soon to be meant for this question.
        QCOMPARE(wiz.controller.mode(), BarController::Question);
        QTRY_VERIFY(accept->isEnabled());
        Bar::click(wiz.window, accept);
        QCOMPARE(wiz.controller.mode(), BarController::Strip);
        QTRY_VERIFY(orko.confirming());
        orko.confirmAdding();
        QTRY_COMPARE(orko.yours()->count(), 1);
        QCOMPARE(wiz.warnings, QStringList());
    }

    void asksToOpenTheFirewall_data() {
        QTest::addColumn<bool>("beforeTheWindowExists");
        QTest::newRow("at the start") << true;
        QTest::newRow("later") << false;
    }
    void asksToOpenTheFirewall() {
        QFETCH(bool, beforeTheWindowExists);
        Bar bar(1, !beforeTheWindowExists);
        for (const auto &[name, content] : {std::pair("ufw.conf", "ENABLED=yes\n"), std::pair("user.rules", "*filter\n")}) {
            QFile file(bar.directory.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write(content) > 0);
        }
        QObject::connect(&bar.firewall, &Firewall::changed, &bar.controller,
                         [&] { bar.controller.setQuestionWaiting(bar.firewall.asking()); });
        const auto part = [&](const char *name) { return bar.question("firewallQuestion", name); };
        if (beforeTheWindowExists) {
            bar.firewall.ask();
            bar.loadWindow();
        }
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        bar.firewall.ask();
        QCOMPARE(bar.controller.mode(), BarController::Question);
        QTRY_COMPARE(bar.item("panel")->height(), double(bar.window->inputArea().height()));
        QTRY_COMPARE(bar.item("panel")->width(), double(bar.window->inputArea().width()));
        QVERIFY(bar.window->inputArea().height() > 60);
        QVERIFY(part("questionDetail")->property("text").toString().contains("47653"));

        QTRY_VERIFY(part("acceptButton")->isEnabled());
        Bar::click(bar.window, part("acceptButton"));
        QTRY_VERIFY(part("questionDetail")->property("text").toString().startsWith("The firewall was not changed"));
        QCOMPARE(bar.controller.mode(), BarController::Question); // It can be tried again.
        Bar::click(bar.window, part("declineButton"));
        QCOMPARE(bar.controller.mode(), BarController::Strip);

        bar.controller.openSettings(); // Where it can still be done later.
        QVERIFY(QTest::qWaitForWindowExposed(bar.settingsWindow()));
        openTab(bar.settingsWindow(), "tab-devices");
        QQuickItem *settings = bar.settingsWindow()->contentItem();
        QTRY_VERIFY(findVisual(settings, "firewallAllow") && findVisual(settings, "firewallAllow")->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void asksToUpdate() {
        Bar bar(1);
        QObject::connect(&bar.updater, &Updater::changed, &bar.controller,
                         [&] { bar.controller.setQuestionWaiting(bar.updater.asking()); });
        QVERIFY(QTest::qWaitForWindowExposed(bar.window));
        const auto part = [&](const char *name) { return bar.question("updateQuestion", name); };
        const auto textOf = [&](const char *name) { return part(name)->property("text").toString(); };
        bar.github.stallFile();
        bar.updater.check();
        QTRY_COMPARE(bar.controller.mode(), BarController::Question);
        QCOMPARE(textOf("questionTitle"), QStringLiteral("Clippie 2.0.0 is available"));
        QTRY_COMPARE(bar.item("panel")->width(), double(bar.window->inputArea().width()));

        QTRY_VERIFY(part("acceptButton")->isEnabled());
        Bar::click(bar.window, part("acceptButton"));
        QCOMPARE(bar.updater.state(), Updater::Downloading);
        QCOMPARE(textOf("questionDetail"), QStringLiteral("Downloading… 0%"));
        QVERIFY(!part("acceptButton")->isEnabled());
        QCOMPARE(textOf("declineButton"), QStringLiteral("Cancel"));
        QTRY_COMPARE(bar.item("panel")->width(), double(bar.window->inputArea().width()));
        Bar::click(bar.window, part("declineButton"));
        QCOMPARE(bar.controller.mode(), BarController::Strip);
        QCOMPARE(bar.warnings, QStringList());
    }

    void emptyHistoryExplainsItself() {
        Bar bar(0);
        bar.controller.toggleHistory();
        QTRY_VERIFY(bar.item("emptyText")->isVisible());
        QCOMPARE(bar.warnings, QStringList());
    }

    void problemsAreShown() {
        Bar bar(1);
        bar.history->setProblem("Broken");
        bar.controller.setHovered(true);
        QTRY_VERIFY(bar.item("problemText")->isVisible());
        QCOMPARE(bar.item("problemText")->property("text").toString(), QStringLiteral("Broken"));
    }
};

QTEST_MAIN(BarUiTests)
#include "bar_ui_tests.moc"
