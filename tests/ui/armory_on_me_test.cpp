// L'ONGLET « SUR MOI » DE L'ARMURERIE, dessiné hors jeu sur des vues d'essai.
//
// Ce qui se vérifie sans écran : il ne montre que les pièces que le personnage
// connecté tient, portées d'abord, et l'équipement de son sac qui n'est pas
// une pièce ; la recherche commune le filtre ; ses comptes suivent les
// différences ; chaque ligne range, et une commande en vol grise son geste ;
// un objet du sac se range depuis sa place, change son étoile par le geste de
// l'Inventory, et se grise quand le dépôt le refuserait ; « Ranger
// l'équipement non porté » y répond ; à 3 000 pièces, seules les lignes
// visibles se posent ; et en trois langues, aucun texte ne manque au
// catalogue.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/ascii.h"
#include "ro/core/i18n.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::FrenchAfter;
using ro::test_support::kEdgeInsetPixels;
using ro::test_support::kSweepStepPixels;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSmallSample = 14;
constexpr int kFullSample = 3000;
// Assez de pièces pour que les lignes sur moi débordent de la table : une sur
// dix l'est.
constexpr int kOverflowSample = 300;
// Les pièces de la petite armurerie : sur moi portée, sur moi dans
// l'Inventory, rangée.
constexpr std::uint32_t kWornPiece = 1;
constexpr const char* kWornName = "+7 Helm 1";
constexpr std::uint32_t kBagPiece = 11;
constexpr const char* kBagName = "Coat 11";
constexpr std::uint32_t kStoredPiece = 2;
constexpr const char* kStoredName = "Blade 2";

// L'ÉQUIPEMENT DU SAC QUI N'EST PAS UNE PIÈCE : une dague reprise, un casque
// porté, et une location.
constexpr std::uint16_t kKnifeSlot = 40;
constexpr std::uint32_t kKnifeId = 1201;
constexpr std::string_view kKnifeName = "Knife [3]";
constexpr std::uint16_t kCapSlot = 41;
constexpr std::uint32_t kCapId = 2226;
constexpr std::string_view kCapName = "Cap [1]";
constexpr std::uint16_t kRentedSlot = 42;
constexpr std::uint32_t kRentedId = 13000;
constexpr std::string_view kRentedName = "Rental Dagger";

struct OnMeProbe : ArmoryProbe {
  explicit OnMeProbe(int piece_count) : ArmoryProbe(piece_count, ArmoryTab::kOnMe) {}
};

[[nodiscard]] ArmoryPieceView BagItem(std::uint16_t slot, std::uint32_t item_id,
                                      std::string_view name) {
  ArmoryPieceView item;
  item.bag_item = true;
  item.place = ArmoryPlace::kOnMe;
  item.bag_slot = slot;
  item.item_id = item_id;
  item.name = name;
  return item;
}

// LA LIGNE DE CET OBJET, seule après la recherche de son nom.
[[nodiscard]] ImVec2 OnlyItemRow(OnMeProbe& probe, std::uint32_t item_id, std::string_view name) {
  probe.Search(name);
  REQUIRE(probe.state.on_me_order.size() == 1U);
  const std::optional<ImVec2> row = probe.FindItemRow(item_id);
  REQUIRE(row.has_value());
  return *row;
}

[[nodiscard]] bool Mentions(const ArmoryPieceView& piece, std::string_view needle) {
  bool found = ro::core::AsciiContainsFolded(piece.name, needle);
  for (const std::string_view card : piece.cards) {
    found = found || ro::core::AsciiContainsFolded(card, needle);
  }
  for (const std::string_view option : piece.options) {
    found = found || ro::core::AsciiContainsFolded(option, needle);
  }
  return found;
}

[[nodiscard]] std::ptrdiff_t OnMeCount(const std::vector<ArmoryPieceView>& pieces) {
  return std::ranges::count_if(
      pieces, [](const ArmoryPieceView& piece) { return piece.place == ArmoryPlace::kOnMe; });
}

}  // namespace

TEST_CASE("Armurerie, sur moi : les pièces que je tiens, portées d'abord", "[ui][armory]") {
  OnMeProbe probe(kFullSample);
  probe.Settle();
  CHECK(probe.state.tab == ArmoryTab::kOnMe);
  const auto& pieces = probe.sample.pieces;
  const std::ptrdiff_t on_me = OnMeCount(pieces);
  const auto worn =
      std::ranges::count_if(pieces, [](const ArmoryPieceView& piece) { return piece.worn; });
  REQUIRE(on_me > 0);
  REQUIRE(worn > 0);
  CHECK(probe.state.on_me_total == on_me);
  CHECK(probe.state.on_me_worn == worn);
  REQUIRE(probe.state.on_me_order.size() == static_cast<std::size_t>(on_me));

  // Les portées d'abord ; dans chaque bloc, par famille puis par nom.
  for (std::size_t line = 0; line < probe.state.on_me_order.size(); ++line) {
    const ArmoryPieceView& piece = pieces[static_cast<std::size_t>(probe.state.on_me_order[line])];
    REQUIRE(piece.place == ArmoryPlace::kOnMe);
    CHECK(piece.worn == (line < static_cast<std::size_t>(worn)));
    if (line == 0) {
      continue;
    }
    const ArmoryPieceView& before =
        pieces[static_cast<std::size_t>(probe.state.on_me_order[line - 1])];
    if (before.worn == piece.worn) {
      REQUIRE(static_cast<int>(before.family) <= static_cast<int>(piece.family));
      if (before.family == piece.family) {
        REQUIRE(before.name <= piece.name);
      }
    }
  }

  SECTION("la recherche commune le filtre, pas ses comptes") {
    const std::string_view needle = ro::test_support::kSampleRareCard;
    probe.Search(needle);
    const auto expected = std::ranges::count_if(pieces, [&](const ArmoryPieceView& piece) {
      return piece.place == ArmoryPlace::kOnMe && Mentions(piece, needle);
    });
    REQUIRE(expected > 0);
    CHECK(probe.state.on_me_order.size() == static_cast<std::size_t>(expected));
    CHECK(probe.state.on_me_total == on_me);
  }
  SECTION("une différence refait les lignes et les comptes") {
    // La pièce de rang zéro est portée.
    REQUIRE(pieces[0].worn);
    probe.sample.Remove(0);
    probe.Settle();
    CHECK(probe.state.on_me_total == on_me - 1);
    CHECK(probe.state.on_me_worn == worn - 1);
    CHECK(probe.state.on_me_order.size() == static_cast<std::size_t>(on_me - 1));
  }
}

TEST_CASE("Armurerie, sur moi : à 3 000 pièces, seules les lignes visibles se posent",
          "[ui][armory]") {
  OnMeProbe small(kOverflowSample);
  small.Settle();
  const int small_vertices = ImGui::GetDrawData()->TotalVtxCount;
  OnMeProbe full(kFullSample);
  full.Settle();
  const int full_vertices = ImGui::GetDrawData()->TotalVtxCount;
  REQUIRE(full.state.on_me_order.size() == 10U * small.state.on_me_order.size());
  // Dix fois plus de lignes, et pas même deux fois plus de dessin.
  CHECK(full_vertices < 2 * small_vertices);
}

TEST_CASE("Armurerie, sur moi : chaque ligne range sa pièce", "[ui][armory]") {
  OnMeProbe probe(kSmallSample);
  probe.Settle();

  SECTION("une pièce portée") {
    probe.Search(kWornName);
    const std::optional<ImVec2> row = probe.FindRow(kWornPiece);
    REQUIRE(row.has_value());
    REQUIRE(probe.FindGesture(kWornPiece, row->y).has_value());
    const ArmoryWindowAction action = probe.Click();
    CHECK(action.verb == ArmoryVerb::kStore);
    CHECK(action.piece_no == kWornPiece);
  }
  SECTION("une pièce de l'Inventory") {
    probe.Search(kBagName);
    const std::optional<ImVec2> row = probe.FindRow(kBagPiece);
    REQUIRE(row.has_value());
    REQUIRE(probe.FindGesture(kBagPiece, row->y).has_value());
    const ArmoryWindowAction action = probe.Click();
    CHECK(action.verb == ArmoryVerb::kStore);
    CHECK(action.piece_no == kBagPiece);
  }
  SECTION("une commande en vol grise le geste") {
    probe.sample.Piece(kBagPiece)->pending = true;
    probe.Search(kBagName);
    const std::optional<ImVec2> row = probe.FindRow(kBagPiece);
    REQUIRE(row.has_value());
    REQUIRE(probe.FindGesture(kBagPiece, row->y).has_value());
    CHECK(probe.Click().verb == ArmoryVerb::kNothing);
  }
  SECTION("une pièce rangée n'y paraît pas") {
    probe.Search(kStoredName);
    CHECK(probe.state.on_me_order.empty());
    CHECK_FALSE(probe.FindRow(kStoredPiece).has_value());
  }
}

TEST_CASE("Armurerie, sur moi : l'équipement du sac qui n'est pas une pièce s'y montre",
          "[ui][armory]") {
  OnMeProbe probe(kSmallSample);
  std::vector<ArmoryPieceView> bag = {BagItem(kKnifeSlot, kKnifeId, kKnifeName),
                                      BagItem(kCapSlot, kCapId, kCapName),
                                      BagItem(kRentedSlot, kRentedId, kRentedName)};
  bag[1].worn = true;
  bag[2].rented = true;
  probe.sample.view.bag_items = bag;
  ++probe.sample.view.revision;
  probe.Settle();
  const auto& pieces = probe.sample.pieces;
  const auto worn =
      std::ranges::count_if(pieces, [](const ArmoryPieceView& piece) { return piece.worn; });
  const auto bag_rows = static_cast<std::ptrdiff_t>(bag.size());
  CHECK(probe.state.on_me_total == OnMeCount(pieces) + bag_rows);
  CHECK(probe.state.on_me_worn == worn + 1);
  REQUIRE(probe.state.on_me_order.size() == static_cast<std::size_t>(OnMeCount(pieces) + bag_rows));
  // LE CASQUE PORTÉ EST AVEC CE QUI EST PORTÉ, la dague avec l'Inventory.
  const auto line_of = [&probe, &pieces](std::size_t bag_rank) {
    const auto at =
        std::ranges::find(probe.state.on_me_order, static_cast<int>(pieces.size() + bag_rank));
    REQUIRE(at != probe.state.on_me_order.end());
    return at - probe.state.on_me_order.begin();
  };
  CHECK(line_of(1) < worn + 1);
  CHECK(line_of(0) >= worn + 1);

  const ImGuiWindow& window = ArmoryProbe::Window();
  const float right = window.Pos.x + window.Size.x - kEdgeInsetPixels;
  SECTION("« Ranger » le dépose depuis sa place") {
    const ImVec2 row = OnlyItemRow(probe, kKnifeId, kKnifeName);
    const std::optional<ArmoryWindowAction> stored =
        probe.ClickUntil(ArmoryVerb::kDeposit, row, ImVec2(right, row.y + 1.0F), kSweepStepPixels);
    REQUIRE(stored.has_value());
    CHECK(stored->bag_slot == kKnifeSlot);
  }
  SECTION("son étoile passe par le geste de l'Inventory") {
    const ImVec2 row = OnlyItemRow(probe, kKnifeId, kKnifeName);
    const std::optional<ArmoryWindowAction> starred =
        probe.ClickUntil(ArmoryVerb::kBagFavorite, ImVec2(window.Pos.x + kEdgeInsetPixels, row.y),
                         ImVec2(row.x, row.y + 1.0F), kSweepStepPixels);
    REQUIRE(starred.has_value());
    CHECK(starred->bag_slot == kKnifeSlot);
    CHECK(starred->favorite);
    CHECK(starred->piece_no == 0U);
  }
  SECTION("un objet que le dépôt refuserait se grise") {
    const ImVec2 row = OnlyItemRow(probe, kRentedId, kRentedName);
    CHECK_FALSE(
        probe.ClickUntil(ArmoryVerb::kDeposit, row, ImVec2(right, row.y + 1.0F), kSweepStepPixels)
            .has_value());
  }
}

TEST_CASE("Armurerie, sur moi : ranger l'équipement non porté", "[ui][armory]") {
  OnMeProbe probe(kSmallSample);
  probe.Settle();
  // Le bouton est en bas à droite : on clique en descendant depuis le milieu de
  // la fenêtre, jamais depuis le bas, où la bordure saisit la fenêtre.
  const auto sweep = [&probe] {
    const ImGuiWindow& window = ArmoryProbe::Window();
    const float x = window.Pos.x + window.Size.x - 3.0F * kEdgeInsetPixels;
    for (float y = window.Pos.y + window.Size.y * 0.5F;
         y < window.Pos.y + window.Size.y - kEdgeInsetPixels; y += kSweepStepPixels) {
      static_cast<void>(probe.MoveTo(ImVec2(x, y)));
      if (probe.Click().verb == ArmoryVerb::kStoreUnworn) {
        return true;
      }
    }
    return false;
  };
  CHECK(sweep());
  probe.sample.view.unworn_count = 0;
  CHECK_FALSE(sweep());
}

TEST_CASE("Armurerie, sur moi : en trois langues, aucun texte ne manque", "[ui][armory]") {
  const FrenchAfter french_after;
  const std::filesystem::path folder =
      std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "lang";
  REQUIRE(std::filesystem::exists(folder / "en.txt"));
  for (const char* const code : {"fr", "en", "es"}) {
    CAPTURE(code);
    if (std::string_view(code) == "fr") {
      ro::core::UseFrench();
    } else {
      REQUIRE(ro::core::LoadLanguage(folder / (std::string(code) + ".txt"), code).has_value());
    }
    OnMeProbe probe(kFullSample);
    probe.sample.view.blocked = true;
    probe.sample.view.loading = true;
    probe.sample.view.notice = "verdict";
    probe.Settle();
    // Une pièce portée : son infobulle, puis son menu.
    REQUIRE_FALSE(probe.state.on_me_order.empty());
    REQUIRE(
        probe
            .FindRow(
                probe.sample.pieces[static_cast<std::size_t>(probe.state.on_me_order[0])].piece_no)
            .has_value());
    static_cast<void>(probe.Click(ImGuiMouseButton_Right));
    static_cast<void>(probe.Frame());
    // Sans réponse à la recherche.
    probe.Search("introuvable");
    // Une pièce de l'Inventory : son infobulle.
    OnMeProbe bag(kSmallSample);
    bag.Search(kBagName);
    REQUIRE(bag.FindRow(kBagPiece).has_value());
    // Sans pièce sur moi, puis sans pièce du tout.
    OnMeProbe stored(kSmallSample);
    for (ArmoryPieceView& piece : stored.sample.pieces) {
      piece.place = ArmoryPlace::kStored;
    }
    ++stored.sample.view.revision;
    stored.Settle();
    CHECK(stored.state.on_me_total == 0);
    OnMeProbe empty(0);
    empty.Settle();
    const std::vector<std::string> missing = ro::core::MissingTexts();
    for (const std::string& text : missing) {
      UNSCOPED_INFO(text);
    }
    CHECK(missing.empty());
  }
}
