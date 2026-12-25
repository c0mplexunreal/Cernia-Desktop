#pragma once

#include "export/ExportEngine.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>

class AppController;

class ExportController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isExporting READ isExporting NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(qint64 currentFrame READ currentFrame NOTIFY progressChanged)
    Q_PROPERTY(qint64 totalFrames READ totalFrames NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString actualEncoderText READ actualEncoderText NOTIFY stateChanged)
    Q_PROPERTY(bool usedFallback READ usedFallback NOTIFY stateChanged)
    Q_PROPERTY(QString etaText READ etaText NOTIFY progressChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    Q_PROPERTY(QString outputPath READ outputPath NOTIFY stateChanged)
    Q_PROPERTY(bool doneSuccess READ doneSuccess NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap availableEncoders READ availableEncoders CONSTANT)

public:
    explicit ExportController(AppController* appController, QObject* parent = nullptr);
    ~ExportController() override;

    bool isExporting() const { return isExporting_; }
    double progress() const { return progress_; }
    qint64 currentFrame() const { return currentFrame_; }
    qint64 totalFrames() const { return totalFrames_; }
    QString statusText() const { return statusText_; }
    QString actualEncoderText() const { return actualEncoderText_; }
    bool usedFallback() const { return usedFallback_; }
    QString etaText() const { return etaText_; }
    QString errorText() const { return errorText_; }
    QString outputPath() const { return outputPath_; }
    bool doneSuccess() const { return doneSuccess_; }
    QVariantMap availableEncoders() const { return availableEncoders_; }

    Q_INVOKABLE QString defaultOutputPathForName(const QString& projectName) const;
    Q_INVOKABLE QString estimateOutputSizeText(qint64 durationMs, qint64 videoBitrateBps, int audioBitrateBps) const;
    Q_INVOKABLE QVariantMap inspectProjectForExport(const QString& projectFilePath) const;

    Q_INVOKABLE bool startExportFromEditor(
        const QString& outputPath,
        int width,
        int height,
        double fps,
        const QString& codec,
        bool preferNvenc,
        qint64 videoBitrateBps,
        int audioBitrateBps);

    Q_INVOKABLE bool startExportFromProject(
        const QString& projectFilePath,
        const QString& outputPath,
        int width,
        int height,
        double fps,
        const QString& codec,
        bool preferNvenc,
        qint64 videoBitrateBps,
        int audioBitrateBps);

    Q_INVOKABLE void cancelExport();
    Q_INVOKABLE void openOutputFile() const;
    Q_INVOKABLE void openOutputFolder() const;
    Q_INVOKABLE void resetState();

signals:
    void stateChanged();
    void progressChanged();

private:
    bool launchJob(cernia::exporter::ExportJobSpec spec);
    void onPollTimer();
    void joinWorker();

    AppController* appController_ = nullptr;
    QVariantMap availableEncoders_;

    bool isExporting_ = false;
    double progress_ = 0.0;
    qint64 currentFrame_ = 0;
    qint64 totalFrames_ = 0;
    QString statusText_;
    QString actualEncoderText_;
    bool usedFallback_ = false;
    QString etaText_;
    QString errorText_;
    QString outputPath_;
    bool doneSuccess_ = false;

    std::shared_ptr<cernia::exporter::ExportProgress> activeProgress_;
    std::atomic<bool> cancelFlag_{false};
    std::mutex resultMutex_;
    cernia::exporter::ExportResult pendingResult_;
    std::chrono::steady_clock::time_point startClock_{};
    std::thread worker_;
    QTimer pollTimer_;
};
