// LES RÈGLES DU SERVEUR — `ZC_MOONLIGHT_SERVER_RULES 0x0F38`, et ce que la
// session en garde.

#include "ro/net/server_rules.h"

#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/world_update.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/session_settings.h"
#include "ro/sim/world.h"

#include "support/net_frames.h"

using ro::net::ApplyFrame;
using ro::net::FrameOutcome;
using ro::net::ServerRuleKey;
using ro::proto::ZcMoonlightServerRules;
using ro::proto::ZcMoonlightServerRulesEntry;
using ro::sim::SessionSettings;
using ro::test_support::FrameOf;

namespace {

constexpr std::uint32_t kNowMs = 5000;
constexpr std::int32_t kMoonlightViewCells = 18;
constexpr std::int32_t kMoonlightMaxLevel = 350;
constexpr std::int32_t kTeleportHoldMs = 3000;
// La taxe des échoppes de vente que Moonlight désactive, et un seuil propre.
constexpr std::int32_t kNoVendingTax = 0;
constexpr std::int32_t kVendingTaxMinZeny = 50'000'000;
// Une clé que ce client ne connaît pas.
constexpr std::uint16_t kUnknownKey = 77;

[[nodiscard]] ZcMoonlightServerRulesEntry Rule(ServerRuleKey key, std::int32_t value) {
  return ZcMoonlightServerRulesEntry{.key = static_cast<std::uint16_t>(key), .value = value};
}

}  // namespace

TEST_CASE("Règles du serveur : sans paquet, les défauts d'un serveur d'usine", "[net][rules]") {
  const ro::sim::World world;
  CHECK(world.session().view_cells == SessionSettings::kDefaultViewCells);
  CHECK(world.session().homunculus_max_level == SessionSettings::kDefaultHomunculusMaxLevel);
  CHECK(world.session().homunculus_s_max_level == SessionSettings::kDefaultHomunculusSMaxLevel);
  CHECK(world.session().homunculus_teleport_hold_ms ==
        SessionSettings::kDefaultHomunculusTeleportHoldMs);
  CHECK(world.session().vending_tax_permyriad == SessionSettings::kDefaultVendingTaxPermyriad);
  CHECK(world.session().vending_tax_min_zeny == SessionSettings::kDefaultVendingTaxMinZeny);
  CHECK_FALSE(world.session().server_rules_received);
}

TEST_CASE("Règles du serveur : les clés connues se rangent, une inconnue s'ignore",
          "[net][rules]") {
  ro::sim::World world;
  ZcMoonlightServerRules told;
  told.rules = {Rule(ServerRuleKey::kViewCells, kMoonlightViewCells),
                ZcMoonlightServerRulesEntry{.key = kUnknownKey, .value = -1},
                Rule(ServerRuleKey::kHomunculusMaxLevel, kMoonlightMaxLevel),
                Rule(ServerRuleKey::kHomunculusSMaxLevel, kMoonlightMaxLevel),
                Rule(ServerRuleKey::kHomunculusTeleportHoldMs, kTeleportHoldMs),
                Rule(ServerRuleKey::kVendingTaxPermyriad, kNoVendingTax),
                Rule(ServerRuleKey::kVendingTaxMinZeny, kVendingTaxMinZeny)};
  // 🔴 PAR L'AIGUILLAGE ORDINAIRE, comme toute trame du serveur.
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().view_cells == kMoonlightViewCells);
  CHECK(world.session().homunculus_max_level == kMoonlightMaxLevel);
  CHECK(world.session().homunculus_s_max_level == kMoonlightMaxLevel);
  CHECK(world.session().homunculus_teleport_hold_ms == kTeleportHoldMs);
  CHECK(world.session().vending_tax_permyriad == kNoVendingTax);
  CHECK(world.session().vending_tax_min_zeny == kVendingTaxMinZeny);
  // La trame dit que les règles sont là, l'armurerie absente comprise.
  CHECK(world.session().server_rules_received);
  CHECK(world.session().armory_protocol == 0);
}

TEST_CASE("Règles du serveur : la portée du jeu et la plus longue marche se rangent à part",
          "[net][rules]") {
  constexpr std::int32_t kMoonclientViewCells = 40;
  constexpr std::int32_t kGameAreaCells = 18;
  constexpr std::int32_t kMaxWalkSteps = 18;
  ro::sim::World world;
  // Tant que le serveur ne l'a pas dite, la portée du jeu se confond avec la vue.
  CHECK(world.session().GameAreaCells() == world.session().view_cells);
  CHECK(world.session().max_walk_path_steps == SessionSettings::kDefaultMaxWalkPathSteps);
  ZcMoonlightServerRules told;
  told.rules = {Rule(ServerRuleKey::kViewCells, kMoonclientViewCells),
                Rule(ServerRuleKey::kGameAreaCells, kGameAreaCells),
                Rule(ServerRuleKey::kMaxWalkPathSteps, kMaxWalkSteps)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().view_cells == kMoonclientViewCells);
  CHECK(world.session().GameAreaCells() == kGameAreaCells);
  CHECK(world.session().max_walk_path_steps == kMaxWalkSteps);
}

TEST_CASE("Règles du serveur : une valeur hors de son domaine laisse la précédente",
          "[net][rules]") {
  ro::sim::World world;
  ZcMoonlightServerRules told;
  told.rules = {
      Rule(ServerRuleKey::kViewCells, 0), Rule(ServerRuleKey::kHomunculusTeleportHoldMs, -1),
      Rule(ServerRuleKey::kVendingTaxPermyriad, -1),
      Rule(ServerRuleKey::kVendingTaxPermyriad, SessionSettings::kMaxVendingTaxPermyriad + 1),
      Rule(ServerRuleKey::kVendingTaxMinZeny, -1)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().view_cells == SessionSettings::kDefaultViewCells);
  CHECK(world.session().homunculus_teleport_hold_ms ==
        SessionSettings::kDefaultHomunculusTeleportHoldMs);
  CHECK(world.session().vending_tax_permyriad == SessionSettings::kDefaultVendingTaxPermyriad);
  CHECK(world.session().vending_tax_min_zeny == SessionSettings::kDefaultVendingTaxMinZeny);
}

TEST_CASE("Règles du serveur : une longueur fausse rend la trame indécodable", "[net][rules]") {
  ro::sim::World world;
  ZcMoonlightServerRules told;
  told.rules = {Rule(ServerRuleKey::kViewCells, kMoonlightViewCells)};
  std::vector<std::uint8_t> bytes = Encode(told);

  // Un octet de trop : la queue ne tombe plus sur un nombre entier de paires.
  std::vector<std::uint8_t> ragged = bytes;
  ragged.push_back(0);
  ragged[2] = static_cast<std::uint8_t>(ragged.size());
  CHECK(ApplyFrame(FrameOf(ragged), world, kNowMs) == FrameOutcome::kUndecodable);

  // Une longueur annoncée qui contredit la trame.
  std::vector<std::uint8_t> lying = bytes;
  lying[2] = static_cast<std::uint8_t>(lying[2] + 1);
  CHECK(ApplyFrame(FrameOf(lying), world, kNowMs) == FrameOutcome::kUndecodable);

  // Rien n'en a été retenu.
  CHECK(world.session().view_cells == SessionSettings::kDefaultViewCells);
}

TEST_CASE("Règles du serveur : le plafond de la banque se recompose de ses deux moitiés",
          "[net][rules]") {
  // Le plafond du serveur Moonlight, au-delà de ce qu'un `int32` porte, et un
  // plafond dont la moitié basse se lit NÉGATIVE en `int32` : c'est un motif
  // brut, pas un nombre signé.
  constexpr std::int64_t kMoonlightBankZenyMax = 9'999'999'999'999'999;
  constexpr std::int64_t kLowHalfSignBitMax = 0x2'8000'0000;
  constexpr unsigned kBitsPerHalf = 32;
  constexpr std::uint64_t kLowHalfMask = 0xFFFF'FFFFU;
  const auto low_of = [](std::int64_t cap) {
    return static_cast<std::int32_t>(
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(cap) & kLowHalfMask));
  };
  const auto high_of = [](std::int64_t cap) {
    return static_cast<std::int32_t>(
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(cap) >> kBitsPerHalf));
  };
  REQUIRE(low_of(kLowHalfSignBitMax) < 0);

  ro::sim::World world;
  // Sans annonce : le plafond d'un rAthena d'usine.
  CHECK(world.session().bank_zeny_max == SessionSettings::kDefaultBankZenyMax);

  for (const std::int64_t cap : {kMoonlightBankZenyMax, kLowHalfSignBitMax}) {
    // ⚠ L'ORDRE DES DEUX MOITIÉS N'EST PAS FIXÉ : la haute d'abord.
    ZcMoonlightServerRules told;
    told.rules = {Rule(ServerRuleKey::kBankZenyMaxHigh, high_of(cap)),
                  Rule(ServerRuleKey::kViewCells, kMoonlightViewCells),
                  Rule(ServerRuleKey::kBankZenyMaxLow, low_of(cap))};
    REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
    CHECK(world.session().bank_zeny_max == cap);
    CHECK(world.session().view_cells == kMoonlightViewCells);
  }
}

TEST_CASE("Règles du serveur : une moitié seule du plafond de banque s'ignore", "[net][rules]") {
  ro::sim::World world;
  ZcMoonlightServerRules told;
  told.rules = {Rule(ServerRuleKey::kBankZenyMaxLow, 1)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().bank_zeny_max == SessionSettings::kDefaultBankZenyMax);

  // Ni un plafond nul, ni un plafond négatif (bit de signe dans la moitié haute).
  told.rules = {Rule(ServerRuleKey::kBankZenyMaxLow, 0), Rule(ServerRuleKey::kBankZenyMaxHigh, 0)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().bank_zeny_max == SessionSettings::kDefaultBankZenyMax);
  told.rules = {Rule(ServerRuleKey::kBankZenyMaxLow, 0), Rule(ServerRuleKey::kBankZenyMaxHigh, -1)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().bank_zeny_max == SessionSettings::kDefaultBankZenyMax);
}

TEST_CASE("Règles du serveur : le plafond de la poche se recompose, sans toucher à la banque",
          "[net][rules]") {
  // 999 999 999 999 : moitié haute 0xE8, moitié basse 0xD4A50FFF, qui se lit
  // NÉGATIVE en `int32`.
  constexpr std::int64_t kMoonlightZenyMax = 999'999'999'999;
  constexpr std::int32_t kHigh = 0xE8;
  const auto low = static_cast<std::int32_t>(0xD4A5'0FFFU);
  REQUIRE(low < 0);
  REQUIRE(((static_cast<std::int64_t>(kHigh) << 32) | 0xD4A5'0FFFU) == kMoonlightZenyMax);

  ro::sim::World world;
  CHECK(world.session().zeny_max == SessionSettings::kDefaultZenyMax);

  ZcMoonlightServerRules told;
  told.rules = {Rule(ServerRuleKey::kZenyMaxLow, low), Rule(ServerRuleKey::kZenyMaxHigh, kHigh)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().zeny_max == kMoonlightZenyMax);
  // ⚠ LES DEUX PAIRES NE SE MÉLANGENT PAS : la banque garde son défaut.
  CHECK(world.session().bank_zeny_max == SessionSettings::kDefaultBankZenyMax);

  // Une moitié seule, ou un plafond nul, s'ignore : la poche garde l'annonce.
  told.rules = {Rule(ServerRuleKey::kZenyMaxHigh, 1)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().zeny_max == kMoonlightZenyMax);
  told.rules = {Rule(ServerRuleKey::kZenyMaxLow, 0), Rule(ServerRuleKey::kZenyMaxHigh, 0)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().zeny_max == kMoonlightZenyMax);
}

TEST_CASE("Règles du serveur : la plus grande pile d'un objet", "[net][rules]") {
  constexpr std::int32_t kMoonlightItemAmountMax = 99'999;
  ro::sim::World world;
  CHECK(world.session().item_amount_max == SessionSettings::kDefaultItemAmountMax);

  ZcMoonlightServerRules told;
  told.rules = {Rule(ServerRuleKey::kItemAmountMax, kMoonlightItemAmountMax)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().item_amount_max == kMoonlightItemAmountMax);

  // Un plafond nul ou négatif ne veut rien dire : le précédent reste.
  told.rules = {Rule(ServerRuleKey::kItemAmountMax, 0)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  told.rules = {Rule(ServerRuleKey::kItemAmountMax, -1)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().item_amount_max == kMoonlightItemAmountMax);
}

TEST_CASE("Règles du serveur : la plus grande pile du coffre de compte", "[net][rules]") {
  constexpr std::int32_t kMoonlightItemAmountMax = 99'999;
  constexpr std::int32_t kMoonlightStorageAmountMax = 9'999'999;
  ro::sim::World world;
  // Non dite : le coffre suit la pile du sac.
  CHECK(world.session().storage_amount_max == 0);
  CHECK(world.session().StorageAmountMax() == SessionSettings::kDefaultItemAmountMax);

  ZcMoonlightServerRules told;
  told.rules = {Rule(ServerRuleKey::kItemAmountMax, kMoonlightItemAmountMax)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().StorageAmountMax() == kMoonlightItemAmountMax);

  told.rules = {Rule(ServerRuleKey::kStorageAmountMax, kMoonlightStorageAmountMax)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().StorageAmountMax() == kMoonlightStorageAmountMax);
  // Le sac garde la sienne.
  CHECK(world.session().item_amount_max == kMoonlightItemAmountMax);

  // Nul ou négatif : ignoré.
  told.rules = {Rule(ServerRuleKey::kStorageAmountMax, 0)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  told.rules = {Rule(ServerRuleKey::kStorageAmountMax, -1)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().StorageAmountMax() == kMoonlightStorageAmountMax);
}

TEST_CASE("Règles du serveur : le poids des pièces jointes d'un courrier", "[net][rules]") {
  constexpr std::int32_t kMoonlightMailWeight = 2000;
  ro::sim::World world;
  CHECK(world.session().mail_attachment_weight_max == 0);

  ZcMoonlightServerRules told;
  told.rules = {Rule(ServerRuleKey::kMailAttachmentWeightMax, kMoonlightMailWeight)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().mail_attachment_weight_max == kMoonlightMailWeight);

  // Négatif : ignoré. Zéro : le serveur ne limite plus rien, et il se garde.
  told.rules = {Rule(ServerRuleKey::kMailAttachmentWeightMax, -1)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().mail_attachment_weight_max == kMoonlightMailWeight);
  told.rules = {Rule(ServerRuleKey::kMailAttachmentWeightMax, 0)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().mail_attachment_weight_max == 0);
}

TEST_CASE("Règles du serveur : le sac de quête se pose par sa paire, dans le sac du monde",
          "[net][rules]") {
  // Le serveur Moonlight : la place 202 ouvre quatre cents places de quête.
  constexpr std::int32_t kFirstQuestSlot = 202;
  constexpr std::int32_t kQuestSlots = 400;
  constexpr std::uint16_t kLastOrdinarySlot = 201;
  ro::sim::World world;
  // Sans annonce : pas de sac de quête.
  CHECK(world.inventory().quest_capacity() == 0);
  CHECK_FALSE(world.inventory().InQuestBag(static_cast<std::uint16_t>(kFirstQuestSlot)));

  // ⚠ L'ORDRE DES DEUX CLÉS N'EST PAS FIXÉ : le nombre de places d'abord.
  ZcMoonlightServerRules told;
  told.rules = {Rule(ServerRuleKey::kQuestBagSlots, kQuestSlots),
                Rule(ServerRuleKey::kViewCells, kMoonlightViewCells),
                Rule(ServerRuleKey::kQuestBagFirstSlot, kFirstQuestSlot)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.inventory().quest_capacity() == kQuestSlots);
  CHECK(world.inventory().InQuestBag(static_cast<std::uint16_t>(kFirstQuestSlot)));
  CHECK_FALSE(world.inventory().InQuestBag(kLastOrdinarySlot));
  CHECK(world.session().view_cells == kMoonlightViewCells);
}

TEST_CASE("Règles du serveur : une paire incomplète ou insensée laisse le sac de quête",
          "[net][rules]") {
  constexpr std::int32_t kFirstQuestSlot = 202;
  constexpr std::int32_t kQuestSlots = 400;
  // Un numéro de case tient sur seize bits : au-delà, ce n'en est pas un.
  constexpr std::int32_t kBeyondAnySlot = 70'000;
  ro::sim::World world;
  ZcMoonlightServerRules told;
  told.rules = {Rule(ServerRuleKey::kQuestBagFirstSlot, kFirstQuestSlot),
                Rule(ServerRuleKey::kQuestBagSlots, kQuestSlots)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  REQUIRE(world.inventory().quest_capacity() == kQuestSlots);

  const auto kept = [&world, &told](ZcMoonlightServerRulesEntry one,
                                    ZcMoonlightServerRulesEntry two) {
    told.rules = {one, two};
    REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
    return world.inventory().quest_capacity() == kQuestSlots &&
           world.inventory().InQuestBag(static_cast<std::uint16_t>(kFirstQuestSlot));
  };
  // Une clé seule : l'autre moitié manque.
  told.rules = {Rule(ServerRuleKey::kQuestBagSlots, 1)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.inventory().quest_capacity() == kQuestSlots);
  // Un nombre de places négatif, une première place nulle, négative ou hors
  // d'un numéro de case.
  CHECK(kept(Rule(ServerRuleKey::kQuestBagFirstSlot, kFirstQuestSlot),
             Rule(ServerRuleKey::kQuestBagSlots, -1)));
  CHECK(kept(Rule(ServerRuleKey::kQuestBagFirstSlot, 0),
             Rule(ServerRuleKey::kQuestBagSlots, kQuestSlots)));
  CHECK(kept(Rule(ServerRuleKey::kQuestBagFirstSlot, -1),
             Rule(ServerRuleKey::kQuestBagSlots, kQuestSlots)));
  CHECK(kept(Rule(ServerRuleKey::kQuestBagFirstSlot, kBeyondAnySlot),
             Rule(ServerRuleKey::kQuestBagSlots, kQuestSlots)));

  // ⚠ ZÉRO PLACE SE GARDE : le serveur dit qu'il n'a plus de sac de quête.
  told.rules = {Rule(ServerRuleKey::kQuestBagFirstSlot, kFirstQuestSlot),
                Rule(ServerRuleKey::kQuestBagSlots, 0)};
  REQUIRE(ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.inventory().quest_capacity() == 0);
  CHECK_FALSE(world.inventory().InQuestBag(static_cast<std::uint16_t>(kFirstQuestSlot)));
}
