#pragma once

#include "VehicleConfigUITestBase.h"

class QVariant;

/// Checks that the general user reaches only the enabled interfaces, through the menus and through the routes behind
/// them, and that signing in and out switches what is available.
class AccessControlUITest : public VehicleConfigUITestBase
{
    Q_OBJECT

protected slots:
    void cleanup() override;

private slots:
    void _testOperatorMenuAndRoutes();
    void _testOperatorVehicleConfig();
    void _testSignInDialog();
    void _testAdministratorChoosesAccess();

private:
    void _signInDirectly();
    void _invokeRoute(const char* route, const QVariant& argument = {});
    bool _shown(const QString& objectName);
    void _enterText(const QString& objectName, const QString& text);
    void _openMenu();
};
