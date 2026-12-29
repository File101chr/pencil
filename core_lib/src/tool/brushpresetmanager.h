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

#ifndef BRUSHPRESETMANAGER_H
#define BRUSHPRESETMANAGER_H

#include <QObject>
#include <QVector>
#include "brushpreset.h"

class BrushPresetManager : public QObject
{
    Q_OBJECT

public:
    explicit BrushPresetManager(QObject* parent = nullptr);

    static BrushPresetManager* instance();

    const QVector<BrushPreset>& presets() const { return mPresets; }
    int activeIndex() const { return mActiveIndex; }
    BrushPreset activePreset() const;

    void selectPreset(int index);
    void updateActivePreset(const BrushPreset& preset);
    int addPreset(const BrushPreset& preset);
    int duplicatePreset(int index);
    bool removePreset(int index);
    void resetToDefaults();

    void load();
    void save() const;

    static QVector<BrushPreset> defaultPresets();

signals:
    void presetsChanged();
    void activePresetChanged(const BrushPreset& preset);

private:
    QString storageFilePath() const;

    QVector<BrushPreset> mPresets;
    int mActiveIndex = 0;
};

#endif // BRUSHPRESETMANAGER_H
