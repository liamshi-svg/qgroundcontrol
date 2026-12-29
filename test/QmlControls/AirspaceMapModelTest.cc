#include "AirspaceMapModelTest.h"

#include <memory>

#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include <QtQuick/QQuickItem>

namespace {

// The monitor gives the shapes "west".."west + 199", so moving the view swaps some of them
constexpr const char* kAirspaceModelQml = R"(
import QtQuick
import QtPositioning
import QGroundControl.Controls

AirspaceMapModel {
    id: root

    property int west: 0
    property int created: 0
    property int destroyed: 0
    readonly property int shown: repeater.count
    readonly property int lines: yellowLines.count

    function shows(first: int, last: int): bool {
        const keys = []
        for (let i = 0; i < polygons.count; ++i) {
            keys.push(Number(polygons.get(i).key))
        }
        keys.sort((a, b) => a - b)
        return keys.length === last - first + 1 && keys.every((key, i) => key === first + i)
    }

    width: 100
    height: 100
    zoomLevel: 10
    center: QtPositioning.coordinate(24, 120 + west)
    projection: [center]
    coordinateAt: (point) => QtPositioning.coordinate(24 + (point.y / 100), 120 + west + (point.x / 100))
    monitor: QtObject {
        signal catalogChanged()
        function mapPolygons(south, west, north, east) {
            const keys = []
            for (let i = 0; i < 200; ++i) {
                keys.push(String(root.west + i))
            }
            return { limited: true, polygons: keys, yellowLines: ["line"] }
        }
    }

    Repeater {
        id: repeater
        model: root.polygons
        delegate: Item {
            required property string key
            Component.onCompleted: root.created++
            Component.onDestruction: root.destroyed++
        }
    }
}
)";

bool showsShapes(QObject* model, int first, int last)
{
    bool shows = false;
    QMetaObject::invokeMethod(model, "shows", Q_RETURN_ARG(bool, shows), Q_ARG(int, first), Q_ARG(int, last));
    return shows;
}

}  // namespace

void AirspaceMapModelTest::_keepsTheShapesThatStay()
{
    QQmlEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qml"));
    QQmlComponent component(&engine);
    component.setData(kAirspaceModelQml, QUrl());
    const std::unique_ptr<QObject> model(component.create());
    QVERIFY2(model, qPrintable(component.errorString()));

    QTRY_VERIFY_WITH_TIMEOUT(showsShapes(model.get(), 0, 199), TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(model->property("lines").toInt(), 1, TestTimeout::mediumMs());
    QCOMPARE(model->property("created").toInt(), 200);
    QCOMPARE(model->property("limited").toBool(), true);

    model->setProperty("west", 10);
    QTRY_VERIFY_WITH_TIMEOUT(showsShapes(model.get(), 10, 209), TestTimeout::mediumMs());
    QCOMPARE(model->property("shown").toInt(), 200);
    QCOMPARE(model->property("created").toInt(), 210);
    QCOMPARE(model->property("destroyed").toInt(), 10);
}

void AirspaceMapModelTest::_clearsWhileHiddenAndForNewData()
{
    QQmlEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qml"));
    QQmlComponent component(&engine);
    component.setData(kAirspaceModelQml, QUrl());
    const std::unique_ptr<QObject> model(component.create());
    QVERIFY2(model, qPrintable(component.errorString()));
    QTRY_VERIFY_WITH_TIMEOUT(showsShapes(model.get(), 0, 199), TestTimeout::mediumMs());

    // An item without a parent cannot be shown again
    QQuickItem parent;
    qobject_cast<QQuickItem*>(model.get())->setParentItem(&parent);
    model->setProperty("visible", false);
    QCOMPARE(model->property("shown").toInt(), 0);
    QCOMPARE(model->property("lines").toInt(), 0);
    QCOMPARE(model->property("limited").toBool(), false);
    model->setProperty("visible", true);
    QTRY_VERIFY_WITH_TIMEOUT(showsShapes(model.get(), 0, 199), TestTimeout::mediumMs());

    // The keys of the earlier data mean nothing in the new one
    QObject* const monitor = model->property("monitor").value<QObject*>();
    QVERIFY(monitor);
    QVERIFY(QMetaObject::invokeMethod(monitor, "catalogChanged"));
    QCOMPARE(model->property("shown").toInt(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(showsShapes(model.get(), 0, 199), TestTimeout::mediumMs());
}

UT_REGISTER_TEST(AirspaceMapModelTest, TestLabel::Unit)
