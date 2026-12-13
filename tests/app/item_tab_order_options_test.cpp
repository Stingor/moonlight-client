// L'ORDRE DES ONGLETS DANS LES PAGES D'OPTIONS : une clé par fenêtre, relue du
// fichier, rendue à l'ordre du client par son bouton — et rien de cela ne passe
// d'une fenêtre à l'autre.

#include "options/item_tab_order_options.h"

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/item_tab_order.h"
#include "ro/ui/options_window.h"

#include "game/settings_file.h"
#include "support/temp_directory.h"

using moonclient::ItemTabOrderOptions;
using moonclient::ItemTabOrderRow;
using moonclient::ItemTabOrderRowId;
using moonclient::SettingsFile;
using ro::test_support::TempDirectory;
using ro::ui::ItemTab;
using ro::ui::ItemTabHost;
using ro::ui::OptionKind;
using ro::ui::OptionRowView;
using ro::ui::OptionsWindowAction;

namespace {

constexpr const char* kFileName = "reglages.yaml";

// UNE SÉANCE : les trois ordres déclarés et lus dans le fichier du dossier.
struct Session {
  SettingsFile file;
  ItemTabOrderOptions options;

  explicit Session(const std::filesystem::path& path) : file(path) {
    for (const ItemTabHost host :
         {ItemTabHost::kInventory, ItemTabHost::kCart, ItemTabHost::kStorage}) {
      options.Declare(file, host);
    }
    file.Load();
  }
};

// Écrit une clé du fichier telle qu'un joueur la taperait.
void WriteRaw(const std::filesystem::path& path, const char* key, std::string text) {
  SettingsFile raw(path);
  std::string value;
  raw.Declare(key, &value);
  raw.Load();
  value = std::move(text);
  raw.Touch();
  raw.Flush();
}

[[nodiscard]] OptionsWindowAction Reset(ItemTabHost host) {
  OptionsWindowAction asked;
  asked.changed = ItemTabOrderRowId(host, ItemTabOrderRow::kReset);
  return asked;
}

}  // namespace

TEST_CASE("Ordre des onglets : d'usine, celui du client", "[app][onglets]") {
  const ItemTabOrderOptions options;
  CHECK(options.order(ItemTabHost::kInventory).count == 0);
  CHECK(options.order(ItemTabHost::kCart).count == 0);
  CHECK(options.order(ItemTabHost::kStorage).count == 0);
}

TEST_CASE("Ordre des onglets : relu du fichier, une clé par fenêtre", "[app][onglets]") {
  const TempDirectory folder;
  const std::filesystem::path path = folder.path() / kFileName;
  WriteRaw(path, "bag_tab_order", "favorite,all");
  WriteRaw(path, "storage_tab_order", "card");
  const Session later(path);
  const ro::ui::ItemTabOrder bag = later.options.order(ItemTabHost::kInventory);
  REQUIRE(bag.count == 2);
  CHECK(bag.tabs[0] == ItemTab::kFavorite);
  CHECK(bag.tabs[1] == ItemTab::kAll);
  // ⚠ LA CHARRETTE N'A RIEN REÇU : l'ordre du sac ne déborde pas sur elle.
  CHECK(later.options.order(ItemTabHost::kCart).count == 0);
  CHECK(later.options.order(ItemTabHost::kStorage).count == 1);
}

TEST_CASE("Ordre des onglets : le bouton rend l'ordre du client à sa seule fenêtre",
          "[app][onglets]") {
  const TempDirectory folder;
  const std::filesystem::path path = folder.path() / kFileName;
  WriteRaw(path, "bag_tab_order", "card");
  WriteRaw(path, "cart_tab_order", "etc");
  WriteRaw(path, "storage_tab_order", "cash");
  Session session(path);
  // ⚠ LA CHARRETTE, SŒUR DU MILIEU : un bouton qui viserait toujours la
  // première fenêtre passerait inaperçu sur le sac.
  CHECK(session.options.Change(Reset(ItemTabHost::kCart)));
  CHECK(session.options.order(ItemTabHost::kCart).count == 0);
  CHECK(session.options.order(ItemTabHost::kInventory).count == 1);
  CHECK(session.options.order(ItemTabHost::kStorage).count == 1);
  CHECK(session.options.Change(Reset(ItemTabHost::kInventory)));
  CHECK(session.options.order(ItemTabHost::kInventory).count == 0);
  CHECK(session.options.order(ItemTabHost::kStorage).count == 1);
}

TEST_CASE("Ordre des onglets : la liste se dessine, le bouton se tait sans ordre",
          "[app][onglets]") {
  ItemTabOrderOptions options;
  std::vector<OptionRowView> rows;
  options.ComposeInto(rows, ItemTabHost::kCart);
  REQUIRE(rows.size() == static_cast<std::size_t>(ItemTabOrderRow::kCount));
  CHECK(rows[0].id == ItemTabOrderRowId(ItemTabHost::kCart, ItemTabOrderRow::kList));
  CHECK(rows[0].kind == OptionKind::kPanel);
  CHECK(static_cast<bool>(rows[0].panel));
  CHECK(rows[1].kind == OptionKind::kAction);
  // ⚠ RIEN À RENDRE : l'ordre est déjà celui du client.
  CHECK(rows[1].disabled);

  // Sans la bande d'onglets, tout se grise.
  rows.clear();
  options.ComposeInto(rows, ItemTabHost::kStorage, /*shown=*/false);
  CHECK(rows[0].disabled);
  CHECK(rows[1].disabled);
}

TEST_CASE("Ordre des onglets : une rangée d'ailleurs ne le touche pas", "[app][onglets]") {
  ItemTabOrderOptions options;
  OptionsWindowAction asked;
  asked.changed = moonclient::kItemTabOrderRowBase - 1;
  CHECK_FALSE(options.Change(asked));
  asked.changed = ItemTabOrderRowId(ItemTabHost::kStorage, ItemTabOrderRow::kCount);
  CHECK_FALSE(options.Change(asked));
  CHECK(options.Change(Reset(ItemTabHost::kStorage)));
}
