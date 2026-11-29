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
#include <QSettings>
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

[[nodiscard]] QIcon create_color_dot_icon(const QColor &color) {
  QPixmap pix(14, 14);
  pix.fill(Qt::transparent);
  QPainter p(&pix);
  p.setRenderHint(QPainter::Antialiasing, true);
  QColor halo = color;
  halo.setAlpha(85);
  p.setPen(Qt::NoPen);
  p.setBrush(halo);
  p.drawEllipse(QRectF(1.0, 1.0, 12.0, 12.0));
  p.setBrush(color);
  p.drawEllipse(QRectF(3.0, 3.0, 8.0, 8.0));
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
      } else if (active_tab_ == ActiveTab::Timer) {
        on_timer_toggle();
      } else if (active_tab_ == ActiveTab::Interval) {
        on_interval_toggle();
      } else if (const auto *urgent = multi_timers_.most_urgent(); urgent != nullptr) {
        (void)multi_timers_.toggle(urgent->id);
        on_tick();
      }
    },
    [this]() {
      if (active_tab_ == ActiveTab::Stopwatch) {
        on_stopwatch_lap();
      } else if (active_tab_ == ActiveTab::Timer) {
        on_timer_reset();
      } else if (active_tab_ == ActiveTab::Interval) {
        on_interval_next();
      } else if (const auto *urgent = multi_timers_.most_urgent(); urgent != nullptr) {
        (void)multi_timers_.reset(urgent->id);
        on_tick();
      }
    },
    [this]() { restore_from_mini_tray(); });

  setup_ui(electro_font_family);
  setup_tray_icon();
  setup_shortcuts();
  apply_stylesheet();
  load_settings();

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
  return stopwatch_.is_running() || timer_.is_running() || timer_.is_finished() ||
         interval_timer_.is_running() || multi_timers_.any_active();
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
  save_settings();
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
  auto *restore_act = menu->addAction(QStringLiteral("Розгорнути головне вікно"));
  auto *mini_act = menu->addAction(QStringLiteral("Показати міні-табло"));
  menu->addSeparator();
  auto *toggle_act = menu->addAction(QStringLiteral("▶ Старт / ⏸ Пауза"));
  auto *reset_act = menu->addAction(QStringLiteral("↺ Скинути поточний режим"));
  menu->addSeparator();
  auto *quit_act = menu->addAction(QStringLiteral("Вихід"));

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

  tab_sw_btn_ = new QPushButton(QStringLiteral("Секундомір"), central);
  tab_sw_btn_->setCheckable(true);
  tab_sw_btn_->setChecked(true);
  tab_sw_btn_->setMinimumHeight(34);

  tab_tm_btn_ = new QPushButton(QStringLiteral("Таймер"), central);
  tab_tm_btn_->setCheckable(true);
  tab_tm_btn_->setMinimumHeight(34);

  tab_iv_btn_ = new QPushButton(QStringLiteral("Інтервали"), central);
  tab_iv_btn_->setCheckable(true);
  tab_iv_btn_->setMinimumHeight(34);

  tab_mt_btn_ = new QPushButton(QStringLiteral("Мульти"), central);
  tab_mt_btn_->setCheckable(true);
  tab_mt_btn_->setMinimumHeight(34);

  QObject::connect(tab_sw_btn_, &QPushButton::clicked, this,
                   [this]() { switch_tab(ActiveTab::Stopwatch); });
  QObject::connect(tab_tm_btn_, &QPushButton::clicked, this,
                   [this]() { switch_tab(ActiveTab::Timer); });
  QObject::connect(tab_iv_btn_, &QPushButton::clicked, this,
                   [this]() { switch_tab(ActiveTab::Interval); });
  QObject::connect(tab_mt_btn_, &QPushButton::clicked, this,
                   [this]() { switch_tab(ActiveTab::MultiTimer); });

  top_bar->addWidget(tab_sw_btn_);
  top_bar->addWidget(tab_tm_btn_);
  top_bar->addWidget(tab_iv_btn_);
  top_bar->addWidget(tab_mt_btn_);
  top_bar->addStretch(1);

  auto *font_lbl = new QLabel(QStringLiteral("Табло:"), central);
  font_combo_ = new QComboBox(central);
  font_combo_->addItem(QStringLiteral("7-Сегментне LED (Класичне)"));
  font_combo_->addItem(QStringLiteral("Шрифт ElectroBoard 7 (TTF)"));
  font_combo_->addItem(QStringLiteral("Fira Code Mono (Цифровий)"));
  font_combo_->setToolTip(QStringLiteral("Стиль відображення цифр електронного табло"));

  auto *theme_lbl = new QLabel(QStringLiteral("Колір:"), central);
  theme_combo_ = new QComboBox(central);
  theme_combo_->addItem(create_color_dot_icon(QColor(0, 255, 136)),
                        QStringLiteral("Смарагдовий LED"));
  theme_combo_->addItem(create_color_dot_icon(QColor(255, 180, 0)),
                        QStringLiteral("Бурштиновий Тахограф"));
  theme_combo_->addItem(create_color_dot_icon(QColor(0, 232, 255)),
                        QStringLiteral("Кібер-блакитний VFD"));
  theme_combo_->addItem(create_color_dot_icon(QColor(255, 60, 100)),
                        QStringLiteral("Червоне Спорт-табло"));

  sound_check_ = new QCheckBox(QStringLiteral("Звук"), central);
  sound_check_->setChecked(true);

  pin_top_check_ = new QCheckBox(QStringLiteral("Поверх"), central);
  pin_top_check_->setToolTip(QStringLiteral("Тримати головне вікно поверх інших вікон"));

  mini_mode_btn_ = new QPushButton(QStringLiteral("Міні-табло"), central);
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
  pages_stack_->addWidget(create_interval_page());
  pages_stack_->addWidget(create_multi_timer_page());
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

  sw_lap_btn_ = new QPushButton(QStringLiteral("Фіксувати коло [L]"), page);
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
  stat_best_lbl_ = new QLabel(QStringLiteral("Найшвидше: —"), stats_frame);
  stat_worst_lbl_ = new QLabel(QStringLiteral("Найповільніше: —"), stats_frame);
  stat_avg_lbl_ = new QLabel(QStringLiteral("Середнє: —"), stats_frame);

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
  auto *copy_md_btn = new QPushButton(QStringLiteral("Копіювати як Markdown"), page);
  auto *copy_csv_btn = new QPushButton(QStringLiteral("Копіювати як CSV"), page);
  auto *save_csv_btn = new QPushButton(QStringLiteral("Експорт у файл CSV..."), page);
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

  tm_restart_btn_ = new QPushButton(QStringLiteral("Спочатку"), page);
  tm_restart_btn_->setMinimumHeight(42);

  tm_repeat_check_ = new QCheckBox(QStringLiteral("Автоповтор циклів [L]"), page);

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

  // Custom User Presets
  auto *custom_group = new QGroupBox(QStringLiteral("Власні збережені пресети"), page);
  auto *custom_outer = new QVBoxLayout(custom_group);
  custom_outer->setSpacing(8);

  auto *custom_add_row = new QHBoxLayout();
  custom_add_row->setSpacing(8);
  tm_preset_name_edit_ = new QLineEdit(custom_group);
  tm_preset_name_edit_->setPlaceholderText(
    QStringLiteral("Назва нового пресету (напр.: Кава, Медитація)..."));
  tm_preset_name_edit_->setMinimumHeight(32);

  auto *save_preset_btn = new QPushButton(QStringLiteral("＋ Зберегти поточний час"), custom_group);
  save_preset_btn->setMinimumHeight(32);
  custom_add_row->addWidget(tm_preset_name_edit_, 1);
  custom_add_row->addWidget(save_preset_btn);
  custom_outer->addLayout(custom_add_row);

  custom_presets_container_ = new QWidget(custom_group);
  custom_presets_grid_ = new QGridLayout(custom_presets_container_);
  custom_presets_grid_->setContentsMargins(0, 0, 0, 0);
  custom_presets_grid_->setSpacing(6);
  custom_outer->addWidget(custom_presets_container_);
  layout->addWidget(custom_group);

  QObject::connect(save_preset_btn, &QPushButton::clicked, this,
                   &MainWindow::on_save_custom_preset);
  QObject::connect(tm_preset_name_edit_, &QLineEdit::returnPressed, this,
                   &MainWindow::on_save_custom_preset);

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

  // Audio Alert Configuration
  auto *audio_group = new QGroupBox(QStringLiteral("Звукові сповіщення"), page);
  auto *audio_row = new QHBoxLayout(audio_group);
  audio_row->setSpacing(10);

  tone_combo_ = new QComboBox(audio_group);
  tone_combo_->addItem(QStringLiteral("Хронометр (біп)"));
  tone_combo_->addItem(QStringLiteral("М'який дзвіночок"));
  tone_combo_->addItem(QStringLiteral("Спорт-тривога"));

  auto *vol_lbl = new QLabel(QStringLiteral("Гучність:"), audio_group);
  volume_slider_ = new QSlider(Qt::Horizontal, audio_group);
  volume_slider_->setRange(0, 100);
  volume_slider_->setValue(75);
  volume_slider_->setFixedWidth(120);

  auto *test_sound_btn = new QPushButton(QStringLiteral("Тест звуку"), audio_group);
  overtime_repeat_check_ =
    new QCheckBox(QStringLiteral("Повторювати кожні 5 с при простроченні"), audio_group);
  overtime_repeat_check_->setChecked(true);

  audio_row->addWidget(tone_combo_);
  audio_row->addWidget(vol_lbl);
  audio_row->addWidget(volume_slider_);
  audio_row->addWidget(test_sound_btn);
  audio_row->addWidget(overtime_repeat_check_);
  audio_row->addStretch(1);
  layout->addWidget(audio_group);

  QObject::connect(tone_combo_, &QComboBox::currentIndexChanged, this, [this](int idx) {
    sound_player_.set_tone(static_cast<sw::core::AlertTone>(std::clamp(idx, 0, 2)));
  });
  QObject::connect(volume_slider_, &QSlider::valueChanged, this,
                   [this](int val) { sound_player_.set_volume(static_cast<double>(val) / 100.0); });
  QObject::connect(test_sound_btn, &QPushButton::clicked, this, [this]() { sound_player_.play(); });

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

QWidget *MainWindow::create_interval_page() {
  auto *page = new QWidget(this);
  auto *layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 4, 0, 0);
  layout->setSpacing(10);

  auto *ctrl_row = new QHBoxLayout();
  ctrl_row->setSpacing(8);

  iv_start_btn_ = new QPushButton(QStringLiteral("▶ Старт інтервалів [Space]"), page);
  iv_start_btn_->setObjectName(QStringLiteral("PrimaryActionBtn"));
  iv_start_btn_->setMinimumHeight(40);

  iv_prev_btn_ = new QPushButton(QStringLiteral("« Попередній"), page);
  iv_prev_btn_->setMinimumHeight(40);

  iv_next_btn_ = new QPushButton(QStringLiteral("Наступний »"), page);
  iv_next_btn_->setMinimumHeight(40);

  iv_reset_btn_ = new QPushButton(QStringLiteral("↺ Скинути [R]"), page);
  iv_reset_btn_->setMinimumHeight(40);

  ctrl_row->addWidget(iv_start_btn_, 2);
  ctrl_row->addWidget(iv_prev_btn_, 1);
  ctrl_row->addWidget(iv_next_btn_, 1);
  ctrl_row->addWidget(iv_reset_btn_, 1);
  layout->addLayout(ctrl_row);

  // Built-in programs
  auto *prog_row = new QHBoxLayout();
  prog_row->setSpacing(8);

  auto *pomo_btn = new QPushButton(QStringLiteral("Помодоро (25/5/15 ×4)"), page);
  auto *tabata_btn = new QPushButton(QStringLiteral("Табата (20с/10с ×8)"), page);
  auto *hiit_btn = new QPushButton(QStringLiteral("HIIT (45с/15с ×6)"), page);
  pomo_btn->setMinimumHeight(34);
  tabata_btn->setMinimumHeight(34);
  hiit_btn->setMinimumHeight(34);

  prog_row->addWidget(pomo_btn);
  prog_row->addWidget(tabata_btn);
  prog_row->addWidget(hiit_btn);
  layout->addLayout(prog_row);

  // Custom interval builder
  auto *builder_group = new QGroupBox(QStringLiteral("Конструктор власних інтервалів"), page);
  auto *b_row = new QHBoxLayout(builder_group);
  b_row->setSpacing(6);

  iv_work_min_spin_ = new QSpinBox(builder_group);
  iv_work_min_spin_->setRange(0, 120);
  iv_work_min_spin_->setValue(25);
  iv_work_min_spin_->setPrefix(QStringLiteral("Робота: "));
  iv_work_min_spin_->setSuffix(QStringLiteral(" хв"));

  iv_work_sec_spin_ = new QSpinBox(builder_group);
  iv_work_sec_spin_->setRange(0, 59);
  iv_work_sec_spin_->setValue(0);
  iv_work_sec_spin_->setSuffix(QStringLiteral(" с"));

  iv_rest_sec_spin_ = new QSpinBox(builder_group);
  iv_rest_sec_spin_->setRange(0, 3600);
  iv_rest_sec_spin_->setValue(300);
  iv_rest_sec_spin_->setPrefix(QStringLiteral("Перерва: "));
  iv_rest_sec_spin_->setSuffix(QStringLiteral(" с"));

  iv_rounds_spin_ = new QSpinBox(builder_group);
  iv_rounds_spin_->setRange(1, 30);
  iv_rounds_spin_->setValue(4);
  iv_rounds_spin_->setPrefix(QStringLiteral("Раундів: "));

  iv_long_break_spin_ = new QSpinBox(builder_group);
  iv_long_break_spin_->setRange(0, 60);
  iv_long_break_spin_->setValue(15);
  iv_long_break_spin_->setPrefix(QStringLiteral("Довга: "));
  iv_long_break_spin_->setSuffix(QStringLiteral(" хв"));

  auto *apply_iv_btn = new QPushButton(QStringLiteral("Застосувати"), builder_group);

  b_row->addWidget(iv_work_min_spin_);
  b_row->addWidget(iv_work_sec_spin_);
  b_row->addWidget(iv_rest_sec_spin_);
  b_row->addWidget(iv_rounds_spin_);
  b_row->addWidget(iv_long_break_spin_);
  b_row->addWidget(apply_iv_btn);
  layout->addWidget(builder_group);

  // Stage queue table
  iv_stages_table_ = new QTableWidget(0, 3, page);
  iv_stages_table_->setHorizontalHeaderLabels(
    {QStringLiteral("Статус"), QStringLiteral("Етап"), QStringLiteral("Тривалість")});
  iv_stages_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  iv_stages_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
  iv_stages_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  iv_stages_table_->verticalHeader()->setVisible(false);
  iv_stages_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  iv_stages_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  iv_stages_table_->setAlternatingRowColors(true);
  layout->addWidget(iv_stages_table_, 1);

  QObject::connect(iv_start_btn_, &QPushButton::clicked, this, &MainWindow::on_interval_toggle);
  QObject::connect(iv_prev_btn_, &QPushButton::clicked, this, &MainWindow::on_interval_prev);
  QObject::connect(iv_next_btn_, &QPushButton::clicked, this, &MainWindow::on_interval_next);
  QObject::connect(iv_reset_btn_, &QPushButton::clicked, this, &MainWindow::on_interval_reset);
  QObject::connect(apply_iv_btn, &QPushButton::clicked, this,
                   &MainWindow::apply_custom_interval_program);

  QObject::connect(pomo_btn, &QPushButton::clicked, this, [this]() {
    (void)interval_timer_.set_program(sw::core::IntervalTimer::pomodoro_program());
    refresh_interval_stages_table();
    on_tick();
  });
  QObject::connect(tabata_btn, &QPushButton::clicked, this, [this]() {
    (void)interval_timer_.set_program(sw::core::IntervalTimer::tabata_program());
    refresh_interval_stages_table();
    on_tick();
  });
  QObject::connect(hiit_btn, &QPushButton::clicked, this, [this]() {
    (void)interval_timer_.set_program(sw::core::IntervalTimer::hiit_program());
    refresh_interval_stages_table();
    on_tick();
  });

  refresh_interval_stages_table();
  return page;
}

QWidget *MainWindow::create_multi_timer_page() {
  auto *page = new QWidget(this);
  auto *layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 4, 0, 0);
  layout->setSpacing(10);

  auto *add_row = new QHBoxLayout();
  add_row->setSpacing(8);

  mt_name_edit_ = new QLineEdit(page);
  mt_name_edit_->setPlaceholderText(QStringLiteral("Назва таймера (напр.: Кава, Мітинг, Білд)..."));
  mt_name_edit_->setMinimumHeight(38);

  mt_dur_edit_ = new QLineEdit(page);
  mt_dur_edit_->setPlaceholderText(QStringLiteral("Час (напр.: 5m, 01:30, 45s)"));
  mt_dur_edit_->setText(QStringLiteral("5m"));
  mt_dur_edit_->setFixedWidth(180);
  mt_dur_edit_->setMinimumHeight(38);

  auto *add_btn = new QPushButton(QStringLiteral("＋ Додати і запустити"), page);
  add_btn->setObjectName(QStringLiteral("PrimaryActionBtn"));
  add_btn->setMinimumHeight(38);

  add_row->addWidget(mt_name_edit_, 1);
  add_row->addWidget(mt_dur_edit_);
  add_row->addWidget(add_btn);
  layout->addLayout(add_row);

  mt_table_ = new QTableWidget(0, 4, page);
  mt_table_->setHorizontalHeaderLabels({
    QStringLiteral("Назва"),
    QStringLiteral("Залишок / Прострочення"),
    QStringLiteral("Статус"),
    QStringLiteral("Керування"),
  });
  mt_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  mt_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  mt_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  mt_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  mt_table_->verticalHeader()->setVisible(false);
  mt_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  mt_table_->setAlternatingRowColors(true);
  mt_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  layout->addWidget(mt_table_, 1);

  QObject::connect(add_btn, &QPushButton::clicked, this, &MainWindow::on_add_multi_timer);
  QObject::connect(mt_name_edit_, &QLineEdit::returnPressed, this, &MainWindow::on_add_multi_timer);
  QObject::connect(mt_dur_edit_, &QLineEdit::returnPressed, this, &MainWindow::on_add_multi_timer);

  return page;
}

void MainWindow::setup_shortcuts() {
  auto *space_sc = new QShortcut(QKeySequence(Qt::Key_Space), this);
  QObject::connect(space_sc, &QShortcut::activated, this, [this]() {
    if (active_tab_ == ActiveTab::Stopwatch) {
      on_stopwatch_toggle();
    } else if (active_tab_ == ActiveTab::Timer) {
      on_timer_toggle();
    } else if (active_tab_ == ActiveTab::Interval) {
      on_interval_toggle();
    } else if (const auto *urgent = multi_timers_.most_urgent(); urgent != nullptr) {
      (void)multi_timers_.toggle(urgent->id);
      on_tick();
    }
  });

  auto *lap_sc = new QShortcut(QKeySequence(Qt::Key_L), this);
  QObject::connect(lap_sc, &QShortcut::activated, this, [this]() {
    if (active_tab_ == ActiveTab::Stopwatch) {
      on_stopwatch_lap();
    } else if (active_tab_ == ActiveTab::Timer) {
      tm_repeat_check_->toggle();
    } else if (active_tab_ == ActiveTab::Interval) {
      on_interval_next();
    }
  });

  auto *reset_sc = new QShortcut(QKeySequence(Qt::Key_R), this);
  QObject::connect(reset_sc, &QShortcut::activated, this, [this]() {
    if (active_tab_ == ActiveTab::Stopwatch) {
      on_stopwatch_reset();
    } else if (active_tab_ == ActiveTab::Timer) {
      on_timer_reset();
    } else if (active_tab_ == ActiveTab::Interval) {
      on_interval_reset();
    } else if (const auto *urgent = multi_timers_.most_urgent(); urgent != nullptr) {
      (void)multi_timers_.reset(urgent->id);
      on_tick();
    }
  });

  auto *tab1_sc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+1")), this);
  QObject::connect(tab1_sc, &QShortcut::activated, this,
                   [this]() { switch_tab(ActiveTab::Stopwatch); });

  auto *tab2_sc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+2")), this);
  QObject::connect(tab2_sc, &QShortcut::activated, this,
                   [this]() { switch_tab(ActiveTab::Timer); });

  auto *tab3_sc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+3")), this);
  QObject::connect(tab3_sc, &QShortcut::activated, this,
                   [this]() { switch_tab(ActiveTab::Interval); });

  auto *tab4_sc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+4")), this);
  QObject::connect(tab4_sc, &QShortcut::activated, this,
                   [this]() { switch_tab(ActiveTab::MultiTimer); });
}

void MainWindow::switch_tab(ActiveTab tab) {
  active_tab_ = tab;
  tab_sw_btn_->setChecked(tab == ActiveTab::Stopwatch);
  tab_tm_btn_->setChecked(tab == ActiveTab::Timer);
  tab_iv_btn_->setChecked(tab == ActiveTab::Interval);
  tab_mt_btn_->setChecked(tab == ActiveTab::MultiTimer);
  pages_stack_->setCurrentIndex(static_cast<int>(tab));
  on_tick();
}

void MainWindow::play_alert_sound() const {
  if (sound_check_ != nullptr && sound_check_->isChecked()) {
    sound_player_.play();
  }
}

void MainWindow::on_tick() {
  if (timer_.update()) {
    last_overtime_beep_bucket_ = 0;
    play_alert_sound();
    if (tray_icon_ != nullptr && tray_icon_->isVisible()) {
      tray_icon_->showMessage(QStringLiteral("Таймер завершено!"),
                              QStringLiteral("Заданий час (%1) вийшов.")
                                .arg(QString::fromStdString(
                                  sw::core::format_digital(timer_.active_target(), true, false))),
                              QSystemTrayIcon::Information, 5000);
    }
    statusBar()->showMessage(QStringLiteral("ЧАС ТАЙМЕРА ВИЙШОВ!"), 8000);
  } else if (timer_.is_finished() && overtime_repeat_check_ != nullptr &&
             overtime_repeat_check_->isChecked()) {
    const auto bucket = timer_.overtime().count() / 5'000;
    if (bucket > 0 && bucket != last_overtime_beep_bucket_) {
      last_overtime_beep_bucket_ = bucket;
      play_alert_sound();
    }
  } else if (!timer_.is_finished()) {
    last_overtime_beep_bucket_ = -1;
  }

  const auto iv_res = interval_timer_.update();
  if (iv_res.stage_changed) {
    refresh_interval_stages_table();
    play_alert_sound();
    if (iv_res.program_completed) {
      statusBar()->showMessage(QStringLiteral("Інтервальну програму завершено!"), 8000);
      if (tray_icon_ != nullptr && tray_icon_->isVisible()) {
        tray_icon_->showMessage(QStringLiteral("Інтервали завершено!"),
                                QString::fromStdString(interval_timer_.program().name),
                                QSystemTrayIcon::Information, 5000);
      }
    } else if (const auto *st = interval_timer_.current_stage(); st != nullptr) {
      statusBar()->showMessage(
        QStringLiteral("Наступний етап: %1").arg(QString::fromStdString(st->label)), 5000);
      if (tray_icon_ != nullptr && tray_icon_->isVisible()) {
        tray_icon_->showMessage(QStringLiteral("Новий етап інтервалу"),
                                QString::fromStdString(st->label), QSystemTrayIcon::Information,
                                4000);
      }
    }
  }

  const auto finished_multi = multi_timers_.update_all();
  for (const auto id : finished_multi) {
    play_alert_sound();
    if (const auto *item = multi_timers_.find(id); item != nullptr) {
      const QString msg =
        QStringLiteral("Таймер «%1» завершено!").arg(QString::fromStdString(item->name));
      statusBar()->showMessage(msg, 8000);
      if (tray_icon_ != nullptr && tray_icon_->isVisible()) {
        tray_icon_->showMessage(QStringLiteral("Мульти-таймер завершено"), msg,
                                QSystemTrayIcon::Information, 5000);
      }
    }
  }
  update_multi_timer_rows();

  // Decide which mode to show on the mini-window if one of them is actively running
  ActiveTab mini_mode = active_tab_;
  if (multi_timers_.any_active() && !stopwatch_.is_running() && !timer_.is_running() &&
      !timer_.is_finished() && !interval_timer_.is_running()) {
    mini_mode = ActiveTab::MultiTimer;
  } else if (interval_timer_.is_running() && !stopwatch_.is_running() && !timer_.is_running()) {
    mini_mode = ActiveTab::Interval;
  } else if (stopwatch_.is_running() && !timer_.is_running() && !timer_.is_finished() &&
             !interval_timer_.is_running()) {
    mini_mode = ActiveTab::Stopwatch;
  } else if ((timer_.is_running() || timer_.is_finished()) && !stopwatch_.is_running() &&
             !interval_timer_.is_running()) {
    mini_mode = ActiveTab::Timer;
  }

  auto update_board_instance = [this](DigitalBoardWidget *target_board, ActiveTab mode) {
    if (target_board == nullptr) {
      return;
    }
    if (mode == ActiveTab::Stopwatch) {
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
    } else if (mode == ActiveTab::Timer) {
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
    } else if (mode == ActiveTab::Interval) {
      const auto *st = interval_timer_.current_stage();
      const QString stage_lbl =
        (st != nullptr) ? QString::fromStdString(st->label) : QStringLiteral("—");
      target_board->set_mode_title(QStringLiteral("ІНТЕРВАЛИ // %1 [%2/%3]")
                                     .arg(stage_lbl)
                                     .arg(interval_timer_.current_stage_index() + 1U)
                                     .arg(interval_timer_.stage_count()));

      const auto st_state = interval_timer_.state();
      if (st_state == sw::core::IntervalState::Running) {
        target_board->set_status_text(QStringLiteral("АКТИВНИЙ"), true, false);
      } else if (st_state == sw::core::IntervalState::Paused) {
        target_board->set_status_text(QStringLiteral("ПАУЗА"), false, false);
      } else if (st_state == sw::core::IntervalState::Completed) {
        target_board->set_status_text(QStringLiteral("ЗАВЕРШЕНО"), true, true);
      } else {
        target_board->set_status_text(QStringLiteral("ГОТОВИЙ"), false, false);
      }

      QString main_str;
      QString millis_str;
      split_digital_for_board(interval_timer_.stage_remaining(), main_str, millis_str);
      target_board->set_main_time(main_str, millis_str);

      target_board->set_sub_left(QStringLiteral("ПРОГРАМА: ") +
                                 QString::fromStdString(interval_timer_.program().name));
      target_board->set_sub_right(QStringLiteral("ЗАГАЛЬНИЙ ПРОГРЕС: %1%")
                                    .arg(interval_timer_.total_progress() * 100.0, 0, 'f', 1));
      target_board->set_progress(interval_timer_.stage_progress(), true);
    } else {
      const auto *urgent = multi_timers_.most_urgent();
      if (urgent == nullptr) {
        target_board->set_mode_title(QStringLiteral("МУЛЬТИ-ТАЙМЕРИ // ПУСТО"));
        target_board->set_status_text(QStringLiteral("НЕМАЄ"), false, false);
        target_board->set_main_time(QStringLiteral("00:00:00"), QStringLiteral(".000"));
        target_board->set_sub_left(QStringLiteral("ДОДАЙТЕ ТАЙМЕР У СПИСОК НИЖЧЕ"));
        target_board->set_sub_right(QStringLiteral("АКТИВНИХ: 0"));
        target_board->set_progress(0.0, false);
      } else {
        const auto &tm = urgent->timer;
        const bool finished = tm.is_finished();
        const auto disp_ms = finished ? tm.overtime() : tm.remaining();
        target_board->set_mode_title(
          QStringLiteral("МУЛЬТИ // %1").arg(QString::fromStdString(urgent->name)));
        if (tm.is_running()) {
          target_board->set_status_text(QStringLiteral("ВІДЛІК"), true, false);
        } else if (finished) {
          const bool flash_on = ((disp_ms.count() / 350) % 2) == 0;
          target_board->set_status_text(QStringLiteral("ЧАС ВИЙШОВ!"), true, flash_on);
        } else if (tm.state() == sw::core::TimerState::Paused) {
          target_board->set_status_text(QStringLiteral("ПАУЗА"), false, false);
        } else {
          target_board->set_status_text(QStringLiteral("ГОТОВИЙ"), false, false);
        }

        QString main_str;
        QString millis_str;
        split_digital_for_board(disp_ms, main_str, millis_str);
        target_board->set_main_time(main_str, millis_str,
                                    finished ? QStringLiteral("+") : QString());
        target_board->set_sub_left(
          QStringLiteral("НАЙБЛИЖЧИЙ: %1").arg(QString::fromStdString(urgent->name)));
        target_board->set_sub_right(
          QStringLiteral("УСЬОГО ТАЙМЕРІВ: %1").arg(multi_timers_.size()));
        target_board->set_progress(tm.progress(), true);
      }
    }
  };

  update_board_instance(board_, active_tab_);
  if (mini_window_ != nullptr) {
    update_board_instance(mini_window_->board(), mini_mode);
    const auto *urgent = multi_timers_.most_urgent();
    const bool mini_running = (mini_mode == ActiveTab::Stopwatch) ? stopwatch_.is_running()
                              : (mini_mode == ActiveTab::Timer)   ? timer_.is_running()
                              : (mini_mode == ActiveTab::Interval)
                                ? interval_timer_.is_running()
                                : (urgent != nullptr && urgent->timer.is_running());
    mini_window_->update_controls(mini_running, mini_mode == ActiveTab::Stopwatch);
  }

  if (tray_icon_ != nullptr) {
    if (mini_mode == ActiveTab::Stopwatch) {
      tray_icon_->setToolTip(
        QStringLiteral("Секундомір: ") +
        QString::fromStdString(sw::core::format_digital(stopwatch_.elapsed(), true, false)));
    } else if (mini_mode == ActiveTab::Timer) {
      tray_icon_->setToolTip(
        QStringLiteral("Таймер: ") +
        QString::fromStdString(sw::core::format_digital(timer_.remaining(), true, false)));
    } else if (mini_mode == ActiveTab::Interval) {
      tray_icon_->setToolTip(QStringLiteral("Інтервал: ") +
                             QString::fromStdString(sw::core::format_digital(
                               interval_timer_.stage_remaining(), true, false)));
    } else if (const auto *urgent = multi_timers_.most_urgent(); urgent != nullptr) {
      tray_icon_->setToolTip(QStringLiteral("%1: %2").arg(
        QString::fromStdString(urgent->name),
        QString::fromStdString(sw::core::format_digital(urgent->timer.remaining(), true, false))));
    }
  }

  // Update button captions
  sw_start_btn_->setText(stopwatch_.is_running() ? QStringLiteral("⏸ Пауза [Space]")
                                                 : QStringLiteral("▶ Старт [Space]"));
  sw_lap_btn_->setEnabled(stopwatch_.state() != sw::core::StopwatchState::Idle);

  tm_start_btn_->setText(timer_.is_running() ? QStringLiteral("⏸ Пауза [Space]")
                                             : QStringLiteral("▶ Старт відліку [Space]"));

  if (iv_start_btn_ != nullptr) {
    iv_start_btn_->setText(interval_timer_.is_running()
                             ? QStringLiteral("⏸ Пауза [Space]")
                             : QStringLiteral("▶ Старт інтервалів [Space]"));
  }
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
      QStringLiteral("Найшвидше: #%1 (%2)")
        .arg(stats->fastest_lap_number)
        .arg(QString::fromStdString(sw::core::format_digital(stats->fastest_split, false, true))));
    stat_worst_lbl_->setText(
      QStringLiteral("Найповільніше: #%1 (%2)")
        .arg(stats->slowest_lap_number)
        .arg(QString::fromStdString(sw::core::format_digital(stats->slowest_split, false, true))));
    stat_avg_lbl_->setText(
      QStringLiteral("Середнє: %1")
        .arg(QString::fromStdString(sw::core::format_digital(stats->average_split, false, true))));
  } else {
    stat_count_lbl_->setText(QStringLiteral("Кіл: 0"));
    stat_best_lbl_->setText(QStringLiteral("Найшвидше: —"));
    stat_worst_lbl_->setText(QStringLiteral("Найповільніше: —"));
    stat_avg_lbl_->setText(QStringLiteral("Середнє: —"));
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

void MainWindow::load_settings() {
  QSettings settings;

  const int theme_idx = std::clamp(settings.value(QStringLiteral("board/theme"), 0).toInt(), 0, 3);
  theme_combo_->setCurrentIndex(theme_idx);

  const int font_idx =
    std::clamp(settings.value(QStringLiteral("board/font_style"), 0).toInt(), 0, 2);
  font_combo_->setCurrentIndex(font_idx);

  sound_check_->setChecked(settings.value(QStringLiteral("audio/enabled"), true).toBool());

  const int tone_idx = std::clamp(settings.value(QStringLiteral("audio/tone"), 0).toInt(), 0, 2);
  tone_combo_->setCurrentIndex(tone_idx);
  sound_player_.set_tone(static_cast<sw::core::AlertTone>(tone_idx));

  const int vol_pct =
    std::clamp(settings.value(QStringLiteral("audio/volume"), 75).toInt(), 0, 100);
  volume_slider_->setValue(vol_pct);
  sound_player_.set_volume(static_cast<double>(vol_pct) / 100.0);

  overtime_repeat_check_->setChecked(
    settings.value(QStringLiteral("audio/overtime_repeat"), true).toBool());

  const bool pin_top = settings.value(QStringLiteral("window/pin_top"), false).toBool();
  if (pin_top) {
    pin_top_check_->setChecked(true);
  }

  if (const QByteArray geom = settings.value(QStringLiteral("window/geometry")).toByteArray();
      !geom.isEmpty()) {
    restoreGeometry(geom);
  }

  if (mini_window_ != nullptr) {
    if (settings.contains(QStringLiteral("mini/pos"))) {
      const QPoint pos = settings.value(QStringLiteral("mini/pos")).toPoint();
      const QSize sz = settings.value(QStringLiteral("mini/size"), mini_window_->size()).toSize();
      mini_window_->apply_saved_geometry(pos, sz);
    }
    mini_window_->set_opacity_percent(settings.value(QStringLiteral("mini/opacity"), 95).toInt());
    mini_window_->set_digits_only_mode(
      settings.value(QStringLiteral("mini/digits_only"), false).toBool());
  }

  const auto target_ms =
    settings.value(QStringLiteral("timer/target_ms"), static_cast<qlonglong>(300'000)).toLongLong();
  if (target_ms > 0) {
    const auto dur = std::chrono::milliseconds{target_ms};
    timer_.set_target(dur);
    sync_spinboxes_from_target(dur);
  }

  const bool auto_rep = settings.value(QStringLiteral("timer/auto_repeat"), false).toBool();
  tm_repeat_check_->setChecked(auto_rep);
  timer_.set_auto_repeat(auto_rep);

  const QString serialized_presets =
    settings.value(QStringLiteral("timer/custom_presets")).toString();
  custom_presets_ = sw::core::PresetStore::deserialize(serialized_presets.toStdString());
  rebuild_custom_presets_ui();

  const int tab_idx = std::clamp(settings.value(QStringLiteral("ui/active_tab"), 0).toInt(), 0, 3);
  switch_tab(static_cast<ActiveTab>(tab_idx));
}

void MainWindow::save_settings() const {
  QSettings settings;
  settings.setValue(QStringLiteral("board/theme"), theme_combo_->currentIndex());
  settings.setValue(QStringLiteral("board/font_style"), font_combo_->currentIndex());
  settings.setValue(QStringLiteral("audio/enabled"), sound_check_->isChecked());
  settings.setValue(QStringLiteral("audio/tone"), tone_combo_->currentIndex());
  settings.setValue(QStringLiteral("audio/volume"), volume_slider_->value());
  settings.setValue(QStringLiteral("audio/overtime_repeat"), overtime_repeat_check_->isChecked());
  settings.setValue(QStringLiteral("window/pin_top"), pin_top_check_->isChecked());
  settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
  settings.setValue(QStringLiteral("ui/active_tab"), static_cast<int>(active_tab_));
  settings.setValue(QStringLiteral("timer/target_ms"),
                    static_cast<qlonglong>(timer_.target().count()));
  settings.setValue(QStringLiteral("timer/auto_repeat"), timer_.auto_repeat());
  settings.setValue(QStringLiteral("timer/custom_presets"),
                    QString::fromStdString(custom_presets_.serialize()));

  if (mini_window_ != nullptr) {
    if (mini_window_->has_positioned()) {
      settings.setValue(QStringLiteral("mini/pos"), mini_window_->pos());
      settings.setValue(QStringLiteral("mini/size"), mini_window_->size());
    }
    settings.setValue(QStringLiteral("mini/opacity"), mini_window_->opacity_percent());
    settings.setValue(QStringLiteral("mini/digits_only"), mini_window_->digits_only_mode());
  }
}

void MainWindow::on_save_custom_preset() {
  const std::string name = tm_preset_name_edit_->text().trimmed().toStdString();
  const auto dur = sw::core::compose(tm_hours_spin_->value(), tm_minutes_spin_->value(),
                                     tm_seconds_spin_->value(), 0);
  if (name.empty()) {
    statusBar()->showMessage(QStringLiteral("Введіть назву для власного пресету."), 3000);
    return;
  }
  if (dur.count() <= 0) {
    statusBar()->showMessage(QStringLiteral("Тривалість пресету має бути більшою за 0."), 3000);
    return;
  }
  if (custom_presets_.upsert(name, dur)) {
    tm_preset_name_edit_->clear();
    rebuild_custom_presets_ui();
    save_settings();
    statusBar()->showMessage(
      QStringLiteral("Збережено власний пресет: %1 (%2)")
        .arg(QString::fromStdString(name), QString::fromStdString(sw::core::format_compact(dur))),
      3000);
  }
}

void MainWindow::rebuild_custom_presets_ui() {
  if (custom_presets_grid_ == nullptr || custom_presets_container_ == nullptr) {
    return;
  }
  while (QLayoutItem *item = custom_presets_grid_->takeAt(0)) {
    if (QWidget *w = item->widget()) {
      w->deleteLater();
    }
    delete item;
  }

  const auto &list = custom_presets_.presets();
  if (list.empty()) {
    auto *empty_lbl =
      new QLabel(QStringLiteral("Поки немає власних пресетів. Задайте час і натисніть «＋»."),
                 custom_presets_container_);
    empty_lbl->setStyleSheet(QStringLiteral("color: #8B949E; font-style: italic;"));
    custom_presets_grid_->addWidget(empty_lbl, 0, 0);
    return;
  }

  for (std::size_t i = 0; i < list.size(); ++i) {
    const auto &preset = list[i];
    auto *cell = new QWidget(custom_presets_container_);
    auto *row = new QHBoxLayout(cell);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(3);

    auto *apply_btn =
      new QPushButton(QStringLiteral("%1 (%2)").arg(
                        QString::fromStdString(preset.name),
                        QString::fromStdString(sw::core::format_compact(preset.duration))),
                      cell);
    apply_btn->setMinimumHeight(32);

    auto *del_btn = new QPushButton(QStringLiteral("×"), cell);
    del_btn->setFixedSize(28, 32);
    del_btn->setToolTip(QStringLiteral("Видалити пресет"));

    const auto dur = preset.duration;
    const std::string preset_name = preset.name;
    QObject::connect(apply_btn, &QPushButton::clicked, this, [this, dur, preset_name]() {
      timer_.set_target(dur);
      sync_spinboxes_from_target(dur);
      statusBar()->showMessage(
        QStringLiteral("Застосовано пресет «%1»").arg(QString::fromStdString(preset_name)), 3000);
    });
    QObject::connect(del_btn, &QPushButton::clicked, this, [this, preset_name]() {
      if (custom_presets_.remove(preset_name)) {
        rebuild_custom_presets_ui();
        save_settings();
        statusBar()->showMessage(
          QStringLiteral("Видалено пресет «%1»").arg(QString::fromStdString(preset_name)), 3000);
      }
    });

    row->addWidget(apply_btn, 1);
    row->addWidget(del_btn);
    custom_presets_grid_->addWidget(cell, static_cast<int>(i / 3U), static_cast<int>(i % 3U));
  }
}

void MainWindow::on_interval_toggle() {
  interval_timer_.toggle();
  refresh_interval_stages_table();
  on_tick();
}

void MainWindow::on_interval_reset() {
  interval_timer_.reset();
  refresh_interval_stages_table();
  on_tick();
}

void MainWindow::on_interval_next() {
  if (interval_timer_.skip_stage()) {
    refresh_interval_stages_table();
    on_tick();
  }
}

void MainWindow::on_interval_prev() {
  if (interval_timer_.previous_stage()) {
    refresh_interval_stages_table();
    on_tick();
  }
}

void MainWindow::apply_custom_interval_program() {
  const auto work_dur =
    sw::core::compose(0, iv_work_min_spin_->value(), iv_work_sec_spin_->value(), 0);
  const auto rest_dur = std::chrono::seconds{iv_rest_sec_spin_->value()};
  const auto rounds = static_cast<std::size_t>(iv_rounds_spin_->value());
  const auto long_break = std::chrono::minutes{iv_long_break_spin_->value()};

  if (work_dur.count() <= 0) {
    statusBar()->showMessage(QStringLiteral("Тривалість робочого етапу має бути більшою за 0."),
                             3000);
    return;
  }

  auto prog = sw::core::IntervalTimer::custom_program(
    std::format("Власна ({}/{} ×{})", sw::core::format_compact(work_dur),
                sw::core::format_compact(rest_dur), rounds),
    work_dur, rest_dur, rounds, long_break);
  if (interval_timer_.set_program(std::move(prog))) {
    refresh_interval_stages_table();
    on_tick();
    statusBar()->showMessage(QStringLiteral("Застосовано власну інтервальну програму."), 3000);
  }
}

void MainWindow::refresh_interval_stages_table() {
  if (iv_stages_table_ == nullptr) {
    return;
  }
  const auto &stages = interval_timer_.program().stages;
  iv_stages_table_->setRowCount(static_cast<int>(stages.size()));

  const std::size_t cur_idx = interval_timer_.current_stage_index();
  const bool completed = interval_timer_.is_completed();

  for (std::size_t i = 0; i < stages.size(); ++i) {
    const auto &st = stages[i];
    QString status_icon = QStringLiteral("○");
    QColor fg(200, 210, 220);

    if (completed || i < cur_idx) {
      status_icon = QStringLiteral("✓");
      fg = QColor(110, 125, 140);
    } else if (i == cur_idx) {
      status_icon = interval_timer_.is_running() ? QStringLiteral("▶") : QStringLiteral("●");
      fg = QColor(0, 255, 136);
    }

    auto *st_item = new QTableWidgetItem(status_icon);
    st_item->setTextAlignment(Qt::AlignCenter);
    st_item->setForeground(fg);

    auto *lbl_item = new QTableWidgetItem(QString::fromStdString(st.label));
    lbl_item->setForeground(fg);

    auto *dur_item =
      new QTableWidgetItem(QString::fromStdString(sw::core::format_compact(st.duration)));
    dur_item->setTextAlignment(Qt::AlignCenter);
    dur_item->setForeground(fg);

    const int row = static_cast<int>(i);
    iv_stages_table_->setItem(row, 0, st_item);
    iv_stages_table_->setItem(row, 1, lbl_item);
    iv_stages_table_->setItem(row, 2, dur_item);
  }
}

void MainWindow::on_add_multi_timer() {
  const auto parsed = sw::core::parse_duration(mt_dur_edit_->text().trimmed().toStdString());
  if (!parsed.has_value() || parsed->count() <= 0) {
    statusBar()->showMessage(QStringLiteral("Некоректний час. Приклад: 5m, 01:30, 45s, 10хв."),
                             4000);
    return;
  }
  const std::string name = mt_name_edit_->text().trimmed().toStdString();
  if (multi_timers_.add_timer(name, *parsed, true).has_value()) {
    mt_name_edit_->clear();
    rebuild_multi_timer_table();
    on_tick();
  }
}

void MainWindow::rebuild_multi_timer_table() {
  if (mt_table_ == nullptr) {
    return;
  }
  const auto &items = multi_timers_.timers();
  mt_table_->setRowCount(static_cast<int>(items.size()));

  for (std::size_t i = 0; i < items.size(); ++i) {
    const auto &item = items[i];
    const int row = static_cast<int>(i);
    const std::uint64_t id = item.id;

    auto *name_item = new QTableWidgetItem(QString::fromStdString(item.name));
    auto *time_item = new QTableWidgetItem(QStringLiteral("00:00:00"));
    time_item->setTextAlignment(Qt::AlignCenter);
    auto *status_item = new QTableWidgetItem(QStringLiteral("—"));
    status_item->setTextAlignment(Qt::AlignCenter);

    mt_table_->setItem(row, 0, name_item);
    mt_table_->setItem(row, 1, time_item);
    mt_table_->setItem(row, 2, status_item);

    auto *actions = new QWidget(mt_table_);
    auto *hbox = new QHBoxLayout(actions);
    hbox->setContentsMargins(4, 2, 4, 2);
    hbox->setSpacing(4);

    auto *toggle_b = new QPushButton(QStringLiteral("▶/⏸"), actions);
    auto *plus_b = new QPushButton(QStringLiteral("+1хв"), actions);
    auto *reset_b = new QPushButton(QStringLiteral("↺"), actions);
    auto *del_b = new QPushButton(QStringLiteral("×"), actions);
    toggle_b->setFixedHeight(26);
    plus_b->setFixedHeight(26);
    reset_b->setFixedHeight(26);
    del_b->setFixedHeight(26);

    QObject::connect(toggle_b, &QPushButton::clicked, this, [this, id]() {
      (void)multi_timers_.toggle(id);
      on_tick();
    });
    QObject::connect(plus_b, &QPushButton::clicked, this, [this, id]() {
      (void)multi_timers_.add_time(id, std::chrono::minutes{1});
      on_tick();
    });
    QObject::connect(reset_b, &QPushButton::clicked, this, [this, id]() {
      (void)multi_timers_.reset(id);
      on_tick();
    });
    QObject::connect(del_b, &QPushButton::clicked, this, [this, id]() {
      if (multi_timers_.remove_timer(id)) {
        rebuild_multi_timer_table();
        on_tick();
      }
    });

    hbox->addWidget(toggle_b);
    hbox->addWidget(plus_b);
    hbox->addWidget(reset_b);
    hbox->addWidget(del_b);
    mt_table_->setCellWidget(row, 3, actions);
    mt_table_->setRowHeight(row, 34);
  }
  update_multi_timer_rows();
}

void MainWindow::update_multi_timer_rows() {
  if (mt_table_ == nullptr) {
    return;
  }
  const auto &items = multi_timers_.timers();
  if (mt_table_->rowCount() != static_cast<int>(items.size())) {
    return;
  }
  for (std::size_t i = 0; i < items.size(); ++i) {
    const auto &item = items[i];
    const int row = static_cast<int>(i);
    const bool finished = item.timer.is_finished();
    const auto disp = finished ? item.timer.overtime() : item.timer.remaining();
    const QString time_str = (finished ? QStringLiteral("+") : QString()) +
                             QString::fromStdString(sw::core::format_digital(disp, true, false));

    QString status_str = QStringLiteral("Готовий");
    QColor fg(210, 220, 230);
    if (item.timer.is_running()) {
      status_str = QStringLiteral("▶ Відлік");
      fg = QColor(0, 255, 136);
    } else if (finished) {
      status_str = QStringLiteral("Час вийшов!");
      fg = QColor(255, 75, 105);
    } else if (item.timer.state() == sw::core::TimerState::Paused) {
      status_str = QStringLiteral("⏸ Пауза");
      fg = QColor(255, 185, 40);
    }

    if (auto *t_it = mt_table_->item(row, 1); t_it != nullptr) {
      t_it->setText(time_str);
      t_it->setForeground(fg);
    }
    if (auto *s_it = mt_table_->item(row, 2); s_it != nullptr) {
      s_it->setText(status_str);
      s_it->setForeground(fg);
    }
  }
}

} // namespace sw::gui
