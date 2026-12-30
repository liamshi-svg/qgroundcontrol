#include "AirspaceUpdater.h"

#include <chrono>

#include <QtCore/QDir>
#include <QtCore/QLoggingCategory>
#include <QtCore/QTime>

#include "AirspaceCatalog.h"
#include "AirspaceMonitor.h"
#include "AppMessages.h"

using namespace std::chrono_literals;

namespace {

constexpr auto kFirstCheckDelay = 20s;
constexpr auto kCheckInterval = 24h;
constexpr auto kRetryInterval = 1h;

QString airspaceStagingFolder()
{
    return AirspaceMonitor::updateFolder() + QStringLiteral(".staging");
}

}  // namespace

AirspaceUpdater::AirspaceUpdater(QObject* parent)
    : QObject(parent)
    , _nextCheck(kFirstCheckDelay)
{
    connect(&_fetcher, &AirspaceFetcher::remoteChecked, this, &AirspaceUpdater::_remoteChecked);
    connect(&_fetcher, &AirspaceFetcher::downloadFinished, this, &AirspaceUpdater::_downloadFinished);
    connect(&_fetcher, &AirspaceFetcher::progress, this,
            [this](int percent) { _setStatus(true, tr("Downloading airspace data: %1%").arg(percent)); });

    _dueTimer.setInterval(10s);
    connect(&_dueTimer, &QTimer::timeout, this, &AirspaceUpdater::_checkIfDue);
    if (!QGC::runningUnitTests()) {
        _dueTimer.start();
    }
}

void AirspaceUpdater::setAutomatic(bool automatic)
{
    if (_automatic != automatic) {
        _automatic = automatic;
        emit automaticChanged();
    }
}

void AirspaceUpdater::setPaused(bool paused)
{
    if (_paused == paused) {
        return;
    }
    _paused = paused;
    if (_paused) {
        _fetcher.cancel();
    }
    emit pausedChanged();
}

void AirspaceUpdater::setCurrentFolder(const QString& folder)
{
    if (_currentFolder != folder) {
        _currentFolder = folder;
        emit currentFolderChanged();
    }
}

void AirspaceUpdater::_checkIfDue()
{
    if (_automatic && !_paused && !_busy && _nextCheck.hasExpired()) {
        check();
    }
}

void AirspaceUpdater::check()
{
    if (_busy || _paused) {
        return;
    }
    _nextCheck.setRemainingTime(kRetryInterval);
    _current = AirspaceCore::readInstalled(_currentFolder);
    _setStatus(true, tr("Checking for new airspace data"));
    _fetcher.checkRemote();
}

void AirspaceUpdater::_remoteChecked(AirspaceFetcher::Code code, const QString& detail,
                                     const AirspaceCore::Fingerprint& remote)
{
    if (code != AirspaceFetcher::Code::Ok) {
        _fail(code, detail);
        return;
    }
    if (AirspaceCore::compareWithRemote(_current, remote) == AirspaceCore::Freshness::UpToDate) {
        _nextCheck.setRemainingTime(kCheckInterval);
        _setStatus(false, tr("The airspace data is up to date (checked at %1)")
                              .arg(QTime::currentTime().toString(QStringLiteral("HH:mm"))));
        return;
    }
    _fetcher.download(airspaceStagingFolder());
}

void AirspaceUpdater::_downloadFinished(const AirspaceFetcher::Outcome& outcome)
{
    if (outcome.code != AirspaceFetcher::Code::Ok) {
        _fail(outcome.code, outcome.detail);
        return;
    }
    // Half of the zones do not disappear overnight, so rather keep the old data than miss warnings.
    if (_current.fingerprint && (outcome.redCount * 2 < _current.fingerprint->red.count ||
                                 outcome.yellowCount * 2 < _current.fingerprint->yellow.count)) {
        QDir(airspaceStagingFolder()).removeRecursively();
        _fail(AirspaceFetcher::Code::NoUsableZones, {});
        return;
    }
    const AirspaceCore::StageResult installed =
        AirspaceCore::installStaged(airspaceStagingFolder(), AirspaceMonitor::updateFolder());
    if (!installed.ok()) {
        _fail(AirspaceFetcher::Code::StageFailed, installed.detail);
        return;
    }
    _nextCheck.setRemainingTime(kCheckInterval);
    _setStatus(false, tr("The airspace data was updated: %1 red and %2 yellow zones")
                          .arg(outcome.redCount)
                          .arg(outcome.yellowCount));
    emit updated();
}

void AirspaceUpdater::_fail(AirspaceFetcher::Code code, const QString& detail)
{
    if (code == AirspaceFetcher::Code::Cancelled) {
        _setStatus(false, tr("The airspace update waits until the vehicle is disarmed"));
        _nextCheck.setRemainingTime(0);
        return;
    }
    qCWarning(airspaceDataLog) << "Could not update the airspace data:" << code << detail;
    switch (code) {
        case AirspaceFetcher::Code::NetworkError:
            _setStatus(false, tr("Could not reach the airspace server. The present data stays in use."));
            break;
        case AirspaceFetcher::Code::StageFailed:
            _setStatus(false, tr("Could not save the new airspace data. The present data stays in use."));
            break;
        default:
            _setStatus(false, tr("The airspace server sent unusable data. The present data stays in use."));
            break;
    }
}

void AirspaceUpdater::_setStatus(bool busy, const QString& status)
{
    if (_busy != busy || _status != status) {
        _busy = busy;
        _status = status;
        emit statusChanged();
    }
}
