#pragma once

#include "src/core/projectstorage.h"
#include "src/simulator/k1804consoleengine.h"
#include "src/simulator/k1804simulator.h"

#include <QList>
#include <QPointer>
#include <QWidget>
#include <array>

class QComboBox;
class QLabel;
class QPushButton;
class QSplitter;
class QTableWidget;
class QTableWidgetItem;

namespace editor {

class CanvasScene;
class K1804TerminalWidget;

/**
 * @brief Виджет вкладки «Тестирование К1804»: выбор страницы/PZU, консоль и живой инспектор.
 */
class K1804TestingWidget : public QWidget {
    Q_OBJECT

public:
    explicit K1804TestingWidget(QWidget *parent = nullptr);

    void setPages(const QList<PageInfo> &pages, int preferredIndex);
    void activateAndSync(int preferredPageIndex);
    void focusTerminal();

    K1804Simulator *simulator() { return &simulator_; }
    K1804ConsoleEngine *consoleEngine() const { return consoleEngine_; }
    QTableWidget *registerTable() const { return regTable_; }
    QComboBox *pageCombo() const { return pageCombo_; }

signals:
    void exitToEditorRequested();
    void showBlockOnSchemaRequested(int pageIndex, quint16 address);

private slots:
    void onPageComboChanged(int index);
    void onReloadFromPage();
    void onOpenExternalFile();
    void onShowOnSchema();
    void onRegisterCellChanged(QTableWidgetItem *item);

private:
    struct TestingPageEntry {
        QString name;
        QPointer<CanvasScene> scene;
    };

    void setupUi();
    void refreshPageCombo(int preferredIndex);
    void loadSelectedPageRom(bool printBanner);
    void refreshInspector();
    void setSimulationButtonsEnabled(bool enabled);

    K1804Simulator simulator_;
    K1804ConsoleEngine *consoleEngine_ = nullptr;
    K1804TerminalWidget *terminal_ = nullptr;

    QList<TestingPageEntry> pages_;
    int currentPageIdx_ = -1;
    bool externalFileMode_ = false;
    QString externalFilePath_;
    bool bannerPrinted_ = false;
    bool updatingUi_ = false;

    QComboBox *pageCombo_ = nullptr;
    QPushButton *btnReloadPage_ = nullptr;
    QPushButton *btnOpenFile_ = nullptr;
    QPushButton *btnShowOnSchema_ = nullptr;

    QPushButton *btnReset_ = nullptr;
    QPushButton *btnStep_ = nullptr;
    QPushButton *btnRunAll_ = nullptr;
    QPushButton *btnListing_ = nullptr;
    QPushButton *btnDecode_ = nullptr;
    QPushButton *btnClear_ = nullptr;

    QLabel *lblStatus_ = nullptr;
    std::array<QLabel *, 6> flagBadges_{};
    std::array<QLabel *, 4> stackLabels_{};
    QTableWidget *regTable_ = nullptr;
};

} // namespace editor
