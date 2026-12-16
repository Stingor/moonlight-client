#include "game/survivors_views.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

#include "ro/core/build_flavor.h"
#include "ro/core/i18n.h"
#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_geometry.h"

#include "game/skin_image_of.h"
#include "game/survivors_objective.h"
#include "game/survivors_offer_recipes.h"
#include "survivors/survivors_minimap_marks.h"

namespace moonclient {
namespace {

using ro::sim::SurvivorsField;

// LES LIBELLÉS DES MESURES ET DES COMPTES DE LA PAUSE, marqués pour le
// catalogue : la fenêtre les traduit à la lecture.
constexpr std::array<const char*, kArenaMeasureCount> kMeasureLabels = {
    ro::core::TrText("Simulation"), ro::core::TrText("Composition"), ro::core::TrText("Scène"),
    ro::core::TrText("Effets"), ro::core::TrText("Interface")};
constexpr const char* kFoesCountLabel = ro::core::TrText("Monstres");
constexpr const char* kBodiesCountLabel = ro::core::TrText("Corps");
constexpr const char* kEffectsCountLabel = ro::core::TrText("Effets");
constexpr const char* kVoicesCountLabel = ro::core::TrText("Sons");
// LE BUDGET DES EFFETS DE LA PARTIE : les lancers refusés au plafond, ceux
// qu'une réserve tenue pour plus prioritaire a seule refusés, et ceux qui
// seraient nés hors du cadre vu — ni lancés ni sautés.
constexpr const char* kSkippedEffectsLabel = ro::core::TrText("Effets sautés");
constexpr const char* kRankedOutEffectsLabel = ro::core::TrText("dont par priorité");
constexpr const char* kUnseenEffectsLabel = ro::core::TrText("Effets hors champ");

[[nodiscard]] std::string NumberedName(std::uint16_t id) { return "#" + std::to_string(id); }

// LE CADRE DE L'ÉCRAN SUR LA MINIMAP : ses quatre coins visés au sol du héros,
// dans l'ordre du tour, en écarts au héros. Faux quand un coin ne tombe pas au
// sol.
[[nodiscard]] bool ScreenCornersOf(const ArenaSession& arena, ro::sim::FieldPoint hero, float width,
                                   float height, std::array<ImVec2, 4>& corners) {
  const std::array<glm::vec2, 4> screen{glm::vec2(0.0F, 0.0F), glm::vec2(width, 0.0F),
                                        glm::vec2(width, height), glm::vec2(0.0F, height)};
  const auto per_cell = static_cast<float>(ro::sim::kSubunitsPerCell);
  for (std::size_t corner = 0; corner < screen.size(); ++corner) {
    const std::optional<ro::sim::FieldPoint> ground =
        arena.FieldPointUnder(screen[corner], hero, width, height);
    if (!ground.has_value()) return false;
    corners[corner] = ImVec2(static_cast<float>(ground->x - hero.x) / per_cell,
                             static_cast<float>(ground->y - hero.y) / per_cell);
  }
  return true;
}

[[nodiscard]] float Fill(std::int64_t part, std::int64_t whole) noexcept {
  if (whole <= 0) return 0.0F;
  return std::clamp(static_cast<float>(part) / static_cast<float>(whole), 0.0F, 1.0F);
}

[[nodiscard]] ro::ui::SurvivorsPauseReason ReasonOf(PauseCause cause) noexcept {
  switch (cause) {
    case PauseCause::kPlayer:
      return ro::ui::SurvivorsPauseReason::kPlayer;
    case PauseCause::kFocusLost:
      return ro::ui::SurvivorsPauseReason::kFocusLost;
    case PauseCause::kWorldAlert:
      return ro::ui::SurvivorsPauseReason::kWorldAlert;
    case PauseCause::kTyping:
      return ro::ui::SurvivorsPauseReason::kPlayer;
  }
  return ro::ui::SurvivorsPauseReason::kPlayer;
}

// Au-delà de cette distance, la place de la flèche se prolonge depuis un point
// proche du héros : un point lointain peut passer derrière la caméra, et sa
// projection ne dirait plus rien.
constexpr std::int32_t kMeetingArrowProbeCells = 12;

// Là où la flèche de la rencontre vise, sur l'écran.
[[nodiscard]] std::optional<glm::vec2> MeetingArrowScreen(const ArenaSession& arena,
                                                          ro::sim::FieldPoint hero,
                                                          ro::sim::FieldPoint target, float width,
                                                          float height) {
  const auto distance = static_cast<float>(
      ro::sim::IntegerSqrt(static_cast<std::uint64_t>(ro::sim::DistanceSquared(hero, target))));
  const auto probe_units = static_cast<float>(ro::sim::Cells(kMeetingArrowProbeCells));
  if (distance <= probe_units) return arena.ScreenOf(arena.GroundAt(target), width, height);
  const ro::sim::FieldPoint along = target - hero;
  const float share = probe_units / distance;
  const ro::sim::FieldPoint probe{
      hero.x + static_cast<std::int32_t>(static_cast<float>(along.x) * share),
      hero.y + static_cast<std::int32_t>(static_cast<float>(along.y) * share)};
  const std::optional<glm::vec2> from = arena.ScreenOf(arena.GroundAt(hero), width, height);
  const std::optional<glm::vec2> to = arena.ScreenOf(arena.GroundAt(probe), width, height);
  if (!from.has_value() || !to.has_value()) return std::nullopt;
  return *from + (*to - *from) / share;
}

}  // namespace

ImTextureID SurvivorsSkillIcon(std::uint16_t skill_id, const SurvivorsTables& tables) {
  if (tables.skill_icons == nullptr || tables.skill_tree == nullptr) return ImTextureID{0};
  const ro::sim::SkillNode* node = tables.skill_tree->Find(skill_id);
  if (node == nullptr) return ImTextureID{0};
  return SkinImageOf(tables.skill_icons->Get(skill_id, node->idname)).id;
}

ImTextureID SurvivorsItemIcon(std::uint16_t item_id, const SurvivorsTables& tables) {
  return tables.items != nullptr ? tables.items->IconOf(item_id).id : ImTextureID{0};
}

ro::ui::SkinImage SurvivorsCardIllustration(std::uint16_t card_item_id,
                                            const SurvivorsTables& tables) {
  if (tables.item_icons == nullptr) return {};
  return SkinImageOf(tables.item_icons->GetCardIllustration(card_item_id));
}

const char* SurvivorsViews::SkillName(std::uint16_t skill_id, const SurvivorsTables& tables) {
  auto [found, fresh] = skill_names_.try_emplace(skill_id);
  if (fresh) {
    const ro::sim::SkillNode* node =
        tables.skill_tree != nullptr ? tables.skill_tree->Find(skill_id) : nullptr;
    found->second = node != nullptr && !node->display_name.empty() ? node->display_name
                                                                   : NumberedName(skill_id);
  }
  return found->second.c_str();
}

const char* SurvivorsViews::CardName(std::uint16_t card_item_id, const SurvivorsTables& tables) {
  auto [found, fresh] = card_names_.try_emplace(card_item_id);
  if (fresh) {
    found->second =
        tables.items != nullptr ? tables.items->NameOf(card_item_id) : NumberedName(card_item_id);
  }
  return found->second.c_str();
}

const char* SurvivorsViews::FoeName(std::uint16_t foe_id, const SurvivorsTables& tables) {
  auto [found, fresh] = foe_names_.try_emplace(foe_id);
  if (fresh) {
    const ro::vfs::MonsterListEntry* entry =
        tables.monsters != nullptr ? tables.monsters->Find(foe_id) : nullptr;
    found->second = entry != nullptr ? entry->name : NumberedName(foe_id);
  }
  return found->second.c_str();
}

const char* SurvivorsViews::JobName(std::uint16_t job_id, const SurvivorsTables& tables) {
  auto [found, fresh] = job_names_.try_emplace(job_id);
  if (fresh) {
    const std::string_view name =
        tables.jobs != nullptr ? tables.jobs->Find(job_id) : std::string_view();
    found->second = name.empty() ? NumberedName(job_id) : std::string(name);
  }
  return found->second.c_str();
}

void SurvivorsViews::ComposePrepare(ro::ui::SurvivorsPrepareView& view, const char* refusal,
                                    const std::array<std::string, 4>& key_labels) {
  view = ro::ui::SurvivorsPrepareView{.refusal = refusal,
                                      .key_north = key_labels[0].c_str(),
                                      .key_west = key_labels[1].c_str(),
                                      .key_south = key_labels[2].c_str(),
                                      .key_east = key_labels[3].c_str()};
}

SurvivorsFrameView SurvivorsViews::Compose(const SurvivorsStage& stage,
                                           const ro::sim::SurvivorsRules& rules,
                                           const SurvivorsViewFacts& facts,
                                           const SurvivorsTables& tables) {
  SurvivorsFrameView view;
  const ro::sim::SurvivorsPlay* play = stage.play();
  const SurvivorsField* field = play != nullptr ? &play->run().field() : nullptr;
  const SurvivorsScreen screen = stage.screen();
  if (field != nullptr && screen != SurvivorsScreen::kSummary) {
    ComposeHud(*field, rules, stage.presentation_ms(), facts, tables);
    ComposeHudMeta(stage, *field, tables);
    ComposeHudEffects(*field, rules, stage.presentation_ms(), tables);
    view.hud = &hud_;
  }
  switch (screen) {
    case SurvivorsScreen::kChoosing: {
      if (field == nullptr) break;
      // SANS LES RECETTES, ni combo, ni évolution, ni objectif : le joueur choisit
      // avec ce qu'il sait.
      const bool hinted = !stage.board().without_recipe_hints && facts.save != nullptr;
      const SurvivorsCodexSeen seen =
          hinted ? CodexSeenOf(rules, *facts.save, &stage.sightings()) : SurvivorsCodexSeen{};
      const std::vector<std::uint16_t> found_cards =
          hinted ? FoundCardItemsOf(rules, *facts.save) : std::vector<std::uint16_t>{};
      ComposeOffer(
          *field, rules, stage.accepts_input(), facts.pressed_card_key, facts.typing,
          stage.board().kind != SurvivorsBoardKind::kFree,
          stage.board().without_recipe_hints ? std::uint16_t{0} : facts.options.objective_skill_id,
          hinted ? &seen : nullptr, found_cards, tables);
      if (stage.board().coop) ComposeVote(*field, facts.coop_names);
      view.offer = &offer_;
      view.offer_state = &offer_state_;
      break;
    }
    case SurvivorsScreen::kChest:
      if (field == nullptr) break;
      ComposeChest(stage, tables);
      view.chest = &chest_;
      break;
    case SurvivorsScreen::kPaused:
      // LA PAUSE DE LA SAISIE N'A PAS DE FENÊTRE : elle couvrirait la
      // conversation qu'on est en train d'écrire.
      if (stage.pause_cause() == PauseCause::kTyping) break;
      ComposePause(stage, field, facts);
      if (field != nullptr) ComposePauseEffects(*field, rules, tables);
      view.pause = &pause_;
      view.pause_state = &pause_state_;
      // LE CODEX DE LA PAUSE montre déjà ce que la partie a vu, avant tout
      // crédit au carnet.
      if (facts.meta != nullptr && facts.meta->codex.open && facts.save != nullptr) {
        SurvivorsMetaWindows& meta = *facts.meta;
        ComposeCodex(meta, *facts.save, &stage.sightings(), rules,
                     field != nullptr ? field->hero_class : nullptr, tables, facts.now_ms);
        view.codex = &meta.codex_view;
        view.codex_state = &meta.codex;
        view.album = &meta.album_view;
        view.album_state = &meta.album;
      }
      break;
    case SurvivorsScreen::kNightOffer:
      if (field == nullptr) break;
      ComposeNight(stage, *field);
      view.night = &night_;
      break;
    case SurvivorsScreen::kDying:
    case SurvivorsScreen::kWon:
    case SurvivorsScreen::kSummary:
      ComposeSummary(stage, rules, tables);
      ComposeCredit(stage, rules, facts, tables);
      view.summary = &summary_;
      if (screen == SurvivorsScreen::kSummary && facts.meta != nullptr && facts.meta->church.open &&
          facts.save != nullptr) {
        ComposeShop(SurvivorsMetaShop::kChurch, *facts.meta, *facts.save, tables);
        view.church = &facts.meta->church_view;
        view.church_state = &facts.meta->church;
      }
      break;
    case SurvivorsScreen::kClosed:
    case SurvivorsScreen::kPreparing:
    case SurvivorsScreen::kLoading:
    case SurvivorsScreen::kArriving:
    case SurvivorsScreen::kPlaying:
      break;
  }
  ComposeRanking(stage, facts, rules, tables, view);
  return view;
}

void SurvivorsViews::ComposeHud(const SurvivorsField& field, const ro::sim::SurvivorsRules& rules,
                                std::uint64_t clock_ms, const SurvivorsViewFacts& facts,
                                const SurvivorsTables& tables) {
  skill_slots_.clear();
  for (const ro::sim::OwnedSkill& skill : field.hero.skills) {
    const ro::sim::SurvivorsSkillRule* rule = ro::sim::FindSkill(rules, skill.skill_id);
    // Le coup de l'arme se montre par l'arme que le héros tient : son icône et
    // son nom d'objet.
    const std::uint16_t weapon_item = rule != nullptr ? WeaponItemShown(*rule, field.hero) : 0;
    skill_slots_.push_back({.icon = weapon_item != 0 ? SurvivorsItemIcon(weapon_item, tables)
                                                     : SurvivorsSkillIcon(skill.skill_id, tables),
                            .level = skill.level,
                            .active = field.step < skill.stance_until_step,
                            .name = weapon_item != 0 ? CardName(weapon_item, tables)
                                                     : SkillName(skill.skill_id, tables),
                            .description = rule != nullptr ? rule->description : ""});
  }
  card_slots_.clear();
  for (const ro::sim::OwnedCard& card : field.hero.cards) {
    const ro::sim::CardRule* rule = ro::sim::FindCard(rules, card.card_item_id);
    card_slots_.push_back({.icon = SurvivorsItemIcon(card.card_item_id, tables),
                           .level = card.level,
                           .name = CardName(card.card_item_id, tables),
                           .description = rule != nullptr ? rule->description : ""});
  }
  hud_ = ro::ui::SurvivorsHudView{.level = field.hero.level,
                                  .exp_fill = Fill(field.hero.exp, ro::sim::TeamExpToNext(field)),
                                  .clock_ms = clock_ms,
                                  .kills = field.tally.kills,
                                  .zeny = field.hero.zeny,
                                  .skills = skill_slots_,
                                  .cards = card_slots_,
                                  .unread_whispers = static_cast<int>(facts.unread_whispers),
                                  .hero_fill = Fill(field.hero.hp, field.hero.max_hp)};
  if (field.night.open) {
    hud_.night_ms = std::uint64_t{ro::sim::NightStepsOf(field.tally)} * ro::sim::kSurvivorsStepMs;
  }
  if (const std::optional<CardVignetteShown> card = card_vignettes_.ShownAt(clock_ms)) {
    const ro::ui::SkinImage art = SurvivorsCardIllustration(card->card_item_id, tables);
    if (art.usable()) {
      hud_.found_card = ro::ui::SurvivorsHudCard{.illustration = art.id,
                                                 .size = ImVec2(art.width, art.height),
                                                 .fraction = card->fraction};
    }
  }
  // LE BOSS VIVANT : sa barre et son nom ; le premier suivi s'il y en a deux.
  edge_targets_.clear();
  const auto screen_of = [&facts](ro::sim::FieldPoint point) -> std::optional<glm::vec2> {
    if (facts.arena == nullptr) return std::nullopt;
    return facts.arena->ScreenOf(facts.arena->GroundAt(point), facts.width, facts.height);
  };
  // UN BOSS DE PASSAGE prend la barre, une flèche d'or et l'annonce des
  // secondes qui lui restent : c'est lui qu'on chasse ou qu'on laisse.
  bool treasure_shown = false;
  for (const ro::sim::SurvivorsBossTrack& track : field.boss_tracks) {
    const auto foe = std::ranges::find(field.foes, track.serial, &ro::sim::SurvivorsFoe::serial);
    if (foe == field.foes.end()) continue;
    const ro::sim::BossRule* rule = ro::sim::BossRuleOfTrack(field, track);
    const bool passing = rule != nullptr && rule->leaves_after_ms != 0;
    if (passing && !treasure_shown) {
      treasure_shown = true;
      hud_.boss_name = FoeName(foe->foe_id, tables);
      hud_.boss_fill = Fill(foe->hp, foe->max_hp);
      const std::uint64_t leaves_step =
          std::uint64_t{foe->born_step} + ro::sim::StepsOf(rule->leaves_after_ms);
      const std::uint64_t steps_left = leaves_step > field.step ? leaves_step - field.step : 0;
      const auto seconds_left = static_cast<unsigned>((steps_left + ro::sim::kStepsPerSecond - 1) /
                                                      ro::sim::kStepsPerSecond);
      std::snprintf(treasure_notice_.data(), treasure_notice_.size(),
                    ro::core::Tr("%s ! Il s'enfuit dans %u s"), FoeName(foe->foe_id, tables),
                    seconds_left);
      hud_.treasure_notice = treasure_notice_.data();
    } else if (hud_.boss_name == nullptr) {
      hud_.boss_name = FoeName(foe->foe_id, tables);
      hud_.boss_fill = Fill(foe->hp, foe->max_hp);
    }
    if (const std::optional<glm::vec2> at = screen_of(foe->position)) {
      edge_targets_.push_back({.screen_px = ImVec2(at->x, at->y),
                               .kind = passing ? ro::ui::SurvivorsEdgeKind::kTreasure
                                               : ro::ui::SurvivorsEdgeKind::kBoss});
    }
  }
  for (const ro::sim::SurvivorsPickup& pickup : field.pickups) {
    if (pickup.kind != ro::sim::PickupKind::kChest) continue;
    if (const std::optional<glm::vec2> at = screen_of(pickup.position)) {
      edge_targets_.push_back(
          {.screen_px = ImVec2(at->x, at->y), .kind = ro::ui::SurvivorsEdgeKind::kChest});
    }
  }
  if (facts.meeting_at.has_value() && facts.arena != nullptr) {
    if (const std::optional<glm::vec2> at = MeetingArrowScreen(
            *facts.arena, field.hero.position, *facts.meeting_at, facts.width, facts.height)) {
      edge_targets_.push_back({.screen_px = ImVec2(at->x, at->y),
                               .kind = ro::ui::SurvivorsEdgeKind::kMeeting,
                               .icon = facts.meeting_icon});
    }
  }
  hud_.edge_targets = edge_targets_;
  hud_.team_notice = facts.team_notice;
  hud_.minimap.shown = facts.minimap_shown;
  if (facts.minimap_shown) {
    SurvivorsMinimapDotsOf(field, rules, minimap_dots_);
    hud_.minimap.dots = minimap_dots_;
    hud_.minimap.hero_facing = field.hero.facing;
    hud_.minimap.screen_known =
        facts.arena != nullptr && ScreenCornersOf(*facts.arena, field.hero.position, facts.width,
                                                  facts.height, hud_.minimap.screen_corners_cells);
  }
  if (facts.arena != nullptr) {
    if (const std::optional<glm::vec2> hero_cell = facts.arena->hero_cell()) {
      if (const std::optional<glm::vec2> feet = facts.arena->ScreenOf(
              facts.arena->GroundAtCell(*hero_cell), facts.width, facts.height)) {
        hud_.hero_feet_px = ImVec2(feet->x, feet->y);
      }
    }
  }
  ComposeAllies(field, rules, facts, tables);
}

void SurvivorsViews::ComposeOffer(const SurvivorsField& field, const ro::sim::SurvivorsRules& rules,
                                  bool accepts_input, int pressed_card_key, bool typing,
                                  bool charges_withheld, std::uint16_t objective_skill_id,
                                  const SurvivorsCodexSeen* seen,
                                  std::span<const std::uint16_t> found_cards,
                                  const SurvivorsTables& tables) {
  offer_cards_.clear();
  const SurvivorsObjectivePath objective = SurvivorsObjectivePathOf(rules, objective_skill_id);
  for (const ro::sim::SurvivorsOffer& offer : field.offers) {
    ro::ui::SurvivorsOfferCard card;
    if (seen != nullptr && offer_cards_.size() < offer_recipes_.size()) {
      std::vector<ro::ui::SurvivorsOfferRecipe>& shown = offer_recipes_[offer_cards_.size()];
      ComposeOfferRecipes(rules, ro::sim::HeroAt(field, offer.hero_index),
                          ro::sim::ClassAt(field, offer.hero_index), offer, *seen, found_cards,
                          tables, shown);
      card.recipes = shown;
    }
    card.next_level = offer.next_level;
    switch (offer.kind) {
      case ro::sim::OfferKind::kNewSkill:
      case ro::sim::OfferKind::kSkillLevel: {
        const ro::sim::SurvivorsSkillRule* rule = ro::sim::FindSkill(rules, offer.id);
        card.icon = SurvivorsSkillIcon(offer.id, tables);
        card.name = SkillName(offer.id, tables);
        card.description = rule != nullptr ? rule->description : "";
        break;
      }
      case ro::sim::OfferKind::kNewCard:
      case ro::sim::OfferKind::kCardLevel: {
        const ro::sim::CardRule* rule = ro::sim::FindCard(rules, offer.id);
        const ro::ui::SkinImage art = SurvivorsCardIllustration(offer.id, tables);
        card.icon = art.usable() ? art.id : SurvivorsItemIcon(offer.id, tables);
        card.icon_size = art.usable() ? ImVec2(art.width, art.height) : ImVec2(0.0F, 0.0F);
        card.name = CardName(offer.id, tables);
        card.description = rule != nullptr ? rule->description : "";
        break;
      }
      case ro::sim::OfferKind::kHeal:
        card.name = ro::core::Tr("Soin");
        card.next_level = 1;
        break;
      case ro::sim::OfferKind::kZeny:
        card.name = ro::core::Tr("Zeny");
        card.next_level = 1;
        break;
    }
    const bool levels_up = offer.kind == ro::sim::OfferKind::kSkillLevel ||
                           offer.kind == ro::sim::OfferKind::kCardLevel;
    card.owned_level = levels_up ? std::max(0, offer.next_level - 1) : 0;
    card.objective = OfferServesObjective(objective, offer);
    offer_cards_.push_back(card);
  }
  offer_ = ro::ui::SurvivorsOfferView{.cards = offer_cards_,
                                      .accepts_input = accepts_input,
                                      .pressed_card_key = pressed_card_key,
                                      .typing = typing,
                                      .rerolls = field.rerolls_left,
                                      .skips = field.skips_left,
                                      .banishes = field.banishes_left,
                                      .charges_withheld = charges_withheld};
}

void SurvivorsViews::ComposeOfferRecipes(
    const ro::sim::SurvivorsRules& rules, const ro::sim::SurvivorsHero& hero,
    const ro::sim::ClassRule* hero_class, const ro::sim::SurvivorsOffer& offer,
    const SurvivorsCodexSeen& seen, std::span<const std::uint16_t> found_cards,
    const SurvivorsTables& tables, std::vector<ro::ui::SurvivorsOfferRecipe>& into) {
  into.clear();
  const bool card_offer =
      offer.kind == ro::sim::OfferKind::kNewCard || offer.kind == ro::sim::OfferKind::kCardLevel;
  for (const SurvivorsOfferRecipe& recipe :
       SurvivorsOfferRecipesOf(rules, hero, offer, seen, found_cards, hero_class)) {
    ro::ui::SurvivorsOfferRecipe shown{
        .partner =
            ro::ui::SurvivorsCodexLink{.ro_id = recipe.partner_id, .seen = recipe.partner_seen},
        .result = ro::ui::SurvivorsCodexLink{.ro_id = recipe.evolved_skill_id,
                                             .seen = recipe.evolved_seen},
        .union_of_two = recipe.union_of_two,
        .card_offer = card_offer,
        .completes = recipe.completes};
    NameCodexLink(shown.partner,
                  recipe.partner_is_skill ? CodexLinkKind::kSkill : CodexLinkKind::kItem, tables);
    NameCodexLink(shown.result, CodexLinkKind::kSkill, tables);
    into.push_back(shown);
  }
}

void SurvivorsViews::ComposeVote(const SurvivorsField& field, std::span<const std::string> names) {
  const auto name_of = [names](std::size_t hero_index) {
    return hero_index < names.size() ? names[hero_index].c_str() : "";
  };
  const auto votes_for = [&field](const ro::sim::SurvivorsAnswer& answer) {
    int votes = 0;
    for (const std::optional<ro::sim::SurvivorsAnswer>& ballot : field.ballots) {
      if (ballot.has_value() && *ballot == answer) ++votes;
    }
    return votes;
  };
  const std::optional<ro::sim::SurvivorsAnswer>& mine = field.ballots[field.stage];
  for (std::size_t index = 0; index < offer_cards_.size(); ++index) {
    const ro::sim::SurvivorsAnswer pick{.kind = ro::sim::AnswerKind::kPick,
                                        .offer_index = static_cast<std::uint8_t>(index)};
    offer_cards_[index].for_hero = name_of(field.offers[index].hero_index);
    offer_cards_[index].votes = votes_for(pick);
    offer_cards_[index].my_vote = mine.has_value() && *mine == pick;
  }
  offer_raises_.clear();
  if (field.leaves_left > 0) {
    for (std::size_t index = 0; index < ro::sim::HeroCount(field); ++index) {
      if (!ro::sim::HeroAt(field, index).down) continue;
      const ro::sim::SurvivorsAnswer raise{.kind = ro::sim::AnswerKind::kRaise,
                                           .offer_index = static_cast<std::uint8_t>(index)};
      offer_raises_.push_back(
          ro::ui::SurvivorsOfferRaise{.hero_index = static_cast<std::uint8_t>(index),
                                      .name = name_of(index),
                                      .votes = votes_for(raise),
                                      .my_vote = mine.has_value() && *mine == raise});
    }
  }
  offer_.voters = static_cast<int>(ro::sim::HeroCount(field));
  offer_.vote_time_left = field.vote_ticks_left == 0 ? 1.0F
                                                     : static_cast<float>(field.vote_ticks_left) /
                                                           static_cast<float>(ro::sim::kVoteTicks);
  offer_.leaves = field.leaves_left;
  offer_.raises = offer_raises_;
}

void SurvivorsViews::ComposeAllies(const SurvivorsField& field,
                                   const ro::sim::SurvivorsRules& rules,
                                   const SurvivorsViewFacts& facts, const SurvivorsTables& tables) {
  hud_allies_.clear();
  for (std::size_t index = 0; index < ro::sim::HeroCount(field); ++index) {
    if (index == field.stage) continue;
    const ro::sim::SurvivorsHero& hero = ro::sim::HeroAt(field, index);
    ro::ui::SurvivorsHudAlly ally;
    ally.name = index < facts.coop_names.size() ? facts.coop_names[index].c_str() : "";
    if (const ro::sim::ClassRule* hero_class = ro::sim::ClassAt(field, index);
        hero_class != nullptr) {
      ally.class_name = ShownClassName(rules, hero_class->class_id, tables);
    }
    ally.fill = Fill(hero.hp, hero.max_hp);
    ally.down = hero.down;
    if (facts.arena != nullptr) {
      if (const std::optional<glm::vec2> feet = facts.arena->ScreenOf(
              facts.arena->GroundAt(hero.position), facts.width, facts.height)) {
        ally.feet_px = ImVec2(feet->x, feet->y);
      }
    }
    hud_allies_.push_back(ally);
  }
  hud_.allies = hud_allies_;
}

void SurvivorsViews::ComposeChest(const SurvivorsStage& stage, const SurvivorsTables& tables) {
  chest_gains_.clear();
  for (const ro::sim::SurvivorsChestNews& chest : stage.chests()) {
    for (std::size_t rank = 0; rank < chest.gain_count && rank < chest.gains.size(); ++rank) {
      const ro::sim::SurvivorsChestGain& gain = chest.gains[rank];
      ro::ui::SurvivorsChestGainRow row{.level = gain.level};
      switch (gain.kind) {
        case ro::sim::ChestGainKind::kEvolution:
          row.icon = SurvivorsSkillIcon(gain.id, tables);
          row.name = SkillName(gain.id, tables);
          row.look = ro::ui::SurvivorsChestGainLook::kEvolution;
          break;
        case ro::sim::ChestGainKind::kSkillLevel:
          row.icon = SurvivorsSkillIcon(gain.id, tables);
          row.name = SkillName(gain.id, tables);
          break;
        case ro::sim::ChestGainKind::kCardLevel:
          row.icon = SurvivorsItemIcon(gain.id, tables);
          row.name = CardName(gain.id, tables);
          break;
        case ro::sim::ChestGainKind::kZeny:
          row.look = ro::ui::SurvivorsChestGainLook::kZeny;
          break;
      }
      chest_gains_.push_back(row);
    }
  }
  roulette_icons_.clear();
  for (const ro::ui::SurvivorsHudSlot& slot : skill_slots_) roulette_icons_.push_back(slot.icon);
  for (const ro::ui::SurvivorsHudSlot& slot : card_slots_) roulette_icons_.push_back(slot.icon);
  chest_ = ro::ui::SurvivorsChestView{.gains = chest_gains_,
                                      .roulette_icons = roulette_icons_,
                                      .elapsed_ms = stage.screen_elapsed_ms(),
                                      .list_shown = stage.chest_list_shown(),
                                      .accepts_input = stage.accepts_input()};
}

void SurvivorsViews::ComposePause(const SurvivorsStage& stage, const SurvivorsField* field,
                                  const SurvivorsViewFacts& facts) {
  measure_rows_.clear();
  count_rows_.clear();
  const bool measures_shown = MeasuresShown(facts.options, ro::core::kDevTools);
  if (measures_shown && facts.measures != nullptr) {
    for (std::size_t rank = 0; rank < kArenaMeasureCount; ++rank) {
      const MeasureSummary summary = facts.measures->Window(static_cast<ArenaMeasure>(rank));
      measure_rows_.push_back({.label = kMeasureLabels[rank],
                               .p50_ms = summary.p50_ms,
                               .p95_ms = summary.p95_ms,
                               .max_ms = summary.max_ms});
    }
    if (field != nullptr) {
      count_rows_.push_back(
          {.label = kFoesCountLabel, .value = static_cast<long long>(field->foes.size())});
    }
    if (facts.arena != nullptr) {
      count_rows_.push_back(
          {.label = kBodiesCountLabel,
           .value = static_cast<long long>(facts.arena->composer().drawn().size())});
      count_rows_.push_back({.label = kEffectsCountLabel,
                             .value = static_cast<long long>(facts.arena->effects().living())});
      const ArenaEffectBudget& budget = facts.arena->effects().budget();
      count_rows_.push_back(
          {.label = kSkippedEffectsLabel, .value = static_cast<long long>(budget.skipped_total())});
      count_rows_.push_back({.label = kRankedOutEffectsLabel,
                             .value = static_cast<long long>(budget.ranked_out_total())});
      count_rows_.push_back(
          {.label = kUnseenEffectsLabel, .value = static_cast<long long>(budget.unseen_total())});
    }
    count_rows_.push_back(
        {.label = kVoicesCountLabel, .value = static_cast<long long>(facts.busy_voices)});
  }
  pause_ = ro::ui::SurvivorsPauseView{
      .reason = ReasonOf(stage.pause_cause()),
      .alert_banner = facts.banner.has_value() ? BannerText(*facts.banner) : nullptr,
      .world_runs = stage.coop(),
      .in_night = field != nullptr && field->night.open,
      .accepts_input = stage.accepts_input(),
      .reduced_effects = facts.options.reduced_effects,
      .measures_offered = ro::core::kDevTools,
      .show_measures = measures_shown,
      .horde_sun_shadows = facts.options.horde_sun_shadows,
      .pause_while_typing = facts.options.pause_while_typing,
      .pause_on_focus_loss = facts.options.pause_on_focus_loss,
      .presence_shown = facts.options.presence_shown,
      .measures = measure_rows_,
      .counts = count_rows_};
}

void SurvivorsViews::ComposeNight(const SurvivorsStage& stage, const SurvivorsField& field) {
  night_ = ro::ui::SurvivorsNightView{.accepts_input = stage.accepts_input()};
  if (!stage.board().coop) return;
  for (std::size_t voter = 0; voter < ro::sim::HeroCount(field); ++voter) {
    if (field.voter_gone[voter]) continue;
    ++night_.voters;
    if (!field.ballots[voter].has_value()) continue;
    const bool goes = *field.ballots[voter] == ro::sim::kNightGoBallot;
    ++(goes ? night_.votes_go : night_.votes_end);
    if (voter == field.stage) night_.my_vote = goes;
  }
  night_.time_left =
      static_cast<float>(field.vote_ticks_left) / static_cast<float>(ro::sim::kNightVoteTicks);
}

void SurvivorsViews::ComposeSummary(const SurvivorsStage& stage,
                                    const ro::sim::SurvivorsRules& rules,
                                    const SurvivorsTables& tables) {
  const SurvivorsEnding* ending = stage.ending();
  summary_ = ro::ui::SurvivorsSummaryView{};
  summary_.accepts_input = stage.accepts_input();
  switch (stage.screen()) {
    case SurvivorsScreen::kDying:
      summary_.phase = ro::ui::SurvivorsEndPhase::kDeathVeil;
      break;
    case SurvivorsScreen::kWon:
      summary_.phase = ro::ui::SurvivorsEndPhase::kVictoryBanner;
      break;
    default:
      summary_.phase = ro::ui::SurvivorsEndPhase::kSummary;
      break;
  }
  if (ending == nullptr) return;
  summary_.outcome = EndOutcomeOf(ending->tally.outcome);
  const std::uint32_t night_steps = ro::sim::NightStepsOf(ending->tally);
  summary_.survived_ms =
      std::uint64_t{ending->tally.survived_steps - night_steps} * ro::sim::kSurvivorsStepMs;
  if (ending->tally.night_from_step != 0) {
    summary_.night_ms = std::uint64_t{night_steps} * ro::sim::kSurvivorsStepMs;
  }
  summary_.level = ending->tally.level;
  const auto hero_class =
      std::ranges::find(rules.classes, ending->class_id, &ro::sim::ClassRule::class_id);
  if (hero_class != rules.classes.end()) {
    summary_.job_name = JobName(EndingJobOf(*hero_class, *ending), tables);
  }
  foe_rows_.clear();
  for (const ro::sim::SurvivorsCount& count : ending->recap.kills_by_foe) {
    foe_rows_.push_back({.name = FoeName(count.id, tables), .kills = count.value});
  }
  skill_rows_.clear();
  for (const ro::sim::SurvivorsCount& count : ending->recap.damage_by_skill) {
    skill_rows_.push_back({.icon = SurvivorsSkillIcon(count.id, tables),
                           .name = SkillName(count.id, tables),
                           .damage = count.value});
  }
  card_rows_.clear();
  for (const ro::sim::OwnedCard& card : ending->cards) {
    const ro::ui::SkinImage art = SurvivorsCardIllustration(card.card_item_id, tables);
    card_rows_.push_back({.illustration = art.id,
                          .illustration_size = ImVec2(art.width, art.height),
                          .name = CardName(card.card_item_id, tables),
                          .level = card.level});
  }
  summary_.foes = foe_rows_;
  summary_.skills = skill_rows_;
  summary_.cards = card_rows_;
  summary_.zeny = ending->zeny;
}

}  // namespace moonclient
