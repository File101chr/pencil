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

#include "brushtool.h"
#include "brushpresetmanager.h"

#include <cmath>
#include <QSettings>
#include <QPixmap>
#include <QPainter>
#include <QColor>
#include <QRandomGenerator>

#include "beziercurve.h"
#include "vectorimage.h"
#include "editor.h"
#include "colormanager.h"
#include "layermanager.h"
#include "viewmanager.h"
#include "selectionmanager.h"
#include "undoredomanager.h"
#include "scribblearea.h"
#include "pointerevent.h"


BrushTool::BrushTool(QObject* parent) : StrokeTool(parent)
{
}

ToolType BrushTool::type() const
{
    return BRUSH;
}

void BrushTool::loadSettings()
{
    StrokeTool::loadSettings();

    mPropertyUsed[StrokeToolProperties::WIDTH_VALUE] = { Layer::BITMAP, Layer::VECTOR };
    mPropertyUsed[StrokeToolProperties::FEATHER_VALUE] = { Layer::BITMAP };
    mPropertyUsed[StrokeToolProperties::PRESSURE_ENABLED] = { Layer::BITMAP, Layer::VECTOR };
    mPropertyUsed[StrokeToolProperties::INVISIBILITY_ENABLED] = { Layer::VECTOR };
    mPropertyUsed[StrokeToolProperties::STABILIZATION_VALUE] = { Layer::BITMAP, Layer::VECTOR };

    QSettings pencilSettings(PENCIL2D, PENCIL2D);

    QHash<int, PropertyInfo> info;
    info[StrokeToolProperties::WIDTH_VALUE] = { WIDTH_MIN, WIDTH_MAX, 24.0 };
    info[StrokeToolProperties::FEATHER_VALUE] = { FEATHER_MIN, FEATHER_MAX, 48.0 };
    info[StrokeToolProperties::FEATHER_ENABLED] = true;
    info[StrokeToolProperties::PRESSURE_ENABLED] = true;
    info[StrokeToolProperties::INVISIBILITY_ENABLED] = false;
    info[StrokeToolProperties::STABILIZATION_VALUE] = { StabilizationLevel::NONE, StabilizationLevel::MAXIMUM, StabilizationLevel::STRONG } ;

    toolProperties().insertProperties(info);
    toolProperties().loadFrom(typeName(), pencilSettings);

    if (toolProperties().requireMigration(pencilSettings, ToolProperties::VERSION_1)) {
        toolProperties().setBaseValue(StrokeToolProperties::WIDTH_VALUE, pencilSettings.value("brushWidth", 24.0).toReal());
        toolProperties().setBaseValue(StrokeToolProperties::FEATHER_VALUE, pencilSettings.value("brushFeather", 48.0).toReal());
        toolProperties().setBaseValue(StrokeToolProperties::PRESSURE_ENABLED, pencilSettings.value("brushPressure", true).toBool());
        toolProperties().setBaseValue(StrokeToolProperties::INVISIBILITY_ENABLED, pencilSettings.value("brushInvisibility", false).toBool());
        toolProperties().setBaseValue(StrokeToolProperties::STABILIZATION_VALUE, pencilSettings.value("brushLineStabilization", StabilizationLevel::STRONG).toInt());

        pencilSettings.remove("brushWidth");
        pencilSettings.remove("brushFeather");
        pencilSettings.remove("brushPressure");
        pencilSettings.remove("brushInvisibility");
        pencilSettings.remove("brushLineStabilization");
    }

    mQuickSizingProperties.insert(Qt::ShiftModifier, StrokeToolProperties::WIDTH_VALUE);
    mQuickSizingProperties.insert(Qt::ControlModifier, StrokeToolProperties::FEATHER_VALUE);

    BrushPresetManager* presetMgr = BrushPresetManager::instance();
    connect(presetMgr, &BrushPresetManager::activePresetChanged, this, &BrushTool::applyPreset, Qt::UniqueConnection);
    // Only remember the preset here: applying it would overwrite the saved width
    mActivePreset = presetMgr->activePreset();
}

void BrushTool::applyPreset(const BrushPreset& preset)
{
    mApplyingPreset = true;
    mActivePreset = preset;

    // Presets are for bitmap brushes; vector layers keep their own settings
    Layer* layer = mEditor ? mEditor->layers()->currentLayer() : nullptr;
    if (layer && layer->type() == Layer::VECTOR)
    {
        mApplyingPreset = false;
        return;
    }
    setWidth(preset.width);
    setFeather(preset.feather);
    setPressureEnabled(preset.sizeByPressure);
    mApplyingPreset = false;
}

QCursor BrushTool::cursor()
{
    if (mEditor->preference()->isOn(SETTING::TOOL_CURSOR))
    {
        return QCursor(QPixmap(":icons/general/cursor-brush.svg"), 4, 14);
    }
    return QCursor(QPixmap(":icons/general/cross.png"), 10, 10);
}

void BrushTool::pointerPressEvent(PointerEvent *event)
{
    mInterpolator.pointerPressEvent(event);
    if (handleQuickSizing(event)) {
        return;
    }

    mMouseDownPoint = getCurrentPoint();
    mLastBrushPoint = getCurrentPoint();

    startStroke(event->inputType());

    StrokeTool::pointerPressEvent(event);
}

void BrushTool::pointerMoveEvent(PointerEvent* event)
{
    mInterpolator.pointerMoveEvent(event);
    if (handleQuickSizing(event)) {
        return;
    }

    if (event->buttons() & Qt::LeftButton && event->inputType() == mCurrentInputType)
    {
        mCurrentPressure = mInterpolator.getPressure();
        drawStroke();
        if (mSettings.stabilizerLevel() != mInterpolator.getStabilizerLevel())
        {
            mInterpolator.setStabilizerLevel(mSettings.stabilizerLevel());
        }
    }

    StrokeTool::pointerMoveEvent(event);
}

void BrushTool::pointerReleaseEvent(PointerEvent *event)
{
    mInterpolator.pointerReleaseEvent(event);
    if (handleQuickSizing(event)) {
        return;
    }

    if (event->inputType() != mCurrentInputType) return;

    Layer* layer = mEditor->layers()->currentLayer();
    mEditor->backup(typeName());

    qreal distance = QLineF(getCurrentPoint(), mMouseDownPoint).length();
    if (distance < 1)
    {
        paintAt(mMouseDownPoint);
    }
    else
    {
        drawStroke();
    }

    if (layer->type() == Layer::VECTOR) {
        paintVectorStroke(layer);
    }

    endStroke();

    StrokeTool::pointerReleaseEvent(event);
}

// draw a single paint dab at the given location
void BrushTool::paintAt(QPointF point)
{
    Layer* layer = mEditor->layers()->currentLayer();
    if (layer->type() == Layer::BITMAP)
    {
        BrushPreset dabPreset = mActivePreset;
        dabPreset.feather = mSettings.feather();

        const bool useSizePressure = mSettings.pressureEnabled();
        const qreal minFactor = qBound(0.0, dabPreset.minSizePercent / 100.0, 1.0);
        const qreal sizePressure = useSizePressure ? (minFactor + (1.0 - minFactor) * mCurrentPressure) : 1.0;
        const qreal brushWidth = qMax(1.0, mSettings.width() * sizePressure);
        mCurrentWidth = brushWidth;

        const qreal baseOp = qBound(0.01, dabPreset.opacity / 100.0, 1.0);
        const qreal opacity = baseOp * (dabPreset.opacityByPressure ? mCurrentPressure : 1.0);

        mScribbleArea->drawBrushPresetDab(point,
                                          brushWidth,
                                          opacity,
                                          dabPreset.angle,
                                          dabPreset,
                                          mEditor->color()->frontColor(),
                                          QPainter::CompositionMode_SourceOver);
    }
}

void BrushTool::drawStroke()
{
    StrokeTool::drawStroke();
    QList<QPointF> p = mInterpolator.interpolateStroke();

    Layer* layer = mEditor->layers()->currentLayer();

    if (layer->type() == Layer::BITMAP)
    {
        BrushPreset dabPreset = mActivePreset;
        dabPreset.feather = mSettings.feather();

        const bool useSizePressure = mSettings.pressureEnabled();
        const qreal minFactor = qBound(0.0, dabPreset.minSizePercent / 100.0, 1.0);
        const qreal sizePressure = useSizePressure ? (minFactor + (1.0 - minFactor) * mCurrentPressure) : 1.0;
        const qreal brushWidth = qMax(1.0, mSettings.width() * sizePressure);
        mCurrentWidth = brushWidth;

        const qreal baseOp = qBound(0.01, dabPreset.opacity / 100.0, 1.0);
        const qreal opacity = baseOp * (dabPreset.opacityByPressure ? mCurrentPressure : 1.0);

        const qreal spacingRatio = qBound(0.01, dabPreset.spacing / 100.0, 2.0);
        const qreal brushStep = qMax(1.0, brushWidth * spacingRatio);

        QPointF a = mLastBrushPoint;
        QPointF b = getCurrentPoint();

        qreal distance = QLineF(b, a).length();
        int steps = static_cast<int>(distance / brushStep);
        if (steps <= 0)
        {
            return;
        }

        const qreal strokeAngle = std::atan2(b.y() - a.y(), b.x() - a.x()) * 180.0 / M_PI;
        auto* rng = QRandomGenerator::global();

        for (int i = 0; i < steps; i++)
        {
            QPointF point = a + (i + 1) * brushStep * (b - a) / distance;

            if (dabPreset.scatter > 0.0)
            {
                const qreal maxOffset = brushWidth * (dabPreset.scatter / 100.0) * 0.5;
                point.rx() += (rng->generateDouble() * 2.0 - 1.0) * maxOffset;
                point.ry() += (rng->generateDouble() * 2.0 - 1.0) * maxOffset;
            }

            qreal dabWidth = brushWidth;
            if (dabPreset.sizeJitter > 0.0)
            {
                const qreal jitter = 1.0 - (dabPreset.sizeJitter / 100.0) * rng->generateDouble() * 0.7;
                dabWidth = qMax(1.0, brushWidth * jitter);
            }

            qreal dabAngle = dabPreset.angle;
            if (dabPreset.rotateToStroke)
            {
                dabAngle += strokeAngle;
            }
            if (dabPreset.angleJitter > 0.0)
            {
                dabAngle += (rng->generateDouble() * 2.0 - 1.0) * 180.0 * (dabPreset.angleJitter / 100.0);
            }

            mScribbleArea->drawBrushPresetDab(point,
                                              dabWidth,
                                              opacity,
                                              dabAngle,
                                              dabPreset,
                                              mEditor->color()->frontColor(),
                                              QPainter::CompositionMode_SourceOver);
            if (i == (steps - 1))
            {
                mLastBrushPoint = a + steps * brushStep * (b - a) / distance;
            }
        }

        // Line visualizer
        // for debugging
//        QPainterPath tempPath;

//        QPointF mappedMousePos = mEditor->view()->mapScreenToCanvas(strokeManager()->getMousePos());
//        tempPath.moveTo(getCurrentPoint());
//        tempPath.lineTo(mappedMousePos);

//        QPen pen( Qt::black,
//                   1,
//                   Qt::SolidLine,
//                   Qt::RoundCap,
//                   Qt::RoundJoin );
//        mScribbleArea->drawPolyline(tempPath, pen, true);

    }
    else if (layer->type() == Layer::VECTOR)
    {
        qreal pressure = (mSettings.pressureEnabled()) ? mCurrentPressure : 1;
        qreal brushWidth = mSettings.width() * pressure;

        QPen pen(mEditor->color()->frontColor(),
                 brushWidth,
                 Qt::SolidLine,
                 Qt::RoundCap,
                 Qt::RoundJoin);

        if (p.size() == 4)
        {
            QPainterPath path(p[0]);
            path.cubicTo(p[1], p[2], p[3]);

            mScribbleArea->drawPath(path, pen, Qt::NoBrush, QPainter::CompositionMode_Source);
        }
    }
}

// This function uses the points from DrawStroke
// and turns them into vector lines.
void BrushTool::paintVectorStroke(Layer* layer)
{
    if (mStrokePoints.empty())
        return;

    if (layer->type() == Layer::VECTOR && mStrokePoints.size() > -1)
    {
        // Clear the temporary pixel path
        mScribbleArea->clearDrawingBuffer();
        qreal tol = mScribbleArea->getCurveSmoothing() / mEditor->view()->scaling();

        BezierCurve curve(mStrokePoints, mStrokePressures, tol);
        curve.setWidth(mSettings.width());
        curve.setFeather(mSettings.feather());
        curve.setFilled(false);
        curve.setInvisibility(mSettings.invisibilityEnabled());
        curve.setVariableWidth(mSettings.pressureEnabled());
        curve.setColorNumber(mEditor->color()->frontColorNumber());

        VectorImage* vectorImage = static_cast<VectorImage*>(layer->getLastKeyFrameAtPosition(mEditor->currentFrame()));
        vectorImage->addCurve(curve, mEditor->view()->scaling(), false);

        if (vectorImage->isAnyCurveSelected() || mEditor->select()->somethingSelected())
        {
            mEditor->deselectAll();
        }

        vectorImage->setSelected(vectorImage->getLastCurveNumber(), true);

        mEditor->setModified(mEditor->layers()->currentLayerIndex(), mEditor->currentFrame());
    }
}
