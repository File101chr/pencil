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

#include "brushpreset.h"

#include <cmath>
#include <QPainter>
#include <QRadialGradient>
#include <QRandomGenerator>

namespace {

qreal clampReal(qreal v, qreal lo, qreal hi)
{
    return qBound(lo, v, hi);
}

} // namespace

bool BrushPreset::operator==(const BrushPreset& other) const
{
    return id == other.id
        && name == other.name
        && tipShape == other.tipShape
        && qFuzzyCompare(width + 1.0, other.width + 1.0)
        && qFuzzyCompare(minSizePercent + 1.0, other.minSizePercent + 1.0)
        && qFuzzyCompare(opacity + 1.0, other.opacity + 1.0)
        && qFuzzyCompare(feather + 1.0, other.feather + 1.0)
        && qFuzzyCompare(spacing + 1.0, other.spacing + 1.0)
        && qFuzzyCompare(roundness + 1.0, other.roundness + 1.0)
        && qFuzzyCompare(angle + 1.0, other.angle + 1.0)
        && qFuzzyCompare(angleJitter + 1.0, other.angleJitter + 1.0)
        && qFuzzyCompare(scatter + 1.0, other.scatter + 1.0)
        && qFuzzyCompare(sizeJitter + 1.0, other.sizeJitter + 1.0)
        && sizeByPressure == other.sizeByPressure
        && opacityByPressure == other.opacityByPressure
        && rotateToStroke == other.rotateToStroke
        && antiAliasing == other.antiAliasing
        && isBuiltIn == other.isBuiltIn;
}

QString BrushPreset::tipShapeName(TipShape shape)
{
    switch (shape)
    {
    case TipShape::Round:        return QObject::tr("Round");
    case TipShape::Square:       return QObject::tr("Square");
    case TipShape::SoftAirbrush: return QObject::tr("Soft Airbrush");
    case TipShape::Bristle:      return QObject::tr("Bristle");
    case TipShape::Chalk:        return QObject::tr("Chalk");
    case TipShape::Stipple:      return QObject::tr("Stipple");
    }
    return QObject::tr("Round");
}

QJsonObject BrushPreset::toJson() const
{
    QJsonObject obj;
    obj["id"] = id;
    obj["name"] = name;
    obj["tipShape"] = static_cast<int>(tipShape);
    obj["width"] = width;
    obj["minSizePercent"] = minSizePercent;
    obj["opacity"] = opacity;
    obj["feather"] = feather;
    obj["spacing"] = spacing;
    obj["roundness"] = roundness;
    obj["angle"] = angle;
    obj["angleJitter"] = angleJitter;
    obj["scatter"] = scatter;
    obj["sizeJitter"] = sizeJitter;
    obj["sizeByPressure"] = sizeByPressure;
    obj["opacityByPressure"] = opacityByPressure;
    obj["rotateToStroke"] = rotateToStroke;
    obj["antiAliasing"] = antiAliasing;
    obj["isBuiltIn"] = isBuiltIn;
    return obj;
}

BrushPreset BrushPreset::fromJson(const QJsonObject& obj)
{
    BrushPreset p;
    p.id = obj["id"].toString();
    p.name = obj["name"].toString(QStringLiteral("Brush"));
    p.tipShape = static_cast<TipShape>(qBound(0, obj["tipShape"].toInt(0), 5));
    p.width = clampReal(obj["width"].toDouble(24.0), 1.0, 200.0);
    p.minSizePercent = clampReal(obj["minSizePercent"].toDouble(0.0), 0.0, 100.0);
    p.opacity = clampReal(obj["opacity"].toDouble(100.0), 1.0, 100.0);
    p.feather = clampReal(obj["feather"].toDouble(20.0), 0.0, 100.0);
    p.spacing = clampReal(obj["spacing"].toDouble(12.0), 1.0, 200.0);
    p.roundness = clampReal(obj["roundness"].toDouble(100.0), 10.0, 100.0);
    p.angle = clampReal(obj["angle"].toDouble(0.0), 0.0, 360.0);
    p.angleJitter = clampReal(obj["angleJitter"].toDouble(0.0), 0.0, 100.0);
    p.scatter = clampReal(obj["scatter"].toDouble(0.0), 0.0, 200.0);
    p.sizeJitter = clampReal(obj["sizeJitter"].toDouble(0.0), 0.0, 100.0);
    p.sizeByPressure = obj["sizeByPressure"].toBool(true);
    p.opacityByPressure = obj["opacityByPressure"].toBool(true);
    p.rotateToStroke = obj["rotateToStroke"].toBool(false);
    p.antiAliasing = obj["antiAliasing"].toBool(true);
    p.isBuiltIn = obj["isBuiltIn"].toBool(false);
    return p;
}

QImage BrushPreset::renderDabImage(const QColor& color, qreal size, qreal opacity01, qreal angleDeg) const
{
    const qreal clampedSize = qMax(1.0, size);
    const qreal clampedOpacity = clampReal(opacity01, 0.0, 1.0);
    const qreal roundFactor = clampReal(roundness / 100.0, 0.1, 1.0);
    const int dim = qMax(4, static_cast<int>(std::ceil(clampedSize)) + 4);

    QImage img(dim, dim, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, antiAliasing);
    painter.setPen(Qt::NoPen);

    const QPointF center(dim * 0.5, dim * 0.5);
    painter.translate(center);
    if (!qFuzzyIsNull(angleDeg))
    {
        painter.rotate(angleDeg);
    }
    if (roundFactor < 0.999)
    {
        painter.scale(1.0, roundFactor);
    }

    QColor c = color;
    c.setAlphaF(clampedOpacity);

    const qreal radius = clampedSize * 0.5;
    const qreal featherRatio = clampReal(feather / 100.0, 0.0, 1.0);

    switch (tipShape)
    {
    case TipShape::Round:
    {
        if (featherRatio <= 0.01)
        {
            painter.setBrush(c);
            painter.drawEllipse(QPointF(0, 0), radius, radius);
        }
        else
        {
            QRadialGradient grad(QPointF(0, 0), radius);
            QColor edge = c;
            edge.setAlphaF(0.0);
            const qreal hardStop = qMax(0.0, 1.0 - featherRatio);
            grad.setColorAt(0.0, c);
            if (hardStop > 0.01)
            {
                grad.setColorAt(hardStop * 0.9, c);
            }
            grad.setColorAt(1.0, edge);
            painter.setBrush(grad);
            painter.drawEllipse(QPointF(0, 0), radius, radius);
        }
        break;
    }
    case TipShape::Square:
    {
        painter.setBrush(c);
        painter.drawRect(QRectF(-radius, -radius, clampedSize, clampedSize));
        break;
    }
    case TipShape::SoftAirbrush:
    {
        QRadialGradient grad(QPointF(0, 0), radius);
        QColor mid = c;
        mid.setAlphaF(clampedOpacity * 0.35);
        QColor edge = c;
        edge.setAlphaF(0.0);
        grad.setColorAt(0.0, c);
        grad.setColorAt(0.45, mid);
        grad.setColorAt(1.0, edge);
        painter.setBrush(grad);
        painter.drawEllipse(QPointF(0, 0), radius, radius);
        break;
    }
    case TipShape::Bristle:
    {
        QRandomGenerator rng(1337);
        const int strandCount = qBound(8, static_cast<int>(clampedSize * 0.9), 28);
        for (int i = 0; i < strandCount; ++i)
        {
            const qreal a = rng.generateDouble() * 2.0 * M_PI;
            const qreal r = std::sqrt(rng.generateDouble()) * (radius * 0.85);
            const qreal sx = std::cos(a) * r;
            const qreal sy = std::sin(a) * r;
            const qreal strandR = qMax(0.8, clampedSize * (0.07 + rng.generateDouble() * 0.1));
            QColor sc = c;
            sc.setAlphaF(clampedOpacity * (0.45 + 0.55 * rng.generateDouble()));
            painter.setBrush(sc);
            painter.drawEllipse(QPointF(sx, sy), strandR, strandR);
        }
        break;
    }
    case TipShape::Chalk:
    {
        QRandomGenerator rng(4242);
        const int grainCount = qBound(14, static_cast<int>(clampedSize * 1.4), 48);
        for (int i = 0; i < grainCount; ++i)
        {
            const qreal gx = (rng.generateDouble() * 2.0 - 1.0) * radius * 0.85;
            const qreal gy = (rng.generateDouble() * 2.0 - 1.0) * radius * 0.85;
            if (gx * gx + gy * gy > radius * radius) continue;
            const qreal gw = qMax(1.0, clampedSize * (0.08 + rng.generateDouble() * 0.14));
            QColor gc = c;
            gc.setAlphaF(clampedOpacity * (0.3 + 0.65 * rng.generateDouble()));
            painter.setBrush(gc);
            painter.drawRect(QRectF(gx - gw * 0.5, gy - gw * 0.5, gw, gw));
        }
        break;
    }
    case TipShape::Stipple:
    {
        QRandomGenerator rng(9001);
        const int dotCount = qBound(5, static_cast<int>(clampedSize * 0.45), 16);
        for (int i = 0; i < dotCount; ++i)
        {
            const qreal a = rng.generateDouble() * 2.0 * M_PI;
            const qreal r = std::sqrt(rng.generateDouble()) * radius * 0.85;
            const qreal dx = std::cos(a) * r;
            const qreal dy = std::sin(a) * r;
            const qreal dr = qMax(0.8, clampedSize * (0.08 + rng.generateDouble() * 0.14));
            QColor dc = c;
            dc.setAlphaF(clampedOpacity * (0.5 + 0.5 * rng.generateDouble()));
            painter.setBrush(dc);
            painter.drawEllipse(QPointF(dx, dy), dr, dr);
        }
        break;
    }
    }

    painter.end();
    return img;
}

QPixmap BrushPreset::renderStrokePreview(int previewWidth,
                                         int previewHeight,
                                         const QColor& strokeColor,
                                         const QColor& bgColor) const
{
    QPixmap pm(previewWidth, previewHeight);
    pm.fill(bgColor);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, antiAliasing);

    const qreal padX = 14.0;
    const qreal spanX = qMax(10.0, previewWidth - 2.0 * padX);
    const qreal midY = previewHeight * 0.5;
    const qreal ampY = previewHeight * 0.28;

    const qreal displayWidth = qBound(3.0, width * 0.45, previewHeight * 0.65);
    const qreal stepPx = qMax(1.0, displayWidth * (spacing / 100.0));
    const int steps = qBound(12, static_cast<int>(spanX / stepPx), 160);

    QRandomGenerator rng(777);

    QPointF prevPt(padX, midY);
    for (int i = 0; i <= steps; ++i)
    {
        const qreal t = static_cast<qreal>(i) / steps;
        const qreal x = padX + t * spanX;
        const qreal y = midY - std::sin(t * 2.0 * M_PI) * ampY;
        QPointF pt(x, y);

        // Smooth pressure bell curve (0.2 -> 1.0 -> 0.2)
        const qreal pressure = 0.2 + 0.8 * std::sin(t * M_PI);

        const qreal minFactor = clampReal(minSizePercent / 100.0, 0.0, 1.0);
        const qreal pressureSize = sizeByPressure ? (minFactor + (1.0 - minFactor) * pressure) : 1.0;
        const qreal jitterSize = sizeJitter > 0.0
            ? (1.0 - (sizeJitter / 100.0) * rng.generateDouble() * 0.7)
            : 1.0;
        const qreal dabSize = qMax(1.5, displayWidth * pressureSize * jitterSize);

        const qreal baseOp = clampReal(opacity / 100.0, 0.01, 1.0);
        const qreal dabOp = baseOp * (opacityByPressure ? pressure : 1.0);

        qreal dabAngle = angle;
        if (rotateToStroke && i > 0)
        {
            const QPointF delta = pt - prevPt;
            dabAngle += std::atan2(delta.y(), delta.x()) * 180.0 / M_PI;
        }
        if (angleJitter > 0.0)
        {
            dabAngle += (rng.generateDouble() * 2.0 - 1.0) * 180.0 * (angleJitter / 100.0);
        }

        if (scatter > 0.0)
        {
            const qreal maxOffset = displayWidth * (scatter / 100.0) * 0.5;
            pt.rx() += (rng.generateDouble() * 2.0 - 1.0) * maxOffset;
            pt.ry() += (rng.generateDouble() * 2.0 - 1.0) * maxOffset;
        }

        const QImage dab = renderDabImage(strokeColor, dabSize, dabOp, dabAngle);
        p.drawImage(QPointF(pt.x() - dab.width() * 0.5, pt.y() - dab.height() * 0.5), dab);

        prevPt = QPointF(x, y);
    }

    p.end();
    return pm;
}
