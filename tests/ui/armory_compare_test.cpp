// LA PIÈCE PORTÉE AU MÊME EMPLACEMENT, dans l'infobulle d'une pièce de
// l'armurerie.
//
// Ce qui se vérifie : la pièce portée de même famille s'y trouve ; une coiffe
// ou un costume veut une place commune ; deux accessoires portés se montrent
// tous deux ; un objet du sac porté compte ; une pièce portée ne se compare
// pas à elle-même. Dessinée, l'infobulle pose ses deux fiches côte à côte, et
// le réglage les retire.

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::ui::ArmoryFamily;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmoryTab;

namespace {

constexpr std::uint16_t kHeadTop = 1U << 8U;
constexpr std::uint16_t kHeadMid = 1U << 9U;
constexpr std::uint16_t kWingsCostume = 1U << 2U;
constexpr std::uint16_t kTopCostume = 1U << 8U;
constexpr int kSmallSample = 14;
// Dans l'échantillon : la coiffe 1 est portée, la coiffe 9 rangée, aux mêmes
// places.
constexpr std::uint32_t kWornHead = 1;
constexpr std::uint32_t kStoredHead = 9;
constexpr const char* kWornName = "Helm 1";
constexpr const char* kStoredName = "Helm 9";

[[nodiscard]] ArmoryPieceView Piece(std::uint32_t piece_no, ArmoryFamily family, bool worn) {
  return ArmoryPieceView{.piece_no = piece_no,
                         .family = family,
                         .place = worn ? ArmoryPlace::kOnMe : ArmoryPlace::kStored,
                         .worn = worn};
}

// L'infobulle de cette image, si elle est montrée.
[[nodiscard]] const ImGuiWindow* Tooltip() {
  const ImGuiWindow* tooltip = ImGui::FindWindowByName("##Tooltip_00");
  return tooltip != nullptr && tooltip->Active ? tooltip : nullptr;
}

// L'infobulle de cette image pose-t-elle ses deux fiches côte à côte ?
[[nodiscard]] bool Compared() {
  const ImGuiWindow* tooltip = Tooltip();
  if (tooltip == nullptr) {
    return false;
  }
  const ImGuiTable* table = ImGui::TableFindByID(ImHashStr("##comparer", 0, tooltip->ID));
  return table != nullptr && table->LastFrameActive == GImGui->FrameCount;
}

}  // namespace

TEST_CASE("Armurerie : la pièce portée au même emplacement", "[ui][armory]") {
  std::vector<ArmoryPieceView> pieces = {
      Piece(1, ArmoryFamily::kWeapon, false),   Piece(2, ArmoryFamily::kWeapon, true),
      Piece(3, ArmoryFamily::kArmor, true),     Piece(4, ArmoryFamily::kAccessory, false),
      Piece(5, ArmoryFamily::kAccessory, true), Piece(6, ArmoryFamily::kHead, false),
      Piece(7, ArmoryFamily::kHead, true),      Piece(8, ArmoryFamily::kCostume, false),
      Piece(9, ArmoryFamily::kCostume, true)};
  pieces[5].general_places = kHeadTop;
  pieces[6].general_places = kHeadMid;
  pieces[7].costume_places = kTopCostume;
  pieces[8].costume_places = kWingsCostume;
  std::vector<ArmoryPieceView> bag = {ArmoryPieceView{
      .family = ArmoryFamily::kAccessory, .place = ArmoryPlace::kOnMe, .worn = true}};
  bag[0].bag_item = true;
  ro::ui::ArmoryView view;
  view.pieces = pieces;
  view.bag_items = bag;

  SECTION("une arme : l'arme portée, et elle seule") {
    const auto worn = ro::ui::ArmoryWornAlongside(view, pieces[0]);
    CHECK(worn[0] == &pieces[1]);
    CHECK(worn[1] == nullptr);
  }
  SECTION("un accessoire : les deux portés, pièce et objet du sac") {
    const auto worn = ro::ui::ArmoryWornAlongside(view, pieces[3]);
    CHECK(worn[0] == &pieces[4]);
    CHECK(worn[1] == &bag[0]);
  }
  SECTION("une coiffe ou un costume veut une place commune") {
    CHECK(ro::ui::ArmoryWornAlongside(view, pieces[5])[0] == nullptr);
    CHECK(ro::ui::ArmoryWornAlongside(view, pieces[7])[0] == nullptr);
    pieces[6].general_places = kHeadTop | kHeadMid;
    pieces[8].costume_places = kTopCostume;
    CHECK(ro::ui::ArmoryWornAlongside(view, pieces[5])[0] == &pieces[6]);
    CHECK(ro::ui::ArmoryWornAlongside(view, pieces[7])[0] == &pieces[8]);
  }
  SECTION("une pièce portée ne se compare à rien") {
    CHECK(ro::ui::ArmoryWornAlongside(view, pieces[1])[0] == nullptr);
  }
}

TEST_CASE("Armurerie : l'infobulle pose la pièce portée à côté", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
  REQUIRE(probe.sample.Piece(kWornHead)->worn);
  REQUIRE(probe.sample.Piece(kStoredHead)->place == ArmoryPlace::kStored);
  probe.Search(kStoredName);
  REQUIRE(probe.FindRow(kStoredHead).has_value());
  CHECK(Compared());

  SECTION("le réglage la retire") {
    probe.state.compare_worn = false;
    REQUIRE(probe.FindRow(kStoredHead).has_value());
    REQUIRE(Tooltip() != nullptr);
    CHECK_FALSE(Compared());
  }
}

TEST_CASE("Armurerie : la pièce portée n'a qu'une fiche", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample, ArmoryTab::kOnMe);
  probe.Search(kWornName);
  REQUIRE(probe.FindRow(kWornHead).has_value());
  REQUIRE(Tooltip() != nullptr);
  CHECK_FALSE(Compared());
}
