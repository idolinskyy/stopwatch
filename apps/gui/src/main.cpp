#include "electro_font_data.hpp"
#include "main_window.hpp"

#include <QApplication>
#include <QByteArray>
#include <QFontDatabase>
#include <QString>

int main(int argc, char *argv[]) {
  QApplication application(argc, argv);
  QApplication::setOrganizationName(QStringLiteral("StopWatchStudio"));
  QApplication::setApplicationName(QStringLiteral("StopWatch"));
  QApplication::setApplicationDisplayName(QStringLiteral("StopWatch & Timer Studio"));

  QString electro_family = QStringLiteral("ElectroBoard 7");
  const QByteArray font_bytes(
    reinterpret_cast<const char *>(sw::gui::kElectroBoard7FontData.data()),
    static_cast<qsizetype>(sw::gui::kElectroBoard7FontData.size()));
  const int font_id = QFontDatabase::addApplicationFontFromData(font_bytes);
  if (font_id >= 0) {
    const QStringList families = QFontDatabase::applicationFontFamilies(font_id);
    if (!families.isEmpty()) {
      electro_family = families.first();
    }
  }

  sw::gui::MainWindow window(electro_family);
  window.show();
  return QApplication::exec();
}
