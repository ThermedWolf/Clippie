#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QtQml/qqmlextensionplugin.h>
#include <QtTest>
#include <memory>

#include "bar_controller.h"
#include "clipboard_monitor.h"
#include "history_model.h"
#include "history_store.h"
#include "hyprland_shortcuts.h"
#include "overlay_window.h"
#include "text_paster.h"
#include "theme.h"

Q_IMPORT_QML_PLUGIN(ClippiePlugin)

// Everything the real bar needs, with temporary storage and no Hyprland.
struct Bar {
    QTemporaryDir directory;
    HistoryStore store;
    std::unique_ptr<HistoryModel> history;
    BarController controller{10};
    ClipboardMonitor clipboard;
    HyprlandShortcuts shortcuts;
    TextPaster paster{clipboard};
    Theme theme{directory.path()};
    QStringList warnings;
    QQmlApplicationEngine engine;
    OverlayWindow *window = nullptr;

    explicit Bar(int clips) {
        store.open(directory.filePath("history.db"));
        for (int i = 1; i <= clips; ++i)
            store.add(QStringLiteral("clip %1").arg(i));
        history = std::make_unique<HistoryModel>(store);
        controller.setClipCount(history->count());
        QObject::connect(history.get(), &HistoryModel::countChanged, &controller,
                         [this] { controller.setClipCount(history->count()); });
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &errors) {
            for (const QQmlError &error : errors)
                warnings << error.toString();
        });
        engine.setInitialProperties({
            {"history", QVariant::fromValue(history.get())},
            {"controller", QVariant::fromValue(&controller)},
            {"clipboard", QVariant::fromValue(&clipboard)},
            {"shortcuts", QVariant::fromValue(&shortcuts)},
            {"paster", QVariant::fromValue(&paster)},
            {"theme", QVariant::fromValue(&theme)},
        });
        engine.loadFromModule("Clippie", "Main");
        if (!engine.rootObjects().isEmpty())
            window = qobject_cast<OverlayWindow *>(engine.rootObjects().constFirst());
    }

    QQuickItem *item(const char *name) const { return window->findChild<QQuickItem *>(name); }
    void click(const char *name) const {
        QQuickItem *target = item(name);
        const QPointF centre = target->mapToScene({target->width() / 2, target->height() / 2});
        QTest::mouseClick(window, Qt::LeftButton, {}, centre.toPoint());
    }
};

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

    void draggedCopyFliesToTheBarAndDisappears() {
        Bar bar(1);
        auto *flight = bar.window->findChild<OverlayWindow *>("copyFlight");
        QVERIFY(flight && !flight->isVisible() && flight->ignoresPointer());
        emit bar.clipboard.selectionCopied("dragged", QRect(100, 300, 200, 40));
        QVERIFY(flight->isVisible());
        auto *card = flight->findChild<QQuickItem *>("flightCard");
        QTRY_COMPARE(card->y(), 26.0);
        QTRY_VERIFY(!flight->isVisible());
        QCOMPARE(flight->property("text").toString(), QString());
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
