#include <QtCore/QCommandLineParser>
#include <QtCore/QDir>
#include <QtCore/QLocale>
#include <QtCore/QMetaEnum>
#include <QtCore/QTextStream>
#include <QtCore/QTranslator>
#include <QtWidgets/QApplication>

#include "AirspaceDataset.h"
#include "AirspaceFetcher.h"
#include "UpdaterWindow.h"

using namespace AirspaceCore;

namespace {

QString describe(const AirspaceFetcher::Outcome& outcome)
{
    return QStringLiteral("%1 %2").arg(
        QString::fromLatin1(QMetaEnum::fromType<AirspaceFetcher::Code>().valueToKey(static_cast<int>(outcome.code))),
        outcome.detail);
}

/// Exit code: 0 when up to date, 1 when something newer exists or it cannot be told, 2 on an error.
int runCheck(const QString& folder)
{
    AirspaceFetcher fetcher;
    int exitCode = 2;
    QTextStream out(stdout);
    QObject::connect(&fetcher, &AirspaceFetcher::remoteChecked, &fetcher,
                     [&](AirspaceFetcher::Code code, const QString& detail, const Fingerprint& remote) {
                         const InstalledInfo installed = readInstalled(folder);
                         out << "folder: " << folder << "\n"
                             << "installed: " << (installed.hasManifest ? installed.date() : QStringLiteral("none"))
                             << "\n";
                         if (code != AirspaceFetcher::Code::Ok) {
                             out << "status: error " << detail << "\n";
                         } else {
                             switch (compareWithRemote(installed, remote)) {
                                 case Freshness::UpToDate:
                                     out << "status: up-to-date\n";
                                     exitCode = 0;
                                     break;
                                 case Freshness::Newer:
                                     out << "status: newer\n";
                                     exitCode = 1;
                                     break;
                                 case Freshness::Unknown:
                                     out << "status: unknown\n";
                                     exitCode = 1;
                                     break;
                                 case Freshness::NoData:
                                     out << "status: no-data\n";
                                     exitCode = 1;
                                     break;
                             }
                         }
                         out.flush();
                         QCoreApplication::exit(exitCode);
                     });
    fetcher.checkRemote();
    QCoreApplication::exec();
    return exitCode;
}

int runUpdate(const QString& folder)
{
    AirspaceFetcher fetcher;
    const QString staging = folder + QStringLiteral(".staging");
    int exitCode = 2;
    QTextStream out(stdout);
    QObject::connect(&fetcher, &AirspaceFetcher::downloadFinished, &fetcher,
                     [&](const AirspaceFetcher::Outcome& outcome) {
                         if (outcome.code != AirspaceFetcher::Code::Ok) {
                             out << "update failed: " << describe(outcome) << "\n";
                             QDir(staging).removeRecursively();
                         } else if (const StageResult installed = installStaged(staging, folder); !installed.ok()) {
                             out << "update failed: could not replace the data\n";
                             QDir(staging).removeRecursively();
                         } else {
                             out << "updated: red " << outcome.redCount << " yellow " << outcome.yellowCount
                                 << " left out " << outcome.dropped << " date " << outcome.retrievedAt.left(10) << "\n";
                             exitCode = 0;
                         }
                         out.flush();
                         QCoreApplication::exit(exitCode);
                     });
    QDir(staging).removeRecursively();
    fetcher.download(staging);
    QCoreApplication::exec();
    return exitCode;
}

}  // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("TTGCSAirspaceUpdater"));
    QApplication::setApplicationVersion(QStringLiteral(AIRSPACE_UPDATER_VERSION));

    QTranslator translator;
    if (translator.load(QLocale(), QStringLiteral("airspace_updater"), QStringLiteral("_"), QStringLiteral(":/i18n"))) {
        QApplication::installTranslator(&translator);
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(UpdaterWindow::tr("Adds or updates the airspace data of TTGCS."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption folderOption(QStringLiteral("folder"), UpdaterWindow::tr("Data folder to read and write."),
                                          QStringLiteral("dir"));
    const QCommandLineOption organizationOption(
        QStringLiteral("organization"),
        UpdaterWindow::tr("Organization name of the TTGCS build, which names the shared data folder."),
        QStringLiteral("name"), QStringLiteral("TTGroundControl"));
    const QCommandLineOption checkOption(
        QStringLiteral("check"), UpdaterWindow::tr("Only check whether the data is up to date and print the result."));
    const QCommandLineOption updateOption(QStringLiteral("update"),
                                          UpdaterWindow::tr("Update the data without opening a window."));
    parser.addOption(checkOption);
    parser.addOption(updateOption);
    parser.addOption(folderOption);
    parser.addOption(organizationOption);
    parser.process(app);

    const QString folder = parser.isSet(folderOption)
                               ? parser.value(folderOption)
                               : AirspaceCore::sharedDataDirectory(parser.value(organizationOption));

    if (parser.isSet(checkOption)) {
        return runCheck(folder);
    }
    if (parser.isSet(updateOption)) {
        return runUpdate(folder);
    }

    UpdaterWindow window(folder);
    window.show();
    return QApplication::exec();
}
