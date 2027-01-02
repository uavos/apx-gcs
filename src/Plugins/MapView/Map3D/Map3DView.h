/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2026, Aliaksei Stratsilatau <sa@uavos.com>
 * All rights reserved
 *
 * This file is part of APX Ground Control.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */
#pragma once

#include "Map3DScene.h"
#include "Map3DTerrain.h"

#include <QColor>
#include <QGeoCoordinate>
#include <QGeoRectangle>
#include <QMatrix4x4>
#include <QQuickRhiItem>
#include <QVector3D>
#include <QVector4D>
#include <QtCore>

// What the renderer draws of a frame. Made by the view in the GUI thread,
// copied by the renderer while that thread is held.
struct Map3DFrame
{
    QMatrix4x4 viewProj;     // scene to the view, heights scaled
    QMatrix4x4 viewProjFlat; // the same of a scene with heights scaled already
    QVector3D right;         // camera axes, scaled to the edges of the view
    QVector3D up;
    QVector3D forward;
    float nearPlane{1};
    float fog{};         // density
    float heightScale{1};

    struct Tile
    {
        map3d::TilePtr tile;
        float x, y; // north-west corner in the scene
        float size;
        quint8 parts; // quarters of it drawn, a bit each: north-west, north-east, south-west, south-east
    };
    QList<Tile> tiles;

    // lines: see Map3DView::LineVertexSize
    struct Lines
    {
        QByteArray vertices;
        quint32 revision{};
        QMatrix4x4 model;
    };
    enum { Route, Zones, Unit, Layers, LinesCount };
    Lines lines[LinesCount];

    // coloured triangles: see Map3DView::MeshVertexSize
    struct Mesh
    {
        QByteArray vertices;
        quint32 revision{};
        QMatrix4x4 model; // to the scene with heights scaled, when flat
        bool flat{};
        bool visible{};
    };
    enum { ZoneBodies, Curtain, Aircraft, Models, MeshCount };
    Mesh mesh[MeshCount];
};

// The 3D map: the ground in tiles of the map with heights, the mission, the aircraft.
// The camera looks at a point of the ground from a distance, turned and tilted around it.
class Map3DView : public QQuickRhiItem
{
    Q_OBJECT

    // the tiles loader: apx.tools.location
    Q_PROPERTY(QObject *tileLoader READ tileLoader WRITE setTileLoader NOTIFY tileLoaderChanged)
    // the mission to draw: Map3DScene
    Q_PROPERTY(QObject *scene READ scene WRITE setScene NOTIFY sceneChanged)
    // folder the heights are kept in
    Q_PROPERTY(QString cachePath READ cachePath WRITE setCachePath NOTIFY cachePathChanged)
    Q_PROPERTY(bool offline READ offline WRITE setOffline NOTIFY offlineChanged)
    Q_PROPERTY(bool relief READ relief WRITE setRelief NOTIFY reliefChanged)
    Q_PROPERTY(double exaggeration READ exaggeration WRITE setExaggeration NOTIFY exaggerationChanged)

    // camera
    Q_PROPERTY(QGeoCoordinate center READ center WRITE setCenter NOTIFY cameraChanged)
    Q_PROPERTY(double distance READ distance WRITE setDistance NOTIFY cameraChanged) // [m]
    Q_PROPERTY(double bearing READ bearing WRITE setBearing NOTIFY cameraChanged)    // [deg] looked along
    Q_PROPERTY(double tilt READ tilt WRITE setTilt NOTIFY cameraChanged)             // [deg] 0: down
    Q_PROPERTY(double zoomLevel READ zoomLevel NOTIFY cameraChanged) // of the flat map that shows as much
    // 0: free, 1: the aircraft is looked at, 2: and from behind. Switched on, the last one
    // brings the camera close behind the aircraft; turned with the mouse, it stays turned
    // so from the course. Ends when the view is dragged away
    Q_PROPERTY(int follow READ follow WRITE setFollow NOTIFY followChanged)

    // aircraft
    Q_PROPERTY(QGeoCoordinate unitCoordinate READ unitCoordinate WRITE setUnitCoordinate NOTIFY unitChanged)
    Q_PROPERTY(double unitHmsl READ unitHmsl WRITE setUnitHmsl NOTIFY unitChanged)
    Q_PROPERTY(double unitRoll READ unitRoll WRITE setUnitRoll NOTIFY unitChanged)
    Q_PROPERTY(double unitPitch READ unitPitch WRITE setUnitPitch NOTIFY unitChanged)
    Q_PROPERTY(double unitYaw READ unitYaw WRITE setUnitYaw NOTIFY unitChanged)
    Q_PROPERTY(bool unitVisible READ unitVisible WRITE setUnitVisible NOTIFY unitChanged)
    // the path flown is drawn: the one of the scene, written whether the view is there or not
    Q_PROPERTY(bool track READ track WRITE setTrack NOTIFY trackChanged)
    // its colour: that of the path on the flat map
    Q_PROPERTY(QColor trackColor READ trackColor WRITE setTrackColor NOTIFY trackChanged)

    // marks to put over the view: [{lat, lon, hmsl, title, kind, index, selected}],
    // kind is wp, rw or poi, index is of the item in its list of the mission;
    // rwe is the end of a runway, rwa the start of its approach, with its length in approach;
    // a waypoint the checks of the mission marked has alarm
    Q_PROPERTY(QVariantList labels READ labels NOTIFY labelsChanged)
    // another with every frame drawn from another place: project() gives other points
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)

public:
    explicit Map3DView(QQuickItem *parent = nullptr);

    // line vertex, 14 floats: this end, the other end,
    // side (-1, 1), 1 at the start and -1 at the end, width [px], dash [px], colour
    static constexpr int LineVertexSize = 14 * sizeof(float);
    // mesh vertex, 10 floats: position, normal, colour
    static constexpr int MeshVertexSize = 10 * sizeof(float);

    QObject *tileLoader() const { return m_terrain->loader(); }
    void setTileLoader(QObject *v);
    QObject *scene() const { return m_scene; }
    void setScene(QObject *v);
    QString cachePath() const { return m_cachePath; }
    void setCachePath(const QString &v);
    bool offline() const { return m_offline; }
    void setOffline(bool v);
    bool relief() const { return m_terrain->relief(); }
    void setRelief(bool v);
    double exaggeration() const { return m_exaggeration; }
    void setExaggeration(double v);

    QGeoCoordinate center() const;
    void setCenter(const QGeoCoordinate &v);
    double distance() const { return m_distance; }
    void setDistance(double v);
    double bearing() const { return m_bearing; }
    void setBearing(double v);
    double tilt() const { return m_tilt; }
    void setTilt(double v);
    double zoomLevel() const;
    int follow() const { return m_follow; }
    void setFollow(int v);

    QGeoCoordinate unitCoordinate() const { return m_unitCoordinate; }
    void setUnitCoordinate(const QGeoCoordinate &v);
    double unitHmsl() const { return m_unitHmsl; }
    void setUnitHmsl(double v);
    double unitRoll() const { return m_unitRoll; }
    void setUnitRoll(double v);
    double unitPitch() const { return m_unitPitch; }
    void setUnitPitch(double v);
    double unitYaw() const { return m_unitYaw; }
    void setUnitYaw(double v);
    bool unitVisible() const { return m_unitVisible; }
    void setUnitVisible(bool v);
    bool track() const { return m_track; }
    void setTrack(bool v);
    QColor trackColor() const { return m_trackColor; }
    void setTrackColor(const QColor &v);

    QVariantList labels() const { return m_labels; }
    int revision() const { return m_revision; }
    bool loading() const { return m_terrain->loading(); }

    // the view of the flat map: the same place, as much of it, turned the same
    Q_INVOKABLE void setView(const QGeoCoordinate &center, double zoomLevel, double bearing);
    // place of a point on the item: x, y, and z > 0 when it is in front of the camera
    Q_INVOKABLE QVector3D project(double lat, double lon, double hmsl) const;
    // the ground under a point of the item, not valid over the sky
    Q_INVOKABLE QGeoCoordinate coordinateAt(double x, double y);
    // the same of a level at a height above the sea: where a waypoint dragged at its altitude is
    Q_INVOKABLE QGeoCoordinate coordinateAtLevel(double x, double y, double hmsl);
    // The ground that is seen, as the flat map tells what it shows. Not to the horizon:
    // no farther from the point looked at than a few distances of the camera
    Q_INVOKABLE QGeoRectangle visibleArea();
    // height of the ground above the sea [m], NaN when it is not known yet
    Q_INVOKABLE double groundHeight(double lat, double lon);
    // The aircraft on the item: x, y, z > 0 when it is in front of the camera, and w is how
    // many times it is drawn bigger than it is, not to be lost from afar
    Q_INVOKABLE QVector4D unitMark();
    // everything is loaded anew: the renderer lost what it had
    Q_INVOKABLE void reload();
    // A line of another plugin, drawn in the scene as the lines of the mission are: a path
    // of coordinates with altitudes above the sea [m], kept above the ground. A line of the
    // same name is replaced, an empty path removes it
    Q_INVOKABLE void setLine(const QString &name, const QVariantList &path, const QColor &color, double width = 1.5);
    Q_INVOKABLE void removeLine(const QString &name);
    // Bodies of other plugins in the scene. The view knows nothing of what they are: a plugin
    // gives the shapes it has, and tells where a body of which shape is put.
    // A shape is a list of parts, each a map with
    //   points   the corners of its triangles, three numbers each: x to the right, y ahead,
    //            z up; the whole shape about 2 units across
    //   from     a point inside the part, three numbers: its sides look away from it
    //   shade    0..1, how light the part is in the colour of its body
    // A shape of the same name is replaced, an empty one removes it
    Q_INVOKABLE void setShape(const QString &name, const QVariantList &parts);
    // The bodies: a list of maps, each with shape, lat, lon, hmsl [m], yaw [deg], color and
    // scale (1 when not given). A body of scale 1 is as large as the aircraft of the unit is
    // drawn, whatever the distance. A list of the same name is replaced, an empty one
    // removes it
    Q_INVOKABLE void setModels(const QString &name, const QVariantList &list);

signals:
    void tileLoaderChanged();
    void sceneChanged();
    void cachePathChanged();
    void offlineChanged();
    void reliefChanged();
    void exaggerationChanged();
    void cameraChanged();
    void followChanged();
    void unitChanged();
    void trackChanged();
    void labelsChanged();
    void revisionChanged();
    void loadingChanged();
    // The view was clicked, not dragged: with the left button, with the right one.
    // The coordinate is of the ground there, not valid over the sky
    void clicked(QGeoCoordinate coordinate, QPointF point);
    void menuRequested(QGeoCoordinate coordinate, QPointF point);

protected:
    QQuickRhiItemRenderer *createRenderer() override;
    void updatePolish() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent *event) override;

private:
    friend class Map3DRenderer;

    Map3DTerrain *m_terrain;
    QPointer<Map3DScene> m_scene;
    QString m_cachePath;
    bool m_offline{};
    double m_exaggeration{1};

    // camera: the point looked at, in the plane of the map
    double m_tx{};
    double m_ty{};
    double m_targetH{}; // [m] its height
    bool m_targetValid{};
    double m_distance{3000};
    double m_bearing{};
    double m_tilt{55};
    int m_follow{};
    double m_followTurn{}; // [deg] looked from, off the course of the aircraft
    bool m_followCome{};   // the camera is on its way to its place behind the aircraft

    QGeoCoordinate m_unitCoordinate;
    double m_unitHmsl{};
    double m_unitRoll{};
    double m_unitPitch{};
    double m_unitYaw{};
    bool m_unitVisible{};
    bool m_track{true};
    QColor m_trackColor{0x37, 0x79, 0xC5};

    // the frame to draw, and what it was made of
    Map3DFrame m_frame;
    QList<quint64> m_dropped;
    double m_scale{1};   // metres of the scene of a metre of the plane
    QVector3D m_eye;     // in the scene with heights scaled
    float m_farPlane{};
    QMatrix4x4 m_lastViewProj;
    double m_frameTx{}; // the point the frame was drawn around
    double m_frameTy{};
    double m_frameDistance{1};
    double m_frameTargetH{};
    int m_revision{};
    QVariantList m_labels;

    QElapsedTimer m_clock;
    qint64 m_frameTime{};
    QTimer m_animTimer;
    QTimer m_routeTimer;
    // The point looked at is kept on the ground: when the view is left alone, it is moved
    // along the line of sight to where that meets the ground. The picture stays as it is
    QTimer m_settleTimer;
    bool m_settle{};
    bool m_eyeLifted{}; // the camera of the frame was kept above the ground
    void settle();

    // mission lines, from their own point of the plane
    double m_routeX{};
    double m_routeY{};
    void rebuildRoute();
    // the zones, apart: they stay as they are while the rest of the mission is changed
    double m_zonesX{};
    double m_zonesY{};
    void rebuildZones();
    QVariantList m_routeLabels;
    QVariantList m_zoneLabels;
    void publishLabels();

    // the path flown, as the scene has it
    struct TrackPoint
    {
        double x, y; // plane
        float h;     // [m] above the sea, NaN when not known
        float ground; // [m], NaN when not known
    };
    QList<TrackPoint> m_trackPoints;
    void readTrack(bool appended);
    double m_unitX{};
    double m_unitY{};
    bool m_unitDirty{};
    bool m_unitHeights{}; // heights loaded since the path was built
    void placeUnit();
    void rebuildUnit();
    double unitHeight();
    // the scale of the model of the aircraft at a place of the scene
    double unitScale(const QVector3D &pos) const;

    // lines of other plugins, from their own point of the plane
    struct Line
    {
        QList<TrackPoint> points;
        QColor color;
        float width;
    };
    QMap<QString, Line> m_layerLines;
    struct Model
    {
        QString shape;
        double x, y; // on the plane
        float h;     // above the sea [m]
        float yaw;   // [deg]
        float scale;
        QColor color;
    };
    QMap<QString, QList<Model>> m_models;
    QHash<QString, QByteArray> m_shapes; // vertices in shades of grey: coloured as a body is put
    void buildModels(double k, double ex);
    double m_layersX{};
    double m_layersY{};
    bool m_layersDirty{};
    bool m_layersHeights{};
    void rebuildLayers();

    void refresh();
    void prepare();

    // mouse
    enum Drag { None, Pan, Rotate };
    Drag m_drag{None};
    QPointF m_dragPos;
    QPointF m_pressPos;
    Qt::MouseButton m_pressButton{Qt::NoButton};
    bool m_dragged{};
    bool m_grabbed{};
    double m_grabX{};
    double m_grabY{};
    double m_grabH{};
    // the ground under a point of the item: its place in the plane and its height (scaled)
    bool pick(const QPointF &pos, double *mx, double *my, double *h);
    // the same of a level plane
    bool pickLevel(const QPointF &pos, double h, double *mx, double *my) const;
    QVector3D ray(const QPointF &pos) const;
    void clampCamera();
};
