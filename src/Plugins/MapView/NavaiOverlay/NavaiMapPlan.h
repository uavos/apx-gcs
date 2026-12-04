#pragma once

#include <Fact/Fact.h>

#include <QAbstractListModel>
#include <QGeoCoordinate>
#include <QGeoPolygon>
#include <QtCore>

#include "NavaiMapGrid.h"

// The plan of a map to build on board: a zone drawn on the map and the
// settings of navai's map downloader. Nothing is downloaded here: the plan
// is the zone, the FOV, the overlap and the altitudes, and it goes to the
// board through the autopilot, as parameters of the node of the companion
// computer (NavaiOverlay writes them). The board lays the tiles over the zone
// itself and downloads the map in the background. The plan can also be saved
// to a file. The board reports how far its map is; while the map is not ready
// NAVAI is not to be started.
class NavaiMapPlan : public Fact
{
    Q_OBJECT
    Q_PROPERTY(QAbstractListModel *pointsModel READ pointsModel CONSTANT)
    Q_PROPERTY(QGeoPolygon polygon READ polygon NOTIFY polygonChanged)
    Q_PROPERTY(QGeoCoordinate labelCoordinate READ labelCoordinate NOTIFY polygonChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY summaryChanged)
    Q_PROPERTY(int downloadPercent READ downloadPercent NOTIFY downloadPercentChanged)

public:
    explicit NavaiMapPlan(Fact *parent);

    Fact *f_scales;
    Fact *f_camera;
    Fact *f_fov;
    Fact *f_overlap;
    Fact *f_points;

    Fact *f_zone;
    Fact *f_remove;
    Fact *f_send;
    Fact *f_save;

    Q_INVOKABLE void setZone(const QVariantList &coordinates);
    Q_INVOKABLE void addPoint(QGeoCoordinate c, int n = -1);
    Q_INVOKABLE void removePoint(int n);

    QAbstractListModel *pointsModel() const { return m_pointsModel; }
    QGeoPolygon polygon() const { return m_polygon; }
    // Lower right corner of the zone, the text is written under it.
    QGeoCoordinate labelCoordinate() const;
    QString summary() const { return m_summary; }

    // The map download of the board as the autopilot telemetry carries it
    // (est.usr.u1): 0 is not downloading, 1 to 100 the percent done.
    int downloadPercent() const { return m_downloadPercent; }
    void setDownloadPercent(int percent);

    // What the board gets of the plan: the zone, the altitudes, the camera.
    // The vertices are rounded the way the node hands them to the board
    // (a float32 written with six decimals, about 0.1 m), and the tiles shown
    // here are laid over that zone: the board lays the same ones.
    QList<QGeoCoordinate> zone() const;
    QList<double> altitudes() const;
    double fovDeg() const { return f_fov->value().toDouble(); }
    double overlap() const { return f_overlap->value().toDouble(); }
    // True when there is a plan the board can take; says why when not.
    bool planIsSendable() const;

    // The most the parameters of the node hold (navai's node-config.json).
    static constexpr int kMaxVertices = 20;
    static constexpr int kMaxScales = 6;

    // The tiles of every scale, lowest altitude first; empty without a zone.
    const QVector<NavaiScalePlan> &scales() const { return _scales; }
    // Colour of a scale on the map and in the summary, the palette of navai's map GUI.
    static QString scaleColor(int index);

signals:
    void zoneRequested();
    // "Download": the plan is to be written to the node of the board.
    void sendRequested();
    void polygonChanged();
    void summaryChanged();
    void downloadPercentChanged();
    void planChanged();

private slots:
    void updateCamera();
    void updatePolygon();
    void updatePlan();
    void send();
    void save();

private:
    QJsonObject toPlanJson() const;

    QAbstractListModel *m_pointsModel;
    QGeoPolygon m_polygon;
    QString m_summary;

    QVector<NavaiScalePlan> _scales;
    qint64 _tilesCount = 0;

    int m_downloadPercent = 0;
};
