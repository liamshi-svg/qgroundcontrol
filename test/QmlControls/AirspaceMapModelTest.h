#pragma once

#include "UnitTest.h"

class AirspaceMapModelTest : public UnitTest
{
    Q_OBJECT

private slots:
    void _keepsTheShapesThatStay();
    void _clearsWhileHiddenAndForNewData();
};
