#include "mainwindow.h"
#include "projectstorage.h"
#include "src/canvas/canvasview.h"
#include "src/elements/connectorElement/connectorelement.h"
#include "src/elements/masterBlockElement/masterblockelement.h"
#include "src/frames/bParamsDialog/data/helpdialog.h"
#include "src/frames/exportDialog/exportbinarydialog.h"
#include "src/frames/testingFrame/k1804testingwidget.h"
#include "src/themes/thememanager.h"
#include "updatemanager.h"
#include "version.h"
#include "ui_mainwindow.h"

#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QEnterEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QSettings>
#include <QMenu>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>

namespace editor {

namespace {

class DockCloseButton : public QToolButton {
public:
  explicit DockCloseButton(QWidget *parent = nullptr) : QToolButton(parent) {
    setObjectName(QStringLiteral("dockCloseBtn"));
    setFixedSize(20, 20);
    setIcon(QIcon(QStringLiteral(":/dock-close.svg")));
    setIconSize(QSize(12, 12));
    setAutoRaise(true);
    setCursor(Qt::ArrowCursor);
    setToolTip(QStringLiteral("Закрыть панель"));
  }

protected:
  void enterEvent(QEnterEvent *event) override {
    setIcon(QIcon(QStringLiteral(":/dock-close-hover.svg")));
    QToolButton::enterEvent(event);
  }

  void leaveEvent(QEvent *event) override {
    setIcon(QIcon(QStringLiteral(":/dock-close.svg")));
    QToolButton::leaveEvent(event);
  }
};

class DockCollapseButton : public QToolButton {
public:
  explicit DockCollapseButton(QDockWidget *dock, QWidget *parent = nullptr)
      : QToolButton(parent), dock_(dock) {
    setObjectName(QStringLiteral("dockCollapseBtn"));
    setFixedSize(20, 20);
    setIcon(QIcon(QStringLiteral(":/dock-collapse.svg")));
    setIconSize(QSize(12, 12));
    setAutoRaise(true);
    setCursor(Qt::ArrowCursor);
    setToolTip(QStringLiteral("Свернуть панель"));
    connect(this, &QToolButton::clicked, this, &DockCollapseButton::onToggle);
  }

private:
  void onToggle() {
    if (!dock_ || !dock_->widget())
      return;
    bool isCurrentlyVisible = dock_->widget()->isVisible();
    dock_->widget()->setVisible(!isCurrentlyVisible);
    if (isCurrentlyVisible) {
      setIcon(QIcon(QStringLiteral(":/dock-expand.svg")));
      setToolTip(QStringLiteral("Развернуть панель"));
    } else {
      setIcon(QIcon(QStringLiteral(":/dock-collapse.svg")));
      setToolTip(QStringLiteral("Свернуть панель"));
    }
  }
  QDockWidget *dock_;
};

} // anonymous namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow) {
  ui->setupUi(this);
  setWindowIcon(QIcon(QStringLiteral(":/app_icon.png")));

  // Полностью убираем статус-бар, чтобы внизу не было лишней высокой полосы
  setStatusBar(nullptr);

  // Центральный холст и переключатель режимов (Схема | Тестирование К1804)
  scene_ = new CanvasScene(this);
  pages_.append({QStringLiteral("Страница 1"), scene_});
  view_ = new CanvasView(scene_, this);
  tabWidget_ = new CanvasTabWidget(view_, this);
  testingWidget_ = new K1804TestingWidget(this);

  modeTabBar_ = new QWidget(this);
  modeTabBar_->setObjectName(QStringLiteral("modeTabBar"));
  modeTabBar_->setAttribute(Qt::WA_StyledBackground, true);
  modeTabBar_->setFixedHeight(30);
  auto *modeLayout = new QHBoxLayout(modeTabBar_);
  modeLayout->setContentsMargins(0, 0, 8, 0);
  modeLayout->setSpacing(0);

  btnModeSchema_ = new QPushButton(QStringLiteral("Схема"), modeTabBar_);
  btnModeSchema_->setObjectName(QStringLiteral("modeTabBtn"));
  btnModeSchema_->setFixedHeight(30);
  btnModeSchema_->setCursor(Qt::PointingHandCursor);

  btnModeTesting_ = new QPushButton(QStringLiteral("Тестирование К1804"), modeTabBar_);
  btnModeTesting_->setObjectName(QStringLiteral("modeTabBtn"));
  btnModeTesting_->setFixedHeight(30);
  btnModeTesting_->setCursor(Qt::PointingHandCursor);

  modeLayout->addWidget(btnModeSchema_);
  modeLayout->addWidget(btnModeTesting_);
  modeLayout->addStretch();

  centralStack_ = new QStackedWidget(this);
  centralStack_->addWidget(tabWidget_);
  centralStack_->addWidget(testingWidget_);

  ui->centralLayout->addWidget(modeTabBar_);
  ui->centralLayout->addWidget(centralStack_, 1);

  connect(btnModeSchema_, &QPushButton::clicked, this, [this]() {
    switchCentralMode(0);
  });
  connect(btnModeTesting_, &QPushButton::clicked, this, [this]() {
    switchCentralMode(1);
  });
  connect(testingWidget_, &K1804TestingWidget::exitToEditorRequested, this,
          [this]() { switchCentralMode(0); });
  connect(testingWidget_, &K1804TestingWidget::showBlockOnSchemaRequested, this,
          &MainWindow::navigateToBlockByAddress);

  switchCentralMode(0);
  syncTestingPages(false);

  // Док-панели с кастомными современными заголовками
  createDockWindows();

  // Сигналы и действия из ui
  setupUiConnections();
  connectScene(scene_);

  // Применение темы из внешнего QSS-файла (src/themes/light.qss)
  applyStrictMinimalistTheme();

  updateWindowTitle();

  // Инициализация менеджера обновлений и тихая проверка при старте
  updateManager_ = new UpdateManager(this);
  connect(updateManager_, &UpdateManager::updateAvailable, this,
          [this](const QString &version, const QUrl &assetUrl) {
            if (btnUpdate_) {
              btnUpdate_->setText(QStringLiteral("✨ Доступно обновление v%1").arg(version));
              btnUpdate_->setProperty("assetUrl", assetUrl);
              btnUpdate_->setProperty("latestVersion", version);
              btnUpdate_->setEnabled(true);
              btnUpdate_->setVisible(true);
              refreshUpdateButtonGeometry();
            }
            if (property("manualUpdateCheck").toBool()) {
              setProperty("manualUpdateCheck", false);
              auto res = QMessageBox::question(
                  this, QStringLiteral("Доступно обновление"),
                  QStringLiteral("Найдена новая версия DrawFlow v%1 (текущая: v%2).\n\n"
                                 "Скачать и установить обновление сейчас?")
                      .arg(version, APP_VERSION),
                  QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
              if (res == QMessageBox::Yes && updateManager_) {
                if (btnUpdate_) {
                  btnUpdate_->setEnabled(false);
                  btnUpdate_->setText(QStringLiteral("⏳ Скачивание обновления..."));
                  refreshUpdateButtonGeometry();
                }
                updateManager_->downloadAndInstallUpdate(assetUrl);
              }
            }
          });
  connect(updateManager_, &UpdateManager::downloadProgress, this,
          [this](qint64 received, qint64 total) {
            if (btnUpdate_ && total > 0) {
              int pct = static_cast<int>((received * 100) / total);
              btnUpdate_->setText(QStringLiteral("⏳ Скачивание... %1%").arg(pct));
              refreshUpdateButtonGeometry();
            }
          });
  connect(updateManager_, &UpdateManager::noUpdateAvailable, this, [this]() {
    setProperty("manualUpdateCheck", false);
    QMessageBox::information(this, QStringLiteral("Обновления"),
                             QStringLiteral("У вас установлена последняя версия DrawFlow (v%1).")
                                 .arg(APP_VERSION));
  });
  connect(updateManager_, &UpdateManager::errorOccurred, this,
          [this](const QString &err) {
            setProperty("manualUpdateCheck", false);
            if (btnUpdate_ && !btnUpdate_->isHidden()) {
              QString ver = btnUpdate_->property("latestVersion").toString();
              btnUpdate_->setEnabled(true);
              if (!ver.isEmpty()) {
                btnUpdate_->setText(QStringLiteral("✨ Доступно обновление v%1").arg(ver));
                refreshUpdateButtonGeometry();
              }
            }
            QMessageBox::warning(this, QStringLiteral("Ошибка обновления"), err);
          });
  connect(updateManager_, &UpdateManager::installationStarted, this, [this]() {
    QMessageBox::information(
        this, QStringLiteral("Обновление"),
        QStringLiteral("Загрузка завершена! Приложение будет закрыто и обновлено."));
    QCoreApplication::quit();
  });

#ifdef Q_OS_WIN
  // Запуск тихой проверки обновлений через 1 секунду после старта
  QTimer::singleShot(1000, this, [this]() {
    if (updateManager_) {
      updateManager_->checkForUpdates(true);
    }
  });
#endif
}

MainWindow::~MainWindow() { delete ui; }

void MainWindow::connectScene(CanvasScene *scene) {
  if (!scene)
    return;
  connect(scene, &CanvasScene::activeToolChanged, this,
          &MainWindow::onToolChanged);
  connect(scene, &CanvasScene::gridSizeChanged, this, [this](qreal size) {
    if (comboGridStep_) {
      int idx = comboGridStep_->findData(size);
      if (idx >= 0)
        comboGridStep_->setCurrentIndex(idx);
    }
  });

  if (auto stack = scene->undoStack()) {
    connect(stack, &QUndoStack::canUndoChanged, ui->actionUndo,
            &QAction::setEnabled);
    connect(stack, &QUndoStack::canRedoChanged, ui->actionRedo,
            &QAction::setEnabled);
    ui->actionUndo->setEnabled(stack->canUndo());
    ui->actionRedo->setEnabled(stack->canRedo());
  } else {
    ui->actionUndo->setEnabled(false);
    ui->actionRedo->setEnabled(false);
  }
}

void MainWindow::onPageChanged(int index) {
  if (index < 0 || index >= pages_.size() || index == activePageIndex_)
    return;

  if (scene_) {
    disconnect(scene_, nullptr, this, nullptr);
    if (scene_->undoStack()) {
      disconnect(scene_->undoStack(), nullptr, ui->actionUndo, nullptr);
      disconnect(scene_->undoStack(), nullptr, ui->actionRedo, nullptr);
    }
  }

  activePageIndex_ = index;
  scene_ = pages_[index].scene;

  view_->setCanvasScene(scene_);
  connectScene(scene_);

  if (elementsDock_)
    elementsDock_->setScene(scene_);
  if (libraryDock_)
    libraryDock_->setScene(scene_);
  if (propertyDock_)
    propertyDock_->setScene(scene_);

  if (ui->actionGrid)
    ui->actionGrid->setChecked(scene_->isGridVisible());
  if (ui->actionShowGrid)
    ui->actionShowGrid->setChecked(scene_->isGridVisible());
  if (ui->actionSnap)
    ui->actionSnap->setChecked(scene_->isSnapToGrid());
  if (ui->actionSnapToGrid)
    ui->actionSnapToGrid->setChecked(scene_->isSnapToGrid());
  if (comboGridStep_) {
    int idx = comboGridStep_->findData(scene_->gridSize());
    if (idx >= 0)
      comboGridStep_->setCurrentIndex(idx);
  }
  view_->update();
}

void MainWindow::onAddPage() {
  auto newScene = new CanvasScene(this);
  if (scene_) {
    newScene->setGridSize(scene_->gridSize());
    newScene->setGridVisible(scene_->isGridVisible());
    newScene->setSnapToGrid(scene_->isSnapToGrid());
    newScene->setPageFormat(scene_->pageFormat());
  }

  int pageNum = 1;
  auto hasName = [&](const QString &candidate) {
    for (const auto &p : pages_) {
      if (p.name == candidate)
        return true;
    }
    return false;
  };
  while (hasName(QStringLiteral("Страница %1").arg(pageNum))) {
    ++pageNum;
  }
  pages_.append({QStringLiteral("Страница %1").arg(pageNum), newScene});

  onPageChanged(pages_.size() - 1);
  QStringList names;
  names.reserve(pages_.size());
  for (const auto &p : pages_) {
    names.append(p.name);
  }
  if (tabWidget_) {
    tabWidget_->setPages(names, activePageIndex_);
  }
  syncTestingPages(false);
}

void MainWindow::onClosePage(int index) {
  if (pages_.size() <= 1 || index < 0 || index >= pages_.size())
    return;

  CanvasScene *targetScene = pages_[index].scene;
  if (targetScene && !targetScene->allElements().isEmpty()) {
    const auto res = QMessageBox::question(
        this, QStringLiteral("Удаление листа"),
        QStringLiteral("Удалить лист \"%1\" и все элементы на нём?")
            .arg(pages_[index].name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (res != QMessageBox::Yes)
      return;
  }

  const bool closingActive = (index == activePageIndex_);
  if (closingActive) {
    const int nextIndex = (index + 1 < pages_.size()) ? (index + 1) : (index - 1);
    onPageChanged(nextIndex);
  }

  if (index < activePageIndex_) {
    --activePageIndex_;
  }
  pages_.removeAt(index);

  QStringList names;
  names.reserve(pages_.size());
  for (const auto &p : pages_) {
    names.append(p.name);
  }
  if (tabWidget_) {
    tabWidget_->setPages(names, activePageIndex_);
  }

  syncTestingPages(centralStack_ && centralStack_->currentIndex() == 1);
  delete targetScene;
}

void MainWindow::syncTestingPages(bool activateReload) {
  if (!testingWidget_)
    return;
  QList<PageInfo> list;
  list.reserve(pages_.size());
  for (const auto &p : pages_) {
    list.append({p.name, p.scene});
  }
  testingWidget_->setPages(list, activePageIndex_);
  if (activateReload) {
    testingWidget_->activateAndSync(activePageIndex_);
  }
}

void MainWindow::switchCentralMode(int modeIndex) {
  if (!centralStack_)
    return;
  const int target = (modeIndex == 1) ? 1 : 0;
  centralStack_->setCurrentIndex(target);

  if (btnModeSchema_) {
    btnModeSchema_->setProperty("active", target == 0);
    ThemeManager::refreshWidgetStyle(btnModeSchema_);
  }
  if (btnModeTesting_) {
    btnModeTesting_->setProperty("active", target == 1);
    ThemeManager::refreshWidgetStyle(btnModeTesting_);
  }

  // Во вкладке тестирования отключаем глобальные горячие клавиши правки холста,
  // чтобы Ctrl+C/V/X/A, Del и Ctrl+Z/Y работали внутри терминала и таблицы.
  const bool editEnabled = (target == 0);
  ui->actionCut->setEnabled(editEnabled);
  ui->actionCopy->setEnabled(editEnabled);
  ui->actionPaste->setEnabled(editEnabled);
  ui->actionDuplicate->setEnabled(editEnabled);
  ui->actionDelete->setEnabled(editEnabled);
  ui->actionSelectAll->setEnabled(editEnabled);
  ui->actionZoomIn->setEnabled(editEnabled);
  ui->actionZoomOut->setEnabled(editEnabled);
  ui->actionZoomReset->setEnabled(editEnabled);
  ui->actionZoom100->setEnabled(editEnabled);
  if (editEnabled && scene_ && scene_->undoStack()) {
    ui->actionUndo->setEnabled(scene_->undoStack()->canUndo());
    ui->actionRedo->setEnabled(scene_->undoStack()->canRedo());
  } else {
    ui->actionUndo->setEnabled(false);
    ui->actionRedo->setEnabled(false);
  }

  if (target == 1) {
    if (!rightDocksSaved_) {
      elementsDockWasVisible_ = elementsDock_ ? !elementsDock_->isHidden() : false;
      propertyDockWasVisible_ = propertyDock_ ? !propertyDock_->isHidden() : false;
      rightDocksSaved_ = true;
    }
    if (elementsDock_)
      elementsDock_->hide();
    if (propertyDock_)
      propertyDock_->hide();
    if (testingWidget_) {
      syncTestingPages(true);
      testingWidget_->focusTerminal();
    }
  } else if (rightDocksSaved_) {
    if (elementsDock_)
      elementsDock_->setVisible(elementsDockWasVisible_);
    if (propertyDock_)
      propertyDock_->setVisible(propertyDockWasVisible_);
    rightDocksSaved_ = false;
  }
}

void MainWindow::navigateToBlockByAddress(int pageIndex, quint16 address) {
  switchCentralMode(0);
  if (pageIndex >= 0 && pageIndex < pages_.size()) {
    if (pageIndex != activePageIndex_) {
      onPageChanged(pageIndex);
      if (tabWidget_)
        tabWidget_->setActivePage(pageIndex);
    }
    if (scene_) {
      MasterBlockElement *targetBlock = nullptr;
      for (ShapeElement *el : scene_->allElements()) {
        if (auto *block = dynamic_cast<MasterBlockElement *>(el)) {
          if (block->address() == address) {
            targetBlock = block;
            break;
          }
        }
      }
      if (targetBlock) {
        scene_->clearSelection();
        targetBlock->setSelected(true);
        if (view_)
          view_->centerOn(targetBlock);
      }
    }
  }
}

void MainWindow::updateWindowTitle() {
  QString title = QStringLiteral("DrawFlow v%1 — %2").arg(APP_VERSION, projectName_);
  if (!currentFilePath_.isEmpty()) {
    title += QStringLiteral(" [%1]").arg(currentFilePath_);
  }
  setWindowTitle(title);
}

void MainWindow::applyStrictMinimalistTheme() {
  const bool dark = QSettings().value(QStringLiteral("appearance/theme"),
                                       QStringLiteral("light")).toString() == QStringLiteral("dark");
  ThemeManager::apply(this, dark ? Theme::Dark : Theme::Light);
}

void MainWindow::setupUiConnections() {
  auto *themeMenu = ui->menuView->addMenu(QStringLiteral("Тема"));
  themeMenu->setObjectName(QStringLiteral("themeMenu"));
  auto *themeGroup = new QActionGroup(this);
  themeGroup->setExclusive(true);
  auto *lightAction = themeMenu->addAction(QStringLiteral("Светлая"));
  auto *darkAction = themeMenu->addAction(QStringLiteral("Тёмная"));
  lightAction->setObjectName(QStringLiteral("actionThemeLight"));
  darkAction->setObjectName(QStringLiteral("actionThemeDark"));
  lightAction->setCheckable(true);
  darkAction->setCheckable(true);
  themeGroup->addAction(lightAction);
  themeGroup->addAction(darkAction);
  const bool dark = QSettings().value(QStringLiteral("appearance/theme"),
                                       QStringLiteral("light")).toString() == QStringLiteral("dark");
  (dark ? darkAction : lightAction)->setChecked(true);
  auto setTheme = [this](bool darkTheme) {
    QSettings().setValue(QStringLiteral("appearance/theme"),
                         darkTheme ? QStringLiteral("dark") : QStringLiteral("light"));
    ThemeManager::apply(this, darkTheme ? Theme::Dark : Theme::Light);
    for (const auto &page : pages_) {
      if (!page.scene) continue;
      for (QGraphicsItem *item : page.scene->items()) item->update();
      page.scene->update();
    }
  };
  connect(lightAction, &QAction::triggered, this, [setTheme] { setTheme(false); });
  connect(darkAction, &QAction::triggered, this, [setTheme] { setTheme(true); });

  ui->mainToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);

  // Файл
  connect(ui->actionNew, &QAction::triggered, this, &MainWindow::onNewProject);
  connect(ui->actionOpen, &QAction::triggered, this,
          &MainWindow::onOpenProject);
  connect(ui->actionSave, &QAction::triggered, this,
          &MainWindow::onSaveProject);
  connect(ui->actionSaveAs, &QAction::triggered, this,
          &MainWindow::onSaveProjectAs);

  QAction *actionExport =
      new QAction(QStringLiteral("Экспорт микрокоманд К1804 (*.bin)..."), this);
  actionExport->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
  ui->menuFile->insertAction(ui->actionExit, actionExport);
  ui->menuFile->insertSeparator(ui->actionExit);
  connect(actionExport, &QAction::triggered, this, &MainWindow::onExportBinary);

  connect(ui->actionExit, &QAction::triggered, this, &QWidget::close);

  // Страницы
  connect(tabWidget_, &CanvasTabWidget::pageAdded, this,
          &MainWindow::onAddPage);
  connect(tabWidget_, &CanvasTabWidget::pageChanged, this,
          &MainWindow::onPageChanged);
  connect(tabWidget_, &CanvasTabWidget::pageCloseRequested, this,
          &MainWindow::onClosePage);

  // Правка
  connect(ui->actionUndo, &QAction::triggered, this, [this]() {
    if (scene_ && scene_->undoStack())
      scene_->undoStack()->undo();
  });
  connect(ui->actionRedo, &QAction::triggered, this, [this]() {
    if (scene_ && scene_->undoStack())
      scene_->undoStack()->redo();
  });
  connect(ui->actionCut, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->cutSelection();
  });
  connect(ui->actionCopy, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->copySelection();
  });
  connect(ui->actionPaste, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->pasteClipboard();
  });
  connect(ui->actionDuplicate, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->duplicateSelection();
  });
  connect(ui->actionSelectAll, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->selectAllElements();
  });
  connect(ui->actionDelete, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->deleteSelectedElements();
  });

  // Выбор
  toolActionGroup_ = new QActionGroup(this);
  toolActionGroup_->setExclusive(true);
  toolActionGroup_->addAction(ui->actionSelect);
  ui->actionSelect->setChecked(true);
  connect(ui->actionSelect, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->setActiveTool(ElementType::None);
  });

  // Сетка и привязка
  ui->actionGrid->setChecked(scene_->isGridVisible());
  ui->actionShowGrid->setChecked(scene_->isGridVisible());
  connect(ui->actionGrid, &QAction::toggled, this, [this](bool v) {
    if (scene_)
      scene_->setGridVisible(v);
  });
  connect(ui->actionShowGrid, &QAction::toggled, ui->actionGrid,
          &QAction::setChecked);
  connect(ui->actionGrid, &QAction::toggled, ui->actionShowGrid,
          &QAction::setChecked);

  ui->actionSnap->setChecked(scene_->isSnapToGrid());
  ui->actionSnapToGrid->setChecked(scene_->isSnapToGrid());
  connect(ui->actionSnap, &QAction::toggled, this, [this](bool v) {
    if (scene_)
      scene_->setSnapToGrid(v);
  });
  connect(ui->actionSnapToGrid, &QAction::toggled, ui->actionSnap,
          &QAction::setChecked);
  connect(ui->actionSnap, &QAction::toggled, ui->actionSnapToGrid,
          &QAction::setChecked);

  // Выбор шага сетки в тулбаре прямо возле сетки
  comboGridStep_ = new QComboBox(ui->mainToolBar);
  comboGridStep_->setObjectName(QStringLiteral("comboGridStep"));
  comboGridStep_->setToolTip(QStringLiteral("Шаг сетки (px)"));
  comboGridStep_->addItem(QStringLiteral("10 px"), 10.0);
  comboGridStep_->addItem(QStringLiteral("20 px"), 20.0);
  comboGridStep_->addItem(QStringLiteral("50 px"), 50.0);
  comboGridStep_->setCurrentIndex(1); // 20 px по умолчанию
  connect(comboGridStep_, &QComboBox::currentIndexChanged, this,
          [this](int idx) {
            if (scene_ && comboGridStep_) {
              qreal step = comboGridStep_->itemData(idx).toDouble();
              scene_->setGridSize(step);
            }
          });
  ui->mainToolBar->insertWidget(ui->actionSnap, comboGridStep_);

  // Шаг сетки в меню
  connect(ui->actionGridStep10, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->setGridSize(10.0);
  });
  connect(ui->actionGridStep20, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->setGridSize(20.0);
  });
  connect(ui->actionGridStep50, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->setGridSize(50.0);
  });
  connect(ui->actionGridSettings, &QAction::triggered, this,
          &MainWindow::onGridSettings);

  // Формат листа
  connect(ui->actionPageA4Landscape, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->setPageFormat(PageFormat::A4Landscape);
  });
  connect(ui->actionPageA4Portrait, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->setPageFormat(PageFormat::A4Portrait);
  });
  connect(ui->actionPageInfinite, &QAction::triggered, this, [this]() {
    if (scene_)
      scene_->setPageFormat(PageFormat::Infinite);
  });

  // Масштаб
  connect(ui->actionZoomIn, &QAction::triggered, view_, &CanvasView::zoomIn);
  connect(ui->actionZoomOut, &QAction::triggered, view_, &CanvasView::zoomOut);
  connect(ui->actionZoomReset, &QAction::triggered, view_,
          &CanvasView::resetZoom);
  connect(ui->actionZoom100, &QAction::triggered, view_,
          &CanvasView::resetZoom);
  connect(view_, &CanvasView::zoomChanged, this, [this](double factor) {
    if (tabWidget_) {
      tabWidget_->setZoomText(QStringLiteral("%1%").arg(qRound(factor * 100)));
    }
  });

  // Диалоги
  auto *actionHelp = new QAction(QStringLiteral("Справочник микрокоманд К1804..."), this);
  actionHelp->setShortcut(QKeySequence(QStringLiteral("F1")));
  ui->menuHelp->insertAction(ui->actionAbout, actionHelp);
  ui->menuHelp->insertSeparator(ui->actionAbout);
  connect(actionHelp, &QAction::triggered, this, &MainWindow::onHelpContents);

  auto *actionUpdates = new QAction(QStringLiteral("Проверить обновления..."), this);
  ui->menuHelp->insertAction(ui->actionAbout, actionUpdates);
  connect(actionUpdates, &QAction::triggered, this, &MainWindow::onCheckUpdates);

  connect(ui->actionAbout, &QAction::triggered, this, &MainWindow::onAbout);

  // Кнопка обновления и версия приложения в правом углу меню.
  menuCornerWidget_ = new QWidget(ui->menubar);
  menuCornerWidget_->setStyleSheet(QStringLiteral("background: transparent;"));
  auto *cornerLayout = new QHBoxLayout(menuCornerWidget_);
  cornerLayout->setContentsMargins(0, 0, 0, 0);
  cornerLayout->setSpacing(0);

  btnUpdate_ = new QToolButton(menuCornerWidget_);
  btnUpdate_->setObjectName(QStringLiteral("btnUpdateAvailable"));
  btnUpdate_->setToolButtonStyle(Qt::ToolButtonTextOnly);
  btnUpdate_->setCursor(Qt::PointingHandCursor);
  btnUpdate_->setStyleSheet(QStringLiteral(
      "QToolButton#btnUpdateAvailable {"
      "  background-color: #4A6FA5; color: #F8FAFC; font-size: 11px; font-weight: 600;"
      "  border-radius: 9px; padding: 2px 10px; margin: 1px 4px;"
      "}"
      "QToolButton#btnUpdateAvailable:hover {"
      "  background-color: #3B5B8C;"
      "}"));
  connect(btnUpdate_, &QToolButton::clicked, this, [this]() {
    QUrl assetUrl = btnUpdate_->property("assetUrl").toUrl();
    if (!assetUrl.isValid()) return;

    auto res = QMessageBox::question(
        this, QStringLiteral("Обновление DrawFlow"),
        QStringLiteral("Скачать и установить последнюю версию?\n"
                       "Приложение будет автоматически перезапущено."),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (res == QMessageBox::Yes && updateManager_) {
      btnUpdate_->setEnabled(false);
      btnUpdate_->setText(QStringLiteral("⏳ Скачивание обновления..."));
      refreshUpdateButtonGeometry();
      updateManager_->downloadAndInstallUpdate(assetUrl);
    }
  });
  cornerLayout->addWidget(btnUpdate_);
  btnUpdate_->setVisible(false);

  auto *lblVersion = new QLabel(QStringLiteral("v%1").arg(APP_VERSION), menuCornerWidget_);
  lblVersion->setObjectName(QStringLiteral("lblAppVersion"));
  cornerLayout->addWidget(lblVersion);
  ui->menubar->setCornerWidget(menuCornerWidget_, Qt::TopRightCorner);
  refreshUpdateButtonGeometry();
}

void MainWindow::refreshUpdateButtonGeometry() {
  if (!btnUpdate_ || !menuCornerWidget_)
    return;
  btnUpdate_->adjustSize();
  if (menuCornerWidget_->layout()) {
    menuCornerWidget_->layout()->invalidate();
    menuCornerWidget_->layout()->activate();
  }
  menuCornerWidget_->adjustSize();
  menuCornerWidget_->updateGeometry();
  ui->menubar->setCornerWidget(menuCornerWidget_, Qt::TopRightCorner);
}

void MainWindow::onToolChanged(ElementType tool) {
  if (tool == ElementType::None && ui->actionSelect) {
    ui->actionSelect->setChecked(true);
  }
}

QWidget *MainWindow::createCustomDockTitleBar(const QString &title,
                                              QDockWidget *dock) {
  QWidget *titleBar = new QWidget(dock);
  titleBar->setObjectName(QStringLiteral("dockCustomTitleBar"));
  titleBar->setFixedHeight(26);

  QHBoxLayout *layout = new QHBoxLayout(titleBar);
  layout->setContentsMargins(8, 0, 4, 0);
  layout->setSpacing(2);

  QLabel *label = new QLabel(title, titleBar);
  label->setObjectName(QStringLiteral("dockTitleLabel"));
  layout->addWidget(label);
  layout->addStretch();

  // Кнопка сворачивания/разворачивания содержимого панели
  auto btnCollapse = new DockCollapseButton(dock, titleBar);
  layout->addWidget(btnCollapse);

  // Кнопка открепления (float)
  auto btnFloat = new QToolButton(titleBar);
  btnFloat->setObjectName(QStringLiteral("dockFloatBtn"));
  btnFloat->setFixedSize(20, 20);
  btnFloat->setIcon(QIcon(QStringLiteral(":/dock-float.svg")));
  btnFloat->setIconSize(QSize(12, 12));
  btnFloat->setAutoRaise(true);
  btnFloat->setToolTip(QStringLiteral("Открепить окно"));
  connect(btnFloat, &QToolButton::clicked, dock,
          [dock]() { dock->setFloating(!dock->isFloating()); });
  layout->addWidget(btnFloat);

  // Кнопка закрытия панели (аккуратный крестик, с яркой красной подсветкой при
  // наведении)
  auto btnClose = new DockCloseButton(titleBar);
  connect(btnClose, &QToolButton::clicked, dock, &QDockWidget::close);
  layout->addWidget(btnClose);

  return titleBar;
}

void MainWindow::createDockWindows() {
  setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
  setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
  setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);
  setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);

  // 1. Библиотека элементов (слева)
  libraryDock_ = new ElementsLibraryFrame(scene_, this);
  libraryDock_->setMinimumWidth(120); // минимальны емаксимальные размеры фрейма
  libraryDock_->setMaximumWidth(140);
  libraryDock_->setTitleBarWidget(
      createCustomDockTitleBar(QStringLiteral("Фигуры"), libraryDock_));
  addDockWidget(Qt::LeftDockWidgetArea, libraryDock_);

  // 2. Дерево объектов (справа сверху)
  elementsDock_ = new WindowElementsFrame(scene_, this);
  elementsDock_->setMinimumWidth(230);
  elementsDock_->setMaximumWidth(300);
  elementsDock_->setTitleBarWidget(createCustomDockTitleBar(
      QStringLiteral("Дерево объектов"), elementsDock_));
  addDockWidget(Qt::RightDockWidgetArea, elementsDock_);

  // 3. Свойства (справа снизу)
  propertyDock_ = new ElementPropertyFrame(scene_, this);
  propertyDock_->setMinimumWidth(230);
  propertyDock_->setMaximumWidth(300);
  propertyDock_->setTitleBarWidget(
      createCustomDockTitleBar(QStringLiteral("Свойства"), propertyDock_));
  addDockWidget(Qt::RightDockWidgetArea, propertyDock_);

  // Разделяем правую часть по вертикали на две аккуратные зоны
  splitDockWidget(elementsDock_, propertyDock_, Qt::Vertical);

  // Задаем комфортную ширину боковых панелей и высоту правой зоны по умолчанию
  resizeDocks({libraryDock_, elementsDock_, propertyDock_}, {125, 225, 225},
              Qt::Horizontal);
  resizeDocks({elementsDock_, propertyDock_}, {360, 540}, Qt::Vertical);

  // Подключение меню "Вид"
  ui->menuView->addSeparator();
  ui->menuView->addAction(libraryDock_->toggleViewAction());
  ui->menuView->addAction(elementsDock_->toggleViewAction());
  ui->menuView->addAction(propertyDock_->toggleViewAction());

  ui->menuView->addSeparator();
  auto *actionToggleTesting =
      new QAction(QStringLiteral("Тестирование К1804"), this);
  actionToggleTesting->setShortcut(QKeySequence(QStringLiteral("Ctrl+T")));
  connect(actionToggleTesting, &QAction::triggered, this, [this]() {
    const int next =
        (centralStack_ && centralStack_->currentIndex() == 1) ? 0 : 1;
    switchCentralMode(next);
  });
  ui->menuView->addAction(actionToggleTesting);
}

void MainWindow::onNewProject() {
  bool ok = false;
  QString name = QInputDialog::getText(
      this, QStringLiteral("Новый проект"), QStringLiteral("Имя схемы:"),
      QLineEdit::Normal, QStringLiteral("Схема 1"), &ok);
  if (ok && !name.trimmed().isEmpty()) {
    projectName_ = name.trimmed();
    currentFilePath_.clear();

    const auto oldPages = pages_;
    if (scene_) {
      disconnect(scene_, nullptr, this, nullptr);
      if (scene_->undoStack()) {
        disconnect(scene_->undoStack(), nullptr, ui->actionUndo, nullptr);
        disconnect(scene_->undoStack(), nullptr, ui->actionRedo, nullptr);
      }
    }
    pages_.resize(1);
    pages_[0].name = QStringLiteral("Страница 1");
    activePageIndex_ = 0;
    scene_ = pages_[0].scene;

    tabWidget_->setPages({pages_[0].name}, 0);
    view_->setCanvasScene(scene_);
    connectScene(scene_);
    if (elementsDock_) elementsDock_->setScene(scene_);
    if (libraryDock_) libraryDock_->setScene(scene_);
    if (propertyDock_) propertyDock_->setScene(scene_);
    scene_->clearAll();
    syncTestingPages(centralStack_ && centralStack_->currentIndex() == 1);
    for (int i = 1; i < oldPages.size(); ++i)
      delete oldPages[i].scene;

    updateWindowTitle();
  }
}

void MainWindow::onOpenProject() {
  QString fileName = QFileDialog::getOpenFileName(
      this, QStringLiteral("Открыть схему"), QString(),
      QStringLiteral("Схемы DrawFlow / XML (*.xml);;Все файлы (*.*)"));
  if (fileName.isEmpty()) {
    return;
  }

  QList<PageInfo> loadedPages;
  QString loadedProjectName;
  QString errorMsg;
  if (ProjectStorage::loadFromFile(fileName, loadedProjectName, loadedPages, &errorMsg, this)) {
    const auto oldPages = pages_;
    if (scene_) {
      disconnect(scene_, nullptr, this, nullptr);
      if (scene_->undoStack()) {
        disconnect(scene_->undoStack(), nullptr, ui->actionUndo, nullptr);
        disconnect(scene_->undoStack(), nullptr, ui->actionRedo, nullptr);
      }
    }
    pages_.clear();

    QStringList names;
    for (const auto &pi : loadedPages) {
      PageData pd;
      pd.name = pi.name;
      pd.scene = pi.scene;
      pages_.append(pd);
      names.append(pi.name);
    }
    projectName_ = loadedProjectName;
    currentFilePath_ = fileName;
    activePageIndex_ = 0;
    scene_ = pages_.isEmpty() ? nullptr : pages_[0].scene;

    tabWidget_->setPages(names, 0);
    if (scene_) {
      view_->setCanvasScene(scene_);
      connectScene(scene_);
      if (elementsDock_) elementsDock_->setScene(scene_);
      if (libraryDock_) libraryDock_->setScene(scene_);
      if (propertyDock_) propertyDock_->setScene(scene_);
    }
    syncTestingPages(centralStack_ && centralStack_->currentIndex() == 1);
    for (const auto &page : oldPages)
      delete page.scene;
    updateWindowTitle();
  } else {
    QMessageBox::critical(
        this, QStringLiteral("Ошибка открытия"),
        QStringLiteral("Не удалось открыть файл:\n%1").arg(errorMsg));
  }
}

void MainWindow::onSaveProject() {
  if (currentFilePath_.isEmpty()) {
    onSaveProjectAs();
    return;
  }

  QList<PageInfo> toSave;
  for (const auto &p : pages_) {
    toSave.append({p.name, p.scene});
  }

  QString errorMsg;
  if (ProjectStorage::saveToFile(currentFilePath_, projectName_, toSave,
                                 &errorMsg)) {
    updateWindowTitle();
  } else {
    QMessageBox::critical(
        this, QStringLiteral("Ошибка сохранения"),
        QStringLiteral("Не удалось сохранить файл:\n%1").arg(errorMsg));
  }
}

void MainWindow::onSaveProjectAs() {
  QString defaultName = currentFilePath_.isEmpty()
                            ? (projectName_ + QStringLiteral(".xml"))
                            : currentFilePath_;
  QString fileName = QFileDialog::getSaveFileName(
      this, QStringLiteral("Сохранить схему как"), defaultName,
      QStringLiteral("Схемы DrawFlow / XML (*.xml);;Все файлы (*.*)"));
  if (fileName.isEmpty()) {
    return;
  }

  QList<PageInfo> toSave;
  for (const auto &p : pages_) {
    toSave.append({p.name, p.scene});
  }

  QString errorMsg;
  if (ProjectStorage::saveToFile(fileName, projectName_, toSave, &errorMsg)) {
    currentFilePath_ = fileName;
    updateWindowTitle();
  } else {
    QMessageBox::critical(
        this, QStringLiteral("Ошибка сохранения"),
        QStringLiteral("Не удалось сохранить файл:\n%1").arg(errorMsg));
  }
}

void MainWindow::onExportBinary() {
  QList<PageInfo> exportPages;
  for (const auto &p : pages_) {
    exportPages.append({p.name, p.scene});
  }

  QString defaultDir = currentFilePath_.isEmpty()
                           ? QString()
                           : QFileInfo(currentFilePath_).absolutePath();
  ExportBinaryDialog dlg(exportPages, activePageIndex_, defaultDir, this);
  if (dlg.exec() != QDialog::Accepted) {
    return;
  }

  int targetIndex = dlg.selectedPageIndex();
  if (targetIndex < 0 || targetIndex >= pages_.size()) {
    return;
  }

  CanvasScene *targetScene = pages_[targetIndex].scene;
  QString fileName = dlg.selectedFilePath();

  int count = 0;
  QString errorMsg;
  if (ProjectStorage::exportK1804Binary(fileName, targetScene, &count, &errorMsg)) {
    QMessageBox::information(
        this, QStringLiteral("Экспорт завершен"),
        QStringLiteral("Файл данных сформирован. Обработано %1 блоков на странице \"%2\".")
            .arg(count)
            .arg(pages_[targetIndex].name));
  } else {
    QMessageBox::critical(
        this, QStringLiteral("Ошибка экспорта"),
        QStringLiteral("Не удалось экспортировать данные:\n%1").arg(errorMsg));
  }
}

void MainWindow::onGridSettings() {
  bool ok = false;
  int currentStep = static_cast<int>(scene_->gridSize());
  int newStep = QInputDialog::getInt(this, QStringLiteral("Шаг сетки"),
                                     QStringLiteral("Размер ячейки (px):"),
                                     currentStep, 5, 200, 5, &ok);
  if (ok) {
    scene_->setGridSize(newStep);
  }
}

void MainWindow::onHelpContents() {
  HelpDialog dlg(this);
  dlg.exec();
}

void MainWindow::onAbout() {
  QMessageBox::about(
      this, QStringLiteral("О программе"),
      QStringLiteral(
          "<h3>DrawFlow</h3>"
          "<p>Версия: <b>%1</b></p>"
          "<p>Минималистичная среда редактирования схем и диаграмм.</p>"
          "<p>Собрано с Qt <b>%2</b>.</p>")
          .arg(APP_VERSION)
          .arg(QT_VERSION_STR));
}

void MainWindow::onCheckUpdates() {
  if (updateManager_) {
    setProperty("manualUpdateCheck", true);
    updateManager_->checkForUpdates(false);
  }
}

} // namespace editor
