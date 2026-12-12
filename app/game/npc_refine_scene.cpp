// La mise en scène de l'affinage par PNJ. Voir l'en-tête.

#include "game/npc_refine_scene.h"

#include "ro/core/printed.h"

namespace moonclient {
namespace {

using ro::ui::RefinePhase;

// La durée d'une image de l'animation.
constexpr std::uint32_t kFrameMs = 100;

// Le nombre d'images de chaque état.
constexpr int kWaitFrames = 4;
constexpr int kReadyFrames = 3;
constexpr int kWorkFrames = 14;
constexpr int kSuccessFrames = 17;
constexpr int kFailureFrames = 20;
// Les images du travail où le marteau sonne.
constexpr int kFirstHammerFrame = 7;
constexpr int kSecondHammerFrame = 12;
// Les images où le résultat reprend sa boucle.
constexpr int kSuccessLoopFrame = 13;
constexpr int kFailureLoopFrame = 18;
// Jusqu'à cette image, le travail montre la bénédiction ou non.
constexpr int kLastWorkFrameWithBlessing = 8;

constexpr std::string_view kFolder = "refining_renewal\\";

[[nodiscard]] int FramesOf(RefinePhase phase) noexcept {
  switch (phase) {
    case RefinePhase::kWait:
      return kWaitFrames;
    case RefinePhase::kReady:
      return kReadyFrames;
    case RefinePhase::kWork:
      return kWorkFrames;
    case RefinePhase::kSucceeded:
      return kSuccessFrames;
    case RefinePhase::kFailed:
    case RefinePhase::kDowngraded:
    case RefinePhase::kBroken:
      return kFailureFrames;
  }
  return kWaitFrames;
}

[[nodiscard]] bool IsFailure(RefinePhase phase) noexcept {
  return phase == RefinePhase::kFailed || phase == RefinePhase::kDowngraded ||
         phase == RefinePhase::kBroken;
}

}  // namespace

void NpcRefineScene::Enter(RefinePhase phase, std::uint32_t now_ms) noexcept {
  phase_ = phase;
  frame_ = 0;
  frame_since_ms_ = now_ms;
}

void NpcRefineScene::Work(RefinePhase outcome, std::uint32_t now_ms) noexcept {
  outcome_ = outcome;
  Enter(RefinePhase::kWork, now_ms);
}

NpcRefineCues NpcRefineScene::Advance(std::uint32_t now_ms) noexcept {
  NpcRefineCues cues;
  const int frames = FramesOf(phase_);
  // LA PIÈCE PRÊTE S'ARRÊTE sur sa dernière image.
  if (phase_ == RefinePhase::kReady && frame_ >= frames - 1) {
    return cues;
  }
  if (now_ms - frame_since_ms_ < kFrameMs) {
    return cues;
  }
  frame_since_ms_ = now_ms;
  ++frame_;
  if (phase_ == RefinePhase::kWork) {
    cues.hammer_first = frame_ == kFirstHammerFrame;
    cues.hammer_second = frame_ == kSecondHammerFrame;
  }
  if (frame_ < frames) {
    return cues;
  }
  switch (phase_) {
    case RefinePhase::kWait:
      frame_ = 0;
      break;
    case RefinePhase::kReady:
      frame_ = frames - 1;
      break;
    case RefinePhase::kWork:
      cues.success = outcome_ == RefinePhase::kSucceeded;
      cues.failure = IsFailure(outcome_);
      cues.work_over = true;
      Enter(outcome_, now_ms);
      break;
    case RefinePhase::kSucceeded:
      frame_ = kSuccessLoopFrame;
      break;
    case RefinePhase::kFailed:
    case RefinePhase::kDowngraded:
    case RefinePhase::kBroken:
      frame_ = kFailureLoopFrame;
      break;
  }
  return cues;
}

std::string NpcRefineBackground(RefinePhase phase, int frame, bool blessing_asked,
                                bool blessing_used) {
  std::string leaf(kFolder);
  switch (phase) {
    case RefinePhase::kWait:
      leaf += ro::core::Printed("bg_refining_wait_%02d.bmp", frame);
      break;
    case RefinePhase::kReady:
      leaf += ro::core::Printed("bg_refining%s_ready_%02d.bmp", blessing_asked ? "a" : "b", frame);
      break;
    case RefinePhase::kWork:
      leaf += frame <= kLastWorkFrameWithBlessing
                  ? ro::core::Printed("bg_refining%s_process_%02d.bmp", blessing_used ? "a" : "b",
                                      frame)
                  : ro::core::Printed("bg_refining_process_%02d.bmp", frame);
      break;
    case RefinePhase::kSucceeded:
      leaf += ro::core::Printed("bg_refining_success_%02d.bmp", frame);
      break;
    case RefinePhase::kFailed:
    case RefinePhase::kDowngraded:
    case RefinePhase::kBroken:
      leaf += ro::core::Printed("bg_refining_fail_%02d.bmp", frame);
      break;
  }
  return leaf;
}

}  // namespace moonclient
