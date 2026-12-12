// L'AFFINAGE PAR PNJ, MIS EN SCÈNE : les boucles de chaque état, les sons du
// marteau et du résultat, le fond de chaque image ; puis ce que la vue montre.

#include "game/npc_refine_scene.h"

#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/inventory.h"
#include "ro/sim/npc_refine.h"

#include "game/npc_refine_view.h"

using moonclient::NpcRefineCues;
using moonclient::NpcRefineScene;
using ro::ui::RefinePhase;

namespace {

constexpr std::uint32_t kFrameMs = 100;

// Avance d'une image, et rend ses sons.
NpcRefineCues Step(NpcRefineScene& scene, std::uint32_t& now_ms) {
  now_ms += kFrameMs;
  return scene.Advance(now_ms);
}

}  // namespace

TEST_CASE("Affinage, scène : une image par cent millisecondes, pas plus", "[app][npc_refine]") {
  NpcRefineScene scene;
  scene.Enter(RefinePhase::kWait, 1000);
  static_cast<void>(scene.Advance(1050));
  CHECK(scene.frame() == 0);
  static_cast<void>(scene.Advance(1100));
  CHECK(scene.frame() == 1);
}

TEST_CASE("Affinage, scène : l'attente boucle, la pièce prête s'arrête", "[app][npc_refine]") {
  NpcRefineScene scene;
  std::uint32_t now_ms = 0;
  scene.Enter(RefinePhase::kWait, now_ms);
  for (int step = 0; step < 4; ++step) {
    static_cast<void>(Step(scene, now_ms));
  }
  CHECK(scene.frame() == 0);

  scene.Enter(RefinePhase::kReady, now_ms);
  for (int step = 0; step < 10; ++step) {
    static_cast<void>(Step(scene, now_ms));
  }
  CHECK(scene.frame() == 2);
}

TEST_CASE("Affinage, scène : le marteau sonne aux images 7 et 12, puis le résultat",
          "[app][npc_refine]") {
  NpcRefineScene scene;
  std::uint32_t now_ms = 0;
  scene.Work(RefinePhase::kSucceeded, now_ms);
  int first = 0;
  int second = 0;
  int success = 0;
  int over = 0;
  int over_at = -1;
  for (int step = 1; step <= 14; ++step) {
    const NpcRefineCues cues = Step(scene, now_ms);
    if (cues.hammer_first) {
      ++first;
      CHECK(step == 7);
    }
    if (cues.hammer_second) {
      ++second;
      CHECK(step == 12);
    }
    success += cues.success ? 1 : 0;
    CHECK_FALSE(cues.failure);
    if (cues.work_over) {
      ++over;
      over_at = step;
    }
  }
  CHECK(first == 1);
  CHECK(second == 1);
  CHECK(success == 1);
  CHECK(over == 1);
  CHECK(over_at == 14);
  CHECK(scene.phase() == RefinePhase::kSucceeded);
  CHECK(scene.frame() == 0);
}

TEST_CASE("Affinage, scène : un échec sonne l'échec et boucle sur ses dernières images",
          "[app][npc_refine]") {
  NpcRefineScene scene;
  std::uint32_t now_ms = 0;
  scene.Work(RefinePhase::kBroken, now_ms);
  bool failure = false;
  for (int step = 0; step < 14; ++step) {
    failure = Step(scene, now_ms).failure || failure;
  }
  CHECK(failure);
  CHECK(scene.phase() == RefinePhase::kBroken);
  for (int step = 0; step < 20; ++step) {
    static_cast<void>(Step(scene, now_ms));
  }
  CHECK(scene.frame() == 18);
  static_cast<void>(Step(scene, now_ms));
  CHECK(scene.frame() == 19);
}

TEST_CASE("Affinage, scène : la réussite boucle sur ses quatre dernières images",
          "[app][npc_refine]") {
  NpcRefineScene scene;
  std::uint32_t now_ms = 0;
  scene.Enter(RefinePhase::kSucceeded, now_ms);
  for (int step = 0; step < 17; ++step) {
    static_cast<void>(Step(scene, now_ms));
  }
  CHECK(scene.frame() == 13);
}

TEST_CASE("Affinage, scène : le fond de chaque état", "[app][npc_refine]") {
  using moonclient::NpcRefineBackground;
  CHECK(NpcRefineBackground(RefinePhase::kWait, 3, false, false) ==
        "refining_renewal\\bg_refining_wait_03.bmp");
  CHECK(NpcRefineBackground(RefinePhase::kReady, 2, true, false) ==
        "refining_renewal\\bg_refininga_ready_02.bmp");
  CHECK(NpcRefineBackground(RefinePhase::kReady, 0, false, true) ==
        "refining_renewal\\bg_refiningb_ready_00.bmp");
  CHECK(NpcRefineBackground(RefinePhase::kWork, 8, false, true) ==
        "refining_renewal\\bg_refininga_process_08.bmp");
  CHECK(NpcRefineBackground(RefinePhase::kWork, 9, false, true) ==
        "refining_renewal\\bg_refining_process_09.bmp");
  CHECK(NpcRefineBackground(RefinePhase::kSucceeded, 16, false, false) ==
        "refining_renewal\\bg_refining_success_16.bmp");
  CHECK(NpcRefineBackground(RefinePhase::kDowngraded, 19, false, false) ==
        "refining_renewal\\bg_refining_fail_19.bmp");
}

TEST_CASE("Affinage, vue : les lignes du chat nomment la pièce et ses niveaux",
          "[app][npc_refine]") {
  using ro::sim::NpcRefineOutcome;
  using ro::sim::NpcRefineResult;
  const NpcRefineOutcome up{.result = NpcRefineResult::kSucceeded,
                            .client_slot = 12,
                            .item_id = 1116,
                            .level_before_known = true,
                            .level_before = 7,
                            .level_after = 8};
  CHECK(moonclient::NpcRefineResultLine(up, "Sword") == "Affinage réussi : Sword, +7 -> +8.");
  NpcRefineOutcome script = up;
  script.level_before_known = false;
  CHECK(moonclient::NpcRefineResultLine(script, "Sword") ==
        "Affinage réussi : Sword, désormais +8.");
  NpcRefineOutcome broken = up;
  broken.result = NpcRefineResult::kBroken;
  CHECK(moonclient::NpcRefineResultLine(broken, "Sword") ==
        "Affinage échoué : Sword a été détruite.");
}

TEST_CASE("Affinage, vue : la liste des pièces et leurs refus", "[app][npc_refine]") {
  using ro::sim::InventoryItem;
  ro::sim::Inventory bag;
  bag.Put(InventoryItem{.client_slot = 12,
                        .item_id = 1116,
                        .type = ro::sim::kRefineWeaponType,
                        .amount = 1,
                        .wearable_at = 2,
                        .worn_at = 2,
                        .identified = true});
  bag.Put(InventoryItem{.client_slot = 13,
                        .item_id = 2101,
                        .type = ro::sim::kRefineArmorType,
                        .amount = 1,
                        .wearable_at = 32,
                        .identified = true});
  bag.Put(InventoryItem{.client_slot = 14, .item_id = 501, .type = 0, .amount = 3});
  ro::sim::NpcRefine refine;
  refine.TellOpening();
  const moonclient::NpcRefineLooks looks{
      .name_of_held = [](const InventoryItem& item) { return std::to_string(item.item_id); },
      .name_of_id = [](std::uint32_t item_id) { return std::to_string(item_id); },
      .icon_of = [](std::uint32_t) { return ro::ui::SkinImage{}; },
      .art_of = [](std::string_view) { return ro::ui::SkinImage{}; },
      .grade_badge_of = [](std::uint8_t) { return ro::ui::SkinImage{}; },
      .refineable = [](std::uint32_t) { return true; }};
  moonclient::NpcRefineViewComposer composer;
  const ro::ui::NpcRefineView& view = composer.Compose(
      moonclient::NpcRefineFacts{.refine = refine, .inventory = bag, .looks = looks});
  // L'objet qui ne se porte pas n'est pas listé ; la pièce portée vient après.
  REQUIRE(view.pieces.size() == 2);
  CHECK(view.pieces[0].client_slot == 13);
  CHECK(view.pieces[0].refusal.empty());
  CHECK(view.pieces[1].client_slot == 12);
  CHECK_FALSE(view.pieces[1].refusal.empty());
  CHECK(view.phase == RefinePhase::kWait);
  CHECK_FALSE(view.refine_lit);

  // SUR L'ÉCRAN D'UN RÉSULTAT, aucune pièce ne se pose : il faut revenir en arrière.
  const ro::ui::NpcRefineView& after = composer.Compose(moonclient::NpcRefineFacts{
      .refine = refine, .inventory = bag, .looks = looks, .phase = RefinePhase::kSucceeded});
  REQUIRE(after.pieces.size() == 2);
  for (const ro::ui::RefinePieceView& row : after.pieces) {
    CHECK_FALSE(row.refusal.empty());
  }
}

TEST_CASE("Affinage, étage : une pièce ne se pose qu'avant la tentative", "[app][npc_refine]") {
  using moonclient::NpcRefineMayChoose;
  CHECK(NpcRefineMayChoose(RefinePhase::kWait));
  CHECK(NpcRefineMayChoose(RefinePhase::kReady));
  CHECK_FALSE(NpcRefineMayChoose(RefinePhase::kWork));
  CHECK_FALSE(NpcRefineMayChoose(RefinePhase::kSucceeded));
  CHECK_FALSE(NpcRefineMayChoose(RefinePhase::kFailed));
  CHECK_FALSE(NpcRefineMayChoose(RefinePhase::kDowngraded));
  CHECK_FALSE(NpcRefineMayChoose(RefinePhase::kBroken));
}

TEST_CASE("Affinage, étage : la demande vise la pièce montrée", "[app][npc_refine]") {
  using moonclient::NpcRefineShownSlot;
  constexpr std::uint16_t kPosed = 12;
  constexpr std::uint16_t kShown = 13;
  // PRÊTE : la pièce posée.
  CHECK(NpcRefineShownSlot(RefinePhase::kReady, kPosed, kShown) == kPosed);
  // 🔴 APRÈS UN RÉSULTAT : la pièce de l'écran, même si une autre est choisie.
  CHECK(NpcRefineShownSlot(RefinePhase::kSucceeded, kPosed, kShown) == kShown);
  CHECK(NpcRefineShownSlot(RefinePhase::kDowngraded, kPosed, kShown) == kShown);
  // Pendant le travail ou sans pièce, aucune demande.
  CHECK_FALSE(NpcRefineShownSlot(RefinePhase::kWork, kPosed, kShown).has_value());
  CHECK_FALSE(NpcRefineShownSlot(RefinePhase::kWait, kPosed, kShown).has_value());
}
