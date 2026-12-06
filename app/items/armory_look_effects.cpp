#include "items/armory_look_effects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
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
    if (!stage_.has_value() || pose.effects.empty()) {
      effects_.Rest();
      return {};
    }
    // La table des teintures ne se refait que quand les effets ou leur
    // teinture changent : un fondu la change à chaque image, une grille jamais.
    if (pose.effects != dyed_effects_ || pose.dye != dye_) {
      dyed_effects_ = pose.effects;
      dye_ = pose.dye;
      dyes_.clear();
      if (pose.dye.has_value()) {
        for (const ro::sim::HatEffectId effect : pose.effects.ids()) {
          dyes_.emplace(effect, *pose.dye);
        }
      }
    }
    // 🔴 SANS CORPS : le pantin reste l'image composée. Un effet qui change
    // l'acteur le repeindrait en couleur, par-dessus sa silhouette.
    const DollEffects::Shown shown = effects_.Advance(
        pose.effects.ids(),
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
  void ForgetTextures() override { effects_.ForgetTextures(); }

 private:
  DollEffects effects_;
  const ro::sim::World& world_;
  const std::optional<MapStage>& stage_;
  std::map<std::uint16_t, ro::render::EffectDye> dyes_;
  // Ce que `dyes_` porte.
  ArmoryWornEffects dyed_effects_;
  std::optional<ro::render::EffectDye> dye_;
};

}  // namespace

void ArmoryWornEffects::Add(ro::sim::HatEffectId effect) noexcept {
  const auto end = ids_.begin() + static_cast<std::ptrdiff_t>(count_);
  const auto at = std::lower_bound(ids_.begin(), end, effect);
  if (effect == 0 || (at != end && *at == effect) || count_ == kMostEffects) {
    return;
  }
  std::move_backward(at, end, std::next(end));
  *at = effect;
  ++count_;
}

bool operator==(const ArmoryWornEffects& left, const ArmoryWornEffects& right) noexcept {
  return std::ranges::equal(left.ids(), right.ids());
}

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
  ++frame_;
  for (const Drawn& look : drawn) {
    if (const auto held = std::ranges::find(painters_, look.key, &Held::key);
        held != painters_.end()) {
      // Un peintre de la réserve revient avec son pantin.
      held->drawn_frame = frame_;
      held->rested_ms.reset();
    }
  }
  RestUndrawn(now_ms);
  std::size_t showing = painters_.size() - spare();
  std::size_t budget = kPaintersMadePerFrame;
  for (const Drawn& look : drawn) {
    auto held = std::ranges::find(painters_, look.key, &Held::key);
    if (held == painters_.end()) {
      if (budget == 0 || showing >= kMostPainters || !make_) {
        continue;
      }
      --budget;
      std::unique_ptr<ArmoryLookEffectPainter> painter = make_();
      if (painter == nullptr) {
        continue;
      }
      ++made_;
      ++showing;
      painters_.push_back(Held{.key = look.key, .painter = std::move(painter)});
      held = std::prev(painters_.end());
    } else if (held->advanced_frame == frame_) {
      // Un même look posé deux fois — la grille et la révélation — ne vit
      // qu'une fois par image.
      continue;
    }
    held->drawn_frame = frame_;
    held->advanced_frame = frame_;
    held->overlay = held->painter->Advance(look.pose, now_ms);
  }
}

void ArmoryLookEffects::RestUndrawn(std::uint32_t now_ms) {
  for (Held& held : painters_) {
    if (held.drawn_frame != frame_ && !held.rested_ms.has_value()) {
      held.painter->Rest();
      held.overlay = {};
      held.rested_ms = now_ms;
    }
  }
  // L'horloge reboucle : un écart se compte en entiers non signés.
  std::erase_if(painters_, [now_ms](const Held& held) {
    return held.rested_ms.has_value() && now_ms - *held.rested_ms > kSpareMs;
  });
  // Un peintre montré n'a pas d'âge de repos : il passe après tous ceux de la
  // réserve, même reposés à cette image.
  constexpr std::int64_t kShowing = -1;
  while (spare() > kSparePainters) {
    const auto oldest = std::ranges::max_element(painters_, {}, [now_ms](const Held& held) {
      return held.rested_ms.has_value() ? static_cast<std::int64_t>(now_ms - *held.rested_ms)
                                        : kShowing;
    });
    painters_.erase(oldest);
  }
}

std::size_t ArmoryLookEffects::spare() const noexcept {
  return static_cast<std::size_t>(std::ranges::count_if(
      painters_, [](const Held& held) { return held.rested_ms.has_value(); }));
}

ro::ui::DollOverlay ArmoryLookEffects::OverlayOf(std::uint32_t key) const noexcept {
  const auto held = std::ranges::find(painters_, key, &Held::key);
  return held != painters_.end() ? held->overlay : ro::ui::DollOverlay{};
}

void ArmoryLookEffects::Release() noexcept { painters_.clear(); }

void ArmoryLookEffects::ForgetTextures() {
  for (Held& held : painters_) {
    held.painter->ForgetTextures();
  }
}

}  // namespace moonclient
