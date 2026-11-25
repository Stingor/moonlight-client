#include "survivors/arena_card_cues.h"

#include <algorithm>
#include <optional>

#include "ro/sim/survivors_content.h"

#include "survivors/survivors_gems.h"

namespace moonclient {

namespace {

// La colonne d'un butin ordinaire qui luit, ou rien.
[[nodiscard]] std::optional<std::uint16_t> CommonPillarOf(ro::sim::PickupKind kind) noexcept {
  switch (kind) {
    case ro::sim::PickupKind::kMeat:
      return kHealGlowPillar;
    case ro::sim::PickupKind::kBerry:
      return kBerryGlowPillar;
    case ro::sim::PickupKind::kHaste:
      return kHasteGlowPillar;
    case ro::sim::PickupKind::kMagnetAll:
      return kGemsGlowPillar;
    case ro::sim::PickupKind::kChest:
    case ro::sim::PickupKind::kDeadBranch:
    case ro::sim::PickupKind::kCard:
    case ro::sim::PickupKind::kGold:
    case ro::sim::PickupKind::kManual:
    case ro::sim::PickupKind::kHolyWater:
      return std::nullopt;
  }
  return std::nullopt;
}

}  // namespace

std::uint32_t ArenaGemGlowIds::IdAt(ro::sim::FieldPoint at) {
  const auto found = std::ranges::find(known_, at, &Known::at);
  if (found != known_.end()) {
    found->asked = true;
    return found->actor_id;
  }
  known_.push_back(Known{.at = at, .actor_id = next_actor_id_++, .asked = true});
  return known_.back().actor_id;
}

void ArenaGemGlowIds::Settle() {
  std::erase_if(known_, [](const Known& known) { return !known.asked; });
  for (Known& known : known_) known.asked = false;
}

void PlanArenaRareGlows(std::span<const ro::sim::SurvivorsPickup> pickups,
                        std::span<const ro::sim::SurvivorsGem> gems, ArenaEffectSwitches switches,
                        ArenaGemGlowIds& gem_ids, std::vector<ArenaRareGlow>& out) {
  out.clear();
  if (!switches.shown || !switches.pillars) return;
  for (const ro::sim::SurvivorsPickup& pickup : pickups) {
    if (out.size() >= kMostArenaRareGlows) break;
    if (pickup.kind == ro::sim::PickupKind::kCard) {
      out.push_back(ArenaRareGlow{.actor_id = pickup.serial, .at = pickup.position});
    } else if (pickup.kind == ro::sim::PickupKind::kChest) {
      out.push_back(
          ArenaRareGlow{.actor_id = kFirstChestGlowActorId + pickup.serial, .at = pickup.position});
    }
  }
  for (const ro::sim::SurvivorsPickup& pickup : pickups) {
    if (out.size() >= kMostArenaRareGlows) break;
    if (const std::optional<std::uint16_t> pillar = CommonPillarOf(pickup.kind)) {
      out.push_back(ArenaRareGlow{.actor_id = kFirstChestGlowActorId + pickup.serial,
                                  .at = pickup.position,
                                  .pillar_effect_id = *pillar});
    }
  }
  for (const ro::sim::SurvivorsGem& gem : gems) {
    if (out.size() >= kMostArenaRareGlows) break;
    if (gem.exp < kEmperiumFromExp || gem.pull_units != 0) continue;
    const std::uint32_t actor_id = gem_ids.IdAt(gem.position);
    if (std::ranges::find(out, actor_id, &ArenaRareGlow::actor_id) != out.end()) continue;
    out.push_back(ArenaRareGlow{
        .actor_id = actor_id, .at = gem.position, .pillar_effect_id = kGemsGlowPillar});
  }
  gem_ids.Settle();
}

ArenaCardSounds CardSoundsOf(const ro::sim::SurvivorsNews& news) noexcept {
  ArenaCardSounds sounds;
  if (!news.cards_dropped.empty()) {
    sounds.drop = ro::render::ItemDropPillarOf(kRareGlowPillar).sound;
  }
  if (!news.cards_found.empty()) sounds.pickup = kCardPickupSound;
  return sounds;
}

void CardVignettes::Follow(std::uint64_t now_ms) noexcept {
  if (now_ms < last_now_ms_) waiting_.clear();
  last_now_ms_ = now_ms;
}

void CardVignettes::Notice(std::span<const ro::sim::SurvivorsCardNews> found,
                           std::uint64_t now_ms) {
  Follow(now_ms);
  // Une file finie ne retarde pas la carte suivante : elle paraît tout de
  // suite.
  static_cast<void>(ShownAt(now_ms));
  for (const ro::sim::SurvivorsCardNews& card : found) {
    if (waiting_.size() >= kMostCardVignettes) return;
    if (waiting_.empty()) front_since_ms_ = now_ms;
    waiting_.push_back(card.card_item_id);
  }
}

std::optional<CardVignetteShown> CardVignettes::ShownAt(std::uint64_t now_ms) {
  Follow(now_ms);
  while (!waiting_.empty() && now_ms >= front_since_ms_ + kCardVignetteMs) {
    front_since_ms_ += kCardVignetteMs;
    waiting_.erase(waiting_.begin());
  }
  if (waiting_.empty()) return std::nullopt;
  return CardVignetteShown{.card_item_id = waiting_.front(),
                           .fraction = static_cast<float>(now_ms - front_since_ms_) /
                                       static_cast<float>(kCardVignetteMs)};
}

void CardVignettes::Clear() noexcept {
  waiting_.clear();
  front_since_ms_ = 0;
  last_now_ms_ = 0;
}

}  // namespace moonclient
