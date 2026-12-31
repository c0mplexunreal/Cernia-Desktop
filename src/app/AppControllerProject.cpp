#include "app/AppController.h"

#include "media/HardwareProbe.h"
#include "media/MediaProbe.h"
#include "media/FrameDecoder.h"
#include "render/FilmstripImageProvider.h"
#include "render/GpuEffectEngine.h"
#include "render/ThumbnailImageProvider.h"
#include "render/VideoPreviewItem.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <dwmapi.h>
#include <windows.h>

namespace {

QString normalizePathKey(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();
}

}

void AppController::markDirty() {
    if (appMode_ != QStringLiteral("editor") || loadingProject_) return;
    if (!ramPreviewCache_.empty() || ramPreviewRunning_) clearRamPreview();
    const bool changed = !isDirty_ || !saveStatusText_.isEmpty();
    isDirty_ = true;
    saveStatusText_.clear();
    if (changed) emit saveStateChanged();
    if (autoSaveEnabled_) autoSaveTimer_.start();
}

void AppController::teardownEditorSession() {
    autoSaveTimer_.stop();
    clearRamPreview();
    pauseInternal(false);
    filmstripNotifyTimer_.stop();
    filmstripWorker_.cancelAll();
    if (filmstripProvider_) filmstripProvider_->clear();
    if (thumbnailProvider_) thumbnailProvider_->clear();
    clearPreview();
    mediaBin_.clear();
    mediaFolders_.clear();
    nextBinOrder_ = 1;
    waveformWorker_.clearPending();
    waveformPeaks_.clear();
    cachedTextFrames_.clear();
    cachedEffectFrames_.clear();
    cachedStaticImages_.clear();
    waveformRevision_ += 1;
    emit waveformRevisionChanged();
    selectedBinIndex_ = -1;
    selectedBinIndices_.clear();
    binSelectionAnchor_ = -1;
    sourcePositionMs_ = 0;
    errorMessage_.clear();
    timelineModel_.loadProjectState({ TrackState{}, TrackState{} }, {}, 0, 1, { TrackState{}, TrackState{} });
    timelineModel_.setMarkers({});
    applyInspectorFromBinIndex(-1);
    emit mediaFoldersChanged();
    emit mediaBinChanged();
    emit playbackChanged();
}

void AppController::savePosterForCurrentProject(const QString& projectFilePath, const QString& posterFile) {
    if (projectFilePath.isEmpty() || posterFile.isEmpty()) return;
    QImage candidate;
    if (previewMode_ == QStringLiteral("program")) {
        const auto stack = timelineModel_.clipStackAtPosition(timelineModel_.positionMs());
        if (!stack.empty()) {
            const ActiveClipLookup& top = stack.back();
            if (top.isText || top.isShape) {
                const auto it = cachedTextFrames_.find(top.clipId);
                if (it != cachedTextFrames_.end()) candidate = it->second.image;
            } else {
                const auto it = cachedClipFrames_.find(top.clipId);
                if (it != cachedClipFrames_.end()) candidate = it->second.image;
            }
        }
    }
    if (candidate.isNull() && thumbnailProvider_) {
        for (const auto& e : mediaBin_) {
            if (!e.hasVideo || e.missing) continue;
            QSize sz;
            QImage thumb = thumbnailProvider_->requestImage(e.thumbId, &sz, QSize());
            if (!thumb.isNull()) {
                candidate = std::move(thumb);
                break;
            }
        }
    }
    if (candidate.isNull()) return;
    const QImage scaled = candidate.scaled(320, 180, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                              .copy(QRect(0, 0, 320, 180).intersected(QRect(0, 0, candidate.width(), candidate.height())));
    const QString posterPath = QDir(QFileInfo(projectFilePath).absolutePath()).filePath(posterFile);
    (scaled.isNull() ? candidate : scaled).save(posterPath, "JPG", 85);
}

cernia::project::ProjectDocument AppController::buildCurrentDocument() const {
    cernia::project::ProjectDocument doc;
    doc.schemaVersion = cernia::project::kSchemaVersion;
    doc.id = currentProjectId_;
    doc.name = projectName_;
    doc.createdAt = currentCreatedAt_.isEmpty()
                        ? QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)
                        : currentCreatedAt_;
    doc.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    doc.posterFile = currentPosterFile_.isEmpty() ? QStringLiteral("poster.jpg") : currentPosterFile_;
    doc.sequenceWidth = sequenceWidth_;
    doc.sequenceHeight = sequenceHeight_;
    doc.sequenceFps = sequenceFps_;
    doc.sequenceBackground = sequenceBackground_;
    doc.positionMs = timelineModel_.positionMs();
    doc.nextClipId = timelineModel_.nextClipId();
    doc.tracks = timelineModel_.trackStates();
    doc.audioTracks = timelineModel_.audioTrackStates();
    doc.clips = timelineModel_.allClips();
    doc.markers = timelineModel_.markers();
    doc.mediaFolders = mediaFolders_;

    doc.mediaBin.reserve(mediaBin_.size());
    for (const auto& e : mediaBin_) {
        cernia::project::ProjectMediaItem m;
        m.sourcePath = e.filePath;
        m.fileName = e.fileName;
        m.containerFormat = e.containerFormat;
        m.containerLongName = e.containerLongName;
        m.resolutionText = e.resolutionText;
        m.aspectRatio = e.aspectRatio;
        m.fps = e.fps;
        m.fpsText = e.fpsText;
        m.durationMs = e.durationMs;
        m.durationText = e.durationText;
        m.videoCodecText = e.videoCodecText;
        m.audioCodecText = e.audioCodecText;
        m.bitrateText = e.bitrateText;
        m.fileSizeText = e.fileSizeText;
        m.fileSizeBytes = e.fileSizeBytes;
        m.folderId = e.folderId;
        m.hasVideo = e.hasVideo;
        m.hasAudio = e.hasAudio;
        m.missing = e.missing;
        doc.mediaBin.push_back(std::move(m));
    }
    return doc;
}

void AppController::refreshProjectList() {
    const auto list = projectStore_.listProjects();
    QVariantList out;
    out.reserve(static_cast<qsizetype>(list.size()));
    for (const auto& s : list) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), s.id);
        m.insert(QStringLiteral("name"), s.name);
        m.insert(QStringLiteral("projectFilePath"), s.projectFilePath);
        QString posterUrl;
        if (!s.posterPath.isEmpty()) {
            const qint64 stamp = QFileInfo(s.posterPath).lastModified().toMSecsSinceEpoch();
            posterUrl = QUrl::fromLocalFile(s.posterPath).toString() + QStringLiteral("?t=%1").arg(stamp);
        }
        m.insert(QStringLiteral("posterUrl"), posterUrl);
        m.insert(QStringLiteral("updatedAt"), s.updatedAt);
        const QDateTime dt = QDateTime::fromString(s.updatedAt, Qt::ISODateWithMs).toLocalTime();
        m.insert(QStringLiteral("updatedText"), dt.isValid() ? dt.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QStringLiteral("-"));
        const QString fpsStr = std::abs(s.sequenceFps - std::round(s.sequenceFps)) < 0.005
                                   ? QString::number(static_cast<int>(std::llround(s.sequenceFps)))
                                   : QString::number(s.sequenceFps, 'f', 2);
        const QString durStr = formatSmpteTimecode(s.durationMs, s.sequenceFps);
        m.insert(QStringLiteral("summaryText"),
            QStringLiteral("%1x%2 \u2022 %3fps \u2022 %4").arg(s.sequenceWidth).arg(s.sequenceHeight).arg(fpsStr, durStr));
        m.insert(QStringLiteral("clipCount"), s.clipCount);
        out.push_back(m);
    }
    recentProjects_ = std::move(out);
    emit projectListChanged();
}

void AppController::setDefaultProjectsRoot(const QUrl& folderUrl) {
    if (!folderUrl.isLocalFile()) return;
    projectStore_.setDefaultSaveDir(folderUrl.toLocalFile());
    refreshProjectList();
}

bool AppController::createNewProject(
    const QString& name,
    int width,
    int height,
    double fps,
    const QString& background,
    const QString& saveDir,
    bool rememberDefault) {
    struct LoadingGuard {
        bool& flag;
        explicit LoadingGuard(bool& f) : flag(f) { flag = true; }
        ~LoadingGuard() { flag = false; }
    };

    const QString chosenDir = saveDir.trimmed().isEmpty() ? projectStore_.defaultSaveDir() : QDir::cleanPath(saveDir.trimmed());
    if (rememberDefault && !chosenDir.isEmpty()) {
        projectStore_.setDefaultSaveDir(chosenDir);
    }

    cernia::project::ProjectDocument doc;
    QString filePath;
    QString err;
    if (!projectStore_.createProject(name, width, height, fps, background, chosenDir, doc, filePath, err)) {
        projectErrorText_ = err;
        emit projectListChanged();
        return false;
    }

    LoadingGuard guard(loadingProject_);
    teardownEditorSession();
    timelineModel_.loadProjectState(doc.tracks, doc.clips, doc.positionMs, doc.nextClipId, doc.audioTracks);
    timelineModel_.setMarkers(doc.markers);

    projectErrorText_.clear();
    currentProjectId_ = doc.id;
    currentProjectPath_ = filePath;
    currentCreatedAt_ = doc.createdAt;
    currentPosterFile_ = doc.posterFile;
    projectName_ = doc.name;
    sequenceWidth_ = doc.sequenceWidth;
    sequenceHeight_ = doc.sequenceHeight;
    sequenceFps_ = doc.sequenceFps;
    sequenceBackground_ = doc.sequenceBackground;
    sequenceFpsAutoSet_ = true;
    if (sequenceWidth_ == 1920 && sequenceHeight_ == 1080) sequencePreset_ = QStringLiteral("16:9");
    else if (sequenceWidth_ == 1080 && sequenceHeight_ == 1920) sequencePreset_ = QStringLiteral("9:16");
    else if (sequenceWidth_ == 1080 && sequenceHeight_ == 1080) sequencePreset_ = QStringLiteral("1:1");
    else sequencePreset_ = QStringLiteral("Custom");

    if (previewItem_) previewItem_->setSequenceSize(sequenceWidth_, sequenceHeight_);
    previewMode_ = QStringLiteral("source");
    activePane_ = QStringLiteral("mediaBin");
    isDirty_ = false;
    saveStatusText_ = QStringLiteral("Saved");
    appMode_ = QStringLiteral("editor");

    emit projectChanged();
    emit saveStateChanged();
    emit sequenceSettingsChanged();
    emit sequenceChanged();
    emit previewModeChanged();
    emit focusChanged();
    emit appModeChanged();
    refreshProjectList();
    return true;
}

bool AppController::loadDocumentIntoEditor(
    const cernia::project::ProjectDocument& doc,
    const QString& projectFilePath,
    bool fromAutosave) {
    struct LoadingGuard {
        bool& flag;
        explicit LoadingGuard(bool& f) : flag(f) { flag = true; }
        ~LoadingGuard() { flag = false; }
    };

    LoadingGuard guard(loadingProject_);
    teardownEditorSession();

    projectErrorText_.clear();
    currentProjectId_ = doc.id;
    currentProjectPath_ = QDir::cleanPath(projectFilePath);
    currentCreatedAt_ = doc.createdAt;
    currentPosterFile_ = doc.posterFile.isEmpty() ? QStringLiteral("poster.jpg") : doc.posterFile;
    projectName_ = doc.name;
    sequenceWidth_ = doc.sequenceWidth;
    sequenceHeight_ = doc.sequenceHeight;
    sequenceFps_ = doc.sequenceFps;
    sequenceBackground_ = doc.sequenceBackground;
    sequenceFpsAutoSet_ = true;
    projectStore_.registerProjectFile(currentProjectId_, currentProjectPath_);
    if (sequenceWidth_ == 1920 && sequenceHeight_ == 1080) sequencePreset_ = QStringLiteral("16:9");
    else if (sequenceWidth_ == 1080 && sequenceHeight_ == 1920) sequencePreset_ = QStringLiteral("9:16");
    else if (sequenceWidth_ == 1080 && sequenceHeight_ == 1080) sequencePreset_ = QStringLiteral("1:1");
    else sequencePreset_ = QStringLiteral("Custom");

    if (!doc.bundledFonts.isEmpty()) {
        bool loadedFont = false;
        for (const QString& fontPath : doc.bundledFonts) {
            if (QFileInfo::exists(fontPath) && QFontDatabase::addApplicationFont(fontPath) >= 0) {
                loadedFont = true;
            }
        }
        if (loadedFont) emit availableFontsChanged();
    }

    mediaFolders_ = doc.mediaFolders;
    for (const auto& m : doc.mediaBin) {
        MediaBinEntry e;
        e.sourceId = nextThumbId_++;
        e.thumbId = QStringLiteral("thumb_%1").arg(e.sourceId);
        e.pathKey = normalizePathKey(m.sourcePath);
        e.filePath = m.sourcePath;
        e.fileName = m.fileName;
        e.containerFormat = m.containerFormat;
        e.containerLongName = m.containerLongName;
        e.resolutionText = m.resolutionText;
        e.aspectRatio = m.aspectRatio;
        e.fps = m.fps;
        e.fpsText = m.fpsText;
        e.durationMs = m.durationMs;
        e.durationText = m.durationText;
        e.videoCodecText = m.videoCodecText;
        e.audioCodecText = m.audioCodecText;
        e.bitrateText = m.bitrateText;
        e.fileSizeText = m.fileSizeText;
        e.fileSizeBytes = m.fileSizeBytes > 0 ? m.fileSizeBytes : QFileInfo(m.sourcePath).size();
        e.folderId = m.folderId;
        e.addedOrder = nextBinOrder_++;
        e.hasVideo = m.hasVideo;
        e.hasAudio = m.hasAudio || (!e.missing && e.audioCodecText != QStringLiteral("None") && e.audioCodecText != QStringLiteral("-"));
        e.missing = !QFileInfo::exists(m.sourcePath);
        const bool shouldThumb = e.hasVideo && !e.missing;
        const qint64 durThumb = e.durationMs;
        const QByteArray u8 = e.filePath.toUtf8();
        const int sourceId = e.sourceId;
        const bool missing = e.missing;
        mediaBin_.push_back(std::move(e));
        if (shouldThumb) {
            thumbnailWorker_.enqueue(std::string(u8.constData(), static_cast<size_t>(u8.size())), durThumb);
        }
        if (!missing) {
            waveformWorker_.enqueue(sourceId, std::string(u8.constData(), static_cast<size_t>(u8.size())));
        }
    }

    if (!mediaBin_.empty()) {
        selectedBinIndex_ = 0;
        selectedBinIndices_ = { 0 };
        binSelectionAnchor_ = 0;
        applyInspectorFromBinIndex(0);
    }

    timelineModel_.loadProjectState(doc.tracks, doc.clips, doc.positionMs, doc.nextClipId, doc.audioTracks);
    timelineModel_.setMarkers(doc.markers);
    if (previewItem_) previewItem_->setSequenceSize(sequenceWidth_, sequenceHeight_);

    previewMode_ = doc.clips.empty() ? QStringLiteral("source") : QStringLiteral("program");
    activePane_ = doc.clips.empty() ? QStringLiteral("mediaBin") : QStringLiteral("timeline");
    isDirty_ = fromAutosave;
    saveStatusText_ = fromAutosave ? QStringLiteral("Recovered") : QStringLiteral("Saved");
    appMode_ = QStringLiteral("editor");

    emit mediaFoldersChanged();
    emit mediaBinChanged();
    emit projectChanged();
    emit saveStateChanged();
    emit sequenceSettingsChanged();
    emit sequenceChanged();
    emit previewModeChanged();
    emit playbackChanged();
    emit selectedClipInfoChanged();
    emit selectedClipOverlayChanged();
    emit focusChanged();
    emit appModeChanged();
    refreshScrubPreview();
    return true;
}

bool AppController::openProjectFile(const QString& projectFilePath) {
    if (appMode_ == QStringLiteral("editor") && isDirty_) {
        saveCurrentProject();
    }

    if (!pendingAutosavePath_.isEmpty()) {
        pendingAutosavePath_.clear();
        pendingAutosaveMainPath_.clear();
        autosaveRecoveryMessage_.clear();
        emit autosaveRecoveryChanged();
    }

    cernia::project::ProjectDocument doc;
    QString err;
    if (!cernia::project::loadProjectDocument(projectFilePath, doc, err)) {
        projectErrorText_ = err;
        emit projectListChanged();
        return false;
    }

    const QString cleanPath = QDir::cleanPath(projectFilePath);
    loadDocumentIntoEditor(doc, cleanPath, false);

    if (cernia::project::hasNewerAutosave(cleanPath)) {
        const QString backupPath = cernia::project::autosaveFilePathFor(cleanPath);
        const QFileInfo backupInfo(backupPath);
        const QString stamp = backupInfo.lastModified().toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        pendingAutosavePath_ = backupPath;
        pendingAutosaveMainPath_ = cleanPath;
        autosaveRecoveryMessage_ = QStringLiteral("A newer auto-save backup was found from %1. Recover unsaved changes?").arg(stamp);
        emit autosaveRecoveryChanged();
    }
    return true;
}

void AppController::acceptAutosaveRecovery() {
    if (pendingAutosavePath_.isEmpty()) return;
    const QString backupPath = pendingAutosavePath_;
    const QString mainPath = pendingAutosaveMainPath_;

    cernia::project::ProjectDocument doc;
    QString err;
    const bool loaded = cernia::project::loadProjectDocument(backupPath, doc, err);

    pendingAutosavePath_.clear();
    pendingAutosaveMainPath_.clear();
    autosaveRecoveryMessage_.clear();
    emit autosaveRecoveryChanged();

    if (!loaded) {
        projectErrorText_ = err;
        emit projectListChanged();
        return;
    }
    loadDocumentIntoEditor(doc, mainPath, true);
}

void AppController::discardAutosaveRecovery() {
    if (pendingAutosavePath_.isEmpty()) return;
    QFile::remove(pendingAutosavePath_);
    pendingAutosavePath_.clear();
    pendingAutosaveMainPath_.clear();
    autosaveRecoveryMessage_.clear();
    emit autosaveRecoveryChanged();
}

bool AppController::writeAutosaveBackup() {
    if (currentProjectPath_.isEmpty() || !pendingAutosavePath_.isEmpty() || loadingProject_) {
        return false;
    }
    const QString backupPath = cernia::project::autosaveFilePathFor(currentProjectPath_);
    if (backupPath.isEmpty()) return false;
    const auto doc = buildCurrentDocument();
    QString err;
    if (!cernia::project::saveProjectDocument(doc, backupPath, err)) {
        saveStatusText_ = QStringLiteral("Auto-save failed");
        emit saveStateChanged();
        return false;
    }
    saveStatusText_ = QStringLiteral("Auto-saved backup");
    emit saveStateChanged();
    return true;
}

void AppController::removeAutosaveBackup(const QString& projectFilePath) {
    const QString backupPath = cernia::project::autosaveFilePathFor(projectFilePath);
    if (!backupPath.isEmpty() && QFileInfo::exists(backupPath)) {
        QFile::remove(backupPath);
    }
}

bool AppController::openProjectUrl(const QUrl& projectFileUrl) {
    if (!projectFileUrl.isLocalFile()) return false;
    return openProjectFile(projectFileUrl.toLocalFile());
}

bool AppController::saveCurrentProject() {
    if (currentProjectPath_.isEmpty()) return false;
    autoSaveTimer_.stop();
    saveStatusText_ = QStringLiteral("Saving...");
    emit saveStateChanged();

    savePosterForCurrentProject(currentProjectPath_, currentPosterFile_);
    const auto doc = buildCurrentDocument();
    QString err;
    if (!cernia::project::saveProjectDocument(doc, currentProjectPath_, err)) {
        projectErrorText_ = err;
        saveStatusText_ = QStringLiteral("Save failed");
        emit saveStateChanged();
        emit projectListChanged();
        return false;
    }

    removeAutosaveBackup(currentProjectPath_);
    if (!pendingAutosavePath_.isEmpty() && pendingAutosaveMainPath_.compare(currentProjectPath_, Qt::CaseInsensitive) == 0) {
        pendingAutosavePath_.clear();
        pendingAutosaveMainPath_.clear();
        autosaveRecoveryMessage_.clear();
        emit autosaveRecoveryChanged();
    }
    isDirty_ = false;
    saveStatusText_ = QStringLiteral("Saved");
    emit saveStateChanged();
    refreshProjectList();
    return true;
}

bool AppController::saveCurrentProjectAs(const QUrl& targetFileUrl) {
    if (!targetFileUrl.isLocalFile()) return false;
    QString path = targetFileUrl.toLocalFile();
    if (!path.endsWith(QStringLiteral(".cernia"), Qt::CaseInsensitive)) {
        path += QStringLiteral(".cernia");
    }

    const QString oldDir = QFileInfo(currentProjectPath_).absolutePath();
    const QString newDir = QFileInfo(path).absolutePath();
    if (!oldDir.isEmpty() && oldDir.compare(newDir, Qt::CaseInsensitive) != 0 && !currentPosterFile_.isEmpty()) {
        const QString oldPoster = QDir(oldDir).filePath(currentPosterFile_);
        const QString newPoster = QDir(newDir).filePath(currentPosterFile_);
        if (QFileInfo::exists(oldPoster) && !QFileInfo::exists(newPoster)) {
            QDir().mkpath(newDir);
            QFile::copy(oldPoster, newPoster);
        }
    }

    currentProjectPath_ = QDir::cleanPath(path);
    const QString base = QFileInfo(path).completeBaseName();
    if (!base.isEmpty() && base.compare(QStringLiteral("project"), Qt::CaseInsensitive) != 0) {
        projectName_ = base;
    }
    projectStore_.registerProjectFile(currentProjectId_, currentProjectPath_);
    emit projectChanged();
    return saveCurrentProject();
}

void AppController::goHome() {
    autoSaveTimer_.stop();
    if (appMode_ == QStringLiteral("editor") && isDirty_) {
        saveCurrentProject();
    } else if (appMode_ == QStringLiteral("editor") && !currentProjectPath_.isEmpty()) {
        savePosterForCurrentProject(currentProjectPath_, currentPosterFile_);
    }

    teardownEditorSession();
    currentProjectId_.clear();
    currentProjectPath_.clear();
    currentCreatedAt_.clear();
    isDirty_ = false;
    saveStatusText_.clear();
    appMode_ = QStringLiteral("hub");
    emit projectChanged();
    emit saveStateChanged();
    emit appModeChanged();
    refreshProjectList();
}

bool AppController::renameHubProject(const QString& projectId, const QString& newName) {
    QString err;
    if (!projectStore_.renameProject(projectId, newName, err)) {
        projectErrorText_ = err;
        emit projectListChanged();
        return false;
    }
    projectErrorText_.clear();
    refreshProjectList();
    return true;
}

bool AppController::duplicateHubProject(const QString& projectId) {
    cernia::project::ProjectSummary sum;
    QString err;
    if (!projectStore_.duplicateProject(projectId, sum, err)) {
        projectErrorText_ = err;
        emit projectListChanged();
        return false;
    }
    projectErrorText_.clear();
    refreshProjectList();
    return true;
}

bool AppController::deleteHubProject(const QString& projectId, bool deleteFiles) {
    QString err;
    if (!projectStore_.deleteProject(projectId, deleteFiles, err)) {
        projectErrorText_ = err;
        emit projectListChanged();
        return false;
    }
    projectErrorText_.clear();
    refreshProjectList();
    return true;
}

void AppController::exportHubProject(const QString& projectId, const QUrl& targetDirUrl, bool portableBundle) {
    if (!targetDirUrl.isLocalFile() || isExporting_) return;
    QString srcProjectPath;
    if (!projectStore_.findProjectFilePath(projectId, srcProjectPath)) {
        projectErrorText_ = QStringLiteral("Project file not found for export");
        emit projectListChanged();
        return;
    }

    const QString targetDir = targetDirUrl.toLocalFile();
    if (exportThread_.joinable()) {
        exportThread_.join();
    }
    isExporting_ = true;
    exportStatusText_ = portableBundle ? QStringLiteral("Exporting bundle...") : QStringLiteral("Exporting project...");
    projectErrorText_.clear();
    emit exportStatusChanged();
    emit projectListChanged();

    QSettings fontSettings(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    const QStringList customFonts = fontSettings.value(QStringLiteral("customFonts/paths")).toStringList();

    exportThread_ = std::thread([this, srcProjectPath, targetDir, portableBundle, customFonts]() {
        QString outPath;
        QString err;
        const bool ok = cernia::project::ProjectStore::exportProjectPackage(
            srcProjectPath, targetDir, portableBundle, outPath, err, customFonts);
        QMetaObject::invokeMethod(
            this,
            [this, ok, outPath, err]() {
                isExporting_ = false;
                if (ok) {
                    exportStatusText_ = QStringLiteral("Exported to %1").arg(QFileInfo(outPath).fileName());
                    projectErrorText_.clear();
                } else {
                    exportStatusText_.clear();
                    projectErrorText_ = err.isEmpty() ? QStringLiteral("Export failed") : err;
                }
                emit exportStatusChanged();
                emit projectListChanged();
            },
            Qt::QueuedConnection);
    });
}

void AppController::openProjectFolder(const QString& projectId) {
    const QString dir = projectStore_.projectDirForId(projectId);
    if (!dir.isEmpty() && QFileInfo::exists(dir)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    }
}

bool AppController::relinkMediaItem(int index, const QUrl& newFileUrl) {
    if (!newFileUrl.isLocalFile() || index < 0 || index >= static_cast<int>(mediaBin_.size())) {
        return false;
    }
    const QString newPath = newFileUrl.toLocalFile();
    const QByteArray utf8 = newPath.toUtf8();
    const std::string utf8Str(utf8.constData(), static_cast<size_t>(utf8.size()));
    const auto info = cernia::media::probeMediaFile(utf8Str);
    if (!info.valid) {
        errorMessage_ = QString::fromStdString(info.errorMessage);
        emit mediaChanged();
        return false;
    }

    MediaBinEntry& e = mediaBin_[static_cast<size_t>(index)];
    const QString oldPath = e.filePath;
    e.pathKey = normalizePathKey(QString::fromStdString(info.filePath));
    e.filePath = QString::fromStdString(info.filePath);
    e.fileName = QString::fromStdString(info.fileName);
    e.durationMs = std::max<qint64>(0, static_cast<qint64>(std::llround(info.durationSec * 1000.0)));
    e.fps = (info.hasVideo && info.fps > 0.5) ? info.fps : 30.0;
    e.durationText = formatSmpteTimecode(e.durationMs, e.fps);
    e.hasVideo = info.hasVideo;
    e.hasAudio = info.hasAudio;
    e.missing = false;
    if (info.hasVideo && info.width > 0 && info.height > 0) {
        e.resolutionText = QStringLiteral("%1 x %2").arg(info.width).arg(info.height);
        e.aspectRatio = static_cast<double>(info.width) / static_cast<double>(info.height);
    }

    if (filmstripProvider_) {
        filmstripProvider_->removeSourcePrefix(QStringLiteral("fs_%1_").arg(e.sourceId));
    }
    timelineModel_.relinkSourcePath(oldPath, e.filePath, e.fileName, e.durationMs, e.aspectRatio);
    if (e.hasVideo) {
        thumbnailWorker_.enqueue(utf8Str, e.durationMs);
    }
    waveformPeaks_.erase(e.sourceId);
    waveformWorker_.enqueue(e.sourceId, utf8Str);
    if (selectedBinIndex_ == index) {
        applyInspectorFromBinIndex(index);
    }
    markDirty();
    emit mediaBinChanged();
    refreshScrubPreview();
    return true;
}

void AppController::flushBeforeExit() {
    autoSaveTimer_.stop();
    if (appMode_ == QStringLiteral("editor") && isDirty_) {
        saveCurrentProject();
    } else if (appMode_ == QStringLiteral("editor") && !currentProjectPath_.isEmpty()) {
        savePosterForCurrentProject(currentProjectPath_, currentPosterFile_);
    }
}

QVariantMap AppController::loadWorkspaceLayout() const {
    QSettings settings(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    settings.beginGroup(QStringLiteral("workspaceLayout"));
    const int layoutVersion = settings.value(QStringLiteral("layoutVersion"), 1).toInt();
    const bool legacyLayout = layoutVersion < 4;
    QVariantMap out;
    out.insert(QStringLiteral("hasSaved"), settings.value(QStringLiteral("hasSaved"), false).toBool());
    out.insert(QStringLiteral("windowX"),
        std::clamp(settings.value(QStringLiteral("windowX"), 100).toInt(), -100000, 100000));
    out.insert(QStringLiteral("windowY"),
        std::clamp(settings.value(QStringLiteral("windowY"), 100).toInt(), -100000, 100000));
    out.insert(QStringLiteral("windowWidth"),
        std::clamp(settings.value(QStringLiteral("windowWidth"), 1440).toInt(), 640, 7680));
    out.insert(QStringLiteral("windowHeight"),
        std::clamp(settings.value(QStringLiteral("windowHeight"), 900).toInt(), 480, 4320));
    out.insert(QStringLiteral("windowMaximized"),
        settings.value(QStringLiteral("windowMaximized"), false).toBool());
    out.insert(QStringLiteral("leftPanelWidth"),
        legacyLayout
            ? 380
            : std::clamp(settings.value(QStringLiteral("leftPanelWidth"), 380).toInt(), 160, 3000));
    out.insert(QStringLiteral("leftPanelVisible"),
        settings.value(QStringLiteral("leftPanelVisible"), true).toBool());
    out.insert(QStringLiteral("panelsSwapped"),
        settings.value(QStringLiteral("panelsSwapped"), false).toBool());
    out.insert(QStringLiteral("timelineOnTop"),
        settings.value(QStringLiteral("timelineOnTop"), false).toBool());
    out.insert(QStringLiteral("timelineVisible"),
        settings.value(QStringLiteral("timelineVisible"), true).toBool());
    out.insert(QStringLiteral("customWorkspaces"),
        settings.value(QStringLiteral("customWorkspaces"), QStringLiteral("[]")).toString());
    out.insert(QStringLiteral("inspectorVisible"),
        legacyLayout ? true : settings.value(QStringLiteral("inspectorVisible"), true).toBool());
    out.insert(QStringLiteral("inspectorWidth"),
        legacyLayout ? 380 : std::clamp(settings.value(QStringLiteral("inspectorWidth"), 380).toInt(), 180, 3000));
    out.insert(QStringLiteral("timelineExpanded"),
        settings.value(QStringLiteral("timelineExpanded"), true).toBool());
    out.insert(QStringLiteral("timelineMaximized"),
        settings.value(QStringLiteral("timelineMaximized"), false).toBool());
    out.insert(QStringLiteral("timelineHeight"),
        std::clamp(settings.value(QStringLiteral("timelineHeight"), 236).toInt(), 80, 3000));
    out.insert(QStringLiteral("leftTabIndex"),
        legacyLayout ? 0 : std::clamp(settings.value(QStringLiteral("leftTabIndex"), 0).toInt(), 0, 5));
    out.insert(QStringLiteral("rightTabIndex"),
        legacyLayout ? 2 : std::clamp(settings.value(QStringLiteral("rightTabIndex"), 2).toInt(), 0, 4));
    QString previewQuality = settings.value(QStringLiteral("previewQuality"), QStringLiteral("full")).toString();
    if (previewQuality != QStringLiteral("half") && previewQuality != QStringLiteral("quarter") && previewQuality != QStringLiteral("eighth")) {
        previewQuality = QStringLiteral("full");
    }
    out.insert(QStringLiteral("previewQuality"), previewQuality);
    settings.endGroup();
    return out;
}

void AppController::saveWorkspaceLayout(const QVariantMap& layout) {
    QSettings settings(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    settings.beginGroup(QStringLiteral("workspaceLayout"));
    settings.setValue(QStringLiteral("layoutVersion"), 4);
    settings.setValue(QStringLiteral("hasSaved"), true);
    settings.setValue(QStringLiteral("windowX"),
        std::clamp(layout.value(QStringLiteral("windowX"), 100).toInt(), -100000, 100000));
    settings.setValue(QStringLiteral("windowY"),
        std::clamp(layout.value(QStringLiteral("windowY"), 100).toInt(), -100000, 100000));
    settings.setValue(QStringLiteral("windowWidth"),
        std::clamp(layout.value(QStringLiteral("windowWidth"), 1440).toInt(), 640, 7680));
    settings.setValue(QStringLiteral("windowHeight"),
        std::clamp(layout.value(QStringLiteral("windowHeight"), 900).toInt(), 480, 4320));
    settings.setValue(QStringLiteral("windowMaximized"),
        layout.value(QStringLiteral("windowMaximized"), false).toBool());
    settings.setValue(QStringLiteral("leftPanelWidth"),
        std::clamp(layout.value(QStringLiteral("leftPanelWidth"), 380).toInt(), 160, 3000));
    settings.setValue(QStringLiteral("leftPanelVisible"),
        layout.value(QStringLiteral("leftPanelVisible"), true).toBool());
    settings.setValue(QStringLiteral("panelsSwapped"),
        layout.value(QStringLiteral("panelsSwapped"), false).toBool());
    settings.setValue(QStringLiteral("timelineOnTop"),
        layout.value(QStringLiteral("timelineOnTop"), false).toBool());
    settings.setValue(QStringLiteral("timelineVisible"),
        layout.value(QStringLiteral("timelineVisible"), true).toBool());
    settings.setValue(QStringLiteral("customWorkspaces"),
        layout.value(QStringLiteral("customWorkspaces"), QStringLiteral("[]")).toString());
    settings.setValue(QStringLiteral("inspectorVisible"),
        layout.value(QStringLiteral("inspectorVisible"), true).toBool());
    settings.setValue(QStringLiteral("inspectorWidth"),
        std::clamp(layout.value(QStringLiteral("inspectorWidth"), 380).toInt(), 180, 3000));
    settings.setValue(QStringLiteral("timelineExpanded"),
        layout.value(QStringLiteral("timelineExpanded"), true).toBool());
    settings.setValue(QStringLiteral("timelineMaximized"),
        layout.value(QStringLiteral("timelineMaximized"), false).toBool());
    settings.setValue(QStringLiteral("timelineHeight"),
        std::clamp(layout.value(QStringLiteral("timelineHeight"), 236).toInt(), 80, 3000));
    settings.setValue(QStringLiteral("leftTabIndex"),
        std::clamp(layout.value(QStringLiteral("leftTabIndex"), 0).toInt(), 0, 5));
    settings.setValue(QStringLiteral("rightTabIndex"),
        std::clamp(layout.value(QStringLiteral("rightTabIndex"), 2).toInt(), 0, 4));
    QString previewQuality = layout.value(QStringLiteral("previewQuality"), previewQuality_).toString();
    if (previewQuality != QStringLiteral("half") && previewQuality != QStringLiteral("quarter") && previewQuality != QStringLiteral("eighth")) {
        previewQuality = QStringLiteral("full");
    }
    settings.setValue(QStringLiteral("previewQuality"), previewQuality);
    settings.endGroup();
    settings.sync();
}

bool AppController::exportCurrentFramePng(const QUrl& targetFileUrl) {
    if (!targetFileUrl.isLocalFile()) return false;
    QString outPath = targetFileUrl.toLocalFile();
    if (!outPath.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) {
        outPath += QStringLiteral(".png");
    }
    const qint64 posMs = timelineModel_.positionMs();
    const auto stack = timelineModel_.clipStackAtPosition(posMs);
    const int seqW = std::max(16, sequenceWidth_);
    const int seqH = std::max(16, sequenceHeight_);
    cernia::exporter::ExportCompositor compositor(
        seqW, seqH, seqW, seqH, sequenceBackground_, true);

    std::optional<TimelineClip> activeCam;
    if (const auto camClip = timelineModel_.activeCameraAtPosition(posMs)) {
        activeCam = evaluateClipAt(*camClip, posMs);
    }

    std::vector<cernia::exporter::CompositeLayer> layers;
    layers.reserve(stack.size());
    for (const auto& entry : stack) {
        const auto* clip = timelineModel_.clipById(entry.clipId);
        if (!clip) continue;
        const TimelineClip eval = evaluateClipAt(*clip, posMs);
        TimelineClip world = resolveLayerWorldTransform(timelineModel_.allClips(), eval, posMs);
        if (activeCam) applyCameraTransform(world, *activeCam);

        cernia::exporter::CompositeLayer layer;
        layer.trackIndex = entry.trackIndex;
        layer.scale = world.scale;
        layer.scaleY = world.scaleY;
        layer.offsetX = world.offsetX;
        layer.offsetY = world.offsetY;
        layer.opacity = entry.opacity;
        layer.layerOrder = entry.layerOrder;
        layer.rotationDeg = world.rotationDeg;
        layer.pivotX = world.pivotX;
        layer.pivotY = world.pivotY;
        layer.offsetZ = world.offsetZ;
        layer.skewX = world.skewX;
        layer.skewY = world.skewY;
        layer.flipH = world.flipH;
        layer.flipV = world.flipV;
        layer.blendMode = eval.blendMode;
        layer.maskMode = eval.maskMode;
        layer.groupId = eval.groupId;
        layer.groupMask = eval.groupMask;

        if (entry.isText || entry.isShape) {
            const auto rendered = cernia::media::renderVectorLayerTight(
                cernia::media::textSpecFromClip(eval, seqW, seqH));
            if (rendered.image.isNull()) continue;
            layer.image = rendered.image;
            layer.useNativeSize = true;
            layer.centerShiftX = rendered.centerShiftX;
            layer.centerShiftY = rendered.centerShiftY;
        } else {
            const auto it = cachedClipFrames_.find(entry.clipId);
            if (it == cachedClipFrames_.end() || it->second.image.isNull()) continue;
            layer.image = it->second.image;
            cernia::media::LayerStyleSpec style;
            style.fillMode = eval.fillMode;
            style.fillColor = eval.textColor;
            style.fillColor2 = eval.fillColor2;
            style.fillGradientType = eval.fillGradientType;
            style.fillGradientAngle = eval.fillGradientAngle;
            style.strokeEnabled = eval.strokeEnabled;
            style.strokeColor = eval.outlineColor;
            style.strokeWidth = eval.outlineWidth;
            style.strokeStyle = eval.strokeStyle;
            style.borderEnabled = eval.borderEnabled;
            style.borderColor = eval.borderColor;
            style.borderWidth = eval.borderWidth;
            style.borderAlign = eval.borderAlign;
            style.shadowEnabled = eval.shadowEnabled;
            style.shadowColor = eval.shadowColor;
            style.shadowAlpha = eval.shadowAlpha;
            style.shadowBlur = eval.shadowBlur;
            style.shadowOffsetX = eval.shadowOffsetX;
            style.shadowOffsetY = eval.shadowOffsetY;
            if (cernia::media::hasActiveRasterStyle(style)) {
                auto styled = cernia::media::applyRasterLayerStyle(layer.image, style);
                layer.image = std::move(styled.image);
                layer.scale *= styled.scaleFactor;
                layer.scaleY *= styled.scaleFactor;
            }
        }
        if (eval.hasActiveEffects()) {
            const int preW = layer.image.width();
            const int preH = layer.image.height();
            const double fxTimeSec = std::max(0.0, static_cast<double>(posMs - clip->startMs) / 1000.0);
            layer.image = cernia::media::applyLayerEffects(layer.image, eval.effects, false, fxTimeSec);
            if (!layer.useNativeSize && !layer.image.isNull() && preW > 0 && preH > 0) {
                layer.contentAspect = static_cast<double>(preW) / static_cast<double>(preH);
                layer.expandX = static_cast<double>(layer.image.width()) / static_cast<double>(preW);
                layer.expandY = static_cast<double>(layer.image.height()) / static_cast<double>(preH);
            }
        }
        layers.push_back(std::move(layer));
    }

    const QImage& composed = compositor.composeFrame(layers);
    return composed.save(outPath, "PNG");
}

void AppController::setHwDecodeEnabled(bool enabled) {
    if (hwDecodeEnabled_ == enabled) return;
    hwDecodeEnabled_ = enabled;
    cernia::media::setD3D11VaEnabled(enabled);
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.setValue(QStringLiteral("preferences/hwDecodeEnabled"), enabled);

    pauseInternal(false);
    for (auto& entry : clipDecoders_) {
        if (entry.second) entry.second->clear();
    }
    cachedClipFrames_.clear();
    reprobeHardware();
    emit preferencesChanged();
    if (appMode_ == QStringLiteral("editor")) {
        refreshScrubPreview();
    }
}

void AppController::setGpuEffectsEnabled(bool enabled) {
    if (gpuEffectsEnabled_ == enabled) return;
    gpuEffectsEnabled_ = enabled;
    cernia::render::setGpuEffectsEnabled(enabled);
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.setValue(QStringLiteral("preferences/gpuEffectsEnabled"), enabled);
    cachedEffectFrames_.clear();
    reprobeHardware();
    emit preferencesChanged();
    if (appMode_ == QStringLiteral("editor")) {
        if (isPlaying_) pushProgramLayersToPreview();
        else refreshScrubPreview();
    }
}

void AppController::setAutoSaveEnabled(bool enabled) {
    if (autoSaveEnabled_ == enabled) return;
    autoSaveEnabled_ = enabled;
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.setValue(QStringLiteral("preferences/autoSaveEnabled"), enabled);
    if (!enabled) autoSaveTimer_.stop();
    else if (isDirty_ && appMode_ == QStringLiteral("editor")) autoSaveTimer_.start();
    emit preferencesChanged();
}

void AppController::setAutoSaveIntervalSec(int seconds) {
    const int clamped = std::clamp(seconds, 5, 120);
    if (autoSaveIntervalSec_ == clamped) return;
    autoSaveIntervalSec_ = clamped;
    autoSaveTimer_.setInterval(clamped * 1000);
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.setValue(QStringLiteral("preferences/autoSaveIntervalSec"), clamped);
    emit preferencesChanged();
}

void AppController::setAutoCheckUpdates(bool enabled) {
    if (autoCheckUpdates_ == enabled) return;
    autoCheckUpdates_ = enabled;
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.setValue(QStringLiteral("preferences/autoCheckUpdates"), enabled);
    emit preferencesChanged();
}

void AppController::clearRenderCache() {
    const int clearedCount = static_cast<int>(
        cachedClipFrames_.size() + cachedTextFrames_.size() +
        cachedEffectFrames_.size() + cachedStaticImages_.size());
    cachedClipFrames_.clear();
    cachedTextFrames_.clear();
    cachedEffectFrames_.clear();
    cachedStaticImages_.clear();
    if (filmstripProvider_) {
        filmstripProvider_->clear();
        filmstripRevision_ += 1;
        emit filmstripRevisionChanged();
    }
    cacheStatusText_ = clearedCount > 0
        ? QStringLiteral("Cleared %1 cached frame entries").arg(clearedCount)
        : QStringLiteral("Render cache cleared");
    emit preferencesChanged();
    if (appMode_ == QStringLiteral("editor") && !isPlaying_) {
        refreshScrubPreview();
    }
}

void AppController::checkForUpdates(bool userInitiated) {
    if (updateCheckState_ == QStringLiteral("checking")) return;
    updateCheckState_ = QStringLiteral("checking");
    updateStatusText_ = QStringLiteral("Checking GitHub Releases...");
    emit updateStatusChanged();

    QNetworkRequest req(QUrl(QStringLiteral("https://api.github.com/repos/c0mplexunreal/Cernia-Desktop/releases?per_page=5")));
    req.setRawHeader("User-Agent", "Cernia-Desktop/1.2.0-tester");
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(4500);

    QNetworkReply* reply = updateNam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, userInitiated]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            updateCheckState_ = userInitiated ? QStringLiteral("error") : QStringLiteral("idle");
            updateStatusText_ = userInitiated
                ? QStringLiteral("Could not reach GitHub Releases")
                : QString();
            emit updateStatusChanged();
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isArray()) {
            updateCheckState_ = userInitiated ? QStringLiteral("error") : QStringLiteral("idle");
            updateStatusText_ = userInitiated ? QStringLiteral("Unexpected GitHub response") : QString();
            emit updateStatusChanged();
            return;
        }

        QString newestTag;
        QString newestUrl;
        const QJsonArray arr = doc.array();
        for (const QJsonValue& val : arr) {
            if (!val.isObject()) continue;
            const QJsonObject obj = val.toObject();
            if (obj.value(QStringLiteral("draft")).toBool(false)) continue;
            const QString tag = obj.value(QStringLiteral("tag_name")).toString().trimmed();
            const QString htmlUrl = obj.value(QStringLiteral("html_url")).toString().trimmed();
            if (tag.isEmpty()) continue;
            if (newestTag.isEmpty() || cernia::project::isNewerReleaseTag(newestTag, tag)) {
                newestTag = tag;
                newestUrl = htmlUrl;
            }
        }

        if (!newestTag.isEmpty() && cernia::project::isNewerReleaseTag(appVersion(), newestTag)) {
            updateAvailable_ = true;
            latestReleaseTag_ = newestTag;
            latestReleaseUrl_ = newestUrl.isEmpty()
                ? QStringLiteral("https://github.com/c0mplexunreal/Cernia-Desktop/releases")
                : newestUrl;
            updateCheckState_ = QStringLiteral("available");
            updateStatusText_ = QStringLiteral("Update available: %1").arg(newestTag);
        } else {
            updateAvailable_ = false;
            latestReleaseTag_ = newestTag;
            latestReleaseUrl_ = newestUrl;
            updateCheckState_ = QStringLiteral("upToDate");
            updateStatusText_ = QStringLiteral("Up to date (v%1)").arg(appVersion());
        }
        emit updateStatusChanged();
    });
}

void AppController::openLatestReleasePage() {
    const QString url = latestReleaseUrl_.isEmpty()
        ? QStringLiteral("https://github.com/c0mplexunreal/Cernia-Desktop/releases")
        : latestReleaseUrl_;
    QDesktopServices::openUrl(QUrl(url));
}

void AppController::runHardwareCheck(bool includeBenchmark) {
    if (hardwareCheckRunning_) return;
    hardwareCheckRunning_ = true;
    cernia::media::HardwareReport specs = cernia::media::probeHardwareSpecs();
    hardwareReport_ = specs.toVariantMap();
    emit hardwareCheckChanged();

    if (!includeBenchmark) {
        hardwareCheckRunning_ = false;
        emit hardwareCheckChanged();
        return;
    }

    QThread* worker = QThread::create([this, specs]() {
        const cernia::media::HardwareReport done = cernia::media::runHardwareBenchmark(specs);
        QMetaObject::invokeMethod(this, [this, done]() {
            hardwareReport_ = done.toVariantMap();
            hardwareCheckRunning_ = false;
            emit hardwareCheckChanged();
        }, Qt::QueuedConnection);
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

void AppController::applyRecommendedHardwareSettings() {
    const QString recProxy = hardwareReport_.value(QStringLiteral("recPreviewQuality"), QStringLiteral("half")).toString();
    const bool recHw = hardwareReport_.value(QStringLiteral("recHwDecode"), true).toBool();
    const bool recGpu = hardwareReport_.value(QStringLiteral("recGpuEffects"), true).toBool();
    setHwDecodeEnabled(recHw);
    setGpuEffectsEnabled(recGpu);
    setPreviewQuality(recProxy);
    dismissHardwareCheck();
}

void AppController::dismissHardwareCheck() {
    hardwareCheckDone_ = true;
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.setValue(QStringLiteral("onboarding/hardwareCheckDone"), true);
    emit hardwareCheckChanged();
}

void AppController::setThemePreset(const QString& preset) {
    const QString clean = preset.trimmed().toLower();
    themePreset_ = clean.isEmpty() ? QStringLiteral("obsidian") : clean;
    themeCustomCanvas_.clear();
    themeCustomSurface_.clear();
    themeCustomAccent_.clear();
    themeCustomText_.clear();
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.setValue(QStringLiteral("theme/preset"), themePreset_);
    prefs.remove(QStringLiteral("theme/canvas"));
    prefs.remove(QStringLiteral("theme/surface"));
    prefs.remove(QStringLiteral("theme/accent"));
    prefs.remove(QStringLiteral("theme/text"));
    emit themeChanged();
}

void AppController::setThemeCustomColor(const QString& role, const QString& hex) {
    const QColor c(hex);
    if (!c.isValid()) return;
    const QString clean = c.name(QColor::HexRgb);
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    if (role == QStringLiteral("canvas")) {
        themeCustomCanvas_ = clean;
        prefs.setValue(QStringLiteral("theme/canvas"), clean);
    } else if (role == QStringLiteral("surface")) {
        themeCustomSurface_ = clean;
        prefs.setValue(QStringLiteral("theme/surface"), clean);
    } else if (role == QStringLiteral("accent")) {
        themeCustomAccent_ = clean;
        prefs.setValue(QStringLiteral("theme/accent"), clean);
    } else if (role == QStringLiteral("text")) {
        themeCustomText_ = clean;
        prefs.setValue(QStringLiteral("theme/text"), clean);
    } else {
        return;
    }
    emit themeChanged();
}

void AppController::resetThemeToPreset() {
    setThemePreset(themePreset_);
}

void AppController::setHubWallpaper(const QUrl& url) {
    const QString local = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (local.isEmpty() || !QFileInfo::exists(local)) return;
    hubWallpaperPath_ = QDir::cleanPath(local);
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.setValue(QStringLiteral("theme/hubWallpaper"), hubWallpaperPath_);
    emit themeChanged();
}

void AppController::clearHubWallpaper() {
    hubWallpaperPath_.clear();
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.remove(QStringLiteral("theme/hubWallpaper"));
    emit themeChanged();
}

void AppController::setEditorWallpaper(const QUrl& url) {
    const QString local = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (local.isEmpty() || !QFileInfo::exists(local)) return;
    editorWallpaperPath_ = QDir::cleanPath(local);
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.setValue(QStringLiteral("theme/editorWallpaper"), editorWallpaperPath_);
    emit themeChanged();
}

void AppController::clearEditorWallpaper() {
    editorWallpaperPath_.clear();
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.remove(QStringLiteral("theme/editorWallpaper"));
    emit themeChanged();
}

void AppController::setWallpaperParams(double opacity, double blur, double dim) {
    wallpaperOpacity_ = std::clamp(opacity, 0.05, 0.65);
    wallpaperBlur_ = std::clamp(blur, 0.0, 32.0);
    wallpaperDim_ = std::clamp(dim, 0.15, 0.88);
    QSettings prefs(QStringLiteral("Cernia"), QStringLiteral("Cernia"));
    prefs.setValue(QStringLiteral("theme/wallpaperOpacity"), wallpaperOpacity_);
    prefs.setValue(QStringLiteral("theme/wallpaperBlur"), wallpaperBlur_);
    prefs.setValue(QStringLiteral("theme/wallpaperDim"), wallpaperDim_);
    emit themeChanged();
}

void AppController::syncWindowTitleBarColor(const QString& bgHex, bool isDark) {
    const QColor c(bgHex);
    if (!c.isValid()) return;
    for (QWindow* w : QGuiApplication::topLevelWindows()) {
        if (auto* qw = qobject_cast<QQuickWindow*>(w)) {
            const auto hwnd = reinterpret_cast<HWND>(qw->winId());
            if (!hwnd) continue;
            const BOOL dark = isDark ? TRUE : FALSE;
            constexpr DWORD kImmersiveDarkMode = 20;
            constexpr DWORD kImmersiveDarkModeLegacy = 19;
            if (FAILED(DwmSetWindowAttribute(hwnd, kImmersiveDarkMode, &dark, sizeof(dark)))) {
                DwmSetWindowAttribute(hwnd, kImmersiveDarkModeLegacy, &dark, sizeof(dark));
            }
            constexpr DWORD kCaptionColor = 35;
            const COLORREF caption = RGB(c.red(), c.green(), c.blue());
            DwmSetWindowAttribute(hwnd, kCaptionColor, &caption, sizeof(caption));
            break;
        }
    }
}

int AppController::freezeFrameAtPlayhead(int clipId) {
    if (previewMode_ != QStringLiteral("program") || timelineModel_.count() == 0) return -1;
    const qint64 posMs = timelineModel_.positionMs();
    const TimelineClip* target = clipId >= 0 ? timelineModel_.clipById(clipId) : nullptr;
    if (!target && timelineModel_.selectedClipId() >= 0) {
        target = timelineModel_.clipById(timelineModel_.selectedClipId());
    }
    if (!target || target->isAudio || target->isNull || target->isCamera) {
        target = nullptr;
        int bestOrder = -1;
        for (const auto& c : timelineModel_.allClips()) {
            if (c.isAudio || c.isNull || c.isCamera || c.missing || !c.layerVisible) continue;
            if (posMs >= c.startMs && posMs < c.startMs + c.durationMs && c.layerOrder > bestOrder) {
                bestOrder = c.layerOrder;
                target = &c;
            }
        }
    }
    if (!target) return -1;

    const TimelineClip eval = evaluateClipAt(*target, posMs);
    QImage frameImg;
    if (target->isText || target->isShape) {
        frameImg = ensureVectorFrame(eval).image;
    } else if (QStringList{QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("bmp"), QStringLiteral("webp"), QStringLiteral("tga")}.contains(QFileInfo(target->sourcePath).suffix().toLower())) {
        frameImg = cachedStaticImage(target->sourcePath);
    } else {
        const qint64 srcMs = integrateClipSourceMs(*target, posMs);
        cernia::media::DecodedFrame decoded;
        std::string err;
        const QByteArray u8 = target->sourcePath.toUtf8();
        if (!cernia::media::decodeSingleFrameSync(
                std::string(u8.constData(), static_cast<size_t>(u8.size())),
                srcMs, decoded, err, 3840, false) ||
            !decoded.rgba || decoded.width <= 0 || decoded.height <= 0) {
            return -1;
        }
        frameImg = QImage(decoded.rgba->data(), decoded.width, decoded.height, decoded.width * 4, QImage::Format_RGBA8888).copy();
    }
    if (frameImg.isNull()) return -1;

    const QString baseDir = currentProjectPath_.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/Cernia_FreezeFrames")
        : QFileInfo(currentProjectPath_).absolutePath() + QStringLiteral("/freeze_frames");
    QDir().mkpath(baseDir);
    const QString outPath = QStringLiteral("%1/freeze_%2_%3.png").arg(baseDir).arg(target->id).arg(posMs);
    if (!frameImg.save(outPath, "PNG")) return -1;

    ensureBinEntry(outPath, false);
    const int targetTrack = std::min(target->trackIndex + 1, std::max(0, timelineModel_.trackCount() - 1));
    const double aspect = frameImg.height() > 0 ? static_cast<double>(frameImg.width()) / static_cast<double>(frameImg.height()) : target->aspectRatio;
    const QString label = QStringLiteral("Freeze %1").arg(target->fileName);
    const int newId = timelineModel_.addClipAt(outPath, label, 2000, targetTrack, posMs, aspect);
    if (newId > 0) {
        timelineModel_.updateLayerTransform(
            newId, eval.scale, eval.scaleY, eval.scaleLinked,
            eval.offsetX, eval.offsetY, eval.rotationDeg,
            eval.pivotX, eval.pivotY, eval.opacity, eval.blendMode, false);
        timelineModel_.setSelectedClipId(newId);
    }
    return newId;
}

int AppController::extractAudioFromClip(int clipId) {
    const int targetId = clipId >= 0 ? clipId : timelineModel_.selectedClipId();
    const TimelineClip* src = timelineModel_.clipById(targetId);
    if (!src || src->isAudio || src->isText || src->isShape || src->isNull || src->isCamera || src->sourcePath.isEmpty()) {
        return -1;
    }
    const cernia::media::MediaInfo probe = cernia::media::probeMediaFile(src->sourcePath.toStdString());
    if (!probe.valid || !probe.hasAudio) {
        return -1;
    }
    return timelineModel_.extractAudioFromClip(targetId);
}
