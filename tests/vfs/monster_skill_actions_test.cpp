#include "ro/vfs/monster_skill_actions.h"

#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/error.h"
#include "ro/vfs/vfs.h"

#include "support/temp_directory.h"

using ro::core::ErrorCode;
using ro::test_support::TempDirectory;
using ro::vfs::MonsterSkillActionTable;
using ro::vfs::ReadMonsterSkillActions;
using ro::vfs::Vfs;

namespace {

// Trois entrées réelles, telles que la conversion les écrit : une boucle nulle
// n'y figure pas.
constexpr std::string_view kTable =
    "version: 1\n"
    "monsters:\n"
    "  bigfoot:\n"
    "    194: {action: 1}\n"
    "    179: {action: 7}\n"
    "  high_orc:\n"
    "    195: {action: 6, loop_type: 1}\n";

bool Refused(std::string_view yaml_text) {
  const auto table = MonsterSkillActionTable::Parse(yaml_text);
  return !table.has_value() && table.error().code == ErrorCode::kCorruptData;
}

}  // namespace

TEST_CASE("Gestes de créature : l'espèce et la compétence nomment l'action",
          "[vfs][monster_skill_actions]") {
  const auto table = MonsterSkillActionTable::Parse(kTable);
  REQUIRE(table.has_value());
  CHECK(table->size() == 3);

  const auto gesture = table->Find("bigfoot", 179);
  REQUIRE(gesture.has_value());
  CHECK(gesture->action == 7);
  CHECK(gesture->loop_type == 0);
  const auto looping = table->Find("high_orc", 195);
  REQUIRE(looping.has_value());
  CHECK(looping->action == 6);
  CHECK(looping->loop_type == 1);
  // Une compétence que l'espèce ne nomme pas, ou celle d'une autre espèce.
  CHECK_FALSE(table->Find("bigfoot", 195).has_value());
  CHECK_FALSE(table->Find("high_orc", 179).has_value());
  CHECK_FALSE(table->Find("poring", 194).has_value());
}

TEST_CASE("Gestes de créature : le nom cherché s'abaisse, comme chez le client",
          "[vfs][monster_skill_actions]") {
  const auto table = MonsterSkillActionTable::Parse(kTable);
  REQUIRE(table.has_value());
  // Les noms de ressource des métiers s'écrivent dans toutes les casses
  // (« Bigfoot », « HIGH_ORC ») : le client les abaisse avant de chercher.
  CHECK(table->Find("BIGFOOT", 194).has_value());
  CHECK(table->Find("High_Orc", 195).has_value());
}

TEST_CASE("Gestes de créature : une table qui n'est pas celle-là est refusée",
          "[vfs][monster_skill_actions]") {
  CHECK(Refused("monsters: [1\n"));
  CHECK(Refused("version: 2\nmonsters:\n  a:\n    1: {action: 1}\n"));
  CHECK(Refused("version: 1\nautre: 1\n"));
  CHECK(Refused("version: 1\nmonsters: {}\n"));
  // Une espèce en majuscules ne répondrait à aucune recherche.
  CHECK(Refused("version: 1\nmonsters:\n  Bigfoot:\n    1: {action: 1}\n"));
  CHECK(Refused("version: 1\nmonsters:\n  bigfoot: 1\n"));
  // Une espèce vide se refuse même quand une autre a des gestes.
  CHECK(Refused("version: 1\nmonsters:\n  bigfoot: {}\n  poring:\n    1: {action: 1}\n"));
  CHECK(Refused("version: 1\nmonsters:\n  bigfoot:\n    1: 3\n"));
  // L'action ne prend pas de défaut : une entrée sans action n'a rien à dire.
  CHECK(Refused("version: 1\nmonsters:\n  bigfoot:\n    1: {loop_type: 1}\n"));
  // Une faute de frappe prendrait sinon le défaut sans rien dire.
  CHECK(Refused("version: 1\nmonsters:\n  bigfoot:\n    1: {action: 1, looptype: 1}\n"));
  CHECK(Refused("version: 1\nmonsters:\n  bigfoot:\n    -1: {action: 1}\n"));
  CHECK(Refused("version: 1\nmonsters:\n  bigfoot:\n    1: {action: 2147483648}\n"));
  CHECK(Refused("version: 1\nmonsters:\n  bigfoot:\n    1: {action: 1}\n    1: {action: 2}\n"));
}

TEST_CASE("Gestes de créature : la table se lit par le VFS, et son absence se dit",
          "[vfs][monster_skill_actions]") {
  TempDirectory client;
  client.WriteText("data/marqueur.txt", "");
  {
    auto vfs = Vfs::Mount({.root = client.path()});
    REQUIRE(vfs.has_value());
    const auto absent = ReadMonsterSkillActions(*vfs);
    REQUIRE_FALSE(absent.has_value());
    CHECK(absent.error().code == ErrorCode::kNotFound);
  }
  client.WriteText("data/yaml_files/monster_skill_actions.yml", std::string(kTable));
  auto vfs = Vfs::Mount({.root = client.path()});
  REQUIRE(vfs.has_value());
  const auto table = ReadMonsterSkillActions(*vfs);
  REQUIRE(table.has_value());
  CHECK(table->size() == 3);
}
