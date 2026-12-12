#include "ro/render/actor_layers.h"

#include <algorithm>
#include <array>
#include <limits>
#include <optional>

namespace ro::render {
namespace {

// Ordre d'émission de face, puis de dos. Seule la place du bouclier diffère ;
// la cape suit le corps.
constexpr std::array<ActorPart, kActorPartCount> kFrontEmission = {
    ActorPart::kBody,        ActorPart::kGarment,        ActorPart::kHead,
    ActorPart::kHeadgearLow, ActorPart::kHeadgearMiddle, ActorPart::kHeadgearTop,
    ActorPart::kWeapon,      ActorPart::kWeaponTrail,    ActorPart::kShield};

constexpr std::array<ActorPart, kActorPartCount> kBackEmission = {
    ActorPart::kShield,      ActorPart::kBody,        ActorPart::kGarment,
    ActorPart::kHead,        ActorPart::kHeadgearLow, ActorPart::kHeadgearMiddle,
    ActorPart::kHeadgearTop, ActorPart::kWeapon,      ActorPart::kWeaponTrail};

// Les directions 2 à 5 montrent le dos.
constexpr std::size_t kFirstBackDirection = 2;
constexpr std::size_t kLastBackDirection = 5;

// La clé de la cape mise derrière : avant toute clé de séquence, dont la
// première vaut un.
constexpr int kGarmentBehindKey = 0;

// DE FACE, CE QUE LES MAINS TIENNENT PASSE DEVANT TOUTE PRIORITÉ : l'arme, puis
// la seconde arme d'un ambidextre, puis le bouclier.
constexpr int kFrontShieldKey = std::numeric_limits<int>::max();
constexpr int kFrontOffHandKey = kFrontShieldKey - 1;
constexpr int kFrontWeaponKey = kFrontShieldKey - 2;

// La priorité d'une coiffe que rien ne range : celle de son emplacement.
std::optional<int> SlotPriority(ActorPart part) {
  switch (part) {
    case ActorPart::kHeadgearLow:
      return kDefaultLowPriority;
    case ActorPart::kHeadgearMiddle:
      return kDefaultMiddlePriority;
    case ActorPart::kHeadgearTop:
      return kDefaultTopPriority;
    default:
      return std::nullopt;
  }
}

// La clé de ce que les mains tiennent, vu de face, ou nullopt. La traînée ne
// monte que lorsqu'elle porte la seconde arme d'un ambidextre.
std::optional<int> FrontHeldKey(ActorPart part, bool off_hand_weapon) {
  switch (part) {
    case ActorPart::kWeapon:
      return kFrontWeaponKey;
    case ActorPart::kWeaponTrail:
      return off_hand_weapon ? std::optional<int>(kFrontOffHandKey) : std::nullopt;
    case ActorPart::kShield:
      return kFrontShieldKey;
    default:
      return std::nullopt;
  }
}

// Les calques du .imf, et le rang que le jeu tire en premier.
constexpr std::size_t kImfBodyLayer = 0;
constexpr std::size_t kImfHeadLayer = 1;
constexpr std::int32_t kDrawnFirstPriority = 1;

}  // namespace

bool IsBackView(std::size_t direction) noexcept {
  const std::size_t group = direction % kDirectionCount;
  return group >= kFirstBackDirection && group <= kLastBackDirection;
}

bool GarmentPlacement::DrawsBehind(std::size_t action_index, std::size_t frame_index) const {
  const auto found = behind_frames.find(action_index);
  return found != behind_frames.end() &&
         std::ranges::find(found->second, frame_index) != found->second.end();
}

bool HeadDrawsBehind(const formats::Imf& imf, std::size_t action_index, std::size_t frame_index) {
  const std::optional<formats::ImfFrame> body = imf.Frame(kImfBodyLayer, action_index, frame_index);
  const std::optional<formats::ImfFrame> head = imf.Frame(kImfHeadLayer, action_index, frame_index);
  // Le premier calque de rang un est celui que le jeu tire d'abord.
  return body.has_value() && head.has_value() && body->priority != kDrawnFirstPriority &&
         head->priority == kDrawnFirstPriority;
}

std::vector<ActorPart> PartDrawOrder(std::span<const ActorPart> present, std::size_t direction,
                                     bool garment_behind, bool off_hand_weapon,
                                     std::span<const std::optional<LayerPriority>> priorities,
                                     bool head_behind) {
  const bool back = IsBackView(direction);
  std::array<ActorPart, kActorPartCount> emission = back ? kBackEmission : kFrontEmission;
  if (head_behind) {
    // La tête passe avant le corps ; la cape le suit toujours.
    const auto head = std::ranges::find(emission, ActorPart::kHead);
    std::ranges::rotate(std::ranges::find(emission, ActorPart::kBody), head, head + 1);
  }

  // Chaque partie présente reçoit sa clé : sa priorité si elle en a une, son
  // rang d'émission sinon.
  struct Keyed {
    ActorPart part;
    int key;
  };
  std::vector<Keyed> keyed;
  keyed.reserve(present.size());

  int sequence = 0;
  for (const ActorPart part : emission) {
    const auto found = std::ranges::find(present, part);
    if (found == present.end()) {
      continue;
    }
    // Mise derrière, la cape précède tout ce qui n'est pas plus bas encore :
    // le jeu la dessine dans une passe à part, avant l'acteur entier.
    if (garment_behind && part == ActorPart::kGarment) {
      keyed.push_back(Keyed{part, kGarmentBehindKey});
      continue;
    }
    const auto index = static_cast<std::size_t>(found - present.begin());
    std::optional<int> key = back ? std::nullopt : FrontHeldKey(part, off_hand_weapon);
    if (!key.has_value() && index < priorities.size() && priorities[index].has_value()) {
      key = priorities[index]->For(direction);
    }
    if (!key.has_value()) {
      key = SlotPriority(part);
    }
    if (key == kUndrawnPriority) {
      continue;
    }
    keyed.push_back(Keyed{part, key.has_value() ? *key : ++sequence});
  }

  std::ranges::stable_sort(
      keyed, [](const Keyed& left, const Keyed& right) { return left.key < right.key; });

  std::vector<ActorPart> order;
  order.reserve(keyed.size());
  for (const Keyed& entry : keyed) {
    order.push_back(entry.part);
  }
  return order;
}

}  // namespace ro::render
