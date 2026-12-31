#include <QtTest>

#include "Fixtures.h"
#include "stage/Script.h"

using namespace Fixtures;

/// Scripts written by hand, with two texts of which only the first one is used.
class ScriptTest : public QObject {
    Q_OBJECT

    static QByteArray words(const QList<int>& values) {
        QByteArray data;
        for (int value : values) appendU16(data, static_cast<quint16>(value));
        return data;
    }

    static QByteArray text(const QString& content, const QList<int>& codes = {}) {
        QByteArray data;
        for (QChar c : content) appendU16(data, c == ' ' ? 0 : c == '/' ? 0x4000 : c.unicode());
        for (int code : codes) appendU16(data, code);
        appendU16(data, 0xf000);
        return data;
    }

    static Bytes section(const QByteArray& content, const QList<quint32>& constants) {
        QByteArray data;
        appendU16(data, constants.size());
        data.append(QByteArray(10, '\0'));
        appendU32(data, content.size());
        data.append(QByteArray(12, '\0'));
        data.append(content);
        for (quint32 constant : constants) appendU32(data, constant);
        return Bytes(data.begin(), data.end());
    }

    static Bytes example() {
        QByteArray code;
        appendU32(code, 4);
        code += words({5, 3, 0x4a, 3, 0xff, 1,          // show camera 3
                       1, 0, 7, 0x107, 4 + 4 + 2,       // when true, skip the next instruction and the return
                       0x605, 0, 4,                     // first constant, end
                       0x605, 0, 0x11, 3, 0xff, 1, 4}); // show the first text, end
        const quint32 first = code.size();
        code += text("The door is/locked", {0x6000});
        code += text("Did you succeed", {0x3000});
        return section(code, {first});
    }

private slots:
    void followsBothSidesOfACondition() {
        const auto script = Script::parse(example());
        QVERIFY(script.has_value());
        QCOMPARE(script->functions, std::vector<std::uint32_t>({4}));
        QCOMPARE(script->calls.size(), std::size_t(2));
        QCOMPARE(script->calls[1].function, int(Script::ShowText));
        QCOMPARE(script->calls[1].arguments[0], script->constants[0]);
        QCOMPARE(script->cameras(), std::vector<int>({3}));
    }

    void tellsWhichTextsAreShown() {
        const auto script = Script::parse(example());
        QCOMPARE(script->texts.size(), std::size_t(2));
        QCOMPARE(QString::fromStdString(script->texts[0].text), QString("The door is\nlocked"));
        QVERIFY(script->texts[0].shown);
        QCOMPARE(QString::fromStdString(script->texts[1].text), QString("Did you succeed"));
        QVERIFY(!script->texts[1].shown);
    }

    void findsCamerasChosenWhilePlaying() {
        QByteArray code;
        appendU32(code, 4);
        code += words({1, 0, 26, 0x105, 0, 0x4a, 3, 0xff, 1, 4});
        QCOMPARE(Script::parse(section(code, {}))->cameras(), std::vector<int>({26}));
    }

    void rejectsWhatIsNotAScript() {
        const Bytes whole = example();
        for (std::size_t size = 0; size < whole.size(); ++size) {
            QVERIFY(!Script::parse(Bytes(whole.begin(), whole.begin() + size)).has_value());
        }
        QByteArray unknown;
        appendU32(unknown, 4);
        QVERIFY(!Script::parse(section(unknown + words({0x7f, 4}), {})).has_value());
        QVERIFY(!Script::parse(section(unknown + words({7, -200, 4}), {})).has_value());
        QVERIFY(!Script::parse(section(unknown + words({5, 1}), {})).has_value()); // no end
    }
};

QTEST_GUILESS_MAIN(ScriptTest)
#include "tst_script.moc"
