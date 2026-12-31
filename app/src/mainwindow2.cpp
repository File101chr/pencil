/*

Pencil2D - Traditional Animation Software
Copyright (C) 2005-2007 Patrick Corrieri & Pascal Naidon
Copyright (C) 2008-2009 Mj Mendoza IV
Copyright (C) 2012-2020 Matthew Chiawen Chang

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; version 2 of the License.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

*/

#include <QHoverEvent>
#include <QScrollArea>
#include <functional>
#include <QDockWidget>
#include <QPushButton>
#include <QShortcut>
#include "mainwindow2.h"
#include "ui_mainwindow2.h"

// Qt headers
#include <QActionGroup>
#include <QDir>
#include <QList>
#include <QSettings>
#include <QMenu>
#include <QFile>
#include <QMessageBox>
#include <QProgressDialog>
#include <QTabletEvent>
#include <QStandardPaths>
#include <QDateTime>
#include <QLabel>
#include <QClipboard>
#include <QToolBar>
#include <QToolButton>
#include <QDebug>
#include <QLineEdit>
#include <QSpinBox>

// core_lib headers
#include <QDialog>
#include <QTimer>
#include <QPainter>
#include <QPainter>
#include <QMouseEvent>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QCheckBox>
#include <QListWidget>
#include <QInputDialog>
#include <QDir>
#include <QRegularExpression>
#include <QtMath>
#include "layerbitmap.h"
#include "bitmapimage.h"
#include "pencildef.h"
#include "timelinehistory.h"
#include "pencilsettings.h"
#include "object.h"
#include "editor.h"

#include "filemanager.h"
#include "colormanager.h"
#include "layermanager.h"
#include "toolmanager.h"
#include "playbackmanager.h"
#include "selectionmanager.h"
#include "soundmanager.h"
#include "viewmanager.h"
#include "selectionmanager.h"
#include "undoredomanager.h"

#include "actioncommands.h"
#include "fileformat.h"     //contains constants used by Pencil File Format
#include "util.h"
#include "undoredocommand.h"

// app headers
#include "brusheditorwidget.h"
#include "colorbox.h"
#include "colorinspector.h"
#include "colorpalettewidget.h"
#include "tooloptionwidget.h"
#include "preferencesdialog.h"
#include "timeline.h"
#include "toolbox.h"
#include "onionskinwidget.h"
#include "pegbaralignmentdialog.h"
#include "addtransparencytopaperdialog.h"
#include "repositionframesdialog.h"

#include "errordialog.h"
#include "filedialog.h"
#include "importimageseqdialog.h"
#include "importlayersdialog.h"
#include "importpositiondialog.h"
#include "layeropacitydialog.h"
#include "recentfilemenu.h"
#include "shortcutfilter.h"
#include "app_util.h"
#include "presetdialog.h"
#include "pegbaralignmentdialog.h"
#include "autosaverbytime.h"


#ifdef GIT_TIMESTAMP
#define BUILD_DATE S__GIT_TIMESTAMP
#else
#define BUILD_DATE __DATE__
#endif

namespace {
    QString getWindowTitle() {
        QString version(APP_VERSION);
        if (version.startsWith("99.0.0")) {
            return QString("[*]Pencil2D Nightly Build %1").arg(BUILD_DATE);
        } else if (version == "0.0.0.0") {
            return QString("[*]Pencil2D Development Build %1").arg(BUILD_DATE);
        } else {
            return QString("[*]Pencil2D %1").arg(APP_VERSION);
        }
    }
}



static QString symbolFolder()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/symbols";
    QDir().mkpath(path);
    return path;
}

MainWindow2::MainWindow2(QWidget* parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow2)
{
    ui->setupUi(this);

    // Tools > Shape: what the polyline tool draws
    QMenu* shapeMenu = ui->menuTools->addMenu(tr("Polyline Tool Shape"));
    QActionGroup* shapeGroup = new QActionGroup(this);
    const QStringList shapes = { tr("Polyline"), tr("Rectangle"), tr("Ellipse"), tr("Lasso Fill") };
    const int currentShape = QSettings(PENCIL2D, PENCIL2D).value("PolylineShape", 0).toInt();
    for (int i = 0; i < shapes.size(); ++i)
    {
        QAction* action = shapeMenu->addAction(shapes[i]);
        action->setCheckable(true);
        action->setChecked(i == currentShape);
        shapeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, i] {
            QSettings(PENCIL2D, PENCIL2D).setValue("PolylineShape", i);
            mEditor->tools()->setCurrentTool(POLYLINE);
        });
    }

    shapeMenu->addSeparator();
    QAction* fillAction = shapeMenu->addAction(tr("Fill Shapes"));
    fillAction->setCheckable(true);
    fillAction->setChecked(QSettings(PENCIL2D, PENCIL2D).value("PolylineFill", false).toBool());
    connect(fillAction, &QAction::toggled, this, [](bool on) {
        QSettings(PENCIL2D, PENCIL2D).setValue("PolylineFill", on);
    });

    // Flash-style tools: motion tween and reusable symbols
    ui->menuAnimation->addSeparator();
    connect(ui->menuAnimation->addAction(tr("Create Motion Tween...")), &QAction::triggered, this, &MainWindow2::showTweenDialog);
    QMenu* symbolMenu = ui->menuTools->addMenu(tr("Symbols"));
    connect(symbolMenu->addAction(tr("Save as Symbol...")), &QAction::triggered, this, &MainWindow2::saveSymbol);
    createLibrary();
    symbolMenu->addAction(mLibrary->toggleViewAction());
    connect(symbolMenu->addAction(tr("Insert Symbol...")), &QAction::triggered, this, &MainWindow2::insertSymbol);

    QAction* lassoAction = ui->menuTools->addAction(tr("Lasso Selection"));
    lassoAction->setCheckable(true);
    lassoAction->setShortcut(Qt::Key_Q);
    lassoAction->setChecked(QSettings(PENCIL2D, PENCIL2D).value("LassoSelection", false).toBool());
    connect(lassoAction, &QAction::triggered, this, [this](bool on) {
        QSettings(PENCIL2D, PENCIL2D).setValue("LassoSelection", on);
        mEditor->tools()->setCurrentTool(SELECT);
    });
    connect(ui->menuTools->addAction(tr("Distort Selection...")), &QAction::triggered, this, &MainWindow2::distortSelection);

    // Edit > undo/redo of whole-frame operations
    auto history = [this](bool redo) {
        TimelineHistory& h = TimelineHistory::instance();
        if (redo ? !h.canRedo(mEditor) : !h.canUndo(mEditor)) { return; }
        if (h.changedSince(mEditor, redo)
            && QMessageBox::question(this, tr("Timeline Undo"),
                                     tr("Those layers were edited afterwards, and that work would be lost. Continue?"))
               != QMessageBox::Yes) { return; }
        mEditor->deselectAll();
        h.apply(mEditor, redo);
    };
    ui->menuEdit->addSeparator();
    QAction* timelineUndo = ui->menuEdit->addAction(tr("Undo Timeline Change"));
    timelineUndo->setShortcut(QKeySequence("Ctrl+Alt+Z"));
    connect(timelineUndo, &QAction::triggered, this, [history] { history(false); });
    QAction* timelineRedo = ui->menuEdit->addAction(tr("Redo Timeline Change"));
    timelineRedo->setShortcut(QKeySequence("Ctrl+Alt+Y"));
    connect(timelineRedo, &QAction::triggered, this, [history] { history(true); });

    // View > Interface Scale
    QMenu* scaleMenu = ui->menuView->addMenu(tr("Interface Scale"));
    QActionGroup* scaleGroup = new QActionGroup(this);
    const int currentScale = QSettings(PENCIL2D, PENCIL2D).value("UiScale", 100).toInt();
    for (int percent : { 75, 90, 100, 125, 150, 175, 200 })
    {
        QAction* action = scaleMenu->addAction(QString("%1%").arg(percent));
        action->setCheckable(true);
        action->setChecked(percent == currentScale);
        scaleGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, percent] {
            QSettings(PENCIL2D, PENCIL2D).setValue("UiScale", percent);
            QMessageBox::information(this, tr("Interface Scale"),
                                     tr("Restart Pencil2D to apply the new scale."));
        });
    }

    // Initialize order
    // 1. editor 2. object 3. scribble area 4. other widgets
    mEditor = new Editor(this);
    mEditor->setScribbleArea(ui->scribbleArea);
    mEditor->init();

    newObject();

    ui->scribbleArea->setEditor(mEditor);
    ui->scribbleArea->init();

    ui->statusBar->setEditor(mEditor);
    ui->statusBar->updateZoomStatus();
    ui->statusBar->setVisible(mEditor->preference()->isOn(SETTING::SHOW_STATUS_BAR));

    mCommands = new ActionCommands(this);
    mCommands->setCore(mEditor);

    createDockWidgets();
    tabifyDockWidget(mColorPalette, mLibrary); // a tab, so it adds no height
    createMenus();
    createToolbars();
    setupKeyboardShortcuts();

    readSettings();

    selectionChanged();
    currentLayerChanged();

    connect(mEditor, &Editor::needSave, this, &MainWindow2::autoSave);

    mAutoSaver = new AutosaverByTime(mEditor->preference(), this);
    connect(mAutoSaver, &AutosaverByTime::timeout, this, &MainWindow2::autoSaveTimeout);

    mEditor->tools()->setDefaultTool();
    ui->background->init(mEditor->preference());

    setWindowTitle(getWindowTitle());
}

void MainWindow2::autoSaveTimeout()
{
    FileManager fm;
    fm.writeToWorkingFolder(mEditor->object());
}

MainWindow2::~MainWindow2()
{
    delete ui;
}

void MainWindow2::createDockWidgets()
{
    mTimeLine = new TimeLine(this);
    mTimeLine->setObjectName("TimeLine");

    mColorBox = new ColorBox(this);
    mColorBox->setToolTip(tr("color palette:<br>use <b>(C)</b><br>toggle at cursor"));
    mColorBox->setObjectName("ColorWheel");

    mColorInspector = new ColorInspector(this);
    mColorInspector->setToolTip(tr("Color inspector"));
    mColorInspector->setObjectName("Color Inspector");

    mColorPalette = new ColorPaletteWidget(this);
    mColorPalette->setCore(mEditor);
    mColorPalette->setObjectName("ColorPalette");

    mOnionSkinWidget = new OnionSkinWidget(this);
    mOnionSkinWidget->setObjectName("Onion Skin");

    mToolOptions = new ToolOptionWidget(this);
    mToolOptions->setObjectName("ToolOption");

    mBrushEditor = new BrushEditorWidget(this);
    mBrushEditor->setObjectName("BrushEditor");

    mToolBox = new ToolBoxDockWidget(this);
    mToolBox->setObjectName("ToolBox");

    mDockWidgets
        << mTimeLine
        << mColorBox
        << mColorInspector
        << mColorPalette
        << mOnionSkinWidget
        << mToolOptions
        << mBrushEditor
        << mToolBox;

    mStartIcon = QIcon(":icons/controls/play.png");
    mStopIcon = QIcon(":icons/controls/stop.png");

    for (BaseDockWidget* pWidget : mDockWidgets)
    {
        pWidget->setAllowedAreas(Qt::AllDockWidgetAreas);
        pWidget->setFeatures(QDockWidget::DockWidgetFeature::DockWidgetClosable |
                             QDockWidget::DockWidgetFeature::DockWidgetMovable |
                             QDockWidget::DockWidgetFeature::DockWidgetFloatable);
        pWidget->setFocusPolicy(Qt::NoFocus);

        pWidget->setEditor(mEditor);
        pWidget->initUI();
        qDebug() << "Init Dock widget: " << pWidget->objectName();
    }

    addDockWidget(Qt::RightDockWidgetArea, mColorBox);
    addDockWidget(Qt::RightDockWidgetArea, mColorInspector);
    addDockWidget(Qt::RightDockWidgetArea, mColorPalette);
    addDockWidget(Qt::LeftDockWidgetArea, mToolBox);
    addDockWidget(Qt::LeftDockWidgetArea, mToolOptions);
    addDockWidget(Qt::LeftDockWidgetArea, mBrushEditor);
    // Share the space with Options instead of squeezing the other panels
    tabifyDockWidget(mToolOptions, mBrushEditor);
    mToolOptions->raise();
    addDockWidget(Qt::LeftDockWidgetArea, mOnionSkinWidget);
    addDockWidget(Qt::BottomDockWidgetArea, mTimeLine);
    setDockNestingEnabled(true);

    /*
    mPreview = new PreviewWidget( this );
    mPreview->setImage( mScribbleArea->mBufferImg );
    mPreview->setFeatures( QDockWidget::DockWidgetFloatable );
    mPreview->setFocusPolicy( Qt::NoFocus );
    addDockWidget( Qt::RightDockWidgetArea, mPreview );
    */

    makeConnections(mEditor, ui->scribbleArea);
    makeConnections(mEditor);
    makeConnections(mEditor, mTimeLine);
    makeConnections(mEditor, mColorBox);
    makeConnections(mEditor, mColorInspector);
    makeConnections(mEditor, mColorPalette);
    makeConnections(mEditor, mToolOptions);
    makeConnections(mEditor, ui->statusBar);

    for (BaseDockWidget* w : mDockWidgets)
    {
        if (w->isFloating()) {
            w->show();
            w->raise();
        }
        w->updateUI();
    }
}

void MainWindow2::createMenus()
{
    //--- File Menu ---
    connect(ui->actionNew, &QAction::triggered, this, &MainWindow2::newDocument);
    connect(ui->actionOpen, &QAction::triggered, this, &MainWindow2::openDocument);
    connect(ui->actionSave_as, &QAction::triggered, this, &MainWindow2::saveAsNewDocument);
    connect(ui->actionSave, &QAction::triggered, this, &MainWindow2::saveDocument);
    connect(ui->actionExit, &QAction::triggered, this, &MainWindow2::close);

    //--- Export Menu ---
    connect(ui->actionExport_Image, &QAction::triggered, mCommands, &ActionCommands::exportImage);
    connect(ui->actionExport_ImageSeq, &QAction::triggered, mCommands, &ActionCommands::exportImageSequence);
    connect(ui->actionExport_Movie, &QAction::triggered, mCommands, &ActionCommands::exportMovie);
    connect(ui->actionExport_Animated_GIF, &QAction::triggered, mCommands, &ActionCommands::exportGif);

    connect(ui->actionExport_Palette, &QAction::triggered, this, &MainWindow2::exportPalette);

    //--- Import Menu ---
    //connect( ui->actionExport_Svg_Image, &QAction::triggered, editor, &Editor::saveSvg );
    connect(ui->actionImport_Image, &QAction::triggered, this, &MainWindow2::importImage);
    connect(ui->actionImport_ImageSeq, &QAction::triggered, this, &MainWindow2::importImageSequence);
    connect(ui->actionImport_ImageSeqNum, &QAction::triggered, this, &MainWindow2::importPredefinedImageSet);
    connect(ui->actionImportLayers_from_pclx, &QAction::triggered, this, &MainWindow2::importLayers);
    connect(ui->actionImport_MovieVideo, &QAction::triggered, this, &MainWindow2::importMovieVideo);
    connect(ui->actionImport_AnimatedImage, &QAction::triggered, this, &MainWindow2::importAnimatedImage);

    connect(ui->actionImport_Sound, &QAction::triggered, [=] { mCommands->importSound(FileType::SOUND); });
    connect(ui->actionImport_MovieAudio, &QAction::triggered, [=] { mCommands->importSound(FileType::MOVIE); });

    connect(ui->actionImport_Append_Palette, &QAction::triggered, this, &MainWindow2::importPalette);
    connect(ui->actionImport_Replace_Palette, &QAction::triggered, this, &MainWindow2::openPalette);

    //--- Edit Menu ---
    replaceUndoRedoActions();
    connect(ui->actionCut, &QAction::triggered, mEditor, &Editor::copyAndCut);
    connect(ui->actionCopy, &QAction::triggered, mEditor, &Editor::copy);
    connect(ui->actionPaste_Previous, &QAction::triggered, mEditor, &Editor::pasteFromPreviousFrame);
    connect(ui->actionPaste, &QAction::triggered, mEditor, &Editor::paste);
    connect(ui->actionClearFrame, &QAction::triggered, mEditor, &Editor::clearCurrentFrame);
    connect(mEditor->select(), &SelectionManager::selectionChanged, this, &MainWindow2::selectionChanged);
    connect(ui->actionFlip_X, &QAction::triggered, mCommands, &ActionCommands::flipSelectionX);
    connect(ui->actionFlip_Y, &QAction::triggered, mCommands, &ActionCommands::flipSelectionY);
    connect(ui->actionPegbarAlignment, &QAction::triggered, this, &MainWindow2::openPegAlignDialog);
    connect(ui->actionAdd_Transparency_to_paper, &QAction::triggered, this, &MainWindow2::openAddTranspToPaperDialog);
    connect(ui->actionSelect_All, &QAction::triggered, mCommands, &ActionCommands::selectAll);
    connect(ui->actionDeselect_All, &QAction::triggered, mCommands, &ActionCommands::deselectAll);
    connect(ui->actionReposition_Selected_Frames, &QAction::triggered, this, &MainWindow2::openRepositionDialog);
    connect(ui->actionPreference, &QAction::triggered, [=] { preferences(); });

    //--- Layer Menu ---
    connect(ui->actionNew_Bitmap_Layer, &QAction::triggered, mCommands, &ActionCommands::addNewBitmapLayer);
    connect(ui->actionNew_Vector_Layer, &QAction::triggered, mCommands, &ActionCommands::addNewVectorLayer);
    connect(ui->actionNew_Sound_Layer, &QAction::triggered, mCommands, &ActionCommands::addNewSoundLayer);
    connect(ui->actionNew_Camera_Layer, &QAction::triggered, mCommands, &ActionCommands::addNewCameraLayer);
    connect(ui->actionDelete_Current_Layer, &QAction::triggered, mCommands, &ActionCommands::deleteCurrentLayer);
    connect(ui->actionChangeLineColorCurrent_keyframe, &QAction::triggered, mCommands, &ActionCommands::changeKeyframeLineColor);
    connect(ui->actionChangeLineColorAll_keyframes_on_layer, &QAction::triggered, mCommands, &ActionCommands::changeallKeyframeLineColor);
    connect(ui->actionChangeLayerOpacity, &QAction::triggered, this, &MainWindow2::openLayerOpacityDialog);

    QList<QAction*> visibilityActions = ui->menuLayer_Visibility->actions();
    auto visibilityGroup = new QActionGroup(this);
    visibilityGroup->setExclusive(true);
    for (int i = 0; i < visibilityActions.size(); i++) {
        QAction* action = visibilityActions[i];
        visibilityGroup->addAction(action);
        connect(action, &QAction::triggered, [=] { mCommands->setLayerVisibilityIndex(i); });
    }
    visibilityActions[mEditor->preference()->getInt(SETTING::LAYER_VISIBILITY)]->setChecked(true);
    connect(mEditor->preference(), &PreferenceManager::optionChanged, [=](SETTING e) {
        if (e == SETTING::LAYER_VISIBILITY) {
            visibilityActions[mEditor->preference()->getInt(SETTING::LAYER_VISIBILITY)]->setChecked(true);
        }
    });

    // --- View Menu ---
    connect(ui->actionZoom_In, &QAction::triggered, mCommands, &ActionCommands::ZoomIn);
    connect(ui->actionZoom_Out, &QAction::triggered, mCommands, &ActionCommands::ZoomOut);
    connect(ui->actionRotate_Clockwise, &QAction::triggered, mCommands, &ActionCommands::rotateClockwise);
    connect(ui->actionRotate_Anticlockwise, &QAction::triggered, mCommands, &ActionCommands::rotateCounterClockwise);
    connect(ui->actionReset_Rotation, &QAction::triggered, mEditor->view(), &ViewManager::resetRotation);
    connect(ui->actionReset_View, &QAction::triggered, mEditor->view(), &ViewManager::resetView);
    connect(ui->actionCenter_View, &QAction::triggered, mEditor->view(), &ViewManager::centerView);
    connect(ui->actionZoom400, &QAction::triggered, mEditor->view(), &ViewManager::scale400);
    connect(ui->actionZoom300, &QAction::triggered, mEditor->view(), &ViewManager::scale300);
    connect(ui->actionZoom200, &QAction::triggered, mEditor->view(), &ViewManager::scale200);
    connect(ui->actionZoom100, &QAction::triggered, mEditor->view(), &ViewManager::scale100);
    connect(ui->actionZoom50, &QAction::triggered, mEditor->view(), &ViewManager::scale50);
    connect(ui->actionZoom33, &QAction::triggered, mEditor->view(), &ViewManager::scale33);
    connect(ui->actionZoom25, &QAction::triggered, mEditor->view(), &ViewManager::scale25);
    connect(ui->actionHorizontal_Flip, &QAction::triggered, mEditor->view(), &ViewManager::flipHorizontal);
    connect(ui->actionVertical_Flip, &QAction::triggered, mEditor->view(), &ViewManager::flipVertical);
    connect(mEditor->view(), &ViewManager::viewFlipped, this, &MainWindow2::viewFlipped);

    PreferenceManager* prefs = mEditor->preference();
    connect(ui->actionStatusBar, &QAction::triggered, ui->statusBar, &QStatusBar::setVisible);
    bindPreferenceSetting(ui->actionStatusBar, prefs, SETTING::SHOW_STATUS_BAR);
    bindPreferenceSetting(ui->actionThreePointPerspective, prefs, SETTING::OVERLAY_PERSPECTIVE3);
    bindPreferenceSetting(ui->actionTwoPointPerspective, prefs, SETTING::OVERLAY_PERSPECTIVE2);
    bindPreferenceSetting(ui->actionOnePointPerspective, prefs, SETTING::OVERLAY_PERSPECTIVE1);
    bindPreferenceSetting(ui->actionSafeAreas, prefs, SETTING::OVERLAY_SAFE);
    bindPreferenceSetting(ui->actionGoldenRatio, prefs, SETTING::OVERLAY_GOLDEN);
    bindPreferenceSetting(ui->actionThirds, prefs, SETTING::OVERLAY_THIRDS);
    bindPreferenceSetting(ui->actionCenter, prefs, SETTING::OVERLAY_CENTER);
    bindPreferenceSetting(ui->actionGrid, prefs, SETTING::GRID);
    bindPreferenceSetting(ui->actionShowOutlinesOnly, prefs, SETTING::OUTLINES);
    bindPreferenceSetting(ui->actionShowInvisibleLines, prefs, SETTING::INVISIBLE_LINES);
    bindPreferenceSetting(ui->actionOnionPrev, prefs, SETTING::PREV_ONION);
    bindPreferenceSetting(ui->actionOnionNext, prefs, SETTING::NEXT_ONION);

    bool enableSafeArea = (prefs->isOn(SETTING::ACTION_SAFE_ON) || prefs->isOn(SETTING::TITLE_SAFE_ON));
    ui->actionSafeAreas->setEnabled(enableSafeArea);

    auto perspectiveLinesAngleGroup = new QActionGroup(this);
    perspectiveLinesAngleGroup->setExclusive(true);
    perspectiveLinesAngleGroup->addAction(ui->action2Degrees);
    perspectiveLinesAngleGroup->addAction(ui->action3Degrees);
    perspectiveLinesAngleGroup->addAction(ui->action5Degrees);
    perspectiveLinesAngleGroup->addAction(ui->action7_5Degrees);
    perspectiveLinesAngleGroup->addAction(ui->action10Degrees);
    perspectiveLinesAngleGroup->addAction(ui->action15Degrees);
    perspectiveLinesAngleGroup->addAction(ui->action20Degrees);
    perspectiveLinesAngleGroup->addAction(ui->action30Degrees);
    connect(perspectiveLinesAngleGroup, &QActionGroup::triggered, this, [&](QAction* action) {
        if (action == ui->action2Degrees)        mEditor->preference()->set(SETTING::OVERLAY_ANGLE, 2);
        else if (action == ui->action3Degrees)   mEditor->preference()->set(SETTING::OVERLAY_ANGLE, 3);
        else if (action == ui->action5Degrees)   mEditor->preference()->set(SETTING::OVERLAY_ANGLE, 5);
        else if (action == ui->action7_5Degrees) mEditor->preference()->set(SETTING::OVERLAY_ANGLE, 7);
        else if (action == ui->action10Degrees)  mEditor->preference()->set(SETTING::OVERLAY_ANGLE, 10);
        else if (action == ui->action15Degrees)  mEditor->preference()->set(SETTING::OVERLAY_ANGLE, 15);
        else if (action == ui->action20Degrees)  mEditor->preference()->set(SETTING::OVERLAY_ANGLE, 20);
        else if (action == ui->action30Degrees)  mEditor->preference()->set(SETTING::OVERLAY_ANGLE, 30);
        else Q_UNREACHABLE();
        emit mEditor->view()->viewChanged();
    });

    switch (prefs->getInt(SETTING::OVERLAY_ANGLE)) {
    case 2: ui->action2Degrees->setChecked(true); break;
    case 3: ui->action3Degrees->setChecked(true); break;
    case 5: ui->action5Degrees->setChecked(true); break;
    case 7: ui->action7_5Degrees->setChecked(true); break;
    case 10: ui->action10Degrees->setChecked(true); break;
    case 15: ui->action15Degrees->setChecked(true); break;
    case 20: ui->action20Degrees->setChecked(true); break;
    case 30: ui->action30Degrees->setChecked(true); break;
    }

    //--- Animation Menu ---
    PlaybackManager* pPlaybackManager = mEditor->playback();
    connect(ui->actionPlay, &QAction::triggered, mCommands, &ActionCommands::PlayStop);

    connect(ui->actionLoop, &QAction::triggered, pPlaybackManager, &PlaybackManager::setLooping);
    connect(ui->actionLoopControl, &QAction::triggered, pPlaybackManager, &PlaybackManager::enableRangedPlayback);
    connect(pPlaybackManager, &PlaybackManager::loopStateChanged, ui->actionLoop, &QAction::setChecked);
    connect(pPlaybackManager, &PlaybackManager::loopStateChanged, mTimeLine, &TimeLine::setLoop);
    connect(pPlaybackManager, &PlaybackManager::rangedPlaybackStateChanged, ui->actionLoopControl, &QAction::setChecked);
    connect(pPlaybackManager, &PlaybackManager::rangedPlaybackStateChanged, mTimeLine, &TimeLine::setRangeState);
    connect(pPlaybackManager, &PlaybackManager::playStateChanged, mTimeLine, &TimeLine::setPlaying);
    connect(pPlaybackManager, &PlaybackManager::playStateChanged, this, &MainWindow2::changePlayState);
    connect(pPlaybackManager, &PlaybackManager::playStateChanged, ui->scribbleArea, &ScribbleArea::onPlayStateChanged);
    connect(ui->actionFlip_inbetween, &QAction::triggered, pPlaybackManager, &PlaybackManager::playFlipInBetween);
    connect(ui->actionFlip_rolling, &QAction::triggered, pPlaybackManager, &PlaybackManager::playFlipRoll);

    connect(ui->actionAdd_Frame, &QAction::triggered, mCommands, &ActionCommands::insertKeyFrameAtCurrentPosition);
    connect(ui->actionRemove_Frame, &QAction::triggered, mCommands, &ActionCommands::removeKey);
    connect(ui->actionAdd_Frame_Exposure, &QAction::triggered, mCommands, &ActionCommands::addExposureToSelectedFrames);
    connect(ui->actionSubtract_Frame_Exposure, &QAction::triggered, mCommands, &ActionCommands::subtractExposureFromSelectedFrames);
    connect(ui->actionNext_Frame, &QAction::triggered, mCommands, &ActionCommands::GotoNextFrame);
    connect(ui->actionPrevious_Frame, &QAction::triggered, mCommands, &ActionCommands::GotoPrevFrame);
    connect(ui->actionNext_KeyFrame, &QAction::triggered, mCommands, &ActionCommands::GotoNextKeyFrame);
    connect(ui->actionPrev_KeyFrame, &QAction::triggered, mCommands, &ActionCommands::GotoPrevKeyFrame);
    connect(ui->actionDuplicate_Frame, &QAction::triggered, mCommands, &ActionCommands::duplicateKey);
    connect(ui->actionMove_Frame_Forward, &QAction::triggered, mCommands, &ActionCommands::moveFrameForward);
    connect(ui->actionMove_Frame_Backward, &QAction::triggered, mCommands, &ActionCommands::moveFrameBackward);

    connect(ui->actionReverse_Frames_Order, &QAction::triggered, mCommands, &ActionCommands::reverseSelectedFrames);
    connect(ui->actionRemove_Frames, &QAction::triggered, mCommands, &ActionCommands::removeSelectedFrames);


    auto toolsActionGroup = new QActionGroup(this);
    toolsActionGroup->setExclusive(true);
    toolsActionGroup->addAction(ui->actionMove);
    toolsActionGroup->addAction(ui->actionSelect);
    toolsActionGroup->addAction(ui->actionBrush);
    toolsActionGroup->addAction(ui->actionPolyline);
    toolsActionGroup->addAction(ui->actionSmudge);
    toolsActionGroup->addAction(ui->actionPen);
    toolsActionGroup->addAction(ui->actionHand);
    toolsActionGroup->addAction(ui->actionPencil);
    toolsActionGroup->addAction(ui->actionBucket);
    toolsActionGroup->addAction(ui->actionEyedropper);
    toolsActionGroup->addAction(ui->actionEraser);
    toolsActionGroup->addAction(ui->actionResetToolsDefault);

    connect(toolsActionGroup, &QActionGroup::triggered, this, [&](QAction* action) {
        if (action == ui->actionMove) mToolBox->setActiveTool(MOVE);
        else if (action == ui->actionSelect) mToolBox->setActiveTool(SELECT);
        else if (action == ui->actionBrush) mToolBox->setActiveTool(BRUSH);
        else if (action == ui->actionPolyline) mToolBox->setActiveTool(POLYLINE);
        else if (action == ui->actionSmudge) mToolBox->setActiveTool(SMUDGE);
        else if (action == ui->actionPen) mToolBox->setActiveTool(PEN);
        else if (action == ui->actionHand) mToolBox->setActiveTool(HAND);
        else if (action == ui->actionPencil) mToolBox->setActiveTool(PENCIL);
        else if (action == ui->actionBucket) mToolBox->setActiveTool(BUCKET);
        else if (action == ui->actionEyedropper) mToolBox->setActiveTool(EYEDROPPER);
        else if (action == ui->actionEraser) mToolBox->setActiveTool(ERASER);
        else if (action == ui->actionResetToolsDefault) mCommands->resetAllTools();
        else Q_UNREACHABLE();
    });

    //--- Window Menu ---
    QMenu* winMenu = ui->menuWindows;
    const std::vector<QAction*> actions
    {
        mToolBox->toggleViewAction(),
        mToolOptions->toggleViewAction(),
        mBrushEditor->toggleViewAction(),
        mColorBox->toggleViewAction(),
        mColorPalette->toggleViewAction(),
        mTimeLine->toggleViewAction(),
        mColorInspector->toggleViewAction(),
        mOnionSkinWidget->toggleViewAction()
    };

    for (QAction* action : actions)
    {
        action->setMenuRole(QAction::NoRole);
        winMenu->insertAction(ui->menuToolbars->menuAction(), action);
    }
    winMenu->insertSeparator(ui->menuToolbars->menuAction());
    connect(ui->actionResetWindows, &QAction::triggered, this, &MainWindow2::resetAndDockAllSubWidgets);
    connect(ui->actionLockWindows, &QAction::toggled, this, &MainWindow2::lockWidgets);
    bindPreferenceSetting(ui->actionLockWindows, prefs, SETTING::LAYOUT_LOCK);

    //--- Help Menu ---
    connect(ui->actionHelp, &QAction::triggered, mCommands, &ActionCommands::help);
    connect(ui->actionQuick_Guide, &QAction::triggered, mCommands, &ActionCommands::quickGuide);
    connect(ui->actionWebsite, &QAction::triggered, mCommands, &ActionCommands::website);
    connect(ui->actionForum, &QAction::triggered, mCommands, &ActionCommands::forum);
    connect(ui->actionDiscord, &QAction::triggered, mCommands, &ActionCommands::discord);
    connect(ui->actionCheck_for_Updates, &QAction::triggered, mCommands, &ActionCommands::checkForUpdates);
    connect(ui->actionReport_Bug, &QAction::triggered, mCommands, &ActionCommands::reportbug);
    connect(ui->actionOpen_Temporary_Directory, &QAction::triggered, mCommands, &ActionCommands::openTemporaryDirectory);
    connect(ui->actionAbout, &QAction::triggered, mCommands, &ActionCommands::about);

    //--- Menus ---
    mRecentFileMenu = new RecentFileMenu(tr("Open Recent"), this);
    mRecentFileMenu->loadFromDisk();
    ui->menuFile->insertMenu(ui->actionSave, mRecentFileMenu);

    connect(mRecentFileMenu, &RecentFileMenu::loadRecentFile, this, &MainWindow2::openFile);
}

void MainWindow2::replaceUndoRedoActions()
{
    ui->menuEdit->removeAction(ui->actionUndo);
    ui->menuEdit->removeAction(ui->actionRedo);
    ui->actionUndo = mEditor->undoRedo()->createUndoAction(this, ui->actionUndo->icon());
    ui->actionRedo = mEditor->undoRedo()->createRedoAction(this, ui->actionRedo->icon());
    ui->menuEdit->insertAction(ui->actionCut, ui->actionUndo);
    ui->menuEdit->insertAction(ui->actionCut, ui->actionRedo);
}

void MainWindow2::setOpacity(int opacity)
{
    mEditor->preference()->set(SETTING::WINDOW_OPACITY, 100 - opacity);
    setWindowOpacity(opacity / 100.0);
}

void MainWindow2::updateSaveState()
{
    const bool hasUnsavedChanges = mEditor->undoRedo()->hasUnsavedChanges();
    setWindowModified(hasUnsavedChanges);
    ui->statusBar->updateModifiedStatus(hasUnsavedChanges);
}

void MainWindow2::updateBackupActionState()
{
    mEditor->undoRedo()->updateUndoAction(ui->actionUndo);
    mEditor->undoRedo()->updateRedoAction(ui->actionRedo);
}

void MainWindow2::openPegAlignDialog()
{
    if (mPegAlign != nullptr)
    {
        QMessageBox::information(this, nullptr,
                                 tr("Dialog is already open!"),
                                 QMessageBox::Ok);
        return;
    }

    mPegAlign = new PegBarAlignmentDialog(mEditor, this);
    mPegAlign->setAttribute(Qt::WA_DeleteOnClose);

    Qt::WindowFlags flags = mPegAlign->windowFlags();
    flags |= Qt::WindowStaysOnTopHint;
    flags &= (~Qt::WindowContextHelpButtonHint);
    mPegAlign->setWindowFlags(flags);
    mPegAlign->show();
    connect(mPegAlign, &PegBarAlignmentDialog::finished, [=]
    {
        mPegAlign = nullptr;
    });
}

void MainWindow2::openLayerOpacityDialog()
{
    if (mLayerOpacityDialog != nullptr)
    {
        QMessageBox::information(this, nullptr,
                                 tr("Dialog is already open!"),
                                 QMessageBox::Ok);
        return;
    }
    mLayerOpacityDialog = new LayerOpacityDialog(this);
    mLayerOpacityDialog->setAttribute(Qt::WA_DeleteOnClose);
    mLayerOpacityDialog->setCore(mEditor);
    mLayerOpacityDialog->initUI();
    mLayerOpacityDialog->setWindowFlags(mLayerOpacityDialog->windowFlags() | Qt::WindowStaysOnTopHint);
    mLayerOpacityDialog->show();

    connect(mLayerOpacityDialog, &LayerOpacityDialog::finished, [=]
    {
        mLayerOpacityDialog = nullptr;
    });
}

void MainWindow2::openAddTranspToPaperDialog()
{
    if (mAddTranspToPaper)
    {
        mAddTranspToPaper->activateWindow();
        mAddTranspToPaper->raise();
        return;
    }

    mAddTranspToPaper = new AddTransparencyToPaperDialog(this);
    mAddTranspToPaper->setCore(mEditor);
    mAddTranspToPaper->initUI();
    mAddTranspToPaper->setWindowFlag(Qt::WindowStaysOnTopHint);
    mAddTranspToPaper->show();

    connect(mAddTranspToPaper, &AddTransparencyToPaperDialog::finished, [=](int result)
    {
        if (result == QDialog::Accepted)
        {
            mSuppressAutoSaveDialog = true;
            mAddTranspToPaper->traceScannedDrawings();
            mSuppressAutoSaveDialog = false;
        }
        mAddTranspToPaper->deleteLater();
        mAddTranspToPaper = nullptr;
    });
}

void MainWindow2::openRepositionDialog()
{
    if (mEditor->layers()->currentLayer()->getSelectedFramesByPos().count() < 2)
    {
        QMessageBox::information(this, nullptr,
                                 tr("Please select at least 2 frames!"),
                                 QMessageBox::Ok);
        return;
    }
    if (mReposDialog != nullptr)
    {
        return;
    }

    mReposDialog = new RepositionFramesDialog(this);
    mReposDialog->setAttribute(Qt::WA_DeleteOnClose);
    mReposDialog->setWindowFlags(mReposDialog->windowFlags() | Qt::WindowStaysOnTopHint);
    hideQuestionMark(*mReposDialog);
    mReposDialog->setCore(mEditor);
    mReposDialog->initUI();
    mEditor->tools()->setCurrentTool(ToolType::MOVE);
    connect(mReposDialog, &RepositionFramesDialog::finished, this, &MainWindow2::closeRepositionDialog);
    mReposDialog->show();
}

void MainWindow2::closeRepositionDialog()
{
    selectionChanged();
    mReposDialog = nullptr;
}

void MainWindow2::currentLayerChanged()
{
    bool isBitmap = (mEditor->layers()->currentLayer()->type() == Layer::BITMAP);
    ui->menuChange_line_color->setEnabled(isBitmap);

    bool isVector = (mEditor->layers()->currentLayer()->type() == Layer::VECTOR);
    ui->actionShowInvisibleLines->setEnabled(isVector);
    ui->actionShowOutlinesOnly->setEnabled(isVector);
}

void MainWindow2::selectionChanged()
{
    bool somethingSelected = mEditor->select()->somethingSelected();
    ui->menuSelection->setEnabled(somethingSelected);
}

void MainWindow2::viewFlipped()
{
    ui->actionHorizontal_Flip->setChecked(mEditor->view()->isFlipHorizontal());
    ui->actionVertical_Flip->setChecked(mEditor->view()->isFlipVertical());
}

void MainWindow2::closeEvent(QCloseEvent* event)
{
    if (m2ndCloseEvent)
    {
        // https://bugreports.qt.io/browse/QTBUG-43344
        event->accept();
        return;
    }

    if (!maybeSave())
    {
        event->ignore();
        return;
    }
    writeSettings();
    event->accept();
    m2ndCloseEvent = true;
}

void MainWindow2::tabletEvent(QTabletEvent* event)
{
    event->ignore();
}

void MainWindow2::newDocument()
{
    if (maybeSave() && !tryLoadPreset())
    {
        newObject();
    }
}

void MainWindow2::openDocument()
{
    if (!maybeSave())
    {
        return;
    }
    QString fileName = FileDialog::getOpenFileName(this, FileType::ANIMATION);
    if (!fileName.isEmpty())
    {
        openObject(fileName);
    }
}

bool MainWindow2::saveAsNewDocument()
{
    QString fileName = FileDialog::getSaveFileName(this, FileType::ANIMATION);
    if (fileName.isEmpty())
    {
        return false;
    }
    return saveObject(fileName);
}

void MainWindow2::openStartupFile(const QString& filename)
{
    if (checkForRecoverableProjects())
    {
        return;
    }

    if (!filename.isEmpty() && openObject(filename))
    {
        return;
    }

    loadMostRecent() || tryLoadPreset();
}

void MainWindow2::openFile(const QString& filename)
{
    if (maybeSave())
    {
        openObject(filename);
    }
}

bool MainWindow2::openObject(const QString& strFilePath)
{
    QProgressDialog progress(tr("Opening document..."), tr("Abort"), 0, 100, this);
    hideQuestionMark(progress);
    progress.setWindowModality(Qt::WindowModal);
    progress.show();

    Status s = mEditor->openObject(strFilePath, [&progress](int p)
    {
        progress.setValue(p);
        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    }, [&progress](int max)
    {
        progress.setRange(0, max);
    });

    if (!s.ok())
    {
        ErrorDialog errorDialog(s.title(), s.description(), s.details().str());
        errorDialog.exec();
        emptyDocumentWhenErrorOccurred();
        return false;
    }

    QSettings settings(PENCIL2D, PENCIL2D);
    settings.setValue(LAST_PCLX_PATH, mEditor->object()->filePath());

    // Add to recent file list, but only if we are
    if (!mEditor->object()->filePath().isEmpty())
    {
        mRecentFileMenu->addRecentFile(mEditor->object()->filePath());
        mRecentFileMenu->saveToDisk();
    }

    closeDialogs();

    setWindowTitle(mEditor->object()->filePath().prepend("[*]"));
    setWindowModified(false);
    ui->statusBar->updateModifiedStatus(false);

    progress.setValue(progress.maximum());

    updateSaveState();
    updateBackupActionState();

    if (!QFileInfo(strFilePath).isWritable())
    {
        QMessageBox::warning(this, tr("Warning"),
                             tr("This program does not currently have permission to write to the file you have selected. "
                                "Please make sure you have write permission for this file before attempting to save it. "
                                "Alternatively, you can use the Save As... menu option to save to a writable location."),
                             QMessageBox::Ok);
    }

    return true;
}

bool MainWindow2::saveObject(QString strSavedFileName)
{
    QProgressDialog progress(tr("Saving document..."), tr("Abort"), 0, 100, this);
    hideQuestionMark(progress);
    progress.setWindowModality(Qt::WindowModal);
    progress.show();

    mEditor->prepareSave();

    FileManager fm(this);

    connect(&fm, &FileManager::progressChanged, [&progress](int p)
    {
        progress.setValue(p);
        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    });
    connect(&fm, &FileManager::progressRangeChanged, [&progress](int max)
    {
        progress.setRange(0, max + 3);
    });

    Status st = fm.save(mEditor->object(), strSavedFileName);


    if (!st.ok())
    {
#if QT_VERSION >= QT_VERSION_CHECK(5, 4, 0)
        QDir errorLogFolder(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
#else
        QDir errorLogFolder(QStandardPaths::writableLocation(QStandardPaths::DataLocation));
#endif
        errorLogFolder.mkpath("./logs");
        errorLogFolder.cd("logs");

        QDateTime dt = QDateTime::currentDateTime();
        dt.setTimeSpec(Qt::UTC);
        QFile eLog(errorLogFolder.absoluteFilePath(QString("error-%1.txt").arg(dt.toString(Qt::ISODate))));
        if (eLog.open(QIODevice::WriteOnly | QIODevice::Text))
        {
            QTextStream out(&eLog);
            out << st.details().str();
        }
        eLog.close();

        ErrorDialog errorDialog(st.title(),
                                st.description().append(tr("<br><br>An error has occurred and your file may not have saved successfully."
                                                           "\nIf you believe that this error is an issue with Pencil2D, please create a new issue at:"
                                                           "<br><a href='https://github.com/pencil2d/pencil/issues'>https://github.com/pencil2d/pencil/issues</a><br>"
                                                           "Please be sure to include the following details in your issue:")), st.details().html());
        errorDialog.exec();
        return false;
    }

    mEditor->object()->setFilePath(strSavedFileName);
    mEditor->object()->setModified(false);

    mEditor->clearTemporary();

    QSettings settings(PENCIL2D, PENCIL2D);
    settings.setValue(LAST_PCLX_PATH, strSavedFileName);

    mRecentFileMenu->addRecentFile(strSavedFileName);
    mRecentFileMenu->saveToDisk();

    mTimeLine->updateContent();

    setWindowTitle(strSavedFileName.prepend("[*]"));
    updateSaveState();

    progress.setValue(progress.maximum());

    mEditor->resetAutoSaveCounter();

    return true;
}

bool MainWindow2::saveDocument()
{
    if (!mEditor->object()->filePath().isEmpty())
        return saveObject(mEditor->object()->filePath());
    else
        return saveAsNewDocument();
}

bool MainWindow2::maybeSave()
{
    if (!mEditor->undoRedo()->hasUnsavedChanges())
    {
        return true;
    }

    int ret = QMessageBox::warning(this, tr("Warning"),
                                   tr("This animation has been modified.\n Do you want to save your changes?"),
                                   QMessageBox::Discard | QMessageBox::Save | QMessageBox::Cancel);
    if (ret == QMessageBox::Save)
        return saveDocument();
    else
        return ret == QMessageBox::Discard;
}

bool MainWindow2::autoSave()
{
    if (!mEditor->object()->filePath().isEmpty())
    {
        return saveDocument();
    }

    if (mEditor->autoSaveNeverAskAgain())
        return false;

    if(mSuppressAutoSaveDialog)
        return false;

    QMessageBox msgBox(this);
    msgBox.setIcon(QMessageBox::Question);
    msgBox.setWindowTitle(tr("AutoSave Reminder"));
    msgBox.setText(tr("The animation is not saved yet.\n Do you want to save now?"));
    msgBox.addButton(tr("Never ask again", "AutoSave reminder button"), QMessageBox::RejectRole);
    msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    msgBox.setDefaultButton(QMessageBox::Yes);

    int ret = msgBox.exec();
    if (ret == QMessageBox::Yes)
    {
        return saveDocument();
    }
    if (ret != QMessageBox::No) // Never ask again
    {
        mEditor->dontAskAutoSave(true);
    }

    return false;
}

void MainWindow2::emptyDocumentWhenErrorOccurred()
{
    newObject();

    setWindowTitle(getWindowTitle());
    updateSaveState();
}

void MainWindow2::importImage()
{
    QString strFilePath = FileDialog::getOpenFileName(this, FileType::IMAGE);

    if (strFilePath.isEmpty()) { return; }
    if (!QFile::exists(strFilePath)) { return; }

    ImportPositionDialog* positionDialog = new ImportPositionDialog(mEditor, this);
    OnScopeExit(delete positionDialog)

    positionDialog->exec();

    if (positionDialog->result() != QDialog::Accepted)
    {
        return;
    }

    ImportImageConfig importImageConfig = positionDialog->importConfig();
    Status st = mEditor->importImage(strFilePath, importImageConfig);
    if (!st.ok())
    {
        ErrorDialog errorDialog(st.title(), st.description(), st.details().html());
        errorDialog.exec();
        return;
    }

    ui->scribbleArea->updateFrame();
    mTimeLine->updateContent();
}

void MainWindow2::importImageSequence()
{
    mSuppressAutoSaveDialog = true;

    ImportImageSeqDialog* imageSeqDialog = new ImportImageSeqDialog(this);
    OnScopeExit(delete imageSeqDialog)
    imageSeqDialog->setCore(mEditor);

    connect(imageSeqDialog, &ImportImageSeqDialog::notifyAnimationLengthChanged, mEditor->layers(), &LayerManager::notifyAnimationLengthChanged);

    imageSeqDialog->exec();
    if (imageSeqDialog->result() == QDialog::Rejected)
    {
        return;
    }

    ImportPositionDialog* positionDialog = new ImportPositionDialog(mEditor, this);
    OnScopeExit(delete positionDialog)

    positionDialog->exec();
    if (positionDialog->result() != QDialog::Accepted)
    {
        return;
    }

    imageSeqDialog->importArbitrarySequence(positionDialog->importConfig());

    mSuppressAutoSaveDialog = false;
}

void MainWindow2::importPredefinedImageSet()
{
    ImportImageSeqDialog* imageSeqDialog = new ImportImageSeqDialog(this, ImportExportDialog::Import, FileType::IMAGE, ImportCriteria::PredefinedSet);
    OnScopeExit(delete imageSeqDialog)
    imageSeqDialog->setCore(mEditor);

    connect(imageSeqDialog, &ImportImageSeqDialog::notifyAnimationLengthChanged, mEditor->layers(), &LayerManager::notifyAnimationLengthChanged);

    mSuppressAutoSaveDialog = true;
    imageSeqDialog->exec();
    if (imageSeqDialog->result() == QDialog::Rejected)
    {
        return;
    }

    ImportPositionDialog* positionDialog = new  ImportPositionDialog(mEditor, this);
    OnScopeExit(delete positionDialog)

    positionDialog->exec();
    if (positionDialog->result() != QDialog::Accepted)
    {
        return;
    }

    imageSeqDialog->importPredefinedSet(positionDialog->importConfig());
    mSuppressAutoSaveDialog = false;
}

void MainWindow2::importLayers()
{
    ImportLayersDialog* importLayers = new ImportLayersDialog(this);
    importLayers->setCore(mEditor);
    importLayers->setAttribute(Qt::WA_DeleteOnClose);
    importLayers->open();
}

void MainWindow2::importAnimatedImage()
{
    // Flag this so we don't prompt the user about auto-save in the middle of the import.
    mSuppressAutoSaveDialog = true;

    mCommands->importAnimatedImage();

    mSuppressAutoSaveDialog = false;
}

void MainWindow2::lockWidgets(bool shouldLock)
{
    mWindowsLocked = shouldLock;
    QDockWidget::DockWidgetFeatures feat = shouldLock
        ? QDockWidget::NoDockWidgetFeatures
        : (QDockWidget::DockWidgetFeature::DockWidgetClosable |
           QDockWidget::DockWidgetFeature::DockWidgetMovable |
           QDockWidget::DockWidgetFeature::DockWidgetFloatable);

    for (BaseDockWidget* d : mDockWidgets)
    {
        d->setFeatures(feat);
        d->lock(shouldLock);
    }
}

void MainWindow2::preferences()
{
    if (mPrefDialog)
    {
        mPrefDialog->activateWindow();
        mPrefDialog->raise();
        return;
    }
    mPrefDialog = new PreferencesDialog(this);
    mPrefDialog->setWindowFlags(Qt::Dialog | Qt::WindowTitleHint | Qt::WindowCloseButtonHint);
    mPrefDialog->setAttribute(Qt::WA_DeleteOnClose);
    mPrefDialog->init(mEditor->preference());

    connect(mPrefDialog, &PreferencesDialog::windowOpacityChange, this, &MainWindow2::setOpacity);
    connect(mPrefDialog, &PreferencesDialog::soundScrubChanged, mEditor->playback(), &PlaybackManager::setSoundScrubActive);
    connect(mPrefDialog, &PreferencesDialog::soundScrubMsecChanged, mEditor->playback(), &PlaybackManager::setSoundScrubMsec);
    connect(mPrefDialog, &PreferencesDialog::finished, [&]
    {
        clearKeyboardShortcuts();
        setupKeyboardShortcuts();
        mPrefDialog = nullptr;
    });

    mPrefDialog->show();
}

void MainWindow2::resetAndDockAllSubWidgets()
{
    QSettings settings(PENCIL2D, PENCIL2D);
    settings.remove(SETTING_WINDOW_GEOMETRY);
    settings.remove(SETTING_WINDOW_STATE);

    for (BaseDockWidget* dock : mDockWidgets)
    {
        dock->setFloating(false);
        dock->raise();
        dock->show();
    }

    addDockWidget(Qt::RightDockWidgetArea, mColorBox);
    addDockWidget(Qt::RightDockWidgetArea, mColorInspector);
    addDockWidget(Qt::RightDockWidgetArea, mColorPalette);
    tabifyDockWidget(mColorPalette, mLibrary);
    addDockWidget(Qt::LeftDockWidgetArea, mToolBox);
    addDockWidget(Qt::LeftDockWidgetArea, mToolOptions);
    addDockWidget(Qt::LeftDockWidgetArea, mBrushEditor);
    // Share the space with Options instead of squeezing the other panels
    tabifyDockWidget(mToolOptions, mBrushEditor);
    mToolOptions->raise();
    addDockWidget(Qt::LeftDockWidgetArea, mOnionSkinWidget);
    addDockWidget(Qt::BottomDockWidgetArea, mTimeLine);
}

void MainWindow2::newObject()
{
    auto object = new Object();
    object->init();

    // default layers
    object->addNewCameraLayer();
    object->addNewBitmapLayer();
    // Layers are counted bottom up
    // 0 - Camera Layer
    // 1 - Bitmap Layer
    object->data()->setCurrentLayer(1);

    mEditor->setObject(object);

    closeDialogs();

    setWindowTitle(getWindowTitle());
    updateBackupActionState();
}

bool MainWindow2::newObjectFromPresets(int presetIndex)
{
    QString presetFilePath = PresetDialog::getPresetPath(presetIndex);

    if (presetFilePath.isEmpty())
    {
        return false;
    }

    FileManager fm(this);
    Object* object = fm.load(presetFilePath);

    if (!fm.error().ok() || object == nullptr)
    {
        return false;
    }

    mEditor->setObject(object);
    object->setFilePath(QString());

    setWindowTitle(getWindowTitle());
    updateSaveState();
    updateBackupActionState();

    return true;
}

bool MainWindow2::loadMostRecent()
{
    if(!mEditor->preference()->isOn(SETTING::LOAD_MOST_RECENT))
    {
        return false;
    }

    QSettings settings(PENCIL2D, PENCIL2D);
    QString myPath = settings.value(LAST_PCLX_PATH, QVariant("")).toString();
    if (myPath.isEmpty() || !QFile::exists(myPath))
    {
        return false;
    }
    return openObject(myPath);
}

bool MainWindow2::tryLoadPreset()
{
    if (!mEditor->preference()->isOn(SETTING::ASK_FOR_PRESET))
    {
        int defaultPreset = mEditor->preference()->getInt(SETTING::DEFAULT_PRESET);
        return newObjectFromPresets(defaultPreset);
    }

    PresetDialog* presetDialog = new PresetDialog(mEditor->preference(), this);
    presetDialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(presetDialog, &PresetDialog::finished, [=](int result)
    {
        if (result != QDialog::Accepted)
        {
            return;
        }

        int presetIndex = presetDialog->getPresetIndex();
        if (presetDialog->shouldAlwaysUse())
        {
            mEditor->preference()->set(SETTING::ASK_FOR_PRESET, false);
            mEditor->preference()->set(SETTING::DEFAULT_PRESET, presetIndex);
        }
        if (!newObjectFromPresets(presetIndex))
        {
            newObject();
        }
    });
    presetDialog->open();
    return true;
}

void MainWindow2::closeDialogs()
{
    for (auto dialog : findChildren<QDialog*>(QString(), Qt::FindDirectChildrenOnly)) {
        dialog->close();
    }
}

void MainWindow2::readSettings()
{
    QSettings settings(PENCIL2D, PENCIL2D);

    QVariant winGeometry = settings.value(SETTING_WINDOW_GEOMETRY);
    restoreGeometry(winGeometry.toByteArray());

    QVariant winState = settings.value(SETTING_WINDOW_STATE);
    restoreState(winState.toByteArray());

    int opacity = mEditor->preference()->getInt(SETTING::WINDOW_OPACITY);
    setOpacity(100 - opacity);

    bool isWindowsLocked = mEditor->preference()->isOn(SETTING::LAYOUT_LOCK);
    lockWidgets(isWindowsLocked);
}

void MainWindow2::writeSettings()
{
    QSettings settings(PENCIL2D, PENCIL2D);
    settings.setValue(SETTING_WINDOW_GEOMETRY, saveGeometry());
    settings.setValue(SETTING_WINDOW_STATE, saveState());
}

void MainWindow2::setupKeyboardShortcuts()
{
    checkExistingShortcuts();

    auto cmdKeySeq = [](QString strCommandName) -> QKeySequence
    {
        strCommandName = QString("shortcuts/") + strCommandName;
        QKeySequence keySequence(pencilSettings().value(strCommandName).toString());
        return keySequence;
    };

    // File menu
    ui->actionNew->setShortcut(cmdKeySeq(CMD_NEW_FILE));
    ui->actionOpen->setShortcut(cmdKeySeq(CMD_OPEN_FILE));
    ui->actionSave->setShortcut(cmdKeySeq(CMD_SAVE_FILE));
    ui->actionSave_as->setShortcut(cmdKeySeq(CMD_SAVE_AS));

    ui->actionImport_Image->setShortcut(cmdKeySeq(CMD_IMPORT_IMAGE));
    ui->actionImport_ImageSeq->setShortcut(cmdKeySeq(CMD_IMPORT_IMAGE_SEQ));
    ui->actionImport_ImageSeqNum->setShortcut(cmdKeySeq(CMD_IMPORT_IMAGE_PREDEFINED_SET));
    ui->actionImport_MovieVideo->setShortcut(cmdKeySeq(CMD_IMPORT_MOVIE_VIDEO));
    ui->actionImport_AnimatedImage->setShortcut(cmdKeySeq(CMD_IMPORT_ANIMATED_IMAGE));
    ui->actionImportLayers_from_pclx->setShortcut(cmdKeySeq(CMD_IMPORT_LAYERS));
    ui->actionImport_Sound->setShortcut(cmdKeySeq(CMD_IMPORT_SOUND));
    ui->actionImport_MovieAudio->setShortcut(cmdKeySeq(CMD_IMPORT_MOVIE_AUDIO));
    ui->actionImport_Append_Palette->setShortcut(cmdKeySeq(CMD_IMPORT_PALETTE));
    ui->actionImport_Replace_Palette->setShortcut(cmdKeySeq(CMD_IMPORT_PALETTE_REPLACE));

    ui->actionExport_Image->setShortcut(cmdKeySeq(CMD_EXPORT_IMAGE));
    ui->actionExport_ImageSeq->setShortcut(cmdKeySeq(CMD_EXPORT_IMAGE_SEQ));
    ui->actionExport_Movie->setShortcut(cmdKeySeq(CMD_EXPORT_MOVIE));
    ui->actionExport_Animated_GIF->setShortcut(cmdKeySeq(CMD_EXPORT_GIF));
    ui->actionExport_Palette->setShortcut(cmdKeySeq(CMD_EXPORT_PALETTE));

    // edit menu
    ui->actionUndo->setShortcut(cmdKeySeq(CMD_UNDO));
    ui->actionRedo->setShortcut(cmdKeySeq(CMD_REDO));
    ui->actionCut->setShortcut(cmdKeySeq(CMD_CUT));
    ui->actionCopy->setShortcut(cmdKeySeq(CMD_COPY));
    ui->actionPaste_Previous->setShortcut(cmdKeySeq(CMD_PASTE_FROM_PREVIOUS));
    ui->actionPaste->setShortcut(cmdKeySeq(CMD_PASTE));
    ui->actionClearFrame->setShortcut(cmdKeySeq(CMD_CLEAR_FRAME));
    ui->actionFlip_X->setShortcut(cmdKeySeq(CMD_SELECTION_FLIP_HORIZONTAL));
    ui->actionFlip_Y->setShortcut(cmdKeySeq(CMD_SELECTION_FLIP_VERTICAL));
    ui->actionSelect_All->setShortcut(cmdKeySeq(CMD_SELECT_ALL));
    ui->actionDeselect_All->setShortcut(cmdKeySeq(CMD_DESELECT_ALL));
    ui->actionPegbarAlignment->setShortcut(cmdKeySeq(CMD_PEGBAR_ALIGNMENT));
    ui->actionPreference->setShortcut(cmdKeySeq(CMD_PREFERENCE));

    // View menu
    ui->actionResetWindows->setShortcut(cmdKeySeq(CMD_RESET_WINDOWS));
    ui->actionLockWindows->setShortcut(cmdKeySeq(CMD_LOCK_WINDOWS));
    ui->actionReset_View->setShortcut(cmdKeySeq(CMD_RESET_ZOOM_ROTATE));
    ui->actionCenter_View->setShortcut(cmdKeySeq(CMD_CENTER_VIEW));
    ui->actionZoom_In->setShortcut(cmdKeySeq(CMD_ZOOM_IN));
    ui->actionZoom_Out->setShortcut(cmdKeySeq(CMD_ZOOM_OUT));
    ui->actionZoom400->setShortcut(cmdKeySeq(CMD_ZOOM_400));
    ui->actionZoom300->setShortcut(cmdKeySeq(CMD_ZOOM_300));
    ui->actionZoom200->setShortcut(cmdKeySeq(CMD_ZOOM_200));
    ui->actionZoom100->setShortcut(cmdKeySeq(CMD_ZOOM_100));
    ui->actionZoom50->setShortcut(cmdKeySeq(CMD_ZOOM_50));
    ui->actionZoom33->setShortcut(cmdKeySeq(CMD_ZOOM_33));
    ui->actionZoom25->setShortcut(cmdKeySeq(CMD_ZOOM_25));
    ui->actionRotate_Clockwise->setShortcut(cmdKeySeq(CMD_ROTATE_CLOCK));
    ui->actionRotate_Anticlockwise->setShortcut(cmdKeySeq(CMD_ROTATE_ANTI_CLOCK));
    ui->actionReset_Rotation->setShortcut(cmdKeySeq(CMD_RESET_ROTATION));
    ui->actionHorizontal_Flip->setShortcut(cmdKeySeq(CMD_FLIP_HORIZONTAL));
    ui->actionVertical_Flip->setShortcut(cmdKeySeq(CMD_FLIP_VERTICAL));
    ui->actionGrid->setShortcut(cmdKeySeq(CMD_GRID));
    ui->actionCenter->setShortcut(cmdKeySeq(CMD_OVERLAY_CENTER));
    ui->actionThirds->setShortcut(cmdKeySeq(CMD_OVERLAY_THIRDS));
    ui->actionGoldenRatio->setShortcut(cmdKeySeq(CMD_OVERLAY_GOLDEN_RATIO));
    ui->actionSafeAreas->setShortcut(cmdKeySeq(CMD_OVERLAY_SAFE_AREAS));
    ui->actionOnePointPerspective->setShortcut(cmdKeySeq(CMD_OVERLAY_ONE_POINT_PERSPECTIVE));
    ui->actionTwoPointPerspective->setShortcut(cmdKeySeq(CMD_OVERLAY_TWO_POINT_PERSPECTIVE));
    ui->actionThreePointPerspective->setShortcut(cmdKeySeq(CMD_OVERLAY_THREE_POINT_PERSPECTIVE));
    ui->actionOnionPrev->setShortcut(cmdKeySeq(CMD_ONIONSKIN_PREV));
    ui->actionOnionNext->setShortcut(cmdKeySeq(CMD_ONIONSKIN_NEXT));
    ui->actionStatusBar->setShortcut(cmdKeySeq(CMD_TOGGLE_STATUS_BAR));

    // Animation menu
    ui->actionPlay->setShortcut(cmdKeySeq(CMD_PLAY));
    ui->actionLoop->setShortcut(cmdKeySeq(CMD_LOOP));
    ui->actionLoopControl->setShortcut(cmdKeySeq(CMD_LOOP_CONTROL));
    ui->actionPrevious_Frame->setShortcut(cmdKeySeq(CMD_GOTO_PREV_FRAME));
    ui->actionNext_Frame->setShortcut(cmdKeySeq(CMD_GOTO_NEXT_FRAME));
    ui->actionPrev_KeyFrame->setShortcut(cmdKeySeq(CMD_GOTO_PREV_KEY_FRAME));
    ui->actionNext_KeyFrame->setShortcut(cmdKeySeq(CMD_GOTO_NEXT_KEY_FRAME));
    ui->actionAdd_Frame->setShortcut(cmdKeySeq(CMD_ADD_FRAME));
    ui->actionDuplicate_Frame->setShortcut(cmdKeySeq(CMD_DUPLICATE_FRAME));
    ui->actionRemove_Frame->setShortcut(cmdKeySeq(CMD_REMOVE_FRAME));
    ui->actionAdd_Frame_Exposure->setShortcuts({ cmdKeySeq(CMD_SELECTION_ADD_FRAME_EXPOSURE), QKeySequence(Qt::Key_F5) });
    ui->actionSubtract_Frame_Exposure->setShortcut(cmdKeySeq(CMD_SELECTION_SUBTRACT_FRAME_EXPOSURE));
    ui->actionReverse_Frames_Order->setShortcut(cmdKeySeq(CMD_REVERSE_SELECTED_FRAMES));
    ui->actionRemove_Frames->setShortcut(cmdKeySeq(CMD_REMOVE_SELECTED_FRAMES));
    ui->actionMove_Frame_Backward->setShortcut(cmdKeySeq(CMD_MOVE_FRAME_BACKWARD));
    ui->actionMove_Frame_Forward->setShortcut(cmdKeySeq(CMD_MOVE_FRAME_FORWARD));
    ui->actionFlip_inbetween->setShortcut(cmdKeySeq(CMD_FLIP_INBETWEEN));
    ui->actionFlip_rolling->setShortcut(cmdKeySeq(CMD_FLIP_ROLLING));
    ui->actionReposition_Selected_Frames->setShortcut(cmdKeySeq(CMD_SELECTION_REPOSITION_FRAMES));

    ShortcutFilter* shortcutFilter = new ShortcutFilter(ui->scribbleArea, this);
    ui->actionMove->setShortcut(cmdKeySeq(CMD_TOOL_MOVE));
    ui->actionSelect->setShortcut(cmdKeySeq(CMD_TOOL_SELECT));
    ui->actionBrush->setShortcut(cmdKeySeq(CMD_TOOL_BRUSH));
    ui->actionPolyline->setShortcut(cmdKeySeq(CMD_TOOL_POLYLINE));
    ui->actionSmudge->setShortcut(cmdKeySeq(CMD_TOOL_SMUDGE));
    ui->actionPen->setShortcut(cmdKeySeq(CMD_TOOL_PEN));
    ui->actionHand->setShortcut(cmdKeySeq(CMD_TOOL_HAND));
    ui->actionPencil->setShortcut(cmdKeySeq(CMD_TOOL_PENCIL));
    ui->actionBucket->setShortcut(cmdKeySeq(CMD_TOOL_BUCKET));
    ui->actionEyedropper->setShortcut(cmdKeySeq(CMD_TOOL_EYEDROPPER));
    ui->actionEraser->setShortcut(cmdKeySeq(CMD_TOOL_ERASER));
    ui->actionResetToolsDefault->setShortcut(cmdKeySeq(CMD_RESET_ALL_TOOLS));

    ui->actionMove->installEventFilter(shortcutFilter);
    ui->actionMove->installEventFilter(shortcutFilter);
    ui->actionSelect->installEventFilter(shortcutFilter);
    ui->actionBrush->installEventFilter(shortcutFilter);
    ui->actionPolyline->installEventFilter(shortcutFilter);
    ui->actionSmudge->installEventFilter(shortcutFilter);
    ui->actionPen->installEventFilter(shortcutFilter);
    ui->actionHand->installEventFilter(shortcutFilter);
    ui->actionPencil->installEventFilter(shortcutFilter);
    ui->actionBucket->installEventFilter(shortcutFilter);
    ui->actionEyedropper->installEventFilter(shortcutFilter);
    ui->actionEraser->installEventFilter(shortcutFilter);

    // Layer menu
    ui->actionNew_Bitmap_Layer->setShortcut(cmdKeySeq(CMD_NEW_BITMAP_LAYER));
    ui->actionNew_Vector_Layer->setShortcut(cmdKeySeq(CMD_NEW_VECTOR_LAYER));
    ui->actionNew_Camera_Layer->setShortcut(cmdKeySeq(CMD_NEW_CAMERA_LAYER));
    ui->actionNew_Sound_Layer->setShortcut(cmdKeySeq(CMD_NEW_SOUND_LAYER));
    ui->actionDelete_Current_Layer->setShortcut(cmdKeySeq(CMD_DELETE_CUR_LAYER));
    ui->actionChangeLineColorCurrent_keyframe->setShortcut(cmdKeySeq(CMD_CHANGE_LINE_COLOR_KEYFRAME));
    ui->actionChangeLineColorAll_keyframes_on_layer->setShortcut(cmdKeySeq(CMD_CHANGE_LINE_COLOR_LAYER));
    ui->actionChangeLayerOpacity->setShortcut(cmdKeySeq(CMD_CHANGE_LAYER_OPACITY));

    ui->actionVisibilityCurrentLayerOnly->setShortcut(cmdKeySeq(CMD_CURRENT_LAYER_VISIBILITY));
    ui->actionVisibilityRelative->setShortcut(cmdKeySeq(CMD_RELATIVE_LAYER_VISIBILITY));
    ui->actionVisibilityAll->setShortcut(cmdKeySeq(CMD_ALL_LAYER_VISIBILITY));

    mToolBox->toggleViewAction()->setShortcut(cmdKeySeq(CMD_TOGGLE_TOOLBOX));
    mToolOptions->toggleViewAction()->setShortcut(cmdKeySeq(CMD_TOGGLE_TOOL_OPTIONS));
    mColorBox->toggleViewAction()->setShortcut(cmdKeySeq(CMD_TOGGLE_COLOR_WHEEL));
    mColorPalette->toggleViewAction()->setShortcut(cmdKeySeq(CMD_TOGGLE_COLOR_LIBRARY));
    mTimeLine->toggleViewAction()->setShortcut(cmdKeySeq(CMD_TOGGLE_TIMELINE));
    mColorInspector->toggleViewAction()->setShortcut(cmdKeySeq(CMD_TOGGLE_COLOR_INSPECTOR));
    mOnionSkinWidget->toggleViewAction()->setShortcut(cmdKeySeq(CMD_TOGGLE_ONION_SKIN));

    ui->actionHelp->setShortcut(cmdKeySeq(CMD_HELP));
    ui->actionExit->setShortcut(cmdKeySeq(CMD_EXIT));
}

void MainWindow2::clearKeyboardShortcuts()
{
    QList<QAction*> actionList = findChildren<QAction*>();
    for (QAction* action : actionList)
    {
        action->setShortcut(QKeySequence(0));
    }
}

void MainWindow2::exportPalette()
{
    QString filePath = FileDialog::getSaveFileName(this, FileType::PALETTE);
    if (!filePath.isEmpty())
    {
        mEditor->object()->exportPalette(filePath);
    }
}

void MainWindow2::importPalette()
{
    QString filePath = FileDialog::getOpenFileName(this, FileType::PALETTE);
    if (!filePath.isEmpty())
    {
        mEditor->object()->importPalette(filePath);
        mColorPalette->refreshColorList();
        mColorPalette->adjustSwatches();
        mEditor->color()->setColorNumber(0);
    }
}

void MainWindow2::openPalette()
{
    for (int i = 0; i < mEditor->object()->getColorCount(); i++)
    {
        if (!mEditor->object()->isColorInUse(i))
        {
            continue;
        }

        QMessageBox msgBox;
        msgBox.setText(tr("Opening a palette will replace the old palette.\n"
                          "Color(s) in strokes will be altered by this action!"));
        msgBox.addButton(tr("Open Palette"), QMessageBox::AcceptRole);
        msgBox.addButton(QMessageBox::Cancel);

        if (msgBox.exec() == QMessageBox::Cancel) {
            return;
        }
        break;
    }

    QString filePath = FileDialog::getOpenFileName(this, FileType::PALETTE);
    if (filePath.isEmpty())
    {
        return;
    }

    mEditor->object()->openPalette(filePath);
    mColorPalette->refreshColorList();
    mEditor->color()->setColorNumber(0);
}

void MainWindow2::makeConnections(Editor* editor)
{
    connect(editor->undoRedo(), &UndoRedoManager::didUpdateUndoStack, this, &MainWindow2::updateSaveState);
    connect(editor->undoRedo(), &UndoRedoManager::didUpdateUndoStack, this, &MainWindow2::updateBackupActionState);
    connect(editor, &Editor::needDisplayInfo, this, &MainWindow2::displayMessageBox);
    connect(editor, &Editor::needDisplayInfoNoTitle, this, &MainWindow2::displayMessageBoxNoTitle);
    connect(editor->layers(), &LayerManager::currentLayerChanged, this, &MainWindow2::currentLayerChanged);
    connect(editor->select(), &SelectionManager::selectionChanged, this, &MainWindow2::selectionChanged);
    connect(editor, &Editor::canCopyChanged, this, [=](bool canCopy) {
        ui->actionCopy->setEnabled(canCopy);
        ui->actionCut->setEnabled(canCopy);
    });
    connect(editor, &Editor::canPasteChanged, ui->actionPaste, &QAction::setEnabled);
}

void MainWindow2::makeConnections(Editor* editor, ColorBox* colorBox)
{
    connect(colorBox, &ColorBox::colorChanged, editor->color(), &ColorManager::setFrontColor);
    connect(editor->color(), &ColorManager::colorChanged, colorBox, &ColorBox::setColor);
}

void MainWindow2::makeConnections(Editor* editor, ColorInspector* colorInspector)
{
    connect(colorInspector, &ColorInspector::colorChanged, editor->color(), &ColorManager::setFrontColor);
    connect(editor->color(), &ColorManager::colorChanged, colorInspector, &ColorInspector::setColor);
}

void MainWindow2::makeConnections(Editor* editor, ScribbleArea* scribbleArea)
{
    connect(editor->tools(), &ToolManager::toolChanged, scribbleArea, &ScribbleArea::updateToolCursor);
    connect(editor->tools(), &ToolManager::toolChanged, mToolBox, &ToolBoxDockWidget::setActiveTool);

    connect(scribbleArea, &ScribbleArea::requestFocus, this, &MainWindow2::onFocusRequested);

    connect(editor->layers(), &LayerManager::currentLayerChanged, scribbleArea, &ScribbleArea::onLayerChanged);
    connect(editor->layers(), &LayerManager::layerDeleted, scribbleArea, &ScribbleArea::onLayerChanged);
    connect(editor, &Editor::scrubbed, scribbleArea, &ScribbleArea::onScrubbed);
    connect(editor, &Editor::frameModified, scribbleArea, &ScribbleArea::onFrameModified);
    connect(editor, &Editor::framesModified, scribbleArea, &ScribbleArea::onFramesModified);
    connect(editor, &Editor::objectLoaded, scribbleArea, &ScribbleArea::onObjectLoaded);
    connect(editor->view(), &ViewManager::viewChanged, scribbleArea, &ScribbleArea::onViewChanged);
}

void MainWindow2::makeConnections(Editor* pEditor, TimeLine* pTimeline)
{
    PlaybackManager* pPlaybackManager = pEditor->playback();
    connect(pTimeline, &TimeLine::duplicateLayerClick, mCommands, &ActionCommands::duplicateLayer);
    connect(pTimeline, &TimeLine::duplicateKeyClick, mCommands, &ActionCommands::duplicateKey);

    connect(pTimeline, &TimeLine::soundClick, pPlaybackManager, &PlaybackManager::enableSound);
    connect(pTimeline, &TimeLine::fpsChanged, pPlaybackManager, &PlaybackManager::setFps);
    connect(pTimeline, &TimeLine::fpsChanged, pEditor, &Editor::setFps);

    connect(pTimeline, &TimeLine::insertKeyClick, mCommands, &ActionCommands::insertKeyFrameAtCurrentPosition);
    connect(pTimeline, &TimeLine::removeKeyClick, mCommands, &ActionCommands::removeKey);

    connect(pTimeline, &TimeLine::newBitmapLayer, mCommands, &ActionCommands::addNewBitmapLayer);
    connect(pTimeline, &TimeLine::newVectorLayer, mCommands, &ActionCommands::addNewVectorLayer);
    connect(pTimeline, &TimeLine::newSoundLayer, mCommands, &ActionCommands::addNewSoundLayer);
    connect(pTimeline, &TimeLine::newCameraLayer, mCommands, &ActionCommands::addNewCameraLayer);
    connect(mTimeLine, &TimeLine::playButtonTriggered, mCommands, &ActionCommands::PlayStop);
    connect(pTimeline, &TimeLine::deleteCurrentLayerClick, mCommands, &ActionCommands::deleteCurrentLayer);

    // Clipboard state handling
    connect(QApplication::clipboard(), &QClipboard::dataChanged, mEditor, &Editor::clipboardChanged);
    connect(pTimeline, &TimeLine::selectionChanged, this, &MainWindow2::updateCopyCutPasteEnabled);
    connect(this, &MainWindow2::windowActivated, this, &MainWindow2::updateCopyCutPasteEnabled);
    connect(mEditor->select(), &SelectionManager::selectionChanged, this, &MainWindow2::updateCopyCutPasteEnabled);

    connect(pEditor->layers(), &LayerManager::currentLayerChanged, pTimeline, &TimeLine::updateUI);
    connect(pEditor->layers(), &LayerManager::animationLengthChanged, pTimeline, &TimeLine::extendLength);
    connect(pEditor->sound(), &SoundManager::soundClipDurationChanged, pTimeline, &TimeLine::updateUI);

    // Menu UI changes
    connect(ui->menuEdit, &QMenu::aboutToShow, this, &MainWindow2::updateCopyCutPasteEnabled);

    connect(pEditor, &Editor::objectLoaded, pTimeline, &TimeLine::onObjectLoaded);
    connect(pEditor, &Editor::updateTimeLine, pTimeline, &TimeLine::updateUI);
    connect(pEditor, &Editor::updateTimeLineCached, pTimeline, &TimeLine::updateUICached);

    connect(pEditor->layers(), &LayerManager::currentLayerChanged, this, &MainWindow2::updateLayerMenu);
}

void MainWindow2::makeConnections(Editor*, OnionSkinWidget*)
{
}

void MainWindow2::makeConnections(Editor* editor, ToolOptionWidget* toolOptions)
{
    toolOptions->makeConnectionToEditor(editor);
}

void MainWindow2::makeConnections(Editor* pEditor, ColorPaletteWidget* pColorPalette)
{
    connect(pEditor, &Editor::objectLoaded, pColorPalette, &ColorPaletteWidget::updateUI);

    ColorManager* pColorManager = pEditor->color();
    ScribbleArea* pScribbleArea = pEditor->getScribbleArea();

    connect(pColorPalette, &ColorPaletteWidget::colorNumberChanged, pColorManager, &ColorManager::setColorNumber);
    connect(pColorManager, &ColorManager::colorNumberChanged, pScribbleArea, &ScribbleArea::paletteColorChanged);
    connect(pColorManager, &ColorManager::colorNumberChanged, pColorPalette, &ColorPaletteWidget::selectColorNumber);
}

void MainWindow2::makeConnections(Editor* editor, StatusBar *statusBar)
{
    connect(editor->tools(), &ToolManager::toolChanged, statusBar, &StatusBar::updateToolStatus);
    connect(editor->tools()->getTool(POLYLINE), &BaseTool::isActiveChanged, statusBar, &StatusBar::updateToolStatus);

    connect(editor->view(), &ViewManager::viewChanged, statusBar, &StatusBar::updateZoomStatus);
    connect(statusBar, &StatusBar::zoomChanged, editor->view(), &ViewManager::scale);
}

void MainWindow2::updateCopyCutPasteEnabled()
{
    bool canCopy = mEditor->canCopy();
    bool canPaste = mEditor->canPaste();

    ui->actionCopy->setEnabled(canCopy);
    ui->actionCut->setEnabled(canCopy);
    ui->actionPaste->setEnabled(canPaste);
}

void MainWindow2::updateLayerMenu()
{
    ui->actionDelete_Current_Layer->setEnabled(mEditor->layers()->canDeleteLayer(mEditor->currentLayerIndex()));
}

void MainWindow2::changePlayState(bool isPlaying)
{
    if (isPlaying)
    {
        ui->actionPlay->setText(tr("Stop"));
        ui->actionPlay->setIcon(mStopIcon);
    }
    else
    {
        ui->actionPlay->setText(tr("Play"));
        ui->actionPlay->setIcon(mStartIcon);
    }
    update();
}

void MainWindow2::importMovieVideo()
{
    // Flag this so we don't prompt the user about auto-save in the middle of the import.
    mSuppressAutoSaveDialog = true;

    mCommands->importMovieVideo();

    mSuppressAutoSaveDialog = false;
}

bool MainWindow2::event(QEvent* event)
{
    if(event->type() == QEvent::WindowActivate) {
        emit windowActivated();
    }

    // With windows locked, the separators between panels can't be dragged.
    // They belong to the main window itself: no child widget lies under them.
    if (mWindowsLocked
        && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::HoverMove))
    {
        const QPoint pos = event->type() == QEvent::HoverMove
            ? static_cast<QHoverEvent*>(event)->pos() : static_cast<QMouseEvent*>(event)->pos();
        if (childAt(pos) == nullptr) { return true; }
    }
    return QMainWindow::event(event);
}

void MainWindow2::onFocusRequested(QWidget *widget)
{
    ScribbleArea* scribbleArea = qobject_cast<ScribbleArea*>(widget);

    QWidget* currentFocus = QApplication::focusWidget();

    bool hasEditingFocus = false;

    if (currentFocus) {
        hasEditingFocus = qobject_cast<QLineEdit*>(currentFocus) ||
                    qobject_cast<QAbstractSpinBox*>(currentFocus);
    }

    if (scribbleArea && !scribbleArea->hasFocus() && !hasEditingFocus) {
        scribbleArea->setFocus();
    }
}

void MainWindow2::displayMessageBox(const QString& title, const QString& body)
{
    QMessageBox::information(this, tr(qPrintable(title)), tr(qPrintable(body)), QMessageBox::Ok);
}

void MainWindow2::displayMessageBoxNoTitle(const QString& body)
{
    QMessageBox::information(this, nullptr, tr(qPrintable(body)), QMessageBox::Ok);
}

bool MainWindow2::checkForRecoverableProjects()
{
    FileManager fm;
    QStringList recoverables = fm.searchForUnsavedProjects();

    foreach (const QString path, recoverables)
    {
        if (tryRecoverProject(path))
        {
            return true;
        }
    }

    return false;
}

bool MainWindow2::tryRecoverProject(const QString recoverPath)
{
    QString caption = tr("Restore Project?");
    QString text = tr("Pencil2D didn't close correctly. Would you like to restore the project?");

    QMessageBox msgBox(this);
    hideQuestionMark(msgBox); // Must be before setDefaultButton
    msgBox.setWindowTitle(tr("Restore project"));
    msgBox.setWindowModality(Qt::ApplicationModal);
    msgBox.setIconPixmap(QPixmap(":/icons/logo.png"));
    msgBox.setText(QString("<h4>%1</h4>%2").arg(caption, text));
    msgBox.setInformativeText(QString("<b>%1</b>").arg(retrieveProjectNameFromTempPath(recoverPath)));
    msgBox.setStandardButtons(QMessageBox::Open | QMessageBox::Discard | QMessageBox::Cancel);
    msgBox.setDefaultButton(QMessageBox::Cancel);

    int result = msgBox.exec();

    switch (result)
    {
    case QMessageBox::Discard:
        QDir(recoverPath).removeRecursively();
        return false;
    case QMessageBox::Cancel:
        return false;
    case QMessageBox::Open:
        return startProjectRecovery(recoverPath);
    default:
        Q_ASSERT(false);
    }

    return false;
}

bool MainWindow2::startProjectRecovery(const QString recoverPath)
{
    FileManager fm;
    Object* o = fm.recoverUnsavedProject(recoverPath);
    if (!fm.error().ok())
    {
        Q_ASSERT(o == nullptr);
        const QString title = tr("Recovery Failed.");
        const QString text = tr("Sorry! Pencil2D is unable to restore your project");
        QMessageBox::information(this, title, QString("<h4>%1</h4>%2").arg(title, text));
        return false;
    }

    Q_ASSERT(o);
    mEditor->setObject(o);
    updateSaveState();
    updateBackupActionState();

    const QString title = tr("Recovery Succeeded!");
    const QString text = tr("Please save your work immediately to prevent loss of data");
    QMessageBox::information(this, title, QString("<h4>%1</h4>%2").arg(title, text));

    return true;
}

void MainWindow2::createToolbars()
{
    mMainToolbar = addToolBar(tr("Main Toolbar"));
    mMainToolbar->setObjectName("mMainToolbar");
    mMainToolbar->addAction(ui->actionNew);
    mMainToolbar->addAction(ui->actionOpen);
    mMainToolbar->addAction(ui->actionSave);
    mMainToolbar->addSeparator();
    mMainToolbar->addAction(ui->actionUndo);
    mMainToolbar->addAction(ui->actionRedo);
    mMainToolbar->addSeparator();
    mMainToolbar->addAction(ui->actionCut);
    mMainToolbar->addAction(ui->actionCopy);
    mMainToolbar->addAction(ui->actionPaste);
    mMainToolbar->addAction(ui->actionClearFrame);

    mViewToolbar = addToolBar(tr("View Toolbar"));
    mViewToolbar->setObjectName("mViewToolbar");
    mViewToolbar->addAction(ui->actionZoom_In);
    mViewToolbar->addAction(ui->actionZoom_Out);
    mViewToolbar->addAction(ui->actionReset_View);
    mViewToolbar->addSeparator();
    mViewToolbar->addAction(ui->actionHorizontal_Flip);
    mViewToolbar->addAction(ui->actionVertical_Flip);
    mViewToolbar->addSeparator();
    mViewToolbar->addAction(ui->actionShowInvisibleLines);
    mViewToolbar->addAction(ui->actionShowOutlinesOnly);

    mOverlayToolbar = addToolBar(tr("Overlay Toolbar"));
    mOverlayToolbar->setObjectName("mOverlayToolbar");
    mOverlayToolbar->addAction(ui->actionGrid);
    mOverlayToolbar->addAction(ui->actionCenter);
    mOverlayToolbar->addAction(ui->actionThirds);
    mOverlayToolbar->addAction(ui->actionGoldenRatio);
    mOverlayToolbar->addAction(ui->actionSafeAreas);
    mOverlayToolbar->addAction(ui->actionOnePointPerspective);
    mOverlayToolbar->addAction(ui->actionTwoPointPerspective);
    mOverlayToolbar->addAction(ui->actionThreePointPerspective);
    mOverlayToolbar->setIconSize(QSize(22,22));
    mViewToolbar->setIconSize(QSize(22,22));
    mMainToolbar->setIconSize(QSize(22,22));

    QToolButton* perspectiveLinesAngleButton = new QToolButton(this);
    perspectiveLinesAngleButton->setDefaultAction(ui->menuPerspectiveLinesAngle->menuAction());
    perspectiveLinesAngleButton->setPopupMode(QToolButton::InstantPopup);
    mOverlayToolbar->addWidget(perspectiveLinesAngleButton);

    mToolbars = { mMainToolbar, mViewToolbar, mOverlayToolbar };

    for (QToolBar* tb : mToolbars)
    {
        ui->menuToolbars->addAction(tb->toggleViewAction());
    }
}

// Preview with four draggable corners
class DistortView : public QWidget
{
public:
    DistortView(const QImage& image, QWidget* parent) : QWidget(parent), mImage(image)
    {
        setFixedSize(480, 360);
        mScale = qMin(240.0 / image.width(), 180.0 / image.height());
        mOrigin = QPointF(240, 180) - QPointF(image.width(), image.height()) * mScale / 2;
        mCorners = QPolygonF(QRectF(0, 0, image.width(), image.height()));
        mCorners.resize(4);
    }
    QPolygonF corners() const { return mCorners; }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::white);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const QTransform view = QTransform::fromScale(mScale, mScale) * QTransform::fromTranslate(mOrigin.x(), mOrigin.y());
        QPolygonF source(QRectF(0, 0, mImage.width(), mImage.height()));
        source.resize(4);
        QTransform warp;
        if (QTransform::quadToQuad(source, mCorners, warp))
        {
            painter.setTransform(warp * view);
            painter.drawImage(0, 0, mImage);
            painter.resetTransform();
        }
        painter.setPen(QColor(61, 127, 180));
        painter.drawPolygon(view.map(mCorners));
        for (const QPointF& point : view.map(mCorners))
        {
            painter.fillRect(QRectF(point - QPointF(4, 4), QSizeF(8, 8)), QColor(61, 127, 180));
        }
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        mDragging = -1;
        for (int i = 0; i < 4; ++i)
        {
            if (QLineF(mOrigin + mCorners[i] * mScale, event->pos()).length() < 12) { mDragging = i; }
        }
    }
    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (mDragging < 0) { return; }
        QPolygonF next = mCorners;
        next[mDragging] = (QPointF(event->pos()) - mOrigin) / mScale;

        // Keep the shape convex, otherwise the image folds over itself
        int positive = 0;
        for (int i = 0; i < 4; ++i)
        {
            const QPointF a = next[(i + 1) % 4] - next[i];
            const QPointF b = next[(i + 2) % 4] - next[(i + 1) % 4];
            positive += (a.x() * b.y() - a.y() * b.x() > 0) ? 1 : 0;
        }
        if (positive == 4) { mCorners = next; update(); }
    }

private:
    QImage mImage;
    QPolygonF mCorners;
    QPointF mOrigin;
    qreal mScale = 1;
    int mDragging = -1;
};

void MainWindow2::distortSelection()
{
    if (mEditor->layers()->currentLayer()->locked()) { return; }
    Layer* layer = mEditor->layers()->currentLayer();
    BitmapImage* target = layer->type() == Layer::BITMAP
        ? static_cast<LayerBitmap*>(layer)->getLastBitmapImageAtFrame(mEditor->currentFrame()) : nullptr;
    if (target == nullptr || !mEditor->select()->somethingSelected()
        || !mEditor->select()->selectionTransform().isIdentity())
    {
        QMessageBox::information(this, tr("Distort Selection"),
                                 tr("Select part of a bitmap drawing first, without moving it."));
        return;
    }
    const QRect area = mEditor->select()->mySelectionRect().toAlignedRect();
    BitmapImage part = target->copy(area);
    const QPolygonF lasso = mEditor->select()->lasso();
    part.maskPolygon(lasso, true);
    if (area.isEmpty() || part.image()->isNull()) { return; }
    const QImage source = part.image()->copy();

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Distort Selection"));
    QVBoxLayout* box = new QVBoxLayout(&dialog);
    DistortView* view = new DistortView(source, &dialog);
    box->addWidget(view);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    box->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) { return; }

    QPolygonF from(QRectF(0, 0, source.width(), source.height()));
    from.resize(4);
    QTransform warp;
    if (!QTransform::quadToQuad(from, view->corners(), warp)) { return; }
    const QImage result = source.transformed(warp, Qt::SmoothTransformation)
                                .convertToFormat(QImage::Format_ARGB32_Premultiplied);

    SAVESTATE_ID saveStateId = mEditor->undoRedo()->createState(UndoRedoRecordType::KEYFRAME_MODIFY);
    mEditor->backup(tr("Distort Selection"));
    if (lasso.isEmpty()) { target->clear(area); }
    else { target->maskPolygon(lasso, false); }
    BitmapImage pasted((area.topLeft() + view->corners().boundingRect().topLeft()).toPoint(), result);
    target->paste(&pasted);
    mEditor->setModified(mEditor->layers()->currentLayerIndex(), mEditor->currentFrame());
    mEditor->undoRedo()->record(saveStateId, tr("Distort Selection"));
    mEditor->deselectAll();
    ui->scribbleArea->updateFrame();
}


void MainWindow2::showTweenDialog()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Motion Tween"));
    QFormLayout* form = new QFormLayout(&dialog);
    auto field = [&](const QString& label, int min, int max, int value) {
        QSpinBox* box = new QSpinBox(&dialog);
        box->setRange(min, max);
        box->setValue(value);
        form->addRow(label, box);
        return box;
    };
    QSpinBox* frames = field(tr("New frames"), 1, 240, 12);
    QSpinBox* dx = field(tr("Move right (px)"), -10000, 10000, 200);
    QSpinBox* dy = field(tr("Move down (px)"), -10000, 10000, 0);
    QSpinBox* scale = field(tr("Final size (%)"), 10, 500, 100);
    QSpinBox* degrees = field(tr("Rotate (degrees)"), -3600, 3600, 0);
    QCheckBox* ease = new QCheckBox(tr("Ease in and out"), &dialog);
    form->addRow(ease);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) { return; }
    if (!createTween(frames->value(), dx->value(), dy->value(), scale->value(), degrees->value(), ease->isChecked()))
    {
        QMessageBox::warning(this, tr("Motion Tween"),
                             tr("Select a bitmap layer with a drawing, and leave the following frames empty."));
    }
}

bool MainWindow2::createTween(int frames, int dx, int dy, int scalePercent, int degrees, bool ease)
{
    if (mEditor->layers()->currentLayer()->locked()) { return false; }
    Layer* layer = mEditor->layers()->currentLayer();
    if (layer->type() != Layer::BITMAP) { return false; }

    const int start = mEditor->currentFrame();
    BitmapImage* source = static_cast<LayerBitmap*>(layer)->getLastBitmapImageAtFrame(start);
    if (source == nullptr || source->image()->isNull() || source->bounds().isEmpty()) { return false; }
    for (int i = 1; i <= frames; ++i)
    {
        if (layer->keyExists(start + i)) { return false; } // never overwrite drawings
    }

    TimelineHistory::instance().begin(mEditor, { layer });
    const QImage original = source->image()->copy();
    const QPointF center = QRectF(source->bounds()).center();
    for (int i = 1; i <= frames; ++i)
    {
        qreal t = static_cast<qreal>(i) / frames;
        if (ease) { t = t * t * (3 - 2 * t); }

        const qreal size = 1 + (scalePercent / 100.0 - 1) * t;
        QTransform transform;
        transform.rotate(degrees * t);
        transform.scale(size, size);
        const QImage image = original.transformed(transform, Qt::SmoothTransformation)
                                     .convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const QPointF topLeft = center + QPointF(dx, dy) * t - QPointF(image.width(), image.height()) / 2;

        BitmapImage* frame = new BitmapImage(topLeft.toPoint(), image);
        layer->addKeyFrame(start + i, frame);
        mEditor->setModified(mEditor->layers()->currentLayerIndex(), start + i);
    }
    TimelineHistory::instance().commit(mEditor);
    emit mEditor->framesModified();
    emit mEditor->updateTimeLine();
    return true;
}

void MainWindow2::saveSymbol()
{
    Layer* layer = mEditor->layers()->currentLayer();
    if (layer->type() != Layer::BITMAP) { return; }
    BitmapImage* source = static_cast<LayerBitmap*>(layer)->getLastBitmapImageAtFrame(mEditor->currentFrame());
    if (source == nullptr || source->image()->isNull()) { return; }

    QString name = QInputDialog::getText(this, tr("Save as Symbol"), tr("Name:"));
    name.remove(QRegularExpression("[\\\\/:*?\"<>|]"));
    if (name.trimmed().isEmpty()) { return; }
    const QString path = symbolFolder() + "/" + name.trimmed() + ".png";
    if (QFile::exists(path)
        && QMessageBox::question(this, tr("Symbols"), tr("Replace the existing symbol?")) != QMessageBox::Yes)
    {
        return;
    }

    BitmapImage part = mEditor->select()->somethingSelected()
        ? source->copy(mEditor->select()->mySelectionRect().toAlignedRect())
        : source->copy();
    if (!part.image()->save(path))
    {
        QMessageBox::warning(this, tr("Symbols"), tr("The symbol could not be saved."));
    }
}

void MainWindow2::insertSymbol()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Insert Symbol"));
    QVBoxLayout* box = new QVBoxLayout(&dialog);
    QListWidget* list = new QListWidget(&dialog);
    list->setViewMode(QListView::IconMode);
    list->setIconSize(QSize(64, 64));
    list->setResizeMode(QListView::Adjust);
    const QDir folder(symbolFolder());
    for (const QString& file : folder.entryList({ "*.png" }, QDir::Files, QDir::Name))
    {
        QListWidgetItem* item = new QListWidgetItem(QIcon(folder.filePath(file)), file.chopped(4), list);
        item->setData(Qt::UserRole, folder.filePath(file));
    }
    box->addWidget(list);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    box->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    dialog.resize(360, 260);

    if (dialog.exec() != QDialog::Accepted || list->currentItem() == nullptr) { return; }
    stampSymbol(QImage(list->currentItem()->data(Qt::UserRole).toString()));
}

void MainWindow2::stampSymbol(const QImage& image)
{
    if (mEditor->layers()->currentLayer()->locked()) { return; }
    Layer* layer = mEditor->layers()->currentLayer();
    if (layer->type() != Layer::BITMAP || image.isNull()) { return; }

    ui->scribbleArea->handleDrawingOnEmptyFrame();
    BitmapImage* target = static_cast<LayerBitmap*>(layer)->getLastBitmapImageAtFrame(mEditor->currentFrame());
    if (target == nullptr) { return; }

    SAVESTATE_ID saveStateId = mEditor->undoRedo()->createState(UndoRedoRecordType::KEYFRAME_MODIFY);
    mEditor->backup(tr("Insert Symbol"));
    const QPointF center = mEditor->view()->mapScreenToCanvas(QPointF(ui->scribbleArea->rect().center()));
    BitmapImage stamp((center - QPointF(image.width(), image.height()) / 2).toPoint(),
                      image.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    target->paste(&stamp);
    mEditor->setModified(mEditor->layers()->currentLayerIndex(), mEditor->currentFrame());
    mEditor->undoRedo()->record(saveStateId, tr("Insert Symbol"));
    ui->scribbleArea->updateFrame();
}

// Flash-like library: each keyframe can be an instance linked to a symbol
void MainWindow2::createLibrary()
{
    mLibrary = new QDockWidget(tr("Library"), this);
    mLibrary->setObjectName("SymbolLibrary");
    mLibrary->toggleViewAction()->setShortcut(Qt::Key_F11);

    QWidget* content = new QWidget(mLibrary);
    QVBoxLayout* box = new QVBoxLayout(content);
    box->setContentsMargins(4, 4, 4, 4);
    mLibraryList = new QListWidget(content);
    mLibraryList->setIconSize(QSize(48, 48));
    mLibraryList->setMinimumHeight(80);
    box->addWidget(mLibraryList);

    auto button = [&](const QString& text, const QString& tip, std::function<void()> action) {
        QPushButton* b = new QPushButton(text, content);
        b->setToolTip(tip);
        connect(b, &QPushButton::clicked, this, action);
        box->addWidget(b);
    };
    auto convert = [this] {
        QString name = QInputDialog::getText(this, tr("Convert to Symbol"), tr("Name:"));
        name = name.remove(QRegularExpression("[\\\\/:*?\"<>|]")).trimmed();
        if (name.isEmpty()) { return; }
        if (QFile::exists(symbolFolder() + "/" + name + ".png")
            && QMessageBox::question(this, tr("Symbols"), tr("Replace the existing symbol?")) != QMessageBox::Yes) { return; }
        if (!convertToSymbol(name))
        {
            QMessageBox::information(this, tr("Symbols"), tr("Draw something on a bitmap layer first."));
        }
    };
    button(tr("Convert to Symbol (F8)"), tr("Make the current drawing an instance of a new symbol"), convert);
    button(tr("Place Instance"), tr("Put a linked copy on the current frame"), [this] { placeInstance(selectedSymbol()); });
    button(tr("Update Instances"), tr("Use the current drawing as the symbol and update every instance"), [this] {
        Layer* layer = mEditor->layers()->currentLayer();
        KeyFrame* key = layer->getLastKeyFrameAtPosition(mEditor->currentFrame());
        if (key == nullptr || key->symbol().isEmpty())
        {
            QMessageBox::information(this, tr("Symbols"), tr("Go to a frame that holds an instance."));
            return;
        }
        const QString name = key->symbol();
        const int count = updateInstances(name);
        QMessageBox::information(this, tr("Symbols"), tr("%1: %2 other instance(s) updated.").arg(name).arg(count));
    });
    button(tr("Break Apart"), tr("Unlink the current drawing from its symbol"), [this] {
        Layer* layer = mEditor->layers()->currentLayer();
        KeyFrame* key = layer->getLastKeyFrameAtPosition(mEditor->currentFrame());
        if (key != nullptr)
        {
            key->setSymbol(QString());
            mEditor->setModified(mEditor->layers()->currentLayerIndex(), key->pos());
        }
    });

    QShortcut* f8 = new QShortcut(QKeySequence(Qt::Key_F8), this);
    connect(f8, &QShortcut::activated, this, convert);
    connect(mLibraryList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) { placeInstance(item->text()); });

    QScrollArea* scroll = new QScrollArea(mLibrary);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    mLibrary->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea, mLibrary);
    mLibrary->hide();
    refreshLibrary();
}

void MainWindow2::refreshLibrary()
{
    mLibraryList->clear();
    const QDir folder(symbolFolder());
    for (const QString& file : folder.entryList({ "*.png" }, QDir::Files, QDir::Name))
    {
        // Read the pixels now: the file is rewritten when a symbol is updated
        new QListWidgetItem(QIcon(QPixmap::fromImage(QImage(folder.filePath(file)))), file.chopped(4), mLibraryList);
    }
}

QString MainWindow2::selectedSymbol() const
{
    return mLibraryList->currentItem() ? mLibraryList->currentItem()->text() : QString();
}

// The visible part of a drawing, with its position on the canvas
static BitmapImage trimmedDrawing(BitmapImage* source)
{
    const QImage image = source->image()->convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QRect used;
    for (int y = 0; y < image.height(); ++y)
    {
        const QRgb* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x)
        {
            if (qAlpha(line[x]) != 0) { used |= QRect(x, y, 1, 1); }
        }
    }
    if (used.isNull()) { return BitmapImage(); }
    return BitmapImage(source->topLeft() + used.topLeft(), image.copy(used));
}

bool MainWindow2::convertToSymbol(const QString& name)
{
    Layer* layer = mEditor->layers()->currentLayer();
    if (layer->type() != Layer::BITMAP || layer->locked()) { return false; }
    BitmapImage* source = static_cast<LayerBitmap*>(layer)->getLastBitmapImageAtFrame(mEditor->currentFrame());
    if (source == nullptr || source->image()->isNull()) { return false; }

    BitmapImage drawing = trimmedDrawing(source);
    if (drawing.image()->isNull() || !drawing.image()->save(symbolFolder() + "/" + name + ".png")) { return false; }

    source->setSymbol(name);
    mEditor->setModified(mEditor->layers()->currentLayerIndex(), source->pos());
    refreshLibrary();
    mLibrary->show();
    mLibrary->raise();
    return true;
}

bool MainWindow2::placeInstance(const QString& name)
{
    const QImage symbol(symbolFolder() + "/" + name + ".png");
    Layer* layer = mEditor->layers()->currentLayer();
    if (name.isEmpty() || symbol.isNull() || layer->locked()) { return false; }

    // An instance fills a whole keyframe, so a busy frame gets a layer of its own
    const int frame = mEditor->currentFrame();
    BitmapImage* there = layer->type() == Layer::BITMAP
        ? static_cast<LayerBitmap*>(layer)->getLastBitmapImageAtFrame(frame) : nullptr;
    const bool empty = there != nullptr && (there->image()->isNull() || trimmedDrawing(there).image()->isNull());
    if (!empty)
    {
        mEditor->layers()->createBitmapLayer(name);
        layer = mEditor->layers()->currentLayer();
    }
    if (!layer->keyExists(frame)) { layer->addNewKeyFrameAt(frame); }
    BitmapImage* target = static_cast<LayerBitmap*>(layer)->getBitmapImageAtFrame(frame);

    const QPointF center = mEditor->view()->mapScreenToCanvas(QPointF(ui->scribbleArea->rect().center()));
    BitmapImage stamp((center - QPointF(symbol.width(), symbol.height()) / 2).toPoint(),
                      symbol.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    target->paste(&stamp);
    target->setSymbol(name);
    mEditor->setModified(mEditor->layers()->currentLayerIndex(), frame);
    emit mEditor->framesModified();
    emit mEditor->updateTimeLine();
    ui->scribbleArea->onLayerChanged();
    return true;
}

// The current instance becomes the symbol; the others keep their position (centre)
int MainWindow2::updateInstances(const QString& name)
{
    Layer* current = mEditor->layers()->currentLayer();
    BitmapImage* source = static_cast<LayerBitmap*>(current)->getLastBitmapImageAtFrame(mEditor->currentFrame());
    if (source == nullptr) { return 0; }
    BitmapImage drawing = trimmedDrawing(source);
    if (drawing.image()->isNull() || !drawing.image()->save(symbolFolder() + "/" + name + ".png")) { return 0; }
    const QImage symbol = *drawing.image();

    QList<Layer*> touched;
    for (int i = 0; i < mEditor->object()->getLayerCount(); ++i)
    {
        Layer* layer = mEditor->object()->getLayer(i);
        if (layer->type() == Layer::BITMAP && !layer->locked()) { touched << layer; }
    }
    TimelineHistory::instance().begin(mEditor, touched);

    int count = 0;
    for (int i = 0; i < mEditor->object()->getLayerCount(); ++i)
    {
        Layer* layer = mEditor->object()->getLayer(i);
        if (layer->type() != Layer::BITMAP || layer->locked()) { continue; }
        QList<KeyFrame*> instances;
        layer->foreachKeyFrame([&](KeyFrame* key) {
            if (key->symbol() == name && key != source) { instances << key; }
        });
        for (KeyFrame* key : instances)
        {
            BitmapImage* image = static_cast<BitmapImage*>(key);
            image->loadFile();
            BitmapImage old = trimmedDrawing(image);
            if (old.image()->isNull()) { continue; }
            const QPointF center = QRectF(old.bounds()).center();
            BitmapImage stamp((center - QPointF(symbol.width(), symbol.height()) / 2).toPoint(), symbol);
            image->clear();
            image->paste(&stamp);
            mEditor->setModified(i, key->pos());
            ++count;
        }
    }
    TimelineHistory::instance().commit(mEditor);
    refreshLibrary();
    emit mEditor->framesModified();
    ui->scribbleArea->onLayerChanged();
    return count;
}
