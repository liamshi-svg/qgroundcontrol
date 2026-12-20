#include "QGroundControlQmlGlobalTest.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QtNumeric>
#include <QtPositioning/QGeoCoordinate>
#include <QtTest/QSignalSpy>

#include "QGroundControlQmlGlobal.h"

UT_REGISTER_TEST(QGroundControlQmlGlobalTest, TestLabel::Unit)

namespace {

const QGeoCoordinate kPosition(47.3977419, 8.5455938);
constexpr double kZoom = 12.0;
constexpr double kHeading = 30.0;

void saveMapView(double latitude, double longitude, double zoom, double heading)
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("FlightMapPosition"));
    settings.setValue(QStringLiteral("Latitude"), latitude);
    settings.setValue(QStringLiteral("Longitude"), longitude);
    settings.setValue(QStringLiteral("FlightMapZoom"), zoom);
    settings.setValue(QStringLiteral("FlightMapHeading"), heading);
}

}  // namespace

void QGroundControlQmlGlobalTest::init()
{
    UnitTest::init();
    QGroundControlQmlGlobal::setFlightMapViewForTest(kPosition, kZoom);
    QGroundControlQmlGlobal::setFlightMapHeadingForTest(kHeading);
}

void QGroundControlQmlGlobalTest::cleanup()
{
    QSettings().remove(QStringLiteral("FlightMapPosition"));
    QGroundControlQmlGlobal::setFlightMapViewForTest(QGeoCoordinate(0, 0), 2);
    QGroundControlQmlGlobal::setFlightMapHeadingForTest(0);
    UnitTest::cleanup();
}

void QGroundControlQmlGlobalTest::_savedMapViewIsLoaded()
{
    saveMapView(-33.8568, 151.2153, 15.0, 90.0);
    const QGroundControlQmlGlobal global;
    QCOMPARE(global.flightMapPosition(), QGeoCoordinate(-33.8568, 151.2153));
    QCOMPARE(global.flightMapZoom(), 15.0);
    QCOMPARE(global.flightMapHeading(), 90.0);
}

void QGroundControlQmlGlobalTest::_invalidSavedMapViewIsIgnored()
{
    saveMapView(qQNaN(), qQNaN(), qQNaN(), qQNaN());
    expectLogMessage("QMLControls.FlightMapPosition", QtWarningMsg,
                     QRegularExpression(QStringLiteral("ignoring invalid saved map position")));
    const QGroundControlQmlGlobal global;
    verifyExpectedLogMessage();
    QCOMPARE(global.flightMapPosition(), kPosition);
    QCOMPARE(global.flightMapZoom(), kZoom);
    QCOMPARE(global.flightMapHeading(), kHeading);
}

void QGroundControlQmlGlobalTest::_invalidMapViewIsIgnored()
{
    QGroundControlQmlGlobal global;
    QSignalSpy positionSpy(&global, &QGroundControlQmlGlobal::flightMapPositionChanged);
    QSignalSpy zoomSpy(&global, &QGroundControlQmlGlobal::flightMapZoomChanged);
    QSignalSpy headingSpy(&global, &QGroundControlQmlGlobal::flightMapHeadingChanged);

    expectLogMessage("QMLControls.FlightMapPosition", QtWarningMsg,
                     QRegularExpression(QStringLiteral("ignoring invalid map position")));
    QGeoCoordinate invalid;
    global.setFlightMapPosition(invalid);
    verifyExpectedLogMessage();
    global.setFlightMapZoom(qQNaN());
    global.setFlightMapHeading(qQNaN());

    QCOMPARE(global.flightMapPosition(), kPosition);
    QCOMPARE(global.flightMapZoom(), kZoom);
    QCOMPARE(global.flightMapHeading(), kHeading);
    QCOMPARE(positionSpy.count(), 0);
    QCOMPARE(zoomSpy.count(), 0);
    QCOMPARE(headingSpy.count(), 0);
}
