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

#include "timelinecells.h"

#include <algorithm>
#include <QApplication>
#include <QResizeEvent>
#include <QInputDialog>
#include <QMessageBox>
#include <QLineEdit>
#include <QComboBox>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QDialog>
#include <QColorDialog>
#include <QMenu>
#include <QPainter>
#include <QRegularExpression>
#include <QSettings>
#include <QDebug>

#include "camerapropertiesdialog.h"
#include "editor.h"
#include "selectionmanager.h"
#include "scribblearea.h"
#include "keyframe.h"
#include "layermanager.h"
#include "viewmanager.h"
#include "object.h"
#include "playbackmanager.h"
#include "preferencemanager.h"
#include "undoredomanager.h"
#include "timeline.h"
#include "timelinehistory.h"
#include "bitmapimage.h"
#include "layerbitmap.h"

#include "cameracontextmenu.h"

TimeLineCells::TimeLineCells(TimeLine* parent, Editor* editor, TIMELINE_CELL_TYPE type) : QWidget(parent)
{
    mTimeLine = parent;
    mEditor = editor;
    mPrefs = editor->preference();
    mType = type;

    mFrameLength = mPrefs->getInt(SETTING::TIMELINE_SIZE);
    mFontSize = mPrefs->getInt(SETTING::LABEL_FONT_SIZE);
    mFrameSize = mPrefs->getInt(SETTING::FRAME_SIZE);
    mbShortScrub = mPrefs->isOn(SETTING::SHORT_SCRUB);
    mDrawFrameNumber = mPrefs->isOn(SETTING::DRAW_LABEL);

    setMinimumSize(500, 4 * mLayerHeight);
    setSizePolicy(QSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::MinimumExpanding));
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setMouseTracking(true);

    connect(mPrefs, &PreferenceManager::optionChanged, this, &TimeLineCells::loadSetting);
}

TimeLineCells::~TimeLineCells()
{
    delete mCache;
}

void TimeLineCells::loadSetting(SETTING setting)
{
    switch (setting)
    {
    case SETTING::TIMELINE_SIZE:
        mFrameLength = mPrefs->getInt(SETTING::TIMELINE_SIZE);
        mTimeLine->updateLength();
        break;
    case SETTING::LABEL_FONT_SIZE:
        mFontSize = mPrefs->getInt(SETTING::LABEL_FONT_SIZE);
        break;
    case SETTING::FRAME_SIZE:
        mFrameSize = mPrefs->getInt(SETTING::FRAME_SIZE);
        mTimeLine->updateLength();
        break;
    case SETTING::SHORT_SCRUB:
        mbShortScrub = mPrefs->isOn(SETTING::SHORT_SCRUB);
        break;
    case SETTING::DRAW_LABEL:
        mDrawFrameNumber = mPrefs->isOn(SETTING::DRAW_LABEL);
        break;
    default:
        break;
    }

    updateContent();
}

int TimeLineCells::getFrameNumber(int x) const
{
    return mFrameOffset + 1 + (x - mOffsetX) / mFrameSize;
}

int TimeLineCells::getFrameX(int frameNumber) const
{
    return mOffsetX + (frameNumber - mFrameOffset) * mFrameSize;
}

void TimeLineCells::setFrameSize(int size)
{
    mFrameSize = size;
    mPrefs->set(SETTING::FRAME_SIZE, mFrameSize);
    updateContent();
}

QList<TimeLineCells::Row> TimeLineCells::rows() const
{
    QList<Row> result;
    const Object* object = mEditor->object();
    QString folder;
    bool collapsed = false;
    // Top row is the last layer. Neighbouring layers with one folder name form a group.
    for (int i = object->getLayerCount() - 1; i >= 0; --i)
    {
        const Layer* layer = object->getLayer(i);
        if (!layer->folder().isEmpty() && layer->folder() != folder)
        {
            collapsed = layer->collapsed();
            result << Row{ i, true };
        }
        folder = layer->folder();
        if (folder.isEmpty() || !collapsed) { result << Row{ i, false }; }
    }
    return result;
}

int TimeLineCells::rowAt(int y) const
{
    return y < mOffsetY ? -1 : mLayerOffset + (y - mOffsetY) / mLayerHeight;
}

int TimeLineCells::getLayerNumber(int y) const
{
    const QList<Row> list = rows();
    const int row = rowAt(y);
    if (row < 0 || row >= list.size() || list[row].header) { return -1; }
    return list[row].layer;
}

int TimeLineCells::getInbetweenLayerNumber(int y) const {
    int layerNumber = getLayerNumber(y);
    // Round the layer number towards the drag start
    if(layerNumber != mFromLayer) {
        if(mMouseMoveY > 0 && y < getLayerY(layerNumber) + mLayerHeight / 2) {
            layerNumber++;
        }
        else if(mMouseMoveY < 0 && y > getLayerY(layerNumber) + mLayerHeight / 2) {
            layerNumber--;
        }
    }
    return layerNumber;
}

int TimeLineCells::getLayerY(int layerNumber) const
{
    const QList<Row> list = rows();
    for (int row = 0; row < list.size(); ++row)
    {
        if (!list[row].header && list[row].layer == layerNumber)
        {
            return mOffsetY + (row - mLayerOffset) * mLayerHeight;
        }
    }
    return -10000; // inside a collapsed folder
}

void TimeLineCells::updateFrame(int frameNumber)
{
    int x = getFrameX(frameNumber);
    update(x - mFrameSize, 0, mFrameSize + 1, height());
}

void TimeLineCells::updateContent()
{
    mRedrawContent = true;
    update();
}

bool TimeLineCells::didDetachLayer() const {
    return abs(mMouseMoveY) > mLayerDetachThreshold;
}

void TimeLineCells::showCameraMenu(QPoint pos)
{
    int frameNumber = getFrameNumber(pos.x());

    const Layer* curLayer = mEditor->layers()->currentLayer();
    Q_ASSERT(curLayer);

    // only show menu if on camera layer and key exists
    if (curLayer->type() != Layer::CAMERA || !curLayer->keyExists(frameNumber))
    {
        return;
    }

    mHighlightFrameEnabled = true;
    mHighlightedFrame = frameNumber;

    CameraContextMenu menu(frameNumber, static_cast<const LayerCamera*>(curLayer));

    menu.connect(&menu, &CameraContextMenu::aboutToHide, this, [=] {
        mHighlightFrameEnabled = false;
        mHighlightedFrame = -1;
        update();

        KeyFrame* key = curLayer->getKeyFrameAt(frameNumber);
        if (key->isModified()) {
            emit mEditor->frameModified(frameNumber);
        }
    });

    // Update needs to happen before executing menu, otherwise paint event might be postponed
    update();

    menu.exec(mapToGlobal(pos));
}

void TimeLineCells::drawContent()
{
    if (mCache == nullptr)
    {
        mCache = new QPixmap(size());
        if (mCache->isNull())
        {
            // fail to create cache
            return;
        }
    }

    QPainter painter(mCache);

    // grey background of the view
    const QPalette palette = QApplication::palette();
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette.color(QPalette::Base));
    painter.drawRect(QRect(0, 0, width(), height()));

    const int widgetWidth = width();

    // Draw non-current layers
    const Object* object = mEditor->object();
    Q_ASSERT(object != nullptr);
    for (int i = 0; i < object->getLayerCount(); i++)
    {
        if (i == mEditor->layers()->currentLayerIndex())
        {
            continue;
        }
        const Layer* layeri = object->getLayer(i);

        if (layeri != nullptr)
        {
            const int layerY = getLayerY(i);
            switch (mType)
            {
            case TIMELINE_CELL_TYPE::Tracks:
                paintTrack(painter, layeri, mOffsetX,
                           layerY, widgetWidth - mOffsetX,
                           mLayerHeight, false, mFrameSize);
                break;

            case TIMELINE_CELL_TYPE::Layers:
                paintLabel(painter, layeri, 0,
                           layerY, widgetWidth - 1,
                           mLayerHeight, false, mEditor->layerVisibility());
                break;
            }
        }
    }

    // Draw current layer
    const Layer* currentLayer = mEditor->layers()->currentLayer();
    if (didDetachLayer())
    {
        int layerYMouseMove = getLayerY(mEditor->layers()->currentLayerIndex()) + mMouseMoveY;
        if (mType == TIMELINE_CELL_TYPE::Tracks)
        {
            paintTrack(painter, currentLayer,
                       mOffsetX, layerYMouseMove,
                       widgetWidth - mOffsetX, mLayerHeight,
                       true, mFrameSize);
        }
        else if (mType == TIMELINE_CELL_TYPE::Layers)
        {
            paintLabel(painter, currentLayer,
                       0, layerYMouseMove,
                       widgetWidth - 1, mLayerHeight, true, mEditor->layerVisibility());

            paintLayerGutter(painter);
        }
    }
    else
    {
        if (mType == TIMELINE_CELL_TYPE::Tracks)
        {
            paintTrack(painter,
                       currentLayer,
                       mOffsetX,
                       getLayerY(mEditor->layers()->currentLayerIndex()),
                       widgetWidth - mOffsetX,
                       mLayerHeight,
                       true,
                       mFrameSize);
        }
        else if (mType == TIMELINE_CELL_TYPE::Layers)
        {
            paintLabel(painter,
                       currentLayer,
                       0,
                       getLayerY(mEditor->layers()->currentLayerIndex()),
                       widgetWidth - 1,
                       mLayerHeight,
                       true,
                       mEditor->layerVisibility());
        }
    }

    // Folder header rows
    const QList<Row> list = rows();
    for (int row = 0; row < list.size(); ++row)
    {
        if (!list[row].header) { continue; }
        const Layer* top = object->getLayer(list[row].layer);
        const int y = mOffsetY + (row - mLayerOffset) * mLayerHeight;
        painter.fillRect(0, y, width(), mLayerHeight - 1, QColor(72, 72, 72));
        if (mType != TIMELINE_CELL_TYPE::Layers) { continue; }

        const int mid = y + mLayerHeight / 2;
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(palette.color(QPalette::Text), 1));
        painter.setBrush(top->visible() ? palette.brush(QPalette::Text) : QBrush(Qt::NoBrush));
        painter.drawEllipse(6, mid - 5, 9, 9);
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette.color(QPalette::Text));
        painter.drawPolygon(top->collapsed()
            ? QPolygon({ QPoint(23, mid - 4), QPoint(29, mid), QPoint(23, mid + 4) })
            : QPolygon({ QPoint(21, mid - 2), QPoint(31, mid - 2), QPoint(26, mid + 3) }));
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.fillRect(38, mid - 6, 7, 3, QColor(224, 180, 90));
        painter.fillRect(38, mid - 4, 16, 10, QColor(224, 180, 90));
        painter.setPen(palette.color(QPalette::Text));
        painter.drawText(QPoint(60, y + (2 * mLayerHeight) / 3), top->folder());
    }

    // --- draw track bar background
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette.color(QPalette::Base));
    painter.drawRect(QRect(0, 0, width() - 1, mOffsetY - 1));

    // --- draw bottom line splitter for track bar
    painter.setPen(palette.color(QPalette::Mid));
    painter.drawLine(0, mOffsetY - 2, width() - 1, mOffsetY - 2);

    if (mType == TIMELINE_CELL_TYPE::Layers)
    {
        // --- draw circle
        painter.setPen(palette.color(QPalette::Text));
        if (mEditor->layerVisibility() == LayerVisibility::CURRENTONLY)
        {
            painter.setBrush(palette.color(QPalette::Base));
        }
        else if (mEditor->layerVisibility() == LayerVisibility::RELATED)
        {
            QColor color = palette.color(QPalette::Text);
            color.setAlpha(128);
            painter.setBrush(color);
        }
        else if (mEditor->layerVisibility() == LayerVisibility::ALL)
        {
            painter.setBrush(palette.brush(QPalette::Text));
        }
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.drawEllipse(6, 4, 9, 9);
        painter.setRenderHint(QPainter::Antialiasing, false);
    }
    else if (mType == TIMELINE_CELL_TYPE::Tracks)
    {
        paintTicks(painter, palette);

        for (int i = 0; i < object->getLayerCount(); i++) {
            paintSelectedFrames(painter, object->getLayer(i), i);
        }
    }
    mRedrawContent = false;
}

void TimeLineCells::paintTicks(QPainter& painter, const QPalette& palette) const
{
    painter.setPen(palette.color(QPalette::Text));
    painter.setBrush(palette.brush(QPalette::Text));
    int fps = mEditor->playback()->fps();
    for (int i = mFrameOffset; i < mFrameOffset + (width() - mOffsetX) / mFrameSize; i++)
    {
        // line x pos + some offset
        const int lineX = getFrameX(i) + 1;
        if (i + 1 >= mTimeLine->getRangeLower() && i < mTimeLine->getRangeUpper())
        {
            painter.setPen(Qt::NoPen);
            painter.setBrush(palette.color(QPalette::Highlight));

            painter.drawRect(lineX, 1, mFrameSize + 1, 2);

            painter.setPen(palette.color(QPalette::Text));
            painter.setBrush(palette.brush(QPalette::Text));
        }

        // Draw large tick at fps mark
        if (i % fps == 0 || i % fps == fps / 2)
        {
            painter.drawLine(lineX, 1, lineX, 5);
        }
        else // draw small tick
        {
            painter.drawLine(lineX, 1, lineX, 3);
        }
        if (i == 0 || i % fps == fps - 1)
        {
            int incr = (i < 9) ? 4 : 0; // poor man’s text centering
            painter.drawText(QPoint(lineX + incr, 15), QString::number(i + 1));
        }
    }
}

void TimeLineCells::paintTrack(QPainter& painter, const Layer* layer,
                       int x, int y, int width, int height,
                       bool selected, int frameSize) const
{
    const QPalette palette = QApplication::palette();
    QColor col;
    // Color each track according to the layer type
    if (layer->type() == Layer::BITMAP) col = QColor(51, 155, 252);
    if (layer->type() == Layer::VECTOR) col = QColor(70, 205, 123);
    if (layer->type() == Layer::SOUND) col = QColor(255, 141, 112);
    if (layer->type() == Layer::CAMERA) col = QColor(253, 202, 92);
    // Dim invisible layers
    if (!layer->visible()) col.setAlpha(64);

    painter.save();
    painter.setBrush(palette.color(QPalette::Base)); // empty lane
    painter.setPen(QPen(QBrush(palette.color(QPalette::Mid)), 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawRect(x, y - 1, width, height);

    if (!layer->visible())
    {
        painter.restore();
        return;
    }

    // Changes the appearance if selected
    if (selected)
    {
        paintSelection(painter, x, y, width, height);
    }

    // As in Animate: colour only the frames on which each drawing is shown.
    // The last drawing of a layer lasts until the end of the animation.
    if (layer->type() != Layer::SOUND)
    {
        QList<int> positions;
        layer->foreachKeyFrame([&](KeyFrame* key) { positions << key->pos(); });
        std::sort(positions.begin(), positions.end());
        const int last = mEditor->layers()->animationLength();
        for (int i = 0; i < positions.size(); ++i)
        {
            const int start = positions[i];
            const int end = i + 1 < positions.size() ? positions[i + 1] - 1 : qMax(last, start);
            const int left = getFrameX(start) - frameSize + 2;
            const QRect span(left, y + 1, getFrameX(end) - left, height - 4);
            painter.fillRect(span, col);
            painter.setPen(QColor(20, 20, 20));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(span);
            if (end > start) // end-of-exposure marker
            {
                painter.drawRect(span.right() - 5, span.center().y() - 2, 3, 4);
            }
        }
        painter.setBrush(col.darker(125));
    }

    paintFrames(painter, col, layer, y, height, selected, frameSize);

    painter.restore();
}

void TimeLineCells::paintFrames(QPainter& painter, QColor trackCol, const Layer* layer, int y, int height, bool selected, int frameSize) const
{
    painter.setPen(QPen(QBrush(QColor(40, 40, 40)), 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    int recTop = y + 1;
    int standardWidth = frameSize - 2;

    int recHeight = height - 4;

    const QList<int> selectedFrames = layer->getSelectedFramesByPos();
    layer->foreachKeyFrame([&](KeyFrame* key)
    {
        int framePos = key->pos();
        int recWidth = standardWidth;
        int recLeft = getFrameX(framePos) - recWidth;

        // Selected frames are painted separately
        if (selectedFrames.contains(framePos)) {
            return;
        }

        if (key->length() > 1)
        {
            // This is especially for sound clips.
            // Sound clips are the only type of KeyFrame with variable frame length.
            recWidth = frameSize * key->length();
        }

        // Paint the frame border
        painter.setPen(QPen(QBrush(QColor(40, 40, 40)), 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

        // Paint the frame contents
        if (selected)
        {
            painter.setBrush(QColor(trackCol.red(), trackCol.green(), trackCol.blue(), 150));
        }

        painter.drawRect(recLeft, recTop, recWidth, recHeight);
    });

    layer->foreachKeyFrame([&](KeyFrame* key)
    {
        const int framePos = key->pos();
        // Tag stripe and note marker
        if (key->tag() > 0 || !key->note().isEmpty())
        {
            const QColor colors[] = { Qt::transparent, QColor(230, 80, 70), QColor(80, 190, 110), QColor(170, 120, 220) };
            painter.save();
            painter.setPen(Qt::NoPen);
            const int left = getFrameX(framePos) - standardWidth;
            if (key->tag() > 0 && key->tag() < 4) { painter.fillRect(left, y + height - 9, standardWidth, 6, colors[key->tag()]); }
            if (!key->note().isEmpty()) { painter.fillRect(left, recTop, 5, 5, Qt::white); }
            painter.restore();
        }
    });
}

void TimeLineCells::paintCurrentFrameBorder(QPainter &painter, int recLeft, int recTop, int recWidth, int recHeight) const
{
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(Qt::white);
    painter.drawRect(recLeft, recTop, recWidth, recHeight);
    painter.restore();
}

void TimeLineCells::paintFrameCursorOnCurrentLayer(QPainter &painter, int recTop, int recWidth, int recHeight) const
{
    int recLeft = getFrameX(mFramePosMoveX) - recWidth;

    painter.save();
    const QPalette palette = QApplication::palette();
    // Don't fill
    painter.setBrush(Qt::NoBrush);
    // paint border
    QColor penColor = palette.color(QPalette::WindowText);
    penColor.setAlpha(127);
    painter.setPen(penColor);
    painter.drawRect(recLeft, recTop, recWidth, recHeight);
    painter.restore();
}

void TimeLineCells::paintHighlightedFrame(QPainter& painter, int framePos, int recTop, int recWidth, int recHeight) const
{
    int recLeft = getFrameX(framePos) - recWidth;

    painter.save();
    const QPalette palette = QApplication::palette();
    painter.setBrush(palette.color(QPalette::Window));
    painter.setPen(palette.color(QPalette::WindowText));

    // Draw a rect slighly smaller than the frame
    painter.drawRect(recLeft+1, recTop+1, recWidth-1, recHeight-1);
    painter.restore();
}

void TimeLineCells::paintSelectedFrames(QPainter& painter, const Layer* layer, const int layerIndex) const
{
    int mouseX = mMouseMoveX;
    int posUnderCursor = getFrameNumber(mMousePressX);
    int standardWidth = mFrameSize - 2;
    int recWidth = standardWidth;
    int recHeight = mLayerHeight - 4;
    int recTop = getLayerY(layerIndex) + 1;

    painter.save();
    for (int framePos : layer->getSelectedFramesByPos()) {

        KeyFrame* key = layer->getKeyFrameAt(framePos);
        if (key->length() > 1)
        {
            // This is a special case for sound clip.
            // Sound clip is the only type of KeyFrame that has variable frame length.
            recWidth = mFrameSize * key->length();
        }

        painter.setBrush(QColor(60, 60, 60));
        painter.setPen(QPen(QBrush(QColor(40, 40, 40)), 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

        int frameX = getFrameX(framePos);
        if (mMovingFrames) {
            int offset = (framePos - posUnderCursor) + mFrameOffset;
            int newFrameX = getFrameX(getFrameNumber(getFrameX(offset)+mouseX)) - standardWidth;
            // Paint as frames are hovering
            painter.drawRect(newFrameX, recTop-4, recWidth, recHeight);

        } else {
            int currentFrameX = frameX - standardWidth;
            painter.drawRect(currentFrameX, recTop, recWidth, recHeight);
        }
    }
    painter.restore();
}

void TimeLineCells::paintLabel(QPainter& painter, const Layer* layer,
                       int x, int y, int width, int height,
                       bool selected, LayerVisibility layerVisibility) const
{
    const QPalette palette = QApplication::palette();

    if (selected)
    {
        painter.setBrush(palette.color(QPalette::Highlight));
    }
    else
    {
        painter.setBrush(palette.color(QPalette::Base));
    }
    painter.setPen(Qt::NoPen);
    painter.drawRect(x, y - 1, width, height); // empty rectangle by default

    if (!layer->visible())
    {
        painter.setBrush(palette.color(QPalette::Base));
    }
    else
    {
        if ((layerVisibility == LayerVisibility::ALL) || selected)
        {
            painter.setBrush(palette.color(QPalette::Text));
        }
        else if (layerVisibility == LayerVisibility::CURRENTONLY)
        {
            painter.setBrush(palette.color(QPalette::Base));
        }
        else if (layerVisibility == LayerVisibility::RELATED)
        {
            QColor color = palette.color(QPalette::Text);
            color.setAlpha(128);
            painter.setBrush(color);
        }
    }
    if (selected)
    {
        painter.setPen(palette.color(QPalette::HighlightedText));
    }
    else
    {
        painter.setPen(palette.color(QPalette::Text));
    }
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.drawEllipse(x + 6, y + 4, 9, 9);
    painter.setRenderHint(QPainter::Antialiasing, false);

    // Lock and layer colour columns
    painter.save();
    const int mid = y + height / 2;
    painter.setPen(layer->locked() ? QColor(255, 200, 80) : QColor(120, 120, 120));
    painter.setBrush(Qt::NoBrush);
    painter.drawArc(x + 20, mid - 7, 7, 9, 0, 180 * 16);
    painter.fillRect(x + 19, mid - 2, 10, 7, painter.pen().color());
    const QColor swatch = layer->color().isEmpty()
        ? QColor::fromHsv(qHash(layer->name()) % 360, 180, 230) : QColor(layer->color());
    painter.fillRect(x + 32, mid - 5, 9, 9, swatch);
    painter.restore();
    const int indent = layer->folder().isEmpty() ? 0 : 10;

    if (layer->type() == Layer::BITMAP) painter.drawPixmap(QPoint(44 + indent, y - 1), QPixmap(":icons/themes/playful/timeline/cell-bitmap.svg"));
    if (layer->type() == Layer::VECTOR) painter.drawPixmap(QPoint(44 + indent, y - 1), QPixmap(":icons/themes/playful/timeline/cell-vector.svg"));
    if (layer->type() == Layer::SOUND) painter.drawPixmap(QPoint(44 + indent, y - 1), QPixmap(":icons/themes/playful/timeline/cell-sound.svg"));
    if (layer->type() == Layer::CAMERA) painter.drawPixmap(QPoint(44 + indent, y - 1), QPixmap(":icons/themes/playful/timeline/cell-camera.svg"));

    if (selected)
    {
        painter.setPen(palette.color(QPalette::HighlightedText));
    }
    else
    {
        painter.setPen(palette.color(QPalette::Text));
    }
    painter.drawText(QPoint(67 + indent, y + (2 * height) / 3), (layer->clipped() ? QString(QChar(0x21B3)) + " " : QString())
                     + (layer->isMask() ? QString("[M] ") : QString()) + layer->name());
}

void TimeLineCells::paintSelection(QPainter& painter, int x, int y, int width, int height) const
{
    painter.save();
    painter.setBrush(QColor(0, 0, 0, 90));
    painter.setPen(Qt::NoPen);
    painter.drawRect(x, y, width, height - 1);
    painter.restore();
}

void TimeLineCells::paintLayerGutter(QPainter& painter) const
{
    painter.setPen(QApplication::palette().color(QPalette::Mid));
    if (mMouseMoveY > mLayerDetachThreshold)
    {
        painter.drawRect(0, getLayerY(getInbetweenLayerNumber(mEndY))+mLayerHeight, width(), 2);
    }
    else
    {
        painter.drawRect(0, getLayerY(getInbetweenLayerNumber(mEndY)), width(), 2);
    }
}

void TimeLineCells::paintOnionSkin(QPainter& painter) const
{
    Layer* layer = mEditor->layers()->currentLayer();
    if (layer == nullptr) { return; }

    int frameNumber = mEditor->currentFrame();

    int prevOnionSkinCount = mEditor->preference()->getInt(SETTING::ONION_PREV_FRAMES_NUM);
    int nextOnionSkinCount = mEditor->preference()->getInt(SETTING::ONION_NEXT_FRAMES_NUM);

    bool isAbsolute = (mEditor->preference()->getString(SETTING::ONION_TYPE) == "absolute");

    if (mEditor->preference()->isOn(SETTING::PREV_ONION) && prevOnionSkinCount > 0)
    {
        int onionFrameNumber = frameNumber;
        if (isAbsolute)
        {
            onionFrameNumber = layer->getPreviousFrameNumber(onionFrameNumber+1, true);
        }
        onionFrameNumber = layer->getPreviousFrameNumber(onionFrameNumber, isAbsolute);
        int onionPosition = 0;

        while (onionPosition < prevOnionSkinCount && onionFrameNumber > 0)
        {
            painter.setBrush(QColor(128, 128, 128, 128));
            painter.setPen(Qt::NoPen);
            QRect onionRect;
            onionRect.setTopLeft(QPoint(getFrameX(onionFrameNumber - 1), 0));
            onionRect.setBottomRight(QPoint(getFrameX(onionFrameNumber), height()));
            onionRect.setBottomRight(QPoint(getFrameX(onionFrameNumber), 19));
            painter.drawRect(onionRect);

            onionFrameNumber = layer->getPreviousFrameNumber(onionFrameNumber, isAbsolute);
            onionPosition++;
        }
    }

    if (mEditor->preference()->isOn(SETTING::NEXT_ONION) && nextOnionSkinCount > 0) {

        int onionFrameNumber = layer->getNextFrameNumber(frameNumber, isAbsolute);
        int onionPosition = 0;

        while (onionPosition < nextOnionSkinCount && onionFrameNumber > 0)
        {
            painter.setBrush(QColor(128, 128, 128, 128));
            painter.setPen(Qt::NoPen);
            QRect onionRect;
            onionRect.setTopLeft(QPoint(getFrameX(onionFrameNumber - 1), 0));
            onionRect.setBottomRight(QPoint(getFrameX(onionFrameNumber), height()));
            onionRect.setBottomRight(QPoint(getFrameX(onionFrameNumber), 19));
            painter.drawRect(onionRect);

            onionFrameNumber = layer->getNextFrameNumber(onionFrameNumber, isAbsolute);
            onionPosition++;
        }
    }
}

void TimeLineCells::paintEvent(QPaintEvent*)
{
    const QPalette palette = QApplication::palette();
    QPainter painter(this);

    bool isPlaying = mEditor->playback()->isPlaying();
    if (mCache == nullptr || mRedrawContent || trackScrubber())
    {
        drawContent();
    }
    if (mCache)
    {
        painter.drawPixmap(QPoint(0, 0), *mCache);
    }

    if (mType == TIMELINE_CELL_TYPE::Tracks)
    {
        if (!isPlaying) {
            paintOnionSkin(painter);
        }

        int currentFrame = mEditor->currentFrame();
        Layer* currentLayer = mEditor->layers()->currentLayer();
        KeyFrame* keyFrame = currentLayer->getKeyFrameWhichCovers(currentFrame);
        if (keyFrame != nullptr)
        {
            int recWidth = keyFrame->length() == 1 ? mFrameSize - 2 : mFrameSize * keyFrame->length();
            int recLeft = getFrameX(keyFrame->pos()) - (mFrameSize - 2);
            paintCurrentFrameBorder(painter, recLeft, getLayerY(mEditor->currentLayerIndex()) + 1, recWidth, mLayerHeight - 4);
        }

        if (!mMovingFrames && mLayerPosMoveY != -1 && mLayerPosMoveY == mEditor->currentLayerIndex())
        {
            // This is terrible but well...
            int recTop = getLayerY(mLayerPosMoveY) + 1;
            int standardWidth = mFrameSize - 2;
            int recHeight = mLayerHeight - 4;

            if (mHighlightFrameEnabled)
            {
                paintHighlightedFrame(painter, mHighlightedFrame, recTop, standardWidth, recHeight);
            }
            if (currentLayer->visible())
            {
                paintFrameCursorOnCurrentLayer(painter, recTop, standardWidth, recHeight);
            }
        }

        // --- draw the position of the current frame
        if (currentFrame > mFrameOffset)
        {
            QColor scrubColor = palette.color(QPalette::Highlight);
            scrubColor.setAlpha(160);
            painter.setBrush(scrubColor);
            painter.setPen(Qt::NoPen);

            int currentFrameStartX = getFrameX(currentFrame - 1) + 1;
            int currentFrameEndX = getFrameX(currentFrame);
            QRect scrubRect;
            scrubRect.setTopLeft(QPoint(currentFrameStartX, 0));
            scrubRect.setBottomRight(QPoint(currentFrameEndX, height()));
            if (mbShortScrub)
            {
                scrubRect.setBottomRight(QPoint(currentFrameEndX, 19));
            }
            painter.save();

            bool mouseUnderScrubber = currentFrame == mFramePosMoveX;
            if (mouseUnderScrubber) {
                QRect smallScrub = QRect(QPoint(currentFrameStartX, 0), QPoint(currentFrameEndX,19));
                QPen pen = scrubColor;
                pen.setWidth(2);
                painter.setPen(pen);
                painter.drawRect(smallScrub);
                painter.setBrush(Qt::NoBrush);
            }
            painter.drawRect(scrubRect);
            painter.restore();

            painter.setPen(palette.color(QPalette::HighlightedText));
            int incr = (currentFrame < 10) ? 4 : 0;
            painter.drawText(QPoint(currentFrameStartX + incr, 15),
                             QString::number(currentFrame));
        }
    }
}

void TimeLineCells::resizeEvent(QResizeEvent* event)
{
    clearCache();
    updateContent();
    event->accept();
    emit lengthChanged(getFrameLength());
}

bool TimeLineCells::event(QEvent* event)
{
    if (event->type() == QEvent::Leave) {
        onDidLeaveWidget();
    }

    return QWidget::event(event);
}

void TimeLineCells::mousePressEvent(QMouseEvent* event)
{
    int frameNumber = getFrameNumber(event->pos().x());
    int layerNumber = getLayerNumber(event->pos().y());
    mCurrentLayerNumber = layerNumber;

    mMousePressX = event->pos().x();
    mFromLayer = mToLayer = layerNumber;

    mStartY = event->pos().y();
    mStartLayerNumber = layerNumber;
    mEndY = event->pos().y();

    mStartFrameNumber = frameNumber;
    mLastFrameNumber = mStartFrameNumber;

    mCanMoveFrame = false;
    mMovingFrames = false;

    mCanBoxSelect = false;
    mBoxSelecting = false;

    mClickSelecting = false;

    primaryButton = event->button();

    const int row = rowAt(event->pos().y());
    const QList<Row> list = rows();
    if (row >= 0 && row < list.size() && list[row].header)
    {
        mStartLayerNumber = -1;
        if (mType == TIMELINE_CELL_TYPE::Layers) { clickHeader(list[row].layer, event->pos().x()); }
        return;
    }

    // Lock and colour columns
    if (mType == TIMELINE_CELL_TYPE::Layers && event->button() == Qt::LeftButton && layerNumber != -1
        && event->pos().x() >= 15 && event->pos().x() < 43)
    {
        Layer* layer = mEditor->object()->getLayer(layerNumber);
        if (event->pos().x() < 30)
        {
            layer->setLocked(!layer->locked());
        }
        else
        {
            const QColor color = QColorDialog::getColor(Qt::white, this, tr("Layer Color"));
            if (color.isValid()) { layer->setColor(color.name()); }
        }
        mStartLayerNumber = -1;
        mTimeLine->updateContent();
        return;
    }

    // Grabbing the edge of a block resizes it
    if (mType == TIMELINE_CELL_TYPE::Tracks && event->button() == Qt::LeftButton
        && event->modifiers() == Qt::NoModifier && spanEndAt(event->pos()) > 0)
    {
        mResizeStart = spanEndAt(event->pos());
        mResizeLayer = layerNumber;
        mResizeChanged = false;
        mStartLayerNumber = -1;
        return;
    }

    // Right click opens a menu for the frame or the layer under the pointer
    if (event->button() == Qt::RightButton && layerNumber != -1 && layerNumber < mEditor->object()->getLayerCount())
    {
        const Layer::LAYER_TYPE type = mEditor->object()->getLayer(layerNumber)->type();
        if (type == Layer::BITMAP || type == Layer::VECTOR)
        {
            mEditor->layers()->setCurrentLayer(layerNumber);
            if (mType == TIMELINE_CELL_TYPE::Layers)
            {
                showLayerMenu(event->pos());
            }
            else
            {
                mEditor->scrubTo(frameNumber);
                showFrameMenu(frameNumber, event->pos());
            }
            return;
        }
    }

    switch (mType)
    {
    case TIMELINE_CELL_TYPE::Layers:
        if (layerNumber != -1 && layerNumber < mEditor->object()->getLayerCount())
        {
            if (event->pos().x() < 15)
            {
                mEditor->switchVisibilityOfLayer(layerNumber);
            }
            else if (mEditor->currentLayerIndex() != layerNumber)
            {
                mEditor->layers()->setCurrentLayer(layerNumber);
                mEditor->layers()->currentLayer()->deselectAll();
            }
        }
        if (layerNumber == -1)
        {
            if (event->pos().x() < 15)
            {
                if (event->button() == Qt::LeftButton) {
                    mEditor->increaseLayerVisibilityIndex();
                } else if (event->button() == Qt::RightButton) {
                    mEditor->decreaseLayerVisibilityIndex();
                }
            }
        }
        break;
    case TIMELINE_CELL_TYPE::Tracks:
        if (event->button() == Qt::MiddleButton)
        {
            mLastFrameNumber = getFrameNumber(event->pos().x());
        }
        else
        {
            if (frameNumber == mEditor->currentFrame() && mStartY < 20)
            {
                if (mEditor->playback()->isPlaying())
                {
                    mEditor->playback()->stop();
                }
                mTimeLine->scrubbing = true;
            }
            else
            {
                if ((layerNumber != -1) && layerNumber < mEditor->object()->getLayerCount())
                {
                    int previousLayerNumber = mEditor->layers()->currentLayerIndex();

                    // A plain click elsewhere drops every selection; Ctrl+click or
                    // pressing on a selected frame keeps the other layers' frames
                    if (!(event->modifiers() & Qt::ControlModifier)
                        && !mEditor->object()->getLayer(layerNumber)->isFrameSelected(frameNumber))
                    {
                        deselectAllLayers();
                    }
                    if (previousLayerNumber != layerNumber)
                    {
                        // Changing layer clears the previous one's selection, so put it back
                        Layer* previousLayer = mEditor->object()->getLayer(previousLayerNumber);
                        const QList<int> kept = previousLayer->selectedKeyFramesPositions();
                        mEditor->layers()->setCurrentLayer(layerNumber);
                        for (int position : kept) { previousLayer->setFrameSelected(position, true); }
                        emit mEditor->selectedFramesChanged();
                    }

                    Layer *currentLayer = mEditor->object()->getLayer(layerNumber);

                    // Check if we are using the alt key
                    if (event->modifiers() == Qt::AltModifier)
                    {
                        // If it is the case, we select everything that is after the selected frame
                        mClickSelecting = true;
                        mCanMoveFrame = true;

                        currentLayer->selectAllFramesAfter(frameNumber);
                        emit mEditor->selectedFramesChanged();
                    }
                    // Press on a drawing: select it and allow dragging right away
                    else if (event->button() == Qt::LeftButton && event->modifiers() == Qt::NoModifier
                             && currentLayer->keyExists(frameNumber) && !currentLayer->isFrameSelected(frameNumber))
                    {
                        mClickSelecting = true;
                        mCanMoveFrame = true;
                        currentLayer->toggleFrameSelected(frameNumber, false);
                        emit mEditor->selectedFramesChanged();
                    }
                    // Check if we are clicking on a non selected frame
                    else if (!currentLayer->isFrameSelected(frameNumber))
                    {
                        // If it is the case, we select it if it is the left button...
                        mCanBoxSelect = true;
                        mClickSelecting = true;
                        if (event->button() == Qt::LeftButton)
                        {

                            if (event->modifiers() == Qt::ControlModifier)
                            {
                                // Add/remove from already selected
                                currentLayer->toggleFrameSelected(frameNumber, true);
                                emit mEditor->selectedFramesChanged();
                            }
                            else if (event->modifiers() == Qt::ShiftModifier)
                            {
                                // Select a range from the last selected
                                currentLayer->extendSelectionTo(frameNumber);
                                emit mEditor->selectedFramesChanged();
                            }
                            else
                            {
                                // Only select if left button clicked
                                currentLayer->toggleFrameSelected(frameNumber, false);
                                emit mEditor->selectedFramesChanged();
                            }
                        }

                        // ... or we show the camera context menu, if it is the right button
                        if (event->button() == Qt::RightButton)
                        {
                            showCameraMenu(event->pos());
                        }

                    }
                    else
                    {
                        // If selected they can also be interpolated
                        if (event->button() == Qt::RightButton)
                        {
                            showCameraMenu(event->pos());
                        }
                        // We clicked on a selected frame, we can move it
                        mCanMoveFrame = true;
                    }

                    if (currentLayer->hasAnySelectedFrames()) {
                        emit selectionChanged();
                    }

                    mTimeLine->updateContent();
                }
                else
                {
                    if (frameNumber > 0)
                    {
                        if (mEditor->playback()->isPlaying())
                        {
                            mEditor->playback()->stop();
                        }
                        if (mEditor->playback()->getSoundScrubActive() && mLastScrubFrame != frameNumber)
                        {
                            mEditor->playback()->playScrub(frameNumber);
                            mLastScrubFrame = frameNumber;
                        }

                        mEditor->scrubTo(frameNumber);

                        mTimeLine->scrubbing = true;
                        qDebug("Scrub to %d frame", frameNumber);
                    }
                }
            }
        }
        break;
    }
}

void TimeLineCells::mouseMoveEvent(QMouseEvent* event)
{
    if (mResizeStart > 0)
    {
        // Snap to the cell boundary nearest to the pointer
        resizeSpan(getFrameNumber(event->pos().x() + getFrameSize() / 2) - 1);
        return;
    }
    // Show the resize cursor over a block edge
    if (mType == TIMELINE_CELL_TYPE::Tracks && event->buttons() == Qt::NoButton)
    {
        if (spanEndAt(event->pos()) > 0) { setCursor(Qt::SizeHorCursor); }
        else { unsetCursor(); }
    }

    mMouseMoveX = event->pos().x();
    mFramePosMoveX = getFrameNumber(mMouseMoveX);
    mLayerPosMoveY = getLayerNumber(event->pos().y());

    if (mType == TIMELINE_CELL_TYPE::Layers)
    {
        if (event->buttons() & Qt::LeftButton ) {
            mEndY = event->pos().y();
            emit mouseMovedY(mEndY - mStartY);
        }
    }
    else if (mType == TIMELINE_CELL_TYPE::Tracks)
    {
        if (primaryButton == Qt::MiddleButton)
        {
            mFrameOffset = qMin(qMax(0, mFrameLength - width() / getFrameSize()), qMax(0, mFrameOffset + mLastFrameNumber - mFramePosMoveX));
            update();
            emit offsetChanged(mFrameOffset);
        }
        else
        {
            if (mTimeLine->scrubbing)
            {
                if (mEditor->playback()->getSoundScrubActive() && mLastScrubFrame != mFramePosMoveX)
                {
                    mEditor->playback()->playScrub(mFramePosMoveX);
                    mLastScrubFrame = mFramePosMoveX;
                }
                mEditor->scrubTo(mFramePosMoveX);
            }
            else
            {
                if (event->buttons() & Qt::LeftButton) {
                    if (mStartLayerNumber != -1 && mStartLayerNumber < mEditor->object()->getLayerCount())
                    {
                        Layer *currentLayer = mEditor->object()->getLayer(mStartLayerNumber);
                        const int dragThreshold = qMax(4, QApplication::startDragDistance() / 2);
                        const bool passedDragThreshold = std::abs(event->pos().x() - mMousePressX) >= dragThreshold
                            || std::abs(event->pos().y() - mStartY) >= mLayerHeight / 2;

                        // Check if the frame we clicked was selected
                        if (mCanMoveFrame && !currentLayer->locked() && (mMovingFrames || passedDragThreshold)) {

                            // If it is the case, we move the selected frames in the layer
                            mMovingFrames = true;
                        }
                        else if (mCanBoxSelect && (mBoxSelecting || passedDragThreshold))
                        {
                            // Otherwise, we do a box select
                            mBoxSelecting = true;

                            currentLayer->deselectAll();
                            currentLayer->setFrameSelected(mStartFrameNumber, true);
                            currentLayer->extendSelectionTo(mFramePosMoveX);
                            emit mEditor->selectedFramesChanged();
                        }
                        mLastFrameNumber = mFramePosMoveX;
                        updateContent();
                    }
                }
                update();
            }
        }
    }
}

void TimeLineCells::mouseReleaseEvent(QMouseEvent* event)
{
    if (mResizeStart > 0)
    {
        if (mResizeChanged) { TimelineHistory::instance().commit(mEditor); }
        mResizeStart = 0;
        return;
    }

    if (event->button() != primaryButton) return;

    int frameNumber = getFrameNumber(event->pos().x());
    if (frameNumber < 1) frameNumber = 1;
    int layerNumber = getLayerNumber(event->pos().y());

    if (mType == TIMELINE_CELL_TYPE::Tracks && mCurrentLayerNumber != -1 && primaryButton != Qt::MiddleButton)
    {
        // We should affect the current layer based on what's selected, not where the mouse currently is.
        Layer* currentLayer = mEditor->layers()->getLayer(mCurrentLayerNumber);
        Q_ASSERT(currentLayer);

        if (mMovingFrames)
        {
            int posUnderCursor = getFrameNumber(mMousePressX);
            int offset = frameNumber - posUnderCursor;

            const int layerDelta = layerNumber == -1 ? 0 : layerNumber - mCurrentLayerNumber;
            if (layerDelta != 0 || hasSelectionElsewhere(currentLayer)) {
                moveAcrossLayers(layerDelta, offset);
            }
            else if (currentLayer->canMoveSelectedFramesToOffset(offset)) {
                SAVESTATE_ID saveStateId = mEditor->undoRedo()->createState(UndoRedoRecordType::KEYFRAME_MOVE);
                UserSaveState userState;
                userState.moveFramesState = MoveFramesSaveState(offset, currentLayer->selectedKeyFramesPositions());
                mEditor->undoRedo()->addUserState(saveStateId, userState);

                currentLayer->moveSelectedFrames(offset);
                mEditor->undoRedo()->record(saveStateId, tr("Move Frames"));
            }
            mEditor->layers()->notifyAnimationLengthChanged();
            emit mEditor->framesModified();
            updateContent();
        }
        else if (!mTimeLine->scrubbing && !mMovingFrames && !mClickSelecting && !mBoxSelecting)
        {
            // De-selecting if we didn't move, scrub nor select anything
            bool multipleSelection = (event->modifiers() == Qt::ControlModifier);

            // Add/remove from already selected
            currentLayer->toggleFrameSelected(frameNumber, multipleSelection);
            emit mEditor->selectedFramesChanged();
            updateContent();
        }

        if (!mTimeLine->scrubbing && !mMovingFrames && !mBoxSelecting
            && event->button() == Qt::LeftButton && event->modifiers() == Qt::NoModifier
            && frameNumber > 0)
        {
            mEditor->scrubTo(frameNumber);
        }
    }
    if (mType == TIMELINE_CELL_TYPE::Layers && !mScrollingVertically && layerNumber != mStartLayerNumber && mStartLayerNumber != -1 && layerNumber != -1)
    {
        mToLayer = getInbetweenLayerNumber(event->pos().y());
        if (mToLayer != mFromLayer && mToLayer > -1 && mToLayer < mEditor->layers()->count())
        {
            // Bubble the from layer up or down to the to layer
            if (mToLayer < mFromLayer) // bubble up
            {
                for (int i = mFromLayer - 1; i >= mToLayer; i--)
                    mEditor->swapLayers(i, i + 1);
            }
            else // bubble down
            {
                for (int i = mFromLayer + 1; i <= mToLayer; i++)
                    mEditor->swapLayers(i, i - 1);
            }
        }
    }

    if (mType == TIMELINE_CELL_TYPE::Layers && event->button() == Qt::LeftButton)
    {
        emit mouseMovedY(0);
    }

    primaryButton = Qt::NoButton;
    mEndY = mStartY;
    mTimeLine->scrubbing = false;
    mMovingFrames = false;
}

void TimeLineCells::mouseDoubleClickEvent(QMouseEvent* event)
{
    int frameNumber = getFrameNumber(event->pos().x());
    int layerNumber = getLayerNumber(event->pos().y());

    // -- short scrub --
    if (event->pos().y() < 20 && (mType != TIMELINE_CELL_TYPE::Layers || event->pos().x() >= 15))
    {
        mPrefs->set(SETTING::SHORT_SCRUB, !mbShortScrub);
    }

    // -- layer --
    Layer* layer = mEditor->object()->getLayer(layerNumber);
    if (layer && event->buttons() & Qt::LeftButton)
    {
        if (mType == TIMELINE_CELL_TYPE::Tracks && (layerNumber != -1) && (frameNumber > 0) && layerNumber < mEditor->object()->getLayerCount())
        {
            if (!layer->keyExistsWhichCovers(frameNumber))
            {
                mEditor->scrubTo(frameNumber);
            }

            // The release event will toggle the frame on again, so we make sure it gets
            // deselected now instead.
            layer->setFrameSelected(frameNumber, true);
        }
        else if (mType == TIMELINE_CELL_TYPE::Layers && event->pos().x() >= 43)
        {
            editLayerProperties(layer);
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void TimeLineCells::editLayerProperties(Layer *layer) const
{
    if (layer->type() != Layer::CAMERA)
    {
        editLayerName(layer);
        return;
    }

    auto cameraLayer = dynamic_cast<LayerCamera*>(layer);
    Q_ASSERT(cameraLayer);
    editLayerProperties(cameraLayer);
}

void TimeLineCells::editLayerProperties(LayerCamera* cameraLayer) const
{
    QRegularExpression regex("([\\x{FFEF}-\\x{FFFF}])+");

    CameraPropertiesDialog dialog(cameraLayer->name(), cameraLayer->getViewRect().width(),
                                  cameraLayer->getViewRect().height());
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    QString name = dialog.getName().replace(regex, "");

    if (!name.isEmpty())
    {
        mEditor->layers()->renameLayer(cameraLayer, name);
    }
    QSettings settings(PENCIL2D, PENCIL2D);
    settings.setValue(SETTING_FIELD_W, dialog.getWidth());
    settings.setValue(SETTING_FIELD_H, dialog.getHeight());
    cameraLayer->setViewRect(QRect(-dialog.getWidth() / 2, -dialog.getHeight() / 2, dialog.getWidth(), dialog.getHeight()));
    mEditor->view()->forceUpdateViewTransform();
}

void TimeLineCells::editLayerName(Layer* layer) const
{
    QRegularExpression regex("([\\x{FFEF}-\\x{FFFF}])+");

    QDialog dialog;
    dialog.setWindowTitle(tr("Layer Properties"));
    QFormLayout* form = new QFormLayout(&dialog);
    QLineEdit* nameEdit = new QLineEdit(layer->name(), &dialog);
    form->addRow(tr("Layer name:"), nameEdit);

    QComboBox* blend = new QComboBox(&dialog);
    if (layer->type() == Layer::BITMAP || layer->type() == Layer::VECTOR)
    {
        const QList<QPair<QString, int>> modes = {
            { tr("Normal"), QPainter::CompositionMode_SourceOver },
            { tr("Multiply"), QPainter::CompositionMode_Multiply },
            { tr("Screen"), QPainter::CompositionMode_Screen },
            { tr("Overlay"), QPainter::CompositionMode_Overlay },
            { tr("Darken"), QPainter::CompositionMode_Darken },
            { tr("Lighten"), QPainter::CompositionMode_Lighten },
            { tr("Add"), QPainter::CompositionMode_Plus } };
        for (const auto& mode : modes) { blend->addItem(mode.first, mode.second); }
        blend->setCurrentIndex(qMax(0, blend->findData(layer->blendMode())));
        form->addRow(tr("Blend mode:"), blend);
    }
    else
    {
        blend->hide();
    }

    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) { return; }

    if (blend->count() > 0 && blend->currentData().toInt() != layer->blendMode())
    {
        layer->setBlendMode(blend->currentData().toInt());
        emit mEditor->framesModified();
        mEditor->getScribbleArea()->onLayerChanged();
    }
    const QString name = nameEdit->text().remove(regex);
    if (name.isEmpty()) { return; }

    mEditor->layers()->renameLayer(layer, name);
}

void TimeLineCells::hScrollChange(int x)
{
    mFrameOffset = x;
    updateContent();
}

void TimeLineCells::vScrollChange(int x)
{
    mLayerOffset = x;
    mScrollingVertically = true;
    updateContent();
}

void TimeLineCells::onScrollingVerticallyStopped()
{
    mScrollingVertically = false;
}

void TimeLineCells::setMouseMoveY(int x)
{
    mMouseMoveY = x;
    updateContent();
}

bool TimeLineCells::trackScrubber()
{
    if (mType != TIMELINE_CELL_TYPE::Tracks ||
        (mPrevFrame == mEditor->currentFrame() && !mEditor->playback()->isPlaying()))
    {
        return false;
    }
    mPrevFrame = mEditor->currentFrame();

    if (mEditor->currentFrame() <= mFrameOffset)
    {
        // Move the timeline back if the scrubber is offscreen to the left
        mFrameOffset = mEditor->currentFrame() - 1;
        emit offsetChanged(mFrameOffset);
        return true;
    }
    else if (width() < (mEditor->currentFrame() - mFrameOffset + 1) * mFrameSize)
    {
        // Move timeline forward if the scrubber is offscreen to the right
        if (mEditor->playback()->isPlaying())
            mFrameOffset = mFrameOffset + ((mEditor->currentFrame() - mFrameOffset) / 2);
        else
            mFrameOffset = mEditor->currentFrame() - width() / mFrameSize;
        emit offsetChanged(mFrameOffset);
        return true;
    }
    return false;
}

void TimeLineCells::onDidLeaveWidget()
{
    // Reset last known frame pos to avoid wrong UI states when leaving the widget
    mFramePosMoveX = 0;
    update();
}

// Smallest rectangle holding any visible pixel
static QImage contentOf(BitmapImage* bitmap, QRect& area)
{
    const QImage image = bitmap->image()->convertToFormat(QImage::Format_ARGB32_Premultiplied);
    int left = image.width(), top = image.height(), right = -1, bottom = -1;
    for (int y = 0; y < image.height(); ++y)
    {
        const QRgb* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x)
        {
            if (qAlpha(line[x]) == 0) { continue; }
            left = qMin(left, x); right = qMax(right, x);
            top = qMin(top, y); bottom = qMax(bottom, y);
        }
    }
    if (right < 0) { area = QRect(); return QImage(); }
    const QRect used(left, top, right - left + 1, bottom - top + 1);
    area = used.translated(bitmap->topLeft());
    return image.copy(used);
}

// Approximate distance (in pixels) from every pixel to the nearest pixel where mask == target
static QVector<float> distanceTo(const QVector<bool>& mask, int w, int h, bool target)
{
    QVector<float> d(w * h);
    for (int i = 0; i < w * h; ++i) { d[i] = mask[i] == target ? 0.f : 1e9f; }
    auto relax = [&](int x, int y, int dx, int dy, float cost) {
        const int nx = x + dx, ny = y + dy;
        if (nx >= 0 && ny >= 0 && nx < w && ny < h) { d[y * w + x] = qMin(d[y * w + x], d[ny * w + nx] + cost); }
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            relax(x, y, -1, 0, 1.f); relax(x, y, 0, -1, 1.f); relax(x, y, -1, -1, 1.414f); relax(x, y, 1, -1, 1.414f);
        }
    for (int y = h - 1; y >= 0; --y)
        for (int x = w - 1; x >= 0; --x)
        {
            relax(x, y, 1, 0, 1.f); relax(x, y, 0, 1, 1.f); relax(x, y, 1, 1, 1.414f); relax(x, y, -1, 1, 1.414f);
        }
    return d;
}

// Signed distance to the outline (negative inside) and the average colour of a shape
static QVector<float> signedDistance(const QImage& image, QSize size, int pad, QColor& color)
{
    const int w = size.width() + pad * 2, h = size.height() + pad * 2;
    const QImage scaled = image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                               .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QVector<bool> mask(w * h, false);
    double r = 0, g = 0, b = 0, a = 0;
    for (int y = 0; y < size.height(); ++y)
        for (int x = 0; x < size.width(); ++x)
        {
            const QRgb pixel = scaled.pixel(x, y);
            const int alpha = qAlpha(pixel);
            mask[(y + pad) * w + x + pad] = alpha > 127;
            r += qRed(pixel) * alpha; g += qGreen(pixel) * alpha; b += qBlue(pixel) * alpha; a += alpha;
        }
    if (a > 0) { color = QColor(qBound(0, int(r / a), 255), qBound(0, int(g / a), 255), qBound(0, int(b / a), 255)); }
    QVector<float> outside = distanceTo(mask, w, h, true);
    const QVector<float> inside = distanceTo(mask, w, h, false);
    for (int i = 0; i < w * h; ++i) { outside[i] = mask[i] ? 0.5f - inside[i] : outside[i] - 0.5f; }
    return outside;
}

// Fill the frames between two keyframes, as Animate's tweens do
bool TimeLineCells::tweenKeys(int first, int last, bool shape)
{
    Layer* layer = mEditor->layers()->currentLayer();
    if (layer->type() != Layer::BITMAP || layer->locked() || last - first < 2) { return false; }
    LayerBitmap* bitmapLayer = static_cast<LayerBitmap*>(layer);
    QRect fromArea, toArea;
    const QImage from = contentOf(bitmapLayer->getBitmapImageAtFrame(first), fromArea);
    const QImage to = contentOf(bitmapLayer->getBitmapImageAtFrame(last), toArea);
    if (from.isNull() || to.isNull()) { return false; }

    TimelineHistory::instance().begin(mEditor, { layer });
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (int frame = first + 1; frame < last; ++frame)
    {
        const qreal t = static_cast<qreal>(frame - first) / (last - first);
        const QSize size(qMax(1, qRound(fromArea.width() + (toArea.width() - fromArea.width()) * t)),
                         qMax(1, qRound(fromArea.height() + (toArea.height() - fromArea.height()) * t)));
        const QPointF center = QRectF(fromArea).center() * (1 - t) + QRectF(toArea).center() * t;
        QImage image;
        int pad = 0;
        if (shape)
        {
            pad = 2;
            QColor colorA(Qt::black), colorB(Qt::black);
            const QVector<float> a = signedDistance(from, size, pad, colorA);
            const QVector<float> b = signedDistance(to, size, pad, colorB);
            const int red = qRound(colorA.red() * (1 - t) + colorB.red() * t);
            const int green = qRound(colorA.green() * (1 - t) + colorB.green() * t);
            const int blue = qRound(colorA.blue() * (1 - t) + colorB.blue() * t);
            image = QImage(size.width() + pad * 2, size.height() + pad * 2, QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < image.height(); ++y)
            {
                QRgb* line = reinterpret_cast<QRgb*>(image.scanLine(y));
                for (int x = 0; x < image.width(); ++x)
                {
                    const int i = y * image.width() + x;
                    const qreal distance = a[i] * (1 - t) + b[i] * t;
                    line[x] = qPremultiply(qRgba(red, green, blue, qRound(255 * qBound(0.0, 0.5 - distance, 1.0))));
                }
            }
        }
        else
        {
            image = from.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }
        const QPointF topLeft = center - QPointF(image.width(), image.height()) / 2;
        layer->addKeyFrame(frame, new BitmapImage(topLeft.toPoint(), image));
        mEditor->setModified(mEditor->layers()->currentLayerIndex(), frame);
    }
    QApplication::restoreOverrideCursor();
    TimelineHistory::instance().commit(mEditor);
    emit mEditor->framesModified();
    mTimeLine->updateContent();
    return true;
}

void TimeLineCells::showFrameMenu(int frame, QPoint pos)
{
    Layer* layer = mEditor->layers()->currentLayer();
    const bool hasKey = layer->keyExists(frame);
    KeyFrame* key = layer->getLastKeyFrameAtPosition(frame); // the drawing shown here

    QMenu menu(this);
    QAction* insert = menu.addAction(tr("Insert Empty Keyframe (F7)"), this, [this] { emit mTimeLine->insertKeyClick(); });
    insert->setEnabled(!hasKey);
    QAction* duplicate = menu.addAction(tr("Duplicate Keyframe (F6)"), this, [this] { emit mTimeLine->duplicateKeyClick(); });
    duplicate->setEnabled(hasKey);
    QAction* extend = menu.addAction(tr("Extend Exposure (F5)"), this, [this, layer, key] {
        layer->insertExposureAt(key->pos());
        emit mEditor->framesModified();
        mTimeLine->updateContent();
    });
    extend->setEnabled(key != nullptr);
    QAction* remove = menu.addAction(tr("Delete Keyframe"), this, [this] { emit mTimeLine->removeKeyClick(); });
    remove->setEnabled(hasKey);

    menu.addSeparator();
    // These act on the selected frames; a right click on an unselected one picks it
    auto pick = [this, layer, frame] {
        // Drop a drawing selection, so the copy takes frames (deselectAll would drop those too)
        if (mEditor->select()->somethingSelected())
        {
            mEditor->getScribbleArea()->applyTransformedSelection();
            mEditor->select()->resetSelectionProperties();
        }
        if (!layer->isFrameSelected(frame))
        {
            deselectAllLayers();
            layer->setFrameSelected(frame, true);
        }
    };
    const bool canPick = hasKey || layer->hasAnySelectedFrames();
    menu.addAction(tr("Copy Frames"), this, [this, pick] { pick(); mEditor->copy(); })->setEnabled(canPick);
    menu.addAction(tr("Cut Frames"), this, [this, pick] {
        pick();
        mEditor->copyAndCut();
        mTimeLine->updateContent();
    })->setEnabled(canPick);
    menu.addAction(tr("Paste"), this, [this] {
        mEditor->paste();
        mTimeLine->updateContent();
    })->setEnabled(mEditor->canPaste());
    menu.addAction(tr("Reverse Selected Frames"), this, [this] { reverseSelectedFrames(); })
        ->setEnabled(layer->selectedKeyFramesPositions().size() > 1);

    if (key != nullptr)
    {
        auto changed = [this, key] {
            mEditor->setModified(mEditor->layers()->currentLayerIndex(), key->pos());
            mTimeLine->updateContent();
        };
            const int next = layer->getNextKeyFramePosition(key->pos());
        if (layer->type() == Layer::BITMAP)
        {
            menu.addSeparator();
            auto tween = [this, key, next](bool shape) {
                if (!tweenKeys(key->pos(), next, shape))
                {
                    QMessageBox::information(this, tr("Tween"), tr("Draw on two keyframes with empty frames between them."));
                }
            };
            menu.addAction(tr("Motion Tween to Next Keyframe"), this, [tween] { tween(false); })->setEnabled(next > key->pos());
            menu.addAction(tr("Shape Tween to Next Keyframe"), this, [tween] { tween(true); })->setEnabled(next > key->pos());
        }
    menu.addSeparator();
        QMenu* tags = menu.addMenu(tr("Frame Tag"));
        const QStringList names = { tr("None"), tr("Key"), tr("Breakdown"), tr("In-between") };
        for (int i = 0; i < names.size(); ++i)
        {
            QAction* action = tags->addAction(names[i], this, [key, changed, i] { key->setTag(i); changed(); });
            action->setCheckable(true);
            action->setChecked(key->tag() == i);
        }
        menu.addAction(tr("Edit Note..."), this, [this, key, changed] {
            bool ok = false;
            const QString note = QInputDialog::getText(this, tr("Frame Note"), tr("Note:"), QLineEdit::Normal, key->note(), &ok);
            if (ok) { key->setNote(note); changed(); }
        });
        if (!key->note().isEmpty())
        {
            menu.addAction(key->note().left(60))->setEnabled(false);
        }
    }
    if (layer->locked())
    {
        for (QAction* action : menu.actions()) { action->setEnabled(false); }
    }
    menu.exec(mapToGlobal(pos));
}

void TimeLineCells::showLayerMenu(QPoint pos)
{
    Layer* layer = mEditor->layers()->currentLayer();
    QMenu menu(this);
    menu.addAction(tr("Layer Properties..."), this, [this, layer] { editLayerName(layer); });
    if (layer->type() == Layer::BITMAP)
    {
        QAction* clip = menu.addAction(tr("Clip to Layer Below"), this, [this, layer] {
            layer->setClipped(!layer->clipped());
            emit mEditor->framesModified();
            mEditor->getScribbleArea()->onLayerChanged(); // repaint now
            mTimeLine->updateContent();
        });
        clip->setCheckable(true);
        clip->setChecked(layer->clipped());

        QAction* mask = menu.addAction(tr("Use as Mask (hides layer below)"), this, [this, layer] {
            layer->setMask(!layer->isMask());
            emit mEditor->framesModified();
            mEditor->getScribbleArea()->onLayerChanged();
            mTimeLine->updateContent();
        });
        mask->setCheckable(true);
        mask->setChecked(layer->isMask());
    }
    menu.addSeparator();
    menu.addAction(tr("Set Folder..."), this, [this, layer] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Folder"), tr("Folder name (empty to remove):"),
                                                   QLineEdit::Normal, layer->folder(), &ok);
        if (!ok) { return; }
        layer->setFolder(name.trimmed());
        layer->setCollapsed(false);
        const Object* object = mEditor->object();
        int from = mEditor->currentLayerIndex();
        for (int i = 0; i < object->getLayerCount(); ++i)
        {
            Layer* other = object->getLayer(i);
            if (other == layer || layer->folder().isEmpty() || other->folder() != layer->folder()) { continue; }
            layer->setCollapsed(other->collapsed());
            // Move the layer next to the rest of its folder
            const int to = from > i ? i + 1 : i - 1;
            while (from != to)
            {
                const int next = from > to ? from - 1 : from + 1;
                mEditor->swapLayers(from, next);
                from = next;
            }
            mEditor->layers()->setCurrentLayer(from);
            break;
        }
        mTimeLine->updateLayerView();
        mTimeLine->updateContent();
    });
    if (!layer->folder().isEmpty())
    {
        auto show = [this, layer](bool visible) {
            for (int i = 0; i < mEditor->object()->getLayerCount(); ++i)
            {
                Layer* other = mEditor->object()->getLayer(i);
                if (other->folder() == layer->folder()) { other->setVisible(visible); }
            }
            emit mEditor->framesModified();
            mTimeLine->updateContent();
        };
        menu.addAction(tr("Show Folder"), this, [show] { show(true); });
        menu.addAction(tr("Hide Folder"), this, [show] { show(false); });
    }
    menu.exec(mapToGlobal(pos));
}

void TimeLineCells::setFolderState(const QString& folder, std::function<void(Layer*)> change)
{
    for (int i = 0; i < mEditor->object()->getLayerCount(); ++i)
    {
        Layer* layer = mEditor->object()->getLayer(i);
        if (layer->folder() == folder) { change(layer); }
    }
}

// Header columns: visibility, collapse triangle
void TimeLineCells::clickHeader(int layerIndex, int x)
{
    const Layer* top = mEditor->object()->getLayer(layerIndex);
    if (x < 17)
    {
        const bool visible = !top->visible();
        setFolderState(top->folder(), [visible](Layer* layer) { layer->setVisible(visible); });
        emit mEditor->framesModified();
    }
    else
    {
        const bool collapsed = !top->collapsed();
        setFolderState(top->folder(), [collapsed](Layer* layer) { layer->setCollapsed(collapsed); });
        mTimeLine->updateLayerView();
    }
    mTimeLine->updateContent();
}

void TimeLineCells::deselectAllLayers()
{
    for (int i = 0; i < mEditor->object()->getLayerCount(); ++i)
    {
        mEditor->object()->getLayer(i)->deselectAll();
    }
    emit mEditor->selectedFramesChanged();
}

bool TimeLineCells::hasSelectionElsewhere(const Layer* layer) const
{
    for (int i = 0; i < mEditor->object()->getLayerCount(); ++i)
    {
        const Layer* other = mEditor->object()->getLayer(i);
        if (other != layer && !other->selectedKeyFramesPositions().isEmpty()) { return true; }
    }
    return false;
}

// Move the selected frames of every layer by the same number of layers and frames
bool TimeLineCells::moveAcrossLayers(int layerDelta, int frameDelta)
{
    struct Move { Layer* from; Layer* to; int position; KeyFrame* frame; };
    QList<Move> moves;
    Object* object = mEditor->object();
    for (int i = 0; i < object->getLayerCount(); ++i)
    {
        Layer* layer = object->getLayer(i);
        for (int position : layer->selectedKeyFramesPositions())
        {
            const int target = i + layerDelta;
            if (target < 0 || target >= object->getLayerCount() || position + frameDelta < 1) { return false; }
            Layer* to = object->getLayer(target);
            const bool drawing = layer->type() == Layer::BITMAP || layer->type() == Layer::VECTOR;
            if (!drawing || to->type() != layer->type() || layer->locked() || to->locked()) { return false; }
            moves << Move{ layer, to, position, nullptr };
        }
    }
    // Never overwrite a frame that is staying where it is
    for (const Move& move : moves)
    {
        const int position = move.position + frameDelta;
        bool leaving = false;
        for (const Move& other : moves) { leaving = leaving || (other.from == move.to && other.position == position); }
        if (move.to->keyExists(position) && !leaving) { return false; }
    }

    QList<Layer*> touched;
    for (const Move& move : moves)
    {
        if (!touched.contains(move.from)) { touched << move.from; }
        if (!touched.contains(move.to)) { touched << move.to; }
    }
    TimelineHistory::instance().begin(mEditor, touched);

    for (Move& move : moves)
    {
        KeyFrame* frame = move.from->getKeyFrameAt(move.position);
        if (move.from->type() == Layer::BITMAP) { static_cast<BitmapImage*>(frame)->loadFile(); }
        move.frame = move.from->takeKeyFrame(move.position);
        // Force it to be written again under its new layer and position
        move.frame->setFileName("");
        move.frame->modification();
    }
    for (const Move& move : moves)
    {
        const int position = move.position + frameDelta;
        move.to->addKeyFrame(position, move.frame);
        move.to->setFrameSelected(position, true);
    }
    for (const Move& move : moves)
    {
        if (move.from->keyFrameCount() == 0) { move.from->addNewKeyFrameAt(1); }
    }
    TimelineHistory::instance().commit(mEditor);

    if (!moves.isEmpty()) { mEditor->layers()->setCurrentLayer(object->getLayerCount() > 0 ? mCurrentLayerNumber + layerDelta : 0); }
    mEditor->layers()->notifyAnimationLengthChanged();
    emit mEditor->framesModified();
    mTimeLine->updateContent();
    return true;
}

// Put the drawings of the selected keyframes in the opposite order (as Flash's Reverse Frames)
void TimeLineCells::reverseSelectedFrames()
{
    Layer* layer = mEditor->layers()->currentLayer();
    if (layer->locked() || (layer->type() != Layer::BITMAP && layer->type() != Layer::VECTOR)) { return; }

    QList<int> positions = layer->selectedKeyFramesPositions();
    std::sort(positions.begin(), positions.end());
    if (positions.size() < 2) { return; }

    TimelineHistory::instance().begin(mEditor, { layer });
    QList<KeyFrame*> frames;
    for (int position : positions)
    {
        if (layer->type() == Layer::BITMAP)
        {
            static_cast<BitmapImage*>(layer->getKeyFrameAt(position))->loadFile();
        }
        KeyFrame* frame = layer->takeKeyFrame(position);
        frame->setFileName(""); // written again under its new position
        frame->modification();
        frames << frame;
    }
    for (int i = 0; i < positions.size(); ++i)
    {
        layer->addKeyFrame(positions[i], frames[positions.size() - 1 - i]);
        layer->setFrameSelected(positions[i], true);
    }
    TimelineHistory::instance().commit(mEditor);
    emit mEditor->framesModified();
    mEditor->getScribbleArea()->onLayerChanged();
    mTimeLine->updateContent();
}

// Start frame of the block whose right edge is under the pointer, or 0. Only blocks
// followed by another keyframe have an edge to drag.
int TimeLineCells::spanEndAt(const QPoint& pos) const
{
    const int layerNumber = getLayerNumber(pos.y());
    if (layerNumber < 0 || layerNumber >= mEditor->object()->getLayerCount()) { return 0; }
    const Layer* layer = mEditor->object()->getLayer(layerNumber);
    if (layer->locked() || (layer->type() != Layer::BITMAP && layer->type() != Layer::VECTOR)) { return 0; }

    const int frame = getFrameNumber(pos.x() - 5); // the edge zone reaches into the next cell
    for (int end : { frame, frame + 1 })
    {
        if (end < 1 || std::abs(pos.x() - getFrameX(end)) > 4 || !layer->keyExists(end + 1)) { continue; }
        KeyFrame* key = layer->getLastKeyFrameAtPosition(end);
        if (key != nullptr) { return key->pos(); }
    }
    return 0;
}

// Make the block end on newEnd, pushing or pulling every later keyframe of the layer
void TimeLineCells::resizeSpan(int newEnd)
{
    Layer* layer = mEditor->object()->getLayer(mResizeLayer);
    QList<int> later;
    layer->foreachKeyFrame([&](KeyFrame* key) { if (key->pos() > mResizeStart) { later << key->pos(); } });
    if (later.isEmpty()) { return; }
    std::sort(later.begin(), later.end());

    const int delta = qMax(newEnd, mResizeStart) + 1 - later.first(); // at least one frame long
    if (delta == 0) { return; }
    if (!mResizeChanged)
    {
        TimelineHistory::instance().begin(mEditor, { layer });
        mResizeChanged = true;
        layer->deselectAll();
    }

    QList<KeyFrame*> frames;
    for (int position : later)
    {
        if (layer->type() == Layer::BITMAP)
        {
            static_cast<BitmapImage*>(layer->getKeyFrameAt(position))->loadFile();
        }
        KeyFrame* frame = layer->takeKeyFrame(position);
        frame->setFileName(""); // written again under its new position
        frame->modification();
        frames << frame;
    }
    for (int i = 0; i < later.size(); ++i) { layer->addKeyFrame(later[i] + delta, frames[i]); }

    mEditor->layers()->notifyAnimationLengthChanged();
    emit mEditor->framesModified();
    mTimeLine->updateContent();
}
