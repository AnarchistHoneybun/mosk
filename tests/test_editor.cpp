#include "editor.h"
#include "keysink.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <linux/input-event-codes.h>
#include <memory>

class TestEditor : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_user;
    std::unique_ptr<LayoutStore> m_store;
    std::unique_ptr<Editor> m_editor;

    const Key &key(int index) const { return m_editor->layout().keys.at(index); }

private Q_SLOTS:
    void init()
    {
        m_editor.reset();
        m_user = std::make_unique<QTemporaryDir>();
        m_store = std::make_unique<LayoutStore>(QStringLiteral(LAYOUT_DIR), m_user->path());
        m_store->reload();
        m_editor = std::make_unique<Editor>(m_store.get());
        new QAbstractItemModelTester(m_editor.get(), QAbstractItemModelTester::FailureReportingMode::QtTest, m_editor.get());
        QVERIFY(m_editor->open("arrows"));
    }

    void jsonRoundTrip()
    {
        for (const QString &id : m_store->ids()) {
            Layout layout = m_store->layout(id);
            layout.keys[0].label = QStringLiteral("\"quoted\\ ⛶\n");
            layout.keys[1].codes = {KEY_LEFTCTRL, KEY_C};
            layout.keys[2].codes.clear();
            layout.keys[2].layout = QStringLiteral("next");
            layout.keys[3].codes.clear();
            layout.keys[3].text = QStringLiteral("echo \"$HOME\\n\" ");
            QString error;
            const Layout copy = Layout::parse(layout.toJson(), id, &error);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            QCOMPARE(copy, layout);
            layout.keys[3].codes = {KEY_ENTER};
            layout.keys[2] = layout.keys[3];
            layout.keys[2].codes = {KEY_LEFTCTRL, KEY_C};
            QCOMPARE(Layout::parse(layout.toJson(), id, &error), layout);
        }
    }

    void dragSnapsAndIsOneUndoStep()
    {
        m_editor->select(0); // ↑ at 1,0
        m_editor->beginDrag();
        m_editor->dragMove(0.4, 0.1);
        m_editor->dragMove(1.1, 2.05);
        m_editor->endDrag();
        QCOMPARE(key(0).x, 2.0);
        QCOMPARE(key(0).y, 2.0);
        QVERIFY(m_editor->dirty());
        m_editor->undo();
        QCOMPARE(key(0).x, 1.0);
        QVERIFY(!m_editor->dirty());
        QVERIFY(!m_editor->canUndo());
        m_editor->redo();
        QCOMPARE(key(0).x, 2.0);
    }

    void groupDragStopsTogether()
    {
        m_editor->selectAll();
        m_editor->nudge(-5, 1);
        QCOMPARE(key(0).x, 1.0); // ← is already at the left edge
        QCOMPARE(key(1).x, 0.0);
        QCOMPARE(key(1).y, 2.0);
    }

    void clickAloneIsNotAnEdit()
    {
        m_editor->select(1);
        m_editor->beginDrag();
        m_editor->endDrag();
        QVERIFY(!m_editor->canUndo());
    }

    void typingIsOneUndoStep()
    {
        m_editor->select(0);
        m_editor->setLabel("U");
        m_editor->setLabel("Up");
        m_editor->select(1);
        m_editor->setLabel("L");
        m_editor->undo();
        QCOMPARE(key(1).label, "←");
        m_editor->undo();
        QCOMPARE(key(0).label, "↑");
        QVERIFY(!m_editor->canUndo());
    }

    void overlapsAreFound()
    {
        QVERIFY(!m_editor->overlapping());
        m_editor->select(1);
        m_editor->nudge(0.25, 0);
        QVERIFY(m_editor->overlapping());
        QVERIFY(m_editor->data(m_editor->index(2), Editor::OverlapsRole).toBool());
        QVERIFY(!m_editor->data(m_editor->index(3), Editor::OverlapsRole).toBool());
    }

    void addDuplicateRemove()
    {
        m_editor->select(0);
        m_editor->addKey(); // there is room to the right of ↑
        QCOMPARE(key(4).x, 2.0);
        QCOMPARE(key(4).y, 0.0);
        m_editor->select(1);
        m_editor->addKey(); // but not of ←
        QCOMPARE(key(5).y, 2.0);
        m_editor->selectAll();
        m_editor->duplicateSelection();
        QCOMPARE(m_editor->rowCount(), 12);
        QCOMPARE(m_editor->selectionCount(), 6);
        QVERIFY(!m_editor->overlapping());
        m_editor->removeSelection();
        QCOMPARE(m_editor->rowCount(), 6);
        m_editor->undo();
        QCOMPARE(m_editor->rowCount(), 12);
    }

    void shortcuts()
    {
        m_editor->select(0);
        m_editor->setMainKey(KEY_C);
        m_editor->setSentModifier(KEY_LEFTCTRL, true);
        QCOMPARE(key(0).codes, QList<int>({KEY_LEFTCTRL, KEY_C}));
        m_editor->setMainKey(KEY_V);
        QCOMPARE(key(0).codes, QList<int>({KEY_LEFTCTRL, KEY_V}));
        m_editor->setCodes({KEY_RIGHTCTRL, KEY_V});
        QCOMPARE(m_editor->key().value("modifiers").toList(), QVariantList{KEY_LEFTCTRL});
        m_editor->setSentModifier(KEY_LEFTCTRL, false);
        QCOMPARE(key(0).codes, QList<int>({KEY_V}));
        m_editor->setTargetLayout("full");
        QVERIFY(key(0).codes.isEmpty());
        m_editor->setMainKey(KEY_A);
        QVERIFY(key(0).layout.isEmpty());
        m_editor->setText("c");
        m_editor->setText("code .");
        QCOMPARE(key(0).text, "code .");
        QVERIFY(key(0).codes.isEmpty());
        m_editor->undo();
        QCOMPARE(key(0).codes, QList<int>({KEY_A}));
        m_editor->redo();
        m_editor->setCodes({KEY_B});
        QVERIFY(key(0).text.isEmpty());
    }

    void enterAfterText()
    {
        m_editor->select(0);
        m_editor->setText("ls");
        QVERIFY(key(0).codes.isEmpty()); // not the key it sent before
        m_editor->setEnterAfterText(true);
        m_editor->setText("ls -la");
        QCOMPARE(key(0).codes, QList<int>({KEY_ENTER}));
        m_editor->setEnterAfterText(false);
        QVERIFY(key(0).codes.isEmpty());
        m_editor->undo();
        QCOMPARE(key(0).codes, QList<int>({KEY_ENTER}));
        m_editor->setText("");
        QVERIFY(!key(0).hasAction());
        m_editor->setEnterAfterText(true);
        QVERIFY(!key(0).hasAction());
    }

    void saveAndReset()
    {
        m_editor->select(0);
        m_editor->setLabel("Louder");
        QVERIFY(m_editor->save());
        QVERIFY(!m_editor->dirty());
        QVERIFY(m_store->isUser("arrows"));
        QCOMPARE(m_store->layout("arrows").keys.at(0).label, "Louder");
        m_editor->undo();
        QVERIFY(m_editor->dirty());
    }

    void newLayout()
    {
        QSignalSpy failed(m_editor.get(), &Editor::failed);
        m_editor->create("Bed / Night!", false);
        QCOMPARE(m_editor->layoutId(), "bed-night");
        QVERIFY(m_editor->dirty());
        QVERIFY(!m_editor->save()); // no keys
        m_editor->addKeyAt(3, 2);
        QVERIFY(!m_editor->save()); // a key that does nothing
        QCOMPARE(failed.size(), 2);
        m_editor->setMainKey(KEY_SPACE);
        QVERIFY(m_editor->save());
        // Saved without the empty margin.
        QCOMPARE(m_store->layout("bed-night").keys.at(0).x, 0.0);
        QCOMPARE(m_store->layout("bed-night").keys.at(0).y, 0.0);
        QCOMPARE(m_store->newId("Bed night"), "bed-night-2");
        QCOMPARE(m_store->newId("next"), "layout");
    }

    void saveReportsErrors()
    {
        QSignalSpy failed(m_editor.get(), &Editor::failed);
        m_editor->setName("changed");
        QDir(m_user->path()).removeRecursively();
        QVERIFY(!m_editor->save());
        QCOMPARE(failed.size(), 1);
        QVERIFY(m_editor->dirty());
    }
};

QTEST_GUILESS_MAIN(TestEditor)
#include "test_editor.moc"
