// LA MACHINE À SOUS DE LA CAPTURE, dans l'étage du familier : son ouverture à
// portée du monstre, sa cadence, son levier. À part de `pet_stage.cpp`, qui
// porte la fiche et la liste d'éclosion.

#include <string>
#include <utility>

#include "ro/core/i18n.h"
#include "ro/core/log.h"
#include "ro/formats/act.h"
#include "ro/formats/spr.h"
#include "ro/net/pet_frames.h"
#include "ro/render/gl_texture.h"
#include "ro/render/window_layer.h"

#include "game/pet_stage.h"
#include "game/skin_image_of.h"
#include "world/click_rules.h"

namespace moonclient {
namespace {

constexpr const char* kTamingSprite = "data\\sprite\\slotmachine.spr";
constexpr const char* kTamingAnimation = "data\\sprite\\slotmachine.act";
// Le rouge des refus du jeu, en 0xRRGGBB.
constexpr std::uint32_t kRidingRefusalColor = 0xFF0000;
// L'écran du jeu, que la bobine suit pas à pas.
constexpr std::uint64_t kTamingStepsPerSecond = 60;
constexpr std::uint64_t kMillisecondsPerSecond = 1000;

}  // namespace

void PetStage::BeginTaming(std::uint32_t target_id, ro::sim::World& world) {
  // SUR UNE MONTURE, LA CAPTURE SE REFUSE comme tout skill, au moment de partir.
  if (const ro::sim::Actor* self = world.player();
      self != nullptr && RidingWithholdsAttack(*self)) {
    world.RecordChat(ro::sim::ChatKind::kServer, 0,
                     ro::core::Tr("Impossible d'employer un skill sur une monture."), last_now_ms_,
                     kRidingRefusalColor);
    return;
  }
  // NI NOTRE FAMILIER, NI UN JOUEUR : la machine ne s'ouvre pas, sans un mot.
  // ⚠ UN ACTEUR QUI N'EST PLUS EN VUE NE SE REFUSE PAS : le serveur juge.
  if (target_id == pet_.announced_actor_id()) {
    return;
  }
  if (const ro::sim::Actor* target = world.Find(target_id);
      target != nullptr && target->kind == ro::sim::ActorKind::kPlayer) {
    return;
  }
  if (!taming_.open()) {
    taming_since_ms_.reset();
    taming_shown_.reset();
  }
  taming_.Open(target_id);
}

void PetStage::LoadTaming(ro::vfs::Vfs& vfs) {
  if (taming_tried_) {
    return;
  }
  taming_tried_ = true;
  auto sprite_bytes = vfs.Read(kTamingSprite);
  auto animation_bytes = vfs.Read(kTamingAnimation);
  if (!sprite_bytes || !animation_bytes) {
    ro::core::LogWarning("machine à sous de la capture absente de l'installation");
    return;
  }
  auto sprite = ro::formats::SprSprite::Parse(*sprite_bytes);
  auto animation = ro::formats::ActAnimation::Parse(*animation_bytes);
  if (!sprite || !animation) {
    ro::core::LogWarning("machine à sous de la capture illisible");
    return;
  }
  for (const std::size_t action : {ro::ui::kTamingIdleAction, ro::ui::kTamingPulledAction}) {
    const std::vector<ro::formats::Image> frames = ro::render::ComposeWindowAction(
        *sprite, *animation, action, ro::ui::kTamingWindowWidthPixels,
        ro::ui::kTamingWindowHeightPixels);
    taming_frame_counts_[action] = frames.size();
    for (const ro::formats::Image& frame : frames) {
      auto texture = ro::render::GlTexture::Upload(frame);
      if (!texture) {
        ro::core::LogWarning("machine à sous refusée par la carte graphique — {}",
                             ro::core::Describe(texture.error()));
        taming_frames_ = {};
        taming_frame_counts_ = {};
        return;
      }
      taming_frames_[action].push_back(ro::render::IconTexture{
          .texture = std::move(*texture), .width_px = frame.width, .height_px = frame.height});
    }
  }
}

void PetStage::StageTaming(ro::vfs::Vfs& vfs, ro::ui::PetTamingWindowView& view,
                           std::uint32_t now_ms) {
  view.open = taming_.open();
  view.image = {};
  if (!taming_.open()) {
    return;
  }
  LoadTaming(vfs);
  // UN PAS AU PLUS PAR IMAGE, et pas plus de soixante par seconde : le jeu fait
  // avancer la bobine à chaque image qu'il présente, au rythme de son écran.
  if (!taming_since_ms_.has_value()) {
    taming_since_ms_ = now_ms;
    taming_steps_ = 0;
  }
  const std::uint64_t due = static_cast<std::uint64_t>(now_ms - *taming_since_ms_) *
                            kTamingStepsPerSecond / kMillisecondsPerSecond;
  if (taming_steps_ <= due) {
    taming_steps_ = due + 1;
    taming_shown_ = taming_.Step(now_ms, taming_frame_counts_);
  }
  view.open = taming_.open();
  if (!view.open || !taming_shown_.has_value()) {
    return;
  }
  const std::vector<ro::render::IconTexture>& frames = taming_frames_[taming_shown_->action];
  if (taming_shown_->frame < frames.size()) {
    view.image = SkinImageOf(frames[taming_shown_->frame]);
  }
}

void PetStage::ApplyTaming(const ro::ui::PetTamingWindowAction& asked, ro::net::Connection& link) {
  if (!asked.pulled || !taming_.Pull()) {
    return;
  }
  if (const auto sent = ro::net::RequestPetCapture(link, taming_.target_id()); !sent) {
    ro::core::LogWarning("capture non envoyée : {}", ro::core::Describe(sent.error()));
  }
}

}  // namespace moonclient
