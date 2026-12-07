/*
 * PeerModel - List model for tailnet peers
 *
 * Provides a QAbstractListModel for displaying peers in a ListView.
 */

#ifndef PEERMODEL_H
#define PEERMODEL_H

#include <QAbstractListModel>
#include <QVariantList>

class SailscaleController;

class PeerModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum PeerRoles {
        NameRole = Qt::UserRole + 1,
        IPsRole,
        OnlineRole,
        IsExitNodeRole
    };

    explicit PeerModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const;

public slots:
    void updateFromStatus();
    void setPeers(const QVariantList &peers);

signals:
    void countChanged();

private:
    struct Peer {
        QString name;
        QStringList ips;
        bool online;
        bool isExitNode;
    };

    QList<Peer> m_peers;
};

#endif // PEERMODEL_H
