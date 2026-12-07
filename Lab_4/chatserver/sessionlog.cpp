#include "sessionlog.h"

#include <QDir>
#include <QTextStream>

SessionLog::SessionLog(const QString &directory)
    : m_directory(directory)
{
}

void SessionLog::write(const QString &line)
{
    if (!ensureOpen())
        return;

    m_file.write(line.toUtf8());
    m_file.write("\n");
}

void SessionLog::flush()
{
    if (m_file.isOpen())
        m_file.flush();
}

bool SessionLog::ensureOpen()
{
    const QDate today = QDate::currentDate();
    if (m_file.isOpen() && m_date == today)
        return true;

    closeFile();

    if (!QDir().mkpath(m_directory))
        return false;

    m_date = today;
    m_filePath = QStringLiteral("%1/server_%2.log")
                     .arg(m_directory, today.toString(QStringLiteral("yyyyMMdd")));
    m_file.setFileName(m_filePath);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return false;

    return true;
}

void SessionLog::closeFile()
{
    if (m_file.isOpen())
        m_file.close();
}
