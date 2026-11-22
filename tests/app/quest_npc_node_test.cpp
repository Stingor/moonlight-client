// LE NŒUD `npc:` D'UNE QUÊTE : le texte que l'outil du staff copie se colle
// sous une quête, et le catalogue le relit tel quel.

#include "quest/quest_npc_node.h"

#include <cstdint>
#include <string>
#include <unordered_map>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/entity_menu.h"

#include "quest/quest_catalog.h"
#include "world/entity_menu.h"

using moonclient::QuestNpcNode;
using moonclient::QuestNpcPlace;
using moonclient::QuestNpcSprite;

namespace {

constexpr std::uint32_t kAlchemistJob = 883;
constexpr std::uint32_t kUnnamedJob = 10999;
constexpr std::uint32_t kQuestId = 2148;

}  // namespace

TEST_CASE("Nœud npc : le sprite vient de la table des classes", "[app][quetes]") {
  const std::unordered_map<std::uint32_t, std::string> classes = {{kAlchemistJob, "4_M_ALCHE_D"}};
  CHECK(QuestNpcSprite(classes, kAlchemistJob) == "4_M_ALCHE_D");
  // Une classe que la table ne nomme pas s'écrit par son numéro.
  CHECK(QuestNpcSprite(classes, kUnnamedJob) == "10999");
}

TEST_CASE("Nœud npc : il se colle sous une quête et se relit", "[app][quetes]") {
  const std::string node = QuestNpcNode(
      QuestNpcPlace{.sprite = "4_M_ALCHE_D", .map_name = "mid_camp", .cell_x = 188, .cell_y = 254});
  CHECK(node ==
        "    npc:\n      sprite: 4_M_ALCHE_D\n      map: mid_camp\n      x: 188\n      y: 254\n");

  const std::string yaml = "version: 1\nquests:\n  2148:\n    title: Attitude to the New World\n" +
                           node + "  2149:\n    title: Suite\n";
  const auto catalog = moonclient::QuestCatalog::Parse(yaml, "en");
  REQUIRE(catalog.has_value());
  const moonclient::QuestInfo* quest = catalog->Find(kQuestId);
  REQUIRE(quest != nullptr);
  REQUIRE(quest->npc.has_value());
  CHECK(quest->npc->sprite == "4_M_ALCHE_D");
  CHECK(quest->npc->map_name == "mid_camp");
  CHECK(quest->npc->cell_x == 188);
  CHECK(quest->npc->cell_y == 254);
}

TEST_CASE("Nœud npc : la ligne est au staff, sous ses outils, sur un PNJ", "[app][quetes]") {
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
  CHECK(find(moonclient::BuildEntityMenu(facts, {}), EntityVerb::kCopyQuestNpcNode) == nullptr);
  facts.staff = true;
  const ro::ui::EntityMenuView view = moonclient::BuildEntityMenu(facts, {});
  const ro::ui::EntityMenuItem* node = find(view, EntityVerb::kCopyQuestNpcNode);
  REQUIRE(node != nullptr);
  CHECK(node->staff);
  // « Copier le nom » reste à sa place, hors du sous-menu.
  const ro::ui::EntityMenuItem* name = find(view, EntityVerb::kCopyName);
  REQUIRE(name != nullptr);
  CHECK_FALSE(name->staff);
  // Ni sur un monstre.
  facts.family = EntityFamily::kMonster;
  CHECK(find(moonclient::BuildEntityMenu(facts, {}), EntityVerb::kCopyQuestNpcNode) == nullptr);
}
