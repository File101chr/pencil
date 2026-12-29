/*

Pencil2D - Traditional Animation Software
Copyright (C) 2012-2020 Matthew Chiawen Chang

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; version 2 of the License.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

*/
#ifndef BRUSHEDITORWIDGET_H
#define BRUSHEDITORWIDGET_H

#include "basedockwidget.h"
#include "brushpreset.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSlider;

class BrushEditorWidget : public BaseDockWidget
{
    Q_OBJECT

public:
    explicit BrushEditorWidget(QWidget* parent = nullptr);
    ~BrushEditorWidget() override = default;

    void initUI() override;
    void updateUI() override;

private slots:
    void onPresetRowChanged(int row);
    void onPresetsChanged();
    void onActivePresetChanged(const BrushPreset& preset);
    void onParameterEdited();

    void onNewPreset();
    void onDuplicatePreset();
    void onDeletePreset();
    void onResetPresets();

private:
    void refreshPresetList();
    void loadPresetIntoControls(const BrushPreset& preset);
    void updatePreview(const BrushPreset& preset);
    BrushPreset readPresetFromControls() const;

    QLabel* mPreviewLabel = nullptr;
    QListWidget* mPresetList = nullptr;

    QPushButton* mNewBtn = nullptr;
    QPushButton* mCopyBtn = nullptr;
    QPushButton* mDeleteBtn = nullptr;
    QPushButton* mResetBtn = nullptr;

    QLineEdit* mNameEdit = nullptr;
    QComboBox* mTipShapeCombo = nullptr;

    QSlider* mWidthSlider = nullptr;
    QDoubleSpinBox* mWidthSpin = nullptr;

    QSlider* mMinSizeSlider = nullptr;
    QDoubleSpinBox* mMinSizeSpin = nullptr;

    QSlider* mOpacitySlider = nullptr;
    QDoubleSpinBox* mOpacitySpin = nullptr;

    QSlider* mFeatherSlider = nullptr;
    QDoubleSpinBox* mFeatherSpin = nullptr;

    QSlider* mSpacingSlider = nullptr;
    QDoubleSpinBox* mSpacingSpin = nullptr;

    QSlider* mRoundnessSlider = nullptr;
    QDoubleSpinBox* mRoundnessSpin = nullptr;

    QSlider* mAngleSlider = nullptr;
    QDoubleSpinBox* mAngleSpin = nullptr;

    QSlider* mAngleJitterSlider = nullptr;
    QDoubleSpinBox* mAngleJitterSpin = nullptr;

    QSlider* mScatterSlider = nullptr;
    QDoubleSpinBox* mScatterSpin = nullptr;

    QSlider* mSizeJitterSlider = nullptr;
    QDoubleSpinBox* mSizeJitterSpin = nullptr;

    QCheckBox* mSizePressureCheck = nullptr;
    QCheckBox* mOpacityPressureCheck = nullptr;
    QCheckBox* mRotateToStrokeCheck = nullptr;
    QCheckBox* mAntiAliasingCheck = nullptr;

    bool mUpdatingUI = false;
};

#endif // BRUSHEDITORWIDGET_H
