// L'ONGLET DU SAC DE QUÊTE : ce que le serveur y tient ne paraît que là, et
// rien d'autre n'y entre.
//
// ⚠ `ItemBelongsToTab` vit dans l'exécutable : c'est le verdict qu'il lit en
// premier, `QuestBagVerdict`, qui se tient ici.

#include <cstdint>
#include <optional>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/inventory_window.h"

#include "items/inventory_view.h"

using moonclient::ItemCellsAsk;
using ro::ui::ItemTab;

namespace {

// Le sac, chez un serveur qui a un sac de quête.
[[nodiscard]] ItemCellsAsk BagWithQuestTab(ItemTab tab) {
  return ItemCellsAsk{.tab = tab, .favorites_tab = true, .quest_tab = true};
}

}  // namespace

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
