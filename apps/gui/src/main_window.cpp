#include "main_window.hpp"

#include <core/time_utils.hpp>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QKeySequence>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QShortcut>
#include <QStatusBar>
#include <QVBoxLayout>
#include <fstream>

namespace sw::gui {

namespace {

[[nodiscard]] QIcon create_app_icon() {
  QPixmap pix(64, 64);
  pix.fill(Qt::transparent);
  QPainter p(&pix);
  p.setRenderHint(QPainter::Antialiasing, true);

  p.setPen(QPen(QColor(0, 255, 136), 4.0));
  p.setBrush(QColor(8, 20, 15));
  p.drawEllipse(QRectF(6.0, 10.0, 52.0, 50.0));

  // Top stopwatch crown
  p.setBrush(QColor(0, 255, 136));
  p.setPen(Qt::NoPen);
  p.drawRoundedRect(QRectF(26.0, 2.0, 12.0, 6.0), 2.0, 2.0);

  // Hands
  p.setPen(QPen(QColor(0, 255, 136), 3.5, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(32.0, 35.0), QPointF(32.0, 20.0));
  p.drawLine(QPointF(32.0, 35.0), QPointF(44.0, 35.0));
  return QIcon(pix);
}

void split_digital_for_board(std::chrono::milliseconds duration, QString &out_main,
                             QString &out_millis) {
  const auto parts = sw::core::decompose(duration);
  out_main = QString::fromStdString(
    std::format("{:02}:{:02}:{:02}", parts.hours, parts.minutes, parts.seconds));
  out_millis = QString::fromStdString(std::format(".{:03}", parts.milliseconds));
}

} // namespace

MainWindow::MainWindow(const QString &electro_font_family, QWidget *parent) : QMainWindow(parent) {
  setWindowTitle(QStringLiteral("StopWatch & Timer Studio (C++23)"));
  setWindowIcon(create_app_icon());
  resize(820, 700);
  setMinimumSize(660, 580);

  mini_window_ = new MiniBoardWindow(nullptr);
  mini_window_->board()->set_electro_font_family(electro_font_family);
  mini_window_->set_callbacks(
    [this]() {
      if (active_tab_ == ActiveTab::Stopwatch) {
        on_stopwatch_toggle();
      } else {
        on_timer_toggle();
      }
    },
    [this]() {
      if (active_tab_ == ActiveTab::Stopwatch) {
        on_stopwatch_lap();
      } else {
        on_timer_reset();
      }
    },
    [this]() { restore_from_mini_tray(); });

  setup_ui(electro_font_family);
  setup_tray_icon();
  setup_shortcuts();
  apply_stylesheet();

  tick_timer_ = new QTimer(this);
  tick_timer_->setTimerType(Qt::PreciseTimer);
  tick_timer_->setInterval(16);
  QObject::connect(tick_timer_, &QTimer::timeout, this, &MainWindow::on_tick);
  tick_timer_->start();

  on_tick();
}

MainWindow::~MainWindow() {
  if (mini_window_ != nullptr) {
    mini_window_->close();
    delete mini_window_;
    mini_window_ = nullptr;
  }
}

bool MainWindow::is_any_timer_active() const noexcept {
  return stopwatch_.is_running() || timer_.is_running() || timer_.is_finished();
}

void MainWindow::changeEvent(QEvent *event) {
  QMainWindow::changeEvent(event);
  if (event->type() == QEvent::WindowStateChange) {
    if (isMinimized() && is_any_timer_active()) {
      QTimer::singleShot(0, this, [this]() { enter_mini_tray_mode(); });
    }
  }
}

void MainWindow::closeEvent(QCloseEvent *event) {
  if (mini_window_ != nullptr) {
    mini_window_->close();
  }
  if (tray_icon_ != nullptr) {
    tray_icon_->hide();
  }
  QMainWindow::closeEvent(event);
}

void MainWindow::enter_mini_tray_mode() {
  if (mini_window_ == nullptr) {
    return;
  }
  mini_window_->position_in_corner_if_first_show();
  mini_window_->show();
  mini_window_->raise();

  if (tray_icon_ != nullptr && QSystemTrayIcon::isSystemTrayAvailable()) {
    tray_icon_->show();
    hide();
  } else if (!isMinimized()) {
    showMinimized();
  }
}

void MainWindow::restore_from_mini_tray() {
  if (mini_window_ != nullptr) {
    mini_window_->hide();
  }
  showNormal();
  raise();
  activateWindow();
}

void MainWindow::setup_tray_icon() {
  tray_icon_ = new QSystemTrayIcon(windowIcon(), this);
  tray_icon_->setToolTip(QStringLiteral("StopWatch & Timer Studio"));

  auto *menu = new QMenu(this);
  auto *restore_act = menu->addAction(QStringLiteral("🗖 Розгорнути головне вікно"));
  auto *mini_act = menu->addAction(QStringLiteral("🗔 Показати міні-табло"));
  menu->addSeparator();
  auto *toggle_act = menu->addAction(QStringLiteral("▶ Старт / ⏸ Пауза"));
  auto *reset_act = menu->addAction(QStringLiteral("↺ Скинути поточний режим"));
  menu->addSeparator();
  auto *quit_act = menu->addAction(QStringLiteral("🚪 Вихід"));

  QObject::connect(restore_act, &QAction::triggered, this, &MainWindow::restore_from_mini_tray);
  QObject::connect(mini_act, &QAction::triggered, this, [this]() {
    if (mini_window_ != nullptr) {
      mini_window_->position_in_corner_if_first_show();
      mini_window_->show();
      mini_window_->raise();
    }
  });
  QObject::connect(toggle_act, &QAction::triggered, this, [this]() {
    if (active_tab_ == ActiveTab::Stopwatch) {
      on_stopwatch_toggle();
    } else {
      on_timer_toggle();
    }
  });
  QObject::connect(reset_act, &QAction::triggered, this, [this]() {
    if (active_tab_ == ActiveTab::Stopwatch) {
      on_stopwatch_reset();
    } else {
      on_timer_reset();
    }
  });
  QObject::connect(quit_act, &QAction::triggered, qApp, &QApplication::quit);

  tray_icon_->setContextMenu(menu);

  QObject::connect(tray_icon_, &QSystemTrayIcon::activated, this,
                   [this](QSystemTrayIcon::ActivationReason reason) {
                     if (reason == QSystemTrayIcon::Trigger ||
                         reason == QSystemTrayIcon::DoubleClick) {
                       restore_from_mini_tray();
                     }
                   });

  if (QSystemTrayIcon::isSystemTrayAvailable()) {
    tray_icon_->show();
  }
}

void MainWindow::setup_ui(const QString &electro_font_family) {
  auto *central = new QWidget(this);
  setCentralWidget(central);

  auto *root_layout = new QVBoxLayout(central);
  root_layout->setContentsMargins(16, 14, 16, 12);
  root_layout->setSpacing(12);

  // Top Header Toolbar
  auto *top_bar = new QHBoxLayout();
  top_bar->setSpacing(8);

  tab_sw_btn_ = new QPushButton(QStringLiteral("⏱ Секундомір"), central);
  tab_sw_btn_->setCheckable(true);
  tab_sw_btn_->setChecked(true);
  tab_sw_btn_->setMinimumHeight(34);

  tab_tm_btn_ = new QPushButton(QStringLiteral("⏳ Таймер"), central);
  tab_tm_btn_->setCheckable(true);
  tab_tm_btn_->setMinimumHeight(34);

  QObject::connect(tab_sw_btn_, &QPushButton::clicked, this,
                   [this]() { switch_tab(ActiveTab::Stopwatch); });
  QObject::connect(tab_tm_btn_, &QPushButton::clicked, this,
                   [this]() { switch_tab(ActiveTab::Timer); });

  top_bar->addWidget(tab_sw_btn_);
  top_bar->addWidget(tab_tm_btn_);
  top_bar->addStretch(1);

  auto *font_lbl = new QLabel(QStringLiteral("Табло:"), central);
  font_combo_ = new QComboBox(central);
  font_combo_->addItem(QStringLiteral("7-Сегментне LED (Класичне)"));
  font_combo_->addItem(QStringLiteral("Шрифт ElectroBoard 7 (TTF)"));
  font_combo_->addItem(QStringLiteral("Fira Code Mono (Цифровий)"));
  font_combo_->setToolTip(QStringLiteral("Стиль відображення цифр електронного табло"));

  auto *theme_lbl = new QLabel(QStringLiteral("Колір:"), central);
  theme_combo_ = new QComboBox(central);
  theme_combo_->addItem(QStringLiteral("🟢 Смарагдовий LED"));
  theme_combo_->addItem(QStringLiteral("🟠 Бурштиновий Тахограф"));
  theme_combo_->addItem(QStringLiteral("🔵 Кібер-блакитний VFD"));
  theme_combo_->addItem(QStringLiteral("🔴 Червоне Спорт-табло"));

  sound_check_ = new QCheckBox(QStringLiteral("🔔 Звук"), central);
  sound_check_->setChecked(true);

  pin_top_check_ = new QCheckBox(QStringLiteral("📌 Поверх"), central);
  pin_top_check_->setToolTip(QStringLiteral("Тримати головне вікно поверх інших вікон"));

  mini_mode_btn_ = new QPushButton(QStringLiteral("🗕 Міні-табло"), central);
  mini_mode_btn_->setToolTip(
    QStringLiteral("Згорнути в системний трей і залишити компактне міні-табло поверх екрана"));

  top_bar->addWidget(font_lbl);
  top_bar->addWidget(font_combo_);
  top_bar->addWidget(theme_lbl);
  top_bar->addWidget(theme_combo_);
  top_bar->addWidget(sound_check_);
  top_bar->addWidget(pin_top_check_);
  top_bar->addWidget(mini_mode_btn_);

  root_layout->addLayout(top_bar);

  // Main Electronic Scoreboard
  board_ = new DigitalBoardWidget(central);
  board_->set_electro_font_family(electro_font_family);
  root_layout->addWidget(board_);

  // Mode Pages
  pages_stack_ = new QStackedWidget(central);
  pages_stack_->addWidget(create_stopwatch_page());
  pages_stack_->addWidget(create_timer_page());
  root_layout->addWidget(pages_stack_, 1);

  QObject::connect(theme_combo_, &QComboBox::currentIndexChanged, this, [this](int idx) {
    const auto theme = static_cast<BoardTheme>(std::clamp(idx, 0, 3));
    board_->set_theme(theme);
    if (mini_window_ != nullptr) {
      mini_window_->board()->set_theme(theme);
    }
  });

  QObject::connect(font_combo_, &QComboBox::currentIndexChanged, this, [this](int idx) {
    const auto style = static_cast<BoardFontStyle>(std::clamp(idx, 0, 2));
    board_->set_font_style(style);
    if (mini_window_ != nullptr) {
      mini_window_->board()->set_font_style(style);
    }
  });

  QObject::connect(pin_top_check_, &QCheckBox::toggled, this, [this](bool checked) {
    setWindowFlag(Qt::WindowStaysOnTopHint, checked);
    show();
  });

  QObject::connect(mini_mode_btn_, &QPushButton::clicked, this, &MainWindow::enter_mini_tray_mode);

  statusBar()->showMessage(
    QStringLiteral("Гарячі клавіші: [Space] Старт/Пауза | [L] Коло/Повтор | [R] Скинути | "
                   "При згортанні активного відліку відкривається міні-табло."));
}

QWidget *MainWindow::create_stopwatch_page() {
  auto *page = new QWidget(this);
  auto *layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 4, 0, 0);
  layout->setSpacing(10);

  // Action bar
  auto *ctrl_row = new QHBoxLayout();
  ctrl_row->setSpacing(10);

  sw_start_btn_ = new QPushButton(QStringLiteral("▶ Старт [Space]"), page);
  sw_start_btn_->setObjectName(QStringLiteral("PrimaryActionBtn"));
  sw_start_btn_->setMinimumHeight(42);

  sw_lap_btn_ = new QPushButton(QStringLiteral("🏁 Фіксувати коло [L]"), page);
  sw_lap_btn_->setMinimumHeight(42);
  sw_lap_btn_->setEnabled(false);

  sw_reset_btn_ = new QPushButton(QStringLiteral("↺ Скинути [R]"), page);
  sw_reset_btn_->setMinimumHeight(42);

  sw_note_edit_ = new QLineEdit(page);
  sw_note_edit_->setPlaceholderText(
    QStringLiteral("Коментар до наступного кола (Enter — одразу зафіксувати коло)..."));
  sw_note_edit_->setMinimumHeight(40);

  ctrl_row->addWidget(sw_start_btn_, 2);
  ctrl_row->addWidget(sw_lap_btn_, 2);
  ctrl_row->addWidget(sw_reset_btn_, 1);
  ctrl_row->addWidget(sw_note_edit_, 3);
  layout->addLayout(ctrl_row);

  // Statistics Summary Bar
  auto *stats_frame = new QFrame(page);
  stats_frame->setObjectName(QStringLiteral("StatsCardFrame"));
  auto *stats_row = new QHBoxLayout(stats_frame);
  stats_row->setContentsMargins(12, 8, 12, 8);
  stats_row->setSpacing(16);

  stat_count_lbl_ = new QLabel(QStringLiteral("Кіл: 0"), stats_frame);
  stat_best_lbl_ = new QLabel(QStringLiteral("⚡ Найшвидше: —"), stats_frame);
  stat_worst_lbl_ = new QLabel(QStringLiteral("🐢 Найповільніше: —"), stats_frame);
  stat_avg_lbl_ = new QLabel(QStringLiteral("📊 Середнє: —"), stats_frame);

  stats_row->addWidget(stat_count_lbl_);
  stats_row->addWidget(stat_best_lbl_);
  stats_row->addWidget(stat_worst_lbl_);
  stats_row->addWidget(stat_avg_lbl_);
  layout->addWidget(stats_frame);

  // Laps Table
  laps_table_ = new QTableWidget(0, 5, page);
  laps_table_->setHorizontalHeaderLabels({
    QStringLiteral("№ Кола"),
    QStringLiteral("Час кола (Split)"),
    QStringLiteral("Загальний час"),
    QStringLiteral("Відхилення (Δ)"),
    QStringLiteral("Примітка (подвійний клік)"),
  });
  laps_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  laps_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  laps_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  laps_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  laps_table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
  laps_table_->verticalHeader()->setVisible(false);
  laps_table_->setAlternatingRowColors(true);
  laps_table_->setSelectionBehavior(QAbstractItemView::SelectRows);

  layout->addWidget(laps_table_, 1);

  // Export bar
  auto *export_row = new QHBoxLayout();
  auto *copy_md_btn = new QPushButton(QStringLiteral("📋 Копіювати як Markdown"), page);
  auto *copy_csv_btn = new QPushButton(QStringLiteral("📄 Копіювати як CSV"), page);
  auto *save_csv_btn = new QPushButton(QStringLiteral("💾 Експорт у файл CSV..."), page);
  export_row->addStretch(1);
  export_row->addWidget(copy_md_btn);
  export_row->addWidget(copy_csv_btn);
  export_row->addWidget(save_csv_btn);
  layout->addLayout(export_row);

  QObject::connect(sw_start_btn_, &QPushButton::clicked, this, &MainWindow::on_stopwatch_toggle);
  QObject::connect(sw_lap_btn_, &QPushButton::clicked, this, &MainWindow::on_stopwatch_lap);
  QObject::connect(sw_reset_btn_, &QPushButton::clicked, this, &MainWindow::on_stopwatch_reset);
  QObject::connect(sw_note_edit_, &QLineEdit::returnPressed, this, &MainWindow::on_stopwatch_lap);

  QObject::connect(laps_table_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
    if (updating_table_ || item == nullptr || item->column() != 4) {
      return;
    }
    const int row = item->row();
    const auto *num_item = laps_table_->item(row, 0);
    if (num_item == nullptr) {
      return;
    }
    const auto lap_num = static_cast<std::size_t>(num_item->data(Qt::UserRole).toULongLong());
    (void)stopwatch_.set_lap_note(lap_num, item->text().toStdString());
  });

  QObject::connect(copy_md_btn, &QPushButton::clicked, this, &MainWindow::copy_laps_markdown);
  QObject::connect(copy_csv_btn, &QPushButton::clicked, this, &MainWindow::copy_laps_csv);
  QObject::connect(save_csv_btn, &QPushButton::clicked, this, &MainWindow::export_laps_csv_file);

  return page;
}

QWidget *MainWindow::create_timer_page() {
  auto *page = new QWidget(this);
  auto *layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 4, 0, 0);
  layout->setSpacing(12);

  // Primary Controls
  auto *ctrl_row = new QHBoxLayout();
  ctrl_row->setSpacing(10);

  tm_start_btn_ = new QPushButton(QStringLiteral("▶ Старт відліку [Space]"), page);
  tm_start_btn_->setObjectName(QStringLiteral("PrimaryActionBtn"));
  tm_start_btn_->setMinimumHeight(42);

  tm_reset_btn_ = new QPushButton(QStringLiteral("↺ Скинути [R]"), page);
  tm_reset_btn_->setMinimumHeight(42);

  tm_restart_btn_ = new QPushButton(QStringLiteral("🔄 Спочатку"), page);
  tm_restart_btn_->setMinimumHeight(42);

  tm_repeat_check_ = new QCheckBox(QStringLiteral("🔁 Автоповтор циклів [L]"), page);

  ctrl_row->addWidget(tm_start_btn_, 2);
  ctrl_row->addWidget(tm_reset_btn_, 1);
  ctrl_row->addWidget(tm_restart_btn_, 1);
  ctrl_row->addWidget(tm_repeat_check_, 1);
  layout->addLayout(ctrl_row);

  // Duration setup box
  auto *setup_group = new QGroupBox(QStringLiteral("Задати тривалість таймера"), page);
  auto *setup_layout = new QHBoxLayout(setup_group);
  setup_layout->setSpacing(10);

  tm_hours_spin_ = new QSpinBox(setup_group);
  tm_hours_spin_->setRange(0, 99);
  tm_hours_spin_->setSuffix(QStringLiteral(" год"));
  tm_hours_spin_->setMinimumHeight(34);

  tm_minutes_spin_ = new QSpinBox(setup_group);
  tm_minutes_spin_->setRange(0, 59);
  tm_minutes_spin_->setValue(5);
  tm_minutes_spin_->setSuffix(QStringLiteral(" хв"));
  tm_minutes_spin_->setMinimumHeight(34);

  tm_seconds_spin_ = new QSpinBox(setup_group);
  tm_seconds_spin_->setRange(0, 59);
  tm_seconds_spin_->setSuffix(QStringLiteral(" с"));
  tm_seconds_spin_->setMinimumHeight(34);

  auto *apply_spin_btn = new QPushButton(QStringLiteral("Встановити"), setup_group);
  apply_spin_btn->setMinimumHeight(34);

  tm_quick_edit_ = new QLineEdit(setup_group);
  tm_quick_edit_->setPlaceholderText(
    QStringLiteral("Швидкий ввід (напр.: 25m, 1h 15m, 05:30, 90s, 10хв) + Enter"));
  tm_quick_edit_->setMinimumHeight(34);

  setup_layout->addWidget(tm_hours_spin_);
  setup_layout->addWidget(tm_minutes_spin_);
  setup_layout->addWidget(tm_seconds_spin_);
  setup_layout->addWidget(apply_spin_btn);
  setup_layout->addWidget(tm_quick_edit_, 1);
  layout->addWidget(setup_group);

  // Quick Presets Grid
  auto *presets_group = new QGroupBox(QStringLiteral("Швидкі пресети в один клік"), page);
  auto *presets_grid = new QGridLayout(presets_group);
  presets_grid->setSpacing(8);

  const auto presets = sw::core::CountdownTimer::default_presets();
  for (std::size_t i = 0; i < presets.size(); ++i) {
    const auto &preset = presets[i];
    auto *btn = new QPushButton(
      QString::fromUtf8(preset.name.data(), static_cast<qsizetype>(preset.name.size())),
      presets_group);
    btn->setMinimumHeight(36);
    const auto dur = preset.duration;
    QObject::connect(btn, &QPushButton::clicked, this, [this, dur]() {
      timer_.set_target(dur);
      sync_spinboxes_from_target(dur);
      statusBar()->showMessage(QStringLiteral("Встановлено пресет таймера: ") +
                                 QString::fromStdString(sw::core::format_digital(dur, true, false)),
                               3000);
    });
    presets_grid->addWidget(btn, static_cast<int>(i / 3U), static_cast<int>(i % 3U));
  }
  layout->addWidget(presets_group);

  // Live Adjustments
  auto *adj_group =
    new QGroupBox(QStringLiteral("Динамічна корекція часу (працює також під час відліку)"), page);
  auto *adj_row = new QHBoxLayout(adj_group);
  adj_row->setSpacing(8);

  struct AdjustSpec {
    const char *label;
    std::chrono::milliseconds delta;
  };
  constexpr std::array<AdjustSpec, 7> kAdjusts = {{
    {.label = "-1 хв", .delta = std::chrono::minutes{-1}},
    {.label = "-30 с", .delta = std::chrono::seconds{-30}},
    {.label = "-10 с", .delta = std::chrono::seconds{-10}},
    {.label = "+10 с", .delta = std::chrono::seconds{10}},
    {.label = "+30 с", .delta = std::chrono::seconds{30}},
    {.label = "+1 хв", .delta = std::chrono::minutes{1}},
    {.label = "+5 хв", .delta = std::chrono::minutes{5}},
  }};

  for (const auto &spec : kAdjusts) {
    auto *btn = new QPushButton(QString::fromUtf8(spec.label), adj_group);
    btn->setMinimumHeight(34);
    const auto delta = spec.delta;
    QObject::connect(btn, &QPushButton::clicked, this, [this, delta]() {
      timer_.add_time(delta);
      if (timer_.state() == sw::core::TimerState::Idle) {
        sync_spinboxes_from_target(timer_.target());
      }
    });
    adj_row->addWidget(btn);
  }
  layout->addWidget(adj_group);
  layout->addStretch(1);

  QObject::connect(tm_start_btn_, &QPushButton::clicked, this, &MainWindow::on_timer_toggle);
  QObject::connect(tm_reset_btn_, &QPushButton::clicked, this, &MainWindow::on_timer_reset);
  QObject::connect(tm_restart_btn_, &QPushButton::clicked, this, &MainWindow::on_timer_restart);
  QObject::connect(tm_repeat_check_, &QCheckBox::toggled, this,
                   [this](bool checked) { timer_.set_auto_repeat(checked); });
  QObject::connect(apply_spin_btn, &QPushButton::clicked, this,
                   &MainWindow::apply_spinbox_duration);
  QObject::connect(tm_quick_edit_, &QLineEdit::returnPressed, this,
                   &MainWindow::apply_quick_text_duration);

  return page;
}

void MainWindow::setup_shortcuts() {
  auto *space_sc = new QShortcut(QKeySequence(Qt::Key_Space), this);
  QObject::connect(space_sc, &QShortcut::activated, this, [this]() {
    if (active_tab_ == ActiveTab::Stopwatch) {
      on_stopwatch_toggle();
    } else {
      on_timer_toggle();
    }
  });

  auto *lap_sc = new QShortcut(QKeySequence(Qt::Key_L), this);
  QObject::connect(lap_sc, &QShortcut::activated, this, [this]() {
    if (active_tab_ == ActiveTab::Stopwatch) {
      on_stopwatch_lap();
    } else {
      tm_repeat_check_->toggle();
    }
  });

  auto *reset_sc = new QShortcut(QKeySequence(Qt::Key_R), this);
  QObject::connect(reset_sc, &QShortcut::activated, this, [this]() {
    if (active_tab_ == ActiveTab::Stopwatch) {
      on_stopwatch_reset();
    } else {
      on_timer_reset();
    }
  });

  auto *tab1_sc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+1")), this);
  QObject::connect(tab1_sc, &QShortcut::activated, this,
                   [this]() { switch_tab(ActiveTab::Stopwatch); });

  auto *tab2_sc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+2")), this);
  QObject::connect(tab2_sc, &QShortcut::activated, this,
                   [this]() { switch_tab(ActiveTab::Timer); });
}

void MainWindow::switch_tab(ActiveTab tab) {
  active_tab_ = tab;
  const bool is_sw = (tab == ActiveTab::Stopwatch);
  tab_sw_btn_->setChecked(is_sw);
  tab_tm_btn_->setChecked(!is_sw);
  pages_stack_->setCurrentIndex(is_sw ? 0 : 1);
  on_tick();
}

void MainWindow::on_tick() {
  if (timer_.update()) {
    if (sound_check_->isChecked()) {
      QApplication::beep();
    }
    if (tray_icon_ != nullptr && tray_icon_->isVisible()) {
      tray_icon_->showMessage(QStringLiteral("⏳ Таймер завершено!"),
                              QStringLiteral("Заданий час (%1) вийшов.")
                                .arg(QString::fromStdString(
                                  sw::core::format_digital(timer_.active_target(), true, false))),
                              QSystemTrayIcon::Information, 5000);
    }
    statusBar()->showMessage(QStringLiteral("🔔 ЧАС ТАЙМЕРА ВИЙШОВ!"), 8000);
  }

  // Decide which timer to show on the mini-window if one of them is actively running
  bool show_sw_on_board = (active_tab_ == ActiveTab::Stopwatch);
  bool show_sw_on_mini = show_sw_on_board;
  if (stopwatch_.is_running() && !timer_.is_running() && !timer_.is_finished()) {
    show_sw_on_mini = true;
  } else if ((timer_.is_running() || timer_.is_finished()) && !stopwatch_.is_running()) {
    show_sw_on_mini = false;
  }

  auto update_board_instance = [this](DigitalBoardWidget *target_board, bool for_stopwatch) {
    if (target_board == nullptr) {
      return;
    }
    if (for_stopwatch) {
      target_board->set_mode_title(QStringLiteral("СЕКУНДОМІР // CHRONO"));
      const auto state = stopwatch_.state();
      if (state == sw::core::StopwatchState::Running) {
        target_board->set_status_text(QStringLiteral("АКТИВНИЙ"), true, false);
      } else if (state == sw::core::StopwatchState::Paused) {
        target_board->set_status_text(QStringLiteral("ПАУЗА"), false, false);
      } else {
        target_board->set_status_text(QStringLiteral("ГОТОВИЙ"), false, false);
      }

      QString main_str;
      QString millis_str;
      split_digital_for_board(stopwatch_.elapsed(), main_str, millis_str);
      target_board->set_main_time(main_str, millis_str);

      const QString cur_lap =
        QString::fromStdString(sw::core::format_digital(stopwatch_.current_lap_elapsed()));
      target_board->set_sub_left(QStringLiteral("ПОТОЧНЕ КОЛО: ") + cur_lap);

      if (const auto stats = stopwatch_.statistics(); stats.has_value()) {
        target_board->set_sub_right(QStringLiteral("КІЛ: %1  │  НАЙКРАЩЕ: #%2 (%3)")
                                      .arg(stats->count)
                                      .arg(stats->fastest_lap_number)
                                      .arg(QString::fromStdString(sw::core::format_digital(
                                        stats->fastest_split, false, true))));
      } else {
        target_board->set_sub_right(QStringLiteral("КІЛ: 0"));
      }
      target_board->set_progress(0.0, false);
    } else {
      target_board->set_mode_title(QStringLiteral("ТАЙМЕР // COUNTDOWN"));
      const auto state = timer_.state();
      const bool finished = (state == sw::core::TimerState::Finished);
      const auto disp_ms = finished ? timer_.overtime() : timer_.remaining();

      if (state == sw::core::TimerState::Running) {
        target_board->set_status_text(QStringLiteral("ВІДЛІК"), true, false);
      } else if (state == sw::core::TimerState::Paused) {
        target_board->set_status_text(QStringLiteral("ПАУЗА"), false, false);
      } else if (finished) {
        const bool flash_on = ((disp_ms.count() / 350) % 2) == 0;
        target_board->set_status_text(QStringLiteral("ЧАС ВИЙШОВ!"), true, flash_on);
      } else {
        target_board->set_status_text(QStringLiteral("ГОТОВИЙ"), false, false);
      }

      QString main_str;
      QString millis_str;
      split_digital_for_board(disp_ms, main_str, millis_str);
      target_board->set_main_time(main_str, millis_str, finished ? QStringLiteral("+") : QString());

      target_board->set_sub_left(
        QStringLiteral("ЦІЛЬ: ") +
        QString::fromStdString(sw::core::format_digital(timer_.active_target(), true, false)));
      target_board->set_sub_right(QStringLiteral("ЦИКЛІВ: %1  │  ПРОГРЕС: %2%")
                                    .arg(timer_.completed_cycles())
                                    .arg(timer_.progress() * 100.0, 0, 'f', 1));
      target_board->set_progress(timer_.progress(), true);
    }
  };

  update_board_instance(board_, show_sw_on_board);
  if (mini_window_ != nullptr) {
    update_board_instance(mini_window_->board(), show_sw_on_mini);
    const bool mini_running = show_sw_on_mini ? stopwatch_.is_running() : timer_.is_running();
    mini_window_->update_controls(mini_running, show_sw_on_mini);
  }

  if (tray_icon_ != nullptr) {
    if (show_sw_on_mini) {
      tray_icon_->setToolTip(
        QStringLiteral("Секундомір: ") +
        QString::fromStdString(sw::core::format_digital(stopwatch_.elapsed(), true, false)));
    } else {
      tray_icon_->setToolTip(
        QStringLiteral("Таймер: ") +
        QString::fromStdString(sw::core::format_digital(timer_.remaining(), true, false)));
    }
  }

  // Update button captions
  sw_start_btn_->setText(stopwatch_.is_running() ? QStringLiteral("⏸ Пауза [Space]")
                                                 : QStringLiteral("▶ Старт [Space]"));
  sw_lap_btn_->setEnabled(stopwatch_.state() != sw::core::StopwatchState::Idle);

  tm_start_btn_->setText(timer_.is_running() ? QStringLiteral("⏸ Пауза [Space]")
                                             : QStringLiteral("▶ Старт відліку [Space]"));
}

void MainWindow::on_stopwatch_toggle() {
  stopwatch_.toggle();
  on_tick();
}

void MainWindow::on_stopwatch_lap() {
  const std::string note = sw_note_edit_->text().trimmed().toStdString();
  if (const auto rec = stopwatch_.lap(note); rec.has_value()) {
    sw_note_edit_->clear();
    refresh_laps_table();
    statusBar()->showMessage(
      QStringLiteral("Зафіксовано Коло #%1 (%2)")
        .arg(rec->number)
        .arg(QString::fromStdString(sw::core::format_digital(rec->split, false, true))),
      3000);
  }
}

void MainWindow::on_stopwatch_reset() {
  stopwatch_.reset();
  refresh_laps_table();
  on_tick();
}

void MainWindow::refresh_laps_table() {
  updating_table_ = true;
  const auto &laps = stopwatch_.laps();
  const auto stats = stopwatch_.statistics();

  if (stats.has_value()) {
    stat_count_lbl_->setText(QStringLiteral("Кіл: %1").arg(stats->count));
    stat_best_lbl_->setText(
      QStringLiteral("⚡ Найшвидше: #%1 (%2)")
        .arg(stats->fastest_lap_number)
        .arg(QString::fromStdString(sw::core::format_digital(stats->fastest_split, false, true))));
    stat_worst_lbl_->setText(
      QStringLiteral("🐢 Найповільніше: #%1 (%2)")
        .arg(stats->slowest_lap_number)
        .arg(QString::fromStdString(sw::core::format_digital(stats->slowest_split, false, true))));
    stat_avg_lbl_->setText(
      QStringLiteral("📊 Середнє: %1")
        .arg(QString::fromStdString(sw::core::format_digital(stats->average_split, false, true))));
  } else {
    stat_count_lbl_->setText(QStringLiteral("Кіл: 0"));
    stat_best_lbl_->setText(QStringLiteral("⚡ Найшвидше: —"));
    stat_worst_lbl_->setText(QStringLiteral("🐢 Найповільніше: —"));
    stat_avg_lbl_->setText(QStringLiteral("📊 Середнє: —"));
  }

  laps_table_->setRowCount(static_cast<int>(laps.size()));

  for (std::size_t idx = 0; idx < laps.size(); ++idx) {
    // Display newest lap at the top (row 0)
    const auto &lap = laps[laps.size() - 1U - idx];
    const int row = static_cast<int>(idx);

    auto make_ro_item = [](const QString &txt) {
      auto *it = new QTableWidgetItem(txt);
      it->setFlags(it->flags() & ~Qt::ItemIsEditable);
      it->setTextAlignment(Qt::AlignCenter);
      return it;
    };

    auto *num_item = make_ro_item(QStringLiteral("#%1").arg(lap.number));
    num_item->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(lap.number));

    auto *split_item =
      make_ro_item(QString::fromStdString(sw::core::format_digital(lap.split, true, true)));
    auto *total_item =
      make_ro_item(QString::fromStdString(sw::core::format_digital(lap.total, true, true)));
    auto *delta_item = make_ro_item(QString::fromStdString(sw::core::format_delta(lap.delta)));

    auto *note_item = new QTableWidgetItem(QString::fromStdString(lap.note));

    if (stats.has_value() && stats->count >= 2U) {
      if (lap.number == stats->fastest_lap_number) {
        const QColor best_fg(0, 255, 136);
        num_item->setForeground(best_fg);
        split_item->setForeground(best_fg);
      } else if (lap.number == stats->slowest_lap_number) {
        const QColor worst_fg(255, 85, 115);
        num_item->setForeground(worst_fg);
        split_item->setForeground(worst_fg);
      }
    }

    laps_table_->setItem(row, 0, num_item);
    laps_table_->setItem(row, 1, split_item);
    laps_table_->setItem(row, 2, total_item);
    laps_table_->setItem(row, 3, delta_item);
    laps_table_->setItem(row, 4, note_item);
  }
  updating_table_ = false;
}

void MainWindow::copy_laps_markdown() {
  if (stopwatch_.laps().empty()) {
    statusBar()->showMessage(QStringLiteral("Немає кіл для копіювання."), 3000);
    return;
  }
  QApplication::clipboard()->setText(QString::fromStdString(stopwatch_.export_markdown()));
  statusBar()->showMessage(QStringLiteral("Таблицю кіл (Markdown) скопійовано в буфер обміну!"),
                           3000);
}

void MainWindow::copy_laps_csv() {
  if (stopwatch_.laps().empty()) {
    statusBar()->showMessage(QStringLiteral("Немає кіл для копіювання."), 3000);
    return;
  }
  QApplication::clipboard()->setText(QString::fromStdString(stopwatch_.export_csv()));
  statusBar()->showMessage(QStringLiteral("Таблицю кіл (CSV) скопійовано в буфер обміну!"), 3000);
}

void MainWindow::export_laps_csv_file() {
  if (stopwatch_.laps().empty()) {
    QMessageBox::information(this, QStringLiteral("Експорт CSV"),
                             QStringLiteral("Спочатку зафіксуйте хоча б одне коло секундоміра."));
    return;
  }
  const QString path = QFileDialog::getSaveFileName(
    this, QStringLiteral("Зберегти таблицю кіл"), QStringLiteral("stopwatch_laps.csv"),
    QStringLiteral("CSV Files (*.csv);;All Files (*)"));
  if (path.isEmpty()) {
    return;
  }
  std::ofstream out(path.toStdString());
  out << stopwatch_.export_csv();
  statusBar()->showMessage(QStringLiteral("Збережено у файл: ") + path, 4000);
}

void MainWindow::on_timer_toggle() {
  timer_.toggle();
  on_tick();
}

void MainWindow::on_timer_reset() {
  timer_.reset();
  on_tick();
}

void MainWindow::on_timer_restart() {
  timer_.restart();
  on_tick();
}

void MainWindow::apply_spinbox_duration() {
  const auto dur = sw::core::compose(tm_hours_spin_->value(), tm_minutes_spin_->value(),
                                     tm_seconds_spin_->value(), 0);
  timer_.set_target(dur);
  on_tick();
  statusBar()->showMessage(QStringLiteral("Встановлено час таймера: ") +
                             QString::fromStdString(sw::core::format_digital(dur, true, false)),
                           3000);
}

void MainWindow::apply_quick_text_duration() {
  const QString txt = tm_quick_edit_->text().trimmed();
  if (txt.isEmpty()) {
    return;
  }
  if (const auto parsed = sw::core::parse_duration(txt.toStdString()); parsed.has_value()) {
    timer_.set_target(*parsed);
    sync_spinboxes_from_target(*parsed);
    tm_quick_edit_->clear();
    on_tick();
    statusBar()->showMessage(
      QStringLiteral("Встановлено час таймера: ") +
        QString::fromStdString(sw::core::format_digital(*parsed, true, false)),
      3000);
  } else {
    statusBar()->showMessage(
      QStringLiteral("Не вдалося розпізнати формат часу. Приклад: 5m 30s, 00:10:00, 90s"), 4000);
  }
}

void MainWindow::sync_spinboxes_from_target(std::chrono::milliseconds duration) {
  const auto parts = sw::core::decompose(duration);
  tm_hours_spin_->setValue(static_cast<int>(std::min<std::int64_t>(99, parts.hours)));
  tm_minutes_spin_->setValue(parts.minutes);
  tm_seconds_spin_->setValue(parts.seconds);
}

void MainWindow::apply_stylesheet() {
  setStyleSheet(QStringLiteral(R"(
    QMainWindow, QWidget {
      background-color: #0D1117;
      color: #E6EDF3;
      font-family: "Ubuntu Sans", "Fira Code", sans-serif;
      font-size: 13px;
    }
    QGroupBox {
      border: 1px solid #21262D;
      border-radius: 8px;
      margin-top: 8px;
      padding-top: 10px;
      font-weight: bold;
      color: #8B949E;
    }
    QGroupBox::title {
      subcontrol-origin: margin;
      left: 12px;
      padding: 0 6px;
    }
    QFrame#StatsCardFrame {
      background-color: #161B22;
      border: 1px solid #21262D;
      border-radius: 8px;
      font-family: "Fira Code", monospace;
      font-weight: bold;
    }
    QPushButton {
      background-color: #161B22;
      color: #C9D1D9;
      border: 1px solid #30363D;
      border-radius: 6px;
      padding: 6px 14px;
      font-weight: 600;
    }
    QPushButton:hover {
      background-color: #21262D;
      border-color: #58A6FF;
    }
    QPushButton:checked {
      background-color: #1F6FEB;
      color: #FFFFFF;
      border-color: #388BFD;
    }
    QPushButton#PrimaryActionBtn {
      background-color: #238636;
      color: #FFFFFF;
      border-color: #2EA043;
      font-size: 14px;
      font-weight: bold;
    }
    QPushButton#PrimaryActionBtn:hover {
      background-color: #2EA043;
    }
    QLineEdit, QSpinBox, QComboBox {
      background-color: #161B22;
      color: #E6EDF3;
      border: 1px solid #30363D;
      border-radius: 6px;
      padding: 4px 10px;
    }
    QTableWidget {
      background-color: #0D1117;
      alternate-background-color: #161B22;
      gridline-color: #21262D;
      border: 1px solid #21262D;
      border-radius: 8px;
      font-family: "Fira Code", monospace;
    }
    QHeaderView::section {
      background-color: #161B22;
      color: #8B949E;
      border: none;
      border-bottom: 1px solid #30363D;
      padding: 6px;
      font-weight: bold;
    }
    QStatusBar {
      background-color: #090D12;
      color: #8B949E;
    }
  )"));
}

} // namespace sw::gui
