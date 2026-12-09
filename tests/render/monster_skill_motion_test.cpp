#include "ro/render/monster_skill_motion.h"

#include <cstdint>
#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "ro/vfs/monster_skill_actions.h"
#include "ro/vfs/vfs.h"

#include "support/temp_directory.h"

using ro::render::IsMonsterOrNpcClass;
using ro::render::MonsterCastCadenceSteps;
using ro::render::SkillUsePosedByTable;
using ro::test_support::TempDirectory;
using ro::vfs::Vfs;

namespace {

ro::vfs::MonsterSkillActionTable Gestures(std::string_view yaml_text) {
  auto table = ro::vfs::MonsterSkillActionTable::Parse(yaml_text);
  REQUIRE(table.has_value());
  return std::move(*table);
}

}  // namespace

TEST_CASE("Geste de créature : les classes que la table concerne", "[render]") {
  CHECK_FALSE(IsMonsterOrNpcClass(1000));
  CHECK(IsMonsterOrNpcClass(1001));
  CHECK(IsMonsterOrNpcClass(3998));
  CHECK_FALSE(IsMonsterOrNpcClass(3999));
  CHECK_FALSE(IsMonsterOrNpcClass(4001));
  CHECK_FALSE(IsMonsterOrNpcClass(20020));
  CHECK(IsMonsterOrNpcClass(20021));
  CHECK(IsMonsterOrNpcClass(32042));
  CHECK_FALSE(IsMonsterOrNpcClass(32043));
}

TEST_CASE("Geste de créature : l'emploi de la neuvième passe par la table pour tous", "[render]") {
  constexpr std::uint32_t kNovice = 0;
  CHECK(SkillUsePosedByTable(kNovice, ro::render::kSkillPosedByTableForAll));
  CHECK_FALSE(SkillUsePosedByTable(kNovice, 28));
  CHECK(SkillUsePosedByTable(1002, 28));
}

TEST_CASE("Geste de créature : un métier joueur n'a pas de geste", "[render]") {
  ro::render::SpriteCatalog catalog;
  catalog.monster_skill_actions =
      Gestures("version: 1\nmonsters:\n  novice:\n    9: {action: 2}\n");
  CHECK_FALSE(ro::render::MonsterSkillMotionFor(catalog, 0, 9).has_value());
}

TEST_CASE("Geste de créature : le nom de ressource trouve l'espèce, quelle que soit sa casse",
          "[render]") {
  // DES NOMS RÉELS de la table des métiers de l'installation — une ligne de
  // chaque casse qu'elle écrit — et les entrées de la table des gestes qui
  // leur répondent. Le client abaisse le nom avant de chercher : « Bigfoot »,
  // « HIGH_ORC » et « maya_puple » trouvent tous leur bloc.
  constexpr std::string_view kNoms =
      "version: 1\nclasses:\n  1032: {sprite: \"Vorit\"}\n  1060: {sprite: \"Bigfoot\"}\n"
      "  1213: {sprite: \"HIGH_ORC\"}\n  1289: {sprite: \"maya_puple\"}\n"
      "  20061: {sprite: \"BAPHOMET_I\"}\n";
  constexpr std::string_view kGestures =
      "version: 1\nmonsters:\n"
      "  bigfoot:\n    179: {action: 7}\n"
      "  high_orc:\n    195: {action: 6, loop_type: 1}\n"
      "  maya_puple:\n    194: {action: 1}\n"
      "  verit:\n    194: {action: 1}\n"
      "  baphomet_i:\n    661: {action: 6}\n";
  ro::render::SpriteCatalog catalog;
  REQUIRE(
      ro::render::ParseSpriteTableText(ro::render::SpriteTableFile::kClasses, kNoms, catalog.tables)
          .has_value());
  catalog.monster_skill_actions = Gestures(kGestures);

  CHECK(ro::render::NonPlayerResourceName(catalog, 1060) == "Bigfoot");
  const auto bigfoot = ro::render::MonsterSkillMotionFor(catalog, 1060, 179);
  REQUIRE(bigfoot.has_value());
  CHECK(bigfoot->animation == 6);
  CHECK_FALSE(bigfoot->loops);
  const auto orc = ro::render::MonsterSkillMotionFor(catalog, 1213, 195);
  REQUIRE(orc.has_value());
  CHECK(orc->loops);
  CHECK(ro::render::MonsterSkillMotionFor(catalog, 1289, 194).has_value());
  // La plage des classes étendues se nomme par la même table.
  CHECK(ro::render::MonsterSkillMotionFor(catalog, 20061, 661).has_value());
  // 🔴 UNE ENTRÉE MORTE CHEZ LE CLIENT LE RESTE ICI : l'espèce 1032 s'appelle
  // « Vorit », et le bloc « verit » ne répond à personne.
  CHECK_FALSE(ro::render::MonsterSkillMotionFor(catalog, 1032, 194).has_value());
}

TEST_CASE("Geste de créature : le catalogue lit la table, et une table illisible ne le bloque pas",
          "[render]") {
  TempDirectory client;
  client.WriteText("data/yaml_files/class_sprites.yml",
                   "version: 1\nclasses:\n  1060: {sprite: \"Bigfoot\"}\n");
  client.WriteText("data/yaml_files/monster_skill_actions.yml",
                   "version: 1\nmonsters:\n  bigfoot:\n    179: {action: 7}\n");
  {
    auto vfs = Vfs::Mount({.root = client.path()});
    REQUIRE(vfs.has_value());
    const auto catalog = ro::render::LoadSpriteCatalog(*vfs);
    REQUIRE(catalog.has_value());
    CHECK(ro::render::MonsterSkillMotionFor(*catalog, 1060, 179).has_value());
  }
  // Une table illisible prive les créatures de leurs gestes, pas le catalogue
  // de ses personnages.
  client.WriteText("data/yaml_files/monster_skill_actions.yml",
                   "version: 1\nmonsters:\n  bigfoot:\n    179: {action: 7, geste: 7}\n");
  auto vfs = Vfs::Mount({.root = client.path()});
  REQUIRE(vfs.has_value());
  const auto catalog = ro::render::LoadSpriteCatalog(*vfs);
  REQUIRE(catalog.has_value());
  CHECK(catalog->monster_skill_actions.size() == 0);
  CHECK(ro::render::NonPlayerResourceName(*catalog, 1060) == "Bigfoot");
}

TEST_CASE("Geste de créature : la métamorphose règle sa cadence sur l'incantation", "[render]") {
  CHECK_FALSE(MonsterCastCadenceSteps(ro::render::kMetamorphosisSkill, 299).has_value());
  REQUIRE(MonsterCastCadenceSteps(ro::render::kMetamorphosisSkill, 1'000).has_value());
  // Division ENTIÈRE : mille millisecondes font trois pas, et non 3,33.
  CHECK(*MonsterCastCadenceSteps(ro::render::kMetamorphosisSkill, 1'000) == 3.0F);
  CHECK_FALSE(MonsterCastCadenceSteps(194, 1'000).has_value());
}
