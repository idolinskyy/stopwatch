#include "mini_board_window.hpp"

#include <QApplication>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QScreen>
#include <QVBoxLayout>

namespace sw::gui {

MiniBoardWindow::MiniBoardWindow(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) {
  setWindowTitle(QStringLiteral("StopWatch — Міні-табло"));
  setAttribute(Qt::WA_TranslucentBackground, false);
  setMinimumSize(310, 124);
  resize(370, 144);

  setStyleSheet(QStringLiteral(R"(
    QWidget {
      background-color: #090D12;
      color: #E2E8F0;
      font-family: "Fira Code", "Ubuntu Sans", sans-serif;
    }
    QPushButton {
      background-color: #16202C;
      color: #D8E4F0;
      border: 1px solid #2A3A4E;
      border-radius: 5px;
      padding: 3px 10px;
      font-size: 11px;
      font-weight: bold;
    }
    QPushButton:hover {
      background-color: #223246;
      border-color: #00E5FF;
    }
  )"));

  auto *root_layout = new QVBoxLayout(this);
  root_layout->setContentsMargins(6, 6, 6, 6);
  root_layout->setSpacing(4);

  board_ = new DigitalBoardWidget(this);
  board_->set_compact_mode(true);
  board_->setToolTip(QStringLiteral(
    "Перетягніть мишею для переміщення. Подвійний клік — розгорнути головне вікно."));
  root_layout->addWidget(board_, 1);

  auto *btn_row = new QHBoxLayout();
  btn_row->setContentsMargins(2, 0, 2, 0);
  btn_row->setSpacing(6);

  toggle_btn_ = new QPushButton(QStringLiteral("⏸ Пауза"), this);
  secondary_btn_ = new QPushButton(QStringLiteral("🏁 Коло"), this);
  restore_btn_ = new QPushButton(QStringLiteral("🗖 Розгорнути"), this);
  restore_btn_->setToolTip(QStringLiteral("Повернути повне вікно програми"));

  btn_row->addWidget(toggle_btn_);
  btn_row->addWidget(secondary_btn_);
  btn_row->addStretch(1);
  btn_row->addWidget(restore_btn_);

  root_layout->addLayout(btn_row);

  QObject::connect(toggle_btn_, &QPushButton::clicked, this, [this]() {
    if (on_toggle_) {
      on_toggle_();
    }
  });
  QObject::connect(secondary_btn_, &QPushButton::clicked, this, [this]() {
    if (on_secondary_) {
      on_secondary_();
    }
  });
  QObject::connect(restore_btn_, &QPushButton::clicked, this, [this]() {
    if (on_restore_) {
      on_restore_();
    }
  });
}

void MiniBoardWindow::set_callbacks(std::function<void()> on_toggle,
                                    std::function<void()> on_secondary,
                                    std::function<void()> on_restore) {
  on_toggle_ = std::move(on_toggle);
  on_secondary_ = std::move(on_secondary);
  on_restore_ = std::move(on_restore);
}

void MiniBoardWindow::update_controls(bool is_running, bool is_stopwatch) {
  toggle_btn_->setText(is_running ? QStringLiteral("⏸ Пауза") : QStringLiteral("▶ Старт"));
  secondary_btn_->setText(is_stopwatch ? QStringLiteral("🏁 Коло") : QStringLiteral("↺ Скинути"));
}

void MiniBoardWindow::position_in_corner_if_first_show() {
  if (positioned_once_) {
    return;
  }
  positioned_once_ = true;
  if (const QScreen *screen = QApplication::primaryScreen(); screen != nullptr) {
    const QRect avail = screen->availableGeometry();
    move(avail.right() - width() - 24, avail.top() + 24);
  }
}

void MiniBoardWindow::mousePressEvent(QMouseEvent *event) {
  if (event->button() == Qt::LeftButton) {
    dragging_ = true;
    drag_offset_ = event->globalPosition().toPoint() - frameGeometry().topLeft();
    event->accept();
    return;
  }
  QWidget::mousePressEvent(event);
}

void MiniBoardWindow::mouseMoveEvent(QMouseEvent *event) {
  if (dragging_ && (event->buttons() & Qt::LeftButton)) {
    move(event->globalPosition().toPoint() - drag_offset_);
    event->accept();
    return;
  }
  QWidget::mouseMoveEvent(event);
}

void MiniBoardWindow::mouseReleaseEvent(QMouseEvent *event) {
  if (event->button() == Qt::LeftButton) {
    dragging_ = false;
    event->accept();
    return;
  }
  QWidget::mouseReleaseEvent(event);
}

void MiniBoardWindow::mouseDoubleClickEvent(QMouseEvent *event) {
  if (event->button() == Qt::LeftButton && on_restore_) {
    on_restore_();
    event->accept();
    return;
  }
  QWidget::mouseDoubleClickEvent(event);
}

} // namespace sw::gui
