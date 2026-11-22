// Les outils d'écriture des quêtes, dans le menu d'entité. Voir l'en-tête.

#include "world/quest_authoring_menu.h"

#include <utility>

#include "ro/core/i18n.h"
#include "ro/core/printed.h"

namespace moonclient {

using ro::core::Tr;

std::vector<QuestAuthoringLine> QuestAuthoringLines(const EntityMenuFacts& facts) {
  std::vector<QuestAuthoringLine> lines;
  switch (facts.family) {
    case EntityFamily::kNpc: {
      lines.push_back({.label = Tr("Copier la balise <NAVI>"),
                       .verb = EntityVerb::kCopyNaviTag,
                       .tip = Tr("Le lien qui guide jusqu'à ce NPC, à coller dans un texte du "
                                 "jeu : <NAVI>nom<INFO>carte,x,y,2,101,0</INFO></NAVI>.")});
      lines.push_back({.label = Tr("Copier le nœud de quête"),
                       .verb = EntityVerb::kCopyQuestNpcNode,
                       .tip = Tr("Le bloc « npc: » de quests.yml pour ce NPC — sprite, carte, "
                                 "case —, prêt à coller sous une quête.")});
      QuestAuthoringLine pose{
          .label = facts.chosen_quest_id != 0
                       ? ro::core::Printed(Tr("Poser sur « %s »"), facts.chosen_quest_title.c_str())
                       : std::string(Tr("Poser sur la quête choisie")),
          .verb = EntityVerb::kPoseQuestNpc,
          .tip = Tr("Ce NPC devient celui de la quête choisie dans le journal : le delta "
                    "savedata\\quest_npc_delta.yml le retient, et le journal le montre "
                    "aussitôt. scripts/yaml_tables/apply_quest_npc_delta.py le fusionne dans "
                    "quests.yml.")};
      if (facts.chosen_quest_id == 0) {
        pose.refusal = Tr("Choisissez d'abord une quête dans le journal des quêtes.");
      }
      lines.push_back(std::move(pose));
      break;
    }
    case EntityFamily::kMonster:
      lines.push_back({.label = Tr("Copier la balise <NAVI>"),
                       .verb = EntityVerb::kCopyNaviTag,
                       .tip = Tr("Le lien qui guide jusqu'aux apparitions de ce monstre sur la "
                                 "carte, à coller dans un texte du jeu : "
                                 "<NAVI>nom<INFO>carte,x,y,3,101,1,classe</INFO></NAVI>.")});
      break;
    case EntityFamily::kGroundItem:
      if (facts.item_id != 0) {
        lines.push_back({.label = Tr("Copier la balise <ITEM>"),
                         .verb = EntityVerb::kCopyItemTag,
                         .tip = Tr("Le lien de cet item, à coller dans un texte du jeu : "
                                   "<ITEM>[nom]<INFO>id</INFO></ITEM>.")});
      }
      break;
    default:
      break;
  }
  return lines;
}

}  // namespace moonclient
