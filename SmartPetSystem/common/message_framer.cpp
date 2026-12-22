#include "message_framer.h"

namespace smartpet {

FrameBatch MessageFramer::append(const QByteArray &chunk)
{
    FrameBatch batch;
    if (!chunk.isEmpty())
        m_buffer.append(chunk);

    while (true) {
        const int newline = m_buffer.indexOf('\n');
        if (newline < 0)
            break;

        QByteArray line = m_buffer.left(newline);
        m_buffer.remove(0, newline + 1);
        line = line.trimmed();
        if (line.isEmpty())
            continue;

        if (line.size() > MaxFrameBytes) {
            batch.errors << QStringLiteral("frame too large (%1 bytes)").arg(line.size());
            continue;
        }
        batch.frames.append(line);
    }

    // A peer must not be able to grow an unterminated buffer without bound.
    if (m_buffer.size() > MaxFrameBytes) {
        batch.errors << QStringLiteral("unterminated frame exceeded %1 bytes; buffer dropped").arg(MaxFrameBytes);
        m_buffer.clear();
    }
    return batch;
}

void MessageFramer::clear()
{
    m_buffer.clear();
}

QByteArray MessageFramer::encodeFrame(const QByteArray &json)
{
    QByteArray frame = json.trimmed();
    frame.append('\n');
    return frame;
}

} // namespace smartpet
