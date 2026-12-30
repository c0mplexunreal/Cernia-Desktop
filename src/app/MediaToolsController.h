#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <chrono>
#include <functional>

namespace cernia::tools {

struct VideoBitratePlan {
    int videoKbps = 0;
    int audioKbps = 0;
    bool valid = false;
    QString error;
};

struct YtdlpProgress {
    bool matched = false;
    bool finished = false;
    bool postprocess = false;
    int percent = -1;
};

VideoBitratePlan calculateVideoBitrates(double targetMb, double durationSec, bool hasAudio);
int calculateAudioBitrate(double targetMb, double durationSec);
bool canStreamCopyVideo(const QString& vcodec, const QString& acodec, bool hasAudio, const QString& outFmt);
int parseFfmpegProgressPercent(const QString& line, double durationSec);
YtdlpProgress parseYtdlpProgressLine(const QString& line);
QString extractFirstUrl(const QString& raw);
QString detectDownloadPlatform(const QString& rawUrl);
QString uniqueOutputPath(const QString& dir, const QString& stem, const QString& suffix, const QString& ext);
QString formatFileSize(qint64 bytes);

}

class MediaToolsController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isRunning READ isRunning NOTIFY stateChanged)
    Q_PROPERTY(bool doneSuccess READ doneSuccess NOTIFY stateChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString stageText READ stageText NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    Q_PROPERTY(QString noteText READ noteText NOTIFY stateChanged)
    Q_PROPERTY(QString outputPath READ outputPath NOTIFY stateChanged)
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY stateChanged)
    Q_PROPERTY(QString defaultDownloadDir READ defaultDownloadDir CONSTANT)
    Q_PROPERTY(bool ffmpegAvailable READ ffmpegAvailable NOTIFY toolsChanged)
    Q_PROPERTY(bool ytdlpAvailable READ ytdlpAvailable NOTIFY toolsChanged)
    Q_PROPERTY(QString ffmpegPath READ ffmpegPath NOTIFY toolsChanged)
    Q_PROPERTY(QString ytdlpPath READ ytdlpPath NOTIFY toolsChanged)

public:
    explicit MediaToolsController(QObject* parent = nullptr);
    ~MediaToolsController() override;

    bool isRunning() const { return isRunning_; }
    bool doneSuccess() const { return doneSuccess_; }
    int progress() const { return progress_; }
    QString stageText() const { return stageText_; }
    QString statusText() const { return statusText_; }
    QString errorText() const { return errorText_; }
    QString noteText() const { return noteText_; }
    QString outputPath() const { return outputPath_; }
    QString summaryText() const { return summaryText_; }
    QString defaultDownloadDir() const;
    bool ffmpegAvailable() const { return !ffmpegPath_.isEmpty(); }
    bool ytdlpAvailable() const { return !ytdlpPath_.isEmpty(); }
    QString ffmpegPath() const { return ffmpegPath_; }
    QString ytdlpPath() const { return ytdlpPath_; }

    Q_INVOKABLE void refreshTools();
    Q_INVOKABLE void resetState();
    Q_INVOKABLE void cancelJob();
    Q_INVOKABLE QVariantMap inspectLocalFile(const QUrl& fileUrl) const;
    Q_INVOKABLE QVariantMap inspectLocalPath(const QString& localPath) const;
    Q_INVOKABLE QString detectPlatformLabel(const QString& rawUrl) const;
    Q_INVOKABLE QString urlToLocalPath(const QUrl& url) const;
    Q_INVOKABLE QVariantList targetFormatsForKind(const QString& kind) const;
    Q_INVOKABLE QVariantList compressPresetsForKind(const QString& kind) const;
    Q_INVOKABLE QString estimateConvertRange(
        const QString& localPath,
        const QString& kind,
        const QString& targetFormat) const;

    Q_INVOKABLE bool startCompress(
        const QString& inputPath,
        double targetMb,
        const QString& outputDir = QString());

    Q_INVOKABLE bool startConvert(
        const QString& inputPath,
        const QString& targetFormat,
        const QString& outputDir = QString());

    Q_INVOKABLE bool startDownload(
        const QString& rawUrl,
        const QString& format,
        const QString& outputDir = QString());

    Q_INVOKABLE void openOutputFile() const;
    Q_INVOKABLE void openOutputFolder() const;

signals:
    void stateChanged();
    void progressChanged();
    void toolsChanged();

private:
    enum class MediaKind { Video, Audio, Image, Unknown };

    struct ProbedFile {
        bool valid = false;
        MediaKind kind = MediaKind::Unknown;
        QString kindName;
        QString error;
        qint64 sizeBytes = 0;
        double durationSec = 0.0;
        int width = 0;
        int height = 0;
        double fps = 0.0;
        bool hasAudio = false;
        QString vcodec;
        QString acodec;
        QString suffix;
    };

    ProbedFile probeLocal(const QString& localPath) const;
    void beginJob(const QString& stage);
    void setProgress(int pct, const QString& stage);
    void finishSuccess(const QString& outPath, qint64 origBytes, const QString& note = QString());
    void finishError(const QString& error);
    void cleanupWorkDir();
    void spawnProcess(
        const QString& program,
        const QStringList& args,
        const QString& workDir,
        double durationSec,
        int startPct,
        int endPct,
        const QString& stage,
        bool isYtdlp,
        std::function<void(int exitCode)> onDone);

    void runVideoCompress(const ProbedFile& info, const QString& inputPath, const QString& outPath, double targetMb);
    void runImageCompressPass(const QString& inputPath, const QString& outFmt, const QString& outPath, qint64 targetBytes, int attempt, double scale, qint64 origBytes);

    QString ffmpegPath_;
    QString ytdlpPath_;

    bool isRunning_ = false;
    bool doneSuccess_ = false;
    bool cancelled_ = false;
    int progress_ = 0;
    QString stageText_;
    QString statusText_;
    QString errorText_;
    QString noteText_;
    QString outputPath_;
    QString summaryText_;

    QString workDir_;
    QString activePartialPath_;
    QString stdoutBuf_;
    QString stderrBuf_;
    int ytdlpStreamIdx_ = 0;
    bool ytdlpInStream_ = false;
    int ytdlpLastPct_ = 5;
    QString ytdlpLastStage_;
    bool ytdlpIsAudio_ = false;
    std::chrono::steady_clock::time_point startClock_{};
    QProcess* proc_ = nullptr;
    std::function<void(int exitCode)> onProcessDone_;
};
