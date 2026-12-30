#include "app/AppController.h"
#include "app/ExportController.h"
#include "app/MediaToolsController.h"
#include "render/EffectPreviewImageProvider.h"
#include "render/FilmstripImageProvider.h"
#include "render/ThumbnailImageProvider.h"
#include "render/VideoPreviewItem.h"
#include "render/WaveformItem.h"

#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QStringList>
#include <QSurfaceFormat>
#include <QTimer>

#include <dwmapi.h>
#include <windows.h>

namespace {

void applyWindowsDarkTitleBar(QQuickWindow* window) {
    if (!window) {
        return;
    }
    const auto hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    const BOOL dark = TRUE;
    constexpr DWORD kImmersiveDarkMode = 20;
    constexpr DWORD kImmersiveDarkModeLegacy = 19;
    if (FAILED(DwmSetWindowAttribute(hwnd, kImmersiveDarkMode, &dark, sizeof(dark)))) {
        DwmSetWindowAttribute(hwnd, kImmersiveDarkModeLegacy, &dark, sizeof(dark));
    }
    constexpr DWORD kCaptionColor = 35;
    const COLORREF topBarColor = RGB(9, 9, 11);
    DwmSetWindowAttribute(hwnd, kCaptionColor, &topBarColor, sizeof(topBarColor));
}

}

int main(int argc, char* argv[]) {
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
    QSurfaceFormat surfaceFormat = QSurfaceFormat::defaultFormat();
    surfaceFormat.setSamples(4);
    QSurfaceFormat::setDefaultFormat(surfaceFormat);
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Cernia"));
    app.setOrganizationName(QStringLiteral("Cernia"));
    app.setWindowIcon(QIcon(QStringLiteral(":/qt/qml/Cernia/resources/icons/cernia.ico")));

    qmlRegisterType<VideoPreviewItem>("Cernia", 1, 0, "VideoPreviewItem");
    qmlRegisterType<WaveformItem>("Cernia", 1, 0, "WaveformItem");

    AppController controller;
    ExportController exportController(&controller);
    MediaToolsController mediaTools;
    auto* thumbProvider = new ThumbnailImageProvider();
    auto* filmstripProvider = new FilmstripImageProvider();
    controller.setThumbnailProvider(thumbProvider);
    controller.setFilmstripProvider(filmstripProvider);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &controller, &AppController::flushBeforeExit);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &controller, &AppController::detachThumbnailProvider);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &controller, &AppController::detachFilmstripProvider);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &exportController, &ExportController::cancelExport);

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("thumbs"), thumbProvider);
    engine.addImageProvider(QStringLiteral("filmstrip"), filmstripProvider);
    engine.addImageProvider(QStringLiteral("fxpreview"), new EffectPreviewImageProvider());
    engine.rootContext()->setContextProperty(QStringLiteral("appController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("exportController"), &exportController);
    engine.rootContext()->setContextProperty(QStringLiteral("mediaTools"), &mediaTools);

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

    engine.loadFromModule(QStringLiteral("Cernia"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) {
        return -1;
    }

    if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst())) {
        applyWindowsDarkTitleBar(window);
    }

    const QStringList args = app.arguments();
    if (args.contains(QStringLiteral("--smoke-exit"))) {
        QTimer::singleShot(1500, &app, &QCoreApplication::quit);
    } else {
        for (int i = 1; i < args.size(); ++i) {
            if (args[i].endsWith(QStringLiteral(".cernia"), Qt::CaseInsensitive) && QFileInfo::exists(args[i])) {
                controller.openProjectFile(args[i]);
                break;
            }
        }
    }

    return app.exec();
}
