// LE PNJ D'UNE QUÊTE : le sprite que l'outil du staff pose sur une quête, et
// la place de cet outil dans le menu d'entité.

#include "quest/quest_npc_node.h"

#include <cstdint>
#include <string>
#include <unordered_map>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/entity_menu.h"

#include "world/entity_menu.h"

using moonclient::QuestNpcSprite;

namespace {

constexpr std::uint32_t kAlchemistJob = 883;
constexpr std::uint32_t kUnnamedJob = 10999;

}  // namespace

TEST_CASE("Nœud npc : le sprite vient de la table des classes", "[app][quetes]") {
  const std::unordered_map<std::uint32_t, std::string> classes = {{kAlchemistJob, "4_M_ALCHE_D"}};
  CHECK(QuestNpcSprite(classes, kAlchemistJob) == "4_M_ALCHE_D");
  // Une classe que la table ne nomme pas s'écrit par son numéro.
  CHECK(QuestNpcSprite(classes, kUnnamedJob) == "10999");
}

TEST_CASE("Nœud npc : la pose est au staff, sous ses outils, sur un PNJ", "[app][quetes]") {
  using moonclient::EntityFamily;
  using moonclient::EntityVerb;
  constexpr std::uint32_t kNpcId = 110000;
  const auto find = [](const ro::ui::EntityMenuView& view,
                       EntityVerb verb) -> const ro::ui::EntityMenuItem* {
    for (const ro::ui::EntityMenuItem& item : view.items) {
      if (item.verb == static_cast<int>(verb)) {
        return &item;
      }
    }
    return nullptr;
  };
  moonclient::EntityMenuFacts facts;
  facts.family = EntityFamily::kNpc;
  facts.id = kNpcId;
  facts.name = "Monster Scholar#ep13";
  CHECK(find(moonclient::BuildEntityMenu(facts, {}), EntityVerb::kPoseQuestNpc) == nullptr);
  facts.staff = true;
  const ro::ui::EntityMenuView view = moonclient::BuildEntityMenu(facts, {});
  const ro::ui::EntityMenuItem* pose = find(view, EntityVerb::kPoseQuestNpc);
  REQUIRE(pose != nullptr);
  CHECK(pose->staff);
  // « Copier le nom » reste à sa place, hors du sous-menu.
  const ro::ui::EntityMenuItem* name = find(view, EntityVerb::kCopyName);
  REQUIRE(name != nullptr);
  CHECK_FALSE(name->staff);
  // Ni sur un monstre.
  facts.family = EntityFamily::kMonster;
  CHECK(find(moonclient::BuildEntityMenu(facts, {}), EntityVerb::kPoseQuestNpc) == nullptr);
}
