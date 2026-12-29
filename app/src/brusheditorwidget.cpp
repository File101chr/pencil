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

#include "brusheditorwidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QTabWidget>
#include <QVBoxLayout>

#include "brushpresetmanager.h"

namespace {

void addSliderRow(QGridLayout* grid,
                  int row,
                  const QString& labelText,
                  qreal minVal,
                  qreal maxVal,
                  const QString& suffix,
                  QSlider*& outSlider,
                  QDoubleSpinBox*& outSpin,
                  QObject* receiver,
                  const std::function<void()>& onChanged)
{
    auto* label = new QLabel(labelText);
    outSlider = new QSlider(Qt::Horizontal);
    outSlider->setRange(qRound(minVal), qRound(maxVal));

    outSpin = new QDoubleSpinBox;
    outSpin->setRange(minVal, maxVal);
    outSpin->setDecimals(0);
    outSpin->setSuffix(suffix);
    outSpin->setFixedWidth(64);

    QObject::connect(outSlider, &QSlider::valueChanged, receiver, [outSpin, onChanged](int v) {
        if (qRound(outSpin->value()) != v) {
            outSpin->blockSignals(true);
            outSpin->setValue(v);
            outSpin->blockSignals(false);
        }
        onChanged();
    });
    QObject::connect(outSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), receiver, [outSlider, onChanged](double v) {
        if (outSlider->value() != qRound(v)) {
            outSlider->blockSignals(true);
            outSlider->setValue(qRound(v));
            outSlider->blockSignals(false);
        }
        onChanged();
    });

    grid->addWidget(label, row, 0);
    grid->addWidget(outSlider, row, 1);
    grid->addWidget(outSpin, row, 2);
}

} // namespace

BrushEditorWidget::BrushEditorWidget(QWidget* parent)
    : BaseDockWidget(parent)
{
    setWindowTitle(tr("Brush Editor"));
}

void BrushEditorWidget::initUI()
{
    auto* rootWidget = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(rootWidget);
    rootLayout->setContentsMargins(4, 4, 4, 4);
    rootLayout->setSpacing(4);

    // Classic Win95 sunken preview frame
    auto* previewFrame = new QFrame(rootWidget);
    previewFrame->setFrameStyle(QFrame::Panel | QFrame::Sunken);
    previewFrame->setLineWidth(2);
    auto* previewLayout = new QVBoxLayout(previewFrame);
    previewLayout->setContentsMargins(2, 2, 2, 2);

    mPreviewLabel = new QLabel(previewFrame);
    mPreviewLabel->setFixedHeight(40);
    mPreviewLabel->setAlignment(Qt::AlignCenter);
    previewLayout->addWidget(mPreviewLabel);
    rootLayout->addWidget(previewFrame);

    // Brush preset list (Win95 sunken list)
    mPresetList = new QListWidget(rootWidget);
    mPresetList->setFrameStyle(QFrame::Panel | QFrame::Sunken);
    mPresetList->setLineWidth(2);
    mPresetList->setIconSize(QSize(72, 22));
    mPresetList->setMinimumHeight(105);
    mPresetList->setMaximumHeight(150);
    rootLayout->addWidget(mPresetList);

    // Preset action buttons
    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(3);
    mNewBtn = new QPushButton(tr("+ New"), rootWidget);
    mCopyBtn = new QPushButton(tr("Copy"), rootWidget);
    mDeleteBtn = new QPushButton(tr("- Del"), rootWidget);
    mResetBtn = new QPushButton(tr("Reset"), rootWidget);
    for (QPushButton* btn : { mNewBtn, mCopyBtn, mDeleteBtn, mResetBtn })
    {
        btn->setMinimumHeight(22);
        btnRow->addWidget(btn);
    }
    rootLayout->addLayout(btnRow);

    // FireAlpaca-style parameter tabs in classic Win95 QTabWidget
    auto* tabs = new QTabWidget(rootWidget);

    // --- Tab 1: Basic ---
    auto* basicTab = new QWidget(tabs);
    auto* basicGrid = new QGridLayout(basicTab);
    basicGrid->setContentsMargins(6, 6, 6, 6);
    basicGrid->setSpacing(4);

    basicGrid->addWidget(new QLabel(tr("Name:")), 0, 0);
    mNameEdit = new QLineEdit(basicTab);
    basicGrid->addWidget(mNameEdit, 0, 1, 1, 2);

    basicGrid->addWidget(new QLabel(tr("Type:")), 1, 0);
    mTipShapeCombo = new QComboBox(basicTab);
    for (int i = 0; i <= 5; ++i)
    {
        mTipShapeCombo->addItem(BrushPreset::tipShapeName(static_cast<BrushPreset::TipShape>(i)), i);
    }
    basicGrid->addWidget(mTipShapeCombo, 1, 1, 1, 2);

    auto emitEdit = [this]() { onParameterEdited(); };
    addSliderRow(basicGrid, 2, tr("Width:"), 1, 200, tr(" px"), mWidthSlider, mWidthSpin, this, emitEdit);
    addSliderRow(basicGrid, 3, tr("Min Size:"), 0, 100, tr(" %"), mMinSizeSlider, mMinSizeSpin, this, emitEdit);
    addSliderRow(basicGrid, 4, tr("Opacity:"), 1, 100, tr(" %"), mOpacitySlider, mOpacitySpin, this, emitEdit);
    addSliderRow(basicGrid, 5, tr("Softness:"), 0, 100, tr(" %"), mFeatherSlider, mFeatherSpin, this, emitEdit);
    addSliderRow(basicGrid, 6, tr("Spacing:"), 1, 200, tr(" %"), mSpacingSlider, mSpacingSpin, this, emitEdit);
    basicGrid->setRowStretch(7, 1);
    tabs->addTab(basicTab, tr("Basic"));

    // --- Tab 2: Shape & Scatter ---
    auto* shapeTab = new QWidget(tabs);
    auto* shapeGrid = new QGridLayout(shapeTab);
    shapeGrid->setContentsMargins(6, 6, 6, 6);
    shapeGrid->setSpacing(4);

    addSliderRow(shapeGrid, 0, tr("Roundness:"), 10, 100, tr(" %"), mRoundnessSlider, mRoundnessSpin, this, emitEdit);
    addSliderRow(shapeGrid, 1, tr("Angle:"), 0, 360, tr("°"), mAngleSlider, mAngleSpin, this, emitEdit);
    addSliderRow(shapeGrid, 2, tr("Angle Jitter:"), 0, 100, tr(" %"), mAngleJitterSlider, mAngleJitterSpin, this, emitEdit);
    addSliderRow(shapeGrid, 3, tr("Scatter:"), 0, 200, tr(" %"), mScatterSlider, mScatterSpin, this, emitEdit);
    addSliderRow(shapeGrid, 4, tr("Size Jitter:"), 0, 100, tr(" %"), mSizeJitterSlider, mSizeJitterSpin, this, emitEdit);
    shapeGrid->setRowStretch(5, 1);
    tabs->addTab(shapeTab, tr("Shape"));

    // --- Tab 3: Dynamics ---
    auto* dynTab = new QWidget(tabs);
    auto* dynLayout = new QVBoxLayout(dynTab);
    dynLayout->setContentsMargins(8, 8, 8, 8);
    dynLayout->setSpacing(6);

    mSizePressureCheck = new QCheckBox(tr("Size by Pressure"), dynTab);
    mOpacityPressureCheck = new QCheckBox(tr("Opacity by Pressure"), dynTab);
    mRotateToStrokeCheck = new QCheckBox(tr("Rotate Along Stroke"), dynTab);
    mAntiAliasingCheck = new QCheckBox(tr("Anti-Aliasing (Smooth Edges)"), dynTab);

    dynLayout->addWidget(mSizePressureCheck);
    dynLayout->addWidget(mOpacityPressureCheck);
    dynLayout->addWidget(mRotateToStrokeCheck);
    dynLayout->addWidget(mAntiAliasingCheck);
    dynLayout->addStretch(1);
    tabs->addTab(dynTab, tr("Dynamics"));

    rootLayout->addWidget(tabs, 1);
    // Scrollable, so the panel never forces the window to be taller than the screen
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(rootWidget);
    setWidget(scroll);

    // Connections
    BrushPresetManager* mgr = BrushPresetManager::instance();
    connect(mgr, &BrushPresetManager::presetsChanged, this, &BrushEditorWidget::onPresetsChanged);
    connect(mgr, &BrushPresetManager::activePresetChanged, this, &BrushEditorWidget::onActivePresetChanged);

    connect(mPresetList, &QListWidget::currentRowChanged, this, &BrushEditorWidget::onPresetRowChanged);
    connect(mNewBtn, &QPushButton::clicked, this, &BrushEditorWidget::onNewPreset);
    connect(mCopyBtn, &QPushButton::clicked, this, &BrushEditorWidget::onDuplicatePreset);
    connect(mDeleteBtn, &QPushButton::clicked, this, &BrushEditorWidget::onDeletePreset);
    connect(mResetBtn, &QPushButton::clicked, this, &BrushEditorWidget::onResetPresets);

    connect(mNameEdit, &QLineEdit::editingFinished, this, &BrushEditorWidget::onParameterEdited);
    connect(mTipShapeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BrushEditorWidget::onParameterEdited);
    connect(mSizePressureCheck, &QCheckBox::toggled, this, &BrushEditorWidget::onParameterEdited);
    connect(mOpacityPressureCheck, &QCheckBox::toggled, this, &BrushEditorWidget::onParameterEdited);
    connect(mRotateToStrokeCheck, &QCheckBox::toggled, this, &BrushEditorWidget::onParameterEdited);
    connect(mAntiAliasingCheck, &QCheckBox::toggled, this, &BrushEditorWidget::onParameterEdited);

    refreshPresetList();
    loadPresetIntoControls(mgr->activePreset());
}

void BrushEditorWidget::updateUI()
{
    refreshPresetList();
    loadPresetIntoControls(BrushPresetManager::instance()->activePreset());
}

void BrushEditorWidget::onPresetsChanged()
{
    if (!mUpdatingUI)
    {
        refreshPresetList();
    }
}

void BrushEditorWidget::onActivePresetChanged(const BrushPreset& preset)
{
    if (!mUpdatingUI)
    {
        loadPresetIntoControls(preset);
    }
}

void BrushEditorWidget::onPresetRowChanged(int row)
{
    if (mUpdatingUI || row < 0)
        return;

    BrushPresetManager::instance()->selectPreset(row);
}

void BrushEditorWidget::onParameterEdited()
{
    if (mUpdatingUI)
        return;

    mUpdatingUI = true;
    const BrushPreset updated = readPresetFromControls();
    BrushPresetManager::instance()->updateActivePreset(updated);
    updatePreview(updated);

    // Update active list item text & mini icon without resetting scroll
    const int row = BrushPresetManager::instance()->activeIndex();
    if (QListWidgetItem* item = mPresetList->item(row))
    {
        item->setText(updated.name);
        item->setIcon(QIcon(updated.renderStrokePreview(72, 22, QColor(220, 224, 224), QColor(34, 34, 34))));
    }
    mUpdatingUI = false;
}

void BrushEditorWidget::onNewPreset()
{
    BrushPreset p;
    p.name = tr("New Brush");
    BrushPresetManager::instance()->addPreset(p);
    mNameEdit->setFocus();
    mNameEdit->selectAll();
}

void BrushEditorWidget::onDuplicatePreset()
{
    const int row = mPresetList->currentRow();
    if (row >= 0)
    {
        BrushPresetManager::instance()->duplicatePreset(row);
    }
}

void BrushEditorWidget::onDeletePreset()
{
    const int row = mPresetList->currentRow();
    if (row >= 0)
    {
        BrushPresetManager::instance()->removePreset(row);
    }
}

void BrushEditorWidget::onResetPresets()
{
    if (QMessageBox::question(this,
                              tr("Reset Brushes"),
                              tr("Restore default FireAlpaca-style brush presets?")) == QMessageBox::Yes)
    {
        BrushPresetManager::instance()->resetToDefaults();
    }
}

void BrushEditorWidget::refreshPresetList()
{
    mUpdatingUI = true;
    mPresetList->clear();
    const BrushPresetManager* mgr = BrushPresetManager::instance();
    const auto& presets = mgr->presets();
    for (const BrushPreset& p : presets)
    {
        auto* item = new QListWidgetItem(
            QIcon(p.renderStrokePreview(72, 22, QColor(220, 224, 224), QColor(34, 34, 34))),
            p.name);
        mPresetList->addItem(item);
    }
    mPresetList->setCurrentRow(mgr->activeIndex());
    mDeleteBtn->setEnabled(presets.size() > 1);
    mUpdatingUI = false;
}

void BrushEditorWidget::loadPresetIntoControls(const BrushPreset& preset)
{
    mUpdatingUI = true;

    mNameEdit->setText(preset.name);
    mTipShapeCombo->setCurrentIndex(static_cast<int>(preset.tipShape));

    mWidthSlider->setValue(qRound(preset.width));
    mWidthSpin->setValue(preset.width);

    mMinSizeSlider->setValue(qRound(preset.minSizePercent));
    mMinSizeSpin->setValue(preset.minSizePercent);

    mOpacitySlider->setValue(qRound(preset.opacity));
    mOpacitySpin->setValue(preset.opacity);

    mFeatherSlider->setValue(qRound(preset.feather));
    mFeatherSpin->setValue(preset.feather);

    mSpacingSlider->setValue(qRound(preset.spacing));
    mSpacingSpin->setValue(preset.spacing);

    mRoundnessSlider->setValue(qRound(preset.roundness));
    mRoundnessSpin->setValue(preset.roundness);

    mAngleSlider->setValue(qRound(preset.angle));
    mAngleSpin->setValue(preset.angle);

    mAngleJitterSlider->setValue(qRound(preset.angleJitter));
    mAngleJitterSpin->setValue(preset.angleJitter);

    mScatterSlider->setValue(qRound(preset.scatter));
    mScatterSpin->setValue(preset.scatter);

    mSizeJitterSlider->setValue(qRound(preset.sizeJitter));
    mSizeJitterSpin->setValue(preset.sizeJitter);

    mSizePressureCheck->setChecked(preset.sizeByPressure);
    mOpacityPressureCheck->setChecked(preset.opacityByPressure);
    mRotateToStrokeCheck->setChecked(preset.rotateToStroke);
    mAntiAliasingCheck->setChecked(preset.antiAliasing);

    updatePreview(preset);

    mUpdatingUI = false;
}

void BrushEditorWidget::updatePreview(const BrushPreset& preset)
{
    const int w = qMax(160, mPreviewLabel->width() > 20 ? mPreviewLabel->width() : 200);
    mPreviewLabel->setPixmap(preset.renderStrokePreview(w, 38, QColor(220, 224, 224), QColor(34, 34, 34)));
}

BrushPreset BrushEditorWidget::readPresetFromControls() const
{
    BrushPreset p = BrushPresetManager::instance()->activePreset();
    p.name = mNameEdit->text().trimmed().isEmpty() ? tr("Brush") : mNameEdit->text().trimmed();
    p.tipShape = static_cast<BrushPreset::TipShape>(mTipShapeCombo->currentData().toInt());
    p.width = mWidthSpin->value();
    p.minSizePercent = mMinSizeSpin->value();
    p.opacity = mOpacitySpin->value();
    p.feather = mFeatherSpin->value();
    p.spacing = mSpacingSpin->value();
    p.roundness = mRoundnessSpin->value();
    p.angle = mAngleSpin->value();
    p.angleJitter = mAngleJitterSpin->value();
    p.scatter = mScatterSpin->value();
    p.sizeJitter = mSizeJitterSpin->value();
    p.sizeByPressure = mSizePressureCheck->isChecked();
    p.opacityByPressure = mOpacityPressureCheck->isChecked();
    p.rotateToStroke = mRotateToStrokeCheck->isChecked();
    p.antiAliasing = mAntiAliasingCheck->isChecked();
    return p;
}
