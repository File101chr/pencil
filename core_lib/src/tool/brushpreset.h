/*

Pencil2D - Traditional Animation Software
Copyright (C) 2005-2007 Patrick Corrieri & Pascal Naidon
Copyright (C) 2012-2020 Matthew Chiawen Chang

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; version 2 of the License.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

*/

#ifndef BRUSHPRESET_H
#define BRUSHPRESET_H

#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QPixmap>
#include <QString>

struct BrushPreset
{
    enum class TipShape
    {
        Round = 0,
        Square = 1,
        SoftAirbrush = 2,
        Bristle = 3,
        Chalk = 4,
        Stipple = 5
    };

    QString id;
    QString name = QStringLiteral("Pen");
    TipShape tipShape = TipShape::Round;

    qreal width = 24.0;
    qreal minSizePercent = 0.0;      // 0..100
    qreal opacity = 100.0;           // 1..100
    qreal feather = 20.0;            // 0..100
    qreal spacing = 12.0;            // 1..200 (% of width)
    qreal roundness = 100.0;         // 10..100 (%)
    qreal angle = 0.0;               // 0..360 (deg)
    qreal angleJitter = 0.0;         // 0..100 (%)
    qreal scatter = 0.0;             // 0..200 (% of width)
    qreal sizeJitter = 0.0;          // 0..100 (%)

    bool sizeByPressure = true;
    bool opacityByPressure = true;
    bool rotateToStroke = false;
    bool antiAliasing = true;
    bool isBuiltIn = false;

    bool operator==(const BrushPreset& other) const;
    bool operator!=(const BrushPreset& other) const { return !(*this == other); }

    QJsonObject toJson() const;
    static BrushPreset fromJson(const QJsonObject& obj);

    static QString tipShapeName(TipShape shape);

    QImage renderDabImage(const QColor& color, qreal size, qreal opacity01, qreal angleDeg) const;
    QPixmap renderStrokePreview(int previewWidth = 180,
                                int previewHeight = 36,
                                const QColor& strokeColor = QColor(225, 225, 225),
                                const QColor& bgColor = QColor(34, 34, 34)) const;
};

#endif // BRUSHPRESET_H
