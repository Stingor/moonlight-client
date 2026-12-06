// LA FILE DU PANNEAU DE RÉVÉLATION, seule : ce qui y entre, dans quel ordre,
// combien s'en montrent, et le fondu de chacun.

#include "items/armory_look_reveals.h"

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/armory.h"

using moonclient::ArmoryLookReveals;
using moonclient::kArmoryRevealFadeMs;
using moonclient::kArmoryRevealShown;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryLookNews;
using ro::sim::ArmoryOrder;

namespace {

constexpr std::uint32_t kNowMs = 50'000;
constexpr std::uint32_t kFirstLook = 19500;
constexpr std::uint16_t kBagSlot = 40;

// DES LOOKS NEUFS, en réponse à `command` ; sans commande : le rattrapage du
// staff. `acquired` : le compte après eux.
[[nodiscard]] ArmoryLookNews News(std::vector<std::uint32_t> item_ids, int acquired,
                                  std::optional<ArmoryCommand> command = ArmoryCommand::kDeposit) {
  ArmoryLookNews news;
  news.item_ids = std::move(item_ids);
  news.acquired = acquired;
  if (command.has_value()) {
    news.answering = ArmoryOrder{.command = *command, .arg = kBagSlot};
  }
  return news;
}

[[nodiscard]] std::vector<std::uint32_t> ShownIds(const ArmoryLookReveals& reveals) {
  std::vector<std::uint32_t> ids;
  for (const moonclient::ArmoryLookRevealed& revealed : reveals.shown()) {
    ids.push_back(revealed.item_id);
  }
  return ids;
}

}  // namespace

TEST_CASE("Révélation : les looks d'un geste qui range entrent, dans l'ordre, avec leur rang") {
  ArmoryLookReveals reveals;
  reveals.Receive(News({kFirstLook, kFirstLook + 1}, 37), kNowMs);
  reveals.Receive(News({kFirstLook + 2}, 38, ArmoryCommand::kSetStore), kNowMs);
  CHECK(ShownIds(reveals) ==
        std::vector<std::uint32_t>{kFirstLook, kFirstLook + 1, kFirstLook + 2});
  REQUIRE(reveals.shown().size() == 3);
  CHECK(reveals.shown()[0].rank == 36);
  CHECK(reveals.shown()[1].rank == 37);
  CHECK(reveals.shown()[2].rank == 38);
  CHECK(reveals.more() == 0);
}

TEST_CASE("Révélation : au-delà du plafond, les suivants se comptent") {
  ArmoryLookReveals reveals;
  std::vector<std::uint32_t> many;
  for (std::uint32_t rank = 0; rank < kArmoryRevealShown + 2; ++rank) {
    many.push_back(kFirstLook + rank);
  }
  reveals.Receive(News(many, static_cast<int>(many.size())), kNowMs);
  CHECK(reveals.shown().size() == kArmoryRevealShown);
  CHECK(reveals.shown().front().item_id == kFirstLook);
  CHECK(reveals.more() == 2);
  CHECK(reveals.all().size() == many.size());
}

TEST_CASE("Révélation : un look n'entre pas deux fois") {
  ArmoryLookReveals reveals;
  reveals.Receive(News({kFirstLook, kFirstLook}, 2), kNowMs);
  reveals.Receive(News({kFirstLook, kFirstLook + 1}, 3), kNowMs + 1);
  CHECK(ShownIds(reveals) == std::vector<std::uint32_t>{kFirstLook, kFirstLook + 1});
  // Le premier garde son heure : son fondu ne repart pas.
  CHECK(reveals.shown()[0].revealed_ms == kNowMs);
}

TEST_CASE("Révélation : un look qu'aucun geste du joueur n'a ouvert n'entre pas") {
  ArmoryLookReveals reveals;
  SECTION("un autre compte de jeu, annoncé avant le verdict d'une ouverture") {
    reveals.Receive(News({kFirstLook}, 1, ArmoryCommand::kOpen), kNowMs);
  }
  SECTION("le rattrapage du staff, sans commande en vol") {
    reveals.Receive(News({kFirstLook}, 1, std::nullopt), kNowMs);
  }
  SECTION("une commande qui ne range pas") {
    reveals.Receive(News({kFirstLook}, 1, ArmoryCommand::kSetPlace), kNowMs);
  }
  CHECK(reveals.empty());
}

TEST_CASE("Révélation : la vignette passe de la silhouette à la couleur, puis tout se ferme") {
  ArmoryLookReveals reveals;
  reveals.Receive(News({kFirstLook}, 1), kNowMs);
  const moonclient::ArmoryLookRevealed& revealed = reveals.shown().front();
  CHECK(ArmoryLookReveals::ColourOf(revealed, kNowMs) == 0.0F);
  CHECK(ArmoryLookReveals::ColourOf(revealed, kNowMs + kArmoryRevealFadeMs / 2) == 0.5F);
  CHECK(ArmoryLookReveals::ColourOf(revealed, kNowMs + kArmoryRevealFadeMs) == 1.0F);
  CHECK(ArmoryLookReveals::ColourOf(revealed, kNowMs + 10 * kArmoryRevealFadeMs) == 1.0F);
  // Une heure plus ancienne que la révélation : la silhouette.
  CHECK(ArmoryLookReveals::ColourOf(revealed, kNowMs - 1) == 0.0F);
  reveals.Close();
  CHECK(reveals.empty());
}
