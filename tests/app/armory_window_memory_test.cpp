// L'ARMURERIE RETROUVÉE D'UNE SÉANCE À L'AUTRE : l'onglet, le tri de chaque
// onglet et ses filtres passent par le fichier de réglages, et reviennent dans
// une fenêtre neuve. La recherche ne passe pas. Une valeur du fichier qui ne
// nomme plus rien retombe sur le défaut.

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_look_model.h"
#include "ro/ui/armory_window.h"

#include "game/settings_file.h"
#include "options/armory_options.h"
#include "support/temp_directory.h"

using moonclient::ArmoryOptions;
using moonclient::SettingsFile;
using ro::test_support::TempDirectory;
using ro::ui::ArmoryFamily;
using ro::ui::ArmoryLookOwnership;
using ro::ui::ArmoryLookSlot;
using ro::ui::ArmoryLookSort;
using ro::ui::ArmorySort;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryWindowState;

namespace {

constexpr const char* kFileName = "reglages.yaml";

// UNE SÉANCE : ses options déclarées et lues dans le fichier du dossier.
struct Session {
  SettingsFile file;
  ArmoryOptions options;

  explicit Session(const std::filesystem::path& path) : file(path) {
    options.Declare(file);
    file.Load();
  }
};

// UNE FENÊTRE QUE LE JOUEUR A RÉGLÉE : rien n'y est à sa valeur d'usine.
[[nodiscard]] ArmoryWindowState Tuned() {
  ArmoryWindowState state;
  state.tab = ArmoryTab::kOnMe;
  state.family = ArmoryFamily::kHead;
  state.wearable_only = true;
  state.outside_sets_only = true;
  state.favorites_only = true;
  state.group_alike = true;
  state.pieces_grid = true;
  state.pieces_detailed = false;
  // La case des sets, cochée d'usine, se décoche.
  state.sets_wearable_only = false;
  state.legend_shown = false;
  // Le dernier tri : son rang se relit.
  state.sort = ArmorySort::kFavorite;
  state.sort_descending = true;
  state.on_me_header.key = ArmorySort::kSets;
  state.on_me_header.descending = true;
  state.looks.ownership = ArmoryLookOwnership::kMissing;
  state.looks.slot = ArmoryLookSlot::kGarment;
  state.looks.sort = ArmoryLookSort::kSlot;
  return state;
}

}  // namespace

TEST_CASE("Armurerie : l'onglet, les tris et les filtres reviennent à la séance suivante",
          "[app][armory]") {
  const TempDirectory folder;
  const std::filesystem::path path = folder.path() / kFileName;
  {
    Session first(path);
    ArmoryWindowState tuned = Tuned();
    std::copy_n("Poring", sizeof("Poring"), tuned.search);
    REQUIRE(first.options.NoteWindow(tuned));
    // Rien n'a changé depuis : il n'y a rien à écrire.
    CHECK_FALSE(first.options.NoteWindow(tuned));
    first.file.Touch();
    first.file.Flush();
  }
  Session second(path);
  ArmoryWindowState state;
  second.options.Recall(state);
  const ArmoryWindowState tuned = Tuned();
  CHECK(state.tab == tuned.tab);
  CHECK(state.tab_request == std::optional<ArmoryTab>(tuned.tab));
  CHECK(state.family == tuned.family);
  CHECK(state.wearable_only);
  CHECK(state.outside_sets_only);
  CHECK(state.favorites_only);
  CHECK(state.group_alike);
  CHECK(state.pieces_grid);
  CHECK_FALSE(state.pieces_detailed);
  CHECK_FALSE(state.sets_wearable_only);
  CHECK_FALSE(state.legend_shown);
  CHECK(state.sort == tuned.sort);
  CHECK(state.sort_descending);
  CHECK(state.on_me_header.key == tuned.on_me_header.key);
  CHECK(state.on_me_header.descending);
  CHECK(state.looks.ownership == tuned.looks.ownership);
  CHECK(state.looks.slot == tuned.looks.slot);
  CHECK(state.looks.sort == tuned.looks.sort);
  // LA RECHERCHE NE SE RETIENT PAS.
  CHECK(std::string(state.search).empty());
  // Ce que la fenêtre retrouve n'est pas un changement.
  CHECK_FALSE(second.options.NoteWindow(state));
}

TEST_CASE("Armurerie : sans fichier, la fenêtre garde ses défauts", "[app][armory]") {
  const TempDirectory folder;
  Session session(folder.path() / kFileName);
  ArmoryWindowState state = Tuned();
  session.options.Recall(state);
  const ArmoryWindowState fresh;
  CHECK(state.tab == fresh.tab);
  CHECK(state.family == fresh.family);
  CHECK(state.wearable_only == fresh.wearable_only);
  CHECK(state.outside_sets_only == fresh.outside_sets_only);
  CHECK(state.sets_wearable_only);
  CHECK(state.legend_shown);
  CHECK(state.sort == fresh.sort);
  CHECK(state.sort_descending == fresh.sort_descending);
  CHECK(state.on_me_header.key == fresh.on_me_header.key);
  CHECK(state.looks.ownership == fresh.looks.ownership);
  CHECK(state.looks.slot == fresh.looks.slot);
  CHECK(state.looks.sort == fresh.looks.sort);
}

TEST_CASE("Armurerie : une valeur retenue qui ne nomme plus rien retombe sur le défaut",
          "[app][armory]") {
  const TempDirectory folder;
  folder.WriteText(kFileName,
                   "armory_tab: 9\n"
                   "armory_family: 42\n"
                   "armory_pieces_sort: -3\n"
                   "armory_pieces_descending: true\n"
                   "armory_on_me_sort: 17\n"
                   "armory_on_me_descending: true\n"
                   "armory_looks_ownership: 5\n"
                   "armory_looks_slot: 8\n"
                   "armory_looks_sort: 99\n");
  Session session(folder.path() / kFileName);
  ArmoryWindowState state = Tuned();
  session.options.Recall(state);
  const ArmoryWindowState fresh;
  CHECK(state.tab == fresh.tab);
  CHECK_FALSE(state.family.has_value());
  CHECK(state.sort == fresh.sort);
  // Un sens sans tri ne vaut rien.
  CHECK_FALSE(state.sort_descending);
  CHECK_FALSE(state.on_me_header.key.has_value());
  CHECK_FALSE(state.on_me_header.descending);
  CHECK(state.looks.ownership == fresh.looks.ownership);
  CHECK_FALSE(state.looks.slot.has_value());
  CHECK(state.looks.sort == fresh.looks.sort);
}

TEST_CASE("Armurerie : « Équipements » revient à la séance suivante, sauf sous une famille",
          "[app][armory]") {
  const TempDirectory folder;
  const std::filesystem::path path = folder.path() / kFileName;
  {
    Session first(path);
    ArmoryWindowState chosen;
    chosen.equipment_only = true;
    REQUIRE(first.options.NoteWindow(chosen));
    first.file.Touch();
    first.file.Flush();
  }
  {
    Session second(path);
    ArmoryWindowState state;
    second.options.Recall(state);
    CHECK(state.equipment_only);
    CHECK_FALSE(state.family.has_value());
  }
  // UN FICHIER QUI RETIENT LES DEUX : la famille l'emporte, les filtres sont
  // exclusifs.
  folder.WriteText(kFileName,
                   "armory_family: 1\n"
                   "armory_equipment_only: true\n");
  Session third(path);
  ArmoryWindowState state;
  third.options.Recall(state);
  CHECK(state.family == ArmoryFamily::kWeapon);
  CHECK_FALSE(state.equipment_only);
}
