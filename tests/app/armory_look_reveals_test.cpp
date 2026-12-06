// LA FILE DU PANNEAU DE RÉVÉLATION, seule : ce qui y entre, dans quel ordre,
// combien s'en montrent, et le fondu de chacun.

#include "items/armory_look_reveals.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/armory.h"

#include "items/armory_words.h"

using moonclient::ArmoryLookReveals;
using moonclient::kArmoryRevealFadeMs;
using moonclient::kArmoryRevealHeld;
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

[[nodiscard]] std::string NameOf(std::uint32_t item_id) {
  return "Look " + std::to_string(item_id);
}

// Les reçoit, chacun nommé comme le bureau le ferait.
void Take(ArmoryLookReveals& reveals, const ArmoryLookNews& news, std::uint32_t now_ms) {
  std::vector<std::string> names;
  for (const std::uint32_t item_id : news.item_ids) {
    names.push_back(NameOf(item_id));
  }
  reveals.Receive(news, names, now_ms);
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
  Take(reveals, News({kFirstLook, kFirstLook + 1}, 37), kNowMs);
  Take(reveals, News({kFirstLook + 2}, 38, ArmoryCommand::kSetStore), kNowMs);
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
  Take(reveals, News(many, static_cast<int>(many.size())), kNowMs);
  CHECK(reveals.shown().size() == kArmoryRevealShown);
  CHECK(reveals.shown().front().item_id == kFirstLook);
  CHECK(reveals.more() == 2);
  CHECK(reveals.all().size() == many.size());
}

TEST_CASE("Révélation : la file garde ses noms jusqu'à son plafond, puis compte") {
  ArmoryLookReveals reveals;
  std::vector<std::uint32_t> many;
  constexpr std::size_t kBeyond = 3;
  for (std::uint32_t rank = 0; rank < kArmoryRevealHeld + kBeyond; ++rank) {
    many.push_back(kFirstLook + rank);
  }
  const std::uint32_t before = reveals.revision();
  Take(reveals, News(many, static_cast<int>(many.size())), kNowMs);
  CHECK(reveals.revision() != before);
  REQUIRE(reveals.all().size() == kArmoryRevealHeld);
  CHECK(reveals.all().front().name == NameOf(kFirstLook));
  CHECK(reveals.all().back().name == NameOf(many[kArmoryRevealHeld - 1]));
  CHECK(reveals.untold() == kBeyond);
  CHECK(reveals.more() == static_cast<int>(many.size() - kArmoryRevealShown));
  // Un look déjà gardé ne change rien, pas même la révision.
  const std::uint32_t settled = reveals.revision();
  Take(reveals, News({kFirstLook}, static_cast<int>(many.size())), kNowMs + 1);
  CHECK(reveals.revision() == settled);
  reveals.Close();
  CHECK(reveals.untold() == 0);
  CHECK(reveals.more() == 0);
  CHECK(reveals.revision() != settled);
}

TEST_CASE("Révélation : la phrase compte les looks que la file n'a plus nommés") {
  const std::vector<std::string> names = {"A", "B", "C", "D"};
  CHECK(moonclient::ArmoryLooksOpenedNotice(names, 5).text ==
        "Looks ouverts : A, B, C et 6 autres. Les costumes sont rangés dans l'armurerie (onglet "
        "Pièces).");
  // Un seul nom, mais d'autres comptés : la phrase est au pluriel.
  const std::vector<std::string> one = {"A"};
  CHECK(moonclient::ArmoryLooksOpenedNotice(one, 2).text ==
        "Looks ouverts : A et 2 autres. Les costumes sont rangés dans l'armurerie (onglet "
        "Pièces).");
}

TEST_CASE("Révélation : un look n'entre pas deux fois") {
  ArmoryLookReveals reveals;
  Take(reveals, News({kFirstLook, kFirstLook}, 2), kNowMs);
  Take(reveals, News({kFirstLook, kFirstLook + 1}, 3), kNowMs + 1);
  CHECK(ShownIds(reveals) == std::vector<std::uint32_t>{kFirstLook, kFirstLook + 1});
  // Le premier garde son heure : son fondu ne repart pas.
  CHECK(reveals.shown()[0].revealed_ms == kNowMs);
}

TEST_CASE("Révélation : un look qu'aucun geste du joueur n'a ouvert n'entre pas") {
  ArmoryLookReveals reveals;
  SECTION("un autre compte de jeu, annoncé avant le verdict d'une ouverture") {
    Take(reveals, News({kFirstLook}, 1, ArmoryCommand::kOpen), kNowMs);
  }
  SECTION("le rattrapage du staff, sans commande en vol") {
    Take(reveals, News({kFirstLook}, 1, std::nullopt), kNowMs);
  }
  SECTION("une commande qui ne range pas") {
    Take(reveals, News({kFirstLook}, 1, ArmoryCommand::kSetPlace), kNowMs);
  }
  CHECK(reveals.empty());
}

TEST_CASE("Révélation : la vignette passe de la silhouette à la couleur, puis tout se ferme") {
  ArmoryLookReveals reveals;
  Take(reveals, News({kFirstLook}, 1), kNowMs);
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
