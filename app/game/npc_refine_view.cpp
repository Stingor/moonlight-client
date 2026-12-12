// L'affinage par PNJ vu par la fenêtre. Voir l'en-tête.

#include "game/npc_refine_view.h"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "ro/core/i18n.h"
#include "ro/core/printed.h"
#include "ro/sim/item_reform.h"
#include "ro/ui/trade_widgets.h"

#include "game/npc_refine_scene.h"

namespace moonclient {
namespace {

using ro::core::Printed;
using ro::core::Tr;
using ro::sim::InventoryItem;
using ro::sim::NpcRefineRefusal;
using ro::sim::NpcRefineResult;
using ro::ui::RefinePhase;

constexpr std::string_view kFolder = "refining_renewal\\";

[[nodiscard]] bool IsResult(RefinePhase phase) noexcept {
  return phase == RefinePhase::kSucceeded || phase == RefinePhase::kFailed ||
         phase == RefinePhase::kDowngraded || phase == RefinePhase::kBroken;
}

[[nodiscard]] bool IsEquipment(const InventoryItem& item) noexcept {
  return (item.type == ro::sim::kRefineArmorType || item.type == ro::sim::kRefineWeaponType) &&
         item.wearable_at != 0;
}

[[nodiscard]] std::string Leaf(std::string_view name) {
  std::string leaf(kFolder);
  leaf += name;
  return leaf;
}

}  // namespace

std::string NpcRefineRefusalText(NpcRefineRefusal refusal, std::string_view item_name) {
  switch (refusal) {
    case NpcRefineRefusal::kNone:
      return {};
    case NpcRefineRefusal::kNotOpen:
      return Tr("La fenêtre est fermée.");
    case NpcRefineRefusal::kWaiting:
      return Tr("En attente de la réponse du serveur.");
    case NpcRefineRefusal::kNothingChosen:
      return Tr("Posez la pièce à affiner.");
    case NpcRefineRefusal::kChoiceChanged:
      return Tr("La pièce a changé : revenez en arrière pour la reprendre.");
    case NpcRefineRefusal::kPieceGone:
      return Tr("La pièce n'est plus dans l'inventory.");
    case NpcRefineRefusal::kNotEquipment:
      return Tr("Seul l'équipement s'affine.");
    case NpcRefineRefusal::kWorn:
      return Tr("Pièce portée : fermez la fenêtre, ôtez-la, puis revenez au forgeron.");
    case NpcRefineRefusal::kUnidentified:
      return Tr("Cette pièce n'est pas identifiée.");
    case NpcRefineRefusal::kDamaged:
      return Tr("Cette pièce est cassée : faites-la réparer d'abord.");
    case NpcRefineRefusal::kNotRefinable:
      return Tr("Cette pièce ne s'affine pas.");
    case NpcRefineRefusal::kAtCap:
      return Tr("Cette pièce est au plus haut niveau d'affinage.");
    case NpcRefineRefusal::kAwaitingOffer:
      return Tr("Le serveur évalue la pièce…");
    case NpcRefineRefusal::kNoMaterial:
      return Tr("Cette pièce ne peut pas être affinée.");
    case NpcRefineRefusal::kNothingSelected:
      return Tr("Choisissez un minerai.");
    case NpcRefineRefusal::kNoSuchMaterial:
      return Tr("Le minerai a changé : revenez en arrière pour le choisir à nouveau.");
    case NpcRefineRefusal::kMissingMaterial:
      return Printed(Tr("Il vous manque le minerai : %s."), std::string(item_name).c_str());
    case NpcRefineRefusal::kBlessingUnused:
      return Tr("Ce niveau ne prend pas de Bénédiction du forgeron.");
    case NpcRefineRefusal::kMissingBlessing:
      return Tr("Pas assez de Bénédictions du forgeron.");
    case NpcRefineRefusal::kNotEnoughZeny:
      return Tr("Pas assez de zenys.");
  }
  return {};
}

std::string RefineRiskText(ro::sim::RefineFailureRisk risk) {
  switch (risk) {
    case ro::sim::RefineFailureRisk::kVanishes:
      return Tr("La pièce disparaît si l'affinage échoue.");
    case ro::sim::RefineFailureRisk::kDowngrades:
      return Tr("Le niveau d'affinage baisse si l'affinage échoue.");
    case ro::sim::RefineFailureRisk::kVanishesOrDowngrades:
      return Tr("La pièce disparaît ou son niveau baisse si l'affinage échoue.");
    case ro::sim::RefineFailureRisk::kUnknown:
      return {};
  }
  return {};
}

std::string NpcRefineResultLine(const ro::sim::NpcRefineOutcome& outcome,
                                std::string_view piece_name) {
  const std::string name(piece_name);
  const int before = outcome.level_before;
  const int after = outcome.level_after;
  switch (outcome.result) {
    case NpcRefineResult::kSucceeded:
      return outcome.level_before_known
                 ? Printed(Tr("Affinage réussi : %s, +%d -> +%d."), name.c_str(), before, after)
                 : Printed(Tr("Affinage réussi : %s, désormais +%d."), name.c_str(), after);
    case NpcRefineResult::kBroken:
      return Printed(Tr("Affinage échoué : %s a été détruite."), name.c_str());
    case NpcRefineResult::kDowngraded:
      return outcome.level_before_known
                 ? Printed(Tr("Affinage échoué : le niveau de %s baisse, +%d -> +%d."),
                           name.c_str(), before, after)
                 : Printed(Tr("Affinage échoué : le niveau de %s baisse à +%d."), name.c_str(),
                           after);
    case NpcRefineResult::kFailed:
      return Printed(Tr("Affinage échoué : %s reste à +%d."), name.c_str(), after);
  }
  return {};
}

RefinePhase PhaseOfResult(NpcRefineResult result) noexcept {
  switch (result) {
    case NpcRefineResult::kSucceeded:
      return RefinePhase::kSucceeded;
    case NpcRefineResult::kBroken:
      return RefinePhase::kBroken;
    case NpcRefineResult::kDowngraded:
      return RefinePhase::kDowngraded;
    case NpcRefineResult::kFailed:
      return RefinePhase::kFailed;
  }
  return RefinePhase::kFailed;
}

bool NpcRefineMayChoose(RefinePhase phase) noexcept {
  return phase == RefinePhase::kWait || phase == RefinePhase::kReady;
}

std::optional<std::uint16_t> NpcRefineShownSlot(RefinePhase phase,
                                                std::optional<std::uint16_t> chosen_slot,
                                                std::optional<std::uint16_t> result_slot) noexcept {
  if (phase == RefinePhase::kReady) {
    return chosen_slot;
  }
  if (IsResult(phase)) {
    return result_slot;
  }
  return std::nullopt;
}

std::string NpcRefineGoBackText() { return Tr("Revenez en arrière pour poser une autre pièce."); }

std::string_view NpcRefineViewComposer::Keep(std::string text) {
  texts_.push_back(std::move(text));
  return texts_.back();
}

void NpcRefineViewComposer::ComposeArt(const NpcRefineFacts& facts) {
  const NpcRefineLooks& looks = facts.looks;
  ro::ui::NpcRefineArt& art = view_.art;
  const std::optional<ro::sim::NpcRefineOffer>& offer = facts.refine.offer();
  const bool asked = offer.has_value() && offer->blessing_needed > 0;
  art.background =
      looks.art_of(NpcRefineBackground(facts.phase, facts.frame, asked, facts.blessing_on));
  for (std::size_t index = 0; index < ro::ui::kRefineMaterialSlots; ++index) {
    art.material_chosen[index] = looks.art_of(Leaf(Printed("slot_select_blue%zu.bmp", index)));
  }
  art.blessing_chosen = looks.art_of(Leaf("slot_select_red.bmp"));
  art.notice_icon = looks.art_of(Leaf("ico_notice.bmp"));
  art.refine_button = {looks.art_of(Leaf("bt_refining_normal.bmp")),
                       looks.art_of(Leaf("bt_refining_press.bmp")),
                       looks.art_of(Leaf("bt_refining_disable.bmp"))};
  const char* look = facts.phase == RefinePhase::kSucceeded ? "success" : "fail";
  art.back_button = {looks.art_of(Leaf(Printed("bt_refining_return_%s_normal.bmp", look))),
                     looks.art_of(Leaf(Printed("bt_refining_return_%s_press.bmp", look)))};
  art.again_button = {looks.art_of(Leaf(Printed("bt_refining_again_%s_normal.bmp", look))),
                      looks.art_of(Leaf(Printed("bt_refining_again_%s_press.bmp", look))),
                      looks.art_of(Leaf(Printed("bt_refining_again_%s_disable.bmp", look)))};
  art.grade_badge = facts.piece != nullptr && facts.piece->grade > 0
                        ? looks.grade_badge_of(facts.piece->grade)
                        : ro::ui::SkinImage{};
}

void NpcRefineViewComposer::ComposeSlots(const NpcRefineFacts& facts) {
  const std::optional<ro::sim::NpcRefineOffer>& offer = facts.refine.offer();
  view_.chosen_material = -1;
  view_.blessing = {};
  if (!offer.has_value()) {
    return;
  }
  for (const ro::sim::NpcRefineMaterial& material : offer->materials) {
    if (materials_.size() == ro::ui::kRefineMaterialSlots) {
      break;
    }
    if (material.item_id == facts.material_id) {
      view_.chosen_material = static_cast<int>(materials_.size());
    }
    materials_.push_back(ro::ui::RefineMaterialView{
        .item = ro::ui::TradeItemView{.item_id = material.item_id,
                                      .name = Keep(facts.looks.name_of_id(material.item_id)),
                                      .icon = facts.looks.icon_of(material.item_id)},
        .owned = static_cast<int>(ro::sim::CountedMaterial(facts.inventory, material.item_id)),
        .needed = 1});
  }
  if (offer->blessing_needed > 0) {
    const std::uint32_t blessing = ro::sim::kBlacksmithBlessingId;
    view_.blessing = ro::ui::RefineMaterialView{
        .item = ro::ui::TradeItemView{.item_id = blessing,
                                      .name = Keep(facts.looks.name_of_id(blessing)),
                                      .icon = facts.looks.icon_of(blessing)},
        .owned = static_cast<int>(ro::sim::CountedMaterial(facts.inventory, blessing)),
        .needed = static_cast<int>(offer->blessing_needed)};
  }
}

void NpcRefineViewComposer::ComposePieces(const NpcRefineFacts& facts) {
  const std::optional<std::uint16_t> chosen = facts.refine.chosen_slot();
  for (const InventoryItem& item : facts.inventory.items()) {
    if (!IsEquipment(item)) {
      continue;
    }
    const NpcRefineRefusal refusal =
        ro::sim::JudgeRefinePiece(item, facts.looks.refineable(item.item_id));
    pieces_.push_back(ro::ui::RefinePieceView{
        .client_slot = item.client_slot,
        .item = ro::ui::TradeItemView{.item_id = item.item_id,
                                      .name = Keep(facts.looks.name_of_held(item)),
                                      .icon = facts.looks.icon_of(item.item_id),
                                      .damaged = item.damaged},
        .refusal = Keep(refusal == NpcRefineRefusal::kNone && !NpcRefineMayChoose(facts.phase)
                            ? NpcRefineGoBackText()
                            : NpcRefineRefusalText(refusal)),
        .chosen = chosen == item.client_slot});
  }
  // Les pièces qui se posent d'abord, chacune dans l'ordre du sac.
  std::ranges::stable_partition(
      pieces_, [](const ro::ui::RefinePieceView& row) { return row.refusal.empty(); });
}

void NpcRefineViewComposer::ComposeTexts(const NpcRefineFacts& facts) {
  view_.refine_label = Tr("Affiner");
  view_.back_label = Tr("Retour");
  view_.again_label = Tr("Encore");
  view_.cancel_label = Tr("Annuler");
  view_.pieces_title = Tr("Pièces de l'inventory");
  view_.pieces_empty = Tr("(aucun équipement dans l'inventory)");

  const std::optional<ro::sim::NpcRefineOffer>& offer = facts.refine.offer();
  const ro::sim::NpcRefineMaterial* material =
      offer.has_value() && facts.material_id != 0 ? offer->Find(facts.material_id) : nullptr;
  const std::uint32_t rate = material != nullptr ? material->chance_percent : 0;
  switch (facts.phase) {
    case RefinePhase::kWait:
    case RefinePhase::kReady:
      view_.headline = Tr("Succès");
      view_.headline_rate = Keep(Printed("%u%%", static_cast<unsigned>(rate)));
      break;
    case RefinePhase::kWork:
      if (facts.frame <= kWorkFramesWithRate) {
        view_.headline = Tr("Succès");
        view_.headline_rate = Keep(Printed("%u%%", static_cast<unsigned>(rate)));
      }
      break;
    case RefinePhase::kSucceeded:
      view_.headline = Tr("Affinage réussi !");
      break;
    case RefinePhase::kFailed:
    case RefinePhase::kDowngraded:
    case RefinePhase::kBroken:
      view_.headline = Tr("Affinage échoué !");
      break;
  }
  if (facts.phase == RefinePhase::kBroken) {
    view_.caption = Tr("Cette pièce a été détruite.");
  } else if (facts.piece != nullptr && facts.phase != RefinePhase::kWait) {
    view_.caption = Keep(facts.looks.name_of_held(*facts.piece));
  }
  if (material != nullptr) {
    const std::string cost = ro::ui::TradeAmountText(material->zeny, "");
    view_.refine_cost = Keep(cost);
    view_.again_cost = Keep(cost);
    view_.again_rate = Keep(Printed(Tr("Taux : %u %%"), static_cast<unsigned>(rate)));
  }
}

const ro::ui::NpcRefineView& NpcRefineViewComposer::Compose(const NpcRefineFacts& facts) {
  texts_.clear();
  materials_.clear();
  pieces_.clear();
  view_ = ro::ui::NpcRefineView{};
  view_.phase = facts.phase;
  ComposeArt(facts);
  if (facts.phase == RefinePhase::kReady) {
    ComposeSlots(facts);
  }
  ComposePieces(facts);
  ComposeTexts(facts);
  view_.materials = materials_;
  view_.pieces = pieces_;
  view_.blessing_on = facts.blessing_on;
  if (facts.piece != nullptr && facts.phase != RefinePhase::kWait) {
    view_.piece = ro::ui::TradeItemView{.item_id = facts.piece->item_id,
                                        .name = view_.caption,
                                        .icon = facts.looks.icon_of(facts.piece->item_id),
                                        .damaged = facts.piece->damaged};
    view_.piece_slot = facts.piece->client_slot;
  }
  view_.refine_lit = facts.phase == RefinePhase::kReady && view_.chosen_material >= 0;
  view_.after_result = IsResult(facts.phase);
  view_.success_look = facts.phase == RefinePhase::kSucceeded;
  view_.again_lit = facts.again_lit && facts.phase != RefinePhase::kBroken;
  view_.cancel_lit = facts.phase != RefinePhase::kWork;
  view_.notice = facts.notice;
  view_.notice_warns = facts.notice_warns;
  view_.choice_seq = facts.refine.choice_seq();
  view_.held = facts.waiting || facts.phase == RefinePhase::kWork;
  return view_;
}

}  // namespace moonclient
