#include "autostart.h"
#include "keyengine.h"
#include "layoutstore.h"
#include "theme.h"

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <linux/input-event-codes.h>

namespace
{
QStringList sent;

class RecordingSink : public KeySink
{
public:
    bool send(int code, bool down) override
    {
        sent.append((down ? QStringLiteral("+") : QStringLiteral("-")) + keyNameFromCode(code).mid(4));
        return true;
    }
};

Key key(QList<int> codes)
{
    Key result;
    result.codes = codes;
    return result;
}

void write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

const QByteArray oneKey = R"({"name": "%1", "keys": [{"action": {"key": "KEY_A"}}]})";
}

class TestCore : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init() { sent.clear(); }

    void plainKeyIsHeld()
    {
        KeyEngine engine(std::make_unique<RecordingSink>());
        engine.press(key({KEY_LEFT}));
        QCOMPARE(sent, QStringList({"+LEFT"}));
        engine.release();
        engine.release();
        QCOMPARE(sent, QStringList({"+LEFT", "-LEFT"}));
    }

    void clickedModifierIsTapped()
    {
        KeyEngine engine(std::make_unique<RecordingSink>());
        engine.press(key({KEY_LEFTMETA}));
        QCOMPARE(sent, QStringList({"+LEFTMETA", "-LEFTMETA"}));
    }

    void armedModifierAppliesOnce()
    {
        KeyEngine engine(std::make_unique<RecordingSink>());
        engine.cycleArmed(KEY_LEFTMETA);
        QVERIFY(sent.isEmpty());
        engine.press(key({KEY_L}));
        // Released already: the lock screen must not get a held key.
        QCOMPARE(sent, QStringList({"+LEFTMETA", "+L", "-L", "-LEFTMETA"}));
        QVERIFY(engine.armed().isEmpty());
        sent.clear();
        engine.press(key({KEY_L}));
        QCOMPARE(sent, QStringList({"+L"}));
    }

    void lockedModifierStays()
    {
        KeyEngine engine(std::make_unique<RecordingSink>());
        engine.cycleArmed(KEY_LEFTCTRL);
        engine.cycleArmed(KEY_LEFTCTRL);
        engine.cycleArmed(KEY_LEFTSHIFT); // only for the next key
        engine.press(key({KEY_EQUAL}));
        QCOMPARE(engine.armed(), QList<int>({KEY_LEFTCTRL}));
        sent.clear();
        engine.press(key({KEY_EQUAL}));
        QCOMPARE(sent, QStringList({"+LEFTCTRL", "+EQUAL", "-EQUAL", "-LEFTCTRL"}));
        engine.cycleArmed(KEY_LEFTCTRL);
        QVERIFY(engine.armed().isEmpty());
        QVERIFY(engine.locked().isEmpty());
    }

    void shiftedKeyIsHeld()
    {
        KeyEngine engine(std::make_unique<RecordingSink>());
        engine.press(key({KEY_RIGHT}), true);
        QCOMPARE(sent, QStringList({"+LEFTSHIFT", "+RIGHT"}));
        engine.release();
        QCOMPARE(sent.mid(2), QStringList({"-RIGHT", "-LEFTSHIFT"}));
    }

    void destructionReleasesKeys()
    {
        {
            KeyEngine engine(std::make_unique<RecordingSink>());
            engine.press(key({KEY_A}));
        }
        QCOMPARE(sent, QStringList({"+A", "-A"}));
    }

    void typesText()
    {
        KeyEngine engine(std::make_unique<RecordingSink>());
        engine.setKeymap(Keymap::fromNames("us"));
        engine.cycleArmed(KEY_LEFTCTRL); // must not turn it into shortcuts
        Key text;
        text.text = QStringLiteral("a B|");
        engine.press(text);
        engine.press(key({KEY_ENTER})); // ignored until the text is done
        engine.release();
        QTRY_VERIFY(!engine.typing());
        QCOMPARE(sent, QStringList({"+A", "-A", "+SPACE", "-SPACE", "+LEFTSHIFT", "+B", "-B", "-LEFTSHIFT",
                                    "+LEFTSHIFT", "+BACKSLASH", "-BACKSLASH", "-LEFTSHIFT"}));
        QVERIFY(engine.armed().isEmpty());
        sent.clear();
        engine.press(key({KEY_ENTER}));
        QCOMPARE(sent, QStringList({"+ENTER"}));
    }

    void pressesKeysAfterText()
    {
        KeyEngine engine(std::make_unique<RecordingSink>());
        engine.setKeymap(Keymap::fromNames("us"));
        Key text = key({KEY_ENTER});
        text.text = QStringLiteral("ls");
        QCOMPARE(text.defaultLabel(), "ls ↵");
        engine.press(text);
        QTRY_VERIFY(!engine.typing());
        QCOMPARE(sent, QStringList({"+L", "-L", "+S", "-S", "+ENTER", "-ENTER"}));
        sent.clear();
        text.text = QStringLiteral("a");
        text.codes = {KEY_LEFTCTRL, KEY_C};
        engine.press(text);
        QTRY_VERIFY(!engine.typing());
        QCOMPARE(sent, QStringList({"+A", "-A", "+LEFTCTRL", "+C", "-C", "-LEFTCTRL"}));
        // Not half of it: Enter alone would run whatever is there.
        sent.clear();
        text.text = QStringLiteral("€");
        engine.press(text);
        QTest::qWait(50);
        QVERIFY(sent.isEmpty());
    }

    void typesAllOrNothing()
    {
        KeyEngine engine(std::make_unique<RecordingSink>());
        QSignalSpy failed(&engine, &KeyEngine::sendFailed);
        Key text;
        text.text = QStringLiteral("rm x€");
        engine.press(text); // no keymap yet
        engine.setKeymap(Keymap::fromNames("us"));
        engine.press(text); // no euro sign on this layout
        QTest::qWait(50);
        QVERIFY(sent.isEmpty());
        QCOMPARE(failed.size(), 2);
        QCOMPARE(failed.last().first().toString(), "Your system keyboard (English US) has no key for \"€\".");
    }

    void stopTypingDropsTheRest()
    {
        KeyEngine engine(std::make_unique<RecordingSink>());
        engine.setKeymap(Keymap::fromNames("us"));
        Key text;
        text.text = QStringLiteral("abc");
        engine.press(text);
        engine.stopTyping();
        QTest::qWait(50);
        QCOMPARE(sent, QStringList({"+A", "-A"}));
    }

    void keymapFollowsLayout()
    {
        const auto keymap = Keymap::fromNames("us,de");
        QString missing;
        // Every printable ASCII character is on a US keyboard.
        QString ascii;
        for (char c = 0x20; c < 0x7f; ++c)
            ascii += QLatin1Char(c);
        QCOMPARE(keymap->strokes(ascii, &missing).size(), 95);
        QCOMPARE(keymap->strokes("z7", &missing), QList<QList<int>>({{KEY_Z}, {KEY_7}}));
        QCOMPARE(keymap->name(), "English (US)");
        keymap->setGroup(1);
        QCOMPARE(keymap->name(), "German");
        QCOMPARE(keymap->strokes("z/@", &missing), QList<QList<int>>({{KEY_Y}, {KEY_LEFTSHIFT, KEY_7}, {KEY_RIGHTALT, KEY_Q}}));
        QVERIFY(missing.isEmpty());
    }

    void builtinLayoutsAreValid()
    {
        auto files = QDir(QStringLiteral(LAYOUT_DIR)).entryInfoList({"*.json"});
        QCOMPARE(files.size(), 3);
        files += QDir(QStringLiteral(LAYOUT_DIR "/../examples")).entryInfoList({"*.json"});
        QVERIFY(files.size() > 3);
        for (const QFileInfo &info : files) {
            QFile file(info.filePath());
            QVERIFY(file.open(QIODevice::ReadOnly));
            QString error;
            const Layout layout = Layout::parse(file.readAll(), info.baseName(), &error);
            QVERIFY2(error.isEmpty(), qPrintable(info.fileName() + ": " + error));
            for (qsizetype i = 0; i < layout.keys.size(); ++i) {
                for (qsizetype j = 0; j < i; ++j) {
                    const Key &a = layout.keys[i], &b = layout.keys[j];
                    const bool overlap = a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
                    QVERIFY2(!overlap, qPrintable(info.fileName() + ": " + a.label + " overlaps " + b.label));
                }
            }
        }
    }

    void badLayouts_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<QString>("message");
        QTest::newRow("syntax") << QByteArray("{\n\"keys\": [,]}") << "line 2";
        QTest::newRow("no keys") << QByteArray("{}") << "at least one key";
        QTest::newRow("unknown key") << QByteArray(R"({"keys":[{"action":{"key":"KEY_NOPE"}}]})") << "KEY_NOPE";
        QTest::newRow("not a keyboard key") << QByteArray(R"({"keys":[{"action":{"key":"BTN_LEFT"}}]})") << "BTN_LEFT";
        QTest::newRow("typo") << QByteArray(R"({"idleopacity":1,"keys":[{"action":{"key":"KEY_A"}}]})") << "idleopacity";
        QTest::newRow("no action") << QByteArray(R"({"keys":[{"label":"A"}]})") << "exactly one";
        QTest::newRow("line break") << QByteArray(R"({"keys":[{"action":{"text":"ls\n"}}]})") << "line breaks";
        QTest::newRow("empty text") << QByteArray(R"({"keys":[{"action":{"text":""}}]})") << "1 to 1000";
        QTest::newRow("text and layout") << QByteArray(R"({"keys":[{"action":{"text":"ls","layout":"full"}}]})") << "exactly one";
        QTest::newRow("text and two") << QByteArray(R"({"keys":[{"action":{"text":"ls","key":"KEY_A","combo":["KEY_B"]}}]})") << "exactly one";
        QTest::newRow("bad key after text") << QByteArray(R"({"keys":[{"action":{"text":"ls","key":"KEY_NOPE"}}]})") << "KEY_NOPE";
        QTest::newRow("range") << QByteArray(R"({"idleOpacity":7,"keys":[{"action":{"key":"KEY_A"}}]})") << "idleOpacity";
    }

    void badLayouts()
    {
        QFETCH(QByteArray, json);
        QFETCH(QString, message);
        QString error;
        QVERIFY(Layout::parse(json, "x", &error).keys.isEmpty());
        QVERIFY2(error.contains(message), qPrintable(error));
    }

    void storeOverridesAndReloads()
    {
        QTemporaryDir builtin, user;
        write(builtin.filePath("a.json"), QByteArray(oneKey).replace("%1", "builtin"));
        write(builtin.filePath("b.json"), QByteArray(oneKey).replace("%1", "other"));
        LayoutStore store(builtin.path(), user.path());
        store.reload();
        QCOMPARE(store.layout("a").name, "builtin");
        QCOMPARE(store.next("a"), "b");
        QCOMPARE(store.next("b"), "a");

        QSignalSpy changed(&store, &LayoutStore::changed);
        QSignalSpy failed(&store, &LayoutStore::loadFailed);
        write(user.filePath("a.json"), QByteArray(oneKey).replace("%1", "mine"));
        QVERIFY(changed.wait());
        QCOMPARE(store.layout("a").name, "mine");

        write(user.filePath("a.json"), "{");
        QVERIFY(changed.wait());
        QCOMPARE(failed.size(), 1);
        QVERIFY(store.contains("a"));
    }

    void builtinThemesAreValid()
    {
        const QStringList files = QDir(THEME_DIR).entryList({"*.json"});
        QVERIFY(files.size() >= 4);
        for (const QString &name : files) {
            QFile file(QStringLiteral(THEME_DIR "/") + name);
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QByteArray json = file.readAll();
            QString error;
            const Theme theme = Theme::parse(json, "x", &error);
            QVERIFY2(error.isEmpty(), qPrintable(name + ": " + error));
            QCOMPARE(theme.toJson(), json);
        }
    }

    void badThemes_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<QString>("message");
        // Added to a theme that has everything but an accent.
        const auto add = [](const QByteArray &rest) {
            return QByteArray("{'background': '#111', 'key': '#222', 'text': '#eee'" + rest + "}").replace('\'', '"');
        };
        QTest::newRow("missing") << add("") << "\"accent\" must be a colour";
        QTest::newRow("typo") << add(", 'accent': '#12345'") << "\"accent\" must be a colour";
        QTest::newRow("optional") << add(", 'accent': 'red', 'border': 'blurple'") << "\"border\" must be a colour";
        QTest::newRow("unknown") << add(", 'accent': 'red', 'colour': 'red'") << "unknown field \"colour\"";
        QTest::newRow("radius") << add(", 'accent': 'red', 'radius': 99") << "\"radius\" must be a number";
    }

    void badThemes()
    {
        QFETCH(QByteArray, json);
        QFETCH(QString, message);
        QString error;
        Theme::parse(json, "x", &error);
        QVERIFY2(error.contains(message), qPrintable(error));
    }

    void themeStore()
    {
        QTemporaryDir user;
        ThemeStore store(THEME_DIR, user.path());
        store.reload();
        QCOMPARE(store.currentId(), "dark");
        QVERIFY(!store.select("nope"));
        QVERIFY(store.select("contrast"));
        // White can't be read on its yellow.
        QCOMPARE(store.current().value("accentText").value<QColor>(), QColor(Qt::black));
        QCOMPARE(store.current().value("text").value<QColor>(), QColor(Qt::white));

        // Customizing copies a built-in theme once, then edits the copy.
        const QString file = store.editableFile();
        QCOMPARE(store.currentId(), "my-theme");
        QCOMPARE(store.editableFile(), file);
        QCOMPARE(store.current().value("accent").value<QColor>(), QColor("#ffd500"));

        QSignalSpy changed(&store, &ThemeStore::changed);
        QSignalSpy failed(&store, &ThemeStore::loadFailed);
        // Not a raw string: moc can't read one with these colours.
        write(file, "{\"background\": \"#000\", \"key\": \"#111\", \"text\": \"#fff\", \"accent\": \"#0f0\"}");
        QVERIFY(changed.wait());
        QCOMPARE(store.current().value("accent").value<QColor>(), QColor("#00ff00"));
        write(file, "{");
        QVERIFY(changed.wait());
        QCOMPARE(failed.size(), 1);
        QCOMPARE(store.current().value("accent").value<QColor>(), QColor("#00ff00"));
        QVERIFY(QFile::remove(file));
        QVERIFY(changed.wait());
        QCOMPARE(store.currentId(), "dark");
    }

    void autostart()
    {
        QTemporaryDir dir;
        // Every character that is special in an Exec line.
        const QString program = dir.filePath("a \"b\" $c `d` \\e %1/mosk");
        QDir().mkpath(QFileInfo(program).path());
        write(program, "");
        QVERIFY(QFile::setPermissions(program, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QString file = dir.filePath("autostart/mosk.desktop");
        Autostart autostart(file, program);
        QString error;

        QVERIFY(!autostart.isEnabled());
        QVERIFY2(autostart.setEnabled(true, &error), qPrintable(error));
        QVERIFY(autostart.isEnabled());

        // Turned off by the desktop, then on again here.
        QFile entry(file);
        QVERIFY(entry.open(QIODevice::Append));
        entry.write("Hidden=true\n");
        entry.close();
        QVERIFY(!autostart.isEnabled());
        QVERIFY(autostart.setEnabled(true, &error));
        QVERIFY(autostart.isEnabled());

        // The program was moved or deleted.
        QVERIFY(QFile::remove(program));
        QVERIFY(!autostart.isEnabled());

        QVERIFY(autostart.setEnabled(false, &error));
        QVERIFY(!QFile::exists(file));
        QVERIFY(autostart.setEnabled(false, &error));

        QCOMPARE(Autostart::quoted("/a b/$x%"), QString(R"("/a b/\\$x%%")"));
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "test_core.moc"
