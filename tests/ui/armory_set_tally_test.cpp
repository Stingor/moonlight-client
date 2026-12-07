// LE BILAN D'UN SET quand l'une de ses pièces sur moi n'est plus dans
// l'Inventory : elle ne compte ni sur moi, ni pour ranger ou porter.

#include <array>
#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

namespace {

using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmorySetGesture;
using ro::ui::ArmorySetPlaceView;
using ro::ui::ArmorySetView;

constexpr std::uint8_t kArmorPlace = 4;
constexpr std::uint8_t kGarmentPlace = 2;

}  // namespace

TEST_CASE("Armurerie : une pièce plus dans l'Inventory ne compte pas sur moi", "[ui][armory]") {
  // Une armure sur moi, et une cape que le serveur me croit tenir, jetée
  // depuis la liste.
  std::array<ArmoryPieceView, 2> pieces{};
  pieces[0].piece_no = 1;
  pieces[0].place = ArmoryPlace::kOnMe;
  pieces[0].wearable_here = true;
  pieces[1].piece_no = 2;
  pieces[1].place = ArmoryPlace::kOnMe;
  pieces[1].lost = true;
  const std::array<ArmorySetPlaceView, 2> places = {
      ArmorySetPlaceView{.place = kArmorPlace, .piece_no = 1U},
      ArmorySetPlaceView{.place = kGarmentPlace, .piece_no = 2U}};
  ro::ui::ArmoryView view;
  view.pieces = pieces;
  view.revision = 1;
  ro::ui::ArmoryWindowState state;
  ro::ui::RefreshArmoryPieceIndex(state, view);
  const ArmorySetView set{.set_no = 1, .name = "Build", .places = places};

  const ro::ui::ArmorySetTally tally = ro::ui::TallyArmorySet(state, view, set);
  CHECK(tally.on_me == 1);
  CHECK(tally.lost == 1);
  CHECK(tally.Pieces() == 2);
  // L'armure est prête, la cape non : la carte le dit.
  CHECK(ro::ui::ArmorySetSummary(set, tally, view) == "1 sur 2 prête · 1 plus dans l'Inventory");
  // L'armure se range ; la cape n'a rien à ranger ni à porter.
  CHECK(ro::ui::ArmorySetGestureUseful(ArmorySetGesture::kStore, tally));
  CHECK(ro::ui::ArmorySetGestureUseful(ArmorySetGesture::kWear, tally));

  // Seule la cape perdue : plus rien à ranger, ni à porter.
  pieces[0].place = ArmoryPlace::kElsewhere;
  pieces[0].holder = "Lyra";
  const ro::ui::ArmorySetTally lost_only = ro::ui::TallyArmorySet(state, view, set);
  CHECK(lost_only.on_me == 0);
  CHECK_FALSE(ro::ui::ArmorySetGestureUseful(ArmorySetGesture::kStore, lost_only));
  CHECK_FALSE(ro::ui::ArmorySetGestureUseful(ArmorySetGesture::kWear, lost_only));
  CHECK_FALSE(ro::ui::ArmorySetGestureUseful(ArmorySetGesture::kTake, lost_only));
}
