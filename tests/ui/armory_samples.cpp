#include "armory_samples.h"

#include <array>
#include <cstddef>
#include <string>

namespace ro::test_support {
namespace {

using ro::ui::ArmoryFamily;
using ro::ui::ArmoryPlace;

// Un nom de base par famille, dans l'ordre de `ArmoryFamily`.
constexpr std::array<std::string_view, ro::ui::kArmoryFamilyCount> kFamilyNames = {
    "Helm", "Blade", "Coat", "Buckler", "Muffler", "Boots", "Ring", "Costume Wings"};
constexpr std::array<std::string_view, 3> kCards = {"Poring Card", "Fabre Card", "Raydric Card"};
constexpr std::array<std::string_view, 4> kOptions = {"MATK +3%", "ATK +2%", "Max HP +500",
                                                      kSampleRareOption};

// Les cadences de la fabrique, telles que l'en-tête les dit.
constexpr std::size_t kOnMeEvery = 10;
constexpr std::size_t kWornEvery = 20;
constexpr std::size_t kElsewhereEvery = 13;
constexpr std::size_t kFirstSetEvery = 7;
constexpr std::size_t kSecondSetEvery = 11;
constexpr std::size_t kOptionEvery = 5;
constexpr std::size_t kRefineEvery = 3;
constexpr std::size_t kRareCardEvery = 17;
constexpr std::size_t kCardCycle = 4;
constexpr std::size_t kFreeSlotCycle = 3;
constexpr std::size_t kSetCount = 12;

}  // namespace

ArmorySample::ArmorySample(int piece_count) {
  for (std::size_t set_rank = 0; set_rank < kSetCount; ++set_rank) {
    set_names.push_back(set_rank == 0 ? std::string(kSampleFirstSet)
                                      : "Set " + std::to_string(set_rank + 1));
  }
  const auto count = static_cast<std::size_t>(piece_count);
  owned.resize(count);
  for (std::size_t rank = 0; rank < count; ++rank) {
    ArmorySamplePiece& piece = owned[rank];
    const std::size_t family = rank % ro::ui::kArmoryFamilyCount;
    piece.name = (rank % kRefineEvery == 0 ? "+7 " : "") + std::string(kFamilyNames[family]) + " " +
                 std::to_string(rank + 1);
    for (std::size_t card = 0; card < rank % kCardCycle; ++card) {
      piece.cards.emplace_back(kCards[card]);
    }
    if (rank % kRareCardEvery == 0) {
      piece.cards.emplace_back(kSampleRareCard);
    }
    if (rank % kOptionEvery == 0) {
      piece.options.emplace_back(kOptions[(rank / kOptionEvery) % kOptions.size()]);
    }
    if (rank % kFirstSetEvery == 0) {
      piece.set_nos.push_back(1);
    }
    if (rank % kSecondSetEvery == 0) {
      piece.set_nos.push_back(2);
    }
    if (rank % kElsewhereEvery == 0 && rank % kOnMeEvery != 0) {
      piece.holder = kSampleHolder;
    }
  }
  pieces.resize(count);
  for (std::size_t rank = 0; rank < count; ++rank) {
    ro::ui::ArmoryPieceView& shown = pieces[rank];
    shown.piece_no = static_cast<std::uint32_t>(rank + 1);
    shown.item_id = static_cast<std::uint32_t>(rank + 1);
    shown.family = static_cast<ArmoryFamily>(rank % ro::ui::kArmoryFamilyCount);
    shown.free_card_slots = static_cast<int>(rank % kFreeSlotCycle);
    shown.wearable_here = rank % 2 == 0;
    if (rank % kOnMeEvery == 0) {
      shown.place = ArmoryPlace::kOnMe;
      shown.worn = rank % kWornEvery == 0;
    } else if (!owned[rank].holder.empty()) {
      shown.place = ArmoryPlace::kElsewhere;
    }
  }
  view.revision = 1;
  view.piece_capacity = kSamplePieceCapacity;
  view.set_capacity = kSampleSetCapacity;
  view.character_name = kSampleCharacter;
  view.unworn_count = kSampleUnwornCount;
  Rebind();
}

void ArmorySample::Remove(std::size_t rank) {
  owned.erase(owned.begin() + static_cast<std::ptrdiff_t>(rank));
  pieces.erase(pieces.begin() + static_cast<std::ptrdiff_t>(rank));
  ++view.revision;
  Rebind();
}

void ArmorySample::Rebind() {
  sets.clear();
  for (std::size_t set_rank = 0; set_rank < set_names.size(); ++set_rank) {
    sets.push_back(
        {.set_no = static_cast<std::uint16_t>(set_rank + 1), .name = set_names[set_rank]});
  }
  for (std::size_t rank = 0; rank < owned.size(); ++rank) {
    ArmorySamplePiece& piece = owned[rank];
    piece.card_views.assign(piece.cards.begin(), piece.cards.end());
    piece.option_views.assign(piece.options.begin(), piece.options.end());
    ro::ui::ArmoryPieceView& shown = pieces[rank];
    shown.name = piece.name;
    shown.cards = piece.card_views;
    shown.options = piece.option_views;
    shown.set_nos = piece.set_nos;
    shown.holder = piece.holder;
  }
  view.pieces = pieces;
  view.sets = sets;
}

}  // namespace ro::test_support
