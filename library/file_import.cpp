#include "library/file_import.h"

#include <stdexcept>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QScopeGuard>

namespace {

constexpr qint64 kFileBlockBytes = 1024 * 1024;

QString TempSuffix()
{
    return QStringLiteral(".importing");
}

[[noreturn]] void ThrowFileError(const QString& action, const QFile& file)
{
    throw std::runtime_error((action + QStringLiteral("：") + file.errorString()).toStdString());
}

} // namespace

ImportedFile CopyForImport(const QString& source, const QString& filesDir,
                           const std::function<void(double)>& onProgress,
                           const std::atomic<bool>& cancelRequested)
{
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly)) {
        ThrowFileError(QStringLiteral("无法读取这个文件"), input);
    }

    QFile copy(QDir(filesDir).filePath(
        QString::number(QRandomGenerator::global()->generate64(), 16) + TempSuffix()));
    if (!copy.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        ThrowFileError(QStringLiteral("无法写入文件库"), copy);
    }
    // 打开成功后才登记，免得删掉不是本次建立的文件
    auto removeCopy = qScopeGuard([&copy] { copy.remove(); });

    const QString writeFailed = QStringLiteral("复制文件时出错，可能是存储空间不足");
    const qint64 expectedSize = input.size();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray block(kFileBlockBytes, Qt::Uninitialized);
    qint64 done = 0;
    for (;;) {
        if (cancelRequested) {
            throw ImportCancelled();
        }
        const qint64 count = input.read(block.data(), block.size());
        if (count < 0) {
            ThrowFileError(QStringLiteral("读取时出错"), input);
        }
        if (count == 0) {
            break;
        }
        if (copy.write(block.constData(), count) != count) {
            ThrowFileError(writeFailed, copy);
        }
        hash.addData(QByteArrayView(block.constData(), count));
        done += count;
        if (onProgress && expectedSize > 0) {
            onProgress(qMin(double(done) / double(expectedSize), 1.0));
        }
    }
    if (!copy.flush()) {
        ThrowFileError(writeFailed, copy);
    }
    copy.close();
    if (copy.error() != QFileDevice::NoError) {
        ThrowFileError(writeFailed, copy);
    }

    removeCopy.dismiss();
    return {QString::fromLatin1(hash.result().toHex()), done, copy.fileName()};
}

void RemoveStaleImportFiles(const QString& filesDir)
{
    const QDir directory(filesDir);
    const QStringList names = directory.entryList({QLatin1Char('*') + TempSuffix()}, QDir::Files);
    for (const QString& name : names) {
        QFile::remove(directory.filePath(name));
    }
}
