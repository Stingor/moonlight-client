// LE .IMF D'UN JOUEUR : quel fichier son corps lit pour ordonner tête et corps.

#include <cstdint>
#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/sprite_catalog.h"

using ro::render::AccessoryKind;
using ro::render::ActorLook;
using ro::render::BodyImfPath;

namespace {

constexpr std::uint8_t kFemale = 0;
constexpr std::uint8_t kMale = 1;

constexpr std::uint32_t kNovice = 0;
constexpr std::uint32_t kKnight = 7;
constexpr std::uint32_t kRuneKnight = 4054;
constexpr std::uint32_t kDragonKnight = 4252;
constexpr std::uint32_t kSkyEmperor = 4302;

ActorLook Player(std::uint32_t job, std::uint8_t sex) {
  ActorLook look;
  look.player = true;
  look.job = job;
  look.sex = sex;
  return look;
}

}  // namespace

TEST_CASE("Imf : un joueur lit le fichier de son métier et de son sexe", "[render][catalog][imf]") {
  CHECK(BodyImfPath(Player(kKnight, kMale)) ==
        std::optional<std::string>("data\\imf\\기사_남.imf"));
  CHECK(BodyImfPath(Player(kKnight, kFemale)) ==
        std::optional<std::string>("data\\imf\\기사_여.imf"));
}

TEST_CASE("Imf : le nom vient de la table des .imf, pas de celle des corps",
          "[render][catalog][imf]") {
  // Le chevalier runique a son propre corps, mais lit le .imf du chevalier.
  CHECK(BodyImfPath(Player(kRuneKnight, kMale)) ==
        std::optional<std::string>("data\\imf\\기사_남.imf"));
  // Un métier que la table ne nomme pas lit celui du novice.
  CHECK(BodyImfPath(Player(kNovice, kMale)) ==
        std::optional<std::string>("data\\imf\\초보자_남.imf"));
}

TEST_CASE("Imf : seule une quatrième classe change de .imf sur sa monture cash-shop",
          "[render][catalog][imf]") {
  ActorLook dragon = Player(kDragonKnight, kMale);
  dragon.cash_mount = true;
  CHECK(BodyImfPath(dragon) == std::optional<std::string>("data\\imf\\DRAGON_KNIGHT_남.imf"));

  ActorLook emperor = Player(kSkyEmperor, kMale);
  CHECK(BodyImfPath(emperor) == std::optional<std::string>("data\\imf\\SKY_EMPEROR_남.imf"));
  emperor.cash_mount = true;
  CHECK(BodyImfPath(emperor) == std::optional<std::string>("data\\imf\\SKY_EMPEROR_RIDING_남.imf"));
}

TEST_CASE("Imf : ce qui n'est pas un corps de joueur n'en lit aucun", "[render][catalog][imf]") {
  ActorLook creature;
  creature.job = kKnight;
  CHECK_FALSE(BodyImfPath(creature).has_value());

  ActorLook item = Player(kKnight, kMale);
  item.item = true;
  CHECK_FALSE(BodyImfPath(item).has_value());

  ActorLook gm = Player(kKnight, kMale);
  gm.gm_outfit = true;
  CHECK_FALSE(BodyImfPath(gm).has_value());

  ActorLook accessory = Player(kKnight, kMale);
  accessory.accessory = AccessoryKind::kCart;
  CHECK_FALSE(BodyImfPath(accessory).has_value());
}
