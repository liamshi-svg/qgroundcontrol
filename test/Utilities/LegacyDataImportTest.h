#pragma once

#include "PortableTest.h"

class LegacyDataImportTest : public PortableTest
{
    Q_OBJECT

private slots:
    void _organizationSelectsPaths();
    void _applicationSelectsPaths();
    void _importSettingsCopiesAndKeepsOriginals();
    void _importSettingsKeepsExistingSettings();
    void _importMapCacheCopiesDatabaseAndLog();
    void _importSaveFolderCopiesOnce();
    void _importSaveFolderWithoutLegacyFolderCreatesNothing();
    void _importMapCacheKeepsExistingDatabase();
    void _importWithoutLegacyDataCreatesNothing();
};
