// L'AFFINAGE PAR PNJ : les pièces que le serveur admet, la proposition qui ne vaut
// que pour la pièce choisie, l'attente, et la demande jugée contre le sac et la
// bourse.

#include "ro/sim/npc_refine.h"

#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/craft_effect.h"
#include "ro/sim/inventory.h"

using ro::sim::Inventory;
using ro::sim::InventoryItem;
using ro::sim::NpcRefine;
using ro::sim::NpcRefineAttempt;
using ro::sim::NpcRefineCheck;
using ro::sim::NpcRefineMaterial;
using ro::sim::NpcRefineOffer;
using ro::sim::NpcRefineOutcome;
using ro::sim::NpcRefineRefusal;
using ro::sim::NpcRefineResult;

namespace {

constexpr std::uint16_t kSwordSlot = 12;
constexpr std::uint16_t kShieldSlot = 13;
constexpr std::uint16_t kOreSlot = 20;
constexpr std::uint16_t kBlessingSlot = 21;
constexpr std::uint32_t kSwordId = 1116;
constexpr std::uint32_t kShieldId = 2101;
constexpr std::uint32_t kOridecon = 984;
constexpr std::uint32_t kHdOridecon = 6240;
constexpr std::uint32_t kWeaponPlace = 2;
constexpr std::int64_t kOreZeny = 20000;
constexpr bool kRefineable = true;

[[nodiscard]] InventoryItem Sword() {
  return InventoryItem{.client_slot = kSwordSlot,
                       .item_id = kSwordId,
                       .type = ro::sim::kRefineWeaponType,
                       .amount = 1,
                       .wearable_at = kWeaponPlace,
                       .refine_level = 7,
                       .identified = true};
}

[[nodiscard]] Inventory Bag(std::int32_t ore = 1, std::int32_t blessings = 0) {
  Inventory bag;
  bag.Put(Sword());
  InventoryItem shield = Sword();
  shield.client_slot = kShieldSlot;
  shield.item_id = kShieldId;
  bag.Put(shield);
  if (ore > 0) {
    bag.Put(InventoryItem{.client_slot = kOreSlot, .item_id = kOridecon, .type = 3, .amount = ore});
  }
  if (blessings > 0) {
    bag.Put(InventoryItem{.client_slot = kBlessingSlot,
                          .item_id = ro::sim::kBlacksmithBlessingId,
                          .type = 3,
                          .amount = blessings});
  }
  return bag;
}

[[nodiscard]] NpcRefineOffer Offer(std::uint16_t slot = kSwordSlot, std::uint32_t blessing = 0) {
  return NpcRefineOffer{
      .client_slot = slot,
      .blessing_needed = blessing,
      .materials = {NpcRefineMaterial{.item_id = kOridecon, .chance_percent = 40, .zeny = kOreZeny},
                    NpcRefineMaterial{.item_id = kHdOridecon, .chance_percent = 40, .zeny = 0}}};
}

[[nodiscard]] NpcRefine Offered(std::uint32_t blessing = 0) {
  NpcRefine refine;
  refine.TellOpening();
  REQUIRE(refine.Choose(kSwordSlot));
  REQUIRE(refine.TakeSelection() == kSwordSlot);
  refine.TellOffer(Offer(kSwordSlot, blessing));
  REQUIRE(refine.offer().has_value());
  return refine;
}

constexpr NpcRefineAttempt kOriAttempt{.client_slot = kSwordSlot, .material_id = kOridecon};

}  // namespace

TEST_CASE("Affinage : une pièce se juge comme le serveur la jugerait", "[sim][npc_refine]") {
  CHECK(JudgeRefinePiece(Sword(), kRefineable) == NpcRefineRefusal::kNone);

  InventoryItem worn = Sword();
  worn.worn_at = kWeaponPlace;
  CHECK(JudgeRefinePiece(worn, kRefineable) == NpcRefineRefusal::kWorn);

  InventoryItem unknown = Sword();
  unknown.identified = false;
  CHECK(JudgeRefinePiece(unknown, kRefineable) == NpcRefineRefusal::kUnidentified);

  InventoryItem broken = Sword();
  broken.damaged = true;
  CHECK(JudgeRefinePiece(broken, kRefineable) == NpcRefineRefusal::kDamaged);

  CHECK(JudgeRefinePiece(Sword(), false) == NpcRefineRefusal::kNotRefinable);

  InventoryItem top = Sword();
  top.refine_level = ro::sim::kRefineCap;
  CHECK(JudgeRefinePiece(top, kRefineable) == NpcRefineRefusal::kAtCap);

  InventoryItem potion = Sword();
  potion.type = 0;
  potion.wearable_at = 0;
  CHECK(JudgeRefinePiece(potion, kRefineable) == NpcRefineRefusal::kNotEquipment);
}

TEST_CASE("Affinage : la proposition d'une autre pièce s'oublie", "[sim][npc_refine]") {
  NpcRefine refine;
  refine.TellOpening();
  REQUIRE(refine.Choose(kSwordSlot));
  refine.TellOffer(Offer(kShieldSlot));
  CHECK_FALSE(refine.offer().has_value());
  refine.TellOffer(Offer(kSwordSlot));
  CHECK(refine.offer().has_value());
}

TEST_CASE("Affinage : la sélection part une fois par choix", "[sim][npc_refine]") {
  NpcRefine refine;
  CHECK_FALSE(refine.Choose(kSwordSlot));
  refine.TellOpening();
  REQUIRE(refine.Choose(kSwordSlot));
  CHECK(refine.TakeSelection() == kSwordSlot);
  CHECK_FALSE(refine.TakeSelection().has_value());
  // Reposer la même pièce la redemande.
  REQUIRE(refine.Choose(kSwordSlot));
  CHECK(refine.TakeSelection() == kSwordSlot);
}

TEST_CASE("Affinage : en attente, aucun choix ne passe", "[sim][npc_refine]") {
  NpcRefine refine = Offered();
  refine.MarkRequestSent();
  CHECK_FALSE(refine.Choose(kShieldSlot));
  CHECK(refine.chosen_slot() == kSwordSlot);
}

TEST_CASE("Affinage : le résultat de la pièce choisie clôt l'attente", "[sim][npc_refine]") {
  NpcRefine refine = Offered();
  refine.MarkRequestSent();
  // UN AFFINAGE PAR SCRIPT D'UNE AUTRE PIÈCE ne répond pas à la demande.
  refine.TellResult(
      NpcRefineOutcome{.result = NpcRefineResult::kSucceeded, .client_slot = kShieldSlot});
  CHECK(refine.waiting());
  CHECK(refine.offer().has_value());
  CHECK(refine.result_seq() == 1);

  refine.TellResult(NpcRefineOutcome{.result = NpcRefineResult::kDowngraded,
                                     .client_slot = kSwordSlot,
                                     .level_before_known = true,
                                     .level_before = 7,
                                     .level_after = 6});
  CHECK_FALSE(refine.waiting());
  CHECK_FALSE(refine.offer().has_value());
  CHECK(refine.outcome().result == NpcRefineResult::kDowngraded);
  CHECK(refine.outcome().level_after == 6);
  CHECK(refine.result_seq() == 2);
}

TEST_CASE("Affinage : une attente relâchée redemande la proposition", "[sim][npc_refine]") {
  NpcRefine refine = Offered();
  refine.MarkRequestSent();
  refine.TellZenyRefused();
  CHECK_FALSE(refine.waiting());
  CHECK_FALSE(refine.offer().has_value());
  CHECK(refine.zeny_refused_seq() == 1);
  CHECK(refine.TakeSelection() == kSwordSlot);
}

TEST_CASE("Affinage : la fermeture du joueur se dit une fois", "[sim][npc_refine]") {
  NpcRefine refine = Offered();
  refine.Close();
  CHECK_FALSE(refine.open());
  CHECK(refine.TakeFarewell());
  CHECK_FALSE(refine.TakeFarewell());

  NpcRefine moved = Offered();
  moved.CloseSilently();
  CHECK_FALSE(moved.open());
  CHECK_FALSE(moved.TakeFarewell());

  // UNE OUVERTURE PROUVE QUE LE SERVEUR A RÉARMÉ : la fermeture due tombe.
  NpcRefine reopened = Offered();
  reopened.Close();
  reopened.TellOpening();
  CHECK_FALSE(reopened.TakeFarewell());
  CHECK_FALSE(reopened.chosen_slot().has_value());
}

TEST_CASE("Affinage : la demande se juge en entier", "[sim][npc_refine]") {
  const Inventory bag = Bag();
  NpcRefine refine = Offered();
  CHECK(CheckNpcRefineRequest(refine, kOriAttempt, bag, kOreZeny, kRefineable).passed());

  SECTION("la pièce montrée n'est plus la choisie") {
    NpcRefineAttempt other = kOriAttempt;
    other.client_slot = kShieldSlot;
    CHECK(CheckNpcRefineRequest(refine, other, bag, kOreZeny, kRefineable).refusal ==
          NpcRefineRefusal::kChoiceChanged);
  }
  SECTION("pas assez de zenys") {
    CHECK(CheckNpcRefineRequest(refine, kOriAttempt, bag, kOreZeny - 1, kRefineable).refusal ==
          NpcRefineRefusal::kNotEnoughZeny);
  }
  SECTION("un minerai que le serveur n'offre pas") {
    NpcRefineAttempt elu = kOriAttempt;
    elu.material_id = 985;
    CHECK(CheckNpcRefineRequest(refine, elu, bag, kOreZeny, kRefineable).refusal ==
          NpcRefineRefusal::kNoSuchMaterial);
  }
  SECTION("un minerai offert mais absent du sac") {
    NpcRefineAttempt hd = kOriAttempt;
    hd.material_id = kHdOridecon;
    const NpcRefineCheck check = CheckNpcRefineRequest(refine, hd, bag, kOreZeny, kRefineable);
    CHECK(check.refusal == NpcRefineRefusal::kMissingMaterial);
    CHECK(check.item_id == kHdOridecon);
  }
  SECTION("la bénédiction, à un niveau qui ne la prend pas") {
    NpcRefineAttempt blessed = kOriAttempt;
    blessed.blessing = true;
    CHECK(CheckNpcRefineRequest(refine, blessed, bag, kOreZeny, kRefineable).refusal ==
          NpcRefineRefusal::kBlessingUnused);
  }
  SECTION("aucun minerai choisi") {
    NpcRefineAttempt none = kOriAttempt;
    none.material_id = 0;
    CHECK(CheckNpcRefineRequest(refine, none, bag, kOreZeny, kRefineable).refusal ==
          NpcRefineRefusal::kNothingSelected);
  }
  SECTION("en attente") {
    refine.MarkRequestSent();
    CHECK(CheckNpcRefineRequest(refine, kOriAttempt, bag, kOreZeny, kRefineable).refusal ==
          NpcRefineRefusal::kWaiting);
  }
}

TEST_CASE("Affinage : la bénédiction exigée se compte sur la première pile", "[sim][npc_refine]") {
  NpcRefine refine = Offered(2);
  NpcRefineAttempt blessed = kOriAttempt;
  blessed.blessing = true;
  CHECK(CheckNpcRefineRequest(refine, blessed, Bag(1, 1), kOreZeny, kRefineable).refusal ==
        NpcRefineRefusal::kMissingBlessing);
  CHECK(CheckNpcRefineRequest(refine, blessed, Bag(1, 2), kOreZeny, kRefineable).passed());
}

TEST_CASE("Affinage : une proposition vide refuse toute demande", "[sim][npc_refine]") {
  NpcRefine refine;
  refine.TellOpening();
  REQUIRE(refine.Choose(kSwordSlot));
  refine.TellOffer(NpcRefineOffer{.client_slot = kSwordSlot});
  CHECK(CheckNpcRefineRequest(refine, kOriAttempt, Bag(), kOreZeny, kRefineable).refusal ==
        NpcRefineRefusal::kNoMaterial);
}

TEST_CASE("Affinage : chaque minerai dit ce qu'un échec coûte", "[sim][npc_refine]") {
  using ro::sim::RefineFailureRisk;
  CHECK(ro::sim::RefineFailureRiskOf(kOridecon) == RefineFailureRisk::kVanishes);
  CHECK(ro::sim::RefineFailureRiskOf(kHdOridecon) == RefineFailureRisk::kDowngrades);
  CHECK(ro::sim::RefineFailureRiskOf(6224) == RefineFailureRisk::kVanishesOrDowngrades);
  CHECK(ro::sim::RefineFailureRiskOf(512) == RefineFailureRisk::kUnknown);
}

TEST_CASE("Affinage : l'effet qu'un résultat sème sur le joueur", "[sim][npc_refine]") {
  // Upgrade Weapon et les affineurs par script n'ont pas de fenêtre : le
  // résultat paraît sur le personnage. L'échec sans perte n'y montre rien.
  CHECK(ro::sim::RefineResultEffectId(NpcRefineResult::kSucceeded) ==
        ro::sim::kRefineSucceededEffect);
  CHECK(ro::sim::RefineResultEffectId(NpcRefineResult::kBroken) == ro::sim::kRefineFailedEffect);
  CHECK(ro::sim::RefineResultEffectId(NpcRefineResult::kDowngraded) ==
        ro::sim::kRefineFailedEffect);
  CHECK(ro::sim::RefineResultEffectId(NpcRefineResult::kFailed) == 0);
}
