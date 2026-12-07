// LES PIÈCES IDENTIQUES DE L'ARMURERIE EN UNE LIGNE, dessinées hors jeu.
//
// Ce qui se vérifie sans écran : groupées, les pièces de même sorte, au même
// endroit, ni favorites ni citées par un set, tiennent une ligne qui garde la
// première et compte les autres ; une favorite et une pièce de set restent
// seules ; un geste sur la ligne vise sa première pièce ; le bouton du pied
// renverse le réglage ; et à l'onglet Sur moi, les objets du sac de même
// sorte se groupent aussi, sans changer les comptes.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::kEdgeInsetPixels;
using ro::test_support::kSweepStepPixels;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;

namespace {

// Assez de pièces pour en trouver quatre rangées hors set, et une de set.
constexpr int kSample = 300;
constexpr std::uint32_t kKnifeSort = 77;
constexpr std::string_view kKnifeName = "Knife [3]";
constexpr std::size_t kTwins = 3;

// Les pièces rangées, hors set, non favorites, dans l'ordre de l'échantillon.
[[nodiscard]] std::vector<std::size_t> StoredLoose(const std::vector<ArmoryPieceView>& pieces) {
  std::vector<std::size_t> found;
  for (std::size_t rank = 0; rank < pieces.size(); ++rank) {
    const ArmoryPieceView& piece = pieces[rank];
    if (piece.place == ArmoryPlace::kStored && piece.set_nos.empty() && !piece.favorite) {
      found.push_back(rank);
    }
  }
  return found;
}

// LE BOUTON « GROUPER », à gauche de « Ranger l'équipement non porté » sur la
// ligne du pied : celle-ci se trouve en descendant le bord droit, puis la
// ligne se balaie vers la gauche jusqu'à ce que le réglage se renverse.
[[nodiscard]] bool ClickGroupButton(ArmoryProbe& probe) {
  const ImGuiWindow& window = ArmoryProbe::Window();
  const float right = window.Pos.x + window.Size.x - 3.0F * kEdgeInsetPixels;
  std::optional<float> line_y;
  for (float y = window.Pos.y + window.Size.y * 0.5F;
       y < window.Pos.y + window.Size.y - kEdgeInsetPixels; y += kSweepStepPixels) {
    static_cast<void>(probe.MoveTo(ImVec2(right, y)));
    if (probe.Click().verb == ArmoryVerb::kStoreUnworn) {
      line_y = y;
      break;
    }
  }
  REQUIRE(line_y.has_value());
  const bool before = probe.state.group_alike;
  for (float x = right; x > window.Pos.x + kEdgeInsetPixels; x -= kSweepStepPixels) {
    static_cast<void>(probe.MoveTo(ImVec2(x, *line_y)));
    static_cast<void>(probe.Click());
    if (probe.state.group_alike != before) {
      return true;
    }
  }
  return false;
}

// LE NOMBRE DE PIÈCES QUE MONTRE LA LIGNE DE CE RANG, une sans groupement.
[[nodiscard]] int CountOf(const ro::ui::ArmoryWindowState& state, int rank) {
  const auto line = std::ranges::find(state.order, rank);
  REQUIRE(line != state.order.end());
  if (state.order_counts.empty()) {
    return 1;
  }
  return state.order_counts[static_cast<std::size_t>(line - state.order.begin())];
}

}  // namespace

TEST_CASE("Armurerie : les pièces identiques se groupent, la favorite et la pièce de set non",
          "[ui][armory]") {
  ArmoryProbe probe(kSample, ArmoryTab::kPieces);
  auto& pieces = probe.sample.pieces;
  const std::vector<std::size_t> loose = StoredLoose(pieces);
  REQUIRE(loose.size() > kTwins);
  const auto cited = std::ranges::find_if(pieces, [](const ArmoryPieceView& piece) {
    return piece.place == ArmoryPlace::kStored && !piece.set_nos.empty();
  });
  REQUIRE(cited != pieces.end());
  // TROIS JUMELLES, une quatrième favorite, et une pièce de set : toutes de la
  // même sorte, et du même nom pour que la recherche les isole.
  std::vector<std::size_t> knives(loose.begin(), loose.begin() + kTwins + 1);
  knives.push_back(static_cast<std::size_t>(cited - pieces.begin()));
  for (const std::size_t rank : knives) {
    pieces[rank].alike = kKnifeSort;
    pieces[rank].name = kKnifeName;
    pieces[rank].family = pieces[loose[0]].family;
  }
  const std::size_t favorite = loose[kTwins];
  pieces[favorite].favorite = true;
  ++probe.sample.view.revision;
  probe.Search(kKnifeName);
  REQUIRE(probe.state.order.size() == knives.size());
  CHECK(probe.state.order_counts.empty());

  probe.state.group_alike = true;
  probe.Settle();
  // UNE LIGNE POUR LES TROIS, la première d'entre elles ; la favorite et la
  // pièce de set à part.
  REQUIRE(probe.state.order.size() == knives.size() - (kTwins - 1));
  REQUIRE(probe.state.order_counts.size() == probe.state.order.size());
  CHECK(std::reduce(probe.state.order_counts.begin(), probe.state.order_counts.end()) ==
        static_cast<int>(knives.size()));
  CHECK(CountOf(probe.state, static_cast<int>(loose[0])) == static_cast<int>(kTwins));
  for (std::size_t twin = 1; twin < kTwins; ++twin) {
    CHECK(std::ranges::find(probe.state.order, static_cast<int>(loose[twin])) ==
          probe.state.order.end());
  }
  CHECK(CountOf(probe.state, static_cast<int>(favorite)) == 1);
  CHECK(CountOf(probe.state, static_cast<int>(knives.back())) == 1);

  SECTION("un geste sur la ligne vise sa première pièce") {
    const std::uint32_t first = pieces[loose[0]].piece_no;
    const std::optional<ImVec2> row = probe.FindRow(first);
    REQUIRE(row.has_value());
    // « Prendre », à gauche d'« Équiper ».
    REQUIRE(probe.FindGesture(first, row->y, 1).has_value());
    const ro::ui::ArmoryWindowAction taken = probe.Click();
    CHECK(taken.verb == ArmoryVerb::kWithdraw);
    CHECK(taken.piece_no == first);
  }
  SECTION("une pièce en attente sort du groupe") {
    pieces[loose[0]].pending = true;
    ++probe.sample.view.revision;
    probe.Settle();
    CHECK(CountOf(probe.state, static_cast<int>(loose[0])) == 1);
    CHECK(CountOf(probe.state, static_cast<int>(loose[1])) == static_cast<int>(kTwins - 1));
  }
  SECTION("ailleurs, elle ne se groupe pas avec les rangées") {
    pieces[loose[1]].place = ArmoryPlace::kOnMe;
    ++probe.sample.view.revision;
    probe.Settle();
    CHECK(CountOf(probe.state, static_cast<int>(loose[0])) == static_cast<int>(kTwins - 1));
    CHECK(CountOf(probe.state, static_cast<int>(loose[1])) == 1);
  }
  SECTION("le bouton du pied dégroupe") {
    REQUIRE(ClickGroupButton(probe));
    CHECK_FALSE(probe.state.group_alike);
    probe.Settle();
    CHECK(probe.state.order.size() == knives.size());
    CHECK(probe.state.order_counts.empty());
  }
}

TEST_CASE("Armurerie, sur moi : les objets du sac identiques se groupent", "[ui][armory]") {
  constexpr std::uint16_t kFirstSlot = 40;
  constexpr std::uint32_t kKnifeId = 1201;
  ArmoryProbe probe(kSample, ArmoryTab::kOnMe);
  std::vector<ArmoryPieceView> bag(kTwins);
  for (std::size_t rank = 0; rank < bag.size(); ++rank) {
    bag[rank].bag_item = true;
    bag[rank].place = ArmoryPlace::kOnMe;
    bag[rank].bag_slot = static_cast<std::uint16_t>(kFirstSlot + rank);
    bag[rank].item_id = kKnifeId;
    bag[rank].name = kKnifeName;
    bag[rank].alike = kKnifeSort;
  }
  // LA TROISIÈME EST PORTÉE : elle reste à part.
  bag.back().worn = true;
  probe.sample.view.bag_items = bag;
  ++probe.sample.view.revision;
  probe.state.group_alike = true;
  probe.Search(kKnifeName);
  REQUIRE(probe.state.on_me_order.size() == 2U);
  REQUIRE(probe.state.on_me_counts.size() == 2U);
  // La portée d'abord, puis les deux de l'Inventory.
  CHECK(probe.state.on_me_counts[0] == 1);
  CHECK(probe.state.on_me_counts[1] == static_cast<int>(kTwins - 1));
  // LES COMPTES SONT EN PIÈCES : le groupement ne les touche pas.
  const int ungrouped_total = probe.state.on_me_total;
  probe.state.group_alike = false;
  probe.Settle();
  CHECK(probe.state.on_me_total == ungrouped_total);
  CHECK(probe.state.on_me_order.size() == kTwins);
  CHECK(probe.state.on_me_counts.empty());
}
