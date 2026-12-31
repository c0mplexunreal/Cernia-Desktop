#pragma once

#include "timeline/TimelineModel.h"

#include <QString>

#include <functional>
#include <vector>

namespace cernia::project {

static constexpr int kSchemaVersion = 1;

struct MediaFolder {
    QString id;
    QString name;
};

struct ProjectMediaItem {
    QString sourcePath;
    QString fileName;
    QString containerFormat;
    QString containerLongName;
    QString resolutionText;
    double aspectRatio = 16.0 / 9.0;
    double fps = 30.0;
    QString fpsText;
    qint64 durationMs = 0;
    QString durationText;
    QString videoCodecText;
    QString audioCodecText;
    QString bitrateText;
    QString fileSizeText;
    qint64 fileSizeBytes = 0;
    QString folderId;
    bool hasVideo = false;
    bool hasAudio = false;
    bool missing = false;
};

struct ProjectDocument {
    int schemaVersion = kSchemaVersion;
    QString id;
    QString name = QStringLiteral("Untitled Project");
    QString createdAt;
    QString updatedAt;
    QString posterFile = QStringLiteral("poster.jpg");
    int sequenceWidth = 1920;
    int sequenceHeight = 1080;
    double sequenceFps = 30.0;
    QString sequenceBackground = QStringLiteral("#000000");
    qint64 positionMs = 0;
    int nextClipId = 1;
    std::vector<TrackState> tracks = { TrackState{}, TrackState{} };
    std::vector<TrackState> audioTracks = { TrackState{}, TrackState{} };
    std::vector<TimelineClip> clips;
    std::vector<TimelineMarker> markers;
    std::vector<MediaFolder> mediaFolders;
    std::vector<ProjectMediaItem> mediaBin;
    QStringList bundledFonts;
};

struct ProjectSummary {
    QString id;
    QString name;
    QString projectFilePath;
    QString posterPath;
    QString createdAt;
    QString updatedAt;
    int sequenceWidth = 1920;
    int sequenceHeight = 1080;
    double sequenceFps = 30.0;
    QString sequenceBackground = QStringLiteral("#000000");
    qint64 durationMs = 0;
    int clipCount = 0;
};

struct RecentProjectEntry {
    QString id;
    QString projectFilePath;
    QString lastOpenedAt;
};

QString normalizeSequenceBackground(const QString& bg);
QString defaultProjectsRoot();
QString registryFilePath();
QString sanitizeSafeName(const QString& name);
bool isNewerReleaseTag(const QString& currentTag, const QString& candidateTag);
QString autosaveFilePathFor(const QString& projectFilePath);
bool hasNewerAutosave(const QString& projectFilePath);
bool saveProjectDocument(const ProjectDocument& doc, const QString& filePath, QString& errorOut);
bool loadProjectDocument(const QString& filePath, ProjectDocument& outDoc, QString& errorOut);

class ProjectStore {
public:
    explicit ProjectStore(QString rootDir = {}, QString registryPath = {});

    QString rootDir() const { return rootDir_; }
    QString defaultSaveDir() const { return rootDir_; }
    void setDefaultSaveDir(const QString& dirPath);

    QString projectDirForId(const QString& projectId) const;
    QString projectFilePathForId(const QString& projectId) const;
    QString posterFilePathForId(const QString& projectId) const;
    bool isPathStrictlyInsideRoot(const QString& dirPath) const;

    void registerProjectFile(const QString& id, const QString& projectFilePath);
    void removeRecentEntry(const QString& projectIdOrPath);

    std::vector<ProjectSummary> listProjects() const;
    bool findProjectFilePath(const QString& projectId, QString& outFilePath) const;

    bool createProject(
        const QString& name,
        int width,
        int height,
        double fps,
        const QString& background,
        const QString& saveDir,
        ProjectDocument& outDoc,
        QString& outPath,
        QString& errorOut);
    bool createProject(
        const QString& name,
        int width,
        int height,
        double fps,
        ProjectDocument& outDoc,
        QString& outPath,
        QString& errorOut);

    bool renameProject(const QString& projectId, const QString& newName, QString& errorOut);
    bool duplicateProject(const QString& projectId, ProjectSummary& outSummary, QString& errorOut);
    bool deleteProject(const QString& projectId, QString& errorOut);
    bool deleteProject(const QString& projectId, bool deleteFiles, QString& errorOut);

    static bool exportProjectPackage(
        const QString& sourceProjectFilePath,
        const QString& targetDir,
        bool portableBundle,
        QString& outExportPath,
        QString& errorOut,
        const QStringList& extraFontPaths = {});

private:
    bool isValidProjectId(const QString& projectId) const;
    bool isSafeToDeleteProjectDir(const QString& dirPath) const;
    void loadRegistry();
    void saveRegistry() const;

    QString rootDir_;
    QString registryPath_;
    std::vector<RecentProjectEntry> recentEntries_;
};

}
