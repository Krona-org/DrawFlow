#pragma once

#include "src/canvas/canvastabwidget.h"
#include "src/frames/ePropertyFrame/data/elementpropertyframe.h"
#include "src/frames/eLibraryFrame/data/elementslibraryframe.h"
#include "src/frames/wElementsFrame/data/windowelementsframe.h"

#include <QList>
#include <QMainWindow>

class QActionGroup;
class QComboBox;
class QPushButton;
class QStackedWidget;
class QToolButton;

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

namespace editor {

class K1804TestingWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void onNewProject();
    void onOpenProject();
    void onSaveProject();
    void onSaveProjectAs();
    void onExportBinary();
    void onGridSettings();
    void onHelpContents();
    void onAbout();
    void onCheckUpdates();
    void onToolChanged(ElementType tool);

    void onPageChanged(int index);
    void onAddPage();
    void onClosePage(int index);
    void switchCentralMode(int modeIndex);
    void navigateToBlockByAddress(int pageIndex, quint16 address);

private:
    void setupUiConnections();
    void createDockWindows();
    QWidget* createCustomDockTitleBar(const QString &title, QDockWidget *dock);
    void applyStrictMinimalistTheme();
    void updateWindowTitle();
    void refreshUpdateButtonGeometry();
    void syncTestingPages(bool activateReload = false);

    void connectScene(CanvasScene *scene);

    Ui::MainWindow *ui = nullptr;

    QString projectName_{QStringLiteral("Схема 1")};
    QString currentFilePath_;

    struct PageData {
        QString name;
        CanvasScene *scene = nullptr;
    };
    QList<PageData> pages_;
    int activePageIndex_ = 0;

    CanvasScene *scene_ = nullptr;
    CanvasView *view_ = nullptr;
    CanvasTabWidget *tabWidget_ = nullptr;

    QWidget *modeTabBar_ = nullptr;
    QPushButton *btnModeSchema_ = nullptr;
    QPushButton *btnModeTesting_ = nullptr;
    QStackedWidget *centralStack_ = nullptr;
    K1804TestingWidget *testingWidget_ = nullptr;

    ElementsLibraryFrame *libraryDock_ = nullptr;
    WindowElementsFrame *elementsDock_ = nullptr;
    ElementPropertyFrame *propertyDock_ = nullptr;
    bool rightDocksSaved_ = false;
    bool elementsDockWasVisible_ = true;
    bool propertyDockWasVisible_ = true;

    QActionGroup *toolActionGroup_ = nullptr;
    QComboBox *comboGridStep_ = nullptr;
    QToolButton *btnUpdate_ = nullptr;
    QWidget *menuCornerWidget_ = nullptr;
    class UpdateManager *updateManager_ = nullptr;
};

} // namespace editor
