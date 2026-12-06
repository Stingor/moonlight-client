// LE SÉLECTEUR D'UNE PLACE DE SET, sans fenêtre : les pièces qu'il propose, leur
// ordre, la recherche, et ce qu'il grise avec sa raison — la même règle que
// le glisser depuis l'onglet Pièces.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

namespace {

using ro::ui::ArmoryFamily;
using ro::ui::ArmoryLayer;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmoryPlaceBar;
using ro::ui::ArmoryPlaceChoices;
using ro::ui::ArmoryPlaceChoicesOf;
using ro::ui::ArmorySetPlaceView;
using ro::ui::ArmorySetView;
using ro::ui::ArmoryView;
using ro::ui::ArmoryWindowState;

constexpr std::uint8_t kHeadTop = 8;
constexpr std::uint8_t kWeapon = ro::ui::kArmoryWeaponPlace;
constexpr std::uint8_t kShield = ro::ui::kArmoryShieldPlace;
constexpr std::uint8_t kRightAccessory = 3;
constexpr std::uint8_t kLeftAccessory = 7;
constexpr std::uint8_t kArmor = 4;

// Les numéros des pièces faites à la main.
constexpr std::uint32_t kStoredCapB = 1;
constexpr std::uint32_t kStoredCapA = 2;
constexpr std::uint32_t kWornHelm = 3;
constexpr std::uint32_t kLentHat = 4;
constexpr std::uint32_t kPendingCap = 5;
constexpr std::uint32_t kCostumeCap = 6;
constexpr std::uint32_t kPlate = 7;
constexpr std::uint32_t kGreatSword = 8;
constexpr std::uint32_t kDagger = 9;
constexpr std::uint32_t kGuard = 10;
constexpr std::uint32_t kRing = 11;

[[nodiscard]] constexpr std::uint16_t Bit(std::uint8_t place) noexcept {
  return static_cast<std::uint16_t>(1U << place);
}

[[nodiscard]] ArmoryPieceView Piece(std::uint32_t piece_no, std::string_view name,
                                    ArmoryFamily family, std::uint16_t general,
                                    ArmoryPlace place = ArmoryPlace::kStored) {
  ArmoryPieceView piece;
  piece.piece_no = piece_no;
  piece.name = name;
  piece.family = family;
  piece.general_places = general;
  piece.place = place;
  return piece;
}

// UNE ARMURERIE FAITE À LA MAIN : des coiffes hautes en tout endroit, dans le
// désordre des noms, des groupes que l'ordre des noms ne suit pas ; une coiffe
// costume, une armure, des armes et un bouclier, un anneau des deux côtés.
struct HandMade {
  HandMade() {
    pieces = {
        Piece(kLentHat, "Auréole", ArmoryFamily::kHead, Bit(kHeadTop), ArmoryPlace::kElsewhere),
        Piece(kWornHelm, "Bandeau", ArmoryFamily::kHead, Bit(kHeadTop), ArmoryPlace::kOnMe),
        Piece(kStoredCapB, "Casquette B", ArmoryFamily::kHead, Bit(kHeadTop)),
        Piece(kStoredCapA, "Casquette A", ArmoryFamily::kHead, Bit(kHeadTop)),
        Piece(kPendingCap, "Casquette en vol", ArmoryFamily::kHead, Bit(kHeadTop)),
        Piece(kCostumeCap, "Coiffe costume", ArmoryFamily::kCostume, 0),
        Piece(kPlate, "Armure", ArmoryFamily::kArmor, Bit(kArmor)),
        Piece(kGreatSword, "Épée à deux mains", ArmoryFamily::kWeapon, Bit(kWeapon)),
        Piece(kDagger, "Dague", ArmoryFamily::kWeapon,
              static_cast<std::uint16_t>(Bit(kWeapon) | Bit(kShield))),
        Piece(kGuard, "Bouclier", ArmoryFamily::kShield, Bit(kShield)),
        Piece(kRing, "Anneau", ArmoryFamily::kAccessory,
              static_cast<std::uint16_t>(Bit(kRightAccessory) | Bit(kLeftAccessory))),
    };
    pieces[0].holder = "Lyra";
    pieces[4].pending = true;
    pieces[5].costume_places = Bit(kHeadTop);
    pieces[7].two_handed = true;
    view.pieces = pieces;
  }

  // Un set qui déclare ces places, et la vue qui le porte.
  [[nodiscard]] const ArmorySetView& Set(std::vector<ArmorySetPlaceView> declared,
                                         ArmoryLayer kind = ArmoryLayer::kGeneral) {
    places = std::move(declared);
    set.set_no = 1;
    set.name = "Chasse";
    set.kind = kind;
    set.places = places;
    view.sets = std::span<const ArmorySetView>(&set, 1);
    ro::ui::RefreshArmoryPieceIndex(state, view);
    return set;
  }

  [[nodiscard]] ArmoryPlaceChoices Choices(std::uint8_t place, std::string_view needle = {},
                                           ArmoryLayer layer = ArmoryLayer::kGeneral) const {
    return ArmoryPlaceChoicesOf(state, view, set, layer, place, needle);
  }

  [[nodiscard]] std::vector<std::uint32_t> Numbers(const ArmoryPlaceChoices& found) const {
    std::vector<std::uint32_t> numbers;
    for (const ro::ui::ArmoryPlaceChoice& choice : found.choices) {
      numbers.push_back(pieces[static_cast<std::size_t>(choice.rank)].piece_no);
    }
    return numbers;
  }

  [[nodiscard]] const ro::ui::ArmoryPlaceChoice* Choice(const ArmoryPlaceChoices& found,
                                                        std::uint32_t piece_no) const {
    for (const ro::ui::ArmoryPlaceChoice& choice : found.choices) {
      if (pieces[static_cast<std::size_t>(choice.rank)].piece_no == piece_no) {
        return &choice;
      }
    }
    return nullptr;
  }

  std::vector<ArmoryPieceView> pieces;
  std::vector<ArmorySetPlaceView> places;
  ArmorySetView set;
  ArmoryView view;
  ArmoryWindowState state;
};

[[nodiscard]] ArmorySetPlaceView Held(std::uint8_t place, std::uint32_t piece_no) {
  return ArmorySetPlaceView{.layer = ArmoryLayer::kGeneral, .place = place, .piece_no = piece_no};
}

}  // namespace

TEST_CASE("Sélecteur d'une place : les rangées, puis sur moi, puis ailleurs, chacun par nom",
          "[ui][armory]") {
  HandMade made;
  static_cast<void>(made.Set({}));
  const ArmoryPlaceChoices found = made.Choices(kHeadTop);
  // Ni la coiffe costume, ni l'armure : elles ne vont pas à la coiffe haute
  // générale.
  CHECK(found.fitting == 5);
  CHECK(made.Numbers(found) ==
        std::vector<std::uint32_t>{kStoredCapA, kStoredCapB, kPendingCap, kWornHelm, kLentHat});
  // La coiffe costume va à la coiffe haute costume, et elle seule.
  CHECK(made.Numbers(made.Choices(kHeadTop, {}, ArmoryLayer::kCostume)) ==
        std::vector<std::uint32_t>{kCostumeCap});
}

TEST_CASE("Sélecteur d'une place : la recherche filtre, et ne fait pas dire qu'aucune n'y va",
          "[ui][armory]") {
  HandMade made;
  static_cast<void>(made.Set({}));
  CHECK(made.Numbers(made.Choices(kHeadTop, "casquette a")) ==
        std::vector<std::uint32_t>{kStoredCapA});
  const ArmoryPlaceChoices none = made.Choices(kHeadTop, "zzz");
  CHECK(none.choices.empty());
  CHECK(none.fitting == 5);
  // Des chaussures : aucune pièce de l'armurerie n'y va.
  const ArmoryPlaceChoices shoes = made.Choices(6);
  CHECK(shoes.choices.empty());
  CHECK(shoes.fitting == 0);
}

TEST_CASE("Sélecteur d'une place : ce qui reviendrait refusé, ou ferait un set bancal, est grisé",
          "[ui][armory]") {
  HandMade made;
  SECTION("la pièce de la place, et celle dont une commande attend") {
    static_cast<void>(made.Set({Held(kHeadTop, kWornHelm)}));
    const ArmoryPlaceChoices found = made.Choices(kHeadTop);
    CHECK(made.Choice(found, kWornHelm)->bar == ArmoryPlaceBar::kAlreadyHere);
    CHECK(made.Choice(found, kPendingCap)->bar == ArmoryPlaceBar::kPending);
    CHECK(made.Choice(found, kStoredCapA)->bar == ArmoryPlaceBar::kNone);
  }
  SECTION("le bouclier, que tient l'arme à deux mains") {
    static_cast<void>(made.Set({Held(kWeapon, kGreatSword)}));
    const ArmoryPlaceChoices found = made.Choices(kShield);
    CHECK(made.Choice(found, kGuard)->bar == ArmoryPlaceBar::kTwoHandsHeld);
    CHECK(made.Choice(found, kDagger)->bar == ArmoryPlaceBar::kTwoHandsHeld);
  }
  SECTION("une arme à deux mains, la main gauche prise") {
    static_cast<void>(made.Set({Held(kWeapon, kDagger), Held(kShield, kGuard)}));
    const ArmoryPlaceChoices found = made.Choices(kWeapon);
    CHECK(made.Choice(found, kGreatSword)->bar == ArmoryPlaceBar::kLeftHandTaken);
    CHECK(made.Choice(found, kDagger)->bar == ArmoryPlaceBar::kAlreadyHere);
  }
  SECTION("une arme d'une main quitte la main gauche pour la droite") {
    static_cast<void>(made.Set({Held(kShield, kDagger)}));
    const ArmoryPlaceChoices found = made.Choices(kWeapon);
    // Elle tient la main gauche, qu'elle quittera : rien ne l'empêche.
    CHECK(made.Choice(found, kDagger)->bar == ArmoryPlaceBar::kNone);
    CHECK(made.Choice(found, kDagger)->leaves_place == kShield);
    CHECK(made.Choice(found, kGreatSword)->bar == ArmoryPlaceBar::kLeftHandTaken);
  }
  SECTION("un anneau passe d'un côté à l'autre") {
    static_cast<void>(made.Set({Held(kRightAccessory, kRing)}));
    const ArmoryPlaceChoices found = made.Choices(kLeftAccessory);
    CHECK(made.Choice(found, kRing)->bar == ArmoryPlaceBar::kNone);
    CHECK(made.Choice(found, kRing)->leaves_place == kRightAccessory);
    CHECK_FALSE(made.Choices(kRightAccessory).choices.front().leaves_place.has_value());
  }
  // Chaque empêchement se dit.
  for (const ArmoryPlaceBar bar : std::array{
           ArmoryPlaceBar::kAlreadyHere, ArmoryPlaceBar::kPending, ArmoryPlaceBar::kTwoHandsHeld,
           ArmoryPlaceBar::kLeftHandTaken, ArmoryPlaceBar::kRental, ArmoryPlaceBar::kEquipSwitch,
           ArmoryPlaceBar::kNotStorable, ArmoryPlaceBar::kArmoryFull,
           ArmoryPlaceBar::kCostumesFull}) {
    CHECK(std::string_view(ro::ui::ArmoryPlaceBarReason(bar)).size() > 0);
  }
  CHECK(std::string_view(ro::ui::ArmoryPlaceBarReason(ArmoryPlaceBar::kNone)).empty());
}

TEST_CASE("Sélecteur d'une place : les objets du sac, à part, jugés comme le dépôt les jugerait",
          "[ui][armory]") {
  HandMade made;
  // Des coiffes hautes du sac, dans le désordre des noms : une libre, une louée,
  // une interdite au storage, une dont le dépôt attend, une portée. Puis une
  // arme à deux mains.
  constexpr std::uint16_t kFirstSlot = 20;
  std::vector<ArmoryPieceView> bag = {
      Piece(0, "Toque", ArmoryFamily::kHead, Bit(kHeadTop), ArmoryPlace::kOnMe),
      Piece(0, "Feutre loué", ArmoryFamily::kHead, Bit(kHeadTop), ArmoryPlace::kOnMe),
      Piece(0, "Heaume lié", ArmoryFamily::kHead, Bit(kHeadTop), ArmoryPlace::kOnMe),
      Piece(0, "Calot en vol", ArmoryFamily::kHead, Bit(kHeadTop), ArmoryPlace::kOnMe),
      Piece(0, "Béret porté", ArmoryFamily::kHead, Bit(kHeadTop), ArmoryPlace::kOnMe),
      Piece(0, "Claymore", ArmoryFamily::kWeapon, Bit(kWeapon), ArmoryPlace::kOnMe),
  };
  for (std::size_t rank = 0; rank < bag.size(); ++rank) {
    bag[rank].bag_item = true;
    bag[rank].bag_slot = static_cast<std::uint16_t>(kFirstSlot + rank);
  }
  bag[1].rented = true;
  bag[2].not_storable = true;
  bag[3].pending = true;
  bag[4].worn = true;
  bag[5].two_handed = true;
  made.view.bag_items = bag;
  made.view.piece_capacity = 1000;
  const auto bag_names = [&](const ArmoryPlaceChoices& found) {
    std::vector<std::string_view> names;
    for (const ro::ui::ArmoryPlaceChoice& choice : found.bag_choices) {
      names.push_back(bag[static_cast<std::size_t>(choice.rank)].name);
    }
    return names;
  };
  const auto bar_of = [&](const ArmoryPlaceChoices& found, std::string_view name) {
    for (const ro::ui::ArmoryPlaceChoice& choice : found.bag_choices) {
      if (bag[static_cast<std::size_t>(choice.rank)].name == name) {
        return std::optional<ArmoryPlaceBar>(choice.bar);
      }
    }
    return std::optional<ArmoryPlaceBar>();
  };

  static_cast<void>(made.Set({Held(kHeadTop, kWornHelm)}));
  const ArmoryPlaceChoices found = made.Choices(kHeadTop);
  // Les pièces d'abord, comme avant ; les objets du sac comptent avec elles.
  CHECK(found.choices.size() == 5);
  CHECK(found.fitting == 10);
  CHECK(bag_names(found) == std::vector<std::string_view>{"Béret porté", "Calot en vol",
                                                          "Feutre loué", "Heaume lié", "Toque"});
  // Le dépôt refuserait : grisé, avec sa raison. Portée, rien ne l'empêche :
  // le serveur l'ôte pour la ranger. La place tenue ne les concerne pas.
  CHECK(bar_of(found, "Toque") == ArmoryPlaceBar::kNone);
  CHECK(bar_of(found, "Béret porté") == ArmoryPlaceBar::kNone);
  CHECK(bar_of(found, "Feutre loué") == ArmoryPlaceBar::kRental);
  CHECK(bar_of(found, "Heaume lié") == ArmoryPlaceBar::kNotStorable);
  CHECK(bar_of(found, "Calot en vol") == ArmoryPlaceBar::kPending);
  // La recherche les filtre aussi.
  CHECK(bag_names(made.Choices(kHeadTop, "toque")) == std::vector<std::string_view>{"Toque"});

  SECTION("l'objet enregistré pour l'échange d'équipement") {
    bag[0].in_equip_switch = true;
    CHECK(bar_of(made.Choices(kHeadTop), "Toque") == ArmoryPlaceBar::kEquipSwitch);
  }
  SECTION("l'étagère pleine refuse le dépôt, par la raison de son étagère") {
    bag[0].shelf_full = true;
    CHECK(bar_of(made.Choices(kHeadTop), "Toque") == ArmoryPlaceBar::kArmoryFull);
    bag[0].costume = true;
    CHECK(bar_of(made.Choices(kHeadTop), "Toque") == ArmoryPlaceBar::kCostumesFull);
  }
  SECTION("une arme à deux mains du sac, la main gauche prise") {
    static_cast<void>(made.Set({Held(kShield, kGuard)}));
    CHECK(bar_of(made.Choices(kWeapon), "Claymore") == ArmoryPlaceBar::kLeftHandTaken);
  }
  SECTION("ce qu'un objet tiré de l'Inventory désigne") {
    made.pieces[1].bag_slot = static_cast<std::uint16_t>(kFirstSlot + bag.size());
    made.view.pieces = made.pieces;
    const ArmoryPieceView* const piece = ro::ui::ArmoryPieceAtBagSlot(
        made.view, static_cast<std::uint16_t>(kFirstSlot + bag.size()));
    REQUIRE(piece != nullptr);
    CHECK(piece->piece_no == kWornHelm);
    const ArmoryPieceView* const item = ro::ui::ArmoryPieceAtBagSlot(made.view, kFirstSlot);
    REQUIRE(item != nullptr);
    CHECK(item->name == "Toque");
    CHECK(ro::ui::ArmoryPieceAtBagSlot(made.view, 0) == nullptr);
  }
}

TEST_CASE("Une place libre se cherche aux étages que le set offre", "[ui][armory]") {
  HandMade made;
  // Vide : toutes ses places sont libres.
  static_cast<void>(made.Set({}));
  CHECK(ro::ui::ArmorySetHasFreePlace(made.state, made.view, made.set));
  // Un set Costume aux quatre places tenues n'en a plus, même si l'étage
  // Général en aurait.
  std::vector<ArmorySetPlaceView> costume;
  for (const std::uint8_t place : std::array<std::uint8_t, 4>{0, 2, 8, 9}) {
    costume.push_back(ArmorySetPlaceView{
        .layer = ArmoryLayer::kCostume, .place = place, .piece_no = kCostumeCap});
  }
  static_cast<void>(made.Set(costume, ArmoryLayer::kCostume));
  CHECK_FALSE(ro::ui::ArmorySetHasFreePlace(made.state, made.view, made.set));
  // Un set Général aux dix places tenues, sauf le bouclier que tient l'arme à
  // deux mains : rien de libre.
  std::vector<ArmorySetPlaceView> general;
  for (std::uint8_t place = 0; place < ro::ui::kArmoryPlaceCount; ++place) {
    if (place != kShield) {
      general.push_back(Held(place, place == kWeapon ? kGreatSword : kPlate));
    }
  }
  static_cast<void>(made.Set(general));
  // L'étage Costume du set Général est vide : il a des places libres.
  CHECK(ro::ui::ArmorySetHasFreePlace(made.state, made.view, made.set));
  for (const std::uint8_t place : std::array<std::uint8_t, 4>{0, 2, 8, 9}) {
    general.push_back(ArmorySetPlaceView{
        .layer = ArmoryLayer::kCostume, .place = place, .piece_no = kCostumeCap});
  }
  static_cast<void>(made.Set(general));
  CHECK_FALSE(ro::ui::ArmorySetHasFreePlace(made.state, made.view, made.set));
}
