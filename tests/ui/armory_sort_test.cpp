// LE TRI DES PIÈCES DE L'ARMURERIE : chaque clé dans les deux sens et le nom
// qui départage toujours dans l'ordre montant, sans fenêtre ; puis, fenêtre
// dessinée hors jeu, le combo et les en-têtes de la table qui disent le même
// tri.

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

namespace {

using ro::test_support::ArmoryProbe;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmorySetView;
using ro::ui::ArmorySort;
using ro::ui::ArmoryTab;

// Les numéros des pièces faites à la main.
constexpr std::uint32_t kStoredZ = 1;
constexpr std::uint32_t kStoredA = 2;
constexpr std::uint32_t kOnMeM = 3;
constexpr std::uint32_t kLyraB = 4;
constexpr std::uint32_t kAnnaC = 5;
constexpr std::uint32_t kOnMeD = 6;

constexpr std::uint16_t kHuntSet = 1;
constexpr std::uint16_t kAlphaSet = 2;
constexpr std::array<std::uint16_t, 1> kHunt = {kHuntSet};
constexpr std::array<std::uint16_t, 2> kHuntAndAlpha = {kHuntSet, kAlphaSet};

// UNE ARMURERIE FAITE À LA MAIN, où l'ordre des noms ne suit aucune autre
// clé : deux rangées, deux sur moi, deux sur d'autres personnages, des
// pièces hors set, dans « Chasse », et dans « Chasse » et « Alpha ».
struct HandMade {
  HandMade() {
    const auto piece = [](std::uint32_t piece_no, std::string_view name, ArmoryPlace place,
                          std::string_view holder, std::span<const std::uint16_t> set_nos) {
      ArmoryPieceView made;
      made.piece_no = piece_no;
      made.name = name;
      made.place = place;
      made.holder = holder;
      made.set_nos = set_nos;
      return made;
    };
    pieces = {
        piece(kStoredZ, "Zircon", ArmoryPlace::kStored, "", kHunt),
        piece(kStoredA, "Ambre", ArmoryPlace::kStored, "", {}),
        piece(kOnMeM, "Menthe", ArmoryPlace::kOnMe, "", kHuntAndAlpha),
        piece(kLyraB, "Béryl", ArmoryPlace::kElsewhere, "Lyra", {}),
        piece(kAnnaC, "Corail", ArmoryPlace::kElsewhere, "Anna", kHunt),
        piece(kOnMeD, "Diamant", ArmoryPlace::kOnMe, "", {}),
    };
    sets[0].set_no = kHuntSet;
    sets[0].name = "Chasse";
    sets[1].set_no = kAlphaSet;
    sets[1].name = "Alpha";
  }

  [[nodiscard]] std::vector<std::uint32_t> Sorted(ArmorySort sort, bool descending) const {
    std::vector<ArmoryPieceView> sorted = pieces;
    std::ranges::stable_sort(
        sorted, [&](const ArmoryPieceView& left, const ArmoryPieceView& right) {
          return ro::ui::CompareArmoryPieces(left, right, sort, descending, sets) < 0;
        });
    std::vector<std::uint32_t> numbers;
    for (const ArmoryPieceView& piece : sorted) {
      numbers.push_back(piece.piece_no);
    }
    return numbers;
  }

  std::vector<ArmoryPieceView> pieces;
  std::array<ArmorySetView, 2> sets{};
};

using Order = std::vector<std::uint32_t>;

// LA TABLE DE L'ONGLET PIÈCES, telle qu'ImGui la tient.
[[nodiscard]] ImGuiTable* PiecesTable() {
  for (int rank = 0; rank < GImGui->Tables.GetMapSize(); ++rank) {
    ImGuiTable* table = GImGui->Tables.TryGetMapData(rank);
    if (table != nullptr && table->InnerWindow != nullptr &&
        std::string_view(table->InnerWindow->Name).find("##pieces") != std::string_view::npos) {
      return table;
    }
  }
  return nullptr;
}

// La colonne où la table montre sa flèche, et son sens ; vide sans flèche.
struct Arrow {
  int column = 0;
  bool descending = false;
};
[[nodiscard]] std::optional<Arrow> ArrowOf(const ImGuiTable& table) {
  for (int column = 0; column < table.ColumnsCount; ++column) {
    const ImGuiTableColumn& shown = table.Columns[column];
    if (shown.SortOrder != -1) {
      return Arrow{.column = column,
                   .descending = shown.SortDirection == ImGuiSortDirection_Descending};
    }
  }
  return std::nullopt;
}

// Un clic sur l'en-tête d'une colonne.
void ClickHeader(ArmoryProbe& probe, int column) {
  ImGuiTable* table = PiecesTable();
  REQUIRE(table != nullptr);
  const ImGuiTableColumn& shown = table->Columns[column];
  const ImVec2 at((shown.MinX + shown.MaxX) * 0.5F,
                  table->OuterRect.Min.y + ImGui::GetTextLineHeight() * 0.5F + 2.0F);
  static_cast<void>(probe.MoveTo(at));
  static_cast<void>(probe.Click());
  probe.Settle();
}

// La première colonne est celle de l'étoile.
constexpr int kNameColumn = 1;
constexpr int kSetsColumn = 2;
constexpr int kPlaceColumn = 3;

}  // namespace

TEST_CASE("Tri des pièces : le nom, dans les deux sens", "[ui][armory]") {
  const HandMade made;
  CHECK(made.Sorted(ArmorySort::kName, false) ==
        Order{kStoredA, kLyraB, kAnnaC, kOnMeD, kOnMeM, kStoredZ});
  CHECK(made.Sorted(ArmorySort::kName, true) ==
        Order{kStoredZ, kOnMeM, kOnMeD, kAnnaC, kLyraB, kStoredA});
}

TEST_CASE("Tri des pièces : l'endroit, par personnage, le nom montant départage", "[ui][armory]") {
  const HandMade made;
  CHECK(made.Sorted(ArmorySort::kPlace, false) ==
        Order{kStoredA, kStoredZ, kOnMeD, kOnMeM, kAnnaC, kLyraB});
  // Le sens s'inverse ; dans un même endroit, le nom reste montant.
  CHECK(made.Sorted(ArmorySort::kPlace, true) ==
        Order{kLyraB, kAnnaC, kOnMeD, kOnMeM, kStoredA, kStoredZ});
}

TEST_CASE("Tri des pièces : hors set d'abord, puis le nom du premier set", "[ui][armory]") {
  const HandMade made;
  // « Menthe » est dans « Alpha », qui vient avant « Chasse ».
  CHECK(made.Sorted(ArmorySort::kSets, false) ==
        Order{kStoredA, kLyraB, kOnMeD, kOnMeM, kAnnaC, kStoredZ});
  CHECK(made.Sorted(ArmorySort::kSets, true) ==
        Order{kAnnaC, kStoredZ, kOnMeM, kStoredA, kLyraB, kOnMeD});
}

TEST_CASE("Tri des pièces : le combo et les en-têtes disent le même tri", "[ui][armory]") {
  ArmoryProbe probe(ro::test_support::kSampleSetCount, ArmoryTab::kPieces);
  probe.Settle();
  ImGuiTable* table = PiecesTable();
  REQUIRE(table != nullptr);

  SECTION("le tri choisi pose sa flèche") {
    probe.state.sort = ArmorySort::kPlace;
    probe.Settle();
    const std::optional<Arrow> arrow = ArrowOf(*table);
    REQUIRE(arrow.has_value());
    CHECK(arrow->column == kPlaceColumn);
    CHECK_FALSE(arrow->descending);
  }
  SECTION("« Par famille » ne pose aucune flèche") {
    probe.state.sort = ArmorySort::kFamily;
    probe.Settle();
    CHECK_FALSE(ArrowOf(*table).has_value());
  }
  SECTION("un clic trie, un second inverse") {
    ClickHeader(probe, kSetsColumn);
    CHECK(probe.state.sort == ArmorySort::kSets);
    CHECK_FALSE(probe.state.sort_descending);
    ClickHeader(probe, kSetsColumn);
    CHECK(probe.state.sort == ArmorySort::kSets);
    CHECK(probe.state.sort_descending);
    ClickHeader(probe, kNameColumn);
    CHECK(probe.state.sort == ArmorySort::kName);
    CHECK_FALSE(probe.state.sort_descending);
  }
}
