// LE GESTE GROUPÉ DANS LA FENÊTRE DE L'ARMURERIE, dessinée hors jeu.
//
// Ce qui se vérifie sans écran : le serveur servant l'organisation, « Prendre »
// sur une ligne groupée pose la question « combien » sur ses pièces, dans
// l'ordre de la ligne, et rien ne part avant la réponse ; sans elle, le geste
// vise la première pièce. La réponse donne le geste groupé sur les premières
// entrées, borné ; ranger vise les places du sac, sans ce que le dépôt
// refuserait ; et la question se retire quand les gestes se ferment.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;

namespace {

constexpr int kSample = 300;
constexpr std::uint32_t kKnifeSort = 77;
constexpr std::string_view kKnifeName = "Knife [3]";
constexpr std::size_t kTwins = 3;

// Trois pièces rangées hors set, non favorites, faites jumelles et isolées par
// la recherche, puis groupées. Rend leurs `piece_no` dans l'ordre de la ligne.
[[nodiscard]] std::vector<std::uint32_t> GroupTwins(ArmoryProbe& probe) {
  auto& pieces = probe.sample.pieces;
  std::vector<std::uint32_t> twins;
  for (ArmoryPieceView& piece : pieces) {
    if (twins.size() == kTwins) {
      break;
    }
    if (piece.place == ArmoryPlace::kStored && piece.set_nos.empty() && !piece.favorite) {
      piece.alike = kKnifeSort;
      piece.name = kKnifeName;
      piece.family = pieces.front().family;
      twins.push_back(piece.piece_no);
    }
  }
  REQUIRE(twins.size() == kTwins);
  ++probe.sample.view.revision;
  probe.state.group_alike = true;
  probe.Search(kKnifeName);
  REQUIRE(probe.state.order.size() == 1U);
  return twins;
}

// « Prendre » sur la ligne de `first`.
[[nodiscard]] ro::ui::ArmoryWindowAction ClickTake(ArmoryProbe& probe, std::uint32_t first) {
  const std::optional<ImVec2> row = probe.FindRow(first);
  REQUIRE(row.has_value());
  REQUIRE(probe.FindGesture(first, row->y, 1).has_value());
  return probe.Click();
}

}  // namespace

TEST_CASE("Armurerie, geste groupé : « Prendre » sur une ligne groupée demande combien",
          "[ui][armory][group]") {
  ArmoryProbe probe(kSample, ArmoryTab::kPieces);
  const std::vector<std::uint32_t> twins = GroupTwins(probe);

  SECTION("sans l'organisation, la première pièce seule") {
    const ro::ui::ArmoryWindowAction taken = ClickTake(probe, twins.front());
    CHECK(taken.verb == ArmoryVerb::kWithdraw);
    CHECK(taken.piece_no == twins.front());
    CHECK(probe.state.group_entries.empty());
  }
  SECTION("avec, la question, et rien ne part encore") {
    probe.sample.view.organize = true;
    const ro::ui::ArmoryWindowAction taken = ClickTake(probe, twins.front());
    CHECK(taken.verb == ArmoryVerb::kNothing);
    CHECK(probe.state.group_take);
    CHECK(probe.state.group_entries == twins);
    CHECK(probe.state.group_amount == static_cast<int>(kTwins));

    // LES GESTES SE FERMENT : la question se retire.
    probe.sample.view.loading = true;
    probe.Settle();
    CHECK(probe.state.group_entries.empty());
  }
}

TEST_CASE("Armurerie, geste groupé : la réponse prend les premières entrées, bornée",
          "[ui][armory][group]") {
  ro::ui::ArmoryWindowState state;
  // Une seule entrée : pas de question, le geste vise sa pièce.
  CHECK_FALSE(ro::ui::AskArmoryGroup(state, true, {7}));
  CHECK(state.group_entries.empty());
  CHECK(ro::ui::ArmoryGroupAnswer(state, 1).verb == ArmoryVerb::kNothing);

  REQUIRE(ro::ui::AskArmoryGroup(state, true, {7, 8, 9}));
  ro::ui::ArmoryWindowAction answer = ro::ui::ArmoryGroupAnswer(state, 2);
  CHECK(answer.verb == ArmoryVerb::kWithdrawMany);
  CHECK(answer.entries == std::vector<std::uint32_t>{7, 8});
  CHECK(ro::ui::ArmoryGroupAnswer(state, 99).entries.size() == 3U);
  CHECK(ro::ui::ArmoryGroupAnswer(state, 0).entries == std::vector<std::uint32_t>{7});

  REQUIRE(ro::ui::AskArmoryGroup(state, false, {40, 41}));
  answer = ro::ui::ArmoryGroupAnswer(state, 2);
  CHECK(answer.verb == ArmoryVerb::kDepositMany);
  CHECK(answer.entries == std::vector<std::uint32_t>{40, 41});
}

TEST_CASE("Armurerie, geste groupé : prendre vise les pièces rangées, ranger les places du sac",
          "[ui][armory][group]") {
  constexpr std::uint16_t kFirstSlot = 40;
  std::vector<ArmoryPieceView> pieces(4);
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    pieces[rank].piece_no = static_cast<std::uint32_t>(100 + rank);
    pieces[rank].place = ArmoryPlace::kStored;
  }
  // La deuxième attend un verdict : elle ne part pas.
  pieces[1].pending = true;
  std::vector<ArmoryPieceView> bag(4);
  for (std::size_t rank = 0; rank < bag.size(); ++rank) {
    bag[rank].bag_item = true;
    bag[rank].place = ArmoryPlace::kOnMe;
    bag[rank].bag_slot = static_cast<std::uint16_t>(kFirstSlot + rank);
  }
  // La troisième est louée, la quatrième n'est plus au sac.
  bag[2].rented = true;
  bag[3].lost = true;
  ro::ui::ArmoryView view;
  view.pieces = pieces;
  view.bag_items = bag;
  const auto first_bag = static_cast<int>(pieces.size());

  const std::vector<int> stored = {0, 1, 2};
  CHECK(ro::ui::ArmoryGroupEntries(view, stored, true) == std::vector<std::uint32_t>{100, 102});
  // Une pièce rangée ne se range pas.
  CHECK(ro::ui::ArmoryGroupEntries(view, stored, false).empty());
  const std::vector<int> in_bag = {first_bag, first_bag + 1, first_bag + 2, first_bag + 3};
  CHECK(ro::ui::ArmoryGroupEntries(view, in_bag, false) ==
        std::vector<std::uint32_t>{kFirstSlot, kFirstSlot + 1});
  CHECK(ro::ui::ArmoryGroupEntries(view, in_bag, true).empty());
}
