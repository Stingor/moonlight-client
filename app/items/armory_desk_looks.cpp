// LE BUREAU DE L'ARMURERIE, sa part de la collection de looks : la vue de
// l'onglet, les pantins, la demande de la collection, les looks ouverts et
// leur révélation. Voir `items/armory_desk.h`.

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "ro/sim/world.h"

#include "items/armory_desk.h"
#include "items/armory_look_pieces.h"
#include "items/armory_look_views.h"

namespace moonclient {
namespace {

using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;

// LA COLLECTION DE LOOKS se demande deux fois au plus par prise de
// l'armurerie : la cadence de la commande au serveur en sert deux d'affilée.
// Au-delà, l'onglet dit qu'elle n'est pas venue. Un refus pour la vitesse
// rend son essai ; une collection que le serveur dit fermée ne se redemande pas.
constexpr int kMostLooksTries = 2;

}  // namespace

void ArmoryDesk::ComposeReveal() {
  reveal_views_.clear();
  view_.reveal = {};
  if (reveals_.empty() || view_.looks == nullptr) {
    return;
  }
  const std::span<const ro::ui::ArmoryLookView> looks = looks_.looks();
  // LA PHRASE NE SE REFAIT QU'AVEC LA FILE : les noms y sont déjà.
  if (reveal_notice_revision_ != reveals_.revision()) {
    reveal_notice_revision_ = reveals_.revision();
    std::vector<std::string> names;
    names.reserve(reveals_.all().size());
    for (const ArmoryLookRevealed& revealed : reveals_.all()) {
      names.push_back(revealed.name);
    }
    reveal_notice_ = ArmoryLooksOpenedNotice(names, reveals_.untold()).text;
  }
  for (const ArmoryLookRevealed& revealed : reveals_.shown()) {
    const auto look =
        std::ranges::lower_bound(looks, revealed.item_id, {}, &ro::ui::ArmoryLookView::item_id);
    if (look == looks.end() || look->item_id != revealed.item_id) {
      continue;
    }
    reveal_views_.push_back(
        ro::ui::ArmoryLookRevealView{.look = *look,
                                     .rank = revealed.rank,
                                     .colour = ArmoryLookReveals::ColourOf(revealed, now_ms_)});
  }
  view_.reveal = ro::ui::ArmoryRevealView{.looks = reveal_views_,
                                          .more = reveals_.more(),
                                          .total = armory_.looks().total(),
                                          .notice = reveal_notice_};
}

void ArmoryDesk::DressReveal() {
  const ArmoryIcons icons = ArmoryIconsOf(tables_.icons);
  for (ro::ui::ArmoryLookRevealView& revealed : reveal_views_) {
    const ro::sim::ArmoryLook* const look = armory_.looks().Find(revealed.look.item_id);
    if (look == nullptr) {
      continue;
    }
    if (look->sprite != 0 || revealed.look.has_effect) {
      revealed.look.vignette = look_vignettes_.ImageOf(ArmoryLookSpriteOf(*look));
      revealed.look.effect = look_effects_.OverlayOf(look->item_id);
    } else if (!revealed.look.icon.usable() && icons.read) {
      revealed.look.icon = icons.read(look->item_id);
    }
  }
}

void ArmoryDesk::ComposeLooksView(const ArmoryTables& tables, bool wardrobe) {
  const ro::sim::ArmoryLooks& looks = armory_.looks();
  looks_.Refresh(looks, tables);
  looks_.JoinPieces(looks, view_.pieces, view_.revision, ArmoryItemSpriteOf(tables));
  // LES PALIERS NE CHANGENT QU'AVEC LEURS TABLES : la base des succès et les
  // titres arrivent une fois.
  if (!tiers_composed_ || tables.achievements != tiers_achievements_ ||
      tables.titles != tiers_titles_ || tables.look_achievements.data() != tiers_ids_.data() ||
      tables.look_achievements.size() != tiers_ids_.size()) {
    tiers_composed_ = true;
    tiers_achievements_ = tables.achievements;
    tiers_titles_ = tables.titles;
    tiers_ids_ = tables.look_achievements;
    look_tiers_ = ArmoryLookTiersOf(tables.achievements, tables.titles, tables.look_achievements);
    look_tier_views_.clear();
    look_tier_views_.reserve(look_tiers_.size());
    for (const ArmoryLookTier& tier : look_tiers_) {
      look_tier_views_.push_back(ro::ui::ArmoryLookTierView{
          .threshold = tier.threshold, .name = tier.name, .reward = tier.reward});
    }
  }
  looks_view_.looks = looks_.looks();
  looks_view_.tiers = look_tier_views_;
  looks_view_.revision = looks_.revision();
  // ÉCHOUÉE : tenue, sans liste ni demande en vol, et sans plus d'essai.
  looks_view_.failed = armory_.open() && !looks.complete() && !looks.receiving() &&
                       !armory_.InFlight(ArmoryCommand::kLooks, 0) &&
                       looks_tries_ >= kMostLooksTries;
  // NON TENUE, rien ne se demande : l'onglet ne se dit pas en réception.
  looks_view_.unheld = !armory_.open();
  looks_view_.loading = armory_.open() && !looks.complete() && !looks_view_.failed;
  looks_view_.wardrobe = wardrobe;
  looks_view_.worn_known = looks.worn_known();
  looks_view_.worn = looks_.worn();
  looks_view_.wardrobe_pending = std::ranges::any_of(
      sent_, [](const Sent& sent) { return ro::net::ArmoryIsWardrobeCommand(sent.command); });
  looks_view_.unlocks_waiting = UnlocksWaiting();
}

void ArmoryDesk::SendWardrobe(const ro::ui::ArmoryWindowAction& asked, ro::net::Connection& link,
                              const ro::sim::World& world, std::uint32_t now_ms) {
  const auto wire_place = static_cast<std::uint32_t>(ArmoryLookPlaceOf(asked.wardrobe_place));
  ArmorySubject subject{.look_name = ArmoryLookName(asked.look_id, tables_),
                        .place_name = ro::ui::ArmoryWardrobePlaceLabel(asked.wardrobe_place)};
  switch (asked.verb) {
    case ro::ui::ArmoryVerb::kWearLook:
      // LE REPRÉSENTANT SUIT LA PLACE : c'est lui que le serveur juge.
      Send(
          ro::net::ArmoryRequest{
              .command = ArmoryCommand::kLookWear, .arg = wire_place, .piece_no = asked.look_id},
          std::move(subject), link, world, now_ms);
      break;
    case ro::ui::ArmoryVerb::kRemoveLook:
      Send(ro::net::ArmoryRequest{.command = ArmoryCommand::kLookRemove, .arg = wire_place},
           std::move(subject), link, world, now_ms);
      break;
    case ro::ui::ArmoryVerb::kUnlockLook:
      Send(ArmoryCommand::kLookUnlock, asked.piece_no, PieceName(asked.piece_no), link, world,
           now_ms);
      break;
    default:
      break;
  }
}

void ArmoryDesk::ComposeLooks(const ro::render::ActorLook* body,
                              const ro::ui::ArmoryLooksState& looks) {
  // UN LOOK A UN PANTIN quand il a un sprite ou un effet de chapeau : le
  // corps seul porte l'effet d'un costume qui n'a que lui.
  const auto shows_doll = [this](const ro::sim::ArmoryLook& look) {
    return look.sprite != 0 || ArmoryLookEffectOf(look.item_id, tables_) != 0;
  };
  drawn_looks_.clear();
  for (const std::uint32_t item_id : looks.vignettes_drawn) {
    if (const ro::sim::ArmoryLook* const look = armory_.looks().Find(item_id);
        look != nullptr && shows_doll(*look)) {
      drawn_looks_.push_back(ArmoryLookSpriteOf(*look));
    }
  }
  // LE PANNEAU DE RÉVÉLATION peint ses pantins par le même atelier, quel que
  // soit l'onglet montré.
  for (const ro::ui::ArmoryLookRevealView& revealed : reveal_views_) {
    if (const ro::sim::ArmoryLook* const look = armory_.looks().Find(revealed.look.item_id);
        look != nullptr && shows_doll(*look)) {
      drawn_looks_.push_back(ArmoryLookSpriteOf(*look));
    }
  }
  const bool shown = looks.tab_drawn || !reveal_views_.empty();
  look_vignettes_.Refresh(body, shown, drawn_looks_, now_ms_);
  ComposeLookEffects(body != nullptr && shown, looks);
  DressReveal();
  // Les icônes ne se lisent que pour un onglet qui se montre ; un skin neuf
  // efface quand même celles qui sont posées.
  ArmoryIcons icons = ArmoryIconsOf(tables_.icons);
  if (!looks.tab_drawn) {
    icons.read = nullptr;
  }
  looks_.Dress(look_vignettes_, look_effects_, looks.vignettes_drawn, icons);
}

void ArmoryDesk::ComposeLookEffects(bool shown, const ro::ui::ArmoryLooksState& looks) {
  drawn_effects_.clear();
  // Un pantin à effet déjà peint : son cadrage pose l'effet. `colour` : la
  // part de couleur qu'il montre, fondu compris.
  const auto add = [this](std::uint32_t item_id, float colour) {
    const ro::sim::ArmoryLook* const look = armory_.looks().Find(item_id);
    const ro::sim::HatEffectId effect = ArmoryLookEffectOf(item_id, tables_);
    if (look == nullptr || effect == 0) {
      return;
    }
    const ArmoryLookSprite sprite = ArmoryLookSpriteOf(*look);
    if (!look_vignettes_.FramingOf(sprite).usable()) {
      return;
    }
    drawn_effects_.push_back(
        ArmoryLookEffects::Drawn{.key = item_id,
                                 .pose = {.effects = ArmoryWornEffects(effect),
                                          .framing = look_vignettes_.FramingOf(sprite),
                                          .direction = ArmoryLookDirection(sprite),
                                          .margin_boxes = ro::ui::kArmoryLookEffectMarginBoxes,
                                          .dye = ArmoryLookEffectDye(colour)}});
  };
  // La révélation d'abord : son fondu l'emporte sur la grille, où le même
  // look vient d'être acquis.
  for (const ro::ui::ArmoryLookRevealView& revealed : reveal_views_) {
    add(revealed.look.item_id, revealed.colour);
  }
  for (const std::uint32_t item_id : looks.vignettes_drawn) {
    const ro::sim::ArmoryLook* const look = armory_.looks().Find(item_id);
    add(item_id, look != nullptr && look->acquired ? 1.0F : 0.0F);
  }
  look_effects_.Refresh(shown, drawn_effects_, now_ms_);
}

void ArmoryDesk::ComposeSetEffects(bool shown, std::span<const std::uint16_t> drawn) {
  ComposeArmorySetEffects(armory_, mannequins_, tables_.hat_effects, drawn, set_effects_drawn_);
  set_effects_.Refresh(shown, set_effects_drawn_.drawn, now_ms_);
}

void ArmoryDesk::ReleaseSetEffects() noexcept {
  set_effects_.Release();
  set_effects_drawn_ = {};
}

void ArmoryDesk::ReportLookNews(std::uint32_t now_ms) {
  // 🔴 UNE TRAME SE DIT ENTIÈRE, mais ne se révèle que pour ce que le geste a
  // rangé : la simulation la retient jusqu'au verdict qui la suit, et lui
  // joint les objets entrés rangés depuis le verdict d'avant.
  std::vector<std::string> names;
  const ArmoryItemSprite sprite_of = ArmoryItemSpriteOf(tables_);
  for (const ro::sim::ArmoryLookNews& news : armory_.TakeLookNews()) {
    std::vector<std::string> news_names;
    news_names.reserve(news.item_ids.size());
    for (const std::uint32_t item_id : news.item_ids) {
      news_names.push_back(ArmoryLookName(item_id, tables_));
    }
    // LE PANNEAU NE S'OUVRE QUE SUR L'ARMURERIE TENUE : rendue entre-temps, la
    // fenêtre s'est fermée.
    if (armory_.open()) {
      reveals_.Receive(news, news_names, ArmoryLooksStoredBy(news, armory_.looks(), sprite_of),
                       now_ms);
    }
    names.insert(names.end(), std::make_move_iterator(news_names.begin()),
                 std::make_move_iterator(news_names.end()));
  }
  if (!names.empty()) {
    Report(ArmoryLooksOpenedNotice(names), now_ms);
  }
}

void ArmoryDesk::AskLooksIfDue(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                               const ro::sim::World& world, std::uint32_t now_ms) {
  // À LA PRISE, QUEL QUE SOIT L'ONGLET : le serveur n'annonce un look ouvert
  // (0x0F85) qu'à une session qui a demandé la collection, et un look neuf se
  // révèle sur tous les onglets. La demande attend le verdict de l'ouverture,
  // qui suit sa liste : elle ne part pas sur la même image.
  if (!state.open || !LooksServed(world) || !armory_.open() ||
      armory_.InFlight(ArmoryCommand::kOpen, 0)) {
    return;
  }
  const ro::sim::ArmoryLooks& looks = armory_.looks();
  if (looks.complete() || looks.receiving() || armory_.InFlight(ArmoryCommand::kLooks, 0) ||
      looks_tries_ >= kMostLooksTries) {
    return;
  }
  // Le pas d'après un refus pour la vitesse, compté sans débordement.
  if (looks_due_ms_.has_value() && static_cast<std::int32_t>(now_ms - *looks_due_ms_) < 0) {
    return;
  }
  looks_due_ms_.reset();
  ++looks_tries_;
  Send(ArmoryCommand::kLooks, 0, {}, link, world, now_ms);
}

void ArmoryDesk::NoteLooksVerdict(const ro::sim::ArmoryVerdict& verdict, std::uint32_t now_ms) {
  // LA COLLECTION FERMÉE PAR LE SERVEUR ne se redemande plus de la prise.
  if (verdict.result == ArmoryResult::kUnavailable) {
    looks_tries_ = kMostLooksTries;
    return;
  }
  if (verdict.result != ArmoryResult::kTooFast) {
    return;
  }
  looks_due_ms_ = now_ms + ro::sim::kArmoryLooksCadenceMs;
  looks_tries_ = std::max(0, looks_tries_ - 1);
}

void ArmoryDesk::ForgetLooks() {
  looks_.Forget();
  look_vignettes_.Release();
  look_effects_.Release();
  drawn_looks_.clear();
  drawn_effects_.clear();
  looks_tries_ = 0;
  looks_due_ms_.reset();
}

}  // namespace moonclient
