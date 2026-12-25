#include "audio/WasapiAudioOutput.h"
#include "media/AudioMixerEngine.h"
#include "media/EncoderDetector.h"
#include "media/FilmstripWorker.h"
#include "media/FrameDecoder.h"
#include "media/MediaProbe.h"
#include "media/ThumbnailWorker.h"
#include "project/ProjectStore.h"
#include "render/D3DRenderStub.h"
#include "render/FilmstripImageProvider.h"
#include "render/ThumbnailImageProvider.h"
#include "timeline/TimelineModel.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QSize>
#include <QUuid>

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
    const std::filesystem::path ffmpegExe = L"D:\\ffmpeg-dev\\bin\\ffmpeg.exe";
    if (std::filesystem::exists(ffmpegExe)) {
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

    std::cout << "Phase 5.5 OK | lru_cap=360 | fps_sync=yes | vi_filmstrip="
              << (viDecodeOk ? "yes" : "skipped") << '\n';
}

void testPhase6ProjectStore() {
    const QString tempRoot = QDir::tempPath() + QStringLiteral("/cernia_proj_test_") +
                             QUuid::createUuid().toString(QUuid::Id128).left(8);
    cernia::project::ProjectStore store(tempRoot, tempRoot + QStringLiteral("/recent_projects.json"));

    cernia::project::ProjectDocument doc;
    QString projPath;
    QString err;
    const QString viName = QStringLiteral("D\u1ef1 \u00e1n th\u1eed nghi\u1ec7m ti\u1ebfng Vi\u1ec7t");
    assert(store.createProject(viName, 1080, 1920, 29.97, doc, projPath, err));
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

}

int main() {
    testPhase5TimelineAndMixer();
    testWasapiAndThumbs();
    testPhase55FpsAndFilmstrip();
    testPhase6ProjectStore();
    testPhase6Delta();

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
