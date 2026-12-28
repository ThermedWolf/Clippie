#include <QAbstractItemModelTester>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "bar_controller.h"
#include "history_model.h"
#include "history_store.h"

class CoreTests : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_directory;
    int m_files = 0;

    QString newPath() { return m_directory.filePath(QStringLiteral("sub/%1.db").arg(++m_files)); }

    static QStringList previews(const HistoryStore &store) {
        QStringList texts;
        for (const ClipSummary &clip : store.recent())
            texts << clip.preview;
        return texts;
    }

private slots:
    void storeKeepsNewestFirst() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        for (const char *text : {"one", "two", "three"})
            QVERIFY(store.add(text));
        QCOMPARE(previews(store), QStringList({"three", "two", "one"}));
    }

    void copyingAgainMovesToFront() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        for (const char *text : {"one", "two", "one"})
            QVERIFY(store.add(text));
        QCOMPARE(previews(store), QStringList({"one", "two"}));
    }

    void storeDropsTheOldestBeyondTheLimit() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        for (int i = 0; i <= HistoryStore::MaxClips; ++i)
            QVERIFY(store.add(QString::number(i)));
        const QStringList texts = previews(store);
        QCOMPARE(texts.size(), HistoryStore::MaxClips);
        QCOMPARE(texts.constLast(), QStringLiteral("1"));
    }

    void storeReturnsFullTextUnchanged() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        const QString text = "  '; DROP TABLE clips; -- 😀\n" + QString(2000, 'x') + "\n";
        QVERIFY(store.add(text));
        const auto clips = store.recent();
        QCOMPARE(clips.size(), 1);
        QVERIFY(clips.constFirst().preview.size() <= HistoryStore::PreviewLength);
        QCOMPARE(store.text(clips.constFirst().id), text);
    }

    void historySurvivesReopening() {
        const QString path = newPath();
        {
            HistoryStore store;
            QVERIFY(store.open(path));
            QVERIFY(store.add("kept"));
        }
        HistoryStore reopened;
        QVERIFY(reopened.open(path));
        QCOMPARE(previews(reopened), QStringList("kept"));
    }

    void onlyTheOwnerCanReadTheFile() {
#ifdef Q_OS_WIN
        QSKIP("Windows protects the profile folder with ACLs instead");
#endif
        const QString path = newPath();
        HistoryStore store;
        QVERIFY(store.open(path));
        constexpr auto others = QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther;
        QVERIFY(!(QFileInfo(path).permissions() & others));
    }

    void openingAnUnusablePathFails() {
        HistoryStore store;
        QVERIFY(!store.open("/proc/clippie/history.db"));
        QVERIFY(!store.lastError().isEmpty());
        QVERIFY(!store.add("lost"));
    }

    void clearCanBeUndone() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        HistoryModel model(store, 60000);
        QAbstractItemModelTester tester(&model);
        model.add("one");
        model.add("two");
        model.clear();
        QCOMPARE(model.count(), 0);
        QVERIFY(model.canUndoClear());
        model.undoClear();
        QCOMPARE(model.count(), 2);
        QCOMPARE(model.textAt(0), QStringLiteral("two"));
    }

    void clearDeletesAfterTheWaitButKeepsNewCopies() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        HistoryModel model(store, 20);
        model.add("old");
        model.clear();
        model.add("new");
        QCOMPARE(model.count(), 1);
        QTRY_VERIFY(!model.canUndoClear());
        QCOMPARE(previews(store), QStringList("new"));
    }

    void quittingDuringTheWaitStillClears() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        {
            HistoryModel model(store, 60000);
            model.add("private");
            model.clear();
        }
        QVERIFY(store.recent().isEmpty());
    }

    void hoverOpensAndLeavingCloses() {
        BarController bar(10);
        bar.setHovered(true);
        QCOMPARE(bar.mode(), BarController::Buttons);
        bar.setHovered(false);
        bar.setHovered(true);
        QTest::qWait(30);
        QCOMPARE(bar.mode(), BarController::Buttons); // A brief slip does not close it.
        bar.setHovered(false);
        QTRY_COMPARE(bar.mode(), BarController::Strip);
    }

    void leavingDoesNotCloseTheHistory() {
        BarController bar(5);
        bar.setHovered(true);
        bar.toggleHistory();
        bar.setHovered(false);
        QTest::qWait(30);
        QCOMPARE(bar.mode(), BarController::Row);
    }

    void arrowsWalkThroughTheModes() {
        BarController bar;
        bar.setClipCount(12);
        bar.toggleHistory();
        QCOMPARE(bar.mode(), BarController::Row);
        bar.moveDown();
        QCOMPARE(bar.mode(), BarController::Grid);
        bar.moveDown();
        QCOMPARE(bar.selected(), 5);
        bar.moveDown();
        bar.moveDown();
        QCOMPARE(bar.selected(), 11); // Stops at the last copy.
        bar.moveUp();
        bar.moveUp();
        QCOMPARE(bar.selected(), 1);
        bar.moveUp();
        QCOMPARE(bar.mode(), BarController::Row);
        bar.moveUp();
        QCOMPARE(bar.mode(), BarController::Strip);
    }

    void selectionStaysInRange() {
        BarController bar;
        bar.setClipCount(2);
        bar.toggleHistory();
        bar.moveLeft();
        QCOMPARE(bar.selected(), 0);
        bar.moveRight();
        bar.moveRight();
        QCOMPARE(bar.selected(), 1);
        bar.setClipCount(1);
        QCOMPARE(bar.selected(), 0);
    }

    void choosingReportsTheCopyAndCloses() {
        BarController bar;
        QSignalSpy chosen(&bar, &BarController::chosen);
        bar.toggleHistory();
        bar.chooseSelected();
        QCOMPARE(chosen.count(), 0); // Nothing saved yet.
        bar.setClipCount(3);
        bar.moveRight();
        bar.chooseSelected();
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.at(0).at(0).toInt(), 1);
        QCOMPARE(bar.mode(), BarController::Strip);
    }
};

QTEST_GUILESS_MAIN(CoreTests)
#include "core_tests.moc"
