#include "items/armory_mannequins.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <optional>

#include "ro/render/actor_wardrobe.h"
#include "ro/sim/equip_location.h"
#include "ro/ui/armory_look_model.h"

#include "items/armory_mannequin_canvas.h"

namespace moonclient {
namespace {

using ro::sim::ArmorySetLayer;

// LES PLACES QUI SE VOIENT, numérotées comme celles d'un set.
constexpr std::uint8_t kLowPlace = 0;
constexpr std::uint8_t kWeaponPlace = 1;
constexpr std::uint8_t kGarmentPlace = 2;
constexpr std::uint8_t kShieldPlace = 5;
constexpr std::uint8_t kTopPlace = 8;
constexpr std::uint8_t kMidPlace = 9;

// LES TROIS ÉTAGES DE COIFFE, du plus haut au plus bas : la place du set, les
// bits d'emplacement de chaque étage du set, et le rang dans
// `ActorLook::headgears`.
struct HeadRow {
  std::uint8_t place = 0;
  std::uint32_t general_bit = 0;
  std::uint32_t costume_bit = 0;
  std::size_t rank = 0;
};
constexpr std::array<HeadRow, 3> kHeadRows = {HeadRow{.place = kTopPlace,
                                                      .general_bit = ro::sim::kEquipHeadTop,
                                                      .costume_bit = ro::sim::kEquipCostumeHeadTop,
                                                      .rank = 2},
                                              HeadRow{.place = kMidPlace,
                                                      .general_bit = ro::sim::kEquipHeadMid,
                                                      .costume_bit = ro::sim::kEquipCostumeHeadMid,
                                                      .rank = 1},
                                              HeadRow{.place = kLowPlace,
                                                      .general_bit = ro::sim::kEquipHeadLow,
                                                      .costume_bit = ro::sim::kEquipCostumeHeadLow,
                                                      .rank = 0}};

// CE QU'UN ÉTAGE DU SET MONTRE à la tête et au dos : les rangs qu'il couvre, et
// l'apparence qu'il y pose — zéro pour un rang qu'une coiffe posée plus haut
// tient aussi.
struct LayerShows {
  std::array<bool, 3> head_covered{};
  std::array<std::uint16_t, 3> headgears{};
  bool robe_covered = false;
  std::uint16_t robe = 0;
};

// La pièce que le set habille à cette place, ou nulle.
[[nodiscard]] const ro::sim::ArmoryPiece* DressedAt(const ro::sim::ArmorySet& set,
                                                    const ro::sim::Armory& armory,
                                                    ArmorySetLayer layer, std::uint8_t place) {
  for (const ro::sim::ArmorySetPlace& held : set.places) {
    if (held.layer != layer || held.place != place) {
      continue;
    }
    const ro::sim::ArmoryPiece* const piece = armory.Find(held.piece_no);
    return piece != nullptr && piece->item.identified ? piece : nullptr;
  }
  return nullptr;
}

[[nodiscard]] LayerShows ShowsOf(const ro::sim::ArmorySet& set, const ro::sim::Armory& armory,
                                 ArmorySetLayer layer) {
  const bool costume = layer == ArmorySetLayer::kCostume;
  LayerShows shows;
  // ⚠ UN COSTUME SANS APPARENCE NE COUVRE RIEN : il ne porte qu'un effet.
  const auto shows_something = [costume](const ro::sim::ArmoryPiece& piece) {
    return !costume || piece.item.view_id != 0;
  };
  for (const HeadRow& row : kHeadRows) {
    const ro::sim::ArmoryPiece* const piece = DressedAt(set, armory, layer, row.place);
    if (piece == nullptr || !shows_something(*piece)) {
      continue;
    }
    // Les rangs que la coiffe tient : le sien, et ceux que ses bits disent.
    std::optional<std::size_t> highest;
    std::array<bool, 3> holds{};
    for (const HeadRow& other : kHeadRows) {
      const std::uint32_t bit = costume ? other.costume_bit : other.general_bit;
      if (other.place == row.place || (piece->item.wearable_at & bit) != 0) {
        holds[other.rank] = true;
        if (!highest.has_value()) {
          highest = other.rank;
        }
      }
    }
    // Une coiffe dont le plus haut rang est déjà pris ne se montre pas.
    if (shows.head_covered[*highest]) {
      continue;
    }
    for (std::size_t rank = 0; rank < holds.size(); ++rank) {
      if (holds[rank] && !shows.head_covered[rank]) {
        shows.head_covered[rank] = true;
        shows.headgears[rank] = rank == *highest ? piece->item.view_id : std::uint16_t{0};
      }
    }
  }
  if (const ro::sim::ArmoryPiece* const garment = DressedAt(set, armory, layer, kGarmentPlace);
      garment != nullptr && shows_something(*garment)) {
    shows.robe_covered = true;
    shows.robe = garment->item.view_id;
  }
  return shows;
}

}  // namespace

std::uint32_t ArmoryMannequinLoopMs(std::span<const ro::render::AlternateClock> clocks) noexcept {
  std::uint64_t loop_ms = 1;
  std::uint64_t longest_ms = 0;
  for (const ro::render::AlternateClock& clock : clocks) {
    const float cycle_ms = clock.cycle_ms();
    if (!(cycle_ms >= 1.0F)) {
      continue;
    }
    if (cycle_ms > static_cast<float>(kLongestArmoryMannequinLoopMs)) {
      return 0;
    }
    const auto whole_ms = static_cast<std::uint64_t>(std::lround(cycle_ms));
    longest_ms = std::max(longest_ms, whole_ms);
    // Tant que le tour tient sous la borne, le produit tient sur 64 bits.
    if (loop_ms <= kLongestArmoryMannequinLoopMs) {
      loop_ms = std::lcm(loop_ms, whole_ms);
    }
  }
  if (longest_ms == 0) {
    return 0;
  }
  if (loop_ms > kLongestArmoryMannequinLoopMs) {
    loop_ms = kLongestArmoryMannequinLoopMs / longest_ms * longest_ms;
  }
  return static_cast<std::uint32_t>(loop_ms);
}

ro::render::ActorLook ArmoryMannequinLook(const ro::sim::ArmorySet& set,
                                          const ro::sim::Armory& armory,
                                          ro::render::ActorLook body) {
  const LayerShows general = ShowsOf(set, armory, ArmorySetLayer::kGeneral);
  const LayerShows costume = ShowsOf(set, armory, ArmorySetLayer::kCostume);
  for (std::size_t rank = 0; rank < body.headgears.size(); ++rank) {
    if (costume.head_covered[rank]) {
      body.headgears[rank] = costume.headgears[rank];
    } else if (general.head_covered[rank]) {
      body.headgears[rank] = general.headgears[rank];
    }
  }
  if (costume.robe_covered) {
    body.robe = costume.robe;
  } else if (general.robe_covered) {
    body.robe = general.robe;
  }
  // CE QUE LES MAINS TIENNENT se dit par l'identifiant d'objet : c'est la table
  // des objets qui en donne la classe et le sprite.
  if (const ro::sim::ArmoryPiece* const weapon =
          DressedAt(set, armory, ArmorySetLayer::kGeneral, kWeaponPlace)) {
    body.weapon = weapon->item.item_id;
  }
  if (const ro::sim::ArmoryPiece* const shield =
          DressedAt(set, armory, ArmorySetLayer::kGeneral, kShieldPlace)) {
    body.shield = shield->item.item_id;
  }
  return body;
}

ArmoryWornEffects ArmorySetEffects(const ro::sim::ArmorySet& set, const ro::sim::Armory& armory,
                                   const ro::sim::HatEffectItems* hat_effects) {
  ArmoryWornEffects worn;
  if (hat_effects == nullptr) {
    return worn;
  }
  for (const ro::sim::ArmorySetPlace& held : set.places) {
    const ro::sim::ArmoryPiece* const piece = armory.Find(held.piece_no);
    if (piece == nullptr || !piece->item.identified) {
      continue;
    }
    const std::int16_t ordinal = hat_effects->OrdinalOf(piece->item.item_id);
    if (ordinal > 0) {
      worn.Add(static_cast<ro::sim::HatEffectId>(ordinal));
    }
  }
  return worn;
}

void ComposeArmorySetEffects(const ro::sim::Armory& armory, const ArmoryMannequins& mannequins,
                             const ro::sim::HatEffectItems* hat_effects,
                             std::span<const std::uint16_t> drawn, ArmorySetEffectsDrawn& into) {
  into.drawn.clear();
  into.with_effects.clear();
  for (const std::uint16_t set_no : drawn) {
    const ro::sim::ArmorySet* const set = armory.FindSet(set_no);
    if (set == nullptr || std::ranges::binary_search(into.with_effects, set_no)) {
      continue;
    }
    const ArmoryWornEffects effects = ArmorySetEffects(*set, armory, hat_effects);
    if (effects.empty()) {
      continue;
    }
    into.with_effects.insert(std::ranges::upper_bound(into.with_effects, set_no), set_no);
    // L'effet se pose sur le cadrage du mannequin, une fois peint.
    const ro::render::VignetteFraming framing = mannequins.FramingOf(set_no);
    if (!framing.usable()) {
      continue;
    }
    into.drawn.push_back(
        ArmoryLookEffects::Drawn{.key = set_no,
                                 .pose = {.effects = effects,
                                          .framing = framing,
                                          .direction = kArmoryMannequinFacing,
                                          .margin_boxes = ro::ui::kArmoryLookEffectMarginBoxes}});
  }
}

bool SameArmoryMannequinLook(const ro::render::ActorLook& left,
                             const ro::render::ActorLook& right) noexcept {
  const ro::render::ActorLookOrder before;
  return !before(left, right) && !before(right, left);
}

ro::ui::SkinImage AnimateArmoryCanvas(ArmoryMannequinCanvas& canvas, std::uint32_t now_ms,
                                      std::uint32_t rank) {
  const std::uint32_t loop_ms = canvas.loop_ms();
  if (!canvas.animated() || loop_ms == 0) {
    return {};
  }
  const std::uint64_t shifted_ms =
      std::uint64_t{now_ms} + std::uint64_t{rank} * kArmoryAnimationPhaseMsPerRank;
  const auto phase_ms = static_cast<std::uint32_t>(shifted_ms % loop_ms);
  return canvas.Animate(static_cast<float>(phase_ms));
}

void ArmoryMannequins::Refresh(const ro::sim::Armory& armory, const ro::render::ActorLook* body,
                               std::span<const std::uint16_t> drawn, std::uint32_t now_ms) {
  animated_ = 0;
  if (body == nullptr) {
    Release();
    return;
  }
  // UN SET DISPARU LIBÈRE SA TOILE.
  std::erase_if(shelves_,
                [&armory](const Shelf& shelf) { return armory.FindSet(shelf.set_no) == nullptr; });
  ++frame_;
  for (const std::uint16_t set_no : drawn) {
    if (Shelf* const shelf = Find(set_no); shelf != nullptr) {
      shelf->seen_frame = frame_;
    }
  }
  // L'IMAGE DE CET INSTANT pour les mannequins animés posés, à tour de rôle
  // et dans la limite de l'image.
  const std::size_t count = shelves_.size();
  std::size_t step = 0;
  for (; step < count && animated_ < kArmoryAnimatedRepaintsPerFrame; ++step) {
    Shelf& shelf = shelves_[(animation_turn_ + step) % count];
    if (shelf.seen_frame != frame_ || shelf.canvas == nullptr) {
      continue;
    }
    const ro::ui::SkinImage image = AnimateArmoryCanvas(*shelf.canvas, now_ms, shelf.set_no);
    if (!image.usable()) {
      continue;
    }
    if (image.id != shelf.image.id) {
      ++animated_;
    }
    shelf.image = image;
  }
  animation_turn_ = count == 0 ? 0 : (animation_turn_ + step) % count;
  std::size_t budget = kPaintsPerFrame;
  for (const std::uint16_t set_no : drawn) {
    if (budget == 0) {
      break;
    }
    const ro::sim::ArmorySet* const set = armory.FindSet(set_no);
    if (set == nullptr) {
      continue;
    }
    const ro::render::ActorLook look = ArmoryMannequinLook(*set, armory, *body);
    if (const Shelf* const shelf = Find(set_no);
        shelf != nullptr && SameArmoryMannequinLook(shelf->look, look)) {
      continue;
    }
    Paint(set_no, look);
    --budget;
  }
}

ro::ui::SkinImage ArmoryMannequins::ImageOf(std::uint16_t set_no) const noexcept {
  const auto at = std::ranges::lower_bound(shelves_, set_no, {}, &Shelf::set_no);
  return at != shelves_.end() && at->set_no == set_no ? at->image : ro::ui::SkinImage{};
}

ro::render::VignetteFraming ArmoryMannequins::FramingOf(std::uint16_t set_no) const noexcept {
  const auto at = std::ranges::lower_bound(shelves_, set_no, {}, &Shelf::set_no);
  return at != shelves_.end() && at->set_no == set_no && at->canvas != nullptr
             ? at->canvas->framing()
             : ro::render::VignetteFraming{};
}

ArmoryMannequins::Shelf* ArmoryMannequins::Find(std::uint16_t set_no) noexcept {
  const auto at = std::ranges::lower_bound(shelves_, set_no, {}, &Shelf::set_no);
  return at != shelves_.end() && at->set_no == set_no ? &*at : nullptr;
}

void ArmoryMannequins::Paint(std::uint16_t set_no, const ro::render::ActorLook& look) {
  Shelf* shelf = Find(set_no);
  if (shelf == nullptr) {
    const auto at = std::ranges::lower_bound(shelves_, set_no, {}, &Shelf::set_no);
    shelf = &*shelves_.insert(at, Shelf{.set_no = set_no});
    shelf->canvas = make_ ? make_() : nullptr;
  }
  shelf->look = look;
  shelf->image = shelf->canvas != nullptr ? shelf->canvas->Paint(look) : ro::ui::SkinImage{};
  ++paints_;
}

}  // namespace moonclient
