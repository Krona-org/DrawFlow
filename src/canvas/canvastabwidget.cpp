#include "canvastabwidget.h"
#include "canvasview.h"
#include "src/themes/thememanager.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace editor {

CanvasTabWidget::CanvasTabWidget(CanvasView *view, QWidget *parent)
    : QWidget(parent), view_(view) {
  auto mainLayout = new QVBoxLayout(this);
  mainLayout->setContentsMargins(0, 0, 0, 0);
  mainLayout->setSpacing(0);

  // Холст занимает всю доступную высоту и ширину
  mainLayout->addWidget(view_, 1);

  // Компактная нижняя полоса страниц фиксированной высоты 26px (как в draw.io)
  bottomBar_ = new QWidget(this);
  bottomBar_->setObjectName(QStringLiteral("canvasBottomBar"));
  bottomBar_->setAttribute(Qt::WA_StyledBackground, true);
  bottomBar_->setFixedHeight(26);

  auto barLayout = new QHBoxLayout(bottomBar_);
  barLayout->setContentsMargins(8, 2, 8, 2);
  barLayout->setSpacing(4);

  pagesLayout_ = new QHBoxLayout();
  pagesLayout_->setContentsMargins(0, 0, 0, 0);
  pagesLayout_->setSpacing(3);
  barLayout->addLayout(pagesLayout_);

  // Первая страница по умолчанию
  auto firstBtn = createPageButton(QStringLiteral("Страница 1"));
  pageButtons_.append(firstBtn);
  pagesLayout_->addWidget(firstBtn);

  // Кнопка добавления новой страницы "+"
  btnAddPage_ = new QPushButton(QStringLiteral("+"), bottomBar_);
  btnAddPage_->setObjectName(QStringLiteral("addPageBtn"));
  btnAddPage_->setFixedSize(20, 20);
  btnAddPage_->setToolTip(QStringLiteral("Добавить страницу"));
  connect(btnAddPage_, &QPushButton::clicked, this,
          &CanvasTabWidget::onAddPageClicked);
  barLayout->addWidget(btnAddPage_);

  barLayout->addStretch();

  // Индикатор масштаба справа
  zoomLabel_ = new QLabel(QStringLiteral("100%"), bottomBar_);
  zoomLabel_->setObjectName(QStringLiteral("zoomLabel"));
  barLayout->addWidget(zoomLabel_);

  mainLayout->addWidget(bottomBar_, 0);

  updatePageButtonsStyle();
}

void CanvasTabWidget::setZoomText(const QString &text) {
  if (zoomLabel_) {
    zoomLabel_->setText(text);
  }
}
void CanvasTabWidget::setPages(const QStringList &names, int activeIndex) {
  for (auto btn : pageButtons_) {
    pagesLayout_->removeWidget(btn);
    btn->deleteLater();
  }
  pageButtons_.clear();

  for (const QString &name : names) {
    auto btn = createPageButton(name);
    pageButtons_.append(btn);
    pagesLayout_->addWidget(btn);
  }

  currentPageIndex_ = qBound(0, activeIndex, pageButtons_.size() - 1);
  updatePageButtonsStyle();
}

void CanvasTabWidget::setActivePage(int index) {
  if (pageButtons_.isEmpty())
    return;
  const int bounded = qBound(0, index, pageButtons_.size() - 1);
  if (bounded == currentPageIndex_)
    return;
  currentPageIndex_ = bounded;
  updatePageButtonsStyle();
}

void CanvasTabWidget::onAddPageClicked() {
  int newIndex = pageButtons_.size() + 1;
  auto btn = createPageButton(QStringLiteral("Страница %1").arg(newIndex));
  pageButtons_.append(btn);
  pagesLayout_->addWidget(btn);

  currentPageIndex_ = pageButtons_.size() - 1;
  updatePageButtonsStyle();
  emit pageAdded();
  emit pageChanged(currentPageIndex_);
}

QPushButton *CanvasTabWidget::createPageButton(const QString &name) {
  auto *btn = new QPushButton(name, bottomBar_);
  btn->setObjectName(QStringLiteral("pageTabBtn"));
  btn->setFixedHeight(20);
  btn->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(btn, &QPushButton::clicked, this,
          &CanvasTabWidget::onPageButtonClicked);

  auto *btnLayout = new QHBoxLayout(btn);
  btnLayout->setContentsMargins(0, 0, 4, 0);
  btnLayout->setSpacing(0);
  btnLayout->addStretch(1);

  auto *closeBtn = new QToolButton(btn);
  closeBtn->setObjectName(QStringLiteral("pageCloseBtn"));
  closeBtn->setText(QStringLiteral("×"));
  closeBtn->setFixedSize(14, 14);
  closeBtn->setAutoRaise(true);
  closeBtn->setCursor(Qt::PointingHandCursor);
  closeBtn->setToolTip(QStringLiteral("Удалить лист"));
  btnLayout->addWidget(closeBtn);

  connect(closeBtn, &QToolButton::clicked, this, [this, btn]() {
    int idx = pageButtons_.indexOf(btn);
    if (idx >= 0 && pageButtons_.size() > 1) {
      emit pageCloseRequested(idx);
    }
  });

  connect(btn, &QWidget::customContextMenuRequested, this,
          [this, btn](const QPoint &pos) {
            int idx = pageButtons_.indexOf(btn);
            if (idx < 0)
              return;
            QMenu menu(btn);
            QAction *delAction = menu.addAction(QStringLiteral("Удалить лист"));
            delAction->setEnabled(pageButtons_.size() > 1);
            if (menu.exec(btn->mapToGlobal(pos)) == delAction) {
              emit pageCloseRequested(idx);
            }
          });

  return btn;
}

void CanvasTabWidget::onPageButtonClicked() {
  auto btn = qobject_cast<QPushButton *>(sender());
  if (!btn)
    return;
  int idx = pageButtons_.indexOf(btn);
  if (idx >= 0 && idx != currentPageIndex_) {
    currentPageIndex_ = idx;
    updatePageButtonsStyle();
    emit pageChanged(currentPageIndex_);
  }
}

void CanvasTabWidget::updatePageButtonsStyle() {
  const bool canClose = pageButtons_.size() > 1;
  for (int i = 0; i < pageButtons_.size(); ++i) {
    QPushButton *btn = pageButtons_[i];
    btn->setProperty("active", i == currentPageIndex_);
    btn->setProperty("hasClose", canClose);
    if (auto *closeBtn =
            btn->findChild<QToolButton *>(QStringLiteral("pageCloseBtn"))) {
      closeBtn->setVisible(canClose);
    }
    ThemeManager::refreshWidgetStyle(btn);
  }
}

} // namespace editor
