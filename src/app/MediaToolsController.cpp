#include "app/MediaToolsController.h"

#include "media/MediaProbe.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace cernia::tools {
namespace {

QString sanitizeFileStem(const QString& name) {
    QString out;
    out.reserve(name.size());
    for (QChar ch : name) {
        if (ch == QLatin1Char('<') || ch == QLatin1Char('>') || ch == QLatin1Char(':') ||
            ch == QLatin1Char('"') || ch == QLatin1Char('/') || ch == QLatin1Char('\\') ||
            ch == QLatin1Char('|') || ch == QLatin1Char('?') || ch == QLatin1Char('*') ||
            ch.unicode() < 32) {
            out.append(QLatin1Char('_'));
        } else {
            out.append(ch);
        }
    }
    out = out.trimmed();
    while (out.endsWith(QLatin1Char('.'))) out.chop(1);
    return out.isEmpty() ? QStringLiteral("cernia_output") : out.left(80);
}

QString findToolBinary(const QString& baseName) {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString exeName = baseName.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)
        ? baseName
        : (baseName + QStringLiteral(".exe"));
    const QString appCandidate = QDir(appDir).filePath(exeName);
    if (QFileInfo::exists(appCandidate) && QFileInfo(appCandidate).isFile()) {
        return QDir::toNativeSeparators(appCandidate);
    }
    const QString onPath = QStandardPaths::findExecutable(baseName);
    if (!onPath.isEmpty()) {
        return QDir::toNativeSeparators(onPath);
    }
    return {};
}

QString mapFfmpegErrorText(const QString& stderrText) {
    const QString low = stderrText.toLower();
    if (low.contains(QStringLiteral("no space left on device"))) {
        return QStringLiteral("Not enough disk space while processing.");
    }
    if (low.contains(QStringLiteral("invalid data found")) || low.contains(QStringLiteral("moov atom not found"))) {
        return QStringLiteral("This file appears corrupted or incomplete.");
    }
    if (low.contains(QStringLiteral("2nd pass has more frames")) || low.contains(QStringLiteral("can't open stats file"))) {
        return QStringLiteral("Video frame timing was inconsistent during 2-pass compression.");
    }
    if (low.contains(QStringLiteral("unknown decoder")) || low.contains(QStringLiteral("unsupported codec"))) {
        return QStringLiteral("This file uses an unsupported codec.");
    }
    if (low.contains(QStringLiteral("not divisible by 2"))) {
        return QStringLiteral("Video dimensions are incompatible with MP4 encoding.");
    }
    const QStringList lines = stderrText.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (!lines.isEmpty()) {
        return lines.last().trimmed().left(220);
    }
    return QStringLiteral("Failed to process this media file.");
}

QString mapYtdlpErrorText(const QString& stderrText) {
    const QString low = stderrText.toLower();
    if (low.contains(QStringLiteral("unsupported url"))) {
        return QStringLiteral("Unsupported URL or platform.");
    }
    if (low.contains(QStringLiteral("private video")) || low.contains(QStringLiteral("login required"))) {
        return QStringLiteral("This video is private or requires login.");
    }
    if (low.contains(QStringLiteral("video unavailable")) || low.contains(QStringLiteral("404"))) {
        return QStringLiteral("Video is unavailable or was removed.");
    }
    if (low.contains(QStringLiteral("file is larger than max-filesize"))) {
        return QStringLiteral("Downloaded file exceeds the size limit.");
    }
    const QStringList lines = stderrText.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (int i = static_cast<int>(lines.size()) - 1; i >= 0; --i) {
        const QString t = lines[i].trimmed();
        if (t.startsWith(QStringLiteral("ERROR:"), Qt::CaseInsensitive)) {
            return t.left(240);
        }
    }
    if (!lines.isEmpty()) return lines.last().trimmed().left(240);
    return QStringLiteral("Download failed.");
}

QString audioCodecForFormat(const QString& fmt) {
    if (fmt == QStringLiteral("wav")) return QStringLiteral("pcm_s16le");
    if (fmt == QStringLiteral("ogg")) return QStringLiteral("libvorbis");
    if (fmt == QStringLiteral("m4a") || fmt == QStringLiteral("aac")) return QStringLiteral("aac");
    if (fmt == QStringLiteral("flac")) return QStringLiteral("flac");
    if (fmt == QStringLiteral("opus")) return QStringLiteral("libopus");
    return QStringLiteral("libmp3lame");
}

bool isAudioExt(const QString& ext) {
    return ext == QStringLiteral("mp3") || ext == QStringLiteral("m4a") || ext == QStringLiteral("wav") ||
           ext == QStringLiteral("ogg") || ext == QStringLiteral("flac") || ext == QStringLiteral("opus") ||
           ext == QStringLiteral("aac");
}

bool isImageExt(const QString& ext) {
    return ext == QStringLiteral("png") || ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg") ||
           ext == QStringLiteral("webp") || ext == QStringLiteral("bmp") || ext == QStringLiteral("tiff") ||
           ext == QStringLiteral("tif") || ext == QStringLiteral("ico");
}

bool isVideoExt(const QString& ext) {
    return ext == QStringLiteral("mp4") || ext == QStringLiteral("mov") || ext == QStringLiteral("mkv") ||
           ext == QStringLiteral("webm") || ext == QStringLiteral("avi") || ext == QStringLiteral("flv") ||
           ext == QStringLiteral("m4v") || ext == QStringLiteral("wmv") || ext == QStringLiteral("ts");
}

bool isMediaOutputFile(const QString& path) {
    const QString s = QFileInfo(path).suffix().toLower();
    if (s == QStringLiteral("part") || s == QStringLiteral("ytdl") || s == QStringLiteral("temp") || s == QStringLiteral("tmp")) {
        return false;
    }
    return isVideoExt(s) || isAudioExt(s) || isImageExt(s);
}

}

VideoBitratePlan calculateVideoBitrates(double targetMb, double durationSec, bool hasAudio) {
    VideoBitratePlan plan;
    if (!std::isfinite(targetMb) || targetMb <= 0.0 || !std::isfinite(durationSec) || durationSec <= 0.0) {
        plan.error = QStringLiteral("Invalid target size or video duration.");
        return plan;
    }
    const double totalKbps = (targetMb * 0.95 * 8192.0) / durationSec;
    if (!hasAudio) {
        const int v = static_cast<int>(totalKbps);
        if (v < 48) {
            const double minMb = std::max(0.1, (48.0 * durationSec) / (0.95 * 8192.0));
            plan.error = QStringLiteral("Target size is too small for this video (%1s). Try at least %2 MB.")
                .arg(static_cast<int>(std::llround(durationSec)))
                .arg(minMb, 0, 'f', 1);
            return plan;
        }
        plan.videoKbps = v;
        plan.audioKbps = 0;
        plan.valid = true;
        return plan;
    }
    static constexpr int kAudioSteps[] = { 128, 96, 64, 48, 32 };
    for (int a : kAudioSteps) {
        const int v = static_cast<int>(totalKbps - static_cast<double>(a));
        if (v >= 48) {
            plan.videoKbps = v;
            plan.audioKbps = a;
            plan.valid = true;
            return plan;
        }
    }
    const double minMb = std::max(0.1, ((48.0 + 32.0) * durationSec) / (0.95 * 8192.0));
    plan.error = QStringLiteral("Target size is too small for this video (%1s). Try at least %2 MB.")
        .arg(static_cast<int>(std::llround(durationSec)))
        .arg(minMb, 0, 'f', 1);
    return plan;
}

int calculateAudioBitrate(double targetMb, double durationSec) {
    if (!std::isfinite(targetMb) || targetMb <= 0.0 || !std::isfinite(durationSec) || durationSec <= 0.0) {
        return 0;
    }
    return std::clamp(static_cast<int>((targetMb * 0.95 * 8192.0) / durationSec), 32, 320);
}

bool canStreamCopyVideo(const QString& vcodec, const QString& acodec, bool hasAudio, const QString& outFmt) {
    const QString vc = vcodec.trimmed().toLower();
    const QString ac = acodec.trimmed().toLower();
    const QString fmt = outFmt.trimmed().toLower();
    if (fmt == QStringLiteral("mp4") || fmt == QStringLiteral("mov")) {
        return (vc == QStringLiteral("h264") || vc == QStringLiteral("hevc")) &&
               (!hasAudio || ac == QStringLiteral("aac") || ac == QStringLiteral("mp3"));
    }
    if (fmt == QStringLiteral("mkv")) {
        return (vc == QStringLiteral("h264") || vc == QStringLiteral("hevc") ||
                vc == QStringLiteral("vp9") || vc == QStringLiteral("av1")) &&
               (!hasAudio || ac == QStringLiteral("aac") || ac == QStringLiteral("opus") ||
                ac == QStringLiteral("mp3") || ac == QStringLiteral("vorbis") || ac == QStringLiteral("flac"));
    }
    if (fmt == QStringLiteral("webm")) {
        return (vc == QStringLiteral("vp8") || vc == QStringLiteral("vp9") || vc == QStringLiteral("av1")) &&
               (!hasAudio || ac == QStringLiteral("opus") || ac == QStringLiteral("vorbis"));
    }
    return false;
}

int parseFfmpegProgressPercent(const QString& line, double durationSec) {
    const QString text = line.trimmed();
    if (text == QStringLiteral("progress=end")) return 100;
    if ((text.startsWith(QStringLiteral("out_time_us=")) || text.startsWith(QStringLiteral("out_time_ms="))) &&
        durationSec > 0.0) {
        const int eq = text.indexOf(QLatin1Char('='));
        if (eq < 0) return -1;
        bool ok = false;
        const qlonglong us = text.mid(eq + 1).trimmed().toLongLong(&ok);
        if (!ok || us < 0) return -1;
        const double pct = (static_cast<double>(us) / (durationSec * 1'000'000.0)) * 100.0;
        return std::clamp(static_cast<int>(std::llround(pct)), 0, 100);
    }
    return -1;
}

YtdlpProgress parseYtdlpProgressLine(const QString& line) {
    YtdlpProgress out;
    const QString t = line.trimmed();
    if (t.startsWith(QStringLiteral("CERNIA_DL:"))) {
        const QStringList parts = t.mid(10).split(QLatin1Char('|'));
        if (parts.size() >= 5) {
            out.matched = true;
            if (parts[0] == QStringLiteral("finished")) {
                out.finished = true;
                out.percent = 100;
                return out;
            }
            bool okDl = false;
            const double dl = parts[1].trimmed().toDouble(&okDl);
            bool okTot = false;
            double denom = parts[2].trimmed().toDouble(&okTot);
            if (!okTot || denom <= 0.0) {
                bool okEst = false;
                denom = parts[3].trimmed().toDouble(&okEst);
                if (!okEst) denom = 0.0;
            }
            if (okDl && denom > 0.0) {
                out.percent = std::clamp(static_cast<int>(std::llround((dl / denom) * 100.0)), 0, 100);
                return out;
            }
            QString pctStr = parts[4].trimmed();
            if (pctStr.endsWith(QLatin1Char('%'))) pctStr.chop(1);
            bool okPct = false;
            const double pct = pctStr.trimmed().toDouble(&okPct);
            if (okPct) {
                out.percent = std::clamp(static_cast<int>(std::llround(pct)), 0, 100);
            }
            return out;
        }
    }
    if (t.startsWith(QStringLiteral("CERNIA_PP:")) ||
        t.contains(QStringLiteral("[Merger]")) ||
        t.contains(QStringLiteral("[ExtractAudio]")) ||
        t.contains(QStringLiteral("[Fixup"))) {
        out.matched = true;
        out.postprocess = true;
        out.percent = 100;
        return out;
    }
    if (t.startsWith(QStringLiteral("[download]"))) {
        static const QRegularExpression rePct(QStringLiteral("([0-9]+(?:\\.[0-9]+)?)%"));
        const QRegularExpressionMatch m = rePct.match(t);
        if (m.hasMatch()) {
            out.matched = true;
            out.percent = std::clamp(static_cast<int>(std::llround(m.captured(1).toDouble())), 0, 100);
            return out;
        }
    }
    return out;
}

QString extractFirstUrl(const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) return {};
    static const QRegularExpression reHttp(QStringLiteral("https?://[^\\s<>\"'`]+"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch hm = reHttp.match(trimmed);
    if (hm.hasMatch()) {
        QString url = hm.captured(0);
        while (!url.isEmpty() && QStringLiteral("),.;!?").contains(url.back())) url.chop(1);
        return url;
    }
    static const QRegularExpression reBare(
        QStringLiteral("(?:^|\\s)((?:www\\.|m\\.|vt\\.|vm\\.|pin\\.it|youtu\\.be|fb\\.watch|fb\\.me|instagr\\.am|t\\.co|redd\\.it|v\\.redd\\.it|spoti\\.fi|spotify\\.link|on\\.soundcloud\\.com)[a-z0-9.-]*/\\S+)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch bm = reBare.match(trimmed);
    if (bm.hasMatch()) {
        QString url = bm.captured(1);
        while (!url.isEmpty() && QStringLiteral("),.;!?").contains(url.back())) url.chop(1);
        return QStringLiteral("https://") + url;
    }
    return trimmed;
}

QString detectDownloadPlatform(const QString& rawUrl) {
    QString val = extractFirstUrl(rawUrl);
    if (val.isEmpty()) return {};
    if (!val.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive) &&
        !val.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
        val = QStringLiteral("https://") + val;
    }
    const QUrl url(val);
    if (!url.isValid() || url.host().isEmpty()) return {};
    QString host = url.host().toLower();
    static const QStringList kPrefixes = {
        QStringLiteral("www."), QStringLiteral("m."), QStringLiteral("mobile."),
        QStringLiteral("mbasic."), QStringLiteral("web."), QStringLiteral("old."), QStringLiteral("np.")
    };
    for (const QString& p : kPrefixes) {
        if (host.startsWith(p)) {
            host = host.mid(p.size());
            break;
        }
    }
    if (host.contains(QStringLiteral("youtube.com")) || host == QStringLiteral("youtu.be")) return QStringLiteral("YouTube");
    if (host.contains(QStringLiteral("tiktok.com"))) return QStringLiteral("TikTok");
    if (host.contains(QStringLiteral("instagram.com")) || host == QStringLiteral("instagr.am")) return QStringLiteral("Instagram");
    if (host == QStringLiteral("threads.net") || host.endsWith(QStringLiteral(".threads.net")) ||
        host == QStringLiteral("threads.com") || host.endsWith(QStringLiteral(".threads.com"))) return QStringLiteral("Threads");
    if (host.contains(QStringLiteral("facebook.com")) || host == QStringLiteral("fb.watch") ||
        host == QStringLiteral("fb.com") || host == QStringLiteral("fb.me")) return QStringLiteral("Facebook");
    if (host == QStringLiteral("x.com") || host.contains(QStringLiteral("twitter.com")) ||
        host == QStringLiteral("t.co") || host == QStringLiteral("fxtwitter.com") ||
        host == QStringLiteral("vxtwitter.com")) return QStringLiteral("X / Twitter");
    if (host == QStringLiteral("pin.it") || host.contains(QStringLiteral("pinterest."))) return QStringLiteral("Pinterest");
    if (host.contains(QStringLiteral("reddit.com")) || host == QStringLiteral("redd.it") ||
        host == QStringLiteral("v.redd.it")) return QStringLiteral("Reddit");
    if (host.contains(QStringLiteral("pixiv.net")) || host.contains(QStringLiteral("pximg.net"))) return QStringLiteral("Pixiv");
    if (host.contains(QStringLiteral("spotify.com")) || host == QStringLiteral("spotify.link") ||
        host == QStringLiteral("spoti.fi")) return QStringLiteral("Spotify");
    if (host.contains(QStringLiteral("soundcloud.com"))) return QStringLiteral("SoundCloud");
    return {};
}

QString uniqueOutputPath(const QString& dir, const QString& stem, const QString& suffix, const QString& ext) {
    const QString cleanDir = QDir::cleanPath(dir);
    const QString safeStem = sanitizeFileStem(stem);
    const QString cleanExt = ext.trimmed().toLower().remove(QLatin1Char('.'));
    const QString base = suffix.isEmpty() ? safeStem : (safeStem + QLatin1Char('_') + suffix);
    QString candidate = QDir(cleanDir).filePath(base + QLatin1Char('.') + cleanExt);
    int idx = 1;
    while (QFileInfo::exists(candidate) && idx < 1000) {
        candidate = QDir(cleanDir).filePath(QStringLiteral("%1_%2.%3").arg(base).arg(idx++).arg(cleanExt));
    }
    return QDir::cleanPath(candidate);
}

QString formatFileSize(qint64 bytes) {
    if (bytes <= 0) return QStringLiteral("0 B");
    constexpr double kKB = 1024.0;
    constexpr double kMB = kKB * 1024.0;
    constexpr double kGB = kMB * 1024.0;
    const double d = static_cast<double>(bytes);
    if (d >= kGB) return QStringLiteral("%1 GB").arg(d / kGB, 0, 'f', 2);
    if (d >= kMB) return QStringLiteral("%1 MB").arg(d / kMB, 0, 'f', 2);
    if (d >= kKB) return QStringLiteral("%1 KB").arg(d / kKB, 0, 'f', 1);
    return QStringLiteral("%1 B").arg(bytes);
}

}

MediaToolsController::MediaToolsController(QObject* parent)
    : QObject(parent) {
    refreshTools();
}

MediaToolsController::~MediaToolsController() {
    cancelJob();
}

QString MediaToolsController::defaultDownloadDir() const {
    const QString dl = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QString base = dl.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::TempLocation) : dl;
    return QDir::cleanPath(QDir(base).filePath(QStringLiteral("Cernia")));
}

void MediaToolsController::refreshTools() {
    const QString ff = cernia::tools::findToolBinary(QStringLiteral("ffmpeg"));
    const QString yt = cernia::tools::findToolBinary(QStringLiteral("yt-dlp"));
    if (ff != ffmpegPath_ || yt != ytdlpPath_) {
        ffmpegPath_ = ff;
        ytdlpPath_ = yt;
        emit toolsChanged();
    }
}

void MediaToolsController::resetState() {
    if (isRunning_) return;
    doneSuccess_ = false;
    progress_ = 0;
    stageText_.clear();
    statusText_.clear();
    errorText_.clear();
    noteText_.clear();
    outputPath_.clear();
    summaryText_.clear();
    emit progressChanged();
    emit stateChanged();
}

void MediaToolsController::cancelJob() {
    cancelled_ = true;
    onProcessDone_ = nullptr;
    if (proc_) {
        QProcess* p = proc_;
        proc_ = nullptr;
        QObject::disconnect(p, nullptr, this, nullptr);
        p->kill();
        p->waitForFinished(1500);
        p->deleteLater();
    }
    if (!activePartialPath_.isEmpty()) {
        QFile::remove(activePartialPath_);
        activePartialPath_.clear();
    }
    cleanupWorkDir();
    if (isRunning_) {
        isRunning_ = false;
        doneSuccess_ = false;
        statusText_ = QStringLiteral("Cancelled");
        stageText_.clear();
        emit progressChanged();
        emit stateChanged();
    }
}

void MediaToolsController::cleanupWorkDir() {
    if (!workDir_.isEmpty()) {
        QDir(workDir_).removeRecursively();
        workDir_.clear();
    }
}

MediaToolsController::ProbedFile MediaToolsController::probeLocal(const QString& localPath) const {
    ProbedFile out;
    const QFileInfo fi(localPath);
    if (localPath.trimmed().isEmpty() || !fi.exists() || !fi.isFile()) {
        out.error = QStringLiteral("File not found.");
        return out;
    }
    out.sizeBytes = fi.size();
    out.suffix = fi.suffix().toLower();
    if (out.suffix == QStringLiteral("jpeg")) out.suffix = QStringLiteral("jpg");
    if (out.suffix == QStringLiteral("tif")) out.suffix = QStringLiteral("tiff");

    const QByteArray u8 = fi.absoluteFilePath().toUtf8();
    const auto info = cernia::media::probeMediaFile(std::string(u8.constData(), static_cast<size_t>(u8.size())));
    if (!info.valid) {
        if (cernia::tools::isImageExt(out.suffix)) {
            out.valid = true;
            out.kind = MediaKind::Image;
            out.kindName = QStringLiteral("image");
            return out;
        }
        out.error = QString::fromStdString(info.errorMessage);
        return out;
    }

    out.valid = true;
    out.durationSec = info.durationSec;
    out.width = info.width;
    out.height = info.height;
    out.fps = info.fps;
    out.hasAudio = info.hasAudio;
    out.vcodec = QString::fromStdString(info.videoCodec).toLower();
    out.acodec = QString::fromStdString(info.audioCodec).toLower();

    if (!out.hasAudio && (out.vcodec == QStringLiteral("gif") || out.suffix == QStringLiteral("gif"))) {
        out.valid = false;
        out.error = QStringLiteral("GIF files are not supported.");
    } else if (!out.hasAudio && info.hasVideo && (cernia::tools::isImageExt(out.suffix) || info.durationSec <= 0.1)) {
        out.kind = MediaKind::Image;
        out.kindName = QStringLiteral("image");
    } else if (info.hasVideo) {
        out.kind = MediaKind::Video;
        out.kindName = QStringLiteral("video");
    } else if (info.hasAudio) {
        out.kind = MediaKind::Audio;
        out.kindName = QStringLiteral("audio");
    } else {
        out.valid = false;
        out.error = QStringLiteral("No supported media stream found.");
    }
    return out;
}

QVariantMap MediaToolsController::inspectLocalFile(const QUrl& fileUrl) const {
    return inspectLocalPath(fileUrl.isLocalFile() ? fileUrl.toLocalFile() : fileUrl.toString());
}

QVariantMap MediaToolsController::inspectLocalPath(const QString& localPath) const {
    QVariantMap m;
    const ProbedFile pf = probeLocal(localPath);
    m.insert(QStringLiteral("valid"), pf.valid);
    m.insert(QStringLiteral("error"), pf.error);
    m.insert(QStringLiteral("path"), QDir::cleanPath(localPath));
    m.insert(QStringLiteral("fileName"), QFileInfo(localPath).fileName());
    m.insert(QStringLiteral("kind"), pf.kindName);
    m.insert(QStringLiteral("sizeBytes"), pf.sizeBytes);
    m.insert(QStringLiteral("sizeText"), cernia::tools::formatFileSize(pf.sizeBytes));
    m.insert(QStringLiteral("durationSec"), pf.durationSec);
    m.insert(QStringLiteral("width"), pf.width);
    m.insert(QStringLiteral("height"), pf.height);
    m.insert(QStringLiteral("fps"), pf.fps);
    m.insert(QStringLiteral("hasAudio"), pf.hasAudio);
    m.insert(QStringLiteral("vcodec"), pf.vcodec);
    m.insert(QStringLiteral("acodec"), pf.acodec);
    m.insert(QStringLiteral("suffix"), pf.suffix);
    return m;
}

QString MediaToolsController::detectPlatformLabel(const QString& rawUrl) const {
    return cernia::tools::detectDownloadPlatform(rawUrl);
}

QString MediaToolsController::urlToLocalPath(const QUrl& url) const {
    return url.isLocalFile() ? QDir::cleanPath(url.toLocalFile()) : url.toString();
}

QVariantList MediaToolsController::targetFormatsForKind(const QString& kind) const {
    const QString k = kind.trimmed().toLower();
    if (k == QStringLiteral("audio")) {
        return { QStringLiteral("mp3"), QStringLiteral("m4a"), QStringLiteral("wav"),
                 QStringLiteral("ogg"), QStringLiteral("flac"), QStringLiteral("opus"), QStringLiteral("aac") };
    }
    if (k == QStringLiteral("image")) {
        return { QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("webp"),
                 QStringLiteral("bmp"), QStringLiteral("tiff"), QStringLiteral("ico") };
    }
    return { QStringLiteral("mp4"), QStringLiteral("webm"), QStringLiteral("mov"), QStringLiteral("mkv"),
             QStringLiteral("avi"), QStringLiteral("mp3"), QStringLiteral("m4a") };
}

QVariantList MediaToolsController::compressPresetsForKind(const QString& kind) const {
    const QString k = kind.trimmed().toLower();
    if (k == QStringLiteral("audio")) {
        return { 2.0, 5.0, 8.0, 15.0 };
    }
    if (k == QStringLiteral("image")) {
        return { 0.5, 1.0, 2.0, 5.0 };
    }
    return { 8.0, 10.0, 25.0, 50.0 };
}

QString MediaToolsController::estimateConvertRange(
    const QString& localPath,
    const QString& kind,
    const QString& targetFormat) const {
    const ProbedFile pf = probeLocal(localPath);
    if (!pf.valid) return {};
    const QString k = kind.isEmpty() ? pf.kindName : kind.toLower();
    const QString tgt = targetFormat.trimmed().toLower();
    double lo = 0.0;
    double hi = 0.0;
    if (k == QStringLiteral("image") && pf.suffix == tgt) {
        return QStringLiteral("~%1").arg(cernia::tools::formatFileSize(pf.sizeBytes));
    }
    if (cernia::tools::isAudioExt(tgt)) {
        const double bps = tgt == QStringLiteral("wav") ? 1'411'200.0
            : (tgt == QStringLiteral("flac") ? 800'000.0 : (tgt == QStringLiteral("opus") ? 128'000.0 : 192'000.0));
        const double base = pf.durationSec > 0.0 ? (pf.durationSec * bps) / 8.0 : static_cast<double>(pf.sizeBytes) * 0.12;
        lo = std::max(1024.0, base * 0.88);
        hi = std::max(2048.0, base * 1.15);
    } else if (k == QStringLiteral("video")) {
        const double fLo = tgt == QStringLiteral("webm") ? 0.60 : (tgt == QStringLiteral("avi") ? 1.05 : 0.92);
        const double fHi = tgt == QStringLiteral("webm") ? 0.85 : (tgt == QStringLiteral("avi") ? 1.35 : 1.08);
        lo = pf.sizeBytes * fLo;
        hi = pf.sizeBytes * fHi;
    } else {
        const double fLo = tgt == QStringLiteral("bmp") ? 2.5 : (tgt == QStringLiteral("png") ? 0.9 : 0.55);
        const double fHi = tgt == QStringLiteral("bmp") ? 4.2 : (tgt == QStringLiteral("png") ? 1.5 : 1.05);
        lo = pf.sizeBytes * fLo;
        hi = pf.sizeBytes * fHi;
    }
    return QStringLiteral("~%1 - %2")
        .arg(cernia::tools::formatFileSize(static_cast<qint64>(lo)))
        .arg(cernia::tools::formatFileSize(static_cast<qint64>(hi)));
}

void MediaToolsController::beginJob(const QString& stage) {
    cancelled_ = false;
    isRunning_ = true;
    doneSuccess_ = false;
    progress_ = 2;
    stageText_ = stage;
    statusText_ = QStringLiteral("Running");
    errorText_.clear();
    noteText_.clear();
    outputPath_.clear();
    summaryText_.clear();
    stdoutBuf_.clear();
    stderrBuf_.clear();
    startClock_ = std::chrono::steady_clock::now();
    workDir_ = QDir::cleanPath(
        QStandardPaths::writableLocation(QStandardPaths::TempLocation) +
        QStringLiteral("/cernia_tools_") + QUuid::createUuid().toString(QUuid::Id128).left(10));
    QDir().mkpath(workDir_);
    emit progressChanged();
    emit stateChanged();
}

void MediaToolsController::setProgress(int pct, const QString& stage) {
    const int clamped = std::clamp(pct, 0, 100);
    if (clamped == progress_ && stage == stageText_) return;
    progress_ = clamped;
    if (!stage.isEmpty()) stageText_ = stage;
    emit progressChanged();
}

void MediaToolsController::finishSuccess(const QString& outPath, qint64 origBytes, const QString& note) {
    cleanupWorkDir();
    activePartialPath_.clear();
    const double elapsedSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - startClock_).count();
    const qint64 outBytes = QFileInfo(outPath).size();
    isRunning_ = false;
    doneSuccess_ = true;
    progress_ = 100;
    stageText_ = QStringLiteral("Complete");
    statusText_ = QStringLiteral("Done");
    outputPath_ = QDir::cleanPath(outPath);
    noteText_ = note;
    if (origBytes > 0 && outBytes > 0) {
        const double deltaPct = ((static_cast<double>(outBytes) - static_cast<double>(origBytes)) / static_cast<double>(origBytes)) * 100.0;
        const QString pctText = deltaPct <= -0.5
            ? QStringLiteral("-%1%").arg(-deltaPct, 0, 'f', 1)
            : (deltaPct >= 0.5 ? QStringLiteral("+%1%").arg(deltaPct, 0, 'f', 1) : QStringLiteral("0%"));
        summaryText_ = QStringLiteral("%1 -> %2 (%3) | %4s")
            .arg(cernia::tools::formatFileSize(origBytes))
            .arg(cernia::tools::formatFileSize(outBytes))
            .arg(pctText)
            .arg(elapsedSec, 0, 'f', 1);
    } else {
        summaryText_ = QStringLiteral("%1 | %2s")
            .arg(cernia::tools::formatFileSize(outBytes))
            .arg(elapsedSec, 0, 'f', 1);
    }
    emit progressChanged();
    emit stateChanged();
}

void MediaToolsController::finishError(const QString& error) {
    if (!activePartialPath_.isEmpty()) {
        QFile::remove(activePartialPath_);
        activePartialPath_.clear();
    }
    cleanupWorkDir();
    isRunning_ = false;
    doneSuccess_ = false;
    stageText_.clear();
    statusText_ = QStringLiteral("Failed");
    errorText_ = error;
    emit progressChanged();
    emit stateChanged();
}

void MediaToolsController::spawnProcess(
    const QString& program,
    const QStringList& args,
    const QString& workDir,
    double durationSec,
    int startPct,
    int endPct,
    const QString& stage,
    bool isYtdlp,
    std::function<void(int exitCode)> onDone) {
    stdoutBuf_.clear();
    stderrBuf_.clear();
    onProcessDone_ = std::move(onDone);
    setProgress(startPct, stage);

    auto* proc = new QProcess(this);
    proc_ = proc;
    if (!workDir.isEmpty()) proc->setWorkingDirectory(workDir);

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, durationSec, startPct, endPct, stage, isYtdlp]() {
        stdoutBuf_.append(QString::fromUtf8(proc->readAllStandardOutput()));
        int nl = stdoutBuf_.indexOf(QLatin1Char('\n'));
        while (nl >= 0) {
            const QString line = stdoutBuf_.left(nl);
            stdoutBuf_.remove(0, nl + 1);
            if (isYtdlp) {
                const QString trimmed = line.trimmed();
                if (trimmed.startsWith(QStringLiteral("[download] Destination:"))) {
                    ytdlpStreamIdx_ += 1;
                    ytdlpInStream_ = true;
                    const int p = (!ytdlpIsAudio_ && ytdlpStreamIdx_ >= 2) ? 80 : 5;
                    ytdlpLastPct_ = std::max(ytdlpLastPct_, p);
                    ytdlpLastStage_ = (ytdlpIsAudio_ || ytdlpStreamIdx_ >= 2)
                        ? QStringLiteral("Downloading audio...")
                        : QStringLiteral("Downloading video...");
                    setProgress(ytdlpLastPct_, ytdlpLastStage_);
                } else {
                    const auto pr = cernia::tools::parseYtdlpProgressLine(trimmed);
                    if (pr.matched) {
                        if (pr.finished) {
                            ytdlpInStream_ = false;
                            ytdlpLastPct_ = std::max(ytdlpLastPct_, (ytdlpIsAudio_ || ytdlpStreamIdx_ >= 2) ? 92 : 80);
                            setProgress(ytdlpLastPct_, ytdlpLastStage_);
                        } else if (pr.postprocess) {
                            ytdlpLastPct_ = std::max(ytdlpLastPct_, 94);
                            ytdlpLastStage_ = ytdlpIsAudio_
                                ? QStringLiteral("Converting audio...")
                                : QStringLiteral("Merging video and audio...");
                            setProgress(ytdlpLastPct_, ytdlpLastStage_);
                        } else if (pr.percent >= 0) {
                            if (!ytdlpInStream_) {
                                ytdlpStreamIdx_ += 1;
                                ytdlpInStream_ = true;
                            }
                            const double lo = ytdlpIsAudio_ ? 5.0 : (ytdlpStreamIdx_ <= 1 ? 5.0 : 80.0);
                            const double hi = ytdlpIsAudio_ ? 92.0 : (ytdlpStreamIdx_ <= 1 ? 80.0 : 92.0);
                            const int mapped = std::clamp(
                                static_cast<int>(std::llround(lo + (pr.percent / 100.0) * (hi - lo))),
                                ytdlpLastPct_, 98);
                            ytdlpLastPct_ = mapped;
                            ytdlpLastStage_ = (ytdlpIsAudio_ || ytdlpStreamIdx_ >= 2)
                                ? QStringLiteral("Downloading audio...")
                                : QStringLiteral("Downloading video...");
                            setProgress(mapped, ytdlpLastStage_);
                        }
                    }
                }
            } else {
                const int raw = cernia::tools::parseFfmpegProgressPercent(line, durationSec);
                if (raw >= 0) {
                    const int mapped = startPct + static_cast<int>(std::llround((raw / 100.0) * (endPct - startPct)));
                    setProgress(mapped, stage);
                }
            }
            nl = stdoutBuf_.indexOf(QLatin1Char('\n'));
        }
    });

    connect(proc, &QProcess::readyReadStandardError, this, [this, proc]() {
        stderrBuf_.append(QString::fromUtf8(proc->readAllStandardError()));
        if (stderrBuf_.size() > 16384) {
            stderrBuf_ = stderrBuf_.right(8192);
        }
    });

    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart && proc_ == proc) {
            auto cb = std::move(onProcessDone_);
            onProcessDone_ = nullptr;
            proc_ = nullptr;
            proc->deleteLater();
            if (!cancelled_ && cb) cb(-1);
        }
    });

    connect(proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this, proc](int exitCode, QProcess::ExitStatus status) {
        if (proc_ != proc) return;
        auto cb = std::move(onProcessDone_);
        onProcessDone_ = nullptr;
        proc_ = nullptr;
        stderrBuf_.append(QString::fromUtf8(proc->readAllStandardError()));
        proc->deleteLater();
        if (cancelled_ || !cb) return;
        cb(status == QProcess::NormalExit ? exitCode : -1);
    });

    proc->start(program, args);
}

bool MediaToolsController::startCompress(const QString& inputPath, double targetMb, const QString& outputDir) {
    if (isRunning_) return false;
    refreshTools();
    if (!ffmpegAvailable()) {
        finishError(QStringLiteral("ffmpeg.exe was not found on PATH or next to cernia.exe."));
        return false;
    }
    if (!std::isfinite(targetMb) || targetMb <= 0.0) {
        finishError(QStringLiteral("Target size must be greater than 0 MB."));
        return false;
    }
    const ProbedFile pf = probeLocal(inputPath);
    if (!pf.valid) {
        finishError(pf.error.isEmpty() ? QStringLiteral("Invalid media file.") : pf.error);
        return false;
    }

    const QFileInfo fi(inputPath);
    const QString destDir = outputDir.trimmed().isEmpty() ? fi.absolutePath() : QDir::cleanPath(outputDir.trimmed());
    QDir().mkpath(destDir);
    const qint64 targetBytes = static_cast<qint64>(std::llround(targetMb * 1024.0 * 1024.0));

    QString outExt = pf.suffix;
    if (pf.sizeBytes > targetBytes) {
        if (pf.kind == MediaKind::Video) outExt = QStringLiteral("mp4");
        else if (pf.kind == MediaKind::Audio) {
            if (outExt != QStringLiteral("mp3") && outExt != QStringLiteral("ogg") &&
                outExt != QStringLiteral("m4a") && outExt != QStringLiteral("opus")) {
                outExt = QStringLiteral("mp3");
            }
        }
    }
    const QString outPath = cernia::tools::uniqueOutputPath(destDir, fi.completeBaseName(), QStringLiteral("compressed"), outExt);
    beginJob(QStringLiteral("Inspecting media file..."));

    if (pf.sizeBytes <= targetBytes) {
        if (!QFile::copy(fi.absoluteFilePath(), outPath)) {
            finishError(QStringLiteral("Failed to copy output file."));
            return false;
        }
        finishSuccess(outPath, pf.sizeBytes, QStringLiteral("File is already within target size; original quality preserved."));
        return true;
    }

    activePartialPath_ = outPath;
    if (pf.kind == MediaKind::Video) {
        runVideoCompress(pf, fi.absoluteFilePath(), outPath, targetMb);
        return true;
    }
    if (pf.kind == MediaKind::Audio) {
        if (pf.durationSec <= 0.0) {
            finishError(QStringLiteral("Could not determine audio duration."));
            return false;
        }
        const int kbps = cernia::tools::calculateAudioBitrate(targetMb, pf.durationSec);
        const QString codec = cernia::tools::audioCodecForFormat(outExt);
        QStringList args = {
            QStringLiteral("-y"), QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
            QStringLiteral("-loglevel"), QStringLiteral("error"),
            QStringLiteral("-nostats"), QStringLiteral("-progress"), QStringLiteral("pipe:1"),
            QStringLiteral("-i"), fi.absoluteFilePath(),
            QStringLiteral("-vn"), QStringLiteral("-c:a"), codec,
            QStringLiteral("-b:a"), QStringLiteral("%1k").arg(kbps)
        };
        if (codec == QStringLiteral("libopus")) {
            args << QStringLiteral("-ar") << QStringLiteral("48000");
        }
        args << outPath;
        spawnProcess(ffmpegPath_, args, workDir_, pf.durationSec, 5, 98, QStringLiteral("Compressing audio..."), false,
            [this, outPath, orig = pf.sizeBytes](int code) {
                if (code != 0 || QFileInfo(outPath).size() <= 0) {
                    finishError(cernia::tools::mapFfmpegErrorText(stderrBuf_));
                    return;
                }
                finishSuccess(outPath, orig);
            });
        return true;
    }
    if (pf.kind == MediaKind::Image) {
        runImageCompressPass(fi.absoluteFilePath(), outExt, outPath, targetBytes, 0, 1.0, pf.sizeBytes);
        return true;
    }
    finishError(QStringLiteral("Unsupported media type."));
    return false;
}

void MediaToolsController::runVideoCompress(const ProbedFile& info, const QString& inputPath, const QString& outPath, double targetMb) {
    if (info.durationSec <= 0.0) {
        finishError(QStringLiteral("Could not determine video duration."));
        return;
    }
    const auto plan = cernia::tools::calculateVideoBitrates(targetMb, info.durationSec, info.hasAudio);
    if (!plan.valid) {
        finishError(plan.error);
        return;
    }

    QString vf = QStringLiteral("scale=trunc(iw/2)*2:trunc(ih/2)*2:flags=lanczos,format=yuv420p");
    if (info.fps >= 30.0) vf += QStringLiteral(",fps=30");
    const QString vbit = QStringLiteral("%1k").arg(plan.videoKbps);
    const QString passName = QStringLiteral("pass_log");

    QStringList p1 = {
        QStringLiteral("-y"), QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-nostats"), QStringLiteral("-progress"), QStringLiteral("pipe:1"),
        QStringLiteral("-i"), inputPath,
        QStringLiteral("-map"), QStringLiteral("0:v:0"), QStringLiteral("-sn"), QStringLiteral("-dn"),
        QStringLiteral("-fps_mode"), QStringLiteral("cfr"),
        QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-preset"), QStringLiteral("veryfast"),
        QStringLiteral("-x264-params"), QStringLiteral("mbtree=1"),
        QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
        QStringLiteral("-vf"), vf, QStringLiteral("-b:v"), vbit,
        QStringLiteral("-max_muxing_queue_size"), QStringLiteral("1024"),
        QStringLiteral("-pass"), QStringLiteral("1"), QStringLiteral("-passlogfile"), passName,
        QStringLiteral("-an"), QStringLiteral("-f"), QStringLiteral("null"), QStringLiteral("NUL")
    };

    QStringList p2 = {
        QStringLiteral("-y"), QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-nostats"), QStringLiteral("-progress"), QStringLiteral("pipe:1"),
        QStringLiteral("-i"), inputPath,
        QStringLiteral("-map"), QStringLiteral("0:v:0"), QStringLiteral("-sn"), QStringLiteral("-dn"),
        QStringLiteral("-fps_mode"), QStringLiteral("cfr"),
        QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-preset"), QStringLiteral("veryfast"),
        QStringLiteral("-x264-params"), QStringLiteral("mbtree=1"),
        QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
        QStringLiteral("-vf"), vf, QStringLiteral("-b:v"), vbit,
        QStringLiteral("-max_muxing_queue_size"), QStringLiteral("1024"),
        QStringLiteral("-pass"), QStringLiteral("2"), QStringLiteral("-passlogfile"), passName
    };
    if (info.hasAudio && plan.audioKbps > 0) {
        p2 << QStringLiteral("-map") << QStringLiteral("0:a:0?")
           << QStringLiteral("-c:a") << QStringLiteral("aac")
           << QStringLiteral("-b:a") << QStringLiteral("%1k").arg(plan.audioKbps)
           << QStringLiteral("-ac") << QStringLiteral("2");
    } else {
        p2 << QStringLiteral("-an");
    }
    p2 << QStringLiteral("-movflags") << QStringLiteral("+faststart") << outPath;

    const auto runAbrFallback = [this, inputPath, outPath, vf, vbit, plan, info]() {
        const int maxrate = static_cast<int>(std::llround(plan.videoKbps * 1.2));
        const int bufsize = plan.videoKbps * 2;
        QStringList fb = {
            QStringLiteral("-y"), QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
            QStringLiteral("-loglevel"), QStringLiteral("error"),
            QStringLiteral("-nostats"), QStringLiteral("-progress"), QStringLiteral("pipe:1"),
            QStringLiteral("-i"), inputPath,
            QStringLiteral("-map"), QStringLiteral("0:v:0"), QStringLiteral("-sn"), QStringLiteral("-dn"),
            QStringLiteral("-fps_mode"), QStringLiteral("cfr"),
            QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-preset"), QStringLiteral("veryfast"),
            QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
            QStringLiteral("-vf"), vf, QStringLiteral("-b:v"), vbit,
            QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxrate),
            QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufsize),
            QStringLiteral("-max_muxing_queue_size"), QStringLiteral("1024")
        };
        if (info.hasAudio && plan.audioKbps > 0) {
            fb << QStringLiteral("-map") << QStringLiteral("0:a:0?")
               << QStringLiteral("-c:a") << QStringLiteral("aac")
               << QStringLiteral("-b:a") << QStringLiteral("%1k").arg(plan.audioKbps)
               << QStringLiteral("-ac") << QStringLiteral("2");
        } else {
            fb << QStringLiteral("-an");
        }
        fb << QStringLiteral("-movflags") << QStringLiteral("+faststart") << outPath;
        spawnProcess(ffmpegPath_, fb, workDir_, info.durationSec, 50, 98, QStringLiteral("Compressing video (compatibility mode)..."), false,
            [this, outPath, orig = info.sizeBytes](int code) {
                if (code != 0 || QFileInfo(outPath).size() <= 0) {
                    finishError(cernia::tools::mapFfmpegErrorText(stderrBuf_));
                    return;
                }
                finishSuccess(outPath, orig, QStringLiteral("Used 1-pass compatibility mode for variable frame timing."));
            });
    };

    spawnProcess(ffmpegPath_, p1, workDir_, info.durationSec, 5, 45, QStringLiteral("Analyzing video (pass 1/2)..."), false,
        [this, p2, info, outPath, runAbrFallback](int code1) {
            const bool logsOk = QFileInfo::exists(QDir(workDir_).filePath(QStringLiteral("pass_log-0.log"))) &&
                                QFileInfo::exists(QDir(workDir_).filePath(QStringLiteral("pass_log-0.log.mbtree")));
            if (code1 != 0 || !logsOk) {
                runAbrFallback();
                return;
            }
            spawnProcess(ffmpegPath_, p2, workDir_, info.durationSec, 45, 98, QStringLiteral("Compressing video (pass 2/2)..."), false,
                [this, outPath, orig = info.sizeBytes, runAbrFallback](int code2) {
                    if (code2 != 0 || QFileInfo(outPath).size() <= 0) {
                        runAbrFallback();
                        return;
                    }
                    finishSuccess(outPath, orig);
                });
        });
}

void MediaToolsController::runImageCompressPass(
    const QString& inputPath,
    const QString& outFmt,
    const QString& outPath,
    qint64 targetBytes,
    int attempt,
    double scale,
    qint64 origBytes) {
    QStringList args = {
        QStringLiteral("-y"), QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-i"), inputPath,
        QStringLiteral("-map_metadata"), QStringLiteral("-1")
    };
    if (outFmt == QStringLiteral("ico")) {
        args << QStringLiteral("-vf") << QStringLiteral("scale='min(256,iw)':'min(256,ih)':force_original_aspect_ratio=decrease");
    } else if (scale < 1.0) {
        args << QStringLiteral("-vf") << QStringLiteral("scale=max(2\\,trunc(iw*%1)):-1").arg(scale, 0, 'f', 4);
    }
    if (outFmt == QStringLiteral("jpg")) {
        static constexpr int kJpgQ[5] = { 3, 7, 13, 20, 28 };
        args << QStringLiteral("-c:v") << QStringLiteral("mjpeg") << QStringLiteral("-q:v") << QString::number(kJpgQ[attempt]);
    } else if (outFmt == QStringLiteral("webp")) {
        static constexpr int kWebpQ[5] = { 85, 70, 55, 40, 25 };
        args << QStringLiteral("-c:v") << QStringLiteral("libwebp") << QStringLiteral("-quality") << QString::number(kWebpQ[attempt]);
    } else if (outFmt == QStringLiteral("bmp")) {
        args << QStringLiteral("-c:v") << QStringLiteral("bmp");
    } else if (outFmt == QStringLiteral("tiff")) {
        args << QStringLiteral("-c:v") << QStringLiteral("tiff");
    } else if (outFmt == QStringLiteral("ico")) {
        args << QStringLiteral("-f") << QStringLiteral("ico");
    } else {
        args << QStringLiteral("-c:v") << QStringLiteral("png") << QStringLiteral("-compression_level") << QStringLiteral("9");
    }
    args << QStringLiteral("-update") << QStringLiteral("1") << outPath;

    const int pct = 15 + attempt * 16;
    spawnProcess(ffmpegPath_, args, workDir_, 0.0, pct, pct + 14,
        QStringLiteral("Compressing image (pass %1/5)...").arg(attempt + 1), false,
        [this, inputPath, outFmt, outPath, targetBytes, attempt, scale, origBytes](int code) {
            if (code != 0 || QFileInfo(outPath).size() <= 0) {
                finishError(cernia::tools::mapFfmpegErrorText(stderrBuf_));
                return;
            }
            const qint64 sz = QFileInfo(outPath).size();
            if (sz <= targetBytes) {
                finishSuccess(outPath, origBytes);
                return;
            }
            if (attempt >= 4) {
                finishSuccess(outPath, origBytes, QStringLiteral("Reached 5 passes; image kept as small as possible without losing clarity."));
                return;
            }
            runImageCompressPass(inputPath, outFmt, outPath, targetBytes, attempt + 1, scale * 0.8, origBytes);
        });
}

bool MediaToolsController::startConvert(
    const QString& inputPath,
    const QString& targetFormat,
    const QString& outputDir) {
    if (isRunning_) return false;
    refreshTools();
    if (!ffmpegAvailable()) {
        finishError(QStringLiteral("ffmpeg.exe was not found on PATH or next to cernia.exe."));
        return false;
    }
    const ProbedFile pf = probeLocal(inputPath);
    if (!pf.valid) {
        finishError(pf.error.isEmpty() ? QStringLiteral("Invalid media file.") : pf.error);
        return false;
    }
    QString outFmt = targetFormat.trimmed().toLower().remove(QLatin1Char('.'));
    if (outFmt == QStringLiteral("jpeg")) outFmt = QStringLiteral("jpg");

    if (outFmt == QStringLiteral("gif")) {
        finishError(QStringLiteral("GIF format is not supported."));
        return false;
    }
    if (pf.kind == MediaKind::Video && cernia::tools::isAudioExt(outFmt) && !pf.hasAudio) {
        finishError(QStringLiteral("This video has no audio track to extract."));
        return false;
    }

    const QFileInfo fi(inputPath);
    const QString destDir = outputDir.trimmed().isEmpty() ? fi.absolutePath() : QDir::cleanPath(outputDir.trimmed());
    QDir().mkpath(destDir);
    const QString outPath = cernia::tools::uniqueOutputPath(destDir, fi.completeBaseName(), QStringLiteral("converted"), outFmt);

    beginJob(QStringLiteral("Inspecting media file..."));
    activePartialPath_ = outPath;

    if (pf.kind == MediaKind::Image && pf.suffix == outFmt) {
        if (!QFile::copy(fi.absoluteFilePath(), outPath)) {
            finishError(QStringLiteral("Failed to copy image file."));
            return false;
        }
        finishSuccess(outPath, pf.sizeBytes, QStringLiteral("Image already matches target format."));
        return true;
    }

    QStringList args = {
        QStringLiteral("-y"), QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-nostats"), QStringLiteral("-progress"), QStringLiteral("pipe:1"),
        QStringLiteral("-i"), fi.absoluteFilePath()
    };
    QString stage = QStringLiteral("Converting to %1...").arg(outFmt.toUpper());

    if (pf.kind == MediaKind::Image) {
        args << QStringLiteral("-map_metadata") << QStringLiteral("-1") << QStringLiteral("-frames:v") << QStringLiteral("1");
        if (outFmt == QStringLiteral("ico")) {
            args << QStringLiteral("-vf") << QStringLiteral("scale='min(256,iw)':'min(256,ih)':force_original_aspect_ratio=decrease")
                 << QStringLiteral("-f") << QStringLiteral("ico");
        } else if (outFmt == QStringLiteral("jpg")) {
            args << QStringLiteral("-c:v") << QStringLiteral("mjpeg") << QStringLiteral("-q:v") << QStringLiteral("2")
                 << QStringLiteral("-qmin") << QStringLiteral("1") << QStringLiteral("-update") << QStringLiteral("1");
        } else if (outFmt == QStringLiteral("webp")) {
            args << QStringLiteral("-c:v") << QStringLiteral("libwebp") << QStringLiteral("-quality") << QStringLiteral("92")
                 << QStringLiteral("-compression_level") << QStringLiteral("6") << QStringLiteral("-update") << QStringLiteral("1");
        } else if (outFmt == QStringLiteral("bmp")) {
            args << QStringLiteral("-c:v") << QStringLiteral("bmp") << QStringLiteral("-update") << QStringLiteral("1");
        } else if (outFmt == QStringLiteral("tiff")) {
            args << QStringLiteral("-c:v") << QStringLiteral("tiff") << QStringLiteral("-update") << QStringLiteral("1");
        } else {
            args << QStringLiteral("-c:v") << QStringLiteral("png") << QStringLiteral("-compression_level") << QStringLiteral("6")
                 << QStringLiteral("-update") << QStringLiteral("1");
        }
    } else if (pf.kind == MediaKind::Audio || cernia::tools::isAudioExt(outFmt)) {
        const QString codec = cernia::tools::audioCodecForFormat(outFmt);
        stage = pf.kind == MediaKind::Video
            ? QStringLiteral("Extracting %1 audio...").arg(outFmt.toUpper())
            : QStringLiteral("Converting audio to %1...").arg(outFmt.toUpper());
        args << QStringLiteral("-vn") << QStringLiteral("-c:a") << codec;
        if (codec == QStringLiteral("libopus")) args << QStringLiteral("-ar") << QStringLiteral("48000");
        if (outFmt != QStringLiteral("wav") && outFmt != QStringLiteral("flac")) {
            args << QStringLiteral("-b:a") << (outFmt == QStringLiteral("opus") ? QStringLiteral("128k") : QStringLiteral("192k"));
        }
    } else if (cernia::tools::canStreamCopyVideo(pf.vcodec, pf.acodec, pf.hasAudio, outFmt)) {
        stage = QStringLiteral("Fast remuxing to %1...").arg(outFmt.toUpper());
        args << QStringLiteral("-c") << QStringLiteral("copy");
        if (outFmt == QStringLiteral("mp4") || outFmt == QStringLiteral("mov")) {
            args << QStringLiteral("-movflags") << QStringLiteral("+faststart");
        }
    } else if (outFmt == QStringLiteral("webm")) {
        args << QStringLiteral("-c:v") << QStringLiteral("libvpx-vp9") << QStringLiteral("-deadline") << QStringLiteral("realtime")
             << QStringLiteral("-cpu-used") << QStringLiteral("4") << QStringLiteral("-crf") << QStringLiteral("32")
             << QStringLiteral("-b:v") << QStringLiteral("0")
             << QStringLiteral("-vf") << QStringLiteral("scale=trunc(iw/2)*2:trunc(ih/2)*2");
        if (pf.hasAudio) args << QStringLiteral("-c:a") << QStringLiteral("libopus") << QStringLiteral("-b:a") << QStringLiteral("128k");
        else args << QStringLiteral("-an");
    } else {
        const QString acodec = outFmt == QStringLiteral("avi") ? QStringLiteral("libmp3lame") : QStringLiteral("aac");
        args << QStringLiteral("-c:v") << QStringLiteral("libx264") << QStringLiteral("-preset") << QStringLiteral("veryfast")
             << QStringLiteral("-crf") << QStringLiteral("23") << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p")
             << QStringLiteral("-vf") << QStringLiteral("scale=trunc(iw/2)*2:trunc(ih/2)*2");
        if (pf.hasAudio) args << QStringLiteral("-c:a") << acodec << QStringLiteral("-b:a") << QStringLiteral("128k");
        else args << QStringLiteral("-an");
        if (outFmt == QStringLiteral("mp4") || outFmt == QStringLiteral("mov")) {
            args << QStringLiteral("-movflags") << QStringLiteral("+faststart");
        }
    }
    args << outPath;

    spawnProcess(ffmpegPath_, args, workDir_, pf.durationSec, 10, 98, stage, false,
        [this, outPath, orig = pf.sizeBytes](int code) {
            if (code != 0 || QFileInfo(outPath).size() <= 0) {
                finishError(cernia::tools::mapFfmpegErrorText(stderrBuf_));
                return;
            }
            finishSuccess(outPath, orig);
        });
    return true;
}

bool MediaToolsController::startDownload(const QString& rawUrl, const QString& format, const QString& outputDir) {
    if (isRunning_) return false;
    refreshTools();
    if (!ytdlpAvailable()) {
        finishError(QStringLiteral("yt-dlp.exe was not found on PATH or next to cernia.exe."));
        return false;
    }
    const QString url = cernia::tools::extractFirstUrl(rawUrl);
    if (!url.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive) &&
        !url.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
        finishError(QStringLiteral("Please enter a valid http:// or https:// media URL."));
        return false;
    }
    const QString fmt = format.trimmed().toLower();
    const bool isAudioOnly = fmt == QStringLiteral("mp3") || fmt == QStringLiteral("m4a");
    if (isAudioOnly && !ffmpegAvailable()) {
        finishError(QStringLiteral("ffmpeg.exe is required for MP3 / M4A audio extraction."));
        return false;
    }

    const QString destDir = outputDir.trimmed().isEmpty() ? defaultDownloadDir() : QDir::cleanPath(outputDir.trimmed());
    QDir().mkpath(destDir);
    beginJob(QStringLiteral("Preparing download..."));
    ytdlpStreamIdx_ = 0;
    ytdlpInStream_ = false;
    ytdlpLastPct_ = 5;
    ytdlpLastStage_ = QStringLiteral("Starting yt-dlp...");
    ytdlpIsAudio_ = isAudioOnly;

    const QString selector = isAudioOnly
        ? QStringLiteral("bestaudio[acodec!=none]/best[acodec!=none]")
        : QStringLiteral("bestvideo[ext=mp4][vcodec^=avc]+bestaudio[ext=m4a]/best[ext=mp4][vcodec^=avc][acodec!=none]/best[ext=mp4][vcodec!=none][acodec!=none]/bestvideo[vcodec!=none]+bestaudio[acodec!=none]/best[vcodec!=none]");

    QStringList args = {
        QStringLiteral("--no-playlist"),
        QStringLiteral("--playlist-items"), QStringLiteral("1"),
        QStringLiteral("--concurrent-fragments"), QStringLiteral("4"),
        QStringLiteral("--socket-timeout"), QStringLiteral("30"),
        QStringLiteral("--retries"), QStringLiteral("2"),
        QStringLiteral("--newline"),
        QStringLiteral("--progress"),
        QStringLiteral("--progress-template"), QStringLiteral("download:CERNIA_DL:%(progress.status)s|%(progress.downloaded_bytes)s|%(progress.total_bytes)s|%(progress.total_bytes_estimate)s|%(progress._percent_str)s"),
        QStringLiteral("--progress-template"), QStringLiteral("postprocess:CERNIA_PP:%(progress.status)s"),
        QStringLiteral("--restrict-filenames"),
        QStringLiteral("--no-write-subs"),
        QStringLiteral("--no-write-thumbnail"),
        QStringLiteral("--no-write-info-json"),
        QStringLiteral("-f"), selector,
        QStringLiteral("-P"), workDir_,
        QStringLiteral("-o"), QStringLiteral("%(title).80s.%(ext)s")
    };
    if (isAudioOnly) {
        args << QStringLiteral("-x") << QStringLiteral("--audio-format") << fmt << QStringLiteral("--audio-quality") << QStringLiteral("0");
    } else if (fmt == QStringLiteral("mp4")) {
        args << QStringLiteral("--merge-output-format") << QStringLiteral("mp4");
    }
    if (ffmpegAvailable()) {
        args << QStringLiteral("--ffmpeg-location") << QFileInfo(ffmpegPath_).absolutePath();
    }
    args << QStringLiteral("--") << url;

    spawnProcess(ytdlpPath_, args, workDir_, 0.0, 5, 98, QStringLiteral("Starting yt-dlp..."), true,
        [this, destDir](int code) {
            if (code != 0) {
                finishError(cernia::tools::mapYtdlpErrorText(stderrBuf_));
                return;
            }
            const QFileInfoList files = QDir(workDir_).entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Size);
            QFileInfo best;
            for (const QFileInfo& fi : files) {
                if (cernia::tools::isMediaOutputFile(fi.absoluteFilePath()) && fi.size() > best.size()) {
                    best = fi;
                }
            }
            if (!best.exists() || best.size() <= 0) {
                finishError(QStringLiteral("Download finished but no output media file was produced."));
                return;
            }
            const QString finalPath = cernia::tools::uniqueOutputPath(destDir, best.completeBaseName(), QString(), best.suffix());
            if (!QFile::rename(best.absoluteFilePath(), finalPath)) {
                if (!QFile::copy(best.absoluteFilePath(), finalPath)) {
                    finishError(QStringLiteral("Failed to move downloaded file to destination folder."));
                    return;
                }
            }
            finishSuccess(finalPath, 0);
        });
    return true;
}

void MediaToolsController::openOutputFile() const {
    if (!outputPath_.isEmpty() && QFileInfo::exists(outputPath_)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(outputPath_));
    }
}

void MediaToolsController::openOutputFolder() const {
    if (!outputPath_.isEmpty()) {
        const QString dir = QFileInfo(outputPath_).absolutePath();
        if (QFileInfo::exists(dir)) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
        }
    }
}
