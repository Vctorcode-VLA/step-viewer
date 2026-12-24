#include <cstdio>
#include <cstdlib>

#include <QCommandLineParser>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

#include "app/app_settings.h"
#include "app/file_library.h"
#include "app/model_viewport_item.h"
#include "app/step_document.h"
#include "library/library_paths.h"

namespace {

void ExitWithError(const QString& message)
{
    std::fprintf(stderr, "%s\n", message.toUtf8().constData());
    std::fflush(stderr);
    QCoreApplication::exit(1);
}

void SaveScreenshotAndExit(QQuickWindow* window, const QString& file)
{
    // 先截图再检查：模型可能在截图触发的这一帧才上传，这时出的错由渲染线程排队投递，
    // 排在下面这次检查之前
    const QImage image = window->grabWindow();
    QTimer::singleShot(0, window, [window, image, file] {
        const auto* viewport = window->findChild<ModelViewportItem*>();
        if (viewport && !viewport->renderError().isEmpty()) {
            ExitWithError(viewport->renderError());
        } else if (!image.save(file)) {
            ExitWithError(QStringLiteral("无法保存截图：") + file);
        } else {
            QCoreApplication::exit(0);
        }
    });
}

} // namespace

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("StepViewer"));
    QCoreApplication::setApplicationVersion(QStringLiteral(STEP_VIEWER_VERSION));

    QCommandLineParser parser;
    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("要打开的 STEP 文件"),
                                 QStringLiteral("[file]"));
    const QCommandLineOption screenshotOption(
        QStringLiteral("screenshot"), QStringLiteral("自检：把窗口存成图片并退出；带文件时等模型显示出来"),
        QStringLiteral("png"));
    parser.addOption(screenshotOption);
    const QCommandLineOption noCacheOption(
        QStringLiteral("no-cache"), QStringLiteral("每次都重新解析，既不读也不写缓存，供自检和计时用"));
    parser.addOption(noCacheOption);
    const QCommandLineOption dataDirOption(
        QStringLiteral("data-dir"),
        QStringLiteral("文件库、缓存和设置都放在这个目录，不用设置里保存的数据目录，供自检和测试用"),
        QStringLiteral("目录"));
    parser.addOption(dataDirOption);
    parser.process(app);
    const QStringList files = parser.positionalArguments();
    const bool isSelfCheck = parser.isSet(screenshotOption);
    const QString screenshot = parser.value(screenshotOption);
    const QString dataDirectory = parser.value(dataDirOption);
    if (parser.isSet(dataDirOption) && dataDirectory.isEmpty()) {
        // 当作没有指定的话，会用到真实的数据目录
        std::fprintf(stderr, "--data-dir 需要指定目录\n");
        return 1;
    }
    if (!dataDirectory.isEmpty()) {
        // Qt Quick 默认把编译好的图形管线存到系统的应用缓存目录，独立环境不去写它
        qputenv("QSG_RHI_DISABLE_DISK_CACHE", "1");
    }
#ifdef Q_OS_WIN
    QFont font;
    font.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("Microsoft YaHei UI")});
    font.setPixelSize(13);
    QGuiApplication::setFont(font);
    // 默认的渲染方式下，小字号的中文偏虚
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
#endif

    // 这几个对象都要比 engine 存在得久
    AppSettings settings(dataDirectory);
    const LibraryPaths paths(settings.dataDirectory());
    FileLibrary library(paths, &settings);
    StepDocument document(paths, !parser.isSet(noCacheOption));
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{QStringLiteral("document"), QVariant::fromValue(&document)},
                                 {QStringLiteral("library"), QVariant::fromValue(&library)}});
    engine.loadFromModule("StepViewer", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());

    if (isSelfCheck && files.isEmpty()) {
        QTimer::singleShot(500, window, [window, screenshot] { SaveScreenshotAndExit(window, screenshot); });
    } else if (isSelfCheck) {
        QObject::connect(&document, &StepDocument::changed, window, [&document, window, screenshot] {
            if (document.state() == StepDocument::Error) {
                ExitWithError(document.errorText());
            } else if (document.state() == StepDocument::Ready) {
                // 留出画出模型和存缩略图的时间，绘制中的错误由渲染线程投递过来
                QTimer::singleShot(500, window,
                                   [window, screenshot] { SaveScreenshotAndExit(window, screenshot); });
            }
        });
    }
    if (!files.isEmpty()) {
        // 只管命令行给出的这一个文件，有了结果就断开，不影响之后在界面上导入的
        auto* importResult = new QObject(window);
        QObject::connect(&library, &FileLibrary::importFinished, importResult,
                         [importResult, window, isSelfCheck](qint64 fileId) {
            importResult->deleteLater();
            const bool isCalled = QMetaObject::invokeMethod(window, "openLibraryFile",
                                                            Q_ARG(QVariant, QVariant::fromValue(fileId)));
            if (!isCalled && isSelfCheck) {
                ExitWithError(QStringLiteral("窗口没有提供 openLibraryFile"));
            }
        });
        QObject::connect(&library, &FileLibrary::importFailed, importResult,
                         [importResult, isSelfCheck](const QString& name, const QString& reason) {
            importResult->deleteLater();
            if (isSelfCheck) {
                ExitWithError(QStringLiteral("无法导入“%1”：%2").arg(name, reason));
            }
        });
        const QUrl url = QUrl::fromLocalFile(QFileInfo(files.first()).absoluteFilePath());
        // 进入事件循环后再导入，否则立即失败时 exit() 不起作用
        QTimer::singleShot(0, &library, [&library, url] { library.importFiles({url}); });
    }

    const int exitCode = app.exec();
    if (document.state() == StepDocument::Loading) {
        // 取消读入后也可能要等几秒才停下；直接结束进程，不析构仍在使用的对象
        std::_Exit(exitCode);
    }
    return exitCode;
}
