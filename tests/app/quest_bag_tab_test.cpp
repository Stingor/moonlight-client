// L'ONGLET « QUÊTE » : ce que le serveur tient dans le sac de quête ne paraît
// que là, et rien d'autre n'y entre. Au coffre, qui n'a pas de sac de quête,
// c'est le drapeau de la base qui désigne ce que l'onglet regroupe.
//
// ⚠ `ItemBelongsToTab` vit dans l'exécutable : ce sont les deux questions qu'il
// pose en premier, `InQuestTab` puis `QuestBagVerdict`, qui se tiennent ici.

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/inventory.h"
#include "ro/ui/inventory_window.h"
#include "ro/vfs/server_db.h"

#include "items/inventory_view.h"
#include "options/shop_options.h"

using moonclient::ItemCellsAsk;
using ro::sim::InventoryItem;
using ro::ui::ItemTab;
using ro::vfs::ServerItem;

namespace {

// Le sac, chez un serveur qui a un sac de quête.
[[nodiscard]] ItemCellsAsk BagWithQuestTab(ItemTab tab) {
  return ItemCellsAsk{.tab = tab, .favorites_tab = true, .quest_tab = true};
}

// 7041, « Fine Grit » : un objet de quête ; 909, « Jellopy » : un objet ordinaire.
constexpr std::uint32_t kQuestItemId = 7041;
constexpr std::uint32_t kOrdinaryItemId = 909;
// Un objet que la base ne connaît pas.
constexpr std::uint32_t kUnknownItemId = 65000;

[[nodiscard]] ro::vfs::ServerDb QuestMarks() {
  std::vector<ServerItem> items = {
      ServerItem{.item_id = kOrdinaryItemId},
      ServerItem{.item_id = kQuestItemId, .flags = {std::string(ro::vfs::kServerQuestItemFlag)}},
  };
  return ro::vfs::ServerDb::Known(std::move(items), {}, {});
}

}  // namespace

TEST_CASE("Onglet « Quête » : la base reconnaît son drapeau, sans égard à la casse", "[app][sac]") {
  CHECK(ro::vfs::IsQuestItem(ServerItem{.flags = {"QuestItem"}}));
  CHECK(ro::vfs::IsQuestItem(ServerItem{.flags = {"Container", "questitem"}}));
  CHECK_FALSE(ro::vfs::IsQuestItem(ServerItem{.flags = {"Container"}}));
  CHECK_FALSE(ro::vfs::IsQuestItem(ServerItem{}));

  // Par identifiant : faux sans base, base non lue, ou objet inconnu.
  const ro::vfs::ServerDb marks = QuestMarks();
  CHECK(ro::vfs::IsQuestItem(&marks, kQuestItemId));
  CHECK_FALSE(ro::vfs::IsQuestItem(&marks, kOrdinaryItemId));
  CHECK_FALSE(ro::vfs::IsQuestItem(&marks, kUnknownItemId));
  CHECK_FALSE(ro::vfs::IsQuestItem(nullptr, kQuestItemId));
  const ro::vfs::ServerDb unread;
  CHECK_FALSE(ro::vfs::IsQuestItem(&unread, kQuestItemId));
}

TEST_CASE("Vente au PNJ : les items de quête sont masqués d'usine", "[app][sac]") {
  CHECK(moonclient::ShopOptions{}.hide_quest_items());
}

TEST_CASE("Onglet « Quête » du coffre : c'est la base qui désigne ce qu'il regroupe",
          "[app][coffre]") {
  const ro::vfs::ServerDb marks = QuestMarks();
  const ro::sim::Inventory storage;
  const ItemCellsAsk ask{.tab = ItemTab::kQuest, .quest_tab = true, .quest_marks = &marks};
  CHECK(ask.InQuestTab(storage, InventoryItem{.item_id = kQuestItemId}));
  CHECK_FALSE(ask.InQuestTab(storage, InventoryItem{.item_id = kOrdinaryItemId}));
  // Un objet que la base ignore n'y entre pas.
  CHECK_FALSE(ask.InQuestTab(storage, InventoryItem{.item_id = kUnknownItemId}));
  // Sans onglet — le coffre ne tient plus aucun objet de quête —, rien n'y va.
  const ItemCellsAsk without{.tab = ItemTab::kAll, .quest_marks = &marks};
  CHECK_FALSE(without.InQuestTab(storage, InventoryItem{.item_id = kQuestItemId}));
}

TEST_CASE("Onglet « Quête » du sac : c'est la place qui décide, pas le drapeau", "[app][sac]") {
  // Le sac de quête commence à la place 202 et en compte 400 ; la place 2 est
  // la première du sac ordinaire.
  constexpr std::uint16_t kFirstQuestSlot = 202;
  constexpr int kQuestSlots = 400;
  constexpr std::uint16_t kFirstOrdinarySlot = 2;
  ro::sim::Inventory bag;
  bag.SetQuestBag(kFirstQuestSlot, kQuestSlots);
  const ItemCellsAsk ask = BagWithQuestTab(ItemTab::kQuest);
  CHECK(ask.InQuestTab(bag,
                       InventoryItem{.client_slot = kFirstQuestSlot, .item_id = kOrdinaryItemId}));
  // 🔴 UN OBJET DE QUÊTE QUI A DÉBORDÉ dans le sac ordinaire reste sous les
  // onglets ordinaires : le compte de l'onglet est celui du sac de quête.
  CHECK_FALSE(ask.InQuestTab(
      bag, InventoryItem{.client_slot = kFirstOrdinarySlot, .item_id = kQuestItemId}));
}

TEST_CASE("Sac de quête : ce qu'il tient ne paraît que sous son onglet", "[app][sac]") {
  constexpr bool kInQuestBag = true;
  CHECK(BagWithQuestTab(ItemTab::kQuest).QuestBagVerdict(kInQuestBag) == true);
  // « Tout » compris, « Etc » qui est pourtant la famille de ces objets, et
  // « Favoris » : un favori du sac de quête y reste.
  CHECK(BagWithQuestTab(ItemTab::kAll).QuestBagVerdict(kInQuestBag) == false);
  CHECK(BagWithQuestTab(ItemTab::kEtc).QuestBagVerdict(kInQuestBag) == false);
  CHECK(BagWithQuestTab(ItemTab::kFavorite).QuestBagVerdict(kInQuestBag) == false);
}

TEST_CASE("Sac de quête : rien d'autre n'entre sous son onglet", "[app][sac]") {
  constexpr bool kInOrdinaryBag = false;
  CHECK(BagWithQuestTab(ItemTab::kQuest).QuestBagVerdict(kInOrdinaryBag) == false);
  // Ailleurs, le sac de quête ne décide rien : la famille tranche.
  CHECK(BagWithQuestTab(ItemTab::kAll).QuestBagVerdict(kInOrdinaryBag) == std::nullopt);
  CHECK(BagWithQuestTab(ItemTab::kEtc).QuestBagVerdict(kInOrdinaryBag) == std::nullopt);
  CHECK(BagWithQuestTab(ItemTab::kFavorite).QuestBagVerdict(kInOrdinaryBag) == std::nullopt);
}

TEST_CASE("Sac de quête : la pastille s'allume au gain et s'éteint à l'onglet montré",
          "[app][sac]") {
  constexpr bool kLooking = true;
  constexpr bool kElsewhere = false;
  moonclient::QuestTabNews news;
  // Rien n'est arrivé : rien à signaler, onglet montré ou non.
  CHECK_FALSE(news.Notice(0, kElsewhere));
  CHECK_FALSE(news.Notice(0, kLooking));

  // Un gain entre dans le sac de quête : la pastille tient tant que son onglet
  // n'est pas montré, image après image.
  constexpr std::uint64_t kFirstGain = 3;
  CHECK(news.Notice(kFirstGain, kElsewhere));
  CHECK(news.Notice(kFirstGain, kElsewhere));
  // L'onglet est montré : c'est vu, et ça le reste une fois refermé.
  CHECK_FALSE(news.Notice(kFirstGain, kLooking));
  CHECK_FALSE(news.Notice(kFirstGain, kElsewhere));

  // Un gain de plus la rallume.
  constexpr std::uint64_t kSecondGain = 7;
  CHECK(news.Notice(kSecondGain, kElsewhere));
  // ⚠ REÇU PENDANT QU'ON REGARDE, IL NE S'ANNONCE PAS : le joueur l'a sous les yeux.
  constexpr std::uint64_t kThirdGain = 8;
  CHECK_FALSE(news.Notice(kThirdGain, kLooking));
  CHECK_FALSE(news.Notice(kThirdGain, kElsewhere));
}

TEST_CASE("Sac de quête : une autre session ne reste pas sous l'ancien témoin", "[app][sac]") {
  constexpr bool kLooking = true;
  constexpr bool kElsewhere = false;
  constexpr std::uint64_t kSeenLastSession = 40;
  moonclient::QuestTabNews news;
  REQUIRE_FALSE(news.Notice(kSeenLastSession, kLooking));

  // 🔴 LE RANG REPART DE ZÉRO avec la session : sans remise à zéro du témoin, les
  // quarante premiers gains de quête ne poseraient aucune pastille.
  CHECK_FALSE(news.Notice(0, kElsewhere));
  CHECK(news.Notice(1, kElsewhere));
}

TEST_CASE("Sac de quête : un contenant sans cet onglet range par famille", "[app][sac]") {
  // La charrette, le coffre, ou le sac chez un serveur qui n'en a pas : la place
  // de l'objet ne dit rien, et il ne doit disparaître d'aucun onglet.
  constexpr bool kInQuestBag = true;
  const ItemCellsAsk all{.tab = ItemTab::kAll, .favorites_tab = true};
  const ItemCellsAsk etc{.tab = ItemTab::kEtc, .favorites_tab = true};
  CHECK(all.QuestBagVerdict(kInQuestBag) == std::nullopt);
  CHECK(etc.QuestBagVerdict(kInQuestBag) == std::nullopt);
  // Un onglet de quête resté ouvert n'y montre rien.
  const ItemCellsAsk quest{.tab = ItemTab::kQuest, .favorites_tab = true};
  CHECK(quest.QuestBagVerdict(kInQuestBag) == false);
}
