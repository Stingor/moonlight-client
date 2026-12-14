// L'affinage par PNJ, dans la boucle. Voir l'en-tête.

#include "game/npc_refine_stage.h"

#include <limits>
#include <utility>

#include "ro/core/i18n.h"
#include "ro/core/log.h"
#include "ro/net/npc_refine.h"
#include "ro/sim/craft_effect.h"
#include "ro/sim/item_reform.h"
#include "ro/sim/world.h"

#include "game/skin_image_of.h"

namespace moonclient {
namespace {

using ro::core::Tr;
using ro::ui::RefinePhase;

// Le temps qu'un avis passager reste écrit.
constexpr std::uint32_t kFlashMs = 3000;
// Le temps qu'on attend une réponse du serveur avant de la dire perdue.
constexpr std::uint32_t kAnswerWaitMs = 5000;

// L'ARGENT DU JOUEUR, ou « assez » tant que le serveur ne l'a pas dit : le serveur
// reste alors seul à juger.
[[nodiscard]] std::int64_t PurseOf(const TradeContext& context) {
  const std::int64_t zeny = context.world.player_status().zeny;
  return zeny == ro::sim::kUnknownStat ? std::numeric_limits<std::int64_t>::max() : zeny;
}

[[nodiscard]] bool IsResult(RefinePhase phase) noexcept {
  return phase == RefinePhase::kSucceeded || phase == RefinePhase::kFailed ||
         phase == RefinePhase::kDowngraded || phase == RefinePhase::kBroken;
}

[[nodiscard]] bool MayChoose(RefinePhase phase) noexcept { return NpcRefineMayChoose(phase); }

[[nodiscard]] InterfaceSoundFile ArchiveSound(const char* name) {
  return {.place = InterfaceSoundPlace::kSoundArchive, .path = name};
}

}  // namespace

void NpcRefineStage::Reset(std::uint32_t now_ms) {
  material_id_ = 0;
  blessing_on_ = false;
  shown_piece_.reset();
  staged_.reset();
  lasting_notice_.clear();
  lasting_warns_ = false;
  flash_notice_.clear();
  flash_until_ms_ = 0;
  offer_awaited_since_ms_.reset();
  answer_awaited_since_ms_.reset();
  from_inventory_.reset();
  scene_.Enter(RefinePhase::kWait, now_ms);
}

void NpcRefineStage::StartSession() {
  refine_.CloseSilently();
  result_read_ = refine_.result_seq();
  zeny_refused_read_ = refine_.zeny_refused_seq();
  Reset(0);
  sounds_.clear();
  hovered_ = {};
  described_.reset();
  view_ = nullptr;
}

bool NpcRefineStage::TakeFromInventory(std::uint16_t client_slot) noexcept {
  if (!refine_.open()) {
    return false;
  }
  from_inventory_ = client_slot;
  return true;
}

std::optional<TradeItemFocus> NpcRefineStage::TakeDescribed() noexcept {
  return std::exchange(described_, std::nullopt);
}

std::vector<InterfaceSoundFile> NpcRefineStage::TakeSounds() { return std::exchange(sounds_, {}); }

bool NpcRefineStage::Refineable(std::uint32_t item_id, const TradeContext& context) const {
  if (context.server_db == nullptr || !context.server_db->known()) {
    return true;
  }
  const ro::vfs::ServerItem* item = context.server_db->FindItem(item_id);
  return item == nullptr || item->refineable;
}

void NpcRefineStage::Flash(std::string text, std::uint32_t now_ms) {
  flash_notice_ = std::move(text);
  flash_until_ms_ = now_ms + kFlashMs;
}

void NpcRefineStage::SayResult(const ro::sim::NpcRefineOutcome& outcome,
                               const TradeContext& context) {
  const std::string name =
      outcome.item_id != 0 ? context.items.NameOf(outcome.item_id) : std::string("?");
  std::uint32_t color = kTradeWarningColor;
  if (outcome.result == ro::sim::NpcRefineResult::kSucceeded) {
    color = kTradeSucceededColor;
  } else if (outcome.result == ro::sim::NpcRefineResult::kBroken) {
    color = kTradeFailedColor;
  }
  Say(context, NpcRefineResultLine(outcome, name), color);
}

void NpcRefineStage::FollowGestures(const ro::ui::NpcRefineWindowAction& answer,
                                    const TradeContext& context) {
  const ro::sim::Inventory& bag = context.world.inventory();
  hovered_ = {};
  if (answer.hovered_slot != 0) {
    if (const ro::sim::InventoryItem* item = bag.Find(answer.hovered_slot); item != nullptr) {
      hovered_ = TradeItemFocus{.item_id = item->item_id, .bag_slot = answer.hovered_slot};
    }
  } else if (answer.hovered_id != 0) {
    hovered_ = TradeItemFocus{.item_id = answer.hovered_id};
  }
  if (answer.describe_slot != 0) {
    if (const ro::sim::InventoryItem* item = bag.Find(answer.describe_slot); item != nullptr) {
      described_ = TradeItemFocus{.item_id = item->item_id,
                                  .bag_slot = answer.describe_slot,
                                  .gesture = answer.item_gesture};
    }
  } else if (answer.describe_id != 0) {
    described_ = TradeItemFocus{.item_id = answer.describe_id, .gesture = answer.item_gesture};
  }
}

void NpcRefineStage::Choose(std::uint16_t client_slot, const TradeContext& context) {
  if (refine_.waiting()) {
    return;
  }
  if (!MayChoose(scene_.phase())) {
    if (IsResult(scene_.phase())) {
      Flash(NpcRefineGoBackText(), context.now_ms);
    }
    return;
  }
  const ro::sim::InventoryItem* item = context.world.inventory().Find(client_slot);
  if (item == nullptr) {
    return;
  }
  if (const ro::sim::NpcRefineRefusal refusal =
          ro::sim::JudgeRefinePiece(*item, Refineable(item->item_id, context));
      refusal != ro::sim::NpcRefineRefusal::kNone) {
    Flash(NpcRefineRefusalText(refusal), context.now_ms);
    return;
  }
  if (!refine_.Choose(client_slot)) {
    return;
  }
  // LA PIÈCE D'UNE TENTATIVE PASSÉE NE SE MONTRE PLUS : un résultat tardif d'elle
  // ne se met pas en scène sur la nouvelle.
  shown_piece_.reset();
  material_id_ = 0;
  blessing_on_ = false;
  lasting_notice_.clear();
  flash_notice_.clear();
  offer_awaited_since_ms_.reset();
  // LA PIÈCE NE SE POSE QU'AVEC SA PROPOSITION, comme au jeu.
  scene_.Enter(RefinePhase::kWait, context.now_ms);
}

void NpcRefineStage::PickMaterial(int index, const TradeContext& context) {
  const std::optional<ro::sim::NpcRefineOffer>& offer = refine_.offer();
  if (scene_.phase() != RefinePhase::kReady || refine_.waiting() || !offer.has_value() ||
      index < 0 || static_cast<std::size_t>(index) >= offer->materials.size()) {
    return;
  }
  const ro::sim::NpcRefineMaterial& material = offer->materials[static_cast<std::size_t>(index)];
  if (ro::sim::CountedMaterial(context.world.inventory(), material.item_id) == 0) {
    Flash(NpcRefineRefusalText(ro::sim::NpcRefineRefusal::kMissingMaterial,
                               context.items.NameOf(material.item_id)),
          context.now_ms);
    return;
  }
  material_id_ = material.item_id;
  constexpr std::uint32_t kSure = 100;
  if (material.chance_percent < kSure && !blessing_on_) {
    lasting_notice_ = RefineRiskText(ro::sim::RefineFailureRiskOf(material.item_id));
    lasting_warns_ = false;
  }
}

void NpcRefineStage::ToggleBlessing(const TradeContext& context) {
  const std::optional<ro::sim::NpcRefineOffer>& offer = refine_.offer();
  if (scene_.phase() != RefinePhase::kReady || refine_.waiting() || !offer.has_value() ||
      offer->blessing_needed == 0) {
    return;
  }
  if (ro::sim::CountedMaterial(context.world.inventory(), ro::sim::kBlacksmithBlessingId) <
      offer->blessing_needed) {
    Flash(NpcRefineRefusalText(ro::sim::NpcRefineRefusal::kMissingBlessing), context.now_ms);
    return;
  }
  blessing_on_ = !blessing_on_;
  lasting_notice_ = blessing_on_ ? Tr("Bénédiction du forgeron utilisée.") : std::string();
  lasting_warns_ = false;
}

void NpcRefineStage::Back(const TradeContext& context) {
  lasting_notice_.clear();
  flash_notice_.clear();
  material_id_ = 0;
  blessing_on_ = false;
  const std::optional<std::uint16_t> chosen = refine_.chosen_slot();
  if (scene_.phase() == RefinePhase::kBroken || !chosen.has_value() ||
      context.world.inventory().Find(*chosen) == nullptr) {
    refine_.Forget();
    shown_piece_.reset();
    scene_.Enter(RefinePhase::kWait, context.now_ms);
    return;
  }
  scene_.Enter(RefinePhase::kReady, context.now_ms);
}

void NpcRefineStage::Send(std::uint32_t choice_seq, const TradeContext& context) {
  // 🔴 CE QUI PART EST CE QUE LE JOUEUR A VU : si le choix ou la proposition ont
  // changé depuis, rien ne part.
  if (choice_seq != refine_.choice_seq()) {
    return;
  }
  const std::optional<std::uint16_t> shown = NpcRefineShownSlot(
      scene_.phase(), refine_.chosen_slot(),
      shown_piece_.has_value() ? std::optional<std::uint16_t>(shown_piece_->client_slot)
                               : std::nullopt);
  if (!shown.has_value()) {
    return;
  }
  const std::uint16_t shown_slot = *shown;
  const ro::sim::NpcRefineAttempt attempt{
      .client_slot = shown_slot, .material_id = material_id_, .blessing = blessing_on_};
  const ro::sim::Inventory& bag = context.world.inventory();
  const ro::sim::InventoryItem* piece = bag.Find(shown_slot);
  const bool refineable = piece == nullptr || Refineable(piece->item_id, context);
  if (const ro::sim::NpcRefineCheck check =
          ro::sim::CheckNpcRefineRequest(refine_, attempt, bag, PurseOf(context), refineable);
      !check.passed()) {
    const std::string name = check.item_id != 0 ? context.items.NameOf(check.item_id) : "";
    Flash(NpcRefineRefusalText(check.refusal, name), context.now_ms);
    return;
  }
  if (auto sent = ro::net::RequestNpcRefine(context.link, refine_, attempt, bag, PurseOf(context),
                                            refineable);
      !sent) {
    ro::core::LogError("affinage : {}", ro::core::Describe(sent.error()));
    return;
  }
  shown_piece_ = *piece;
  answer_awaited_since_ms_ = context.now_ms;
}

void NpcRefineStage::Follow(ro::ui::NpcRefineWindowState& state,
                            const ro::ui::NpcRefineWindowAction& answer,
                            const TradeContext& context) {
  FollowGestures(answer, context);
  if (!refine_.open()) {
    return;
  }
  const bool shown = state.opening_seen == refine_.opening_seq();
  if (answer.close || (!state.open && shown)) {
    // PENDANT LE TRAVAIL, LA FENÊTRE NE SE FERME PAS, comme au jeu.
    if (scene_.phase() == RefinePhase::kWork) {
      state.open = true;
      return;
    }
    refine_.Close();
    return;
  }
  if (!shown) {
    return;
  }
  if (answer.choose_slot != 0) {
    Choose(answer.choose_slot, context);
  } else if (const std::optional<std::uint16_t> taken = std::exchange(from_inventory_, {});
             taken.has_value()) {
    Choose(*taken, context);
  }
  if (answer.remove_piece && MayChoose(scene_.phase()) && !refine_.waiting()) {
    refine_.Forget();
    material_id_ = 0;
    blessing_on_ = false;
    lasting_notice_.clear();
    scene_.Enter(RefinePhase::kWait, context.now_ms);
  }
  if (answer.pick_material >= 0) {
    PickMaterial(answer.pick_material, context);
  }
  if (answer.toggle_blessing) {
    ToggleBlessing(context);
  }
  if ((answer.refine && scene_.phase() == RefinePhase::kReady) ||
      (answer.again && IsResult(scene_.phase()))) {
    Send(answer.choice_seq, context);
  }
  if (answer.back && IsResult(scene_.phase())) {
    Back(context);
  }
}

void NpcRefineStage::ReadServer(const TradeContext& context) {
  if (refine_.result_seq() != result_read_) {
    result_read_ = refine_.result_seq();
    const ro::sim::NpcRefineOutcome& outcome = refine_.outcome();
    const bool staged_here = refine_.open() && shown_piece_.has_value() &&
                             shown_piece_->client_slot == outcome.client_slot &&
                             scene_.phase() != RefinePhase::kWork;
    // FENÊTRE FERMÉE — Upgrade Weapon, un affineur par script —, le résultat
    // paraît sur le personnage : l'effet divers de la zone ne le montre pas sur
    // soi. Ouverte, c'est elle qui le joue. Voir ro/sim/craft_effect.h.
    if (!refine_.open()) {
      if (const std::uint16_t effect = ro::sim::RefineResultEffectId(outcome.result); effect != 0) {
        static_cast<void>(
            context.world.RecordEffect(context.world.player_id(), effect, context.now_ms));
      }
    }
    if (staged_here) {
      answer_awaited_since_ms_.reset();
      staged_ = outcome;
      lasting_notice_.clear();
      flash_notice_.clear();
      scene_.Work(PhaseOfResult(outcome.result), context.now_ms);
    } else {
      SayResult(outcome, context);
    }
  }
  if (refine_.zeny_refused_seq() != zeny_refused_read_) {
    zeny_refused_read_ = refine_.zeny_refused_seq();
    answer_awaited_since_ms_.reset();
    Flash(NpcRefineRefusalText(ro::sim::NpcRefineRefusal::kNotEnoughZeny), context.now_ms);
  }
  // LA PROPOSITION ARRIVÉE pose la pièce, ou dit qu'elle ne s'affine pas.
  const std::optional<ro::sim::NpcRefineOffer>& offer = refine_.offer();
  if (!refine_.open() || !offer.has_value() || !MayChoose(scene_.phase())) {
    return;
  }
  if (offer->materials.empty()) {
    refine_.Forget();
    material_id_ = 0;
    blessing_on_ = false;
    lasting_notice_.clear();
    Flash(NpcRefineRefusalText(ro::sim::NpcRefineRefusal::kNoMaterial), context.now_ms);
    scene_.Enter(RefinePhase::kWait, context.now_ms);
    return;
  }
  if (scene_.phase() == RefinePhase::kWait) {
    scene_.Enter(RefinePhase::kReady, context.now_ms);
  }
  if (material_id_ != 0 && offer->Find(material_id_) == nullptr) {
    material_id_ = 0;
  }
  if (blessing_on_ && offer->blessing_needed == 0) {
    blessing_on_ = false;
    lasting_notice_.clear();
  }
}

void NpcRefineStage::Play(const NpcRefineCues& cues, const TradeContext& context) {
  if (cues.hammer_first) {
    sounds_.push_back(ArchiveSound(kRefineHammerFirstSound));
  }
  if (cues.hammer_second) {
    sounds_.push_back(ArchiveSound(kRefineHammerSecondSound));
  }
  if (cues.success) {
    sounds_.push_back(ArchiveSound(kRefineSuccessSound));
  }
  if (cues.failure) {
    sounds_.push_back(ArchiveSound(kRefineFailureSound));
  }
  if (cues.work_over && staged_.has_value()) {
    SayResult(*std::exchange(staged_, std::nullopt), context);
    // LA BÉNÉDICTION QUE LE NIVEAU SUIVANT NE PREND PLUS se décoche, et le dit.
    const std::optional<ro::sim::NpcRefineOffer>& offer = refine_.offer();
    if (blessing_on_ && offer.has_value() && offer->blessing_needed == 0) {
      blessing_on_ = false;
      Flash(NpcRefineRefusalText(ro::sim::NpcRefineRefusal::kBlessingUnused), context.now_ms);
    }
  }
}

void NpcRefineStage::Watch(const TradeContext& context) {
  const std::uint32_t now_ms = context.now_ms;
  // LA PIÈCE CHOISIE A QUITTÉ LE SAC avant la tentative : le choix tombe. Après
  // un résultat, l'écran garde la pièce d'avant jusqu'au retour.
  if (const std::optional<std::uint16_t> chosen = refine_.chosen_slot();
      chosen.has_value() && !refine_.waiting() && MayChoose(scene_.phase()) &&
      context.world.inventory().Find(*chosen) == nullptr) {
    refine_.Forget();
    material_id_ = 0;
    blessing_on_ = false;
    scene_.Enter(RefinePhase::kWait, now_ms);
  }
  // LA PROPOSITION QUI NE VIENT PAS : le serveur a refusé la pièce sans le dire.
  if (refine_.open() && refine_.chosen_slot().has_value() && !refine_.offer().has_value() &&
      !refine_.waiting() && MayChoose(scene_.phase())) {
    if (!offer_awaited_since_ms_.has_value()) {
      offer_awaited_since_ms_ = now_ms;
    } else if (now_ms - *offer_awaited_since_ms_ > kAnswerWaitMs) {
      refine_.Forget();
      offer_awaited_since_ms_.reset();
      Flash(Tr("Le serveur n'a pas répondu."), now_ms);
      scene_.Enter(RefinePhase::kWait, now_ms);
    }
  } else {
    offer_awaited_since_ms_.reset();
  }
  // LA RÉPONSE QUI NE VIENT PAS : l'attente tombe, la proposition se redemande.
  if (refine_.waiting() && answer_awaited_since_ms_.has_value() &&
      now_ms - *answer_awaited_since_ms_ > kAnswerWaitMs) {
    refine_.ReleaseWait();
    answer_awaited_since_ms_.reset();
    Flash(Tr("Le serveur n'a pas répondu."), now_ms);
  }
}

ro::sim::NpcRefineCheck NpcRefineStage::AgainCheck(const TradeContext& context) const {
  if (!shown_piece_.has_value()) {
    return {.refusal = ro::sim::NpcRefineRefusal::kNothingChosen};
  }
  const ro::sim::Inventory& bag = context.world.inventory();
  const ro::sim::InventoryItem* piece = bag.Find(shown_piece_->client_slot);
  return ro::sim::CheckNpcRefineRequest(
      refine_,
      ro::sim::NpcRefineAttempt{.client_slot = shown_piece_->client_slot,
                                .material_id = material_id_,
                                .blessing = blessing_on_},
      bag, PurseOf(context), piece == nullptr || Refineable(piece->item_id, context));
}

void NpcRefineStage::Compose(const TradeContext& context) {
  const RefinePhase phase = scene_.phase();
  const ro::sim::Inventory& bag = context.world.inventory();
  const ro::sim::InventoryItem* piece = nullptr;
  if (phase == RefinePhase::kReady && refine_.chosen_slot().has_value()) {
    piece = bag.Find(*refine_.chosen_slot());
  } else if (phase == RefinePhase::kWork && shown_piece_.has_value()) {
    piece = &*shown_piece_;
  } else if (IsResult(phase) && shown_piece_.has_value()) {
    piece = bag.Find(shown_piece_->client_slot);
    if (piece == nullptr) {
      piece = &*shown_piece_;
    }
  }
  bool again_lit = false;
  std::string result_notice;
  bool result_warns = false;
  if (IsResult(phase)) {
    const ro::sim::NpcRefineCheck check = AgainCheck(context);
    again_lit = check.passed();
    const bool pending = check.refusal == ro::sim::NpcRefineRefusal::kWaiting ||
                         check.refusal == ro::sim::NpcRefineRefusal::kAwaitingOffer;
    if (!check.passed() && !pending && phase != RefinePhase::kBroken) {
      result_notice = NpcRefineRefusalText(
          check.refusal, check.item_id != 0 ? context.items.NameOf(check.item_id) : "");
      result_warns = true;
    } else if (blessing_on_) {
      result_notice = Tr("Bénédiction du forgeron utilisée.");
    }
  }
  std::string_view notice = lasting_notice_;
  bool warns = lasting_warns_;
  if (!flash_notice_.empty() && context.now_ms < flash_until_ms_) {
    notice = flash_notice_;
    warns = true;
  } else if (IsResult(phase)) {
    notice_store_ = std::move(result_notice);
    notice = notice_store_;
    warns = result_warns;
  }
  const NpcRefineLooks looks{
      .name_of_held =
          [&context](const ro::sim::InventoryItem& item) {
            return context.items.NameOf(item, context.creators);
          },
      .name_of_id = [&context](std::uint32_t item_id) { return context.items.NameOf(item_id); },
      .icon_of = [&context](std::uint32_t item_id) { return context.items.IconOf(item_id); },
      .art_of = [&context](std::string_view leaf) { return SkinImageAt(context.images, leaf); },
      .grade_badge_of =
          [&context](std::uint8_t grade) { return GradeBadgeOf(grade, context.images); },
      .refineable = [this,
                     &context](std::uint32_t item_id) { return Refineable(item_id, context); }};
  view_ = &composer_.Compose(NpcRefineFacts{.refine = refine_,
                                            .inventory = bag,
                                            .looks = looks,
                                            .phase = phase,
                                            .frame = scene_.frame(),
                                            .material_id = material_id_,
                                            .blessing_on = blessing_on_,
                                            .piece = piece,
                                            .notice = notice,
                                            .notice_warns = warns,
                                            .again_lit = again_lit,
                                            .waiting = refine_.waiting()});
}

void NpcRefineStage::Advance(ro::ui::NpcRefineWindowState& state,
                             const ro::ui::NpcRefineWindowAction& answer,
                             const TradeContext& context) {
  Follow(state, answer, context);
  ReadServer(context);
  Play(scene_.Advance(context.now_ms), context);
  Watch(context);
  ro::net::AskNpcRefineOffer(context.link, refine_);
  ro::net::SayNpcRefineFarewell(context.link, refine_);

  view_ = nullptr;
  if (!refine_.open()) {
    state.open = false;
    return;
  }
  if (refine_.opening_seq() != state.opening_seen) {
    ro::ui::OpenNpcRefineOn(state, refine_.opening_seq());
    Reset(context.now_ms);
  }
  Compose(context);
}

}  // namespace moonclient
