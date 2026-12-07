// L'ÉTOILE DES FAVORIS DANS L'ARMURERIE — fenêtre dessinée hors jeu : le tri
// « favoris d'abord », la case « Favoris », la colonne de l'étoile et ses
// gestes, ceux du sac (Maj + clic droit) et du storage (Ctrl + clic).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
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
using ro::ui::ArmorySort;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

constexpr int kSamplePieces = 40;
// La colonne de l'étoile, la première.
constexpr int kStarColumn = 0;

// LA TABLE DE L'ONGLET MONTRÉ, telle qu'ImGui la tient.
[[nodiscard]] ImGuiTable* ShownTable(std::string_view id) {
  for (int rank = 0; rank < GImGui->Tables.GetMapSize(); ++rank) {
    ImGuiTable* table = GImGui->Tables.TryGetMapData(rank);
    if (table != nullptr && table->InnerWindow != nullptr &&
        std::string_view(table->InnerWindow->Name).find(id) != std::string_view::npos) {
      return table;
    }
  }
  return nullptr;
}

// La première pièce de l'échantillon à cet endroit.
[[nodiscard]] ArmoryPieceView& FirstAt(ArmoryProbe& probe, ArmoryPlace place) {
  const auto found = std::ranges::find(probe.sample.pieces, place, &ArmoryPieceView::place);
  REQUIRE(found != probe.sample.pieces.end());
  return *found;
}

// La recherche de son nom : la pièce est en vue, parmi peu d'autres.
void Only(ArmoryProbe& probe, const ArmoryPieceView& piece) {
  probe.Search(piece.name);
  REQUIRE(std::ranges::any_of(probe.state.order, [&probe, &piece](int rank) {
    return probe.sample.pieces[static_cast<std::size_t>(rank)].piece_no == piece.piece_no;
  }));
}

// LE MILIEU DE LA CASE DE L'ÉTOILE, sur la ligne de cette pièce.
[[nodiscard]] std::optional<ImVec2> StarCell(ArmoryProbe& probe, std::uint32_t piece_no) {
  const std::optional<ImVec2> row = probe.FindRow(piece_no);
  if (!row.has_value()) {
    return std::nullopt;
  }
  const ImGuiTable* table = ShownTable("##pieces");
  REQUIRE(table != nullptr);
  const ImGuiTableColumn& star = table->Columns[kStarColumn];
  return ImVec2((star.MinX + star.MaxX) * 0.5F, row->y);
}

// Un clic, `modifier` tenue, rend l'intention des deux images.
[[nodiscard]] ArmoryWindowAction ClickWith(ArmoryProbe& probe, ImGuiKey modifier,
                                           ImGuiMouseButton button = ImGuiMouseButton_Left) {
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(modifier, true);
  const ArmoryWindowAction action = probe.Click(button);
  io.AddKeyEvent(modifier, false);
  static_cast<void>(probe.Frame());
  return action;
}

}  // namespace

TEST_CASE("Tri des pièces : les favorites d'abord, le nom montant départage", "[ui][armory]") {
  const auto piece = [](std::uint32_t piece_no, std::string_view name, bool favorite) {
    ArmoryPieceView made;
    made.piece_no = piece_no;
    made.name = name;
    made.favorite = favorite;
    return made;
  };
  std::vector<ArmoryPieceView> pieces = {piece(1, "Zircon", true), piece(2, "Ambre", false),
                                         piece(3, "Béryl", true), piece(4, "Corail", false)};
  const auto sorted = [&pieces](bool descending) {
    std::ranges::stable_sort(pieces, [descending](const auto& left, const auto& right) {
      return ro::ui::CompareArmoryPieces(left, right, ArmorySort::kFavorite, descending, {}) < 0;
    });
    std::vector<std::uint32_t> numbers;
    for (const ArmoryPieceView& made : pieces) {
      numbers.push_back(made.piece_no);
    }
    return numbers;
  };
  CHECK(sorted(false) == std::vector<std::uint32_t>{3, 1, 2, 4});
  CHECK(sorted(true) == std::vector<std::uint32_t>{2, 4, 3, 1});
}

TEST_CASE(
    "Armurerie : la case « Favoris » ne garde que les favorites, et l'en-tête de l'étoile "
    "les trie",
    "[ui][armory]") {
  ArmoryProbe probe(kSamplePieces, ArmoryTab::kPieces);
  for (const std::uint32_t piece_no : {7U, 12U, 30U}) {
    REQUIRE(probe.sample.Piece(piece_no) != nullptr);
    probe.sample.Piece(piece_no)->favorite = true;
  }
  ++probe.sample.view.revision;
  probe.Settle();
  REQUIRE(probe.state.order.size() == static_cast<std::size_t>(kSamplePieces));

  probe.state.favorites_only = true;
  probe.Settle();
  std::vector<std::uint32_t> shown;
  for (const int rank : probe.state.order) {
    shown.push_back(probe.sample.pieces[static_cast<std::size_t>(rank)].piece_no);
  }
  std::ranges::sort(shown);
  CHECK(shown == std::vector<std::uint32_t>{7, 12, 30});

  // L'EN-TÊTE DE L'ÉTOILE trie les favorites d'abord.
  probe.state.favorites_only = false;
  probe.Settle();
  const ImGuiTable* table = ShownTable("##pieces");
  REQUIRE(table != nullptr);
  const ImGuiTableColumn& star = table->Columns[kStarColumn];
  static_cast<void>(probe.MoveTo(
      ImVec2((star.MinX + star.MaxX) * 0.5F, table->OuterRect.Min.y + ImGui::GetTextLineHeight())));
  static_cast<void>(probe.Click());
  probe.Settle();
  CHECK(probe.state.sort == ArmorySort::kFavorite);
  CHECK_FALSE(probe.state.sort_descending);
  REQUIRE(probe.state.order.size() == static_cast<std::size_t>(kSamplePieces));
  for (std::size_t line = 0; line < 3; ++line) {
    CHECK(probe.sample.pieces[static_cast<std::size_t>(probe.state.order[line])].favorite);
  }
  CHECK_FALSE(probe.sample.pieces[static_cast<std::size_t>(probe.state.order[3])].favorite);
}

TEST_CASE("Armurerie : la colonne de l'étoile laisse sa place à la flèche de tri", "[ui][armory]") {
  // La flèche de tri d'ImGui : une fraction de la police, plus la marge d'un
  // cadre, au bout droit de l'en-tête. L'étoile, elle, prend au moins la
  // hauteur de la police : la fenêtre resserre la marge verticale des cadres.
  constexpr float kSortArrowScale = 0.65F;
  ArmoryProbe probe(kSamplePieces, ArmoryTab::kPieces);
  probe.Settle();
  const ImGuiTable* table = ShownTable("##pieces");
  REQUIRE(table != nullptr);
  const float arrow =
      std::trunc(ImGui::GetFontSize() * kSortArrowScale + ImGui::GetStyle().FramePadding.x);
  CHECK(table->Columns[kStarColumn].WidthGiven >= ImGui::GetFontSize() + arrow);
}

TEST_CASE("Armurerie : un clic sur la case de l'étoile la change", "[ui][armory]") {
  ArmoryProbe probe(kSamplePieces, ArmoryTab::kPieces);
  probe.Settle();
  ArmoryPieceView& stored = FirstAt(probe, ArmoryPlace::kStored);
  stored.favorite = true;
  ++probe.sample.view.revision;
  Only(probe, stored);
  const std::optional<ImVec2> cell = StarCell(probe, stored.piece_no);
  REQUIRE(cell.has_value());

  static_cast<void>(probe.MoveTo(*cell));
  const ArmoryWindowAction removed = probe.Click();
  CHECK(removed.verb == ArmoryVerb::kFavorite);
  CHECK(removed.piece_no == stored.piece_no);
  CHECK_FALSE(removed.favorite);

  stored.favorite = false;
  ++probe.sample.view.revision;
  probe.Settle();
  static_cast<void>(probe.MoveTo(*cell));
  const ArmoryWindowAction added = probe.Click();
  CHECK(added.verb == ArmoryVerb::kFavorite);
  CHECK(added.favorite);

  // EN VOL, la case se grise : un second clic ne la redemande pas.
  stored.favorite_pending = true;
  ++probe.sample.view.revision;
  probe.Settle();
  static_cast<void>(probe.MoveTo(*cell));
  CHECK(probe.Click().verb == ArmoryVerb::kNothing);
}

TEST_CASE("Armurerie : l'étoile d'une pièce sortie par un autre personnage ne se change pas d'ici",
          "[ui][armory]") {
  ArmoryProbe probe(kSamplePieces, ArmoryTab::kPieces);
  probe.Settle();
  const ArmoryPieceView& away = FirstAt(probe, ArmoryPlace::kElsewhere);
  Only(probe, away);
  const std::optional<ImVec2> cell = StarCell(probe, away.piece_no);
  REQUIRE(cell.has_value());
  static_cast<void>(probe.MoveTo(*cell));
  CHECK(probe.Click().verb == ArmoryVerb::kNothing);
  CHECK(ClickWith(probe, ImGuiMod_Shift, ImGuiMouseButton_Right).verb == ArmoryVerb::kNothing);
}

TEST_CASE("Armurerie : Maj + clic droit et Ctrl + clic changent l'étoile d'une ligne",
          "[ui][armory]") {
  ArmoryProbe probe(kSamplePieces, ArmoryTab::kPieces);
  probe.Settle();
  const ArmoryPieceView& stored = FirstAt(probe, ArmoryPlace::kStored);
  Only(probe, stored);
  REQUIRE(probe.FindRow(stored.piece_no).has_value());

  // LE GESTE DU SAC : le menu ne s'ouvre pas.
  const ArmoryWindowAction shifted = ClickWith(probe, ImGuiMod_Shift, ImGuiMouseButton_Right);
  CHECK(shifted.verb == ArmoryVerb::kFavorite);
  CHECK(shifted.piece_no == stored.piece_no);
  CHECK(shifted.favorite);
  CHECK(GImGui->OpenPopupStack.Size == 0);

  // LE GESTE DU STORAGE.
  const ArmoryWindowAction controlled = ClickWith(probe, ImGuiMod_Ctrl);
  CHECK(controlled.verb == ArmoryVerb::kFavorite);
  CHECK(controlled.piece_no == stored.piece_no);

  // Le clic droit seul ouvre toujours le menu.
  static_cast<void>(probe.Click(ImGuiMouseButton_Right));
  CHECK(GImGui->OpenPopupStack.Size == 1);
}

TEST_CASE("Armurerie : l'onglet Sur moi montre aussi la colonne de l'étoile", "[ui][armory]") {
  ArmoryProbe probe(kSamplePieces, ArmoryTab::kOnMe);
  probe.Settle();
  const ImGuiTable* table = ShownTable("##sur_moi");
  REQUIRE(table != nullptr);
  CHECK(std::string_view(ImGui::TableGetColumnName(table, kStarColumn)) == "###etoile");
}
