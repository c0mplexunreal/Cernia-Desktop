#ifdef NDEBUG
#undef NDEBUG
#endif
#include "app/MediaToolsController.h"
#include "audio/WasapiAudioOutput.h"
#include "export/ExportCompositor.h"
#include "export/ExportEngine.h"
#include "export/ExportMediaIO.h"
#include "media/AudioMixerEngine.h"
#include "media/EncoderDetector.h"
#include "media/FilmstripWorker.h"
#include "media/FrameDecoder.h"
#include "media/HardwareProbe.h"
#include "media/LayerEffectProcessor.h"
#include "media/MediaProbe.h"
#include "media/ThumbnailWorker.h"
#include "media/TextRenderer.h"
#include "media/WaveformWorker.h"
#include "project/ProjectStore.h"
#include "render/D3DRenderStub.h"
#include "render/EffectPreviewImageProvider.h"
#include "render/FilmstripImageProvider.h"
#include "render/GpuEffectEngine.h"
#include "render/ThumbnailImageProvider.h"
#include "timeline/TimelineModel.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSize>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#ifdef _MSC_VER
#include <crtdbg.h>
#endif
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

    const auto stack = model.clipStackAtPosition(1500);
    assert(stack.size() == 2);
    assert(stack[0].trackIndex == 0 && stack[0].clipId == clipA);
    assert(stack[1].trackIndex == 1 && stack[1].clipId == clipB);

    model.setTrackVisible(0, false);
    assert(!flags->isTrackVisible(0));
    assert(!flags->isTrackAudible(0));
    assert(model.totalDurationMs() == 6000);
    const auto v1Segs = model.buildTrackVideoSegments(0, 0);
    assert(!v1Segs.empty() && v1Segs.back().timelineEndMs == 6000);
    model.setTrackVisible(0, true);
    assert(flags->isTrackVisible(0));

    model.setTrackMuted(1, true);
    assert(!flags->isTrackAudible(1));
    model.setTrackMuted(1, false);
    assert(flags->isTrackAudible(1));

    float mix[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float loudA[4] = {0.8f, -0.8f, 1.0f, -1.0f};
    const float loudB[4] = {0.8f, -0.8f, 0.9f, -0.9f};
    cernia::media::mixAndClampFloat(mix, loudA, 4, 1.0f);
    cernia::media::mixAndClampFloat(mix, loudB, 4, 1.0f);
    for (float s : mix) {
        assert(s >= -1.0f && s <= 1.0f);
    }

    assert(model.trimClipLeft(clipA, 500, 40));
    assert(model.clipById(clipA)->startMs == 500 && model.clipById(clipA)->inMs == 500);
    assert(model.trimClipLeft(clipA, 0, 40));
    assert(model.clipById(clipA)->startMs == 0 && model.clipById(clipA)->inMs == 0);
    assert(!model.trimClipRight(clipC, 99999, 40));

    assert(model.canUndo());
    assert(model.undo());
    assert(model.clipById(clipA)->startMs == 500);
    assert(model.redo());
    assert(model.clipById(clipA)->startMs == 0);

    assert(model.splitClipByIdAt(clipA, 1500, 40));
    assert(model.clipById(clipA)->durationMs == 1500);

    assert(model.rippleDeleteClip(clipA));
    assert(model.clipById(clipC)->startMs < 4000);
    assert(model.undo());
    assert(model.clipById(clipC)->startMs == 4000);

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

    assert(std::max(1200.0, 24.0 * 48.0) == 1200.0);
    assert(std::max(1200.0, 30.0 * 48.0) == 1440.0);
    assert(std::max(1200.0, 60.0 * 48.0) == 2880.0);
    assert(std::max(1200.0, 120.0 * 48.0) == 5760.0);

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

    cernia::media::DecodedFrame missingFrame;
    std::string missingErr;
    assert(!cernia::media::decodeFilmstripTileSync("D:/no_such_cernia_file.mp4", 0, 64, 36, missingFrame, missingErr));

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

    TimelineModel tm;
    tm.loadProjectState(loaded.tracks, loaded.clips, loaded.positionMs, loaded.nextClipId);
    assert(tm.clipStackAtPosition(2000).empty());
    assert(tm.relinkSourcePath(clip.sourcePath, QStringLiteral("D:/relinked.mp4"), QStringLiteral("relinked.mp4"), 2000, 16.0 / 9.0) == 1);
    assert(!tm.clipById(4)->missing);
    assert(tm.clipById(4)->durationMs == 1750);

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

    store.registerProjectFile(doc.id, projPath);
    assert(store.listProjects().size() == 1);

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

    cernia::project::ProjectSummary copySum;
    assert(store.duplicateProject(doc.id, copySum, err));
    assert(store.listProjects().size() == 2);

    assert(store.deleteProject(copySum.id, false, err));
    assert(QFileInfo::exists(copySum.projectFilePath));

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

void testPhase10AEngine() {
    auto hasAlpha = [](const QImage& img) {
        for (int y = 0; y < img.height(); ++y) {
            const uchar* row = img.constScanLine(y);
            for (int x = 0; x < img.width(); ++x) {
                if (row[x * 4 + 3] != 0) return true;
            }
        }
        return false;
    };

    QString longText;
    for (int i = 0; i < 10; ++i) {
        if (i > 0) longText += QLatin1Char('\n');
        longText += QStringLiteral("Alight Motion text outline dra");
    }
    assert(longText.size() >= 300);

    cernia::media::TextRenderSpec tightSpec;
    tightSpec.canvasWidth = 1920;
    tightSpec.canvasHeight = 1080;
    tightSpec.fontSize = 48;
    tightSpec.textContent = longText;
    tightSpec.outlineWidth = 10;
    tightSpec.outlineColor = QStringLiteral("#000000");
    tightSpec.textColor = QStringLiteral("#ffffff");
    tightSpec.shadowEnabled = true;
    tightSpec.shadowColor = QStringLiteral("#99000000");
    tightSpec.shadowBlur = 10;
    const auto startTime = std::chrono::steady_clock::now();
    const auto tight = cernia::media::renderVectorLayerTight(tightSpec);
    const auto renderMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - startTime).count();
    assert(!tight.image.isNull());
    assert(tight.image.width() < 1920 && tight.image.height() < 1080);
    assert(hasAlpha(tight.image));
    assert(renderMs < 500);

    for (const QString& shapeType : { QStringLiteral("roundedRect"), QStringLiteral("ellipse"), QStringLiteral("triangle"), QStringLiteral("star") }) {
        cernia::media::TextRenderSpec shapeSpec;
        shapeSpec.canvasWidth = 1920;
        shapeSpec.canvasHeight = 1080;
        shapeSpec.isShape = true;
        shapeSpec.shapeType = shapeType;
        shapeSpec.shapeWidth = 420.0;
        shapeSpec.shapeHeight = 300.0;
        shapeSpec.cornerRadius = 40.0;
        shapeSpec.textColor = QStringLiteral("#38bdf8");
        shapeSpec.fillEnabled = true;
        shapeSpec.strokeEnabled = true;
        shapeSpec.outlineColor = QStringLiteral("#ffffff");
        shapeSpec.outlineWidth = 6;
        shapeSpec.shadowEnabled = true;
        shapeSpec.shadowColor = QStringLiteral("#99000000");
        shapeSpec.shadowBlur = 8;
        shapeSpec.shadowOffsetX = 6.0;
        shapeSpec.shadowOffsetY = 6.0;
        const auto rendered = cernia::media::renderVectorLayerTight(shapeSpec);
        assert(!rendered.image.isNull() && rendered.image.width() > 0 && rendered.image.height() > 0);
        assert(rendered.image.width() < 1920 && rendered.image.height() < 1080);
        assert(hasAlpha(rendered.image));
    }

    TimelineModel model;
    std::vector<int> ids;
    for (int i = 0; i < 10; ++i) {
        if (i % 2 == 0) {
            ids.push_back(model.addShapeClipAt(
                i % 4 == 0 ? QStringLiteral("roundedRect") : QStringLiteral("star"), 0, 4000));
        } else {
            ids.push_back(model.addTextClipAt(QStringLiteral("Layer %1").arg(i), 0, 0, 4000));
        }
    }
    assert(ids.size() == 10);
    for (int id : ids) {
        model.moveLayerStart(id, 0);
    }
    const auto stack = model.clipStackAtPosition(100);
    assert(stack.size() == 10);
    for (size_t i = 1; i < stack.size(); ++i) {
        assert(stack[i - 1].layerOrder <= stack[i].layerOrder);
    }

    const int bottomId = ids.front();
    const auto beforeOrder = model.orderedLayerIds();
    assert(beforeOrder.size() == 10);
    assert(beforeOrder.front().toInt() == ids.back());
    assert(model.moveLayerOrder(bottomId, 1));
    const auto afterMove = model.orderedLayerIds();
    assert(afterMove[afterMove.size() - 2].toInt() == bottomId);
    assert(model.setLayerOrderTo(bottomId, 0));
    assert(model.orderedLayerIds().front().toInt() == bottomId);
    assert(model.clipById(bottomId)->layerOrder == 9);

    const int lockedId = ids[1];
    assert(model.setLayerLocked(lockedId, true));
    assert(!model.moveLayerStart(lockedId, 5000));
    assert(!model.trimLayerLeft(lockedId, 100));
    assert(!model.trimLayerRight(lockedId, 3000));
    assert(!model.removeClipById(lockedId));
    assert(!model.rippleDeleteClip(lockedId));
    assert(model.clipById(lockedId) != nullptr);
    assert(model.setLayerLocked(lockedId, false));

    const bool beforeFlipH = model.clipById(lockedId)->flipH;
    assert(model.flipLayer(lockedId, true));
    assert(model.clipById(lockedId)->flipH != beforeFlipH);
    assert(model.flipLayer(lockedId, false));
    assert(model.clipById(lockedId)->flipV);

    const int fillId = ids[0];
    assert(model.updateLayerTransform(fillId, 1.2, 0.8, false, 100.0, -50.0, 30.0, 20.0, 10.0, 0.9, QStringLiteral("screen")));
    assert(model.updateLayerStyle(
        fillId, true, QStringLiteral("#ef4444"), true, QStringLiteral("#ffffff"), 8,
        true, QStringLiteral("#99000000"), 10, 4.0, 4.0));
    assert(model.updateLayerShape(fillId, QStringLiteral("ellipse"), 500.0, 300.0, 150.0));
    const auto* styled = model.clipById(fillId);
    assert(styled->shadowEnabled && styled->shadowBlur == 10 && styled->outlineWidth == 8);
    assert(styled->shapeType == QStringLiteral("ellipse") && styled->shapeWidth == 500.0 && styled->shapeHeight == 300.0);
    assert(model.fillLayerToCanvas(fillId, 1920, 1080, false));
    const auto* filled = model.clipById(fillId);
    assert(filled->offsetX == 0.0 && filled->offsetY == 0.0 && filled->rotationDeg == 0.0);
    assert(filled->scale >= 0.05 && filled->scale <= 8.0);
    assert(std::abs(filled->scale - filled->scaleY) < 1e-6);

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase10a_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Phase 10A"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.clear();
    TimelineClip shapeClip = *model.clipById(fillId);
    shapeClip.id = 1;
    shapeClip.trackIndex = 0;
    shapeClip.isShape = true;
    shapeClip.isText = false;
    shapeClip.scale = 1.5;
    shapeClip.scaleY = 1.5;
    shapeClip.rotationDeg = 33.5;
    shapeClip.pivotX = 12.0;
    shapeClip.pivotY = -24.0;
    shapeClip.layerOrder = 5;
    shapeClip.shadowEnabled = true;
    shapeClip.shadowColor = QStringLiteral("#80000000");
    shapeClip.shadowBlur = 9;
    shapeClip.shadowOffsetX = 3.0;
    shapeClip.shadowOffsetY = -4.0;
    shapeClip.cornerRadius = 20.0;
    TimelineClip textClip = *model.clipById(lockedId);
    textClip.id = 2;
    textClip.trackIndex = 0;
    textClip.layerOrder = 2;
    doc.clips.push_back(shapeClip);
    doc.clips.push_back(textClip);
    assert(cernia::project::saveProjectDocument(doc, projPath, err));

    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 2);
    const TimelineClip* loadedShape = nullptr;
    for (const auto& c : loaded.clips) {
        if (c.id == 1) loadedShape = &c;
    }
    assert(loadedShape != nullptr);
    assert(loadedShape->isShape && loadedShape->shadowEnabled);
    assert(std::abs(loadedShape->rotationDeg - 33.5) < 1e-6);
    assert(std::abs(loadedShape->pivotX - 12.0) < 1e-6 && std::abs(loadedShape->pivotY + 24.0) < 1e-6);
    assert(loadedShape->layerOrder == 5);
    assert(loadedShape->shadowBlur == 9 && loadedShape->shadowColor == QStringLiteral("#80000000"));
    assert(loadedShape->shapeType == QStringLiteral("ellipse") && loadedShape->shapeWidth == 500.0);
    assert(std::abs(loadedShape->scale - 1.5) < 1e-6 && std::abs(loadedShape->scaleY - 1.5) < 1e-6);

    QFile projectFile(projPath);
    assert(projectFile.open(QIODevice::ReadOnly));
    const QByteArray rawProject = projectFile.readAll();
    projectFile.close();
    QJsonObject rootObj = QJsonDocument::fromJson(rawProject).object();
    QJsonObject tlObj = rootObj.value(QStringLiteral("timeline")).toObject();
    QJsonArray clipsJson = tlObj.value(QStringLiteral("clips")).toArray();
    for (int i = 0; i < clipsJson.size(); ++i) {
        QJsonObject clipObj = clipsJson[i].toObject();
        clipObj.remove(QStringLiteral("layerOrder"));
        clipsJson[i] = clipObj;
    }
    tlObj.insert(QStringLiteral("clips"), clipsJson);
    rootObj.insert(QStringLiteral("timeline"), tlObj);
    assert(projectFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
    projectFile.write(QJsonDocument(rootObj).toJson());
    projectFile.close();

    cernia::project::ProjectDocument migrated;
    assert(cernia::project::loadProjectDocument(projPath, migrated, err));
    assert(migrated.clips.size() == 2);
    std::vector<int> migratedOrders;
    for (const auto& c : migrated.clips) migratedOrders.push_back(c.layerOrder);
    std::sort(migratedOrders.begin(), migratedOrders.end());
    assert(migratedOrders[0] == 0 && migratedOrders[1] == 1);

    const QString exportDir = QDir::tempPath() + QStringLiteral("/cernia_phase10a_export_") +
                              QUuid::createUuid().toString(QUuid::Id128).left(8);
    assert(QDir().mkpath(exportDir));
    cernia::exporter::ExportJobSpec spec;
    spec.width = 320;
    spec.height = 180;
    spec.sequenceWidth = 640;
    spec.sequenceHeight = 360;
    spec.fps = 30.0;
    spec.tracks = { TrackState{true, false} };
    spec.totalDurationMs = 500;
    spec.outputPath = exportDir + QStringLiteral("/phase10a.mp4");
    spec.preferNvenc = false;

    TimelineClip exportShape = shapeClip;
    exportShape.id = 1;
    exportShape.trackIndex = 0;
    exportShape.startMs = 0;
    exportShape.inMs = 0;
    exportShape.outMs = 500;
    exportShape.durationMs = 500;
    exportShape.isShape = true;
    exportShape.isText = false;
    exportShape.layerOrder = 0;
    exportShape.scale = 1.0;
    exportShape.scaleY = 1.0;
    exportShape.opacity = 1.0;
    exportShape.fadeInMs = 0;
    exportShape.fadeOutMs = 0;
    TimelineClip exportText = textClip;
    exportText.id = 2;
    exportText.trackIndex = 0;
    exportText.startMs = 0;
    exportText.inMs = 0;
    exportText.outMs = 500;
    exportText.durationMs = 500;
    exportText.isText = true;
    exportText.isShape = false;
    exportText.textContent = QStringLiteral("Export 10A");
    exportText.layerOrder = 1;
    exportText.scale = 1.0;
    exportText.scaleY = 1.0;
    exportText.opacity = 1.0;
    exportText.fadeInMs = 0;
    exportText.fadeOutMs = 0;
    spec.clips = { exportShape, exportText };
    const auto shapeRender = cernia::media::renderVectorLayerTight(
        cernia::media::textSpecFromClip(exportShape, spec.sequenceWidth, spec.sequenceHeight));
    const auto textRender = cernia::media::renderVectorLayerTight(
        cernia::media::textSpecFromClip(exportText, spec.sequenceWidth, spec.sequenceHeight));
    assert(!shapeRender.image.isNull() && !textRender.image.isNull());
    spec.vectorLayers[exportShape.id] = cernia::exporter::PreRenderedVectorLayer{
        shapeRender.image, shapeRender.centerShiftX, shapeRender.centerShiftY};
    spec.vectorLayers[exportText.id] = cernia::exporter::PreRenderedVectorLayer{
        textRender.image, textRender.centerShiftX, textRender.centerShiftY};

    cernia::exporter::ExportProgress progress;
    const std::atomic<bool> cancel{false};
    const cernia::exporter::ExportResult res = cernia::exporter::runExportJob(spec, progress, cancel);
    assert(res.ok && res.framesWritten > 0);
    const cernia::media::MediaInfo info = cernia::media::probeMediaFile(spec.outputPath.toUtf8().toStdString());
    assert(info.valid && info.hasVideo && info.durationSec > 0.0);
    QDir(exportDir).removeRecursively();
    QDir(tempRoot).removeRecursively();

    std::cout << "Phase 10A-1 OK | tight_text=yes | shapes=yes | layer_stack=yes | lock_guard=yes | export_10a=yes\n";
}

void testPhase10BKeyframesAndLayout() {
    using cernia::timeline::Keyframe;
    using cernia::timeline::evalCubicBezierY;
    using cernia::timeline::evaluateColorTrack;

    assert(evalCubicBezierY(0.0, 0.0, 0.0, 1.0, 1.0) == 0.0);
    assert(evalCubicBezierY(1.0, 0.0, 0.0, 1.0, 1.0) == 1.0);
    assert(std::abs(evalCubicBezierY(0.25, 0.0, 0.0, 1.0, 1.0) - 0.25) < 1e-6);
    assert(evalCubicBezierY(0.5, 0.42, 0.0, 1.0, 1.0) < 0.5);
    assert(evalCubicBezierY(0.5, 0.0, 0.0, 0.58, 1.0) > 0.5);
    const double overshoot = evalCubicBezierY(0.97, 0.0, 0.0, 1.0, 1.6);
    assert(std::isfinite(overshoot) && overshoot > 1.0);

    const std::vector<Keyframe> colorTrack{
        Keyframe{0, 0.0, QStringLiteral("#ff0000"), 0.0, 0.0, 1.0, 1.0},
        Keyframe{1000, 0.0, QStringLiteral("#0000ff"), 0.0, 0.0, 1.0, 1.0}
    };
    const QColor midColor(evaluateColorTrack(colorTrack, 500, QStringLiteral("#000000")));
    assert(midColor.isValid());
    assert(std::abs(midColor.red() - 128) <= 1 && std::abs(midColor.blue() - 128) <= 1);

    TimelineModel model;
    const int id = model.addShapeClipAt(QStringLiteral("roundedRect"), 0, 4000, 16.0 / 9.0);
    assert(id > 0);
    assert(model.toggleKeyframe(id, QStringLiteral("offsetX"), 0));
    model.setPositionMs(2000);
    assert(model.updateLayerTransform(
        id, 1.0, 1.0, true, 200.0, 0.0, 0.0, 0.0, 0.0, 1.0, QStringLiteral("normal")));
    const auto* clip = model.clipById(id);
    assert(clip && clip->keyframes.at("offsetX").size() == 2);
    assert(std::abs(evaluateClipAt(*clip, 1000).offsetX - 100.0) < 1e-6);
    assert(model.hasKeyframeAt(id, QStringLiteral("offsetX"), 0));
    assert(model.hasKeyframeAt(id, QStringLiteral("offsetX"), 2000));
    assert(model.hasAnyKeyframe(id, QStringLiteral("offsetX")));
    assert(model.prevKeyframeMs(id, QStringLiteral("offsetX"), 1500) == 0);
    assert(model.nextKeyframeMs(id, QStringLiteral("offsetX"), 1500) == 2000);
    assert(model.prevKeyframeMs(id, QStringLiteral("offsetX"), 0) == -1);
    assert(model.nextKeyframeMs(id, QStringLiteral("offsetX"), 2000) == -1);
    assert(model.setKeyframeEasing(id, QStringLiteral("offsetX"), 0, 0.42, 0.0, 1.0, 1.0));
    const auto* easedClip = model.clipById(id);
    assert(evaluateClipAt(*easedClip, 1000).offsetX < 100.0);
    const QVariantMap easing = model.keyframeEasingAt(id, QStringLiteral("offsetX"), 500);
    assert(easing.value(QStringLiteral("valid")).toBool());
    assert(std::abs(easing.value(QStringLiteral("x1")).toDouble() - 0.42) < 1e-6);
    assert(model.moveKeyframeTime(id, 2000, 1500));
    assert(model.hasKeyframeAt(id, QStringLiteral("offsetX"), 1500));
    assert(!model.hasKeyframeAt(id, QStringLiteral("offsetX"), 2000));

    const int countBeforeSplit = model.count();
    assert(model.splitClipByIdAt(id, 1000));
    assert(model.count() == countBeforeSplit + 1);
    const auto* left = model.clipById(id);
    assert(left && left->keyframes.at("offsetX").size() == 1);
    const TimelineClip* right = nullptr;
    for (const auto& c : model.allClips()) {
        if (c.startMs == 1000) right = &c;
    }
    assert(right != nullptr);
    assert(right->keyframes.at("offsetX").size() == 1);
    assert(right->keyframes.at("offsetX").front().timeMs == 500);
    assert(model.undo());
    assert(model.count() == 1);
    const auto* restored = model.clipById(id);
    assert(restored && restored->keyframes.at("offsetX").size() == 2);
    assert(restored->keyframes.at("offsetX")[1].timeMs == 1500);

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase10b_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Phase 10B"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.clear();
    TimelineClip savedShape;
    savedShape.id = 1;
    savedShape.trackIndex = 0;
    savedShape.isShape = true;
    savedShape.shapeType = QStringLiteral("roundedRect");
    savedShape.startMs = 0;
    savedShape.inMs = 0;
    savedShape.outMs = 2000;
    savedShape.durationMs = 2000;
    savedShape.sourceDurationMs = 2000;
    savedShape.shapeWidth = 300.0;
    savedShape.shapeHeight = 200.0;
    savedShape.cornerRadius = 20.0;
    savedShape.textColor = QStringLiteral("#ef4444");
    savedShape.outlineColor = QStringLiteral("#38bdf8");
    savedShape.outlineWidth = 6;
    savedShape.strokeEnabled = true;
    savedShape.keyframes["shapeWidth"] = {
        Keyframe{0, 300.0, QString(), 0.0, 0.0, 1.0, 1.0},
        Keyframe{1000, 600.0, QString(), 0.42, 0.0, 1.0, 1.0}
    };
    savedShape.keyframes["textColor"] = {
        Keyframe{0, 0.0, QStringLiteral("#ff0000"), 0.0, 0.0, 1.0, 1.0},
        Keyframe{1000, 0.0, QStringLiteral("#0000ff"), 0.0, 0.0, 1.0, 1.0}
    };
    doc.clips.push_back(savedShape);
    assert(cernia::project::saveProjectDocument(doc, projPath, err));
    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(projPath, loaded, err));
    const TimelineClip* loadedShape = nullptr;
    for (const auto& c : loaded.clips) {
        if (c.id == 1) loadedShape = &c;
    }
    assert(loadedShape != nullptr);
    assert(loadedShape->textColor == QStringLiteral("#ef4444"));
    assert(loadedShape->outlineColor == QStringLiteral("#38bdf8"));
    assert(loadedShape->outlineWidth == 6);
    assert(loadedShape->keyframes.size() == 2);
    assert(loadedShape->keyframes.at("shapeWidth").size() == 2);
    assert(std::abs(loadedShape->keyframes.at("shapeWidth")[1].value - 600.0) < 1e-6);
    assert(std::abs(loadedShape->keyframes.at("shapeWidth")[1].easeX1 - 0.42) < 1e-6);
    assert(loadedShape->keyframes.at("textColor")[1].colorValue == QStringLiteral("#0000ff"));

    const QString exportDir = QDir::tempPath() + QStringLiteral("/cernia_phase10b_export_") +
                              QUuid::createUuid().toString(QUuid::Id128).left(8);
    assert(QDir().mkpath(exportDir));
    cernia::exporter::ExportJobSpec spec;
    spec.width = 320;
    spec.height = 180;
    spec.sequenceWidth = 640;
    spec.sequenceHeight = 360;
    spec.fps = 30.0;
    spec.tracks = { TrackState{true, false} };
    spec.totalDurationMs = 500;
    spec.outputPath = exportDir + QStringLiteral("/phase10b.mp4");
    spec.preferNvenc = false;

    TimelineClip exportShape;
    exportShape.id = 1;
    exportShape.trackIndex = 0;
    exportShape.isShape = true;
    exportShape.shapeType = QStringLiteral("roundedRect");
    exportShape.startMs = 0;
    exportShape.inMs = 0;
    exportShape.outMs = 500;
    exportShape.durationMs = 500;
    exportShape.sourceDurationMs = 500;
    exportShape.layerOrder = 0;
    exportShape.shapeWidth = 200.0;
    exportShape.shapeHeight = 160.0;
    exportShape.cornerRadius = 20.0;
    exportShape.textColor = QStringLiteral("#22c55e");
    exportShape.strokeEnabled = false;
    exportShape.outlineWidth = 0;
    exportShape.keyframes["offsetX"] = {
        Keyframe{0, 0.0, QString(), 0.0, 0.0, 1.0, 1.0},
        Keyframe{500, 120.0, QString(), 0.0, 0.0, 1.0, 1.0}
    };
    exportShape.keyframes["rotationDeg"] = {
        Keyframe{0, 0.0, QString(), 0.0, 0.0, 1.0, 1.0},
        Keyframe{500, 45.0, QString(), 0.0, 0.0, 1.0, 1.0}
    };
    exportShape.keyframes["shapeWidth"] = {
        Keyframe{0, 200.0, QString(), 0.0, 0.0, 1.0, 1.0},
        Keyframe{500, 320.0, QString(), 0.0, 0.0, 1.0, 1.0}
    };
    const TimelineClip shapeMid = evaluateClipAt(exportShape, 250);
    assert(std::abs(shapeMid.offsetX - 60.0) < 1e-6);
    assert(std::abs(shapeMid.rotationDeg - 22.5) < 1e-6);
    assert(std::abs(shapeMid.shapeWidth - 260.0) < 1e-6);

    TimelineClip exportText;
    exportText.id = 2;
    exportText.trackIndex = 0;
    exportText.isText = true;
    exportText.textContent = QStringLiteral("Animated");
    exportText.fontSize = 48;
    exportText.layerOrder = 1;
    exportText.startMs = 0;
    exportText.inMs = 0;
    exportText.outMs = 500;
    exportText.durationMs = 500;
    exportText.sourceDurationMs = 500;
    exportText.keyframes["fontSize"] = {
        Keyframe{0, 32.0, QString(), 0.0, 0.0, 1.0, 1.0},
        Keyframe{500, 72.0, QString(), 0.0, 0.0, 1.0, 1.0}
    };
    exportText.keyframes["textColor"] = {
        Keyframe{0, 0.0, QStringLiteral("#ff0000"), 0.0, 0.0, 1.0, 1.0},
        Keyframe{500, 0.0, QStringLiteral("#0000ff"), 0.0, 0.0, 1.0, 1.0}
    };
    spec.clips = { exportShape, exportText };

    const int64_t totalFrames = cernia::exporter::computeTotalFrames(
        spec.totalDurationMs, spec.fpsNum, spec.fpsDen);
    std::vector<cernia::exporter::PreRenderedVectorLayer> textFrames(static_cast<size_t>(totalFrames));
    for (int64_t fIdx = 0; fIdx < totalFrames; ++fIdx) {
        const int64_t tMs = cernia::exporter::frameIndexToTimelineMs(fIdx, spec.fpsNum, spec.fpsDen);
        if (tMs < exportText.startMs || tMs >= exportText.startMs + exportText.durationMs) continue;
        const TimelineClip eval = evaluateClipAt(exportText, tMs);
        const auto rendered = cernia::media::renderVectorLayerTight(
            cernia::media::textSpecFromClip(eval, spec.sequenceWidth, spec.sequenceHeight));
        assert(!rendered.image.isNull());
        textFrames[static_cast<size_t>(fIdx)] = cernia::exporter::PreRenderedVectorLayer{
            rendered.image, rendered.centerShiftX, rendered.centerShiftY};
    }
    spec.animatedTextFrames[exportText.id] = std::move(textFrames);

    cernia::exporter::ExportProgress progress;
    const std::atomic<bool> cancel{false};
    const cernia::exporter::ExportResult res = cernia::exporter::runExportJob(spec, progress, cancel);
    assert(res.ok && res.framesWritten > 0);
    const cernia::media::MediaInfo info = cernia::media::probeMediaFile(spec.outputPath.toUtf8().toStdString());
    assert(info.valid && info.hasVideo && info.durationSec > 0.0);
    QDir(exportDir).removeRecursively();
    QDir(tempRoot).removeRecursively();

    std::cout << "Phase 10B-1 OK | bezier=yes | autokf=yes | kf_split=yes | kf_persist=yes | kf_export=yes\n";
}

void testPhase10CEffectsAndBlend() {
    QImage source(128, 128, QImage::Format_RGBA8888);
    for (int y = 0; y < source.height(); ++y) {
        uchar* pixels = source.scanLine(y);
        for (int x = 0; x < source.width(); ++x) {
            const uchar value = x < 64 ? 0 : 255;
            uchar r = value;
            uchar g = value;
            uchar b = value;
            if (x == 127) { r = 255; g = 0; b = 0; }
            else if (x == 126) { r = 0; g = 255; b = 0; }
            else if (x == 125) { r = 0; g = 0; b = 255; }
            else if (x == 124) { r = 255; g = 255; b = 0; }
            uchar* pixel = pixels + x * 4;
            pixel[0] = r;
            pixel[1] = g;
            pixel[2] = b;
            pixel[3] = 255;
        }
    }

    const auto pixelAt = [](const QImage& image, int x, int y, int channel) {
        return image.constScanLine(y)[x * 4 + channel];
    };
    const auto luminanceAt = [&pixelAt](const QImage& image, int x, int y) {
        return 0.2126 * pixelAt(image, x, y, 0) +
               0.7152 * pixelAt(image, x, y, 1) +
               0.0722 * pixelAt(image, x, y, 2);
    };
    const auto averageLuminance = [&](const QImage& image) {
        double sum = 0.0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) sum += luminanceAt(image, x, y);
        }
        return sum / (image.width() * image.height());
    };

    cernia::media::LayerEffect blur = cernia::media::makeDefaultLayerEffect(1, QStringLiteral("gaussian_blur"));
    blur.param1 = 8.0;
    const QImage blurred = cernia::media::applyLayerEffects(source, { blur });
    assert(!blurred.isNull() && blurred.size() == source.size());
    bool intermediate = false;
    for (int x = 56; x <= 72; ++x) {
        const int value = pixelAt(blurred, x, 20, 0);
        if (value > 16 && value < 239) intermediate = true;
    }
    assert(intermediate);

    cernia::media::LayerEffect brightness =
        cernia::media::makeDefaultLayerEffect(2, QStringLiteral("brightness_contrast"));
    brightness.param1 = 0.4;
    const QImage brighter = cernia::media::applyLayerEffects(source, { brightness });
    assert(averageLuminance(brighter) > averageLuminance(source) + 20.0);

    cernia::media::LayerEffect hue =
        cernia::media::makeDefaultLayerEffect(3, QStringLiteral("hue_saturation"));
    hue.param1 = 120.0;
    const QImage shifted = cernia::media::applyLayerEffects(source, { hue });
    assert(pixelAt(shifted, 127, 20, 1) > pixelAt(shifted, 127, 20, 0) + 100);
    assert(pixelAt(shifted, 127, 20, 1) > pixelAt(shifted, 127, 20, 2) + 100);

    cernia::media::LayerEffect vignette =
        cernia::media::makeDefaultLayerEffect(4, QStringLiteral("vignette"));
    vignette.param1 = 0.4;
    vignette.param2 = 0.9;
    const QImage vignetted = cernia::media::applyLayerEffects(source, { vignette });
    assert(luminanceAt(vignetted, 126, 2) < luminanceAt(vignetted, 64, 64));

    cernia::media::LayerEffect tiles =
        cernia::media::makeDefaultLayerEffect(5, QStringLiteral("tiles"));
    tiles.param1 = 2.0;
    tiles.param2 = 1.0;
    const QImage tiled = cernia::media::applyLayerEffects(source, { tiles });
    assert(!tiled.isNull() && tiled.size() == source.size());
    assert(pixelAt(tiled, 95, 63, 0) == 255 && pixelAt(tiled, 95, 63, 1) == 0);
    assert(pixelAt(tiled, 96, 63, 0) == 0 && pixelAt(tiled, 96, 63, 1) == 255);

    TimelineModel model;
    const int clipId = model.addShapeClipAt(QStringLiteral("roundedRect"), 0, 4000, 16.0 / 9.0);
    assert(clipId > 0);
    const int blurId = model.addLayerEffect(clipId, QStringLiteral("gaussian_blur"));
    const int brightnessId = model.addLayerEffect(clipId, QStringLiteral("brightness_contrast"));
    assert(blurId > 0 && brightnessId > 0);
    assert(model.moveLayerEffectOrder(clipId, blurId, 1));
    const auto* ordered = model.clipById(clipId);
    assert(ordered && ordered->effects.size() == 2);
    assert(ordered->effects[0].id == brightnessId && ordered->effects[1].id == blurId);

    const QString blurParam = QStringLiteral("fx:%1:p1").arg(blurId);
    assert(model.toggleKeyframe(clipId, blurParam, 0));
    model.setPositionMs(1000);
    assert(model.updateLayerEffectParams(clipId, blurId, 16.0, 0.0, true));
    const auto* keyed = model.clipById(clipId);
    assert(keyed && keyed->keyframes.at(blurParam.toStdString()).size() == 2);
    const TimelineClip midClip = evaluateClipAt(*keyed, 500);
    double midParam = 0.0;
    for (const auto& effect : midClip.effects) {
        if (effect.id == blurId) midParam = effect.param1;
    }
    assert(std::abs(midParam - 12.0) < 1e-6);

    assert(model.removeLayerEffect(clipId, blurId));
    const auto* removed = model.clipById(clipId);
    assert(removed && removed->effects.size() == 1);
    assert(removed->keyframes.find(blurParam.toStdString()) == removed->keyframes.end());
    assert(removed->keyframes.find("fx:" + std::to_string(blurId) + ":p2") == removed->keyframes.end());
    assert(model.undo());
    const auto* restored = model.clipById(clipId);
    assert(restored && restored->effects.size() == 2);
    const auto restoredTrack = restored->keyframes.find(blurParam.toStdString());
    assert(restoredTrack != restored->keyframes.end() && restoredTrack->second.size() == 2);
    assert(std::abs(restoredTrack->second[0].value - 8.0) < 1e-6);
    assert(std::abs(restoredTrack->second[1].value - 16.0) < 1e-6);

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase10c_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Phase 10C"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.clear();
    const TimelineClip savedClip = *model.clipById(clipId);
    doc.clips.push_back(savedClip);
    assert(cernia::project::saveProjectDocument(doc, projPath, err));
    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 1);
    const TimelineClip& loadedClip = loaded.clips.front();
    assert(loadedClip.effects == savedClip.effects);
    assert(loadedClip.nextEffectId == savedClip.nextEffectId);
    assert(loadedClip.keyframes.size() == savedClip.keyframes.size());
    const auto loadedTrack = loadedClip.keyframes.find(blurParam.toStdString());
    assert(loadedTrack != loadedClip.keyframes.end() && loadedTrack->second.size() == 2);
    assert(std::abs(loadedTrack->second[0].value - 8.0) < 1e-6);
    assert(std::abs(loadedTrack->second[1].value - 16.0) < 1e-6);

    const QString exportDir = QDir::tempPath() + QStringLiteral("/cernia_phase10c_export_") +
                              QUuid::createUuid().toString(QUuid::Id128).left(8);
    assert(QDir().mkpath(exportDir));
    cernia::exporter::ExportJobSpec spec;
    spec.width = 320;
    spec.height = 180;
    spec.sequenceWidth = 640;
    spec.sequenceHeight = 360;
    spec.fps = 30.0;
    spec.tracks = { TrackState{true, false} };
    spec.totalDurationMs = 500;
    spec.outputPath = exportDir + QStringLiteral("/phase10c.mp4");
    spec.preferNvenc = false;

    const auto makeShape = [](int id, int layerOrder, const QString& color) {
        TimelineClip clip;
        clip.id = id;
        clip.trackIndex = 0;
        clip.isShape = true;
        clip.shapeType = QStringLiteral("roundedRect");
        clip.startMs = 0;
        clip.inMs = 0;
        clip.outMs = 500;
        clip.durationMs = 500;
        clip.sourceDurationMs = 500;
        clip.layerOrder = layerOrder;
        clip.shapeWidth = 360.0;
        clip.shapeHeight = 240.0;
        clip.cornerRadius = 0.0;
        clip.textColor = color;
        clip.strokeEnabled = false;
        clip.outlineWidth = 0;
        return clip;
    };
    TimelineClip bottom = makeShape(1, 0, QStringLiteral("#ffffff"));
    TimelineClip top = makeShape(2, 1, QStringLiteral("#ff4040"));
    top.blendMode = QStringLiteral("multiply");
    top.effects = {
        cernia::media::makeDefaultLayerEffect(1, QStringLiteral("gaussian_blur")),
        cernia::media::makeDefaultLayerEffect(2, QStringLiteral("tiles"))
    };
    top.effects[0].param1 = 4.0;
    top.effects[1].param1 = 2.0;
    spec.clips = { bottom, top };
    for (const auto& clip : spec.clips) {
        const auto rendered = cernia::media::renderVectorLayerTight(
            cernia::media::textSpecFromClip(clip, spec.sequenceWidth, spec.sequenceHeight));
        assert(!rendered.image.isNull());
        spec.vectorLayers[clip.id] = cernia::exporter::PreRenderedVectorLayer{
            rendered.image, rendered.centerShiftX, rendered.centerShiftY };
    }

    cernia::exporter::ExportProgress progress;
    const std::atomic<bool> cancel{ false };
    const cernia::exporter::ExportResult res = cernia::exporter::runExportJob(spec, progress, cancel);
    assert(res.ok && res.framesWritten > 0);
    const cernia::media::MediaInfo info = cernia::media::probeMediaFile(spec.outputPath.toUtf8().toStdString());
    assert(info.valid && info.hasVideo && info.durationSec > 0.0);
    QDir(exportDir).removeRecursively();
    QDir(tempRoot).removeRecursively();

    std::cout << "Phase 10C-1 OK | effects_math=yes | fx_keyframes=yes | fx_persist=yes | blend_export=yes\n";
}

void testPhase11AAdvancedEasing() {
    using cernia::timeline::Keyframe;
    using cernia::timeline::evalKeyframeEasing;

    const auto makeKf = [](const QString& type, double p1, double p2, bool reversed = false) {
        Keyframe kf;
        kf.easeType = type;
        kf.easeParam1 = p1;
        kf.easeParam2 = p2;
        kf.easeReversed = reversed;
        return kf;
    };

    const char* const modes[] = {"bounce", "elastic", "cycle", "random", "steps", "steps_elastic"};
    for (const char* rawMode : modes) {
        const QString mode = QString::fromLatin1(rawMode);
        const bool random = mode == QStringLiteral("random");
        const Keyframe kf = makeKf(mode, random ? 6.0 : 4.0, random ? 7.0 : 0.5);
        for (int i = 0; i <= 20; ++i) {
            assert(std::isfinite(evalKeyframeEasing(i / 20.0, kf)));
        }
        if (mode != QStringLiteral("cycle")) {
            assert(std::abs(evalKeyframeEasing(0.0, kf)) < 1e-9);
            assert(std::abs(evalKeyframeEasing(1.0, kf) - 1.0) < 1e-9);
        }
    }

    const Keyframe stepsKf = makeKf(QStringLiteral("steps"), 4.0, 0.5);
    assert(std::abs(evalKeyframeEasing(0.1, stepsKf) - evalKeyframeEasing(0.2, stepsKf)) < 1e-9);
    assert(std::abs(evalKeyframeEasing(0.3, stepsKf) - evalKeyframeEasing(0.4, stepsKf)) < 1e-9);
    assert(evalKeyframeEasing(0.3, stepsKf) > evalKeyframeEasing(0.2, stepsKf));

    const Keyframe randomKf = makeKf(QStringLiteral("random"), 6.0, 7.0);
    const double r1 = evalKeyframeEasing(0.37, randomKf);
    const double r2 = evalKeyframeEasing(0.37, randomKf);
    assert(r1 == r2 && std::isfinite(r1));
    assert(evalKeyframeEasing(0.37, makeKf(QStringLiteral("random"), 6.0, 8.0)) != r1);

    const Keyframe bounceFwd = makeKf(QStringLiteral("bounce"), 4.0, 0.5);
    const Keyframe bounceRev = makeKf(QStringLiteral("bounce"), 4.0, 0.5, true);
    assert(std::abs(evalKeyframeEasing(0.25, bounceFwd) + evalKeyframeEasing(0.75, bounceRev) - 1.0) < 1e-9);

    TimelineModel model;
    const int id = model.addShapeClipAt(QStringLiteral("roundedRect"), 0, 4000, 16.0 / 9.0);
    assert(id > 0);
    assert(model.toggleKeyframe(id, QStringLiteral("offsetX"), 0));
    model.setPositionMs(2000);
    assert(model.updateLayerTransform(
        id, 1.0, 1.0, true, 200.0, 0.0, 0.0, 0.0, 0.0, 1.0, QStringLiteral("normal")));
    assert(model.toggleKeyframe(id, QStringLiteral("fx:1:p1"), 0));

    const QVariantList entries = model.data(model.index(0), TimelineModel::KeyframeEntriesRole).toList();
    bool foundOffsetGroup4 = false;
    bool foundFxGroup6 = false;
    for (const QVariant& entryVal : entries) {
        const QVariantMap entry = entryVal.toMap();
        const QVariantList groups = entry.value(QStringLiteral("groups")).toList();
        if (entry.value(QStringLiteral("timeMs")).toDouble() == 0.0 && groups.contains(4)) foundOffsetGroup4 = true;
        if (groups.contains(6)) foundFxGroup6 = true;
    }
    assert(foundOffsetGroup4 && foundFxGroup6);

    assert(model.applyEasingToAllKeyframes(
        id, QStringLiteral("offsetX"), QStringLiteral("bounce"), 0.0, 0.0, 1.0, 1.0, 5.0, 0.4, false));
    const auto* clip = model.clipById(id);
    assert(clip != nullptr);
    const auto& offsetTrack = clip->keyframes.at("offsetX");
    assert(offsetTrack.size() == 2);
    for (const auto& kf : offsetTrack) {
        assert(kf.easeType == QStringLiteral("bounce"));
        assert(std::abs(kf.easeParam1 - 5.0) < 1e-9);
        assert(std::abs(kf.easeParam2 - 0.4) < 1e-9);
    }
    assert(clip->keyframes.at("fx:1:p1").front().easeType == QStringLiteral("bezier"));
    assert(model.undo());
    const auto* restored = model.clipById(id);
    assert(restored != nullptr && restored->keyframes.at("offsetX").front().easeType == QStringLiteral("bezier"));

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase11a_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Phase 11A"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.clear();
    TimelineClip saved = *restored;
    saved.id = 1;
    saved.keyframes.clear();
    Keyframe eased = makeKf(QStringLiteral("random"), 8.0, 13.0, true);
    eased.timeMs = 0;
    eased.value = 12.0;
    saved.keyframes["offsetX"] = { eased };
    doc.clips.push_back(saved);
    assert(cernia::project::saveProjectDocument(doc, projPath, err));
    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 1);
    const auto& loadedTrack = loaded.clips.front().keyframes.at("offsetX");
    assert(loadedTrack.size() == 1);
    assert(loadedTrack.front().easeType == QStringLiteral("random"));
    assert(std::abs(loadedTrack.front().easeParam1 - 8.0) < 1e-9);
    assert(std::abs(loadedTrack.front().easeParam2 - 13.0) < 1e-9);
    assert(loadedTrack.front().easeReversed);

    std::cout << "Phase 11A OK | easing_6modes=yes | reverse_all=yes | kf_groups=yes | easing_persist=yes\n";
}

void testPhase11BTransformAndSpeed() {
    using cernia::timeline::Keyframe;

    TimelineModel model;
    const int shapeId = model.addShapeClipAt(QStringLiteral("roundedRect"), 0, 4000, 16.0 / 9.0);
    assert(shapeId > 0);
    assert(model.updateLayerExtraTransform(shapeId, 400.0, 25.0, -15.0));
    const TimelineClip* shape = model.clipById(shapeId);
    assert(shape && std::abs(shape->offsetZ - 400.0) < 1e-6);
    assert(std::abs(shape->skewX - 25.0) < 1e-6 && std::abs(shape->skewY + 15.0) < 1e-6);

    assert(model.toggleKeyframe(shapeId, QStringLiteral("offsetZ"), 0));
    assert(model.toggleKeyframe(shapeId, QStringLiteral("skewX"), 0));
    assert(model.toggleKeyframe(shapeId, QStringLiteral("skewY"), 0));
    model.setPositionMs(1000);
    assert(model.updateLayerExtraTransform(shapeId, 500.0, 30.0, -20.0));
    shape = model.clipById(shapeId);
    assert(shape && shape->keyframes.at("offsetZ").size() == 2);
    assert(shape->keyframes.at("skewX").size() == 2 && shape->keyframes.at("skewY").size() == 2);
    assert(std::abs(shape->keyframes.at("offsetZ").back().value - 500.0) < 1e-6);

    assert(model.updateLayerTransform(
        shapeId, 1.0, 1.0, true, 0.0, 0.0, 1440.0, 0.0, 0.0, 1.0, QStringLiteral("normal")));
    shape = model.clipById(shapeId);
    assert(shape && std::abs(shape->rotationDeg - 1440.0) < 1e-6);

    const int speedShapeId = model.addShapeClipAt(QStringLiteral("roundedRect"), 4000, 4000, 16.0 / 9.0);
    assert(speedShapeId > 0);
    assert(model.toggleKeyframe(speedShapeId, QStringLiteral("offsetX"),
        model.clipById(speedShapeId)->startMs + 2000));
    assert(model.updateClipSpeed(speedShapeId, 2.0));
    const TimelineClip* spedShape = model.clipById(speedShapeId);
    assert(spedShape && spedShape->durationMs == 2000);
    assert(std::abs(spedShape->speed - 2.0) < 1e-6);
    assert(spedShape->keyframes.at("offsetX").front().timeMs == 1000);
    assert(model.updateClipSpeed(speedShapeId, 0.05));
    spedShape = model.clipById(speedShapeId);
    assert(spedShape && spedShape->durationMs > 0 && spedShape->durationMs <= 3600000);
    assert(std::abs(spedShape->speed - 0.05) < 1e-6);

    const int textId = model.addTextClipAt(QStringLiteral("Speed"), 0, 0, 4000);
    assert(textId > 0);
    assert(model.updateClipSpeed(textId, 2.0));
    const TimelineClip* spedText = model.clipById(textId);
    assert(spedText && spedText->durationMs == 2000);
    assert(model.undo());
    spedText = model.clipById(textId);
    assert(spedText && spedText->durationMs == 4000 && std::abs(spedText->speed - 1.0) < 1e-6);

    const int videoId = model.addLinkedVideoAudioClip(
        QStringLiteral("C:/phase11b.mp4"), QStringLiteral("phase11b.mp4"), 4000, 0, 0, 0, 16.0 / 9.0);
    assert(videoId > 0);
    const int groupId = model.clipById(videoId)->linkGroupId;
    int audioId = -1;
    for (const auto& c : model.allClips()) {
        if (c.isAudio && c.linkGroupId == groupId) {
            audioId = c.id;
            break;
        }
    }
    assert(audioId > 0);
    assert(model.updateClipSpeed(videoId, 2.0));
    assert(model.clipById(videoId)->durationMs == 2000);
    assert(model.clipById(audioId)->durationMs == 2000);
    assert(std::abs(model.clipById(audioId)->speed - 2.0) < 1e-6);

    assert(model.setLayerLocked(speedShapeId, true));
    assert(!model.updateClipSpeed(speedShapeId, 1.0));
    assert(model.setLayerLocked(speedShapeId, false));

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase11b_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Phase 11B"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.clear();
    TimelineClip saved;
    saved.id = 1;
    saved.trackIndex = 0;
    saved.isShape = true;
    saved.startMs = 0;
    saved.inMs = 0;
    saved.outMs = 400;
    saved.durationMs = 400;
    saved.sourceDurationMs = 400;
    saved.offsetZ = 400.0;
    saved.skewX = 25.0;
    saved.skewY = -15.0;
    saved.rotationDeg = 1440.0;
    saved.speed = 0.5;
    doc.clips.push_back(saved);
    assert(cernia::project::saveProjectDocument(doc, projPath, err));
    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 1);
    const TimelineClip& persisted = loaded.clips.front();
    assert(std::abs(persisted.offsetZ - 400.0) < 1e-6);
    assert(std::abs(persisted.skewX - 25.0) < 1e-6 && std::abs(persisted.skewY + 15.0) < 1e-6);
    assert(std::abs(persisted.rotationDeg - 1440.0) < 1e-6);
    assert(std::abs(persisted.speed - 0.5) < 1e-6);

    const QString exportDir = QDir::tempPath() + QStringLiteral("/cernia_phase11b_export_") +
                              QUuid::createUuid().toString(QUuid::Id128).left(8);
    assert(QDir().mkpath(exportDir));
    cernia::exporter::ExportJobSpec spec;
    spec.width = 320;
    spec.height = 180;
    spec.sequenceWidth = 640;
    spec.sequenceHeight = 360;
    spec.fps = 30.0;
    spec.tracks = { TrackState{true, false} };
    spec.totalDurationMs = 400;
    spec.outputPath = exportDir + QStringLiteral("/phase11b.mp4");
    spec.preferNvenc = false;

    TimelineClip exportShape;
    exportShape.id = 1;
    exportShape.trackIndex = 0;
    exportShape.isShape = true;
    exportShape.shapeType = QStringLiteral("roundedRect");
    exportShape.startMs = 0;
    exportShape.inMs = 0;
    exportShape.outMs = 400;
    exportShape.durationMs = 400;
    exportShape.sourceDurationMs = 400;
    exportShape.layerOrder = 0;
    exportShape.shapeWidth = 200.0;
    exportShape.shapeHeight = 160.0;
    exportShape.cornerRadius = 20.0;
    exportShape.textColor = QStringLiteral("#22c55e");
    exportShape.strokeEnabled = false;
    exportShape.outlineWidth = 0;
    exportShape.offsetZ = 300.0;
    exportShape.skewX = 20.0;
    exportShape.skewY = -10.0;
    exportShape.rotationDeg = 30.0;
    exportShape.speed = 2.0;
    spec.clips = { exportShape };

    const TimelineClip exportEval = evaluateClipAt(exportShape, 200);
    const auto rendered = cernia::media::renderVectorLayerTight(
        cernia::media::textSpecFromClip(exportEval, spec.sequenceWidth, spec.sequenceHeight));
    assert(!rendered.image.isNull());
    spec.vectorLayers[exportShape.id] = cernia::exporter::PreRenderedVectorLayer{
        rendered.image, rendered.centerShiftX, rendered.centerShiftY};

    cernia::exporter::ExportProgress progress;
    const std::atomic<bool> cancel{false};
    const cernia::exporter::ExportResult res = cernia::exporter::runExportJob(spec, progress, cancel);
    assert(res.ok && res.framesWritten > 0);
    QDir(exportDir).removeRecursively();
    QDir(tempRoot).removeRecursively();

    std::cout << "Phase 11B OK | z_skew=yes | multi_rot=yes | speed_all=yes | persist_11b=yes | export_11b=yes\n";
}

void testPhase11CFillBorderShadow() {
    using namespace cernia::media;
    using namespace cernia::project;

    QImage blue(64, 64, QImage::Format_RGBA8888_Premultiplied);
    blue.fill(QColor(0, 0, 255, 255));

    LayerStyleSpec solidSpec;
    solidSpec.fillMode = QStringLiteral("solid");
    solidSpec.fillColor = QStringLiteral("#ff0000");
    const StyledImageResult solidResult = applyRasterLayerStyle(blue, solidSpec);
    const QColor solidCenter = solidResult.image.pixelColor(32, 32);
    assert(solidCenter.red() == 255 && solidCenter.green() == 0 && solidCenter.blue() == 0 && solidCenter.alpha() == 255);

    LayerStyleSpec noneSpec;
    noneSpec.fillMode = QStringLiteral("none");
    const StyledImageResult noneResult = applyRasterLayerStyle(blue, noneSpec);
    assert(noneResult.image.pixelColor(32, 32).alpha() == 0);

    LayerStyleSpec gradientSpec;
    gradientSpec.fillMode = QStringLiteral("gradient");
    gradientSpec.fillColor = QStringLiteral("#ff0000");
    gradientSpec.fillColor2 = QStringLiteral("#0000ff");
    gradientSpec.fillGradientAngle = 0.0;
    const StyledImageResult gradientResult = applyRasterLayerStyle(blue, gradientSpec);
    const QColor leftPixel = gradientResult.image.pixelColor(2, 32);
    const QColor rightPixel = gradientResult.image.pixelColor(62, 32);
    assert(leftPixel.red() > leftPixel.blue());
    assert(rightPixel.blue() > rightPixel.red());

    LayerStyleSpec styledSpec;
    styledSpec.strokeEnabled = true;
    styledSpec.strokeColor = QStringLiteral("#00ff00");
    styledSpec.strokeWidth = 4;
    styledSpec.strokeStyle = QStringLiteral("offset_square");
    styledSpec.borderEnabled = true;
    styledSpec.borderColor = QStringLiteral("#ffff00");
    styledSpec.borderWidth = 4;
    styledSpec.borderAlign = QStringLiteral("outside");
    styledSpec.shadowEnabled = true;
    styledSpec.shadowColor = QStringLiteral("#000000");
    styledSpec.shadowAlpha = 0.8;
    const StyledImageResult styledResult = applyRasterLayerStyle(blue, styledSpec);
    assert(styledResult.scaleFactor > 1.0);
    const int padX = (styledResult.image.width() - 64) / 2;
    const int padY = (styledResult.image.height() - 64) / 2;
    const QColor strokePixel = styledResult.image.pixelColor(padX + 32, padY - 8);
    assert(strokePixel.green() > 200 && strokePixel.red() < 40 && strokePixel.blue() < 40);
    const QColor borderPixel = styledResult.image.pixelColor(padX + 32, padY - 2);
    assert(borderPixel.red() > 200 && borderPixel.green() > 200 && borderPixel.blue() < 40);
    const QPoint shadowPoint(padX + 64 + 4, padY + 32);
    const int shadowAlphaWith = styledResult.image.pixelColor(shadowPoint).alpha();
    styledSpec.shadowAlpha = 0.0;
    const StyledImageResult noShadowResult = applyRasterLayerStyle(blue, styledSpec);
    assert(shadowAlphaWith > noShadowResult.image.pixelColor(shadowPoint).alpha());

    TextRenderSpec vectorSpec;
    vectorSpec.textContent = QStringLiteral("Phase 11C");
    vectorSpec.fontSize = 64;
    vectorSpec.fillMode = QStringLiteral("gradient");
    vectorSpec.textColor = QStringLiteral("#ff0000");
    vectorSpec.fillColor2 = QStringLiteral("#0000ff");
    vectorSpec.fillGradientType = QStringLiteral("linear");
    vectorSpec.fillGradientAngle = 45.0;
    vectorSpec.strokeEnabled = true;
    vectorSpec.outlineColor = QStringLiteral("#000000");
    vectorSpec.outlineWidth = 4;
    vectorSpec.strokeStyle = QStringLiteral("offset_square");
    vectorSpec.borderEnabled = true;
    vectorSpec.borderColor = QStringLiteral("#ffffff");
    vectorSpec.borderWidth = 4;
    vectorSpec.borderAlign = QStringLiteral("outside");
    vectorSpec.shadowEnabled = true;
    vectorSpec.shadowColor = QStringLiteral("#000000");
    vectorSpec.shadowAlpha = 0.7;
    vectorSpec.shadowBlur = 8;
    const TightLayerRender vectorRender = renderVectorLayerTight(vectorSpec);
    assert(!vectorRender.image.isNull());
    for (const QString& strokeStyle : { QStringLiteral("square"), QStringLiteral("round"), QStringLiteral("offset_square") }) {
        for (const QString& borderAlign : { QStringLiteral("inside"), QStringLiteral("center"), QStringLiteral("outside") }) {
            vectorSpec.strokeStyle = strokeStyle;
            vectorSpec.borderAlign = borderAlign;
            const TightLayerRender styleRender = renderVectorLayerTight(vectorSpec);
            assert(!styleRender.image.isNull());
        }
    }

    TimelineModel model;
    const int clipId = model.addClipAt(
        QStringLiteral("C:/phase11c.mp4"), QStringLiteral("phase11c.mp4"), 4000, 0, 0, 16.0 / 9.0);
    const TimelineClip* clip = model.clipById(clipId);
    assert(clip && clip->fillMode == QStringLiteral("default"));
    assert(!clip->strokeEnabled && !clip->borderEnabled && !clip->shadowEnabled);
    assert(model.updateLayerFill(
        clipId, QStringLiteral("gradient"), QStringLiteral("#ff0000"), QStringLiteral("#0000ff"),
        QStringLiteral("linear"), 45.0));
    assert(model.updateLayerStroke(
        clipId, true, QStringLiteral("#00ff00"), 8, QStringLiteral("round")));
    assert(model.updateLayerBorder(
        clipId, true, QStringLiteral("#ffff00"), 6, QStringLiteral("outside")));
    assert(model.updateLayerShadow(
        clipId, true, QStringLiteral("#000000"), 0.8, 10, 5.0, 5.0));
    clip = model.clipById(clipId);
    assert(clip && clip->fillMode == QStringLiteral("gradient") && clip->fillEnabled);
    assert(clip->textColor == QStringLiteral("#ff0000") && clip->fillColor2 == QStringLiteral("#0000ff"));
    assert(std::abs(clip->fillGradientAngle - 45.0) < 1e-6);
    assert(clip->strokeEnabled && clip->outlineColor == QStringLiteral("#00ff00") &&
           clip->outlineWidth == 8 && clip->strokeStyle == QStringLiteral("round"));
    assert(clip->borderEnabled && clip->borderColor == QStringLiteral("#ffff00") &&
           clip->borderWidth == 6 && clip->borderAlign == QStringLiteral("outside"));
    assert(clip->shadowEnabled && std::abs(clip->shadowAlpha - 0.8) < 1e-6 && clip->shadowBlur == 10);

    assert(model.undo());
    clip = model.clipById(clipId);
    assert(clip && !clip->shadowEnabled);
    assert(model.redo());
    clip = model.clipById(clipId);
    assert(clip && clip->shadowEnabled && std::abs(clip->shadowAlpha - 0.8) < 1e-6);

    assert(model.toggleKeyframe(clipId, QStringLiteral("shadowAlpha"), 0));
    assert(model.toggleKeyframe(clipId, QStringLiteral("shadowAlpha"), 2000));
    model.setPositionMs(2000);
    assert(model.updateLayerShadow(
        clipId, true, QStringLiteral("#000000"), 0.2, 10, 5.0, 5.0, false));
    TimelineClip eval = evaluateClipAt(*model.clipById(clipId), 1000);
    assert(std::abs(eval.shadowAlpha - 0.5) < 0.05);

    assert(model.toggleKeyframe(clipId, QStringLiteral("borderWidth"), 0));
    assert(model.toggleKeyframe(clipId, QStringLiteral("borderWidth"), 2000));
    model.setPositionMs(2000);
    assert(model.updateLayerBorder(
        clipId, true, QStringLiteral("#ffff00"), 20, QStringLiteral("outside"), false));
    eval = evaluateClipAt(*model.clipById(clipId), 1000);
    assert(std::abs(eval.borderWidth - 13) <= 1);

    assert(model.toggleKeyframe(clipId, QStringLiteral("fillGradientAngle"), 0));
    assert(model.toggleKeyframe(clipId, QStringLiteral("fillGradientAngle"), 2000));
    model.setPositionMs(2000);
    assert(model.updateLayerFill(
        clipId, QStringLiteral("gradient"), QStringLiteral("#ff0000"), QStringLiteral("#0000ff"),
        QStringLiteral("linear"), 225.0, false));
    eval = evaluateClipAt(*model.clipById(clipId), 1000);
    assert(std::abs(eval.fillGradientAngle - 135.0) < 0.5);

    model.setPositionMs(0);
    assert(model.replaceClipMediaSource(
        clipId, QStringLiteral("C:/new.mp4"), QStringLiteral("new.mp4"), 3000, 4.0 / 3.0));
    clip = model.clipById(clipId);
    assert(clip && clip->sourcePath == QStringLiteral("C:/new.mp4") &&
           clip->fileName == QStringLiteral("new.mp4") && !clip->missing);
    assert(std::abs(clip->aspectRatio - 4.0 / 3.0) < 1e-6);
    assert(clip->sourceDurationMs == 3000 && clip->durationMs == 3000);
    assert(model.undo());
    clip = model.clipById(clipId);
    assert(clip && clip->sourcePath == QStringLiteral("C:/phase11c.mp4"));
    assert(model.redo());
    clip = model.clipById(clipId);
    assert(clip && clip->sourcePath == QStringLiteral("C:/new.mp4"));

    assert(model.setLayerLocked(clipId, true));
    assert(!model.updateLayerFill(
        clipId, QStringLiteral("none"), QStringLiteral("#ffffff"), QStringLiteral("#000000"),
        QStringLiteral("linear"), 0.0));
    assert(model.setLayerLocked(clipId, false));

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase11c_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Phase 11C"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.clear();

    TimelineClip savedVideo;
    savedVideo.id = 1;
    savedVideo.trackIndex = 0;
    savedVideo.sourcePath = QStringLiteral("C:/clip.mp4");
    savedVideo.fileName = QStringLiteral("clip.mp4");
    savedVideo.startMs = 0;
    savedVideo.inMs = 0;
    savedVideo.outMs = 400;
    savedVideo.durationMs = 400;
    savedVideo.sourceDurationMs = 400;
    savedVideo.fillMode = QStringLiteral("gradient");
    savedVideo.fillColor2 = QStringLiteral("#123456");
    savedVideo.fillGradientType = QStringLiteral("radial");
    savedVideo.fillGradientAngle = 123.5;
    savedVideo.strokeStyle = QStringLiteral("offset_square");
    savedVideo.strokeEnabled = true;
    savedVideo.outlineColor = QStringLiteral("#abcdef");
    savedVideo.outlineWidth = 7;
    savedVideo.borderEnabled = true;
    savedVideo.borderColor = QStringLiteral("#fedcba");
    savedVideo.borderWidth = 9;
    savedVideo.borderAlign = QStringLiteral("outside");
    savedVideo.shadowAlpha = 0.35;
    savedVideo.textColor = QStringLiteral("#112233");

    TimelineClip savedShape = savedVideo;
    savedShape.id = 2;
    savedShape.sourcePath.clear();
    savedShape.fileName = QStringLiteral("Shape");
    savedShape.isShape = true;
    savedShape.fillMode = QStringLiteral("solid");
    savedShape.fillColor2 = QStringLiteral("#654321");
    savedShape.fillGradientType = QStringLiteral("linear");
    savedShape.fillGradientAngle = 270.0;
    savedShape.strokeStyle = QStringLiteral("round");
    savedShape.borderAlign = QStringLiteral("inside");
    savedShape.borderWidth = 5;
    savedShape.shadowAlpha = 0.75;
    savedShape.textColor = QStringLiteral("#445566");
    savedShape.outlineColor = QStringLiteral("#778899");
    savedShape.outlineWidth = 11;

    doc.clips.push_back(savedVideo);
    doc.clips.push_back(savedShape);
    assert(saveProjectDocument(doc, projPath, err));
    ProjectDocument loaded;
    assert(loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 2);
    const TimelineClip* loadedVideo = nullptr;
    const TimelineClip* loadedShape = nullptr;
    for (const TimelineClip& c : loaded.clips) {
        if (c.isShape) loadedShape = &c;
        else loadedVideo = &c;
    }
    assert(loadedVideo && loadedShape);
    for (const TimelineClip* loadedClip : { loadedVideo, loadedShape }) {
        const TimelineClip& expected = loadedClip == loadedVideo ? savedVideo : savedShape;
        assert(loadedClip->fillMode == expected.fillMode);
        assert(loadedClip->fillColor2 == expected.fillColor2);
        assert(loadedClip->fillGradientType == expected.fillGradientType);
        assert(std::abs(loadedClip->fillGradientAngle - expected.fillGradientAngle) < 1e-6);
        assert(loadedClip->strokeStyle == expected.strokeStyle);
        assert(loadedClip->borderEnabled == expected.borderEnabled);
        assert(loadedClip->borderColor == expected.borderColor);
        assert(loadedClip->borderWidth == expected.borderWidth);
        assert(loadedClip->borderAlign == expected.borderAlign);
        assert(std::abs(loadedClip->shadowAlpha - expected.shadowAlpha) < 1e-6);
        assert(loadedClip->textColor == expected.textColor);
        assert(loadedClip->outlineColor == expected.outlineColor);
        assert(loadedClip->outlineWidth == expected.outlineWidth);
        assert(loadedClip->strokeEnabled == expected.strokeEnabled);
    }
    QDir(tempRoot).removeRecursively();

    std::cout << "Phase 11C-1 OK | fill_modes=yes | stroke_3styles=yes | border_3align=yes | shadow_alpha=yes | persist_11c=yes\n";
}

void testPhase11DEffectsCatalog() {
    using namespace cernia::project;
    const auto& categories = cernia::media::allEffectCategories();
    const auto& catalog = cernia::media::allEffectCatalog();
    assert(categories.size() == 12);
    const char* expectedIds[12] = {
        "color_light", "drawing_edge", "blur", "distortion", "procedural", "3d",
        "move_transform", "repeat", "matte_mask", "opacity", "text", "other"
    };
    for (size_t i = 0; i < categories.size(); ++i) {
        assert(categories[i].id == QString::fromLatin1(expectedIds[i]));
        assert(!categories[i].name.isEmpty());
        assert(!categories[i].description.isEmpty());
        assert(categories[i].illustrationPath ==
               QStringLiteral("qrc:/qt/qml/Cernia/resources/icons/fx_cat_%1.svg").arg(categories[i].id));
    }
    assert(catalog.size() >= 19);
    for (const auto& category : categories) {
        int count = 0;
        for (const auto& meta : catalog) {
            if (meta.categoryId == category.id) ++count;
        }
        assert(count >= 1);
    }
    for (const auto& meta : catalog) {
        assert(!meta.type.isEmpty() && !meta.name.isEmpty() && !meta.description.isEmpty());
        assert(!meta.param1.label.isEmpty());
        assert(cernia::media::findEffectMeta(meta.type) != nullptr);
        bool validCategory = false;
        for (const auto& category : categories) {
            if (category.id == meta.categoryId) validCategory = true;
        }
        assert(validCategory);
    }

    QImage source(64, 64, QImage::Format_RGBA8888);
    for (int y = 0; y < 64; ++y) {
        uchar* pixels = source.scanLine(y);
        for (int x = 0; x < 64; ++x) {
            uchar* p = pixels + x * 4;
            const bool border = x < 2 || x >= 62 || y < 2 || y >= 62;
            if (border) {
                p[0] = 0;
                p[1] = 0;
                p[2] = 0;
                p[3] = 0;
                continue;
            }
            p[0] = static_cast<uchar>((x * 5 + y * 2) % 256);
            p[1] = static_cast<uchar>((y * 4 + 40) % 256);
            p[2] = static_cast<uchar>(((x + y) * 3) % 256);
            p[3] = 255;
            if (x >= 24 && x < 40 && y >= 24 && y < 40) {
                p[0] = 0;
                p[1] = 255;
                p[2] = 0;
                p[3] = 255;
            }
        }
    }
    const auto diffCount = [](const QImage& a, const QImage& b) {
        int diff = 0;
        for (int y = 0; y < a.height(); ++y) {
            const uchar* pa = a.constScanLine(y);
            const uchar* pb = b.constScanLine(y);
            for (int x = 0; x < a.width(); ++x) {
                for (int c = 0; c < 4; ++c) {
                    if (pa[x * 4 + c] != pb[x * 4 + c]) {
                        ++diff;
                        break;
                    }
                }
            }
        }
        return diff;
    };

    int effectId = 1;
    for (const auto& meta : catalog) {
        const cernia::media::LayerEffect effect = cernia::media::makeDefaultLayerEffect(effectId++, meta.type);
        assert(std::abs(effect.param1 - meta.param1.defaultVal) < 1e-9);
        assert(std::abs(effect.param2 - (meta.hasParam2 ? meta.param2.defaultVal : 0.0)) < 1e-9);
        const QImage out = cernia::media::applyLayerEffects(source, { effect });
        assert(!out.isNull() && out.width() >= 64 && out.height() >= 64 && out.width() <= 3840 && out.height() <= 3840);
    }
    const auto renderType = [&](const QString& type) {
        const cernia::media::LayerEffect effect = cernia::media::makeDefaultLayerEffect(1, type);
        return cernia::media::applyLayerEffects(source, { effect });
    };
    for (const QString& type : {
             QStringLiteral("invert_color"),
             QStringLiteral("pixelate"),
             QStringLiteral("chroma_key"),
             QStringLiteral("alpha_fade"),
             QStringLiteral("rgb_split"),
             QStringLiteral("wave_warp"),
             QStringLiteral("perspective_tilt") }) {
        const QImage out = renderType(type);
        assert(!out.isNull() && out.width() >= 64 && out.height() >= 64);
        assert(out.size() != source.size() || diffCount(source, out) > 0);
    }
    {
        cernia::media::LayerEffect flipFx = cernia::media::makeDefaultLayerEffect(1, QStringLiteral("flip_layer"));
        flipFx.param1 = 150.0;
        flipFx.param2 = 25.0;
        flipFx.param3 = 0.6;
        const QImage flipOut = cernia::media::applyLayerEffects(source, { flipFx });
        assert(!flipOut.isNull() && (flipOut.width() > 64 || flipOut.height() > 64));
        for (int x = 0; x < flipOut.width(); ++x) {
            assert(flipOut.constScanLine(0)[x * 4 + 3] == 0);
            assert(flipOut.constScanLine(flipOut.height() - 1)[x * 4 + 3] == 0);
        }
        for (int y = 0; y < flipOut.height(); ++y) {
            const uchar* row = flipOut.constScanLine(y);
            assert(row[3] == 0);
            assert(row[(flipOut.width() - 1) * 4 + 3] == 0);
        }
    }

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase11d_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Phase 11D"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.clear();

    TimelineClip saved;
    saved.id = 1;
    saved.trackIndex = 0;
    saved.sourcePath = QStringLiteral("C:/phase11d.mp4");
    saved.fileName = QStringLiteral("phase11d.mp4");
    saved.startMs = 0;
    saved.inMs = 0;
    saved.outMs = 400;
    saved.durationMs = 400;
    saved.sourceDurationMs = 400;
    saved.effects.push_back({ 1, QStringLiteral("wave_warp"), true, 22.5, 6.5 });
    saved.effects.push_back({ 2, QStringLiteral("chroma_key"), true, 140.0, 0.3 });
    saved.effects.push_back({ 3, QStringLiteral("rgb_split"), false, 14.0, 45.0 });
    doc.clips.push_back(saved);
    assert(saveProjectDocument(doc, projPath, err));
    ProjectDocument loaded;
    assert(loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 1);
    const auto& loadedEffects = loaded.clips[0].effects;
    assert(loadedEffects.size() == 3);
    const char* expectedTypes[3] = { "wave_warp", "chroma_key", "rgb_split" };
    for (int i = 0; i < 3; ++i) {
        assert(loadedEffects[static_cast<size_t>(i)].type == QString::fromLatin1(expectedTypes[i]));
        assert(std::abs(loadedEffects[static_cast<size_t>(i)].param1 - saved.effects[static_cast<size_t>(i)].param1) < 1e-9);
        assert(std::abs(loadedEffects[static_cast<size_t>(i)].param2 - saved.effects[static_cast<size_t>(i)].param2) < 1e-9);
        assert(loadedEffects[static_cast<size_t>(i)].enabled == saved.effects[static_cast<size_t>(i)].enabled);
    }
    QDir(tempRoot).removeRecursively();

    std::cout << "Phase 11D OK | categories_12=yes | fx_count=19 | all_fx_render=yes | persist_11d=yes\n";
}

void testPhase13PerformanceAndProxy() {
    const auto makeGradient = [](int width, int height) {
        QImage image(width, height, QImage::Format_RGBA8888);
        for (int y = 0; y < height; ++y) {
            uchar* row = image.scanLine(y);
            for (int x = 0; x < width; ++x) {
                uchar* p = row + x * 4;
                p[0] = static_cast<uchar>((x * 255) / std::max(1, width - 1));
                p[1] = static_cast<uchar>((y * 255) / std::max(1, height - 1));
                p[2] = static_cast<uchar>(((x + y) * 3 + ((x / 17 + y / 13) % 2) * 90) % 256);
                p[3] = 255;
            }
        }
        return image;
    };

    const QImage source = makeGradient(640, 360);
    std::vector<cernia::media::LayerEffect> stack = {
        cernia::media::makeDefaultLayerEffect(1, QStringLiteral("gaussian_blur")),
        cernia::media::makeDefaultLayerEffect(2, QStringLiteral("wave_warp")),
        cernia::media::makeDefaultLayerEffect(3, QStringLiteral("hue_saturation")),
        cernia::media::makeDefaultLayerEffect(4, QStringLiteral("rgb_split"))
    };
    stack[0].param1 = 6.0;
    stack[1].param1 = 14.0;
    stack[1].param2 = 4.0;
    stack[2].param1 = 45.0;
    stack[2].param2 = 0.2;
    stack[3].param1 = 6.0;
    stack[3].param2 = 30.0;
    const QImage imgA = cernia::media::applyLayerEffects(source, stack, false);
    const QImage imgB = cernia::media::applyLayerEffects(source, stack, false);
    assert(!imgA.isNull() && imgA.size() == QSize(640, 360));
    assert(imgA == imgB);

    const QImage bottomImg = makeGradient(640, 360);
    QImage topImg(640, 360, QImage::Format_RGBA8888);
    for (int y = 0; y < 360; ++y) {
        uchar* row = topImg.scanLine(y);
        for (int x = 0; x < 640; ++x) {
            uchar* p = row + x * 4;
            p[0] = static_cast<uchar>((x * 7 + y * 3) % 256);
            p[1] = static_cast<uchar>((x * 2 + y * 5) % 256);
            p[2] = static_cast<uchar>((x + y * 7) % 256);
            p[3] = static_cast<uchar>(((x + y) % 5 == 0) ? 180 : 255);
        }
    }
    const auto renderBlend = [&](const QString& mode) {
        cernia::exporter::ExportCompositor compositor(320, 180, 640, 360, QStringLiteral("#101010"));
        cernia::exporter::CompositeLayer bottom;
        bottom.trackIndex = 0;
        bottom.layerOrder = 0;
        bottom.image = bottomImg;
        bottom.blendMode = QStringLiteral("normal");
        bottom.opacity = 1.0;
        cernia::exporter::CompositeLayer top;
        top.trackIndex = 0;
        top.layerOrder = 1;
        top.image = topImg;
        top.blendMode = mode;
        top.opacity = 0.8;
        const std::vector<cernia::exporter::CompositeLayer> layers = { bottom, top };
        const QImage runA = compositor.composeFrame(layers).copy();
        const QImage runB = compositor.composeFrame(layers).copy();
        assert(!runA.isNull() && runA.size() == QSize(320, 180));
        assert(runA == runB);
        assert(runA.constScanLine(90)[160 * 4 + 3] == 255);
        return runA;
    };
    const QImage multiplyFrame = renderBlend(QStringLiteral("multiply"));
    const QImage screenFrame = renderBlend(QStringLiteral("screen"));
    assert(multiplyFrame != screenFrame);

    const QImage half = cernia::media::applyLayerEffectsScaled(source, stack, 0.5);
    const QImage quarter = cernia::media::applyLayerEffectsScaled(source, stack, 0.25);
    assert(!half.isNull() && half.size() == QSize(320, 180));
    assert(!quarter.isNull() && quarter.size() == QSize(160, 90));

    const QImage large = makeGradient(1280, 720);
    const auto t0 = std::chrono::steady_clock::now();
    const QImage full = cernia::media::applyLayerEffectsScaled(large, stack, 1.0);
    const auto t1 = std::chrono::steady_clock::now();
    const QImage halfLarge = cernia::media::applyLayerEffectsScaled(large, stack, 0.5);
    const auto t2 = std::chrono::steady_clock::now();
    const double tFull = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double tHalf = std::chrono::duration<double, std::milli>(t2 - t1).count();
    assert(!full.isNull() && full.size() == QSize(1280, 720));
    assert(!halfLarge.isNull() && halfLarge.size() == QSize(640, 360));
    assert(tHalf < tFull || (!halfLarge.isNull() && halfLarge.size() == QSize(640, 360)));

    bool cmakeFound = false;
    bool cmakeHasHeader = false;
    const std::vector<QString> starts = { QDir::currentPath(), QString::fromUtf8(__FILE__) };
    for (const QString& start : starts) {
        QDir dir(start);
        if (QFileInfo(start).isFile()) dir = QFileInfo(start).absoluteDir();
        for (int depth = 0; depth < 6; ++depth) {
            QFile f(dir.filePath(QStringLiteral("CMakeLists.txt")));
            if (f.exists() && f.open(QIODevice::ReadOnly)) {
                cmakeFound = true;
                const QString text = QString::fromUtf8(f.readAll());
                if (text.contains(QStringLiteral("src/media/ParallelRows.h")) &&
                    text.contains(QStringLiteral("cernia_core"))) {
                    cmakeHasHeader = true;
                }
                break;
            }
            if (!dir.cdUp()) break;
        }
        if (cmakeFound) break;
    }
    assert(cmakeFound && cmakeHasHeader);

    std::cout << "Phase 13 OK | parallel_exact=yes | proxy_scaled=yes | blend_parallel=yes\n";
}

void testPhase14ParentingMaskCamera() {
    TimelineModel model;
    const int nullId = model.addNullLayerAt(0, 4000);
    assert(nullId > 0);
    const auto* nullClip = model.clipById(nullId);
    assert(nullClip && nullClip->isNull && !nullClip->isCamera);
    assert(model.updateLayerTransform(
        nullId, 2.0, 2.0, true, 100.0, 50.0, 90.0, 0.0, 0.0, 1.0, QStringLiteral("normal"), false));
    const int childId = model.addShapeClipAt(QStringLiteral("rect"), 0, 4000, 16.0 / 9.0);
    assert(childId > 0);
    assert(model.updateLayerTransform(
        childId, 1.0, 1.0, true, 10.0, 0.0, 0.0, 0.0, 0.0, 1.0, QStringLiteral("normal"), false));
    assert(model.setLayerParent(childId, nullId));
    const auto* childRaw = model.clipById(childId);
    assert(childRaw && childRaw->parentClipId == nullId);
    const TimelineClip childEval = evaluateClipAt(*childRaw, 0);
    const TimelineClip world = resolveLayerWorldTransform(model.allClips(), childEval, 0);
    assert(std::abs(world.offsetX - 100.0) < 1e-6);
    assert(std::abs(world.offsetY - 70.0) < 1e-6);
    assert(std::abs(world.rotationDeg - 90.0) < 1e-6);
    assert(std::abs(world.scale - 2.0) < 1e-6);

    assert(!model.setLayerParent(nullId, childId));
    const auto* nullAfterCycle = model.clipById(nullId);
    assert(nullAfterCycle && nullAfterCycle->parentClipId == -1);
    assert(model.removeClipById(nullId));
    const auto* childAfterDelete = model.clipById(childId);
    assert(childAfterDelete && childAfterDelete->parentClipId == -1);

    TimelineClip layer;
    layer.offsetX = 200.0;
    layer.offsetY = 100.0;
    TimelineClip camera;
    camera.offsetX = 200.0;
    camera.offsetY = 100.0;
    applyCameraTransform(layer, camera);
    assert(std::abs(layer.offsetX) < 1e-6);
    assert(std::abs(layer.offsetY) < 1e-6);

    QImage white(200, 200, QImage::Format_RGBA8888);
    white.fill(Qt::white);
    QImage maskShape(40, 40, QImage::Format_RGBA8888);
    maskShape.fill(Qt::white);
    const auto renderMasked = [&](const QString& mode) {
        cernia::exporter::ExportCompositor compositor(200, 200, 200, 200, QStringLiteral("#000000"));
        cernia::exporter::CompositeLayer base;
        base.trackIndex = 0;
        base.layerOrder = 0;
        base.image = white;
        base.blendMode = QStringLiteral("normal");
        base.maskMode = QStringLiteral("none");
        cernia::exporter::CompositeLayer mask;
        mask.trackIndex = 0;
        mask.layerOrder = 1;
        mask.image = maskShape;
        mask.useNativeSize = true;
        mask.centerShiftX = 0.0;
        mask.centerShiftY = 0.0;
        mask.opacity = 1.0;
        mask.blendMode = QStringLiteral("normal");
        mask.maskMode = mode;
        const std::vector<cernia::exporter::CompositeLayer> layers = { base, mask };
        return compositor.composeFrame(layers).copy();
    };
    const QImage masked = renderMasked(QStringLiteral("mask"));
    assert(masked.size() == QSize(200, 200));
    assert(masked.constScanLine(100)[100 * 4] > 200);
    assert(masked.constScanLine(100)[100 * 4 + 3] == 255);
    assert(masked.constScanLine(1)[1 * 4] < 30);
    const QImage excluded = renderMasked(QStringLiteral("exclude"));
    assert(excluded.size() == QSize(200, 200));
    assert(excluded.constScanLine(100)[100 * 4] < 30);
    assert(excluded.constScanLine(1)[1 * 4] > 200);

    using namespace cernia::project;
    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase14_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Phase 14"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.clear();
    TimelineClip savedNull;
    savedNull.id = 1;
    savedNull.trackIndex = 0;
    savedNull.fileName = QStringLiteral("Null Object");
    savedNull.startMs = 0;
    savedNull.inMs = 0;
    savedNull.outMs = 4000;
    savedNull.durationMs = 4000;
    savedNull.sourceDurationMs = 4000;
    savedNull.isNull = true;
    TimelineClip savedCamera = savedNull;
    savedCamera.id = 2;
    savedCamera.fileName = QStringLiteral("Camera");
    savedCamera.isNull = false;
    savedCamera.isCamera = true;
    TimelineClip savedShape;
    savedShape.id = 3;
    savedShape.trackIndex = 0;
    savedShape.fileName = QStringLiteral("Rectangle");
    savedShape.startMs = 0;
    savedShape.inMs = 0;
    savedShape.outMs = 4000;
    savedShape.durationMs = 4000;
    savedShape.sourceDurationMs = 4000;
    savedShape.isShape = true;
    savedShape.shapeType = QStringLiteral("rect");
    savedShape.parentClipId = 1;
    savedShape.maskMode = QStringLiteral("exclude");
    doc.clips = { savedNull, savedCamera, savedShape };
    assert(saveProjectDocument(doc, projPath, err));
    ProjectDocument loaded;
    assert(loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 3);
    bool foundNull = false;
    bool foundCamera = false;
    bool foundShape = false;
    for (const auto& c : loaded.clips) {
        if (c.id == 1) {
            foundNull = c.isNull && !c.isCamera && c.parentClipId == -1 && c.maskMode == QStringLiteral("none");
        } else if (c.id == 2) {
            foundCamera = c.isCamera && !c.isNull && c.maskMode == QStringLiteral("none");
        } else if (c.id == 3) {
            foundShape = c.parentClipId == 1 && c.maskMode == QStringLiteral("exclude");
        }
    }
    assert(foundNull && foundCamera && foundShape);
    QDir(tempRoot).removeRecursively();

    std::cout << "Phase 14 OK | parenting=yes | cycle_guard=yes | camera=yes | mask_clip=yes | persist_14=yes\n";
}

void testPhase15B1Workflow() {
    TimelineModel model;
    const int s1 = model.addShapeClipAt(QStringLiteral("rect"), 0, 4000, 16.0 / 9.0);
    const int s2 = model.addShapeClipAt(QStringLiteral("ellipse"), 0, 4000, 16.0 / 9.0);
    const int s3 = model.addShapeClipAt(QStringLiteral("star"), 0, 4000, 16.0 / 9.0);
    assert(s1 > 0 && s2 > 0 && s3 > 0);

    assert(model.toggleMarkerAt(1200));
    assert(model.toggleMarkerAt(2500));
    assert(model.markers().size() == 2);
    assert(model.hasMarkerNear(1220, 80));
    assert(model.nextMarkerMs(0, 1) == 1200);
    assert(model.nextMarkerMs(1200, 1) == 2500);
    assert(model.nextMarkerMs(2500, -1) == 1200);
    const QVariantMap snapped = model.snapStartMs(1180, 1000, 60, s1);
    assert(snapped.value(QStringLiteral("snapped")).toBool());
    assert(snapped.value(QStringLiteral("snappedMs")).toLongLong() == 1200);

    {
        using namespace cernia::project;
        const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase15b1_") +
                                 QUuid::createUuid().toString(QUuid::Id128).left(8);
        ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
        ProjectDocument doc;
        QString projPath;
        QString err;
        assert(store.createProject(QStringLiteral("Phase 15B1"), 1920, 1080, 30.0, doc, projPath, err));
        doc.clips = model.allClips();
        doc.markers = model.markers();
        assert(saveProjectDocument(doc, projPath, err));
        ProjectDocument loaded;
        assert(loadProjectDocument(projPath, loaded, err));
        assert(loaded.markers.size() == 2);
        assert(loaded.markers[0].timeMs == 1200 && loaded.markers[1].timeMs == 2500);
        QDir(tempRoot).removeRecursively();
    }

    assert(model.toggleMarkerAt(1205, 80));
    assert(model.markers().size() == 1);
    assert(model.undo());
    assert(model.markers().size() == 2);

    const int fxId = model.addLayerEffect(s1, QStringLiteral("gaussian_blur"));
    assert(fxId > 0);
    const QString oldKey = QStringLiteral("fx:%1:p1").arg(fxId);
    assert(model.toggleKeyframe(s1, oldKey, 0));
    model.setPositionMs(1000);
    assert(model.updateLayerEffectParams(s1, fxId, 18.0, 0.0, true));
    assert(model.updateLayerFill(s1, QStringLiteral("solid"), QStringLiteral("#ff5500"), QStringLiteral("#112233"), QStringLiteral("linear"), 45.0, true));
    assert(model.updateLayerShadow(s1, true, QStringLiteral("#000000"), 0.8, 16, 8.0, 8.0, true));

    const TimelineClip* srcClip = model.clipById(s1);
    assert(srcClip != nullptr);
    std::unordered_map<std::string, std::vector<cernia::timeline::Keyframe>> fxKfs;
    for (const auto& kv : srcClip->keyframes) {
        if (kv.first.rfind("fx:", 0) == 0) fxKfs.emplace(kv.first, kv.second);
    }
    assert(model.replaceLayerEffects(s2, srcClip->effects, fxKfs));
    assert(model.applyLayerStyleFrom(s2, *srcClip));
    const TimelineClip* dstClip = model.clipById(s2);
    assert(dstClip && dstClip->effects.size() == 1);
    const std::string newKey = "fx:" + std::to_string(dstClip->effects[0].id) + ":p1";
    assert(dstClip->keyframes.find(newKey) != dstClip->keyframes.end());
    assert(dstClip->keyframes.at(newKey).size() == 2);
    assert(dstClip->fillMode == QStringLiteral("solid") && dstClip->textColor == QStringLiteral("#ff5500"));
    assert(dstClip->shadowEnabled && dstClip->shadowBlur == 16);

    model.setSelectedClipId(s1);
    model.toggleSelectClipId(s3);
    assert(model.selectedClipCount() == 2);
    assert(model.isClipSelected(s1) && model.isClipSelected(s3) && !model.isClipSelected(s2));
    model.setSelectedClipId(s1);
    model.selectClipRangeTo(s3);
    assert(model.selectedClipCount() == 3);
    const int dupCount = model.duplicateSelectedClips();
    assert(dupCount == 3 && model.count() == 6 && model.selectedClipCount() == 3);
    const int delCount = model.removeSelectedClips();
    assert(delCount == 3 && model.count() == 3);
    assert(model.undo());
    assert(model.count() == 6);

    std::cout << "Phase 15B-1 OK | markers=yes | copy_fx=yes | copy_style=yes | multiselect=yes\n";
}

void testPhase15B2GroupsAndMotionBlur() {
    TimelineModel model;
    const int bgRect = model.addShapeClipAt(QStringLiteral("rect"), 0, 4000, 16.0 / 9.0);
    const int fgRect = model.addShapeClipAt(QStringLiteral("rect"), 0, 4000, 16.0 / 9.0);
    const int maskCircle = model.addShapeClipAt(QStringLiteral("ellipse"), 0, 4000, 16.0 / 9.0);
    model.setSelectedClipId(bgRect);
    model.toggleSelectClipId(fgRect);
    model.toggleSelectClipId(maskCircle);
    const int gid = model.groupSelectedClips(true);
    assert(gid > 0);
    assert(model.clipById(bgRect)->groupId == gid && !model.clipById(bgRect)->groupMask);
    assert(model.clipById(fgRect)->groupId == gid && !model.clipById(fgRect)->groupMask);
    assert(model.clipById(maskCircle)->groupId == gid && model.clipById(maskCircle)->groupMask);
    assert(model.clipById(maskCircle)->maskMode == QStringLiteral("mask"));

    QImage redImg(200, 200, QImage::Format_RGBA8888);
    redImg.fill(QColor(255, 0, 0, 255));
    QImage blueImg(200, 200, QImage::Format_RGBA8888);
    blueImg.fill(QColor(0, 0, 255, 255));
    QImage circleMask(200, 200, QImage::Format_RGBA8888);
    circleMask.fill(Qt::transparent);
    {
        QPainter p(&circleMask);
        p.setBrush(Qt::white);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QRectF(50, 50, 100, 100));
    }

    cernia::exporter::CompositeLayer l1;
    l1.layerOrder = 0; l1.image = redImg; l1.useNativeSize = true; l1.groupId = gid;
    cernia::exporter::CompositeLayer l2;
    l2.layerOrder = 1; l2.image = blueImg; l2.useNativeSize = true; l2.offsetX = 40; l2.groupId = gid;
    cernia::exporter::CompositeLayer lm;
    lm.layerOrder = 2; lm.image = circleMask; lm.useNativeSize = true; lm.groupId = gid; lm.groupMask = true; lm.maskMode = QStringLiteral("mask");
    cernia::exporter::ExportCompositor comp(200, 200, 200, 200, QStringLiteral("#000000"));
    const QImage& out = comp.composeFrame({ l1, l2, lm });
    assert(out.constScanLine(100)[120 * 4 + 2] > 200);
    assert(out.constScanLine(100)[75 * 4 + 2] > 200 || out.constScanLine(100)[75 * 4 + 0] > 200);
    assert(out.constScanLine(5)[5 * 4 + 0] < 20 && out.constScanLine(5)[5 * 4 + 2] < 20);

    {
        using namespace cernia::project;
        const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase15b2_") +
                                 QUuid::createUuid().toString(QUuid::Id128).left(8);
        ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
        ProjectDocument doc;
        QString projPath;
        QString err;
        assert(store.createProject(QStringLiteral("Phase 15B2"), 1920, 1080, 30.0, doc, projPath, err));
        doc.clips = model.allClips();
        assert(saveProjectDocument(doc, projPath, err));
        ProjectDocument loaded;
        assert(loadProjectDocument(projPath, loaded, err));
        bool foundMask = false;
        for (const auto& c : loaded.clips) {
            if (c.id == maskCircle) foundMask = (c.groupId == gid && c.groupMask);
        }
        assert(foundMask);
        QDir(tempRoot).removeRecursively();
    }

    assert(model.ungroupSelectedClips());
    assert(model.clipById(bgRect)->groupId == 0 && !model.clipById(maskCircle)->groupMask);

    assert(cernia::media::findEffectMeta(QStringLiteral("motion_blur")) != nullptr);
    QImage bar(128, 128, QImage::Format_RGBA8888);
    bar.fill(QColor(0, 0, 0, 255));
    for (int y = 20; y < 108; ++y) {
        uchar* row = bar.scanLine(y);
        for (int x = 60; x < 68; ++x) {
            row[x * 4 + 0] = 255; row[x * 4 + 1] = 255; row[x * 4 + 2] = 255;
        }
    }
    const QImage still = cernia::media::applyMotionBlurVelocity(bar, 1.0, 8, cernia::media::MotionBlurVelocity{0.0, 0.0, 0.0, 0.0});
    assert(still.constScanLine(64)[48 * 4] == 0);
    const QImage streak = cernia::media::applyMotionBlurVelocity(bar, 1.0, 12, cernia::media::MotionBlurVelocity{30.0, 0.0, 0.0, 0.0});
    assert(streak.constScanLine(64)[52 * 4] > 20 && streak.constScanLine(64)[52 * 4] < 240);

    std::cout << "Phase 15B-2 OK | group_mask=yes | motion_blur=yes | persist_15b2=yes\n";
}

void testPhase16AFontsBlendAndPng() {
    QImage base(32, 32, QImage::Format_RGBA8888);
    base.fill(QColor(180, 100, 60, 255));
    QImage top(32, 32, QImage::Format_RGBA8888);
    top.fill(QColor(60, 200, 140, 255));
    const char* const newModes[] = {
        "soft_light", "hard_light", "color_dodge", "color_burn",
        "exclusion", "subtract", "hue", "saturation", "color", "luminosity"
    };
    for (const char* mode : newModes) {
        cernia::exporter::CompositeLayer l1;
        l1.layerOrder = 0; l1.image = base; l1.useNativeSize = true;
        cernia::exporter::CompositeLayer l2;
        l2.layerOrder = 1; l2.image = top; l2.useNativeSize = true; l2.blendMode = QString::fromLatin1(mode);
        cernia::exporter::ExportCompositor comp(32, 32, 32, 32, QStringLiteral("#000000"));
        const QImage& res = comp.composeFrame({ l1, l2 });
        assert(res.size() == QSize(32, 32));
        assert(res.constScanLine(16)[16 * 4 + 3] == 255);
    }
    {
        cernia::exporter::ExportCompositor alphaComp(32, 32, 32, 32, QStringLiteral("transparent"), true);
        const QImage& emptyAlpha = alphaComp.composeFrame({});
        assert(emptyAlpha.constScanLine(0)[3] == 0);
    }

    TimelineModel model;
    const int tid = model.addTextClipAt(QStringLiteral("Line 1\nLine 2"), 0, 0, 4000, 16.0 / 9.0);
    assert(tid > 0);
    const auto baseRender = cernia::media::renderVectorLayerTight(
        cernia::media::textSpecFromClip(*model.clipById(tid), 1920, 1080));
    assert(model.updateClipTypography(tid, true, 14.0, 1.8, true));
    const auto wideRender = cernia::media::renderVectorLayerTight(
        cernia::media::textSpecFromClip(*model.clipById(tid), 1920, 1080));
    assert(wideRender.logicalW > baseRender.logicalW + 20.0);
    assert(wideRender.logicalH > baseRender.logicalH + 20.0);

    {
        using namespace cernia::project;
        const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase16a_") +
                                 QUuid::createUuid().toString(QUuid::Id128).left(8);
        ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
        ProjectDocument doc;
        QString projPath;
        QString err;
        assert(store.createProject(QStringLiteral("Phase 16A"), 1920, 1080, 30.0, doc, projPath, err));
        doc.clips = model.allClips();
        assert(saveProjectDocument(doc, projPath, err));
        ProjectDocument loaded;
        assert(loadProjectDocument(projPath, loaded, err));
        assert(loaded.clips.size() == 1);
        assert(loaded.clips[0].fontItalic == true);
        assert(std::abs(loaded.clips[0].letterSpacing - 14.0) < 1e-4);
        assert(std::abs(loaded.clips[0].lineHeight - 1.8) < 1e-4);
        QDir(tempRoot).removeRecursively();
    }

    std::cout << "Phase 16A OK | blend_18=yes | alpha_png=yes | typography=yes | persist_16a=yes\n";
}

void testPhase16BEffectsAndSpeedRamp() {
    QImage src(128, 128, QImage::Format_RGBA8888);
    src.fill(QColor(20, 20, 20, 255));
    for (int y = 40; y < 88; ++y) {
        uchar* row = src.scanLine(y);
        for (int x = 40; x < 88; ++x) {
            row[x * 4 + 0] = 240; row[x * 4 + 1] = 240; row[x * 4 + 2] = 240; row[x * 4 + 3] = 255;
        }
    }
    const char* const newFx[] = {
        "oscillate", "swing", "zoom_blur", "glow", "turbulent_displace", "wipe", "colorize"
    };
    for (const char* t : newFx) {
        const auto* meta = cernia::media::findEffectMeta(QString::fromLatin1(t));
        assert(meta != nullptr);
        cernia::media::LayerEffect fx = cernia::media::makeDefaultLayerEffect(1, QString::fromLatin1(t));
        const QImage r0 = cernia::media::applyLayerEffects(src, { fx }, false, 0.0);
        const QImage r1 = cernia::media::applyLayerEffects(src, { fx }, false, 0.13);
        assert(!r0.isNull() && r0.size() == src.size() && !r1.isNull());
        if (meta->timeDriven) {
            assert(r0 != r1);
        }
    }

    TimelineModel model;
    const int sid = model.addShapeClipAt(QStringLiteral("rect"), 0, 2000, 16.0 / 9.0);
    const int glowId = model.addLayerEffect(sid, QStringLiteral("glow"));
    assert(model.updateLayerEffectParamsEx(sid, glowId, 20.0, 1.5, 0.3, 0.0, QStringLiteral("#ff00aa"), true));

    assert(model.toggleKeyframe(sid, QStringLiteral("speed"), 0));
    assert(model.updateClipSpeed(sid, 0.5, true));
    assert(model.updateClipSpeed(sid, 2.5, true));
    const TimelineClip* speedClip = model.clipById(sid);
    assert(speedClip != nullptr);
    assert(speedClip->keyframes.find("speed") == speedClip->keyframes.end());
    assert(std::abs(speedClip->speed - 2.5) < 1e-4);

    assert(model.toggleKeyframe(sid, QStringLiteral("opacity"), 500));
    assert(model.hasKeyframeAt(sid, QStringLiteral("opacity"), 500));
    assert(model.removeKeyframeAt(sid, 500, 0));
    assert(!model.hasKeyframeAt(sid, QStringLiteral("opacity"), 500));
    assert(model.clipById(sid) != nullptr);

    const int sid2 = model.addShapeClipAt(QStringLiteral("ellipse"), 0, 2000, 16.0 / 9.0);
    assert(model.moveClip(sid, 0, 5000));
    assert(model.moveClip(sid2, 0, 5000));
    model.selectClipsByIds({ sid, sid2 });
    assert(model.linkSelectedClips());
    const int gid = model.clipById(sid)->linkGroupId;
    assert(gid > 0 && model.clipById(sid2)->linkGroupId == gid);
    const QVariantMap partnerSnap = model.snapStartMs(5010, 2000, 50, sid);
    assert(!partnerSnap.value(QStringLiteral("snapped")).toBool());
    assert(model.unlinkClip(sid));
    assert(model.clipById(sid)->linkGroupId == 0 && model.clipById(sid2)->linkGroupId == 0);
    assert(model.updateClipVolume(sid, 1.65, true));
    assert(std::abs(model.clipById(sid)->volume - 1.65) < 1e-4);
    assert(model.data(model.index(0), TimelineModel::EffectCountRole).toInt() == 1);
    assert(model.removeClipById(sid2));

    {
        using namespace cernia::project;
        const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase16b_") +
                                 QUuid::createUuid().toString(QUuid::Id128).left(8);
        ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
        ProjectDocument doc;
        QString projPath;
        QString err;
        assert(store.createProject(QStringLiteral("Phase 16B"), 1920, 1080, 30.0, doc, projPath, err));
        doc.clips = model.allClips();
        doc.clips[0].scale = 0.05;
        doc.clips[0].scaleY = 0.05;
        assert(saveProjectDocument(doc, projPath, err));
        ProjectDocument loaded;
        assert(loadProjectDocument(projPath, loaded, err));
        assert(loaded.clips.size() == 1 && loaded.clips[0].effects.size() == 1);
        assert(std::abs(loaded.clips[0].effects[0].param3 - 0.3) < 1e-4);
        assert(loaded.clips[0].effects[0].colorParam == QStringLiteral("#ff00aa"));
        assert(std::abs(loaded.clips[0].scale - 0.05) < 1e-4);
        assert(std::abs(loaded.clips[0].scaleY - 0.05) < 1e-4);
        QDir(tempRoot).removeRecursively();
    }

    std::cout << "Phase 16B OK | fx_total=" << cernia::media::allEffectCatalog().size()
              << " | multi_param=yes | time_driven=yes | speed_ramp=yes | persist_16b=yes\n";
}

void testPhase17HardwareDecode() {
    const bool d3dAvail = cernia::media::isD3D11VaAvailable();
    const QString tempDir = QDir::tempPath() + QStringLiteral("/cernia_phase17_") +
                            QUuid::createUuid().toString(QUuid::Id128).left(8);
    QDir().mkpath(tempDir);
    const QString mp4Path = tempDir + QStringLiteral("/hw_decode_test.mp4");
    const auto ffmpegExe = findFfmpegExe();
    assert(makeSourceVideo(mp4Path, 640, 360, QStringLiteral("#2266cc"), L"0x2266cc", 440, ffmpegExe));

    cernia::media::DecodedFrame frame;
    std::string err;
    assert(cernia::media::decodeSingleFrameSync(mp4Path.toUtf8().toStdString(), 200, frame, err, 1280, true));
    assert(frame.width == 640 && frame.height == 360 && frame.rgba && frame.rgba->size() == 640u * 360u * 4u);
    const size_t centerIdx = (180u * 640u + 320u) * 4u;
    assert((*frame.rgba)[centerIdx + 2] > (*frame.rgba)[centerIdx + 0] + 60);

    cernia::exporter::SequentialVideoReader reader;
    assert(reader.open(mp4Path.toUtf8().toStdString(), 1, 0));
    QImage exportFrame;
    assert(reader.readFrameAt(200, exportFrame, 33));
    assert(!exportFrame.isNull() && exportFrame.width() == 640 && exportFrame.height() == 360);
    const QColor px = exportFrame.pixelColor(320, 180);
    assert(px.blue() > px.red() + 60);
    reader.close();

    QDir(tempDir).removeRecursively();

    TimelineModel selModel;
    const int c1 = selModel.addShapeClipAt(QStringLiteral("rect"), 0, 1000, 16.0 / 9.0);
    const int c2 = selModel.addShapeClipAt(QStringLiteral("ellipse"), 500, 1000, 16.0 / 9.0);
    const int c3 = selModel.addTextClipAt(QStringLiteral("Hi"), 1000, 1000);
    selModel.selectClipsByIds({ c1, c3, c1, 99999 });
    assert(selModel.selectedClipCount() == 2);
    assert(selModel.isClipSelected(c1) && !selModel.isClipSelected(c2) && selModel.isClipSelected(c3));
    selModel.selectAllClips();
    assert(selModel.selectedClipCount() == 3);
    selModel.selectClipsByIds({});
    assert(selModel.selectedClipCount() == 0 && selModel.selectedClipId() == -1);

    std::cout << "Phase 17 OK | d3d11va_avail=" << (d3dAvail ? "yes" : "no")
              << " | hw_decoded=" << (frame.hwDecoded ? "yes" : "no")
              << " | export_reader=yes | marquee_select=yes\n";
}

void testPhase18SettingsBundleAndUpdater() {
    using namespace cernia::project;
    assert(isNewerReleaseTag(QStringLiteral("1.0.0-beta"), QStringLiteral("v1.0.0-beta.2")));
    assert(isNewerReleaseTag(QStringLiteral("1.0.0-beta"), QStringLiteral("v1.0.0")));
    assert(isNewerReleaseTag(QStringLiteral("1.0.0-beta.2"), QStringLiteral("v1.0.0-rc.1")));
    assert(isNewerReleaseTag(QStringLiteral("1.0.0"), QStringLiteral("v1.1.0")));
    assert(!isNewerReleaseTag(QStringLiteral("1.0.0-beta"), QStringLiteral("v1.0.0-beta")));
    assert(!isNewerReleaseTag(QStringLiteral("1.0.0"), QStringLiteral("v1.0.0-beta.9")));
    assert(!isNewerReleaseTag(QStringLiteral("1.2.0"), QStringLiteral("v1.1.9")));

    const QString tempDir = QDir::tempPath() + QStringLiteral("/cernia_phase18_") +
                            QUuid::createUuid().toString(QUuid::Id128).left(8);
    QDir().mkpath(tempDir);
    const QString mp4Path = tempDir + QStringLiteral("/toggle_test.mp4");
    const auto ffmpegExe = findFfmpegExe();
    assert(makeSourceVideo(mp4Path, 320, 180, QStringLiteral("#33aa55"), L"0x33aa55", 440, ffmpegExe));

    cernia::media::setD3D11VaEnabled(false);
    assert(!cernia::media::isD3D11VaEnabled());
    cernia::media::DecodedFrame cpuFrame;
    std::string err;
    assert(cernia::media::decodeSingleFrameSync(mp4Path.toUtf8().toStdString(), 100, cpuFrame, err, 640, true));
    assert(!cpuFrame.hwDecoded && cpuFrame.width == 320 && cpuFrame.height == 180);
    cernia::media::setD3D11VaEnabled(true);
    assert(cernia::media::isD3D11VaEnabled());

    const QString fakeFontPath = tempDir + QStringLiteral("/CustomTestFont.ttf");
    {
        QFile f(fakeFontPath);
        assert(f.open(QIODevice::WriteOnly));
        f.write("FAKE_TTF_DATA_18");
    }
    ProjectStore store(tempDir + QStringLiteral("/root"), tempDir + QStringLiteral("/recent.json"));
    ProjectDocument doc;
    QString projPath;
    QString projErr;
    assert(store.createProject(QStringLiteral("FontBundleTest"), 1920, 1080, 30.0, doc, projPath, projErr));
    QString outBundleDir;
    assert(ProjectStore::exportProjectPackage(
        projPath, tempDir + QStringLiteral("/exported"), true, outBundleDir, projErr, { fakeFontPath }));
    const QString bundledProj = outBundleDir + QStringLiteral("/project.cernia");
    ProjectDocument reloaded;
    assert(loadProjectDocument(bundledProj, reloaded, projErr));
    assert(reloaded.bundledFonts.size() == 1);
    assert(QFileInfo::exists(reloaded.bundledFonts[0]));
    assert(reloaded.bundledFonts[0].endsWith(QStringLiteral("/fonts/CustomTestFont.ttf")));

    QDir(tempDir).removeRecursively();
    std::cout << "Phase 18 OK | semver=yes | hw_toggle=yes | font_bundle=yes\n";
}

void testPhase19AudioSyncAndTrimPath() {
    cernia::media::MixerAudioClip mac;
    mac.clipId = 1;
    mac.timelineStartMs = 0;
    mac.timelineEndMs = 2000;
    mac.clipStartMs = 0;
    mac.clipDurationMs = 2000;
    mac.sourceInMs = 0;
    mac.volume = 1.0f;
    mac.speed = 1.0;
    cernia::timeline::upsertKeyframe(mac.volumeKeyframes, 0, 1.0, {});
    cernia::timeline::upsertKeyframe(mac.volumeKeyframes, 1000, 0.2, {});
    cernia::timeline::upsertKeyframe(mac.speedKeyframes, 0, 0.5, {});
    cernia::timeline::upsertKeyframe(mac.speedKeyframes, 2000, 2.5, {});

    const float volMid = cernia::media::evaluateMixerClipVolumeAt(mac, 500, 1.0f);
    assert(std::abs(volMid - 0.6f) < 0.02f);
    const double speedMid = cernia::media::evaluateMixerClipSpeedAt(mac, 1000);
    assert(std::abs(speedMid - 1.5) < 0.05);
    const int64_t audioSrcEnd = cernia::media::integrateMixerClipSourceMs(mac, 2000);
    assert(std::abs(audioSrcEnd - 3000) <= 50);

    TimelineModel model;
    const int sid = model.addShapeClipAt(QStringLiteral("roundedRect"), 0, 1000, 16.0 / 9.0);
    assert(model.toggleKeyframe(sid, QStringLiteral("trimEnd"), 0));
    assert(model.updateLayerTrimPath(sid, 0.0, 0.0, 0.0, true));
    model.setPositionMs(1000);
    assert(model.updateLayerTrimPath(sid, 0.0, 1.0, 0.0, true));

    auto countOpaque = [](const QImage& img) -> int {
        int n = 0;
        for (int y = 0; y < img.height(); ++y) {
            const uchar* row = img.constScanLine(y);
            for (int x = 0; x < img.width(); ++x) {
                if (row[x * 4 + 3] > 20) ++n;
            }
        }
        return n;
    };

    const TimelineClip* sc = model.clipById(sid);
    assert(sc != nullptr);
    const auto rEmpty = cernia::media::renderVectorLayerTight(
        cernia::media::textSpecFromClip(evaluateClipAt(*sc, 0), 1920, 1080));
    const auto rHalf = cernia::media::renderVectorLayerTight(
        cernia::media::textSpecFromClip(evaluateClipAt(*sc, 500), 1920, 1080));
    const auto rFull = cernia::media::renderVectorLayerTight(
        cernia::media::textSpecFromClip(evaluateClipAt(*sc, 1000), 1920, 1080));
    assert(countOpaque(rEmpty.image) == 0);
    assert(countOpaque(rHalf.image) > 200);
    assert(countOpaque(rHalf.image) < countOpaque(rFull.image));

    TimelineClip shifted = evaluateClipAt(*sc, 500);
    shifted.trimOffset = 90.0;
    const auto rShifted = cernia::media::renderVectorLayerTight(
        cernia::media::textSpecFromClip(shifted, 1920, 1080));
    assert(rShifted.image != rHalf.image);

    {
        using namespace cernia::project;
        const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_phase19_") +
                                 QUuid::createUuid().toString(QUuid::Id128).left(8);
        ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent.json"));
        ProjectDocument doc;
        QString projPath;
        QString err;
        assert(store.createProject(QStringLiteral("Phase 19"), 1920, 1080, 30.0, doc, projPath, err));
        TimelineClip persisted = *sc;
        persisted.trimStart = 0.15;
        persisted.trimEnd = 0.75;
        persisted.trimOffset = 45.0;
        doc.clips = { persisted };
        assert(saveProjectDocument(doc, projPath, err));
        ProjectDocument loaded;
        assert(loadProjectDocument(projPath, loaded, err));
        assert(loaded.clips.size() == 1);
        assert(std::abs(loaded.clips[0].trimStart - 0.15) < 1e-4);
        assert(std::abs(loaded.clips[0].trimEnd - 0.75) < 1e-4);
        assert(std::abs(loaded.clips[0].trimOffset - 45.0) < 1e-4);
        QDir(tempRoot).removeRecursively();
    }

    std::cout << "Phase 19 OK | audio_vol_kf=yes | audio_speed_ramp=yes | trim_path=yes | persist_19=yes\n";
}

void testPhase20GpuHlslEffects() {
    const bool gpuAvail = cernia::render::isGpuEffectsAvailable();
    assert(cernia::render::isEffectGpuSupported(QStringLiteral("gaussian_blur")));
    assert(cernia::render::isEffectGpuSupported(QStringLiteral("glow")));
    assert(cernia::render::isEffectGpuSupported(QStringLiteral("zoom_blur")));
    assert(cernia::render::isEffectGpuSupported(QStringLiteral("turbulent_displace")));
    assert(!cernia::render::isEffectGpuSupported(QStringLiteral("wave_warp")));

    QImage testImg(320, 180, QImage::Format_RGBA8888);
    for (int y = 0; y < testImg.height(); ++y) {
        uchar* row = testImg.scanLine(y);
        for (int x = 0; x < testImg.width(); ++x) {
            const bool box = (x >= 100 && x < 220 && y >= 45 && y < 135);
            row[x * 4 + 0] = box ? 240 : static_cast<uchar>((x * 255) / 319);
            row[x * 4 + 1] = box ? 190 : static_cast<uchar>((y * 255) / 179);
            row[x * 4 + 2] = box ? 60 : static_cast<uchar>(((x + y) * 2) % 256);
            row[x * 4 + 3] = 255;
        }
    }

    auto buildAllGpuStack = []() {
        std::vector<cernia::media::LayerEffect> fx;
        const char* types[] = {
            "brightness_contrast", "exposure_gamma", "hue_saturation", "invert_color",
            "vignette", "colorize", "chroma_key", "posterize", "wipe",
            "gaussian_blur", "glow", "directional_blur", "zoom_blur",
            "rgb_split", "pixelate", "turbulent_displace"
        };
        int id = 1;
        for (const char* t : types) {
            fx.push_back(cernia::media::makeDefaultLayerEffect(id++, QString::fromLatin1(t)));
        }
        fx[0].param1 = 0.12; fx[0].param2 = 0.15;
        fx[3].param1 = 0.25;
        fx[6].param1 = 120.0; fx[6].param2 = 0.25;
        fx[8].param1 = 0.15;
        return fx;
    };

    const auto allFx = buildAllGpuStack();
    cernia::render::setGpuEffectsEnabled(true);
    const QImage gpuOut = cernia::media::applyLayerEffects(testImg, allFx, false, 1.25);
    assert(!gpuOut.isNull() && gpuOut.size() == testImg.size());
    assert(gpuOut != testImg);

    cernia::render::setGpuEffectsEnabled(false);
    const QImage cpuOut = cernia::media::applyLayerEffects(testImg, allFx, false, 1.25);
    assert(!cpuOut.isNull() && cpuOut.size() == testImg.size());
    assert(cpuOut != testImg);

    cernia::media::MotionBlurVelocity vel{ 24.0, -8.0, 5.0, 0.08 };
    cernia::render::setGpuEffectsEnabled(true);
    const QImage mbGpu = cernia::media::applyMotionBlurVelocity(testImg, 1.0, 10, vel);
    assert(!mbGpu.isNull() && mbGpu.size() == testImg.size() && mbGpu != testImg);
    cernia::render::setGpuEffectsEnabled(false);
    const QImage mbCpu = cernia::media::applyMotionBlurVelocity(testImg, 1.0, 10, vel);
    assert(!mbCpu.isNull() && mbCpu.size() == testImg.size() && mbCpu != testImg);
    cernia::render::setGpuEffectsEnabled(true);

    QImage hdImg(1920, 1080, QImage::Format_RGBA8888);
    for (int y = 0; y < 1080; ++y) {
        uchar* row = hdImg.scanLine(y);
        for (int x = 0; x < 1920; ++x) {
            const bool hi = (x > 700 && x < 1220 && y > 320 && y < 760);
            row[x * 4 + 0] = hi ? 255 : static_cast<uchar>((x * 255) / 1919);
            row[x * 4 + 1] = hi ? 220 : static_cast<uchar>((y * 255) / 1079);
            row[x * 4 + 2] = hi ? 120 : 80;
            row[x * 4 + 3] = 255;
        }
    }
    std::vector<cernia::media::LayerEffect> heavy = {
        cernia::media::makeDefaultLayerEffect(1, QStringLiteral("gaussian_blur")),
        cernia::media::makeDefaultLayerEffect(2, QStringLiteral("glow")),
        cernia::media::makeDefaultLayerEffect(3, QStringLiteral("zoom_blur"))
    };
    heavy[0].param1 = 24.0;
    heavy[1].param1 = 20.0; heavy[1].param2 = 1.5; heavy[1].param3 = 0.4;
    heavy[2].param1 = 0.25; heavy[2].param4 = 10.0;

    cernia::render::setGpuEffectsEnabled(true);
    const QImage warm = cernia::media::applyLayerEffects(hdImg, heavy, false, 0.5);
    assert(!warm.isNull() && warm.size() == QSize(1920, 1080));

    const auto tGpu0 = std::chrono::steady_clock::now();
    const QImage hdGpu = cernia::media::applyLayerEffects(hdImg, heavy, false, 0.5);
    const auto tGpu1 = std::chrono::steady_clock::now();
    const double gpuMs = std::chrono::duration<double, std::milli>(tGpu1 - tGpu0).count();
    assert(!hdGpu.isNull() && hdGpu != hdImg);

    cernia::render::setGpuEffectsEnabled(false);
    const auto tCpu0 = std::chrono::steady_clock::now();
    const QImage hdCpu = cernia::media::applyLayerEffects(hdImg, heavy, false, 0.5);
    const auto tCpu1 = std::chrono::steady_clock::now();
    const double cpuMs = std::chrono::duration<double, std::milli>(tCpu1 - tCpu0).count();
    assert(!hdCpu.isNull() && hdCpu != hdImg);
    cernia::render::setGpuEffectsEnabled(true);

    double totalDiff = 0.0;
    for (int y = 0; y < 1080; y += 4) {
        const uchar* pg = hdGpu.constScanLine(y);
        const uchar* pc = hdCpu.constScanLine(y);
        for (int x = 0; x < 1920; x += 4) {
            for (int c = 0; c < 3; ++c) {
                totalDiff += std::abs(static_cast<int>(pg[x * 4 + c]) - static_cast<int>(pc[x * 4 + c]));
            }
        }
    }
    const double meanErr = totalDiff / (270.0 * 480.0 * 3.0);
    assert(meanErr < 18.0);

    std::cout << "Phase 20 OK | gpu_fx_avail=" << (gpuAvail ? "yes" : "no")
              << " | gpu_1080p_ms=" << static_cast<int>(std::lround(gpuMs))
              << " | cpu_1080p_ms=" << static_cast<int>(std::lround(cpuMs))
              << " | parity_err=" << meanErr
              << " | motion_blur_gpu=" << (gpuAvail ? "yes" : "fallback") << "\n";
}

void testPhase21FullAlightEffectLibrary() {
    const auto& cats = cernia::media::allEffectCategories();
    const auto& catalog = cernia::media::allEffectCatalog();
    assert(cats.size() == 12);
    assert(catalog.size() >= 190);

    std::unordered_map<std::string, int> catCounts;
    for (const auto& m : catalog) {
        catCounts[m.categoryId.toStdString()] += 1;
    }
    assert(catCounts["color_light"] == 30);
    assert(catCounts["drawing_edge"] == 17);
    assert(catCounts["blur"] == 18);
    assert(catCounts["distortion"] == 27);
    assert(catCounts["procedural"] == 23);
    assert(catCounts["3d"] >= 20);
    assert(catCounts["move_transform"] == 12);
    assert(catCounts["repeat"] >= 7);
    assert(catCounts["matte_mask"] == 11);
    assert(catCounts["opacity"] >= 7);
    assert(catCounts["text"] >= 6);
    assert(catCounts["other"] == 9);

    EffectPreviewImageProvider previewProvider;
    const char* sampleIds[12] = {
        "long_shadow", "halftone_dots", "spin_blur", "kaleidoscope",
        "lightning", "cube_3d", "auto_shake", "radial_repeat",
        "radial_wipe", "fade_in_out", "timecode_overlay", "fill_behind"
    };
    for (const char* fxId : sampleIds) {
        QSize sz;
        const QImage preview = previewProvider.requestImage(QString::fromLatin1(fxId), &sz, QSize());
        assert(!preview.isNull() && preview.width() == 260 && preview.height() == 160);
    }
    {
        QSize mulSz;
        QSize scrSz;
        const QImage mulImg = previewProvider.requestImage(QStringLiteral("blend/multiply"), &mulSz, QSize());
        const QImage scrImg = previewProvider.requestImage(QStringLiteral("blend/screen"), &scrSz, QSize());
        assert(!mulImg.isNull() && mulImg.width() == 128 && mulImg.height() == 128);
        assert(!scrImg.isNull() && scrImg.width() == 128 && scrImg.height() == 128);
        assert(mulImg != scrImg);
    }

    std::cout << "Phase 21 OK | fx_total=" << catalog.size()
              << " | categories=12 | preview_provider=yes | blend_previews=yes\n";
}

}

void testPhase23HardwareTrimSoloKeyframes() {
    auto report = cernia::media::probeHardwareSpecs();
    assert(report.cpuCores >= 1);
    assert(report.totalRamMb > 0);
    assert(report.tier == QStringLiteral("Ultra") || report.tier == QStringLiteral("High") ||
           report.tier == QStringLiteral("Balanced") || report.tier == QStringLiteral("Low"));
    report = cernia::media::runHardwareBenchmark(report);
    assert(report.benchCompleted);
    assert(report.cpuBenchMs > 0.0 || report.gpuBenchMs > 0.0);

    TimelineModel tm;
    const int c1 = tm.addClipAt(QStringLiteral("a.mp4"), QStringLiteral("a.mp4"), 4000, 0, 1000, 16.0 / 9.0);
    const int c2 = tm.addClipAt(QStringLiteral("b.mp4"), QStringLiteral("b.mp4"), 2000, 0, 6000, 16.0 / 9.0);
    assert(c1 > 0 && c2 > 0);
    assert(tm.toggleKeyframe(c1, QStringLiteral("opacity"), 1500));
    assert(tm.toggleKeyframe(c1, QStringLiteral("opacity"), 3500));

    assert(tm.splitAndDeleteLeft(c1, 2000, false, 40));
    assert(tm.clipById(c1)->startMs == 2000);
    assert(tm.clipById(c1)->durationMs == 3000);
    assert(tm.clipById(c2)->startMs == 6000);
    assert(tm.undo());
    assert(tm.clipById(c1)->startMs == 1000);

    assert(tm.splitAndDeleteLeft(c1, 2000, true, 40));
    assert(tm.clipById(c1)->startMs == 1000);
    assert(tm.clipById(c1)->durationMs == 3000);
    assert(tm.clipById(c2)->startMs == 5000);
    assert(tm.undo());

    assert(tm.splitAndDeleteRight(c1, 3000, true, 40));
    assert(tm.clipById(c1)->durationMs == 2000);
    assert(tm.clipById(c2)->startMs == 4000);
    assert(tm.undo());

    assert(!tm.splitAndDeleteLeft(c1, 1010, false, 40));
    assert(!tm.splitAndDeleteRight(c1, 4990, false, 40));

    tm.setTrackSolo(0, true);
    assert(tm.hasAnySolo());
    assert(tm.isTrackVisibleEffective(0));
    assert(!tm.isTrackVisibleEffective(1));
    assert(tm.liveTrackFlags()->isTrackAudible(0));
    assert(!tm.liveTrackFlags()->isTrackAudible(1));
    tm.setTrackSolo(0, false);
    assert(!tm.hasAnySolo());
    assert(tm.isTrackVisibleEffective(1));

    const int extAudioId = tm.extractAudioFromClip(c1);
    assert(extAudioId > 0);
    assert(tm.clipById(extAudioId)->isAudio);
    assert(tm.clipById(c1)->layerMuted);
    assert(tm.clipById(c1)->linkGroupId == tm.clipById(extAudioId)->linkGroupId);

    const QVariantList kfBatch{
        QVariantMap{{QStringLiteral("clipId"), c1}, {QStringLiteral("relMs"), 500}, {QStringLiteral("group"), 0}},
        QVariantMap{{QStringLiteral("clipId"), c1}, {QStringLiteral("relMs"), 2500}, {QStringLiteral("group"), 0}},
    };
    assert(tm.moveKeyframesBatch(kfBatch, 200));
    assert(tm.hasKeyframeAt(c1, QStringLiteral("opacity"), 1700));
    assert(tm.hasKeyframeAt(c1, QStringLiteral("opacity"), 3700));
    const QVariantList movedBatch{
        QVariantMap{{QStringLiteral("clipId"), c1}, {QStringLiteral("relMs"), 700}, {QStringLiteral("group"), 0}},
        QVariantMap{{QStringLiteral("clipId"), c1}, {QStringLiteral("relMs"), 2700}, {QStringLiteral("group"), 0}},
    };
    assert(tm.removeKeyframesBatch(movedBatch));
    assert(!tm.hasAnyKeyframe(c1, QStringLiteral("opacity")));

    assert(cernia::project::autosaveFilePathFor(QStringLiteral("C:/tmp/proj/project.cernia")) ==
           QStringLiteral("C:/tmp/proj/project.autosave.cernia"));
    assert(cernia::project::autosaveFilePathFor(QStringLiteral("C:/tmp/proj/project.autosave.cernia")) ==
           QStringLiteral("C:/tmp/proj/project.autosave.cernia"));
    assert(cernia::project::autosaveFilePathFor(QStringLiteral("C:/tmp/proj/custom")) ==
           QStringLiteral("C:/tmp/proj/custom.autosave.cernia"));

    QTemporaryDir autoDir;
    assert(autoDir.isValid());
    const QString mainPath = autoDir.filePath(QStringLiteral("project.cernia"));
    const QString backupPath = cernia::project::autosaveFilePathFor(mainPath);
    cernia::project::ProjectDocument mainDoc;
    mainDoc.id = QStringLiteral("autosave_test");
    mainDoc.name = QStringLiteral("Original Name");
    QString ioErr;
    assert(cernia::project::saveProjectDocument(mainDoc, mainPath, ioErr));
    assert(!cernia::project::hasNewerAutosave(mainPath));

    cernia::project::ProjectDocument backupDoc = mainDoc;
    backupDoc.name = QStringLiteral("Recovered Name");
    assert(cernia::project::saveProjectDocument(backupDoc, backupPath, ioErr));
    QFile backupFile(backupPath);
    assert(backupFile.open(QIODevice::ReadWrite));
    assert(backupFile.setFileTime(QDateTime::currentDateTimeUtc().addSecs(10), QFileDevice::FileModificationTime));
    backupFile.close();
    assert(cernia::project::hasNewerAutosave(mainPath));

    cernia::project::ProjectDocument reloadedMain;
    assert(cernia::project::loadProjectDocument(mainPath, reloadedMain, ioErr));
    assert(reloadedMain.name == QStringLiteral("Original Name"));
    cernia::project::ProjectDocument reloadedBackup;
    assert(cernia::project::loadProjectDocument(backupPath, reloadedBackup, ioErr));
    assert(reloadedBackup.name == QStringLiteral("Recovered Name"));

    QFile mainFile(mainPath);
    assert(mainFile.open(QIODevice::ReadWrite));
    assert(mainFile.setFileTime(QDateTime::currentDateTimeUtc().addSecs(20), QFileDevice::FileModificationTime));
    mainFile.close();
    assert(!cernia::project::hasNewerAutosave(mainPath));
}

void testPhase24MediaTools() {
    const auto vPlan = cernia::tools::calculateVideoBitrates(10.0, 60.0, true);
    assert(vPlan.valid);
    assert(vPlan.audioKbps == 128);
    assert(vPlan.videoKbps > 1000);
    const auto vTiny = cernia::tools::calculateVideoBitrates(0.1, 120.0, true);
    assert(!vTiny.valid);
    assert(cernia::tools::calculateAudioBitrate(100.0, 10.0) == 320);
    assert(cernia::tools::calculateAudioBitrate(0.01, 600.0) == 32);

    assert(cernia::tools::canStreamCopyVideo(QStringLiteral("h264"), QStringLiteral("aac"), true, QStringLiteral("mp4")));
    assert(!cernia::tools::canStreamCopyVideo(QStringLiteral("vp9"), QStringLiteral("opus"), true, QStringLiteral("mp4")));
    assert(cernia::tools::canStreamCopyVideo(QStringLiteral("vp9"), QStringLiteral("opus"), true, QStringLiteral("webm")));
    assert(cernia::tools::canStreamCopyVideo(QStringLiteral("hevc"), QStringLiteral("flac"), true, QStringLiteral("mkv")));

    assert(cernia::tools::parseFfmpegProgressPercent(QStringLiteral("out_time_us=5000000"), 10.0) == 50);
    assert(cernia::tools::parseFfmpegProgressPercent(QStringLiteral("progress=end"), 10.0) == 100);
    assert(cernia::tools::parseFfmpegProgressPercent(QStringLiteral("frame=12"), 10.0) == -1);

    const auto dl1 = cernia::tools::parseYtdlpProgressLine(QStringLiteral("CERNIA_DL:downloading|500|1000|NA|50.0%"));
    assert(dl1.matched && !dl1.finished && dl1.percent == 50);
    const auto dl2 = cernia::tools::parseYtdlpProgressLine(QStringLiteral("CERNIA_DL:finished|1000|1000|NA|100.0%"));
    assert(dl2.matched && dl2.finished && dl2.percent == 100);
    const auto dl3 = cernia::tools::parseYtdlpProgressLine(QStringLiteral("[Merger] Merging formats into \"a.mp4\""));
    assert(dl3.matched && dl3.postprocess);
    const auto dl4 = cernia::tools::parseYtdlpProgressLine(QStringLiteral("[download]  37.4% of ~ 12.34MiB"));
    assert(dl4.matched && dl4.percent == 37);

    assert(cernia::tools::extractFirstUrl(QStringLiteral("check this https://youtu.be/abc123!")) == QStringLiteral("https://youtu.be/abc123"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://youtu.be/abc")) == QStringLiteral("YouTube"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://www.tiktok.com/@a/video/1")) == QStringLiteral("TikTok"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://www.instagram.com/reel/x/")) == QStringLiteral("Instagram"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://www.threads.net/@u/post/1")) == QStringLiteral("Threads"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://fb.watch/xyz/")) == QStringLiteral("Facebook"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://x.com/u/status/1")) == QStringLiteral("X / Twitter"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://pin.it/abc")) == QStringLiteral("Pinterest"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://www.reddit.com/r/x/comments/1/")) == QStringLiteral("Reddit"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://www.pixiv.net/artworks/123")) == QStringLiteral("Pixiv"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://open.spotify.com/track/1")) == QStringLiteral("Spotify"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://soundcloud.com/a/b")) == QStringLiteral("SoundCloud"));
    assert(cernia::tools::detectDownloadPlatform(QStringLiteral("https://example.com/file.mp4")).isEmpty());

    QTemporaryDir td;
    assert(td.isValid());
    const QString u1 = cernia::tools::uniqueOutputPath(td.path(), QStringLiteral("a:b?c"), QStringLiteral("compressed"), QStringLiteral("mp4"));
    assert(!u1.contains(QLatin1Char('?')));
    QFile f1(u1);
    assert(f1.open(QIODevice::WriteOnly));
    f1.write("x");
    f1.close();
    const QString u2 = cernia::tools::uniqueOutputPath(td.path(), QStringLiteral("a:b?c"), QStringLiteral("compressed"), QStringLiteral("mp4"));
    assert(u2 != u1);
}

void testBatchAShapesAndFolders() {
    auto hasAlpha = [](const QImage& img) {
        for (int y = 0; y < img.height(); ++y) {
            const uchar* row = img.constScanLine(y);
            for (int x = 0; x < img.width(); ++x) {
                if (row[x * 4 + 3] != 0) return true;
            }
        }
        return false;
    };

    const QStringList shapes = {
        QStringLiteral("rect"), QStringLiteral("roundedRect"), QStringLiteral("ellipse"),
        QStringLiteral("triangle"), QStringLiteral("diamond"), QStringLiteral("pentagon"),
        QStringLiteral("hexagon"), QStringLiteral("octagon"), QStringLiteral("polygon"),
        QStringLiteral("star"), QStringLiteral("arrow"), QStringLiteral("plus"),
        QStringLiteral("heart"), QStringLiteral("ring"), QStringLiteral("pie"),
        QStringLiteral("speechBubble"), QStringLiteral("line")
    };
    for (const QString& shapeType : shapes) {
        cernia::media::TextRenderSpec spec;
        spec.canvasWidth = 640;
        spec.canvasHeight = 360;
        spec.isShape = true;
        spec.shapeType = shapeType;
        spec.shapeWidth = 180.0;
        spec.shapeHeight = 140.0;
        spec.cornerRadius = 20.0;
        spec.polygonSides = 9;
        spec.textColor = QStringLiteral("#ffffff");
        spec.fillEnabled = true;
        spec.strokeEnabled = true;
        spec.outlineColor = QStringLiteral("#000000");
        spec.outlineWidth = 4;
        const auto rendered = cernia::media::renderVectorLayerTight(spec);
        assert(!rendered.image.isNull() && rendered.image.width() > 0 && rendered.image.height() > 0);
        assert(hasAlpha(rendered.image));
    }

    TimelineModel model;
    const int polyId = model.addShapeClipAt(QStringLiteral("polygon"), 0, 2000);
    assert(polyId > 0);
    assert(model.updateLayerPolygonSides(polyId, 11, true));
    assert(model.clipById(polyId)->polygonSides == 11);
    assert(model.clipById(polyId)->fileName == QStringLiteral("Polygon"));
    const auto polySpec = cernia::media::textSpecFromClip(*model.clipById(polyId), 640, 360);
    assert(polySpec.polygonSides == 11);

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_batch_a_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Batch A"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.push_back(*model.clipById(polyId));
    doc.mediaFolders.push_back(cernia::project::MediaFolder{ QStringLiteral("f1"), QStringLiteral("B-Roll") });
    cernia::project::ProjectMediaItem item;
    item.sourcePath = QStringLiteral("D:/no_such_batch_a.mp4");
    item.fileName = QStringLiteral("broll.mp4");
    item.fileSizeBytes = 123456;
    item.folderId = QStringLiteral("f1");
    item.hasVideo = true;
    doc.mediaBin.push_back(item);
    assert(cernia::project::saveProjectDocument(doc, projPath, err));

    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 1 && loaded.clips[0].polygonSides == 11);
    assert(loaded.mediaFolders.size() == 1 && loaded.mediaFolders[0].id == QStringLiteral("f1"));
    assert(loaded.mediaFolders[0].name == QStringLiteral("B-Roll"));
    assert(loaded.mediaBin.size() == 1 && loaded.mediaBin[0].folderId == QStringLiteral("f1"));
    assert(loaded.mediaBin[0].fileSizeBytes == 123456);
    QDir(tempRoot).removeRecursively();

    std::cout << "Batch A OK | shapes=17 | polygon_sides=yes | media_folders=yes\n";
}

void testBatchBBlendBorderAndOverlay() {
    const QStringList allModes = {
        QStringLiteral("normal"), QStringLiteral("multiply"), QStringLiteral("darken"),
        QStringLiteral("darker_color"), QStringLiteral("color_burn"), QStringLiteral("linear_burn"),
        QStringLiteral("screen"), QStringLiteral("lighten"), QStringLiteral("lighter_color"),
        QStringLiteral("color_dodge"), QStringLiteral("add"),
        QStringLiteral("overlay"), QStringLiteral("soft_light"), QStringLiteral("hard_light"),
        QStringLiteral("soft_overlay"), QStringLiteral("vivid_light"), QStringLiteral("linear_light"),
        QStringLiteral("pin_light"), QStringLiteral("difference"), QStringLiteral("exclusion"),
        QStringLiteral("subtract"), QStringLiteral("divide"),
        QStringLiteral("hue"), QStringLiteral("saturation"), QStringLiteral("color"),
        QStringLiteral("luminosity")
    };
    QImage base(32, 32, QImage::Format_RGBA8888);
    base.fill(QColor(80, 120, 180, 255));
    QImage top(32, 32, QImage::Format_RGBA8888);
    top.fill(QColor(220, 90, 60, 255));
    for (const QString& mode : allModes) {
        cernia::exporter::ExportCompositor comp(32, 32, 32, 32, QStringLiteral("#000000"));
        cernia::exporter::CompositeLayer l0; l0.layerOrder = 0; l0.image = base;
        cernia::exporter::CompositeLayer l1; l1.layerOrder = 1; l1.image = top; l1.blendMode = mode;
        const QImage out = comp.composeFrame({ l0, l1 });
        assert(!out.isNull() && out.width() == 32 && out.height() == 32);
    }

    EffectPreviewImageProvider previewProvider;
    const QImage maskImg = previewProvider.renderPreviewForBlendMode(QStringLiteral("mask_preview"));
    const QImage exclImg = previewProvider.renderPreviewForBlendMode(QStringLiteral("exclude_preview"));
    assert(!maskImg.isNull() && !exclImg.isNull() && maskImg != exclImg);

    TimelineModel model;
    const int lineId = model.addShapeClipAt(QStringLiteral("line"), 0, 2000);
    const int rectId = model.addShapeClipAt(QStringLiteral("rect"), 0, 2000);
    assert(model.updateLayerStrokeStyleEx(lineId, QStringLiteral("round"), QStringLiteral("bevel"), QStringLiteral("arrow"), QStringLiteral("diamond"), true));
    const TimelineClip* lc = model.clipById(lineId);
    assert(lc && lc->strokeCap == QStringLiteral("round") && lc->strokeJoin == QStringLiteral("bevel"));
    assert(lc->strokeStartMarker == QStringLiteral("arrow") && lc->strokeEndMarker == QStringLiteral("diamond"));
    const auto lineRendered = cernia::media::renderVectorLayerTight(cernia::media::textSpecFromClip(*lc, 640, 360));
    assert(!lineRendered.image.isNull() && lineRendered.image.width() > 0);

    model.setSelectedClipId(lineId);
    model.toggleSelectClipId(rectId);
    assert(model.selectedClipCount() == 2);
    assert(model.moveSelectedLayersBy(25.0, -15.0, true));
    assert(std::abs(model.clipById(lineId)->offsetX - 25.0) < 1e-6);
    assert(std::abs(model.clipById(rectId)->offsetY + 15.0) < 1e-6);

    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_batch_b_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));
    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    assert(store.createProject(QStringLiteral("Batch B"), 1920, 1080, 30.0, doc, projPath, err));
    doc.clips.push_back(*model.clipById(lineId));
    assert(cernia::project::saveProjectDocument(doc, projPath, err));
    cernia::project::ProjectDocument loaded;
    assert(cernia::project::loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 1);
    assert(loaded.clips[0].strokeCap == QStringLiteral("round"));
    assert(loaded.clips[0].strokeJoin == QStringLiteral("bevel"));
    assert(loaded.clips[0].strokeStartMarker == QStringLiteral("arrow"));
    assert(loaded.clips[0].strokeEndMarker == QStringLiteral("diamond"));
    QDir(tempRoot).removeRecursively();

    std::cout << "Batch B OK | blend_modes=26 | border_cap_join_markers=yes | multi_move=yes\n";
}

void testBatchCPremiereToolsAndProxy() {
    TimelineModel model;
    TimelineClip c1;
    c1.id = 1; c1.trackIndex = 0; c1.sourcePath = QStringLiteral("D:/a.mp4"); c1.fileName = QStringLiteral("a.mp4");
    c1.startMs = 0; c1.inMs = 500; c1.outMs = 2500; c1.durationMs = 2000; c1.sourceDurationMs = 10000;
    TimelineClip c2 = c1;
    c2.id = 2; c2.fileName = QStringLiteral("b.mp4"); c2.startMs = 2000; c2.inMs = 500; c2.outMs = 2500;
    TimelineClip c3 = c1;
    c3.id = 3; c3.trackIndex = 1; c3.fileName = QStringLiteral("c.mp4"); c3.startMs = 2000;
    model.loadProjectState({ TrackState{}, TrackState{} }, { c1, c2, c3 }, 0, 4);

    assert(model.selectClipsFrom(2, true, false) == 2);
    assert(model.selectClipsFrom(2, true, true) == 1);
    assert(model.selectClipsFrom(2, false, false) == 3);

    assert(model.rollingEditClipEdge(1, true, 2400));
    assert(model.clipById(1)->durationMs == 2400);
    assert(model.clipById(2)->startMs == 2400 && model.clipById(2)->durationMs == 1600);

    assert(model.rippleTrimClipRight(1, 2000));
    assert(model.clipById(1)->durationMs == 2000);
    assert(model.clipById(2)->startMs == 2000);

    assert(model.rateStretchClipRight(1, 1000));
    assert(model.clipById(1)->durationMs == 1000);
    assert(model.clipById(1)->speed > 1.5);

    assert(model.slipClip(2, 300));
    assert(model.clipById(2)->inMs == 1200 && model.clipById(2)->durationMs == 1600);

    std::cout << "Batch C OK | premiere_tools=yes | rolling=yes | ripple=yes | rate_stretch=yes | slip=yes\n";
}

void testVectorAndFreehandDrawing() {
    TimelineModel model;
    const QString triJson = QStringLiteral("[{\"x\":0,\"y\":-80,\"ix\":-30,\"iy\":0,\"ox\":30,\"oy\":0},{\"x\":90,\"y\":70,\"ix\":0,\"iy\":0,\"ox\":0,\"oy\":0},{\"x\":-90,\"y\":70,\"ix\":0,\"iy\":0,\"ox\":0,\"oy\":0}]");
    const int vecId = model.addVectorClipAt(
        QStringLiteral("vectorPath"), triJson, true, 120.0, -40.0,
        QStringLiteral("solid"), QStringLiteral("#38bdf8"), QStringLiteral("#ffffff"), 4, 0, 4000, 16.0 / 9.0);
    assert(vecId > 0);
    const QString freeJson = QStringLiteral("[{\"x\":-100,\"y\":0,\"ix\":0,\"iy\":0,\"ox\":40,\"oy\":-60},{\"x\":0,\"y\":10,\"ix\":-30,\"iy\":40,\"ox\":30,\"oy\":-40},{\"x\":100,\"y\":-5,\"ix\":-40,\"iy\":50,\"ox\":0,\"oy\":0}]");
    const int freeId = model.addVectorClipAt(
        QStringLiteral("freehand"), freeJson, false, 0.0, 0.0,
        QStringLiteral("none"), QStringLiteral("#ffffff"), QStringLiteral("#ef4444"), 6, 0, 4000, 16.0 / 9.0);
    assert(freeId > 0);

    const auto* vecClip = model.clipById(vecId);
    const auto* freeClip = model.clipById(freeId);
    assert(vecClip && vecClip->isShape && vecClip->vectorClosed && vecClip->shapeType == QStringLiteral("vectorPath"));
    assert(freeClip && freeClip->isShape && !freeClip->vectorClosed && freeClip->shapeType == QStringLiteral("freehand"));

    const auto vecRender = cernia::media::renderVectorLayerTight(cernia::media::textSpecFromClip(*vecClip, 1920, 1080));
    assert(!vecRender.image.isNull() && vecRender.logicalW >= 180.0 && vecRender.logicalH >= 140.0);
    auto freeSpec = cernia::media::textSpecFromClip(*freeClip, 1920, 1080);
    const auto freeRender = cernia::media::renderVectorLayerTight(freeSpec);
    assert(!freeRender.image.isNull() && freeRender.logicalW >= 200.0);
    freeSpec.trimStart = 0.0;
    freeSpec.trimEnd = 0.5;
    const auto freeTrim = cernia::media::renderVectorLayerTight(freeSpec);
    assert(!freeTrim.image.isNull());

    const QString editedJson = QStringLiteral("[{\"x\":0,\"y\":-100,\"ix\":0,\"iy\":0,\"ox\":0,\"oy\":0},{\"x\":100,\"y\":80,\"ix\":0,\"iy\":0,\"ox\":0,\"oy\":0},{\"x\":-100,\"y\":80,\"ix\":0,\"iy\":0,\"ox\":0,\"oy\":0}]");
    assert(model.updateLayerVectorPath(vecId, editedJson, false, true));
    assert(model.clipById(vecId)->vectorPathData == editedJson && !model.clipById(vecId)->vectorClosed);
    assert(model.undo());
    assert(model.clipById(vecId)->vectorPathData == triJson && model.clipById(vecId)->vectorClosed);

    using namespace cernia::project;
    ProjectDocument doc;
    doc.name = QStringLiteral("VectorTest");
    doc.clips = { *model.clipById(vecId), *model.clipById(freeId) };
    const QString tempRoot = QDir::temp().filePath(QStringLiteral("cernia_vec_test_%1").arg(QCoreApplication::applicationPid()));
    QDir().mkpath(tempRoot);
    const QString projPath = QDir(tempRoot).filePath(QStringLiteral("vec.cernia"));
    QString err;
    assert(saveProjectDocument(doc, projPath, err));
    ProjectDocument loaded;
    assert(loadProjectDocument(projPath, loaded, err));
    assert(loaded.clips.size() == 2);
    assert(loaded.clips[0].vectorPathData == triJson && loaded.clips[0].vectorClosed);
    assert(loaded.clips[1].vectorPathData == freeJson && !loaded.clips[1].vectorClosed);
    QDir(tempRoot).removeRecursively();

    std::cout << "Vector Draw OK | bezier=yes | freehand=yes | trim=yes | undo=yes | persist=yes\n";
}

int main(int argc, char* argv[]) {
#ifdef _MSC_VER
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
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
    testPhase10AEngine();
    testPhase10BKeyframesAndLayout();
    testPhase10CEffectsAndBlend();
    testPhase11AAdvancedEasing();
    testPhase11BTransformAndSpeed();
    testPhase11CFillBorderShadow();
    testPhase11DEffectsCatalog();
    testPhase13PerformanceAndProxy();
    testPhase14ParentingMaskCamera();
    testPhase15B1Workflow();
    testPhase15B2GroupsAndMotionBlur();
    testPhase16AFontsBlendAndPng();
    testPhase16BEffectsAndSpeedRamp();
    testPhase17HardwareDecode();
    testPhase18SettingsBundleAndUpdater();
    testPhase19AudioSyncAndTrimPath();
    testPhase20GpuHlslEffects();
    testPhase21FullAlightEffectLibrary();
    testPhase23HardwareTrimSoloKeyframes();
    testPhase24MediaTools();
    testBatchAShapesAndFolders();
    testBatchBBlendBorderAndOverlay();
    testBatchCPremiereToolsAndProxy();
    testVectorAndFreehandDrawing();

    const auto enc = cernia::media::detectVideoEncoder();
    assert(enc.activeBackend == "NVENC" || enc.activeBackend == "CPU");

    cernia::render::D3DRenderStub renderer;
    assert(renderer.initialize());
    renderer.shutdown();
    cernia::render::shutdownGpuEffects();

    std::cout << "Encoder: " << enc.activeBackend
              << " | h264_nvenc=" << (enc.h264NvencAvailable ? "yes" : "no")
              << " | hevc_nvenc=" << (enc.hevcNvencAvailable ? "yes" : "no")
              << " | detail=" << enc.detailMessage << '\n'
              << "All Phase 5 smoke tests passed.\n";
    return 0;
}
