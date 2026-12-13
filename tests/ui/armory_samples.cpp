#include "armory_samples.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

namespace ro::test_support {
namespace {

using ro::ui::ArmoryFamily;
using ro::ui::ArmoryLayer;
using ro::ui::ArmoryPlace;
using ro::ui::ArmorySetPlaceView;

// LES PLACES D'UN SET QUE TIENT LA PIÈCE TYPE DE CHAQUE FAMILLE, un bit au rang
// de chaque place, dans l'ordre de `ArmoryFamily` : une coiffe sur les trois
// étages de tête, une arme d'une main aux deux mains, un anneau aux deux
// accessoires, des ailes costume aux trois coiffes et à la cape.
constexpr std::uint16_t Bit(unsigned place) { return static_cast<std::uint16_t>(1U << place); }
constexpr std::array<std::uint16_t, ro::ui::kArmoryFamilyCount> kGeneralPlaces = {
    static_cast<std::uint16_t>(Bit(0) | Bit(8) | Bit(9)),
    static_cast<std::uint16_t>(Bit(1) | Bit(5)),
    Bit(4),
    Bit(5),
    Bit(2),
    Bit(6),
    static_cast<std::uint16_t>(Bit(3) | Bit(7)),
    0};
constexpr std::uint16_t kCostumeWings =
    static_cast<std::uint16_t>(Bit(0) | Bit(2) | Bit(8) | Bit(9));

// Un nom de base par famille, dans l'ordre de `ArmoryFamily`.
constexpr std::array<std::string_view, ro::ui::kArmoryFamilyCount> kFamilyNames = {
    "Helm", "Blade", "Coat", "Buckler", "Muffler", "Boots", "Ring", "Costume Wings"};
constexpr std::array<std::string_view, 3> kCards = {"Poring Card", "Fabre Card", "Raydric Card"};
constexpr std::array<std::string_view, 2> kEnchants = {"Expert Archer4", "INT+2"};
constexpr std::array<std::string_view, 4> kOptions = {"MATK +3%", "ATK +2%", "Max HP +500",
                                                      kSampleRareOption};

// La famille de chaque place générale, par rang de place.
constexpr std::array<ArmoryFamily, ro::ui::kArmoryPlaceCount> kPlaceFamilies = {
    ArmoryFamily::kHead,  ArmoryFamily::kWeapon, ArmoryFamily::kGarment, ArmoryFamily::kAccessory,
    ArmoryFamily::kArmor, ArmoryFamily::kShield, ArmoryFamily::kShoes,   ArmoryFamily::kAccessory,
    ArmoryFamily::kHead,  ArmoryFamily::kHead};
// Les places d'un set Costume.
constexpr std::array<std::uint8_t, 4> kCostumePlaces = {8, 0, 9, 2};
// La coiffe du milieu, laissée libre un set sur trois.
constexpr std::uint8_t kMiddleHeadPlace = 9;

// Les cadences de la fabrique, telles que l'en-tête les dit.
constexpr std::size_t kOnMeEvery = 10;
constexpr std::size_t kWornEvery = 20;
constexpr std::size_t kElsewhereEvery = 13;
constexpr std::size_t kOptionEvery = 5;
constexpr std::size_t kEnchantEvery = 4;
constexpr std::size_t kRefineEvery = 3;
constexpr std::size_t kRareCardEvery = 17;
constexpr std::size_t kCardCycle = 4;
constexpr std::size_t kFreeSlotCycle = 3;
constexpr std::size_t kTwoHandedCycle = 16;
constexpr std::size_t kTwoHandedRank = 1;
constexpr std::size_t kCostumeSetEvery = 5;
constexpr std::size_t kOtherJobEvery = 4;
constexpr std::size_t kFreeMiddleEvery = 3;

// La place prend, dans sa famille, la pièce de rang `set_rank + taken` ; une
// pièce déjà prise dans ce set la laisse libre.
[[nodiscard]] ArmorySetPlaceView PlaceFor(
    ArmoryLayer layer, std::uint8_t place, ArmoryFamily family, std::size_t set_rank,
    const std::array<std::vector<std::size_t>, ro::ui::kArmoryFamilyCount>& by_family,
    std::array<std::size_t, ro::ui::kArmoryFamilyCount>& taken, std::vector<std::uint32_t>& used) {
  ArmorySetPlaceView shown{.layer = layer, .place = place};
  const auto& candidates = by_family[static_cast<std::size_t>(family)];
  const std::size_t offset = taken[static_cast<std::size_t>(family)]++;
  if (candidates.empty()) {
    return shown;
  }
  const auto piece_no =
      static_cast<std::uint32_t>(candidates[(set_rank + offset) % candidates.size()] + 1);
  if (std::ranges::find(used, piece_no) == used.end()) {
    used.push_back(piece_no);
    shown.piece_no = piece_no;
  }
  return shown;
}

}  // namespace

ArmorySample::ArmorySample(int piece_count, int set_count) {
  const auto count = static_cast<std::size_t>(piece_count);
  owned.resize(count);
  pieces.resize(count);
  std::array<std::vector<std::size_t>, ro::ui::kArmoryFamilyCount> by_family;
  for (std::size_t rank = 0; rank < count; ++rank) {
    ArmorySamplePiece& piece = owned[rank];
    const std::size_t family = rank % ro::ui::kArmoryFamilyCount;
    by_family[family].push_back(rank);
    piece.name = (rank % kRefineEvery == 0 ? "+7 " : "") + std::string(kFamilyNames[family]) + " " +
                 std::to_string(rank + 1);
    for (std::size_t card = 0; card < rank % kCardCycle; ++card) {
      piece.cards.emplace_back(kCards[card]);
    }
    if (rank % kRareCardEvery == 0) {
      piece.cards.emplace_back(kSampleRareCard);
    }
    if (rank % kEnchantEvery == 1) {
      piece.enchants.assign(kEnchants.begin(), kEnchants.end());
    }
    if (rank % kOptionEvery == 0) {
      piece.options.emplace_back(kOptions[(rank / kOptionEvery) % kOptions.size()]);
    }
    if (rank % kElsewhereEvery == 0 && rank % kOnMeEvery != 0) {
      piece.holder = kSampleHolder;
    }
    ro::ui::ArmoryPieceView& shown = pieces[rank];
    shown.piece_no = static_cast<std::uint32_t>(rank + 1);
    shown.item_id = static_cast<std::uint32_t>(rank + 1);
    shown.family = static_cast<ArmoryFamily>(family);
    shown.free_card_slots = static_cast<int>(rank % kFreeSlotCycle);
    shown.wearable_here = rank % 2 == 0;
    shown.two_handed =
        shown.family == ArmoryFamily::kWeapon && rank % kTwoHandedCycle == kTwoHandedRank;
    shown.general_places = kGeneralPlaces[family];
    if (shown.two_handed) {
      shown.general_places = Bit(1);
    }
    shown.costume_places = shown.family == ArmoryFamily::kCostume ? kCostumeWings : 0;
    if (rank % kOnMeEvery == 0) {
      shown.place = ArmoryPlace::kOnMe;
      shown.worn = rank % kWornEvery == 0;
    } else if (!piece.holder.empty()) {
      shown.place = ArmoryPlace::kElsewhere;
    }
  }

  const auto total_sets = static_cast<std::size_t>(set_count);
  owned_sets.resize(total_sets);
  sets.resize(total_sets);
  for (std::size_t set_rank = 0; set_rank < total_sets; ++set_rank) {
    ArmorySampleSet& set = owned_sets[set_rank];
    ro::ui::ArmorySetView& shown = sets[set_rank];
    set.name = set_rank == 0 ? std::string(kSampleFirstSet) : "Set " + std::to_string(set_rank + 1);
    const bool other_job = set_rank % kOtherJobEvery == kOtherJobEvery - 1;
    set.job = other_job ? kSampleOtherJob : kSampleJob;
    shown.set_no = static_cast<std::uint16_t>(set_rank + 1);
    shown.order = static_cast<std::uint16_t>(total_sets - set_rank);
    shown.wearable_here = !other_job;
    std::array<std::size_t, ro::ui::kArmoryFamilyCount> taken{};
    std::vector<std::uint32_t> used;
    if (set_rank % kCostumeSetEvery == kCostumeSetEvery - 1) {
      shown.kind = ArmoryLayer::kCostume;
      for (const std::uint8_t place : kCostumePlaces) {
        set.places.push_back(PlaceFor(ArmoryLayer::kCostume, place, ArmoryFamily::kCostume,
                                      set_rank, by_family, taken, used));
      }
      continue;
    }
    for (std::uint8_t place = 0; place < ro::ui::kArmoryPlaceCount; ++place) {
      ArmorySetPlaceView declared = PlaceFor(ArmoryLayer::kGeneral, place, kPlaceFamilies[place],
                                             set_rank, by_family, taken, used);
      if (place == kMiddleHeadPlace && set_rank % kFreeMiddleEvery == 0) {
        declared.piece_no.reset();
      }
      set.places.push_back(declared);
    }
    // Une arme à deux mains tient la place du bouclier : elle reste vide.
    const auto& weapon = set.places[ro::ui::kArmoryWeaponPlace];
    if (weapon.piece_no.has_value() && pieces[*weapon.piece_no - 1].two_handed) {
      set.places[ro::ui::kArmoryShieldPlace].piece_no.reset();
    }
  }
  for (std::size_t set_rank = 0; set_rank < total_sets; ++set_rank) {
    for (const ArmorySetPlaceView& place : owned_sets[set_rank].places) {
      if (place.piece_no.has_value()) {
        owned[*place.piece_no - 1].set_nos.push_back(static_cast<std::uint16_t>(set_rank + 1));
      }
    }
  }
  view.revision = 1;
  view.piece_capacity = kSamplePieceCapacity;
  view.set_capacity = kSampleSetCapacity;
  view.character_name = kSampleCharacter;
  view.unworn_count = kSampleUnwornCount;
  Rebind();
}

ro::ui::ArmoryPieceView* ArmorySample::Piece(std::uint32_t piece_no) {
  const auto found = std::ranges::find(pieces, piece_no, &ro::ui::ArmoryPieceView::piece_no);
  return found == pieces.end() ? nullptr : &*found;
}

void ArmorySample::Remove(std::size_t rank) {
  const std::uint32_t piece_no = pieces[rank].piece_no;
  owned.erase(owned.begin() + static_cast<std::ptrdiff_t>(rank));
  pieces.erase(pieces.begin() + static_cast<std::ptrdiff_t>(rank));
  for (ArmorySampleSet& set : owned_sets) {
    for (ArmorySetPlaceView& place : set.places) {
      if (place.piece_no == piece_no) {
        place.piece_no.reset();
      }
    }
  }
  ++view.revision;
  Rebind();
}

void ArmorySample::Wear(std::uint16_t set_no) {
  for (const ArmorySetPlaceView& place : owned_sets.at(set_no - 1U).places) {
    if (!place.piece_no.has_value()) {
      continue;
    }
    if (ro::ui::ArmoryPieceView* piece = Piece(*place.piece_no); piece != nullptr) {
      piece->place = ArmoryPlace::kOnMe;
      piece->worn = true;
      owned[static_cast<std::size_t>(piece - pieces.data())].holder.clear();
    }
  }
  ++view.revision;
  Rebind();
}

void ArmorySample::Rebind() {
  for (std::size_t set_rank = 0; set_rank < owned_sets.size(); ++set_rank) {
    sets[set_rank].name = owned_sets[set_rank].name;
    sets[set_rank].job = owned_sets[set_rank].job;
    sets[set_rank].places = owned_sets[set_rank].places;
  }
  for (std::size_t rank = 0; rank < owned.size(); ++rank) {
    ArmorySamplePiece& piece = owned[rank];
    piece.card_views.assign(piece.cards.begin(), piece.cards.end());
    piece.enchant_views.assign(piece.enchants.begin(), piece.enchants.end());
    piece.option_views.assign(piece.options.begin(), piece.options.end());
    ro::ui::ArmoryPieceView& shown = pieces[rank];
    shown.name = piece.name;
    shown.cards = piece.card_views;
    shown.enchants = piece.enchant_views;
    shown.options = piece.option_views;
    shown.set_nos = piece.set_nos;
    shown.holder = piece.holder;
  }
  view.pieces = pieces;
  view.sets = sets;
}

}  // namespace ro::test_support
