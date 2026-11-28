#include "k1804testingwidget.h"

#include "k1804terminalwidget.h"
#include "src/canvas/canvasscene.h"
#include "src/elements/masterBlockElement/masterblockelement.h"
#include "src/themes/thememanager.h"

#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolTip>
#include <QVBoxLayout>

namespace editor {

namespace {

QLabel *makeSectionTitle(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("testingSectionTitle"));
    label->setProperty("class", QStringLiteral("sectionTitle"));
    return label;
}

QLabel *makeBadge(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("flagBadge"));
    label->setAlignment(Qt::AlignCenter);
    label->setMinimumWidth(42);
    label->setProperty("active", false);
    return label;
}

QString valueTooltip(quint16 value) {
    return QStringLiteral("dec: %1\nhex: 0x%2")
        .arg(value)
        .arg(QString::number(value, 16).toUpper().rightJustified(4, QLatin1Char('0')));
}

bool parseRegisterValue(const QString &text, quint16 *value) {
    if (!value)
        return false;

    const QString input = text.trimmed();
    if (input.isEmpty())
        return false;

    bool ok = false;
    int base = 8;
    QString digits = input;
    if (digits.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
        base = 16;
        digits.remove(0, 2);
    } else if (digits.startsWith(QStringLiteral("0o"), Qt::CaseInsensitive)) {
        digits.remove(0, 2);
    } else if (digits.startsWith(QLatin1Char('#'))) {
        base = 16;
        digits.remove(0, 1);
    }

    const uint parsed = digits.toUInt(&ok, base);
    if (!ok || parsed > 0xffffu)
        return false;

    *value = static_cast<quint16>(parsed);
    return true;
}

} // namespace

K1804TestingWidget::K1804TestingWidget(QWidget *parent) : QWidget(parent) {
    consoleEngine_ = new K1804ConsoleEngine(&simulator_, this);
    setupUi();

    connect(pageCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &K1804TestingWidget::onPageComboChanged);
    connect(btnReloadPage_, &QPushButton::clicked, this,
            &K1804TestingWidget::onReloadFromPage);
    connect(btnOpenFile_, &QPushButton::clicked, this,
            &K1804TestingWidget::onOpenExternalFile);
    connect(btnShowOnSchema_, &QPushButton::clicked, this,
            &K1804TestingWidget::onShowOnSchema);
    connect(regTable_, &QTableWidget::itemChanged, this,
            &K1804TestingWidget::onRegisterCellChanged);

    connect(terminal_, &K1804TerminalWidget::commandSubmitted, consoleEngine_,
            &K1804ConsoleEngine::processInputLine);
    connect(consoleEngine_, &K1804ConsoleEngine::outputAppended, terminal_,
            &K1804TerminalWidget::appendOutput);
    connect(consoleEngine_, &K1804ConsoleEngine::clearRequested, terminal_,
            &K1804TerminalWidget::clearTerminal);
    connect(consoleEngine_, &K1804ConsoleEngine::promptChanged, terminal_,
            &K1804TerminalWidget::setPrompt);
    connect(consoleEngine_, &K1804ConsoleEngine::stateChanged, this,
            &K1804TestingWidget::refreshInspector);
    connect(consoleEngine_, &K1804ConsoleEngine::romLoaded, this,
            &K1804TestingWidget::refreshInspector);
    connect(consoleEngine_, &K1804ConsoleEngine::exitRequested, this,
            &K1804TestingWidget::exitToEditorRequested);

    terminal_->setPrompt(consoleEngine_->currentPrompt());
    refreshInspector();
}

void K1804TestingWidget::setupUi() {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *topBar = new QWidget(this);
    topBar->setObjectName(QStringLiteral("testingTopBar"));
    auto *topLayout = new QVBoxLayout(topBar);
    topLayout->setContentsMargins(8, 6, 8, 6);
    topLayout->setSpacing(4);

    auto *pageRow = new QHBoxLayout;
    pageRow->setSpacing(6);
    pageRow->addWidget(new QLabel(QStringLiteral("Страница:"), topBar));
    pageCombo_ = new QComboBox(topBar);
    pageCombo_->setMinimumWidth(180);
    pageRow->addWidget(pageCombo_, 1);
    btnReloadPage_ = new QPushButton(QStringLiteral("Обновить"), topBar);
    btnOpenFile_ = new QPushButton(QStringLiteral("Открыть .PZU/.BIN"), topBar);
    btnShowOnSchema_ = new QPushButton(QStringLiteral("Показать на схеме"), topBar);
    pageRow->addWidget(btnReloadPage_);
    pageRow->addWidget(btnOpenFile_);
    pageRow->addWidget(btnShowOnSchema_);
    topLayout->addLayout(pageRow);

    auto *actionRow = new QHBoxLayout;
    actionRow->setSpacing(6);
    btnReset_ = new QPushButton(QStringLiteral("Сброс (r)"), topBar);
    btnStep_ = new QPushButton(QStringLiteral("Такт (p)"), topBar);
    btnStep_->setObjectName(QStringLiteral("primaryBtn"));
    btnRunAll_ = new QPushButton(QStringLiteral("Выполнить всё (all)"), topBar);
    btnListing_ = new QPushButton(QStringLiteral("Листинг (l)"), topBar);
    btnDecode_ = new QPushButton(QStringLiteral("Разбор (decode)"), topBar);
    btnClear_ = new QPushButton(QStringLiteral("Очистить"), topBar);
    const QList<QPushButton *> actions = {btnReset_, btnStep_, btnRunAll_,
                                           btnListing_, btnDecode_, btnClear_};
    for (auto *button : actions)
        actionRow->addWidget(button);
    actionRow->addStretch(1);
    topLayout->addLayout(actionRow);
    root->addWidget(topBar);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);

    terminal_ = new K1804TerminalWidget(splitter);
    terminal_->setObjectName(QStringLiteral("k1804Terminal"));
    terminal_->setMinimumWidth(340);
    splitter->addWidget(terminal_);

    auto *inspector = new QWidget(splitter);
    inspector->setObjectName(QStringLiteral("testingInspector"));
    inspector->setMinimumWidth(480);

    auto *scrollArea = new QScrollArea(inspector);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *inspectorContent = new QWidget;
    inspectorContent->setObjectName(QStringLiteral("testingInspectorContent"));
    auto *inspectorLayout = new QVBoxLayout(inspectorContent);
    inspectorLayout->setContentsMargins(12, 10, 12, 10);
    inspectorLayout->setSpacing(8);

    // Строка 1: Статус (CMK / Такт / ПЗУ)
    lblStatus_ = new QLabel(inspectorContent);
    lblStatus_->setObjectName(QStringLiteral("testingStatusLabel"));
    lblStatus_->setWordWrap(false);
    inspectorLayout->addWidget(lblStatus_);

    // Строка 2: 6 компактных чипов флагов
    auto *flagsRow = new QHBoxLayout;
    flagsRow->setSpacing(5);
    flagsRow->addWidget(makeSectionTitle(QStringLiteral("Флаги:"), inspectorContent));
    for (int i = 0; i < static_cast<int>(flagBadges_.size()); ++i) {
        flagBadges_[i] = makeBadge(QString(), inspectorContent);
        flagBadges_[i]->setMinimumWidth(52);
        flagsRow->addWidget(flagBadges_[i]);
    }
    flagsRow->addStretch(1);
    inspectorLayout->addLayout(flagsRow);

    // Строка 3: Стек ST0..ST3 в один горизонтальный ряд
    auto *stackRow = new QHBoxLayout;
    stackRow->setSpacing(6);
    stackRow->addWidget(makeSectionTitle(QStringLiteral("Стек:"), inspectorContent));
    for (int i = 0; i < static_cast<int>(stackLabels_.size()); ++i) {
        stackLabels_[i] = new QLabel(inspectorContent);
        stackLabels_[i]->setObjectName(QStringLiteral("stackCell"));
        stackLabels_[i]->setAlignment(Qt::AlignCenter);
        stackLabels_[i]->setMinimumWidth(76);
        stackLabels_[i]->setProperty("changed", false);
        stackRow->addWidget(stackLabels_[i]);
    }
    stackRow->addStretch(1);
    inspectorLayout->addLayout(stackRow);

    // Строка 4: Заголовок и подсказка таблицы регистров
    auto *regHeaderRow = new QHBoxLayout;
    regHeaderRow->setSpacing(4);
    regHeaderRow->addWidget(makeSectionTitle(QStringLiteral("Регистры (oct)"), inspectorContent));
    regHeaderRow->addStretch(1);
    auto *hintLabel = new QLabel(QStringLiteral("клик для правки"), inspectorContent);
    hintLabel->setObjectName(QStringLiteral("testingHintLabel"));
    regHeaderRow->addWidget(hintLabel);
    inspectorLayout->addLayout(regHeaderRow);

    // Строка 5: Сетка 6x8 всех 45 регистров (12 колонок x 8 строк, без скроллбаров)
    constexpr int kRegCols = 6;
    constexpr int kRegRows = 8;
    constexpr int kRowHeight = 26;

    regTable_ = new QTableWidget(kRegRows, kRegCols * 2, inspectorContent);
    regTable_->setObjectName(QStringLiteral("registerTable"));
    regTable_->horizontalHeader()->setVisible(false);
    regTable_->verticalHeader()->setVisible(false);
    regTable_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    regTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    regTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    regTable_->setSelectionBehavior(QAbstractItemView::SelectItems);
    regTable_->setEditTriggers(QAbstractItemView::DoubleClicked |
                               QAbstractItemView::EditKeyPressed |
                               QAbstractItemView::SelectedClicked);
    regTable_->verticalHeader()->setDefaultSectionSize(kRowHeight);
    regTable_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    for (int pair = 0; pair < kRegCols; ++pair) {
        regTable_->horizontalHeader()->setSectionResizeMode(pair * 2, QHeaderView::Fixed);
        regTable_->setColumnWidth(pair * 2, 46);
        regTable_->horizontalHeader()->setSectionResizeMode(pair * 2 + 1, QHeaderView::Stretch);
    }
    regTable_->setFixedHeight(kRegRows * kRowHeight + 2);
    inspectorLayout->addWidget(regTable_);
    inspectorLayout->addStretch(1);

    scrollArea->setWidget(inspectorContent);
    auto *inspectorOuterLayout = new QVBoxLayout(inspector);
    inspectorOuterLayout->setContentsMargins(0, 0, 0, 0);
    inspectorOuterLayout->addWidget(scrollArea);
    splitter->addWidget(inspector);

    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    root->addWidget(splitter, 1);

    auto *bottomBar = new QWidget(this);
    bottomBar->setObjectName(QStringLiteral("canvasBottomBar"));
    bottomBar->setAttribute(Qt::WA_StyledBackground, true);
    bottomBar->setFixedHeight(26);
    auto *bottomLayout = new QHBoxLayout(bottomBar);
    bottomLayout->setContentsMargins(8, 2, 8, 2);
    bottomLayout->addStretch(1);
    auto *rightLabel = new QLabel(QStringLiteral("К1804 • 1804.EXE"), bottomBar);
    rightLabel->setObjectName(QStringLiteral("zoomLabel"));
    bottomLayout->addWidget(rightLabel);
    root->addWidget(bottomBar, 0);

    connect(btnReset_, &QPushButton::clicked, this, [this] {
        consoleEngine_->executeUiCommand(QStringLiteral("r"));
    });
    connect(btnStep_, &QPushButton::clicked, this, [this] {
        consoleEngine_->executeUiCommand(QStringLiteral("p"));
    });
    connect(btnRunAll_, &QPushButton::clicked, this, [this] {
        consoleEngine_->executeUiCommand(QStringLiteral("all"));
    });
    connect(btnListing_, &QPushButton::clicked, this, [this] {
        consoleEngine_->executeUiCommand(QStringLiteral("l"));
    });
    connect(btnDecode_, &QPushButton::clicked, this, [this] {
        consoleEngine_->executeUiCommand(QStringLiteral("decode"));
    });
    connect(btnClear_, &QPushButton::clicked, this, [this] {
        consoleEngine_->executeUiCommand(QStringLiteral("cls"));
    });
}

void K1804TestingWidget::setPages(const QList<PageInfo> &pages, int preferredIndex) {
    pages_.clear();
    for (const auto &page : pages)
        pages_.append({page.name, page.scene});
    refreshPageCombo(preferredIndex);
}

void K1804TestingWidget::refreshPageCombo(int preferredIndex) {
    const QSignalBlocker blocker(pageCombo_);
    pageCombo_->clear();
    for (const auto &page : pages_) {
        int blockCount = 0;
        if (page.scene) {
            for (const ShapeElement *el : page.scene->allElements()) {
                if (dynamic_cast<const MasterBlockElement *>(el))
                    ++blockCount;
            }
        }
        pageCombo_->addItem(QStringLiteral("%1 (%2 бл.)").arg(page.name).arg(blockCount));
    }

    if (pages_.isEmpty()) {
        currentPageIdx_ = -1;
        pageCombo_->setEnabled(false);
        btnReloadPage_->setEnabled(false);
        btnShowOnSchema_->setEnabled(false);
        return;
    }

    const int lastPageIndex = static_cast<int>(pages_.size()) - 1;
    currentPageIdx_ = qBound(0, preferredIndex, lastPageIndex);
    pageCombo_->setCurrentIndex(currentPageIdx_);
    pageCombo_->setEnabled(true);
    btnReloadPage_->setEnabled(true);
    btnShowOnSchema_->setEnabled(true);
}

void K1804TestingWidget::activateAndSync(int preferredPageIndex) {
    if (!pages_.isEmpty()) {
        const int lastPageIndex = static_cast<int>(pages_.size()) - 1;
        const int targetIndex = externalFileMode_
                                    ? qBound(0, currentPageIdx_, lastPageIndex)
                                    : qBound(0, preferredPageIndex, lastPageIndex);
        refreshPageCombo(targetIndex);
        if (!externalFileMode_) {
            loadSelectedPageRom(!bannerPrinted_);
        }
    }
    focusTerminal();
}

void K1804TestingWidget::focusTerminal() {
    if (terminal_)
        terminal_->setFocus(Qt::OtherFocusReason);
}

void K1804TestingWidget::onPageComboChanged(int index) {
    if (index < 0 || index >= pages_.size())
        return;
    currentPageIdx_ = index;
    externalFileMode_ = false;
    externalFilePath_.clear();
    loadSelectedPageRom(!bannerPrinted_);
}

void K1804TestingWidget::loadSelectedPageRom(bool printBanner) {
    if (currentPageIdx_ < 0 || currentPageIdx_ >= pages_.size() || !pages_[currentPageIdx_].scene) {
        simulator_.clearRom();
        setSimulationButtonsEnabled(false);
        refreshInspector();
        return;
    }

    QString error;
    const auto &page = pages_[currentPageIdx_];
    if (!simulator_.loadFromScene(page.scene, page.name, &error)) {
        simulator_.clearRom();
        consoleEngine_->syncBoundsFromRom();
        setSimulationButtonsEnabled(false);
        if (printBanner && !bannerPrinted_) {
            consoleEngine_->printBannerAndStatus();
            bannerPrinted_ = true;
        }
        terminal_->appendOutput(QStringLiteral("[-] Ошибка загрузки \"%1\": %2\n").arg(page.name, error),
                                OutputKind::Error);
        terminal_->setPrompt(consoleEngine_->currentPrompt());
        refreshInspector();
        return;
    }

    consoleEngine_->syncBoundsFromRom();
    setSimulationButtonsEnabled(true);
    if (printBanner && !bannerPrinted_) {
        consoleEngine_->printBannerAndStatus();
        bannerPrinted_ = true;
    } else {
        terminal_->appendOutput(
            QStringLiteral("[+] Загружена страница \"%1\": микрокоманд %2, CMK=%3\n")
                .arg(page.name)
                .arg(simulator_.rom().size())
                .arg(K1804Simulator::formatOct(simulator_.pc(), 1)),
            OutputKind::Success);
    }
    terminal_->setPrompt(consoleEngine_->currentPrompt());
    refreshInspector();
}

void K1804TestingWidget::onReloadFromPage() {
    externalFileMode_ = false;
    externalFilePath_.clear();
    loadSelectedPageRom(!bannerPrinted_);
}

void K1804TestingWidget::onOpenExternalFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Открыть ПЗУ"), QString(),
        QStringLiteral("ПЗУ К1804 (*.pzu *.bin);;Все файлы (*.*)"));
    if (path.isEmpty())
        return;

    QString error;
    if (!simulator_.loadFromFile(path, &error)) {
        terminal_->appendOutput(QStringLiteral("[-] Ошибка открытия файла \"%1\": %2\n").arg(path, error),
                                OutputKind::Error);
        QMessageBox::critical(this, QStringLiteral("Ошибка открытия ПЗУ"), error);
        return;
    }

    externalFileMode_ = true;
    externalFilePath_ = path;
    consoleEngine_->syncBoundsFromRom();
    setSimulationButtonsEnabled(true);
    if (!bannerPrinted_) {
        consoleEngine_->printBannerAndStatus();
        bannerPrinted_ = true;
    } else {
        terminal_->appendOutput(
            QStringLiteral("[+] Загружен файл \"%1\": микрокоманд %2, CMK=%3\n")
                .arg(path)
                .arg(simulator_.rom().size())
                .arg(K1804Simulator::formatOct(simulator_.pc(), 1)),
            OutputKind::Success);
    }
    terminal_->setPrompt(consoleEngine_->currentPrompt());
    refreshInspector();
}

void K1804TestingWidget::onShowOnSchema() {
    if (currentPageIdx_ < 0 || currentPageIdx_ >= pages_.size())
        return;
    emit showBlockOnSchemaRequested(currentPageIdx_, simulator_.pc());
}

void K1804TestingWidget::setSimulationButtonsEnabled(bool enabled) {
    btnReset_->setEnabled(enabled);
    btnStep_->setEnabled(enabled);
    btnRunAll_->setEnabled(enabled);
    btnListing_->setEnabled(enabled);
    btnDecode_->setEnabled(enabled);
}

void K1804TestingWidget::refreshInspector() {
    if (!lblStatus_ || !regTable_)
        return;

    const K1804CpuState &state = simulator_.state();
    lblStatus_->setText(
        QStringLiteral("CMK: %1 | Такт: %2 | ПЗУ: %3")
            .arg(K1804Simulator::formatOct(state.pc, 1))
            .arg(state.tick)
            .arg(simulator_.hasRom()
                     ? QStringLiteral("%1 стр.").arg(simulator_.rom().size())
                     : QStringLiteral("не загружено")));

    const QStringList flagNames = {QStringLiteral("Z"), QStringLiteral("F15"),
                                   QStringLiteral("C16"), QStringLiteral("OVR"),
                                   QStringLiteral("C0"), QStringLiteral("TST")};
    const std::array<quint16, 6> flagValues = {state.z, state.f15, state.c16,
                                                state.ovr, state.c0, state.tst};
    for (int i = 0; i < static_cast<int>(flagBadges_.size()); ++i) {
        flagBadges_[i]->setText(QStringLiteral("%1=%2").arg(flagNames[i]).arg(flagValues[i]));
        flagBadges_[i]->setProperty("active", flagValues[i] != 0);
        flagBadges_[i]->setToolTip(QStringLiteral("%1 = %2").arg(flagNames[i]).arg(flagValues[i]));
        ThemeManager::refreshWidgetStyle(flagBadges_[i]);
    }

    const auto &changed = simulator_.changedRegisters();
    for (int i = 0; i < static_cast<int>(stackLabels_.size()); ++i) {
        stackLabels_[i]->setText(
            QStringLiteral("ST%1: %2").arg(i).arg(K1804Simulator::formatOct(state.stack[i], 1)));
        stackLabels_[i]->setToolTip(valueTooltip(state.stack[i]));
        stackLabels_[i]->setProperty(
            "changed", changed.contains(QStringLiteral("ST%1").arg(i)));
        ThemeManager::refreshWidgetStyle(stackLabels_[i]);
    }

    updatingUi_ = true;
    constexpr int kRegCols = 6;
    constexpr int kRegRows = 8;
    const QVector<K1804RegisterInfo> registers = simulator_.allRegisters();
    if (regTable_->rowCount() != kRegRows)
        regTable_->setRowCount(kRegRows);
    if (regTable_->columnCount() != kRegCols * 2)
        regTable_->setColumnCount(kRegCols * 2);

    const QBrush nameNormalBg(QColor(148, 163, 184, 34));
    const QBrush nameChangedBg(QColor(59, 130, 246, 55));
    const QBrush valChangedBg(QColor(59, 130, 246, 48));
    const QBrush emptyBg(QColor(148, 163, 184, 18));

    const int totalCells = kRegRows * kRegCols;
    for (int idx = 0; idx < totalCells; ++idx) {
        const int row = idx / kRegCols;
        const int nameCol = (idx % kRegCols) * 2;
        const int valCol = nameCol + 1;

        auto *nameItem = regTable_->item(row, nameCol);
        if (!nameItem) {
            nameItem = new QTableWidgetItem;
            regTable_->setItem(row, nameCol, nameItem);
        }
        auto *valueItem = regTable_->item(row, valCol);
        if (!valueItem) {
            valueItem = new QTableWidgetItem;
            regTable_->setItem(row, valCol, valueItem);
        }

        if (idx < registers.size()) {
            const auto &reg = registers[idx];
            nameItem->setFlags(Qt::ItemIsEnabled);
            nameItem->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            nameItem->setText(reg.name);
            nameItem->setData(Qt::UserRole, reg.key);
            QFont nameFont = nameItem->font();
            nameFont.setBold(reg.changed);
            nameItem->setFont(nameFont);
            nameItem->setBackground(reg.changed ? nameChangedBg : nameNormalBg);

            valueItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
            valueItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            valueItem->setText(K1804Simulator::formatOct(reg.value, 1));
            valueItem->setToolTip(valueTooltip(reg.value));
            valueItem->setData(Qt::UserRole, reg.key);
            valueItem->setData(Qt::UserRole + 1, reg.value);
            QFont valFont = valueItem->font();
            valFont.setBold(reg.changed);
            valueItem->setFont(valFont);
            valueItem->setBackground(reg.changed ? valChangedBg : QBrush());
        } else {
            nameItem->setFlags(Qt::NoItemFlags);
            nameItem->setText(QString());
            nameItem->setData(Qt::UserRole, QVariant());
            nameItem->setBackground(emptyBg);

            valueItem->setFlags(Qt::NoItemFlags);
            valueItem->setText(QString());
            valueItem->setToolTip(QString());
            valueItem->setData(Qt::UserRole, QVariant());
            valueItem->setData(Qt::UserRole + 1, QVariant());
            valueItem->setBackground(emptyBg);
        }
    }
    updatingUi_ = false;
}

void K1804TestingWidget::onRegisterCellChanged(QTableWidgetItem *item) {
    if (updatingUi_ || !item || (item->column() % 2) != 1)
        return;

    const QString key = item->data(Qt::UserRole).toString();
    if (key.isEmpty())
        return;

    const quint16 oldValue = static_cast<quint16>(item->data(Qt::UserRole + 1).toUInt());
    quint16 value = 0;
    if (!parseRegisterValue(item->text(), &value)) {
        updatingUi_ = true;
        item->setText(K1804Simulator::formatOct(oldValue, 1));
        updatingUi_ = false;
        terminal_->appendOutput(QStringLiteral("[-] Некорректное восьмеричное значение регистра\n"),
                                OutputKind::Warning);
        return;
    }

    if (!simulator_.setRegister(key, value)) {
        updatingUi_ = true;
        item->setText(K1804Simulator::formatOct(oldValue, 1));
        updatingUi_ = false;
        return;
    }

    terminal_->appendOutput(
        QStringLiteral("[+] %1 = %2 (изменено в таблице)\n")
            .arg(key.toUpper(), K1804Simulator::formatOct(value, 1)),
        OutputKind::Success);
    terminal_->setPrompt(consoleEngine_->currentPrompt());
    refreshInspector();
}

} // namespace editor
