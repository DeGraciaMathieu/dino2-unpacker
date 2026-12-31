#include <QtTest>

#include "converter/RGBConverter.h"

class RGBConverterTest : public QObject {
    Q_OBJECT

private slots:
    void convertsColour_data() {
        QTest::addColumn<int>("rgb555");
        QTest::addColumn<int>("red");
        QTest::addColumn<int>("green");
        QTest::addColumn<int>("blue");

        QTest::newRow("black") << 0x0000 << 0 << 0 << 0;
        QTest::newRow("white") << 0x7fff << 255 << 255 << 255;
        QTest::newRow("red") << 0x001f << 255 << 0 << 0;
        QTest::newRow("green, split over both bytes") << 0x03e0 << 0 << 255 << 0;
        QTest::newRow("blue") << 0x7c00 << 0 << 0 << 255;
        QTest::newRow("mid grey") << 0x4210 << 132 << 132 << 132;
        QTest::newRow("transparency bit is ignored") << 0x8000 << 0 << 0 << 0;
    }

    void convertsColour() {
        QFETCH(int, rgb555);
        QFETCH(int, red);
        QFETCH(int, green);
        QFETCH(int, blue);

        const std::vector<unsigned char> result = RGBConverter().convert({
            static_cast<unsigned char>(rgb555 & 0xff),
            static_cast<unsigned char>(rgb555 >> 8),
        });

        QCOMPARE(result.size(), std::size_t(3));
        QCOMPARE(int(result[0]), red);
        QCOMPARE(int(result[1]), green);
        QCOMPARE(int(result[2]), blue);
    }

    void convertsEveryColourInOrder() {
        const std::vector<unsigned char> expected = {255, 0, 0, 0, 0, 255};
        QCOMPARE(RGBConverter().convert({0x1f, 0x00, 0x00, 0x7c}), expected);
    }

    void convertsNothingToNothing() {
        QVERIFY(RGBConverter().convert({}).empty());
    }
};

QTEST_GUILESS_MAIN(RGBConverterTest)
#include "tst_rgbconverter.moc"
