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

#include "brushpresetmanager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>

BrushPresetManager::BrushPresetManager(QObject* parent)
    : QObject(parent)
{
    load();
}

BrushPresetManager* BrushPresetManager::instance()
{
    static BrushPresetManager sInstance;
    return &sInstance;
}

BrushPreset BrushPresetManager::activePreset() const
{
    if (mActiveIndex >= 0 && mActiveIndex < mPresets.size())
    {
        return mPresets[mActiveIndex];
    }
    if (!mPresets.isEmpty())
    {
        return mPresets.first();
    }
    return BrushPreset();
}

void BrushPresetManager::selectPreset(int index)
{
    if (index < 0 || index >= mPresets.size())
        return;

    mActiveIndex = index;
    save();
    emit activePresetChanged(mPresets[mActiveIndex]);
}

void BrushPresetManager::updateActivePreset(const BrushPreset& preset)
{
    if (mActiveIndex < 0 || mActiveIndex >= mPresets.size())
        return;

    BrushPreset updated = preset;
    if (updated.id.isEmpty())
    {
        updated.id = mPresets[mActiveIndex].id;
    }
    mPresets[mActiveIndex] = updated;
    save();
    emit presetsChanged();
    emit activePresetChanged(updated);
}

int BrushPresetManager::addPreset(const BrushPreset& preset)
{
    BrushPreset p = preset;
    if (p.id.isEmpty())
    {
        p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    p.isBuiltIn = false;
    mPresets.append(p);
    mActiveIndex = mPresets.size() - 1;
    save();
    emit presetsChanged();
    emit activePresetChanged(mPresets[mActiveIndex]);
    return mActiveIndex;
}

int BrushPresetManager::duplicatePreset(int index)
{
    if (index < 0 || index >= mPresets.size())
        return -1;

    BrushPreset copy = mPresets[index];
    copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    copy.name = copy.name + tr(" Copy");
    copy.isBuiltIn = false;
    mPresets.insert(index + 1, copy);
    mActiveIndex = index + 1;
    save();
    emit presetsChanged();
    emit activePresetChanged(mPresets[mActiveIndex]);
    return mActiveIndex;
}

bool BrushPresetManager::removePreset(int index)
{
    if (mPresets.size() <= 1 || index < 0 || index >= mPresets.size())
        return false;

    mPresets.removeAt(index);
    if (mActiveIndex >= mPresets.size())
    {
        mActiveIndex = mPresets.size() - 1;
    }
    save();
    emit presetsChanged();
    emit activePresetChanged(mPresets[mActiveIndex]);
    return true;
}

void BrushPresetManager::resetToDefaults()
{
    mPresets = defaultPresets();
    mActiveIndex = 0;
    save();
    emit presetsChanged();
    emit activePresetChanged(mPresets[mActiveIndex]);
}

QString BrushPresetManager::storageFilePath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return dir + QStringLiteral("/brushes.json");
}

void BrushPresetManager::load()
{
    mPresets.clear();
    const QString path = storageFilePath();
    QFile file(path);
    if (file.open(QIODevice::ReadOnly))
    {
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        file.close();
        if (doc.isObject())
        {
            const QJsonObject root = doc.object();
            const QJsonArray arr = root["presets"].toArray();
            for (const QJsonValue& val : arr)
            {
                if (val.isObject())
                {
                    mPresets.append(BrushPreset::fromJson(val.toObject()));
                }
            }
            mActiveIndex = qBound(0, root["activeIndex"].toInt(0), qMax(0, mPresets.size() - 1));
        }
    }

    if (mPresets.isEmpty())
    {
        mPresets = defaultPresets();
        mActiveIndex = 0;
    }
}

void BrushPresetManager::save() const
{
    const QString path = storageFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    QJsonArray arr;
    for (const BrushPreset& p : mPresets)
    {
        arr.append(p.toJson());
    }
    QJsonObject root;
    root["activeIndex"] = mActiveIndex;
    root["presets"] = arr;

    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
    {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        file.close();
    }
}

QVector<BrushPreset> BrushPresetManager::defaultPresets()
{
    QVector<BrushPreset> list;

    {
        BrushPreset p;
        p.id = QStringLiteral("builtin_gpen");
        p.name = QObject::tr("Pen (G-Pen)");
        p.tipShape = BrushPreset::TipShape::Round;
        p.width = 16.0;
        p.minSizePercent = 10.0;
        p.opacity = 100.0;
        p.feather = 5.0;
        p.spacing = 8.0;
        p.sizeByPressure = true;
        p.opacityByPressure = false;
        p.antiAliasing = true;
        p.isBuiltIn = true;
        list.append(p);
    }
    {
        BrushPreset p;
        p.id = QStringLiteral("builtin_pencil");
        p.name = QObject::tr("Pencil (Textured)");
        p.tipShape = BrushPreset::TipShape::Chalk;
        p.width = 18.0;
        p.minSizePercent = 20.0;
        p.opacity = 85.0;
        p.feather = 15.0;
        p.spacing = 10.0;
        p.angleJitter = 30.0;
        p.sizeByPressure = true;
        p.opacityByPressure = true;
        p.antiAliasing = true;
        p.isBuiltIn = true;
        list.append(p);
    }
    {
        BrushPreset p;
        p.id = QStringLiteral("builtin_airbrush");
        p.name = QObject::tr("Airbrush");
        p.tipShape = BrushPreset::TipShape::SoftAirbrush;
        p.width = 48.0;
        p.minSizePercent = 30.0;
        p.opacity = 35.0;
        p.feather = 95.0;
        p.spacing = 10.0;
        p.sizeByPressure = true;
        p.opacityByPressure = true;
        p.antiAliasing = true;
        p.isBuiltIn = true;
        list.append(p);
    }
    {
        BrushPreset p;
        p.id = QStringLiteral("builtin_watercolor");
        p.name = QObject::tr("Watercolor");
        p.tipShape = BrushPreset::TipShape::Round;
        p.width = 32.0;
        p.minSizePercent = 25.0;
        p.opacity = 45.0;
        p.feather = 55.0;
        p.spacing = 12.0;
        p.sizeByPressure = true;
        p.opacityByPressure = true;
        p.antiAliasing = true;
        p.isBuiltIn = true;
        list.append(p);
    }
    {
        BrushPreset p;
        p.id = QStringLiteral("builtin_calligraphy");
        p.name = QObject::tr("Flat / Calligraphy");
        p.tipShape = BrushPreset::TipShape::Round;
        p.width = 26.0;
        p.minSizePercent = 25.0;
        p.opacity = 100.0;
        p.feather = 5.0;
        p.spacing = 6.0;
        p.roundness = 30.0;
        p.angle = 35.0;
        p.sizeByPressure = true;
        p.opacityByPressure = false;
        p.antiAliasing = true;
        p.isBuiltIn = true;
        list.append(p);
    }
    {
        BrushPreset p;
        p.id = QStringLiteral("builtin_bristle");
        p.name = QObject::tr("Dry Bristle");
        p.tipShape = BrushPreset::TipShape::Bristle;
        p.width = 30.0;
        p.minSizePercent = 20.0;
        p.opacity = 80.0;
        p.feather = 10.0;
        p.spacing = 12.0;
        p.rotateToStroke = true;
        p.sizeByPressure = true;
        p.opacityByPressure = true;
        p.antiAliasing = true;
        p.isBuiltIn = true;
        list.append(p);
    }
    {
        BrushPreset p;
        p.id = QStringLiteral("builtin_pixel");
        p.name = QObject::tr("Pixel / Square");
        p.tipShape = BrushPreset::TipShape::Square;
        p.width = 8.0;
        p.minSizePercent = 100.0;
        p.opacity = 100.0;
        p.feather = 0.0;
        p.spacing = 10.0;
        p.sizeByPressure = false;
        p.opacityByPressure = false;
        p.antiAliasing = false;
        p.isBuiltIn = true;
        list.append(p);
    }
    {
        BrushPreset p;
        p.id = QStringLiteral("builtin_stipple");
        p.name = QObject::tr("Scatter / Stipple");
        p.tipShape = BrushPreset::TipShape::Stipple;
        p.width = 28.0;
        p.minSizePercent = 20.0;
        p.opacity = 90.0;
        p.feather = 10.0;
        p.spacing = 40.0;
        p.scatter = 85.0;
        p.sizeJitter = 45.0;
        p.angleJitter = 100.0;
        p.sizeByPressure = true;
        p.opacityByPressure = true;
        p.antiAliasing = true;
        p.isBuiltIn = true;
        list.append(p);
    }

    return list;
}
