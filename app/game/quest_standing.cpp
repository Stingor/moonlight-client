// L'AVANCÉE DES PARCOURS : ce qui la montre, et quand elle se redemande au
// serveur. La règle est dans `quest/quest_standing_ask.h`. Voir `quest_stage.h`.

#include "ro/core/log.h"
#include "ro/net/quest_log.h"
#include "ro/sim/world.h"

#include "game/quest_stage.h"

namespace moonclient {

void QuestStage::AskStanding(const QuestWindows& windows, ro::net::Connection& link,
                             const ro::sim::World& world, std::uint32_t now_ms) {
  const StandingMoment moment{
      .shown = StandingShown(windows.window, {.atlas = atlas_ != nullptr,
                                              .recommended = recommended_ != nullptr,
                                              .tracked_journey = !tracked_journeys_.empty()}),
      // LE SUIVI D'OFFICE guette une étape qui commencerait sans quête au journal.
      .watched = track_new_quests_ && recommended_ != nullptr && !character_.empty(),
      .served = log_.standing().has_value(),
      .revision = log_.revision(),
      .in_dialogue = world.npc_dialog().has_value(),
      .map_name = world.map_name(),
      .now_ms = now_ms};
  // ⚠ LA RÈGLE SE CONSULTE À CHAQUE IMAGE, lien ouvert ou non : c'est elle qui
  // voit un dialogue se fermer et une carte changer.
  if (!standing_ask_.Due(moment) || !link.is_open()) {
    return;
  }
  if (standing_variables_.empty() && recommended_ != nullptr) {
    for (const RecommendedQuest& entry : recommended_->entries()) {
      if (entry.chain.has_value()) {
        CollectQuestChainVariables(*entry.chain, standing_variables_);
      }
    }
  }
  if (const ro::core::Result<void> sent = ro::net::RequestQuestStanding(link, standing_variables_);
      !sent) {
    ro::core::LogWarning("quêtes : avancée des parcours non demandée — {}",
                         ro::core::Describe(sent.error()));
    return;
  }
  standing_ask_.NoteAsked(moment);
}

}  // namespace moonclient
