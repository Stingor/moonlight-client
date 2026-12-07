// CE QUI MANQUE À UN SET AVANT DE LE PORTER, annoncé d'après l'état que la
// fenêtre connaît déjà.
//
// Ce qui se vérifie : le bilan compte les pièces prêtes — rangées ou sur moi,
// et portables ici, ou déjà portées — et celles qui ne le sont pas ; la ligne
// « 2 sur 5 prêtes · 1 sur Lyra · … » le dit, et devient le résumé de la
// carte ; le bouton annonce « Porter 2 sur 5 », et son infobulle détaille ce
// qui restera ; un set dont tout est prêt garde son résumé et son bouton.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "armory_samples.h"

using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmorySetPlaceView;
using ro::ui::ArmorySetTally;
using ro::ui::ArmorySetView;

namespace {

// LES PLACES DU SET, une par pièce, plus une place libre.
constexpr std::uint8_t kWeaponPlace = 1;
constexpr std::uint8_t kGarmentPlace = 2;
constexpr std::uint8_t kAccessoryPlace = 3;
constexpr std::uint8_t kArmorPlace = 4;
constexpr std::uint8_t kShoesPlace = 6;
constexpr std::uint8_t kHeadMidPlace = 9;
constexpr std::size_t kPieceCount = 5;
constexpr const char* kWholeLabel = "Prendre et porter";

// UN SET FAIT À LA MAIN : une arme rangée et une armure portée, prêtes ; une
// cape sur Lyra ; des chaussures sur moi que l'Inventory n'a plus ; une coiffe
// rangée que ce personnage ne peut pas porter ; l'accessoire, libre.
struct Readiness {
  std::array<ArmoryPieceView, kPieceCount> pieces{};
  std::array<ArmorySetPlaceView, kPieceCount + 1> places{};
  ro::ui::ArmoryView view;
  ro::ui::ArmoryWindowState state;
  ArmorySetView set;

  Readiness() {
    const auto piece = [this](std::size_t rank, ArmoryPlace place, std::uint8_t at) {
      pieces[rank] = ArmoryPieceView{
          .piece_no = static_cast<std::uint32_t>(rank + 1), .place = place, .wearable_here = true};
      places[rank] = ArmorySetPlaceView{.place = at, .piece_no = pieces[rank].piece_no};
    };
    piece(0, ArmoryPlace::kStored, kWeaponPlace);
    piece(1, ArmoryPlace::kOnMe, kArmorPlace);
    pieces[1].worn = true;
    piece(2, ArmoryPlace::kElsewhere, kGarmentPlace);
    pieces[2].holder = ro::test_support::kSampleHolder;
    piece(3, ArmoryPlace::kOnMe, kShoesPlace);
    pieces[3].lost = true;
    piece(4, ArmoryPlace::kStored, kHeadMidPlace);
    pieces[4].wearable_here = false;
    places[kPieceCount] = ArmorySetPlaceView{.place = kAccessoryPlace};
    view.pieces = pieces;
    view.character_name = ro::test_support::kSampleCharacter;
    view.revision = 1;
    set = ArmorySetView{.set_no = 1, .name = "Build", .places = places};
    Refresh();
  }

  // Une pièce a changé : la vue avance, et l'index se refait.
  void Refresh() {
    ++view.revision;
    ro::ui::RefreshArmoryPieceIndex(state, view);
  }

  [[nodiscard]] ArmorySetTally Tally() const { return ro::ui::TallyArmorySet(state, view, set); }
};

}  // namespace

TEST_CASE("Armurerie : un set dit ce qui lui manque avant de se porter", "[ui][armory]") {
  Readiness made;
  const ArmorySetTally tally = made.Tally();
  CHECK(tally.Pieces() == 5);
  CHECK(tally.ready == 2);
  CHECK(tally.unwearable == 1);
  CHECK_FALSE(tally.AllReady());
  const std::string line =
      "2 sur 5 prêtes · 1 sur Lyra · 1 plus dans l'Inventory · 1 pas portable · 1 place libre";
  CHECK(ro::ui::ArmorySetReadiness(tally) == line);
  // LA CARTE LE DIT à la place de son résumé.
  CHECK(ro::ui::ArmorySetSummary(made.set, tally, made.view) == line);
  CHECK(ro::ui::ArmorySetWearLabel(tally, kWholeLabel) == "Porter 2 sur 5");
  CHECK(
      ro::ui::ArmorySetReadinessDetail(tally) ==
      "2 sur 5 prêtes. Le set se portera sans :\n- 1 sur Lyra\n- 1 plus dans l'Inventory\n- 1 pas "
      "portable\nUne annonce : le serveur décide au moment du geste.");

  SECTION("une pièce sur moi, non portée mais portable, est prête") {
    made.pieces[1].worn = false;
    made.Refresh();
    CHECK(made.Tally().ready == 2);
  }
  SECTION("une pièce portée est prête, même que le serveur ne dit plus portable") {
    made.pieces[1].wearable_here = false;
    made.Refresh();
    CHECK(made.Tally().ready == 2);
  }
  SECTION("une seule prête, au singulier") {
    made.pieces[0].wearable_here = false;
    made.Refresh();
    const ArmorySetTally one = made.Tally();
    CHECK(one.ready == 1);
    CHECK(one.unwearable == 2);
    CHECK(ro::ui::ArmorySetReadiness(one).starts_with("1 sur 5 prête · "));
    CHECK(ro::ui::ArmorySetReadiness(one).find("2 pas portables") != std::string::npos);
  }
  SECTION("tout prêt : le résumé et le bouton d'avant") {
    made.pieces[2].place = ArmoryPlace::kStored;
    made.pieces[3].lost = false;
    made.pieces[4].wearable_here = true;
    made.Refresh();
    const ArmorySetTally whole = made.Tally();
    CHECK(whole.AllReady());
    CHECK(ro::ui::ArmorySetSummary(made.set, whole, made.view) == "2 sur moi · 1 place libre");
    CHECK(std::string(ro::ui::ArmorySetWearLabel(whole, kWholeLabel)) == kWholeLabel);
    CHECK(ro::ui::ArmorySetReadinessDetail(whole).empty());
  }
  SECTION("un set qu'il ne peut pas porter garde son résumé") {
    made.set.wearable_here = false;
    CHECK(ro::ui::ArmorySetSummary(made.set, tally, made.view) == "Pas pour Aldric");
  }
}
