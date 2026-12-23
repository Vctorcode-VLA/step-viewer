#include <cstdio>
#include <cstdlib>

#include <QCommandLineParser>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

#include "app/model_viewport_item.h"
#include "app/step_document.h"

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
        if (!viewport) {
            ExitWithError(QStringLiteral("窗口里没有三维视图"));
        } else if (!viewport->renderError().isEmpty()) {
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

    QCommandLineParser parser;
    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("要打开的 STEP 文件"),
                                 QStringLiteral("[file]"));
    const QCommandLineOption screenshotOption(
        QStringLiteral("screenshot"), QStringLiteral("自检：显示后把窗口存成图片并退出"),
        QStringLiteral("png"));
    parser.addOption(screenshotOption);
    const QCommandLineOption noCacheOption(
        QStringLiteral("no-cache"), QStringLiteral("每次都重新解析，既不读也不写缓存，供自检和计时用"));
    parser.addOption(noCacheOption);
    parser.process(app);
    const QStringList files = parser.positionalArguments();
    const QString screenshot = parser.value(screenshotOption);
    if (parser.isSet(screenshotOption) && files.isEmpty()) {
        std::fprintf(stderr, "--screenshot 需要同时指定 STEP 文件\n");
        return 1;
    }

    StepDocument document(!parser.isSet(noCacheOption));
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{QStringLiteral("document"), QVariant::fromValue(&document)}});
    engine.loadFromModule("StepViewer", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    if (parser.isSet(screenshotOption)) {
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QObject::connect(&document, &StepDocument::changed, window, [&document, window, screenshot] {
            if (document.state() == StepDocument::Error) {
                ExitWithError(document.errorText());
            } else if (document.state() == StepDocument::Ready) {
                // 留出画出模型的时间，绘制中的错误由渲染线程投递过来
                QTimer::singleShot(500, window,
                                   [window, screenshot] { SaveScreenshotAndExit(window, screenshot); });
            }
        });
    }
    if (!files.isEmpty()) {
        const QUrl url = QUrl::fromLocalFile(QFileInfo(files.first()).absoluteFilePath());
        // 进入事件循环后再打开，否则立即失败时 exit() 不起作用
        QTimer::singleShot(0, &document, [&document, url] { document.open(url); });
    }

    const int exitCode = app.exec();
    if (document.state() == StepDocument::Loading) {
        // 取消读入后也可能要等几秒才停下；直接结束进程，不析构仍在使用的对象
        std::_Exit(exitCode);
    }
    return exitCode;
}
