#pragma once

#include <atomic>
#include <exception>
#include <functional>

#include <QString>

// 已经复制到 filesDir、还没有登记入库的文件
struct ImportedFile {
    QString hash; // 内容的 SHA-256，小写十六进制
    qint64 size = 0;
    QString tempFile;
};

class ImportCancelled : public std::exception {};

// 把 source（本机路径，或安卓的 content:// 地址原文）复制到 filesDir 下的临时文件，边复制边算 SHA-256。
// 可在后台线程里调用，不访问数据库。取消时抛 ImportCancelled，出错时抛 std::runtime_error（中文原因），
// 两种情况都不留下临时文件。onProgress 的参数在 0 到 1 之间，可能很频繁，由调用者限频。
ImportedFile CopyForImport(const QString& source, const QString& filesDir,
                           const std::function<void(double)>& onProgress,
                           const std::atomic<bool>& cancelRequested);

// 删掉导入中途退出时留下的临时文件，删不掉就忽略
void RemoveStaleImportFiles(const QString& filesDir);
