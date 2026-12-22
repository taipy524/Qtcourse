#pragma once

#include "alarm_repository.h"

#include <QObject>

namespace smartpet {

class AlarmService : public QObject
{
    Q_OBJECT
public:
    explicit AlarmService(AlarmRepository *repository, QObject *parent = nullptr);

    // Persistent condition: creates one active alarm per dedupe key.
    int raiseCondition(const QString &dedupeKey, const QString &alarmType, const QString &title,
                       const QString &message, const QString &deviceId, const QString &source,
                       int petId = 0, const QString &severity = QStringLiteral("warning"));
    bool recoverCondition(const QString &dedupeKey, const QString &recoveredAt = QString());
    // Episodic event: immediately recorded as recovered (not ongoing), still unhandled.
    int reportEvent(const QString &alarmType, const QString &title, const QString &message,
                    const QString &deviceId, const QString &source, int petId = 0,
                    const QString &severity = QStringLiteral("warning"));
    void closeConditionsFromPreviousSession();

    bool acknowledge(int id, QString *error = nullptr);
    bool process(int id, const QString &note, QString *error = nullptr);
    bool get(int id, AlarmRecord *out, QString *error = nullptr) const;
    QVector<AlarmRecord> list(const AlarmFilter &filter, QString *error = nullptr) const;
    int activeCount() const;
    bool isActive(const QString &dedupeKey) const;

signals:
    void alarmsChanged();
    void activeCountChanged(int count);

private:
    void notifyChanged();

    AlarmRepository *m_repository = nullptr;
};

} // namespace smartpet
