#pragma once

#include <QByteArray>
#include <QStringList>
#include <QVector>

namespace smartpet {

struct FrameBatch
{
    QVector<QByteArray> frames;
    QStringList errors;
};

// Newline-delimited JSON framing. The framer keeps incomplete bytes between reads and
// returns every complete frame found in the newly appended chunk.
class MessageFramer
{
public:
    static constexpr int MaxFrameBytes = 64 * 1024;

    FrameBatch append(const QByteArray &chunk);
    void clear();
    QByteArray bufferedBytes() const { return m_buffer; }
    bool hasPartialFrame() const { return !m_buffer.isEmpty(); }

    static QByteArray encodeFrame(const QByteArray &json);

private:
    QByteArray m_buffer;
};

} // namespace smartpet
