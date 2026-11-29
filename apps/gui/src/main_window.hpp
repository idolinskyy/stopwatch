#pragma once

#include "digital_board_widget.hpp"
#include "mini_board_window.hpp"

#include <core/stopwatch.hpp>
#include <core/timer.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QSystemTrayIcon>
#include <QTableWidget>
#include <QTimer>

namespace sw::gui {

class MainWindow final : public QMainWindow {
public:
  explicit MainWindow(const QString &electro_font_family, QWidget *parent = nullptr);
  ~MainWindow() override;

  MainWindow(const MainWindow &) = delete;
  MainWindow &operator=(const MainWindow &) = delete;

protected:
  void changeEvent(QEvent *event) override;
  void closeEvent(QCloseEvent *event) override;

private:
  enum class ActiveTab {
    Stopwatch = 0,
    Timer = 1,
  };

  void setup_ui(const QString &electro_font_family);
  void setup_tray_icon();
  void setup_shortcuts();
  void apply_stylesheet();

  QWidget *create_stopwatch_page();
  QWidget *create_timer_page();

  void switch_tab(ActiveTab tab);
  void on_tick();

  // Stopwatch actions
  void on_stopwatch_toggle();
  void on_stopwatch_lap();
  void on_stopwatch_reset();
  void refresh_laps_table();
  void copy_laps_markdown();
  void copy_laps_csv();
  void export_laps_csv_file();

  // Timer actions
  void on_timer_toggle();
  void on_timer_reset();
  void on_timer_restart();
  void apply_spinbox_duration();
  void apply_quick_text_duration();
  void sync_spinboxes_from_target(std::chrono::milliseconds duration);

  // Tray & Mini-board mode
  void enter_mini_tray_mode();
  void restore_from_mini_tray();
  [[nodiscard]] bool is_any_timer_active() const noexcept;

  sw::core::Stopwatch stopwatch_{};
  sw::core::CountdownTimer timer_{std::chrono::minutes{5}};
  ActiveTab active_tab_{ActiveTab::Stopwatch};

  DigitalBoardWidget *board_{nullptr};
  MiniBoardWindow *mini_window_{nullptr};
  QSystemTrayIcon *tray_icon_{nullptr};
  QTimer *tick_timer_{nullptr};

  // Header controls
  QPushButton *tab_sw_btn_{nullptr};
  QPushButton *tab_tm_btn_{nullptr};
  QComboBox *theme_combo_{nullptr};
  QComboBox *font_combo_{nullptr};
  QCheckBox *sound_check_{nullptr};
  QCheckBox *pin_top_check_{nullptr};
  QPushButton *mini_mode_btn_{nullptr};

  QStackedWidget *pages_stack_{nullptr};

  // Stopwatch page controls
  QPushButton *sw_start_btn_{nullptr};
  QPushButton *sw_lap_btn_{nullptr};
  QPushButton *sw_reset_btn_{nullptr};
  QLineEdit *sw_note_edit_{nullptr};
  QLabel *stat_count_lbl_{nullptr};
  QLabel *stat_best_lbl_{nullptr};
  QLabel *stat_worst_lbl_{nullptr};
  QLabel *stat_avg_lbl_{nullptr};
  QTableWidget *laps_table_{nullptr};
  bool updating_table_{false};

  // Timer page controls
  QPushButton *tm_start_btn_{nullptr};
  QPushButton *tm_reset_btn_{nullptr};
  QPushButton *tm_restart_btn_{nullptr};
  QCheckBox *tm_repeat_check_{nullptr};
  QSpinBox *tm_hours_spin_{nullptr};
  QSpinBox *tm_minutes_spin_{nullptr};
  QSpinBox *tm_seconds_spin_{nullptr};
  QLineEdit *tm_quick_edit_{nullptr};
};

} // namespace sw::gui
