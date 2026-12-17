#pragma once

#include "UnitTest.h"

class QGroundControlQmlGlobalTest : public UnitTest
{
    Q_OBJECT

private slots:
    void init() override;
    void cleanup() override;

    void _savedMapViewIsLoaded();
    void _invalidSavedMapViewIsIgnored();
    void _invalidMapViewIsIgnored();
};
