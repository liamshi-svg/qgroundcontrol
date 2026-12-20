#include "UpdaterWindow.h"

#include <QtCore/QDir>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtWidgets/QApplication>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

using namespace AirspaceCore;

UpdaterWindow::UpdaterWindow(const QString& dataFolder, QWidget* parent)
    : QWidget(parent)
    , _dataFolder(dataFolder)
{
    setWindowTitle(tr("TTGCS Airspace Updater v%1").arg(QStringLiteral(AIRSPACE_UPDATER_VERSION)));
    setMinimumWidth(560);

    auto* grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->addWidget(new QLabel(tr("Installed data:")), 0, 0);
    _installedLabel = new QLabel;
    grid->addWidget(_installedLabel, 0, 1);
    grid->addWidget(new QLabel(tr("Status:")), 1, 0);
    _statusLabel = new QLabel;
    _statusLabel->setWordWrap(true);
    grid->addWidget(_statusLabel, 1, 1);
    grid->addWidget(new QLabel(tr("Data folder:")), 2, 0);
    _folderLabel = new QLabel;
    _folderLabel->setWordWrap(true);
    _folderLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    grid->addWidget(_folderLabel, 2, 1);

    _progress = new QProgressBar;
    _progress->setRange(0, 100);
    _progress->setVisible(false);

    _messageLabel = new QLabel;
    _messageLabel->setWordWrap(true);

    _checkButton = new QPushButton(tr("Check for updates"));
    _updateButton = new QPushButton(tr("Update airspace data"));
    _importButton = new QPushButton(tr("Import from folder..."));
    _exportButton = new QPushButton(tr("Export to folder..."));
    _openButton = new QPushButton(tr("Open data folder"));
    _folderButton = new QPushButton(tr("Change data folder..."));

    auto* mainButtons = new QHBoxLayout;
    mainButtons->addWidget(_checkButton);
    mainButtons->addWidget(_updateButton);
    auto* otherButtons = new QHBoxLayout;
    otherButtons->addWidget(_importButton);
    otherButtons->addWidget(_exportButton);
    otherButtons->addWidget(_openButton);
    otherButtons->addWidget(_folderButton);

    auto* note =
        new QLabel(tr("The data comes from the public GIS of the Civil Aeronautics Administration, and its "
                      "terms of use have not been evaluated. It is not distributed with TTGCS. After an "
                      "update, press Reload on the airspace settings page of TTGCS, or restart it."));
    note->setWordWrap(true);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(grid);
    layout->addWidget(_progress);
    layout->addWidget(_messageLabel);
    layout->addLayout(mainButtons);
    layout->addLayout(otherButtons);
    layout->addWidget(note);

    connect(_checkButton, &QPushButton::clicked, this, &UpdaterWindow::_checkRemote);
    connect(_updateButton, &QPushButton::clicked, this, &UpdaterWindow::_update);
    connect(_importButton, &QPushButton::clicked, this, &UpdaterWindow::_importFolder);
    connect(_exportButton, &QPushButton::clicked, this, &UpdaterWindow::_exportFolder);
    connect(_folderButton, &QPushButton::clicked, this, &UpdaterWindow::_chooseFolder);
    connect(_openButton, &QPushButton::clicked, this, [this]() {
        QDir().mkpath(_dataFolder);
        QDesktopServices::openUrl(QUrl::fromLocalFile(_dataFolder));
    });

    connect(&_fetcher, &AirspaceFetcher::remoteChecked, this,
            [this](AirspaceFetcher::Code code, const QString& detail, const Fingerprint& fingerprint) {
                _checking = false;
                _remote.reset();
                _remoteProblem.clear();
                if (code == AirspaceFetcher::Code::Ok) {
                    _remote = fingerprint;
                } else {
                    _remoteProblem = _describeCode(code, detail);
                }
                _setBusy(false);
                _refresh();
            });
    connect(&_fetcher, &AirspaceFetcher::progress, this, [this](int percent) { _progress->setValue(percent); });
    connect(&_fetcher, &AirspaceFetcher::downloadFinished, this, [this](const AirspaceFetcher::Outcome& outcome) {
        _progress->setVisible(false);
        if (outcome.code != AirspaceFetcher::Code::Ok) {
            _setBusy(false);
            _showMessage(_describeOutcome(outcome), true);
            return;
        }
        const StageResult installed = installStaged(_stagingFolder(), _dataFolder);
        _setBusy(false);
        if (!installed.ok()) {
            QDir(_stagingFolder()).removeRecursively();
            _showMessage(_describeStage(installed), true);
            return;
        }
        _remote = outcome.fingerprint;
        _remoteProblem.clear();
        _refresh();
        _showMessage(tr("The airspace data was updated: %1 red zones, %2 yellow zones, %3 left out. Press Reload in "
                        "TTGCS to use it.")
                         .arg(outcome.redCount)
                         .arg(outcome.yellowCount)
                         .arg(outcome.dropped),
                     false);
    });

    _refresh();
    QTimer::singleShot(0, this, &UpdaterWindow::_checkRemote);
}

QString UpdaterWindow::_stagingFolder() const
{
    return _dataFolder + QStringLiteral(".staging");
}

void UpdaterWindow::_setBusy(bool busy)
{
    for (QPushButton* button : {_checkButton, _updateButton, _importButton, _exportButton, _folderButton}) {
        button->setEnabled(!busy);
    }
}

void UpdaterWindow::_showMessage(const QString& text, bool error)
{
    _messageLabel->setStyleSheet(error ? QStringLiteral("color: #b00020;") : QString());
    _messageLabel->setText(text);
}

void UpdaterWindow::_refresh()
{
    _installed = readInstalled(_dataFolder);
    _folderLabel->setText(QDir::toNativeSeparators(_dataFolder));
    _installedLabel->setText(_installed.hasManifest ? tr("Data date %1").arg(_installed.date()) : tr("None"));

    QString status;
    if (_checking) {
        status = tr("Checking the Civil Aeronautics Administration...");
    } else if (!_remoteProblem.isEmpty()) {
        status = tr("Could not check for a newer version. %1").arg(_remoteProblem);
    } else if (!_remote) {
        status = tr("Not checked yet.");
    } else {
        switch (compareWithRemote(_installed, *_remote)) {
            case Freshness::NoData:
                status = tr("No airspace data is installed. Press \"Update airspace data\".");
                break;
            case Freshness::Unknown:
                status =
                    tr("Installed data has no check information, so it cannot be compared. Updating is recommended.");
                break;
            case Freshness::UpToDate:
                status = tr("Up to date.");
                break;
            case Freshness::Newer:
                status = tr("A newer version is available. Updating is recommended.");
                break;
        }
    }
    _statusLabel->setText(status);
}

void UpdaterWindow::_checkRemote()
{
    if (_fetcher.busy()) {
        return;
    }
    _checking = true;
    _setBusy(true);
    _refresh();
    _fetcher.checkRemote();
}

void UpdaterWindow::_update()
{
    if (_fetcher.busy()) {
        return;
    }
    _setBusy(true);
    _progress->setValue(0);
    _progress->setVisible(true);
    _showMessage(tr("Downloading airspace data..."), false);
    QDir(_stagingFolder()).removeRecursively();
    _fetcher.download(_stagingFolder());
}

void UpdaterWindow::_importFolder()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Select the folder with the airspace data"));
    if (folder.isEmpty()) {
        return;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    StageResult result = copyDatasetFromFolder(folder, _stagingFolder());
    if (result.ok()) {
        result = validateStaged(_stagingFolder());
    }
    if (result.ok()) {
        result = installStaged(_stagingFolder(), _dataFolder);
    }
    QApplication::restoreOverrideCursor();
    if (!result.ok()) {
        QDir(_stagingFolder()).removeRecursively();
        _showMessage(_describeStage(result), true);
        return;
    }
    _refresh();
    _showMessage(tr("The airspace data was imported. Press Reload in TTGCS to use it."), false);
}

void UpdaterWindow::_exportFolder()
{
    if (!_installed.hasManifest) {
        _showMessage(tr("There is no installed airspace data to export."), true);
        return;
    }
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Select the folder to export to"));
    if (folder.isEmpty()) {
        return;
    }
    if (QMessageBox::question(this, windowTitle(),
                              tr("red.geojson, yellow.geojson and source-manifest.json in this folder will be "
                                 "replaced. Nothing else in it is changed. Continue?")) != QMessageBox::Yes) {
        return;
    }
    const StageResult result = exportDataset(_dataFolder, folder);
    if (!result.ok()) {
        _showMessage(_describeStage(result), true);
        return;
    }
    _showMessage(tr("The airspace data was exported to %1.").arg(QDir::toNativeSeparators(folder)), false);
}

void UpdaterWindow::_chooseFolder()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Select the data folder of TTGCS"), _dataFolder);
    if (folder.isEmpty()) {
        return;
    }
    _dataFolder = folder;
    _refresh();
}

QString UpdaterWindow::_describeStage(const StageResult& stage) const
{
    switch (stage.status) {
        case StageStatus::Ok:
            return {};
        case StageStatus::FolderMissing:
            return tr("The folder does not exist.");
        case StageStatus::CreateFolderFailed:
            return tr("Could not create a folder for the airspace data.");
        case StageStatus::MissingFile:
            return tr("The folder has no %1.").arg(stage.detail);
        case StageStatus::CopyFailed:
            return tr("Could not copy %1.").arg(stage.detail);
        case StageStatus::WriteFailed:
            return tr("Could not save the airspace data.");
        case StageStatus::InvalidData:
            return tr("The files are not valid airspace data. The earlier data is still in use.");
        case StageStatus::InstallFailed:
            return tr("Could not replace the airspace data. The earlier data is still in use.");
    }
    return {};
}

QString UpdaterWindow::_describeCode(AirspaceFetcher::Code code, const QString& detail) const
{
    switch (code) {
        case AirspaceFetcher::Code::NetworkError:
            return tr("Download failed: %1").arg(detail);
        case AirspaceFetcher::Code::BadAnswer:
            return tr("The server sent an answer that cannot be used.");
        case AirspaceFetcher::Code::NoData:
            return tr("The server has no airspace data.");
        case AirspaceFetcher::Code::Changed:
            return tr("The airspace data changed during the download. Please try again.");
        case AirspaceFetcher::Code::NoUsableZones:
            return tr("The downloaded airspace data has no usable zones.");
        case AirspaceFetcher::Code::Ok:
        case AirspaceFetcher::Code::StageFailed:
            break;
    }
    return {};
}

QString UpdaterWindow::_describeOutcome(const AirspaceFetcher::Outcome& outcome) const
{
    if (outcome.code == AirspaceFetcher::Code::StageFailed) {
        return _describeStage(outcome.stage);
    }
    return _describeCode(outcome.code, outcome.detail);
}
