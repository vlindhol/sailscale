/*
 * StatusModel - Exposes status properties for QML binding
 *
 * A thin wrapper that could aggregate multiple status sources.
 * Currently just forwards from SailscaleController.
 */

#ifndef STATUSMODEL_H
#define STATUSMODEL_H

#include <QObject>

class StatusModel : public QObject
{
    Q_OBJECT

public:
    explicit StatusModel(QObject *parent = nullptr);
};

#endif // STATUSMODEL_H
