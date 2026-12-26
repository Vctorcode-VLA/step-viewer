// 文件库的数据库连接，LibraryStore 和 MachiningStore 共用。只在 library/ 内部使用。
// 出错时抛 std::runtime_error，what() 是可以直接显示的中文原因。
#pragma once

#include <atomic>
#include <stdexcept>

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <QVariant>

[[noreturn]] inline void Throw(const QString& reason)
{
    throw std::runtime_error(reason.toStdString());
}

[[noreturn]] inline void ThrowDatabaseError(const QSqlError& error)
{
    Throw(QStringLiteral("文件库数据库出错：") + error.text());
}

// 一个数据库连接。析构时关闭并注销，构造 LibraryStore 中途抛错时也一样
class LibraryDatabase {
public:
    explicit LibraryDatabase(const QString& file)
    {
        static std::atomic<quint64> serial{0};
        m_name = QStringLiteral("step_library_%1").arg(++serial);
        m_connection = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_name);
        m_connection.setDatabaseName(file);
    }

    ~LibraryDatabase()
    {
        m_connection.close();
        m_connection = QSqlDatabase(); // removeDatabase 要求没有别的副本
        QSqlDatabase::removeDatabase(m_name);
    }

    LibraryDatabase(const LibraryDatabase&) = delete;
    LibraryDatabase& operator=(const LibraryDatabase&) = delete;

    void open()
    {
        if (!m_connection.open()) {
            ThrowDatabaseError(m_connection.lastError());
        }
    }

    QSqlQuery run(const QString& sql, const QVariantList& values = {}) const
    {
        QSqlQuery query(m_connection);
        if (!query.prepare(sql)) {
            ThrowDatabaseError(query.lastError());
        }
        for (const QVariant& value : values) {
            query.addBindValue(value);
        }
        if (!query.exec()) {
            ThrowDatabaseError(query.lastError());
        }
        return query;
    }

    // 查询结果逐行读取时出错（例如文件损坏），next() 只返回 false
    static bool next(QSqlQuery& query)
    {
        if (query.next()) {
            return true;
        }
        if (query.lastError().isValid()) {
            ThrowDatabaseError(query.lastError());
        }
        return false;
    }

    // 没有提交就离开作用域时回滚
    class Transaction {
    public:
        explicit Transaction(LibraryDatabase& database) : m_connection(database.m_connection)
        {
            if (!m_connection.transaction()) {
                ThrowDatabaseError(m_connection.lastError());
            }
        }

        ~Transaction()
        {
            if (!m_isCommitted) {
                m_connection.rollback();
            }
        }

        Transaction(const Transaction&) = delete;
        Transaction& operator=(const Transaction&) = delete;

        void commit()
        {
            if (!m_connection.commit()) {
                ThrowDatabaseError(m_connection.lastError());
            }
            m_isCommitted = true;
        }

    private:
        QSqlDatabase& m_connection;
        bool m_isCommitted = false;
    };

private:
    QString m_name;
    QSqlDatabase m_connection;
};
