#include "game/survivors_trophy_count.h"

#include "survivors/survivors_door.h"

namespace moonclient {

void SurvivorsTrophyCount::FollowEntered(const SurvivorsStage& stage, MinigameStage* minigames,
                                         const std::filesystem::path& client_root) {
  if (stage.entered() != SurvivorsScreen::kSummary &&
      stage.entered() != SurvivorsScreen::kNightOffer) {
    return;
  }
  Count(stage, minigames, client_root);
}

bool SurvivorsTrophyCount::Freeze(SurvivorsStage& stage, MinigameStage* minigames,
                                  const std::filesystem::path& client_root) {
  if (!FreezeAndSave(stage, client_root)) return false;
  Count(stage, minigames, client_root);
  return true;
}

void SurvivorsTrophyCount::Count(const SurvivorsStage& stage, MinigameStage* minigames,
                                 const std::filesystem::path& client_root) {
  if (minigames == nullptr || stage.play() == nullptr) return;
  const bool night = stage.play()->run().field().night.open;
  const bool coop = stage.board().coop;
  // Une équipe ne gagne que les trophées de la Nuit.
  if (coop && !night) return;
  if (counted_ && (!night || night_counted_)) return;
  const std::vector<ro::sim::MinigameTrophy> won = minigames->RecordSurvivorsRun(
      stage.play()->run(), client_root,
      ro::sim::SurvivorsTrophyFacts{
          .without_minimap =
              stage.board().without_minimap && stage.board().kind == SurvivorsBoardKind::kFree,
          .night_only = coop});
  won_.insert(won_.end(), won.begin(), won.end());
  counted_ = true;
  night_counted_ = night;
}

}  // namespace moonclient
