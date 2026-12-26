#include <cstdio>
#include <cstdlib>
#include <optional>

#include <QCommandLineParser>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QList>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStyleHints>
#include <QTimer>
#include <QVariantMap>

#include "app/app_settings.h"
#include "app/external_file_opener.h"
#include "app/file_library.h"
#include "app/machining_zones.h"
#include "app/model_viewport_item.h"
#include "app/parse_stats.h"
#include "app/step_document.h"
#include "library/library_paths.h"

namespace {

constexpr int kPhoneLongPressMs = 500; // 手机布局的长按时间，按钮、列表和三维视图都用它

// 用 separator 隔开的 count 个非负整数；写法不对时为空
std::optional<QList<int>> ParseIntegers(const QString& text, QChar separator, int count)
{
    QList<int> numbers;
    for (const QString& part : text.split(separator)) {
        bool isNumber = false;
        const int number = part.toInt(&isNumber);
        if (!isNumber || number < 0) {
            return std::nullopt;
        }
        numbers.append(number);
    }
    return numbers.size() == count ? std::optional(numbers) : std::nullopt;
}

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
    // 下面三个只用于在电脑上自检手机布局和外部打开，不出现在帮助里
    QCommandLineOption phoneLayoutOption(QStringLiteral("phone-layout"),
                                         QStringLiteral("用手机布局，窗口内容区是这个大小"), QStringLiteral("宽x高"));
    phoneLayoutOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(phoneLayoutOption);
    QCommandLineOption safeMarginsOption(QStringLiteral("safe-margins"),
                                         QStringLiteral("模拟手机的状态栏、导航条和挖孔占去的四边"),
                                         QStringLiteral("上,右,下,左"));
    safeMarginsOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(safeMarginsOption);
    QCommandLineOption thenOpenOption(QStringLiteral("then-open"),
                                      QStringLiteral("第一个文件显示出来后，像从别的应用打开那样再打开这个文件"),
                                      QStringLiteral("file"));
    thenOpenOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(thenOpenOption);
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
    QVariantMap phoneWindow; // 自检时根窗口的大小和模拟的四边
    if (parser.isSet(phoneLayoutOption)) {
        const auto size = ParseIntegers(parser.value(phoneLayoutOption), QLatin1Char('x'), 2);
        if (!size || size->contains(0)) {
            std::fprintf(stderr, "--phone-layout 的格式是 <宽x高>，例如 360x716\n");
            return 1;
        }
        phoneWindow.insert(QStringLiteral("width"), size->at(0));
        phoneWindow.insert(QStringLiteral("height"), size->at(1));
    }
    if (parser.isSet(safeMarginsOption)) {
        const auto margins = ParseIntegers(parser.value(safeMarginsOption), QLatin1Char(','), 4);
        if (!margins) {
            std::fprintf(stderr, "--safe-margins 的格式是 <上,右,下,左>，例如 36,0,48,0\n");
            return 1;
        }
        if (!parser.isSet(phoneLayoutOption)) {
            std::fprintf(stderr, "--safe-margins 只能和 --phone-layout 一起用\n");
            return 1;
        }
        phoneWindow.insert(QStringLiteral("simulatedSafeTop"), margins->at(0));
        phoneWindow.insert(QStringLiteral("simulatedSafeRight"), margins->at(1));
        phoneWindow.insert(QStringLiteral("simulatedSafeBottom"), margins->at(2));
        phoneWindow.insert(QStringLiteral("simulatedSafeLeft"), margins->at(3));
    }
#ifdef Q_OS_ANDROID
    const bool usePhoneLayout = true;
#else
    const bool usePhoneLayout = parser.isSet(phoneLayoutOption);
#endif
    if (usePhoneLayout) {
        QGuiApplication::styleHints()->setMousePressAndHoldInterval(kPhoneLongPressMs);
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
    AppSettings settings(dataDirectory, usePhoneLayout);
    const LibraryPaths paths(settings.dataDirectory());
    FileLibrary library(paths, &settings);
    ExternalFileOpener opener(library);
    ParseStats parseStats(paths, usePhoneLayout);
    StepDocument document(paths, !parser.isSet(noCacheOption), parseStats);
    MachiningZones machining(library, settings, document);
    QQmlApplicationEngine engine;
    QVariantMap windowProperties = phoneWindow;
    windowProperties.insert(QStringLiteral("document"), QVariant::fromValue(&document));
    windowProperties.insert(QStringLiteral("library"), QVariant::fromValue(&library));
    windowProperties.insert(QStringLiteral("machining"), QVariant::fromValue(&machining));
    windowProperties.insert(QStringLiteral("parseStats"), QVariant::fromValue(&parseStats));
    engine.setInitialProperties(windowProperties);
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
    // 一直保留：安卓上应用运行期间会多次收到外部文件
    QObject::connect(&library, &FileLibrary::openRequested, window, [window, isSelfCheck](qint64 fileId) {
        const bool isCalled =
            QMetaObject::invokeMethod(window, "openLibraryFile", Q_ARG(QVariant, QVariant::fromValue(fileId)));
        if (!isCalled && isSelfCheck) {
            ExitWithError(QStringLiteral("窗口没有提供 openLibraryFile"));
        }
    });
#ifdef Q_OS_ANDROID
    opener.handleSystemUrls(); // 电脑版不接管，QDesktopServices::openUrl 的行为保持原样
#endif
    if (!files.isEmpty()) {
        if (isSelfCheck) {
            // 只管命令行给出的这一个文件，有了结果就断开
            auto* importResult = new QObject(window);
            QObject::connect(&library, &FileLibrary::openRequested, importResult, &QObject::deleteLater);
            QObject::connect(&library, &FileLibrary::importFailed, importResult,
                             [](const QString& name, const QString& reason) {
                ExitWithError(QStringLiteral("无法导入“%1”：%2").arg(name, reason));
            });
        }
        const QUrl url = QUrl::fromLocalFile(QFileInfo(files.first()).absoluteFilePath());
        // 进入事件循环后再导入，否则立即失败时 exit() 不起作用
        QTimer::singleShot(0, &library, [&library, url] { library.importAndOpen(url); });
    }
    if (parser.isSet(thenOpenOption)) {
        const QUrl url = QUrl::fromLocalFile(QFileInfo(parser.value(thenOpenOption)).absoluteFilePath());
        auto* firstShown = new QObject(window);
        QObject::connect(&document, &StepDocument::changed, firstShown, [&document, &opener, firstShown, url] {
            if (document.state() == StepDocument::Ready) {
                firstShown->deleteLater();
                QTimer::singleShot(1000, &opener, [&opener, url] { opener.open(url); });
            }
        });
    }

    const int exitCode = app.exec();
    if (document.state() == StepDocument::Loading) {
        // 取消读入后也可能要等几秒才停下；直接结束进程，不析构仍在使用的对象。
        // 正在进行的导出要先停下，免得留下半截的文件夹
        machining.stopExport();
        std::_Exit(exitCode);
    }
    return exitCode;
}
