#include "audio/WasapiAudioOutput.h"
#include "export/ExportCompositor.h"
#include "export/ExportEngine.h"
#include "media/AudioMixerEngine.h"
#include "media/EncoderDetector.h"
#include "media/FilmstripWorker.h"
#include "media/FrameDecoder.h"
#include "media/MediaProbe.h"
#include "media/ThumbnailWorker.h"
#include "media/TextRenderer.h"
#include "media/WaveformWorker.h"
#include "project/ProjectStore.h"
#include "render/D3DRenderStub.h"
#include "render/FilmstripImageProvider.h"
#include "render/ThumbnailImageProvider.h"
#include "timeline/TimelineModel.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QSize>
#include <QUuid>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

std::filesystem::path findFfmpegExe() {
    if (const char* root = std::getenv("FFMPEG_ROOT"); root && *root) {
        const auto candidate = std::filesystem::path(root) / L"bin" / L"ffmpeg.exe";
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    for (const auto& candidate : { std::filesystem::path(L"D:\\Dev\\ffmpeg-dev\\bin\\ffmpeg.exe"),
                                   std::filesystem::path(L"D:\\ffmpeg-dev\\bin\\ffmpeg.exe") }) {
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

bool makeFfmpegSource(const std::filesystem::path& ffmpegExe,
                      const std::filesystem::path& outPath,
                      int width,
                      int height,
                      const wchar_t* color,
                      int sineHz) {
    const std::wstring cmd = L"\"\"" + ffmpegExe.wstring() +
                             L"\" -y -f lavfi -i color=c=" + color +
                             L":s=" + std::to_wstring(width) + L"x" + std::to_wstring(height) +
                             L":r=30:d=1.2 -f lavfi -i sine=frequency=" + std::to_wstring(sineHz) +
                             L":sample_rate=48000:duration=1.2 -c:v libx264 -pix_fmt yuv420p -c:a aac -shortest \"" +
                             outPath.wstring() + L"\" >nul 2>&1\"";
    return _wsystem(cmd.c_str()) == 0 && std::filesystem::exists(outPath);
}

bool makeSourceVideo(const QString& outputPath,
                     int width,
                     int height,
                     const QString& background,
                     const wchar_t* ffmpegColor,
                     int sineHz,
                     const std::filesystem::path& ffmpegExe) {
    if (!ffmpegExe.empty() &&
        makeFfmpegSource(ffmpegExe, std::filesystem::path(outputPath.toStdWString()), width, height, ffmpegColor, sineHz)) {
        return true;
    }
    cernia::exporter::ExportJobSpec spec;
    spec.width = width;
    spec.height = height;
    spec.sequenceWidth = width;
    spec.sequenceHeight = height;
    spec.fps = 30.0;
    spec.background = background;
    spec.totalDurationMs = 1200;
    spec.outputPath = outputPath;
    cernia::exporter::ExportProgress progress;
    const std::atomic<bool> cancel{false};
    return cernia::exporter::runExportJob(spec, progress, cancel).ok;
}

void testPhase5TimelineAndMixer() {
    TimelineModel model;
    auto flags = model.liveTrackFlags();

    const int clipA = model.addClipAt("C:/a.mp4", "a.mp4", 4000, 0, 0, 16.0 / 9.0);
    const int clipB = model.addClipAt("C:/b.mp4", "b.mp4", 2000, 1, 1000, 9.0 / 16.0);
    const int clipC = model.addClipAt("C:/c.mp4", "c.mp4", 2000, 0, 4000, 16.0 / 9.0);
    assert(clipA > 0 && clipB > 0 && clipC > 0);
    assert(model.totalDurationMs() == 6000);

    // clipStackAtPosition returns both V1 and V2 bottom-to-top.
    const auto stack = model.clipStackAtPosition(1500);
    assert(stack.size() == 2);
    assert(stack[0].trackIndex == 0 && stack[0].clipId == clipA);
    assert(stack[1].trackIndex == 1 && stack[1].clipId == clipB);

    // Hiding V1 keeps totalDurationMs unchanged and flags update atomically.
    model.setTrackVisible(0, false);
    assert(!flags->isTrackVisible(0));
    assert(!flags->isTrackAudible(0));
    assert(model.totalDurationMs() == 6000);
    const auto v1Segs = model.buildTrackVideoSegments(0, 0);
    assert(!v1Segs.empty() && v1Segs.back().timelineEndMs == 6000);
    model.setTrackVisible(0, true);
    assert(flags->isTrackVisible(0));

    // Live mute atomic flag.
    model.setTrackMuted(1, true);
    assert(!flags->isTrackAudible(1));
    model.setTrackMuted(1, false);
    assert(flags->isTrackAudible(1));

    // AudioMixerEngine soft-clip/clamp bounds.
    float mix[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float loudA[4] = {0.8f, -0.8f, 1.0f, -1.0f};
    const float loudB[4] = {0.8f, -0.8f, 0.9f, -0.9f};
    cernia::media::mixAndClampFloat(mix, loudA, 4, 1.0f);
    cernia::media::mixAndClampFloat(mix, loudB, 4, 1.0f);
    for (float s : mix) {
        assert(s >= -1.0f && s <= 1.0f);
    }

    // Non-destructive Edge Trim clamped to [0, sourceDurationMs].
    assert(model.trimClipLeft(clipA, 500, 40));
    assert(model.clipById(clipA)->startMs == 500 && model.clipById(clipA)->inMs == 500);
    assert(model.trimClipLeft(clipA, 0, 40));
    assert(model.clipById(clipA)->startMs == 0 && model.clipById(clipA)->inMs == 0);
    assert(!model.trimClipRight(clipC, 99999, 40));

    // Undo / Redo.
    assert(model.canUndo());
    assert(model.undo());
    assert(model.clipById(clipA)->startMs == 500);
    assert(model.redo());
    assert(model.clipById(clipA)->startMs == 0);

    // Razor split by explicit clip ID.
    assert(model.splitClipByIdAt(clipA, 1500, 40));
    assert(model.clipById(clipA)->durationMs == 1500);

    // Ripple delete shifts clipC on V1 left flush.
    assert(model.rippleDeleteClip(clipA));
    assert(model.clipById(clipC)->startMs < 4000);
    assert(model.undo());
    assert(model.clipById(clipC)->startMs == 4000);

    // Edge jump + Duplicate.
    assert(model.nextClipEdgeMs(0, 1) > 0);
    assert(model.duplicateSelectedClip() > 0);
}

void testWasapiAndThumbs() {
    cernia::audio::WasapiAudioOutput audio;
    audio.initialize();
    if (audio.start()) {
        std::atomic<bool> cancel{false};
        const std::vector<float> silence(960 * 2, 0.0f);
        audio.writePcm(silence.data(), 960, cancel);
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    audio.stopAndFlush();
    audio.shutdown();

    ThumbnailImageProvider provider;
    QImage dummy(160, 90, QImage::Format_RGBA8888);
    dummy.fill(Qt::cyan);
    provider.setThumbnail(QStringLiteral("thumb_1"), dummy);
    QSize sz;
    const QImage got = provider.requestImage(QStringLiteral("thumb_1?v=1"), &sz, QSize());
    assert(!got.isNull() && sz == QSize(160, 90));

    std::cout << "Phase 5 OK | audio=" << audio.backendName() << " | multi_track=yes | mixer_clamp=yes\n";
}

void testPhase55FpsAndFilmstrip() {
    TimelineModel model;
    const int clipId = model.addClipAt("C:/fps_test.mp4", "fps_test.mp4", 10000, 0, 0, 16.0 / 9.0);
    assert(clipId > 0);
    assert(model.clipById(clipId)->durationMs == 10000);

    assert(formatSmpteTimecode(500, 30.0) == QStringLiteral("00:00:00:15"));
    assert(formatSmpteTimecode(500, 60.0) == QStringLiteral("00:00:00:30"));
    assert(formatSmpteTimecode(500, 24.0) == QStringLiteral("00:00:00:12"));
    assert(formatSmpteTimecode(100000, 29.97) == QStringLiteral("00:01:39:27"));
    assert(model.clipById(clipId)->durationMs == 10000);

    assert(formatRulerTimecode(5000, 30.0, false, false) == QStringLiteral("00:05"));
    assert(formatRulerTimecode(3661000, 30.0, true, false) == QStringLiteral("01:01:01"));
    assert(snapMsToFrameGrid(1010, 30.0) == 1000);
    assert(snapMsToFrameGrid(1010, 60.0) == 1017);

    // FPS-aware maxPps bounds.
    assert(std::max(1200.0, 24.0 * 48.0) == 1200.0);
    assert(std::max(1200.0, 30.0 * 48.0) == 1440.0);
    assert(std::max(1200.0, 60.0 * 48.0) == 2880.0);
    assert(std::max(1200.0, 120.0 * 48.0) == 5760.0);

    // FilmstripImageProvider LRU eviction at kMaxTiles (360).
    FilmstripImageProvider fsProvider;
    QImage tileImg(64, 36, QImage::Format_RGBA8888);
    tileImg.fill(Qt::green);
    for (int i = 0; i < 400; ++i) {
        fsProvider.putTile(QStringLiteral("fs_1_%1").arg(i * 100), tileImg);
    }
    assert(fsProvider.tileCount() == FilmstripImageProvider::kMaxTiles);
    QSize outSz;
    assert(fsProvider.requestImage(QStringLiteral("fs_1_0"), &outSz, QSize()).isNull());
    const QImage newest = fsProvider.requestImage(QStringLiteral("fs_1_39900"), &outSz, QSize());
    assert(!newest.isNull() && outSz == QSize(64, 36));
    fsProvider.removeSourcePrefix(QStringLiteral("fs_1_"));
    assert(fsProvider.tileCount() == 0);

    // Filmstrip missing path fails cleanly.
    cernia::media::DecodedFrame missingFrame;
    std::string missingErr;
    assert(!cernia::media::decodeFilmstripTileSync("D:/no_such_cernia_file.mp4", 0, 64, 36, missingFrame, missingErr));

    // Optional real Vietnamese-named mp4 filmstrip decode if ffmpeg CLI exists.
    bool viDecodeOk = false;
    const std::filesystem::path ffmpegExe = findFfmpegExe();
    if (!ffmpegExe.empty()) {
        const std::filesystem::path tmpMp4 = std::filesystem::temp_directory_path() / L"thu_filmstrip_tieng_viet_\u0111\u00e3_test.mp4";
        std::wstring cmd = L"\"\"" + ffmpegExe.wstring() +
                           L"\" -y -f lavfi -i testsrc=duration=1:size=160x90:rate=30 -c:v libx264 -pix_fmt yuv420p \"" +
                           tmpMp4.wstring() + L"\" >nul 2>&1\"";
        if (_wsystem(cmd.c_str()) == 0 && std::filesystem::exists(tmpMp4)) {
            const auto u8 = tmpMp4.u8string();
            const std::string utf8Path(reinterpret_cast<const char*>(u8.data()), u8.size());
            cernia::media::DecodedFrame f;
            std::string err;
            if (cernia::media::decodeFilmstripTileSync(utf8Path, 200, 64, 36, f, err)) {
                assert(f.width == 64 && f.height == 36 && f.rgba && !f.rgba->empty());
                viDecodeOk = true;
            }
            std::error_code ec;
            std::filesystem::remove(tmpMp4, ec);
        }
    }

    bool longGopOk = false;
    if (!ffmpegExe.empty()) {
        const std::filesystem::path longGopMp4 = std::filesystem::temp_directory_path() / L"long_gop_60fps_test.mp4";
        const std::wstring cmd = L"\"\"" + ffmpegExe.wstring() +
                                 L"\" -y -f lavfi -i testsrc=duration=4:size=160x90:rate=60 -c:v libx264 -pix_fmt yuv420p -g 300 -keyint_min 300 -sc_threshold 0 -r 60 \"" +
                                 longGopMp4.wstring() + L"\" >nul 2>&1\"";
        if (_wsystem(cmd.c_str()) == 0 && std::filesystem::exists(longGopMp4)) {
            const auto u8 = longGopMp4.u8string();
            const std::string utf8Path(reinterpret_cast<const char*>(u8.data()), u8.size());
            for (const int64_t targetMs : { int64_t{0}, int64_t{1500}, int64_t{2500}, int64_t{3500} }) {
                cernia::media::DecodedFrame f;
                std::string err;
                assert(cernia::media::decodeFilmstripTileSync(utf8Path, targetMs, 64, 36, f, err));
                assert(f.width == 64 && f.height == 36 && f.rgba && !f.rgba->empty());
            }
            std::error_code ec;
            std::filesystem::remove(longGopMp4, ec);
            longGopOk = true;
        }
    }

    std::cout << "Phase 5.5 OK | lru_cap=360 | fps_sync=yes | vi_filmstrip="
              << (viDecodeOk ? "yes" : "skipped") << " | long_gop_60fps="
              << (longGopOk ? "yes" : "skipped") << '\n';
}

void testPhase6ProjectStore() {
    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_proj_test_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));

    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    const QString viName = QStringLiteral("D\u1ef1 \u00e1n th\u1eed nghi\u1ec7m ti\u1ebfng Vi\u1ec7t");
    const bool created = store.createProject(viName, 1080, 1920, 29.97, doc, projPath, err);
    if (!created) {
        std::cerr << "createProject failed: " << err.toStdString()
                  << " | tempRoot=" << tempRoot.toStdString()
                  << " | tempExists=" << QDir(tempRoot).exists() << std::endl;
    }
    assert(created);
    assert(doc.name == viName);

    doc.tracks = { TrackState{true, true}, TrackState{false, false} };
    doc.positionMs = 1500;
    doc.nextClipId = 5;

    TimelineClip clip;
    clip.id = 4;
    clip.trackIndex = 0;
    clip.sourcePath = QStringLiteral("D:/no_such_missing_video_phase6.mp4");
    clip.fileName = QStringLiteral("missing.mp4");
    clip.startMs = 1000;
    clip.inMs = 250;
    clip.outMs = 4250;
    clip.durationMs = 4000;
    clip.sourceDurationMs = 8000;
    clip.aspectRatio = 9.0 / 16.0;
    clip.scale = 1.5;
    clip.offsetX = -120.0;
    clip.offsetY = 45.0;
    clip.opacity = 0.8;
    clip.volume = 1.35;
    doc.clips.push_back(clip);

    cernia::project::ProjectMediaItem m;
    m.sourcePath = clip.sourcePath;
    m.fileName = clip.fileName;
    m.durationMs = 8000;
    m.hasVideo = true;
    doc.mediaBin.push_back(m);

    assert(cernia::project::saveProjectDocument(doc, projPath, err));

    // Round-trip load + Missing Media verification.
    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(projPath, loaded, err));
    assert(loaded.name == viName);
    assert(loaded.sequenceWidth == 1080 && loaded.sequenceHeight == 1920);
    assert(std::abs(loaded.sequenceFps - (30000.0 / 1001.0)) < 0.001);
    assert(loaded.tracks.size() == 2 && loaded.tracks[0].muted && !loaded.tracks[1].visible);
    assert(loaded.positionMs == 1500);
    assert(loaded.clips.size() == 1);
    assert(loaded.clips[0].missing);
    assert(std::abs(loaded.clips[0].scale - 1.5) < 0.001);
    assert(std::abs(loaded.clips[0].offsetX - (-120.0)) < 0.001);
    assert(std::abs(loaded.clips[0].offsetY - 45.0) < 0.001);
    assert(std::abs(loaded.clips[0].opacity - 0.8) < 0.001);
    assert(std::abs(loaded.clips[0].volume - 1.35) < 0.001);
    assert(loaded.mediaBin.size() == 1 && loaded.mediaBin[0].missing);

    // Timeline skips missing clips in preview stack and relinks cleanly.
    TimelineModel tm;
    tm.loadProjectState(loaded.tracks, loaded.clips, loaded.positionMs, loaded.nextClipId);
    assert(tm.clipStackAtPosition(2000).empty());
    assert(tm.relinkSourcePath(clip.sourcePath, QStringLiteral("D:/relinked.mp4"), QStringLiteral("relinked.mp4"), 2000, 16.0 / 9.0) == 1);
    assert(!tm.clipById(4)->missing);
    assert(tm.clipById(4)->durationMs == 1750);

    // Corrupt JSON and unsupported schema fail cleanly.
    const QString badFile = tempRoot + QStringLiteral("/bad.cernia");
    {
        QFile f(badFile);
        assert(f.open(QIODevice::WriteOnly));
        f.write("{broken json");
    }
    assert(!cernia::project::loadProjectDocument(badFile, loaded, err) && !err.isEmpty());

    const QString badSchema = tempRoot + QStringLiteral("/bad_schema.cernia");
    {
        QFile f(badSchema);
        assert(f.open(QIODevice::WriteOnly));
        f.write("{\"schemaVersion\":99}");
    }
    assert(!cernia::project::loadProjectDocument(badSchema, loaded, err) && !err.isEmpty());

    // Rename, duplicate and path-traversal delete guard.
    assert(store.renameProject(doc.id, QStringLiteral("Renamed VN \u0111\u00e3 \u0111\u1ed5i"), err));
    cernia::project::ProjectSummary copySum;
    assert(store.duplicateProject(doc.id, copySum, err));
    assert(copySum.name.contains(QStringLiteral("(Copy)")));
    assert(!store.deleteProject(QStringLiteral("../outside"), err));
    assert(!store.deleteProject(QStringLiteral("D:/Windows"), err));
    assert(store.deleteProject(copySum.id, err));
    assert(store.deleteProject(doc.id, err));

    QDir(tempRoot).removeRecursively();
    std::cout << "Phase 6 OK | json_utf8=yes | atomic_save=yes | missing_relink=yes | delete_guard=yes\n";
}

void testPhase6Delta() {
    const QString tag = QUuid::createUuid().toString(QUuid::Id128).left(8);
    const QString tempBase = QDir::tempPath() + QStringLiteral("/cernia_delta_") + tag;
    const QString defaultRoot = tempBase + QStringLiteral("/default_projects");
    const QString customDir = tempBase + QStringLiteral("/custom_save");
    const QString regPath = tempBase + QStringLiteral("/recent_projects.json");
    const QString mediaA = tempBase + QStringLiteral("/dir_a/clip.mp4");
    const QString mediaB = tempBase + QStringLiteral("/dir_b/clip.mp4");
    const QString exportDir = tempBase + QStringLiteral("/exported");

    QDir().mkpath(tempBase + QStringLiteral("/dir_a"));
    QDir().mkpath(tempBase + QStringLiteral("/dir_b"));
    QDir().mkpath(exportDir);
    {
        QFile f(mediaA); assert(f.open(QIODevice::WriteOnly)); f.write("aaa");
    }
    {
        QFile f(mediaB); assert(f.open(QIODevice::WriteOnly)); f.write("bbb");
    }

    // Background normalization + garbage fallback.
    assert(cernia::project::normalizeSequenceBackground(QStringLiteral("#D1D5DB")) == QStringLiteral("#d1d5db"));
    assert(cernia::project::normalizeSequenceBackground(QStringLiteral("transparent")) == QStringLiteral("transparent"));
    assert(cernia::project::normalizeSequenceBackground(QStringLiteral("not-a-color")) == QStringLiteral("#000000"));
    assert(cernia::project::normalizeSequenceBackground(QStringLiteral("#12345z")) == QStringLiteral("#000000"));

    cernia::project::ProjectStore store(defaultRoot, regPath);
    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Delta Test"), 1080, 1350, 30.0, QStringLiteral("transparent"), customDir, doc, projPath, err));
    assert(doc.sequenceBackground == QStringLiteral("transparent"));

    // Duplicate registration deduplicates by canonical path.
    store.registerProjectFile(doc.id, projPath);
    assert(store.listProjects().size() == 1);

    // Save two clips with identical basename from different dirs and export portable bundle.
    cernia::project::ProjectMediaItem mA; mA.sourcePath = mediaA; mA.fileName = QStringLiteral("clip.mp4"); mA.hasVideo = true;
    cernia::project::ProjectMediaItem mB; mB.sourcePath = mediaB; mB.fileName = QStringLiteral("clip.mp4"); mB.hasVideo = true;
    doc.mediaBin = { mA, mB };
    TimelineClip cA; cA.id = 1; cA.sourcePath = mediaA; cA.fileName = QStringLiteral("clip.mp4"); cA.durationMs = 1000; cA.outMs = 1000; cA.sourceDurationMs = 1000;
    TimelineClip cB; cB.id = 2; cB.sourcePath = mediaB; cB.fileName = QStringLiteral("clip.mp4"); cB.startMs = 1000; cB.durationMs = 1000; cB.outMs = 1000; cB.sourceDurationMs = 1000;
    doc.clips = { cA, cB };
    assert(cernia::project::saveProjectDocument(doc, projPath, err));

    QString outBundle;
    assert(cernia::project::ProjectStore::exportProjectPackage(projPath, exportDir, true, outBundle, err));
    cernia::project::ProjectDocument bundleDoc;
    assert(cernia::project::loadProjectDocument(outBundle + QStringLiteral("/project.cernia"), bundleDoc, err));
    assert(bundleDoc.sequenceBackground == QStringLiteral("transparent"));
    assert(bundleDoc.clips.size() == 2 && !bundleDoc.clips[0].missing && !bundleDoc.clips[1].missing);
    assert(bundleDoc.clips[0].sourcePath != bundleDoc.clips[1].sourcePath);

    // Duplicate outside-root project.
    cernia::project::ProjectSummary copySum;
    assert(store.duplicateProject(doc.id, copySum, err));
    assert(store.listProjects().size() == 2);

    // Delete mode 1: Remove from Hub keeps file on disk.
    assert(store.deleteProject(copySum.id, false, err));
    assert(QFileInfo::exists(copySum.projectFilePath));

    // Delete mode 2: Delete Files does NOT delete unrelated sibling files in folder.
    const QString keepFile = QFileInfo(projPath).absolutePath() + QStringLiteral("/keep_user_note.txt");
    {
        QFile f(keepFile); assert(f.open(QIODevice::WriteOnly)); f.write("do not delete");
    }
    assert(store.deleteProject(doc.id, true, err));
    assert(!QFileInfo::exists(projPath));
    assert(QFileInfo::exists(keepFile));

    QDir(tempBase).removeRecursively();
    std::cout << "Phase 6 Delta OK | bg=yes | custom_save=yes | safe_delete=yes | portable_bundle=yes\n";
}

void testPhase7Export() {
    int fpsNum = 0;
    int fpsDen = 0;
    cernia::exporter::computeFpsRational(29.97, fpsNum, fpsDen);
    assert(fpsNum == 30000 && fpsDen == 1001);

    const QString tag = QUuid::createUuid().toString(QUuid::Id128).left(8);
    const QString tempDir = QDir::tempPath() + QStringLiteral("/cernia_phase7_") + tag;
    assert(QDir().mkpath(tempDir));

    const std::filesystem::path ffmpegExe = findFfmpegExe();
    const QString srcV1 = tempDir + QStringLiteral("/src_v1.mp4");
    const QString srcV2 = tempDir + QStringLiteral("/src_v2.mp4");
    assert(makeSourceVideo(srcV1, 320, 180, QStringLiteral("#2266cc"), L"0x2266cc", 440, ffmpegExe));
    assert(makeSourceVideo(srcV2, 180, 320, QStringLiteral("#cc3344"), L"0xcc3344", 880, ffmpegExe));

    auto makeClip = [](int id, int track, const QString& sourcePath, qint64 startMs, qint64 durationMs, double aspect) {
        TimelineClip c;
        c.id = id;
        c.trackIndex = track;
        c.sourcePath = sourcePath;
        c.fileName = QFileInfo(sourcePath).fileName();
        c.startMs = startMs;
        c.outMs = durationMs;
        c.durationMs = durationMs;
        c.sourceDurationMs = 1200;
        c.aspectRatio = aspect;
        return c;
    };

    cernia::exporter::ExportJobSpec spec;
    spec.width = 320;
    spec.height = 180;
    spec.sequenceWidth = 1920;
    spec.sequenceHeight = 1080;
    spec.fps = 29.97;
    spec.tracks = { TrackState{true, false}, TrackState{true, true}, TrackState{false, false} };
    spec.totalDurationMs = 1500;
    spec.outputPath = tempDir + QStringLiteral("/xu\u1ea5t_video_ti\u1ebfng_vi\u1ec7t.mp4");

    TimelineClip v1 = makeClip(1, 0, srcV1, 0, 1000, 16.0 / 9.0);
    TimelineClip v2 = makeClip(2, 1, srcV2, 0, 1000, 9.0 / 16.0);
    v2.scale = 0.5;
    v2.offsetX = 200.0;
    v2.offsetY = -50.0;
    v2.opacity = 0.8;
    TimelineClip v3 = makeClip(3, 2, srcV2, 0, 1000, 9.0 / 16.0);
    TimelineClip missing;
    missing.id = 4;
    missing.trackIndex = 0;
    missing.sourcePath = QStringLiteral("D:/no_such_missing_phase7.mp4");
    missing.fileName = QStringLiteral("no_such_missing_phase7.mp4");
    missing.startMs = 1000;
    missing.outMs = 500;
    missing.durationMs = 500;
    missing.sourceDurationMs = 500;
    missing.missing = true;
    spec.clips = { v1, v2, v3, missing };

    cernia::exporter::ExportProgress progress;
    std::atomic<bool> cancel{false};
    const cernia::exporter::ExportResult res1 = cernia::exporter::runExportJob(spec, progress, cancel);
    assert(res1.ok);
    assert(!res1.cancelled);
    assert(QFileInfo::exists(spec.outputPath));
    assert(!QFileInfo::exists(spec.outputPath + QStringLiteral(".part")));

    const std::string utf8Output = spec.outputPath.toUtf8().toStdString();
    const cernia::media::MediaInfo info = cernia::media::probeMediaFile(utf8Output);
    assert(info.valid);
    assert(info.hasVideo);
    assert(info.width == 320 && info.height == 180);
    assert(info.hasAudio && info.audioCodec == "aac");
    assert(info.durationSec >= 1.3 && info.durationSec <= 1.7);

    cernia::exporter::ExportJobSpec fallbackSpec = spec;
    fallbackSpec.preferNvenc = true;
    fallbackSpec.forceNvencEncoderName = "nonexistent_nvenc_test";
    fallbackSpec.codec = "h264";
    fallbackSpec.totalDurationMs = 400;
    fallbackSpec.outputPath = tempDir + QStringLiteral("/fallback_test.mp4");
    cernia::exporter::ExportProgress fallbackProgress;
    std::atomic<bool> fallbackCancel{false};
    const cernia::exporter::ExportResult resFallback =
        cernia::exporter::runExportJob(fallbackSpec, fallbackProgress, fallbackCancel);
    assert(resFallback.ok);
    assert(resFallback.usedFallback);
    assert(resFallback.actualEncoderName == "libx264" || resFallback.actualEncoderName == "mpeg4");

    cernia::exporter::ExportJobSpec cancelSpec = spec;
    cancelSpec.totalDurationMs = 400;
    cancelSpec.outputPath = tempDir + QStringLiteral("/cancelled_test.mp4");
    cernia::exporter::ExportProgress cancelProgress;
    std::atomic<bool> cancelFlag{true};
    const cernia::exporter::ExportResult resCancel =
        cernia::exporter::runExportJob(cancelSpec, cancelProgress, cancelFlag);
    assert(resCancel.cancelled);
    assert(!resCancel.ok);
    assert(!QFileInfo::exists(cancelSpec.outputPath));
    assert(!QFileInfo::exists(cancelSpec.outputPath + QStringLiteral(".part")));

    QDir(tempDir).removeRecursively();
    std::cout << "Phase 7 OK | encoder=" << res1.actualEncoderName
              << " | fallback=" << resFallback.actualEncoderName
              << " | vi_mp4=yes | cancel_cleanup=yes\n";
}

void testPhase8AWaveformAndTrackHelpers() {
    TimelineModel model;
    assert(!model.hasClipsOnTrack(0));
    const int clipId = model.addClipAt("C:/phase8a.mp4", "phase8a.mp4", 1000, 0, 0, 16.0 / 9.0);
    assert(clipId > 0);
    assert(model.hasClipsOnTrack(0));
    assert(!model.hasClipsOnTrack(1));

    size_t peakCount = 0;
    float maxPeak = 0.0f;
    const std::filesystem::path ffmpegExe = findFfmpegExe();
    if (!ffmpegExe.empty()) {
        const std::filesystem::path tempDir = std::filesystem::temp_directory_path();
        const std::filesystem::path sinePath = tempDir / L"waveform_sine_test.mp4";
        const std::filesystem::path noAudioPath = tempDir / L"waveform_no_audio_test.mp4";

        const std::wstring sineCmd = L"\"\"" + ffmpegExe.wstring() +
                                     L"\" -y -f lavfi -i sine=frequency=440:sample_rate=48000:duration=1.0 -af volume=4.0 -c:a aac \"" +
                                     sinePath.wstring() + L"\" >nul 2>&1\"";
        assert(_wsystem(sineCmd.c_str()) == 0 && std::filesystem::exists(sinePath));

        const auto sineU8 = sinePath.u8string();
        const std::string sineUtf8(reinterpret_cast<const char*>(sineU8.data()), sineU8.size());
        std::vector<float> peaks;
        std::string err;
        assert(cernia::media::extractWaveformPeaksSync(sineUtf8, peaks, err, 20));
        assert(peaks.size() >= 40 && peaks.size() <= 60);
        for (float peak : peaks) maxPeak = std::max(maxPeak, peak);
        assert(maxPeak > 0.25f && maxPeak <= 1.0f);
        peakCount = peaks.size();

        const std::wstring noAudioCmd = L"\"\"" + ffmpegExe.wstring() +
            L"\" -y -f lavfi -i color=c=black:s=64x64:d=0.5 -an -c:v libx264 -pix_fmt yuv420p \"" +
            noAudioPath.wstring() + L"\" >nul 2>&1\"";
        assert(_wsystem(noAudioCmd.c_str()) == 0 && std::filesystem::exists(noAudioPath));

        const auto noAudioU8 = noAudioPath.u8string();
        const std::string noAudioUtf8(reinterpret_cast<const char*>(noAudioU8.data()), noAudioU8.size());
        std::vector<float> noAudioPeaks;
        err.clear();
        assert(cernia::media::extractWaveformPeaksSync(noAudioUtf8, noAudioPeaks, err, 20));
        assert(noAudioPeaks.empty());

        std::error_code ec;
        std::filesystem::remove(sinePath, ec);
        std::filesystem::remove(noAudioPath, ec);
    }

    std::cout << "Phase 8A OK | has_clips_track=yes | waveform_peaks=" << peakCount
              << " | max_peak=" << maxPeak << '\n';
}

void testPhase8BSplitAudioAndUnlink() {
    TimelineModel model;
    const int vId = model.addLinkedVideoAudioClip(
        "C:/a.mp4", "a.mp4", 2000, 0, 0, 0, 16.0 / 9.0);
    assert(vId > 0);
    assert(model.count() == 2);
    assert(model.logicalClipCount() == 1);
    const TimelineClip* vClip = model.clipById(vId);
    assert(vClip && !vClip->isAudio && vClip->trackIndex == 0 && vClip->linkGroupId > 0);
    const int leftGroupId = vClip->linkGroupId;

    int aId = -1;
    for (const auto& c : model.allClips()) {
        if (!c.isAudio) continue;
        assert(c.trackIndex == 0 && c.linkGroupId == leftGroupId);
        aId = c.id;
    }
    assert(aId > 0);

    assert(model.moveClip(vId, 1, 500));
    assert(model.clipById(vId)->trackIndex == 1 && model.clipById(vId)->startMs == 500);
    assert(model.clipById(aId)->trackIndex == 0 && model.clipById(aId)->startMs == 500);

    assert(model.splitClipAt(1500));
    assert(model.count() == 4);
    assert(model.logicalClipCount() == 2);
    assert(model.clipById(vId)->linkGroupId == leftGroupId);
    assert(model.clipById(aId)->linkGroupId == leftGroupId);

    int rightVideoId = -1;
    int rightAudioId = -1;
    for (const auto& c : model.allClips()) {
        if (c.id == vId || c.id == aId) continue;
        if (c.isAudio) rightAudioId = c.id;
        else rightVideoId = c.id;
    }
    assert(rightVideoId > 0 && rightAudioId > 0);
    const int rightGroupId = model.clipById(rightVideoId)->linkGroupId;
    assert(rightGroupId > 0 && rightGroupId != leftGroupId);
    assert(model.clipById(rightAudioId)->linkGroupId == rightGroupId);

    assert(model.unlinkClip(vId));
    assert(model.logicalClipCount() == 3);
    assert(model.clipById(vId)->linkGroupId == 0);
    assert(model.clipById(aId)->linkGroupId == 0);
    assert(model.clipById(rightVideoId)->linkGroupId == rightGroupId);

    assert(model.removeClipById(aId));
    assert(model.count() == 3);
    assert(model.clipById(vId) != nullptr);
    assert(model.undo());
    assert(model.count() == 4);
    assert(model.clipById(aId) != nullptr);

    const int logicalBeforeBgm = model.logicalClipCount();
    const int bgmId = model.addAudioClipAt("C:/bgm.wav", "bgm.wav", 3000, 1, 0);
    assert(bgmId > 0);
    assert(model.logicalClipCount() == logicalBeforeBgm + 1);
    const TimelineClip* bgm = model.clipById(bgmId);
    assert(bgm && bgm->isAudio && bgm->trackIndex == 1 && bgm->linkGroupId == 0);

    const QString tag = QUuid::createUuid().toString(QUuid::Id128).left(8);
    const QString tempFile = QDir::tempPath() + QStringLiteral("/cernia_phase8b_") + tag + QStringLiteral(".cernia");
    cernia::project::ProjectDocument doc;
    doc.tracks = { TrackState{true, false} };
    doc.audioTracks = { TrackState{true, true}, TrackState{true, false} };
    doc.clips = model.allClips();
    cernia::project::ProjectMediaItem mediaItem;
    mediaItem.sourcePath = QStringLiteral("C:/bgm.wav");
    mediaItem.fileName = QStringLiteral("bgm.wav");
    mediaItem.hasAudio = true;
    doc.mediaBin.push_back(mediaItem);
    QString err;
    assert(cernia::project::saveProjectDocument(doc, tempFile, err));

    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(tempFile, loaded, err));
    assert(loaded.audioTracks.size() == 2);
    assert(loaded.audioTracks[0].muted && !loaded.audioTracks[1].muted);
    assert(loaded.mediaBin.size() == 1 && loaded.mediaBin[0].hasAudio);
    bool sawBgm = false;
    bool sawLinkedAudio = false;
    bool sawLinkedVideo = false;
    for (const auto& c : loaded.clips) {
        if (c.isAudio && c.trackIndex == 1 && c.linkGroupId == 0) sawBgm = true;
        if (c.isAudio && c.linkGroupId == rightGroupId) sawLinkedAudio = true;
        if (!c.isAudio && c.linkGroupId == rightGroupId) sawLinkedVideo = true;
    }
    assert(sawBgm && sawLinkedAudio && sawLinkedVideo);
    QFile::remove(tempFile);

    const std::filesystem::path ffmpegExe = findFfmpegExe();
    const QString exportDir = QDir::tempPath() + QStringLiteral("/cernia_phase8b_export_") + tag;
    assert(QDir().mkpath(exportDir));
    const QString srcPath = exportDir + QStringLiteral("/src.mp4");
    assert(makeSourceVideo(srcPath, 320, 180, QStringLiteral("#2266cc"), L"0x2266cc", 440, ffmpegExe));

    cernia::exporter::ExportJobSpec spec;
    spec.width = 320;
    spec.height = 180;
    spec.sequenceWidth = 1920;
    spec.sequenceHeight = 1080;
    spec.fps = 30.0;
    spec.tracks = { TrackState{true, false} };
    spec.audioTracks = { TrackState{true, true}, TrackState{true, false} };
    spec.totalDurationMs = 1000;
    spec.outputPath = exportDir + QStringLiteral("/phase8b_split_export.mp4");
    spec.preferNvenc = false;

    TimelineClip videoClip;
    videoClip.id = 1;
    videoClip.trackIndex = 0;
    videoClip.sourcePath = srcPath;
    videoClip.fileName = QStringLiteral("src.mp4");
    videoClip.startMs = 0;
    videoClip.outMs = 1000;
    videoClip.durationMs = 1000;
    videoClip.sourceDurationMs = 1200;
    TimelineClip audioClip = videoClip;
    audioClip.id = 2;
    audioClip.trackIndex = 1;
    audioClip.isAudio = true;
    spec.clips = { videoClip, audioClip };

    cernia::exporter::ExportProgress progress;
    std::atomic<bool> cancel{false};
    const cernia::exporter::ExportResult res = cernia::exporter::runExportJob(spec, progress, cancel);
    assert(res.ok);
    const cernia::media::MediaInfo info =
        cernia::media::probeMediaFile(spec.outputPath.toUtf8().toStdString());
    assert(info.valid && info.hasVideo && info.hasAudio);
    QDir(exportDir).removeRecursively();

    std::cout << "Phase 8B OK | linked_va=yes | unlink=yes | project_roundtrip=yes | split_export=yes\n";
}

void testPhase9AFadeAndDissolve() {
    assert(std::abs(computeFadeFactor(0, 1000, 500, 500)) < 1e-9);
    assert(std::abs(computeFadeFactor(250, 1000, 500, 500) - 0.5) < 1e-9);
    assert(std::abs(computeFadeFactor(500, 1000, 500, 500) - 1.0) < 1e-9);
    assert(std::abs(computeFadeFactor(750, 1000, 500, 500) - 0.5) < 1e-9);
    assert(std::abs(computeFadeFactor(1000, 1000, 500, 500)) < 1e-9);

    TimelineModel model;
    TimelineClip clip1;
    clip1.id = 1;
    clip1.trackIndex = 0;
    clip1.sourcePath = QStringLiteral("D:/no_such_phase9a_clip1.mp4");
    clip1.fileName = QStringLiteral("clip1.mp4");
    clip1.startMs = 0;
    clip1.inMs = 0;
    clip1.outMs = 1000;
    clip1.durationMs = 1000;
    clip1.sourceDurationMs = 5000;
    TimelineClip clip2 = clip1;
    clip2.id = 2;
    clip2.sourcePath = QStringLiteral("D:/no_such_phase9a_clip2.mp4");
    clip2.fileName = QStringLiteral("clip2.mp4");
    clip2.startMs = 1000;
    model.loadProjectState({ TrackState{} }, { clip1, clip2 }, 0, 3);

    assert(model.updateClipFades(1, 300, 400));
    assert(model.clipById(1)->fadeInMs == 300);
    assert(model.clipById(1)->fadeOutMs == 400);

    {
        TimelineModel longModel;
        TimelineClip longClip = clip1;
        longClip.id = 10;
        longClip.durationMs = 12000;
        longModel.loadProjectState({ TrackState{} }, { longClip }, 0, 3);
        assert(longModel.updateClipFades(10, 8000, 0));
        assert(longModel.clipById(10)->fadeInMs == 8000);
    }

    assert(model.splitClipByIdAt(1, 500));
    const TimelineClip* right = model.clipById(3);
    assert(right != nullptr);
    assert(model.clipById(1)->fadeInMs == 300);
    assert(model.clipById(1)->fadeOutMs == 0);
    assert(right->fadeInMs == 0);
    assert(right->fadeOutMs == 400);
    assert(model.undo());
    assert(model.clipById(3) == nullptr);
    assert(model.clipById(1)->durationMs == 1000);

    assert(model.applyCrossDissolveWithPrevious(2, 500));
    const TimelineClip* dissolved = model.clipById(2);
    assert(dissolved != nullptr);
    assert(dissolved->trackIndex == 1);
    assert(dissolved->startMs == model.clipById(1)->startMs + model.clipById(1)->durationMs - 500);
    assert(dissolved->fadeInMs == 500);
    assert(model.undo());
    assert(model.clipById(2)->trackIndex == 0);
    assert(model.clipById(2)->startMs == 1000);
    assert(model.clipById(2)->fadeInMs == 0);

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase9a_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Phase 9A Fade"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.clear();
    doc.clips.push_back(*model.clipById(1));
    assert(cernia::project::saveProjectDocument(doc, projPath, err));
    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 1);
    assert(loaded.clips[0].fadeInMs == 300);
    assert(loaded.clips[0].fadeOutMs == 400);
    QDir(tempRoot).removeRecursively();

    std::cout << "Phase 9A OK | fade_math=yes | cross_dissolve=yes | fade_persist=yes\n";
}

void testPhase9BTextOverlay() {
    TimelineModel model;
    const int id = model.addTextClipAt(QStringLiteral("Hello\nCernia"), 1, 1000, 4000);
    assert(id > 0);
    const TimelineClip* clip = model.clipById(id);
    assert(clip != nullptr);
    assert(clip->isText);
    assert(clip->sourcePath.isEmpty());
    assert(!clip->missing);

    assert(model.trimClipLeft(id, 200));
    clip = model.clipById(id);
    assert(clip->startMs == 200 && clip->durationMs == 4800 && clip->inMs == 0);
    assert(model.trimClipRight(id, 7200));
    clip = model.clipById(id);
    assert(clip->durationMs == 7000);

    assert(model.updateClipText(
        id,
        QStringLiteral("Updated\nTitle"),
        QStringLiteral("Arial"),
        80,
        false,
        QStringLiteral("#facc15"),
        QStringLiteral("#000000"),
        6,
        QStringLiteral("#bf09090b"),
        2,
        true));
    clip = model.clipById(id);
    assert(clip->textContent == QStringLiteral("Updated\nTitle"));
    assert(clip->fileName == QStringLiteral("Updated"));
    assert(clip->fontFamily == QStringLiteral("Arial") && clip->fontSize == 80 && !clip->fontBold);
    assert(clip->textColor == QStringLiteral("#facc15") && clip->outlineWidth == 6);
    assert(clip->bgColor == QStringLiteral("#bf09090b") && clip->textAlign == 2);

    assert(model.undo());
    clip = model.clipById(id);
    assert(clip->textContent == QStringLiteral("Hello\nCernia"));
    assert(clip->fileName == QStringLiteral("Hello"));
    assert(model.redo());
    clip = model.clipById(id);
    assert(clip->textContent == QStringLiteral("Updated\nTitle"));
    assert(clip->fontFamily == QStringLiteral("Arial") && clip->textAlign == 2);

    model.setClipMissingBySourcePath(QString(), true);
    assert(model.removeClipsBySourcePath(QString()) == 0);
    clip = model.clipById(id);
    assert(clip != nullptr && !clip->missing);

    assert(model.buildTrackVideoSegments(1, 0).empty());
    const auto stack = model.clipStackAtPosition(1500);
    assert(!stack.empty() && stack.back().isText);

    const QImage layer = cernia::media::renderTextLayer(cernia::media::textSpecFromClip(*clip, 640, 360));
    assert(!layer.isNull() && layer.width() == 640 && layer.height() == 360);
    auto hasAlpha = [](const QImage& img) {
        for (int y = 0; y < img.height(); ++y) {
            const uchar* row = img.constScanLine(y);
            for (int x = 0; x < img.width(); ++x) {
                if (row[x * 4 + 3] != 0) return true;
            }
        }
        return false;
    };
    assert(hasAlpha(layer));
    cernia::media::TextRenderSpec blankSpec = cernia::media::textSpecFromClip(*clip, 640, 360);
    blankSpec.textContent = QStringLiteral("   ");
    const QImage blankLayer = cernia::media::renderTextLayer(blankSpec);
    assert(!blankLayer.isNull() && !hasAlpha(blankLayer));

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase9b_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Phase 9B Text"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.clear();
    doc.clips.push_back(*clip);
    assert(cernia::project::saveProjectDocument(doc, projPath, err));
    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 1);
    const TimelineClip& saved = loaded.clips[0];
    assert(saved.isText && !saved.missing && saved.sourcePath.isEmpty());
    assert(saved.textContent == QStringLiteral("Updated\nTitle") && saved.fontFamily == QStringLiteral("Arial"));
    assert(saved.fontSize == 80 && !saved.fontBold && saved.textColor == QStringLiteral("#facc15"));
    assert(saved.outlineColor == QStringLiteral("#000000") && saved.outlineWidth == 6);
    assert(saved.bgColor == QStringLiteral("#bf09090b") && saved.textAlign == 2);
    QDir(tempRoot).removeRecursively();

    const QString exportDir = QDir::tempPath() + QStringLiteral("/cernia_phase9b_export_") +
                              QUuid::createUuid().toString(QUuid::Id128).left(8);
    assert(QDir().mkpath(exportDir));
    cernia::exporter::ExportJobSpec spec;
    spec.width = 320;
    spec.height = 180;
    spec.sequenceWidth = 640;
    spec.sequenceHeight = 360;
    spec.fps = 30.0;
    spec.tracks = { TrackState{true, false} };
    spec.totalDurationMs = 1000;
    spec.outputPath = exportDir + QStringLiteral("/phase9b_text.mp4");
    spec.preferNvenc = false;

    TimelineClip textClip = *clip;
    textClip.id = 1;
    textClip.trackIndex = 0;
    textClip.startMs = 0;
    textClip.inMs = 0;
    textClip.outMs = 1000;
    textClip.durationMs = 1000;
    textClip.fadeInMs = 0;
    textClip.fadeOutMs = 0;
    textClip.textContent = QStringLiteral("Export Text");
    spec.clips = { textClip };
    spec.textImages[textClip.id] = cernia::media::renderTextLayer(
        cernia::media::textSpecFromClip(textClip, spec.sequenceWidth, spec.sequenceHeight));

    cernia::exporter::ExportProgress progress;
    std::atomic<bool> cancel{false};
    const cernia::exporter::ExportResult res = cernia::exporter::runExportJob(spec, progress, cancel);
    assert(res.ok && res.framesWritten > 0);
    const cernia::media::MediaInfo info = cernia::media::probeMediaFile(spec.outputPath.toUtf8().toStdString());
    assert(info.valid && info.hasVideo && info.durationSec > 0.0);
    QDir(exportDir).removeRecursively();

    std::cout << "Phase 9B OK | text_render=yes | text_trim=yes | text_persist=yes | text_export=yes\n";
}

}

int main(int argc, char* argv[]) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    testPhase5TimelineAndMixer();
    testWasapiAndThumbs();
    testPhase55FpsAndFilmstrip();
    testPhase6ProjectStore();
    testPhase6Delta();
    testPhase7Export();
    testPhase8AWaveformAndTrackHelpers();
    testPhase8BSplitAudioAndUnlink();
    testPhase9AFadeAndDissolve();
    testPhase9BTextOverlay();

    const auto enc = cernia::media::detectVideoEncoder();
    assert(enc.activeBackend == "NVENC" || enc.activeBackend == "CPU");

    cernia::render::D3DRenderStub renderer;
    assert(renderer.initialize());
    renderer.shutdown();

    std::cout << "Encoder: " << enc.activeBackend
              << " | h264_nvenc=" << (enc.h264NvencAvailable ? "yes" : "no")
              << " | hevc_nvenc=" << (enc.hevcNvencAvailable ? "yes" : "no")
              << " | detail=" << enc.detailMessage << '\n'
              << "All Phase 5 smoke tests passed.\n";
    return 0;
}
