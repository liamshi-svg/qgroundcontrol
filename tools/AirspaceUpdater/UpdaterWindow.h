#pragma once

#include <optional>

#include <QtWidgets/QWidget>

#include "AirspaceDataset.h"
#include "AirspaceFetcher.h"

class QLabel;
class QProgressBar;
class QPushButton;

/// The window of the airspace updater: shows what is installed, whether the public GIS has something newer,
/// and updates, imports or exports the data.
class UpdaterWindow : public QWidget
{
    Q_OBJECT

public:
    explicit UpdaterWindow(const QString& dataFolder, QWidget* parent = nullptr);

private:
    void _checkRemote();
    void _update();
    void _importFolder();
    void _exportFolder();
    void _chooseFolder();
    void _refresh();
    void _setBusy(bool busy);
    void _showMessage(const QString& text, bool error);
    QString _stagingFolder() const;
    QString _describeStage(const AirspaceCore::StageResult& stage) const;
    QString _describeOutcome(const AirspaceFetcher::Outcome& outcome) const;
    QString _describeCode(AirspaceFetcher::Code code, const QString& detail) const;

    QString _dataFolder;
    AirspaceFetcher _fetcher;
    AirspaceCore::InstalledInfo _installed;
    std::optional<AirspaceCore::Fingerprint> _remote;
    QString _remoteProblem;
    bool _checking = false;

    QLabel* _installedLabel = nullptr;
    QLabel* _statusLabel = nullptr;
    QLabel* _folderLabel = nullptr;
    QLabel* _messageLabel = nullptr;
    QProgressBar* _progress = nullptr;
    QPushButton* _checkButton = nullptr;
    QPushButton* _updateButton = nullptr;
    QPushButton* _importButton = nullptr;
    QPushButton* _exportButton = nullptr;
    QPushButton* _openButton = nullptr;
    QPushButton* _folderButton = nullptr;
};
