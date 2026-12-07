#ifndef SESSIONLOG_H
#define SESSIONLOG_H

#include <QDate>
#include <QFile>
#include <QString>

// 服务端日志文件：按日期写到 logs/server_yyyyMMdd.log
class SessionLog
{
public:
    explicit SessionLog(const QString &directory);

    void write(const QString &line);
    void flush();

    QString currentFile() const { return m_filePath; }
    QString directory() const { return m_directory; }

private:
    bool ensureOpen();
    void closeFile();

    QString m_directory;
    QString m_filePath;
    QFile m_file;
    QDate m_date;
};

#endif // SESSIONLOG_H
