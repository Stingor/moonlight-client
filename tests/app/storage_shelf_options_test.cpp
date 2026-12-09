// L'ALLURE DES ONGLETS DE STORAGE : deux teintes et une taille, qui passent par
// le fichier de réglages, se bornent quand le fichier porte n'importe quoi, et
// reviennent à l'art du jeu par leur bouton de retour.

#include "options/storage_shelf_options.h"

#include <algorithm>
#include <filesystem>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/options_window.h"
#include "ro/ui/storage_window.h"

#include "game/settings_file.h"
#include "support/temp_directory.h"

using moonclient::SettingsFile;
using moonclient::StorageShelfOptions;
using moonclient::StorageShelfRow;
using moonclient::StorageShelfRowId;
using ro::test_support::TempDirectory;
using ro::ui::OptionRowView;
using ro::ui::OptionsWindowAction;

namespace {

constexpr const char* kFileName = "reglages.yaml";
constexpr ImU32 kRed = IM_COL32(230, 40, 40, 255);
constexpr ImU32 kGreyHalf = IM_COL32(120, 120, 120, 128);
constexpr int kTunedPercent = 175;

// UNE SÉANCE : ses options déclarées et lues dans le fichier du dossier.
struct Session {
  SettingsFile file;
  StorageShelfOptions options;

  explicit Session(const std::filesystem::path& path) : file(path) {
    options.Declare(file);
    file.Load();
  }
};

[[nodiscard]] OptionsWindowAction Asked(StorageShelfRow row) {
  OptionsWindowAction asked;
  asked.changed = StorageShelfRowId(row);
  return asked;
}

[[nodiscard]] OptionsWindowAction Colored(StorageShelfRow row, ImU32 color) {
  OptionsWindowAction asked = Asked(row);
  asked.color = color;
  return asked;
}

[[nodiscard]] OptionsWindowAction Sized(float percent) {
  OptionsWindowAction asked = Asked(StorageShelfRow::kSizePercent);
  asked.value = percent;
  return asked;
}

[[nodiscard]] OptionsWindowAction Reverted(StorageShelfRow row) {
  OptionsWindowAction asked = Asked(row);
  asked.revert = true;
  return asked;
}

}  // namespace

TEST_CASE("Onglets de storage : d'usine, l'art du jeu tel quel", "[app][coffre]") {
  const StorageShelfOptions options;
  CHECK(options.look().open_tint == IM_COL32_WHITE);
  CHECK(options.look().shut_tint == IM_COL32_WHITE);
  CHECK(options.look().size_percent == ro::ui::kShelfTabLeastPercent);
}

TEST_CASE("Onglets de storage : l'allure survit au redémarrage", "[app][coffre]") {
  const TempDirectory folder;
  const std::filesystem::path path = folder.path() / kFileName;
  {
    Session session(path);
    CHECK(session.options.Change(Colored(StorageShelfRow::kOpenTint, kRed)));
    CHECK(session.options.Change(Colored(StorageShelfRow::kShutTint, kGreyHalf)));
    CHECK(session.options.Change(Sized(static_cast<float>(kTunedPercent))));
    session.file.Touch();
    session.file.Flush();
  }
  const Session later(path);
  CHECK(later.options.look().open_tint == kRed);
  // ⚠ LA TRANSPARENCE COMPRISE : un canal alpha plein ne doit pas ressortir
  // négatif, ni un demi-alpha se perdre.
  CHECK(later.options.look().shut_tint == kGreyHalf);
  CHECK(later.options.look().size_percent == kTunedPercent);
}

TEST_CASE("Onglets de storage : la taille se borne, au curseur comme au fichier", "[app][coffre]") {
  StorageShelfOptions options;
  CHECK(options.Change(Sized(1000.0F)));
  CHECK(options.look().size_percent == ro::ui::kShelfTabMostPercent);
  CHECK(options.Change(Sized(10.0F)));
  CHECK(options.look().size_percent == ro::ui::kShelfTabLeastPercent);

  // Un fichier retouché à la main peut porter n'importe quoi.
  const TempDirectory folder;
  const std::filesystem::path path = folder.path() / kFileName;
  {
    SettingsFile raw(path);
    int size_percent = 0;
    raw.Declare("storage_tabs_size_percent", &size_percent);
    raw.Load();
    size_percent = ro::ui::kShelfTabMostPercent * 4;
    raw.Touch();
    raw.Flush();
  }
  const Session later(path);
  CHECK(later.options.look().size_percent == ro::ui::kShelfTabMostPercent);
}

TEST_CASE("Onglets de storage : le retour rend l'art du jeu", "[app][coffre]") {
  StorageShelfOptions options;
  REQUIRE(options.Change(Colored(StorageShelfRow::kOpenTint, kRed)));
  REQUIRE(options.Change(Colored(StorageShelfRow::kShutTint, kRed)));
  REQUIRE(options.Change(Sized(static_cast<float>(kTunedPercent))));

  CHECK(options.Change(Reverted(StorageShelfRow::kOpenTint)));
  CHECK(options.look().open_tint == IM_COL32_WHITE);
  // ⚠ UN RETOUR NE TOUCHE QUE SA RANGÉE.
  CHECK(options.look().shut_tint == kRed);
  CHECK(options.Change(Reverted(StorageShelfRow::kShutTint)));
  CHECK(options.look().shut_tint == IM_COL32_WHITE);
  CHECK(options.Change(Reverted(StorageShelfRow::kSizePercent)));
  CHECK(options.look().size_percent == ro::ui::kShelfTabLeastPercent);
}

TEST_CASE("Onglets de storage : une rangée d'ailleurs ne les touche pas", "[app][coffre]") {
  StorageShelfOptions options;
  OptionsWindowAction asked = Colored(StorageShelfRow::kOpenTint, kRed);
  asked.changed = StorageShelfRowId(StorageShelfRow::kCount);
  CHECK_FALSE(options.Change(asked));
  asked.changed = StorageShelfRowId(StorageShelfRow::kOpenTint) - 1;
  CHECK_FALSE(options.Change(asked));
  CHECK(options.look().open_tint == IM_COL32_WHITE);
}

TEST_CASE("Onglets de storage : les rangées se grisent sans la rangée d'onglets", "[app][coffre]") {
  const StorageShelfOptions options;
  for (const bool shown : {true, false}) {
    std::vector<OptionRowView> rows;
    options.ComposeInto(rows, shown);
    REQUIRE(rows.size() == static_cast<std::size_t>(StorageShelfRow::kCount));
    CHECK(std::ranges::all_of(rows, [&](const OptionRowView& row) {
      return row.disabled == !shown && row.indented && row.at_reference;
    }));
  }
}
