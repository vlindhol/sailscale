/*
 * PeerModel - List model for tailnet peers
 */

#include "peermodel.h"
#include "sailscalecontroller.h"

PeerModel::PeerModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int PeerModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) return 0;
    return m_peers.count();
}

QVariant PeerModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_peers.count())
        return QVariant();

    const Peer &peer = m_peers.at(index.row());

    switch (role) {
    case NameRole:
        return peer.name;
    case IPsRole:
        return peer.ips;
    case OnlineRole:
        return peer.online;
    case IsExitNodeRole:
        return peer.isExitNode;
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> PeerModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles[NameRole] = "name";
    roles[IPsRole] = "ips";
    roles[OnlineRole] = "online";
    roles[IsExitNodeRole] = "isExitNode";
    return roles;
}

int PeerModel::count() const
{
    return m_peers.count();
}

void PeerModel::updateFromStatus()
{
    // This slot is connected to SailscaleController::statusChanged
    // The actual peer data is set via setPeers()
}

void PeerModel::setPeers(const QVariantList &peers)
{
    beginResetModel();
    m_peers.clear();

    for (const QVariant &peerVar : peers) {
        QVariantMap peerMap = peerVar.toMap();
        Peer peer;
        peer.name = peerMap.value(QStringLiteral("name")).toString();
        peer.ips = peerMap.value(QStringLiteral("ips")).toStringList();
        peer.online = peerMap.value(QStringLiteral("online")).toBool();
        peer.isExitNode = peerMap.value(QStringLiteral("exitNode")).toBool() ||
                          peerMap.value(QStringLiteral("exitNodeOption")).toBool();
        m_peers.append(peer);
    }

    endResetModel();
    emit countChanged();
}
