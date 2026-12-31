#ifndef TIMELINEHISTORY_H
#define TIMELINEHISTORY_H

// Undo/redo for operations that rearrange or rewrite whole keyframes (moving frames
// between layers, reversing, tweens, updating symbol instances). It keeps a copy of
// the affected layers, separately from the drawing undo (Ctrl+Z).

#include <QList>
#include <QMap>
#include <QPair>
#include <memory>
#include "bitmapimage.h"
#include "editor.h"
#include "layer.h"
#include "object.h"
#include "scribblearea.h"

class TimelineHistory
{
public:
    static TimelineHistory& instance() { static TimelineHistory history; return history; }

    // Call before changing the layers, then commit() once the change is done
    void begin(Editor* editor, const QList<Layer*>& layers)
    {
        mPending = Step();
        mPending.object = editor->object();
        for (Layer* layer : layers) { mPending.layers << capture(layer); }
    }

    void commit(Editor* editor)
    {
        for (Snapshot& s : mPending.layers) { s.after = signature(editor->object()->findLayerById(s.layerId)); }
        mUndo << mPending;
        while (mUndo.size() > 10) { mUndo.removeFirst(); }
        mRedo.clear();
        mPending = Step();
    }

    bool canUndo(Editor* editor) const { return !mUndo.isEmpty() && mUndo.last().object == editor->object(); }
    bool canRedo(Editor* editor) const { return !mRedo.isEmpty() && mRedo.last().object == editor->object(); }

    // True if someone edited those layers after the step, so reverting would lose that work
    bool changedSince(Editor* editor, bool redo) const
    {
        const Step& step = redo ? mRedo.last() : mUndo.last();
        for (const Snapshot& s : step.layers)
        {
            Layer* layer = editor->object()->findLayerById(s.layerId);
            if (layer != nullptr && signature(layer) != s.after) { return true; }
        }
        return false;
    }

    void apply(Editor* editor, bool redo)
    {
        QList<Step>& from = redo ? mRedo : mUndo;
        QList<Step>& to = redo ? mUndo : mRedo;
        const Step step = from.takeLast();
        Step inverse;
        inverse.object = step.object;
        for (const Snapshot& s : step.layers)
        {
            Layer* layer = editor->object()->findLayerById(s.layerId);
            if (layer == nullptr) { continue; }
            Snapshot current = capture(layer);

            QList<int> positions;
            layer->foreachKeyFrame([&](KeyFrame* key) { positions << key->pos(); });
            for (int position : positions) { delete layer->takeKeyFrame(position); }
            for (auto it = s.frames.cbegin(); it != s.frames.cend(); ++it)
            {
                layer->addKeyFrame(it.key(), copyOf(it.value().get()));
            }
            current.after = signature(layer);
            inverse.layers << current;
        }
        to << inverse;
        emit editor->framesModified();
        emit editor->updateTimeLine();
        editor->getScribbleArea()->onLayerChanged();
    }

private:
    using Signature = QList<QPair<int, qint64>>;
    struct Snapshot
    {
        int layerId = 0;
        QMap<int, std::shared_ptr<KeyFrame>> frames;
        Signature after;
    };
    struct Step
    {
        const Object* object = nullptr; // steps of a closed project are ignored
        QList<Snapshot> layers;
    };

    static KeyFrame* copyOf(KeyFrame* source)
    {
        if (BitmapImage* bitmap = dynamic_cast<BitmapImage*>(source)) { bitmap->loadFile(); }
        KeyFrame* copy = source->clone();
        copy->setFileName(""); // written again when the project is saved
        copy->modification();
        return copy;
    }

    static Snapshot capture(Layer* layer)
    {
        Snapshot s;
        s.layerId = layer->id();
        QList<KeyFrame*> keys;
        layer->foreachKeyFrame([&](KeyFrame* key) { keys << key; });
        for (KeyFrame* key : keys) { s.frames.insert(key->pos(), std::shared_ptr<KeyFrame>(copyOf(key))); }
        return s;
    }

    static Signature signature(Layer* layer)
    {
        Signature result;
        if (layer == nullptr) { return result; }
        layer->foreachKeyFrame([&](KeyFrame* key) {
            BitmapImage* bitmap = dynamic_cast<BitmapImage*>(key);
            const qint64 pixels = bitmap && bitmap->isLoaded() ? bitmap->image()->cacheKey() : 0;
            result << qMakePair(key->pos(), pixels);
        });
        return result;
    }

    Step mPending;
    QList<Step> mUndo, mRedo;
};

#endif
