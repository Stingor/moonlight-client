#include "items/armory_look_effects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <utility>

#include "ro/sim/world.h"
#include "ro/ui/armory_window.h"

#include "items/doll_effects.h"
#include "world/map_stage.h"

namespace moonclient {
namespace {

// Sous cette part du fondu, les quads additifs de l'effet se peignent en alpha.
constexpr float kDarkenBelow = 0.5F;
// LA SILHOUETTE D'UN EFFET : sans couleur, et à demi sombre. Assombri en
// alpha, un texel prend sa teinte à pleine intensité : à moitié de sa clarté,
// il tombe sur le gris du pantin que la teinte de silhouette assombrit, au lieu
// d'un noir qui l'écraserait.
constexpr int kSilhouetteSaturationPercent = -100;
constexpr int kSilhouetteValuePercent = -50;

class DollLookEffectPainter final : public ArmoryLookEffectPainter {
 public:
  DollLookEffectPainter(ro::vfs::Vfs& vfs, const ro::sim::World& world,
                        const std::optional<MapStage>& stage)
      : effects_(vfs), world_(world), stage_(stage) {}

  [[nodiscard]] ro::ui::DollOverlay Advance(const ArmoryLookEffectPose& pose,
                                            std::uint32_t now_ms) override {
    if (!stage_.has_value() || pose.effect == 0) {
      effects_.Rest();
      return {};
    }
    const std::array<ro::sim::HatEffectId, 1> worn = {pose.effect};
    dyes_.clear();
    if (pose.dye.has_value()) {
      dyes_[pose.effect] = *pose.dye;
    }
    // 🔴 SANS CORPS : le pantin reste l'image composée. Un effet qui change
    // l'acteur le repeindrait en couleur, par-dessus sa silhouette.
    const DollEffects::Shown shown = effects_.Advance(
        worn,
        DollEffects::DollPose{
            .framing = pose.framing,
            .canvas = DollCanvas{.box_px = glm::vec2(ro::ui::kArmoryMannequinWidthPixels,
                                                     ro::ui::kArmoryMannequinHeightPixels),
                                 .margin_boxes = pose.margin_boxes},
            .body = {},
            .sprite_direction = pose.direction},
        world_, *stage_, now_ms, &dyes_);
    return shown.overlay;
  }

  void Rest() override { effects_.Rest(); }

 private:
  DollEffects effects_;
  const ro::sim::World& world_;
  const std::optional<MapStage>& stage_;
  std::map<std::uint16_t, ro::render::EffectDye> dyes_;
};

}  // namespace

std::optional<ro::render::EffectDye> ArmoryLookEffectDye(float colour) {
  const float part = std::clamp(colour, 0.0F, 1.0F);
  if (part >= 1.0F) {
    return std::nullopt;
  }
  const auto toward = [part](int silhouette_percent) {
    return static_cast<int>(std::lround(static_cast<float>(silhouette_percent) * (1.0F - part)));
  };
  return ro::render::MakeEffectDye(0, toward(kSilhouetteSaturationPercent),
                                   toward(kSilhouetteValuePercent), part < kDarkenBelow);
}

std::unique_ptr<ArmoryLookEffectPainter> MakeDollLookEffectPainter(
    ro::vfs::Vfs& vfs, const ro::sim::World& world, const std::optional<MapStage>& stage) {
  return std::make_unique<DollLookEffectPainter>(vfs, world, stage);
}

void ArmoryLookEffects::Refresh(bool tab_drawn, std::span<const Drawn> drawn,
                                std::uint32_t now_ms) {
  if (!tab_drawn) {
    Release();
    return;
  }
  // Ceux dont le pantin n'est plus posé partent.
  std::erase_if(painters_, [drawn](const Held& held) {
    return std::ranges::find(drawn, held.item_id, &Drawn::item_id) == drawn.end();
  });
  std::size_t budget = kPaintersMadePerFrame;
  std::vector<std::uint32_t> advanced;
  for (const Drawn& look : drawn) {
    // Un même look posé deux fois — la grille et la révélation — ne vit
    // qu'une fois par image.
    if (std::ranges::find(advanced, look.item_id) != advanced.end()) {
      continue;
    }
    auto held = std::ranges::find(painters_, look.item_id, &Held::item_id);
    if (held == painters_.end()) {
      if (budget == 0 || painters_.size() >= kMostPainters || !make_) {
        continue;
      }
      --budget;
      std::unique_ptr<ArmoryLookEffectPainter> painter = make_();
      if (painter == nullptr) {
        continue;
      }
      ++made_;
      painters_.push_back(Held{.item_id = look.item_id, .painter = std::move(painter)});
      held = std::prev(painters_.end());
    }
    advanced.push_back(look.item_id);
    held->overlay = held->painter->Advance(look.pose, now_ms);
  }
}

ro::ui::DollOverlay ArmoryLookEffects::OverlayOf(std::uint32_t item_id) const noexcept {
  const auto held = std::ranges::find(painters_, item_id, &Held::item_id);
  return held != painters_.end() ? held->overlay : ro::ui::DollOverlay{};
}

void ArmoryLookEffects::Release() noexcept { painters_.clear(); }

}  // namespace moonclient
