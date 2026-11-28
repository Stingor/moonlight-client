// LA MÉTA DANS LES VUES DU MODE SURVIVORS : l'accueil et ses fenêtres (Église,
// Kafra, Codex, records), le crédit de l'écran de fin et ce que le HUD montre
// du départ acheté. Les nombres viennent du carnet (`survivors_meta_desk.h`),
// dans l'ordre qu'il dit ; ici s'ajoutent les noms, les icônes et les
// illustrations des tables du jeu. Le classement s'y pose de même, lu dans la
// session par `survivors_ranking_desk.h` : ses noms viennent du serveur et ne
// se traduisent pas.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ro/core/i18n.h"
#include "ro/core/printed.h"
#include "ro/sim/survivors_meta.h"

#include "game/skin_image_of.h"
#include "game/survivors_views.h"
#include "survivors/arena_choice.h"
#include "survivors/survivors_book.h"
#include "survivors/survivors_looks.h"
#include "survivors/survivors_meeting.h"

namespace moonclient {
namespace {

// L'icône d'un succès gagné, à l'écran de fin : l'Emperium.
constexpr std::uint16_t kTrophyIconItem = 714;

[[nodiscard]] const ro::sim::SurvivorsMeta& Meta() { return ro::sim::ShippedSurvivorsMeta(); }

// Le nœud de l'arbre d'un skill nommé par son nom RO (`AL_BLESSING`).
[[nodiscard]] const ro::sim::SkillNode* NodeNamed(const char* idname,
                                                  const SurvivorsTables& tables) {
  return tables.skill_tree != nullptr ? tables.skill_tree->FindByName(idname) : nullptr;
}

// La durée de partie que demande l'exploit `feat_key`, en minutes ; 0 pour un
// exploit qui ne se compte pas en durée.
[[nodiscard]] std::uint64_t FeatMinutes(std::string_view feat_key) {
  constexpr std::uint64_t kMsPerMinute = 60ULL * 1000;
  for (const SurvivorsFeat& feat : ShippedSurvivorsFeats()) {
    if (feat.key == feat_key && feat.counter == FeatCounter::kBestSurvivedMs) {
      return feat.threshold / kMsPerMinute;
    }
  }
  return 0;
}

}  // namespace

void SurvivorsViews::ComposeClassChoices(const ro::sim::SurvivorsRules& rules,
                                         const SurvivorsSave& save, const SurvivorsTables& tables,
                                         std::uint16_t class_id,
                                         ro::ui::SurvivorsPrepareMeta& meta) {
  class_hints_.clear();
  class_choices_.clear();
  // Les textes d'abord : une liste qui grandit déplacerait les textes désignés.
  for (const ro::sim::ClassRule& class_rule : rules.classes) {
    const std::string_view feat = ClassUnlockFeat(class_rule);
    const std::uint64_t minutes = FeatMinutes(feat);
    if (feat == kMeetingFeat) {
      class_hints_.push_back(
          ro::core::Printed(ro::core::Tr("%s : il attend sur la prairie, en partie libre, seul."),
                            ClassName(class_rule, tables)));
    } else if (feat == kArcherMeetingFeat) {
      class_hints_.push_back(ro::core::Printed(
          ro::core::Tr("%s : il guette dans le désert jusqu'à 5:00, en partie libre, seul."),
          ClassName(class_rule, tables)));
    } else if (feat == kMerchantMeetingFeat) {
      class_hints_.push_back(ro::core::Printed(
          ro::core::Tr("%s : il attend sur la neige un héros qui porte %u zeny, en partie libre, "
                       "seul."),
          ClassName(class_rule, tables), static_cast<unsigned>(kMerchantZenyWanted)));
    } else if (feat == kCrusaderMeetingFeat) {
      class_hints_.push_back(ro::core::Printed(
          ro::core::Tr("%s : captif d'une cuve du Laboratoire, il sort pour le héros qui reste "
                       "contre la vitre, en partie libre, seul."),
          ClassName(class_rule, tables)));
    } else {
      class_hints_.push_back(
          minutes == 0
              ? std::string()
              : ro::core::Printed(ro::core::Tr("%s : une partie tenue %u:00 le débloque."),
                                  ClassName(class_rule, tables), static_cast<unsigned>(minutes)));
    }
  }
  for (std::size_t rank = 0; rank < rules.classes.size(); ++rank) {
    const ro::sim::ClassRule& class_rule = rules.classes[rank];
    class_choices_.push_back(
        ro::ui::SurvivorsClassChoice{.class_id = class_rule.class_id,
                                     .name = ClassName(class_rule, tables),
                                     .locked = !ClassUnlocked(rules, class_rule, save),
                                     .unlock_hint = class_hints_[rank].c_str()});
  }
  const ro::sim::ClassRule* chosen_class = ChosenClassOf(rules, save, class_id);
  meta.classes = class_choices_;
  meta.class_id = chosen_class != nullptr ? chosen_class->class_id : std::uint16_t{0};
}

const char* SurvivorsViews::ClassName(const ro::sim::ClassRule& class_rule,
                                      const SurvivorsTables& tables) {
  const char* title = ClassTitleOf(class_rule);
  return title != nullptr ? title : JobName(class_rule.job_id, tables);
}

const char* SurvivorsViews::ShownClassName(const ro::sim::SurvivorsRules& rules,
                                           std::uint16_t class_id, const SurvivorsTables& tables) {
  // Une seule classe : rien à distinguer, la classe ne se nomme pas.
  const ro::sim::ClassRule* class_rule = ro::sim::FindClass(rules, class_id);
  return class_rule != nullptr && rules.classes.size() > 1 ? ClassName(*class_rule, tables) : "";
}

void SurvivorsViews::ComposeMeta(ro::ui::SurvivorsPrepareView& prepare,
                                 SurvivorsMetaWindows& windows, const SurvivorsMetaDesk& desk,
                                 const SurvivorsBookMode& book,
                                 const ro::sim::SurvivorsRules& rules,
                                 const SurvivorsTables& tables, const SurvivorsRankingMode* ranking,
                                 std::uint32_t now_ms) {
  const SurvivorsSave& save = desk.save();
  const std::int64_t now_utc_s = book.now_utc();
  ro::ui::SurvivorsPrepareMeta meta =
      PrepareMetaOf(rules, save, book.chosen(), now_utc_s, book.chosen_class_id(), book.arena_id());
  const ro::sim::ClassRule* chosen_class = ChosenClassOf(rules, save, book.chosen_class_id());
  const std::uint16_t class_id =
      chosen_class != nullptr ? chosen_class->class_id : std::uint16_t{0};
  if (const std::uint16_t bolt = meta.challenge_bolt.skill_id; bolt != 0) {
    meta.challenge_bolt.icon = SurvivorsSkillIcon(bolt, tables);
    meta.challenge_bolt.name = SkillName(bolt, tables);
  }
  // LE CLASSEMENT N'A RIEN À L'ACCUEIL SERVICE FERMÉ : ni onglet, ni bouton,
  // ni compteur, ni l'onglet local des parties classées, ni le tableau.
  const bool ranking_open = ranking != nullptr && ranking->session().service_open();
  // LES ARÈNES : toute arène du catalogue, la prairie par défaut, partagée par
  // les trois onglets ; chacune a son tableau classé et son défi.
  arena_names_.clear();
  arena_choices_.clear();
  ranking_arena_choices_.clear();
  for (const ro::sim::ArenaRule& arena : rules.arenas) {
    arena_names_.push_back(ArenaNameOf(rules, arena, tables.map_names));
  }
  // Après les noms : une liste qui grandit déplacerait les textes désignés.
  for (std::size_t rank = 0; rank < rules.arenas.size(); ++rank) {
    const ro::ui::SurvivorsArenaChoice choice{.arena_id = rules.arenas[rank].arena_id,
                                              .name = arena_names_[rank].c_str()};
    arena_choices_.push_back(choice);
    if (rules.arenas[rank].ranked) ranking_arena_choices_.push_back(choice);
  }
  const ro::sim::ArenaRule* chosen_arena = FreeArenaOf(rules, book.arena_id());
  const std::uint16_t arena_id =
      chosen_arena != nullptr ? chosen_arena->arena_id : std::uint16_t{0};
  meta.arenas = arena_choices_;
  meta.arena_id = arena_id;
  // LE CLASSEMENT S'OUVRE SUR L'ARÈNE ET LA CLASSE DE L'ACCUEIL, puis montre
  // celles que le joueur choisit dans son en-tête, jusqu'à sa fermeture.
  if (!windows.ranking.open) {
    windows.ranking.arena_id = 0;
    windows.ranking.class_id = 0;
  }
  const SurvivorsBoardShown ranking_shown{
      .arena_id = windows.ranking.arena_id != 0 ? windows.ranking.arena_id : arena_id,
      .class_id = windows.ranking.class_id != 0 ? windows.ranking.class_id : class_id};
  if (ranking != nullptr) {
    meta.ranking =
        PrepareRankingOf(ranking->session(), ranking_rows_,
                         SurvivorsBoardShown{.arena_id = arena_id, .class_id = class_id});
    ComposeRankingWindow(*ranking, windows.ranking, windows.ranking_view, ranking_rows_,
                         ranking_shown, ShownClassName(rules, ranking_shown.class_id, tables));
  } else {
    windows.ranking.open = false;
  }
  ComposeClassChoices(rules, save, tables, book.chosen_class_id(), meta);
  windows.ranking_view.arenas = ranking_arena_choices_;
  windows.ranking_view.arena_id = ranking_shown.arena_id;
  // Les classes du classement : celles qui ont un tableau, verrouillées ou non.
  ranking_class_choices_.clear();
  for (const ro::ui::SurvivorsClassChoice& choice : class_choices_) {
    const ro::sim::ClassRule* class_rule = ro::sim::FindClass(rules, choice.class_id);
    if (class_rule == nullptr || class_rule->free_play_only) continue;
    ranking_class_choices_.push_back(
        ro::ui::SurvivorsClassChoice{.class_id = choice.class_id, .name = choice.name});
  }
  windows.ranking_view.classes = ranking_class_choices_;
  windows.ranking_view.class_id = ranking_shown.class_id;
  prepare.meta = meta;
  if (windows.church.open) ComposeShop(SurvivorsMetaShop::kChurch, windows, save, tables);
  if (windows.kafra.open) ComposeShop(SurvivorsMetaShop::kKafra, windows, save, tables);
  if (windows.codex.open) {
    ComposeCodex(windows, save, nullptr, rules, ChosenClassOf(rules, save, book.chosen_class_id()),
                 tables, now_ms);
  }
  // LES RECORDS S'OUVRENT SUR LA CLASSE DE L'ACCUEIL, puis montrent celle que
  // le joueur choisit dans leur en-tête, jusqu'à leur fermeture.
  if (!windows.records.open) windows.records.class_id = 0;
  if (windows.records.open) {
    const std::uint16_t asked_class_id =
        windows.records.class_id != 0 ? windows.records.class_id : book.chosen_class_id();
    const ro::sim::ClassRule* shown_class = ChosenClassOf(rules, save, asked_class_id);
    windows.records.class_id = shown_class != nullptr ? shown_class->class_id : std::uint16_t{0};
    const std::optional<SurvivorsCredit>& credit = book.credit();
    windows.records_view = RecordsViewOf(
        rules, save, now_utc_s,
        credit.has_value() ? std::optional<std::int64_t>(credit->played_at_utc_s) : std::nullopt,
        record_rows_, book.arena_id(), windows.records.class_id);
    windows.records_view.ranked_shown = ranking_open;
    windows.records_view.classes = class_choices_;
    windows.records_view.class_id = windows.records.class_id;
  }
}

void SurvivorsViews::ComposeRanking(const SurvivorsStage& stage, const SurvivorsViewFacts& facts,
                                    const ro::sim::SurvivorsRules& rules,
                                    const SurvivorsTables& tables, SurvivorsFrameView& view) {
  hud_.ranked = false;
  if (facts.ranking == nullptr) return;
  const SurvivorsRankingSession& session = facts.ranking->session();
  const SurvivorsBoardKind board = stage.board().kind;
  if (view.hud != nullptr) hud_.ranked = HudRankedOf(session, board);
  if (view.summary != nullptr) summary_.ranking = SummaryRankOf(session, board);
  if (stage.screen() != SurvivorsScreen::kSummary || facts.meta == nullptr) return;
  SurvivorsMetaWindows& meta = *facts.meta;
  // AU BILAN, LE TABLEAU EST CELUI DE L'ARÈNE ET DE LA CLASSE DE LA PARTIE.
  const SurvivorsBoardShown shown = SummaryBoardShown(stage);
  ComposeRankingWindow(*facts.ranking, meta.ranking, meta.ranking_view, ranking_rows_, shown,
                       ShownClassName(rules, shown.class_id, tables));
  if (!meta.ranking.open) return;
  view.ranking = &meta.ranking_view;
  view.ranking_state = &meta.ranking;
}

void SurvivorsViews::ComposeShop(SurvivorsMetaShop shop, SurvivorsMetaWindows& windows,
                                 const SurvivorsSave& save, const SurvivorsTables& tables) {
  const bool church = shop == SurvivorsMetaShop::kChurch;
  std::vector<ro::ui::SurvivorsShopRow>& rows = church ? church_rows_ : kafra_rows_;
  ShopRowsOf(save, shop, rows);
  if (church) {
    for (std::size_t rank = 0; rank < rows.size() && rank < Meta().blessings.size(); ++rank) {
      const ro::sim::BlessingRule& rule = Meta().blessings[rank];
      const ro::sim::SkillNode* node = NodeNamed(rule.skill_name, tables);
      rows[rank].icon = node != nullptr ? SurvivorsSkillIcon(node->id, tables) : ImTextureID{0};
      rows[rank].name = node != nullptr ? SkillName(node->id, tables) : rule.key;
    }
    windows.church_view = ShopViewOf(save, shop, rows);
    return;
  }
  for (std::size_t rank = 0; rank < rows.size() && rank < Meta().kafra.size(); ++rank) {
    const ro::sim::KafraRule& rule = Meta().kafra[rank];
    rows[rank].icon = SurvivorsItemIcon(rule.item_id, tables);
    rows[rank].name = CardName(rule.item_id, tables);
  }
  windows.kafra_view = ShopViewOf(save, shop, rows);
}

void SurvivorsViews::ComposeAlbum(SurvivorsMetaWindows& windows, const SurvivorsSave& save,
                                  const ro::sim::SurvivorsRules& rules,
                                  const ro::sim::ClassRule* album_class,
                                  const SurvivorsTables& tables) {
  const std::span<const std::uint16_t> pool =
      album_class != nullptr ? album_class->card_pool : std::span<const std::uint16_t>();
  AlbumCardsOf(rules, save, pool, album_cards_);
  for (std::size_t rank = 0; rank < album_cards_.size() && rank < pool.size(); ++rank) {
    ro::ui::SurvivorsAlbumEntry& entry = album_cards_[rank];
    const std::uint16_t card_item_id = pool[rank];
    entry.name = CardName(card_item_id, tables);
    // Une carte non trouvée ne charge même pas son illustration.
    if (entry.found > 0) {
      const ro::ui::SkinImage art = SurvivorsCardIllustration(card_item_id, tables);
      entry.illustration = art.id;
      entry.illustration_size = ImVec2(art.width, art.height);
    }
    const auto dropper =
        std::ranges::find(rules.foes, card_item_id, &ro::sim::FoeRule::card_item_id);
    if (dropper != rules.foes.end()) entry.dropped_by = FoeName(dropper->foe_id, tables);
    entry.held_by = CardHoldersOf(rules, card_item_id, tables);
  }
  FeatEntriesOf(save, album_feats_);
  NameFeats(album_feats_, rules, tables);
  ro::ui::SkinImage back;
  if (tables.item_icons != nullptr) {
    back = SkinImageOf(tables.item_icons->GetCollection(kGroundCardItem));
  }
  windows.album_view = ro::ui::SurvivorsAlbumView{.cards = album_cards_,
                                                  .card_back = back.id,
                                                  .card_back_size = ImVec2(back.width, back.height),
                                                  .feats = album_feats_};
}

const char* SurvivorsViews::CardHoldersOf(const ro::sim::SurvivorsRules& rules,
                                          std::uint16_t card_item_id,
                                          const SurvivorsTables& tables) {
  // UNE CARTE QUE TOUTES LES CLASSES NE PEUVENT PAS OBTENIR le dit : elle ne
  // tombe que si une classe de l'équipe la tient dans sa réserve.
  const auto [held, inserted] = card_holders_.try_emplace(card_item_id);
  if (inserted) {
    const std::vector<const ro::sim::ClassRule*> holders =
        ro::sim::ClassesHoldingCard(rules, card_item_id);
    if (holders.size() < rules.classes.size()) {
      for (const ro::sim::ClassRule* holder : holders) {
        if (!held->second.empty()) held->second += ", ";
        held->second += ClassName(*holder, tables);
      }
    }
  }
  return held->second.c_str();
}

void SurvivorsViews::NameFeats(std::span<ro::ui::SurvivorsFeatEntry> feats,
                               const ro::sim::SurvivorsRules& rules,
                               const SurvivorsTables& tables) {
  for (ro::ui::SurvivorsFeatEntry& feat : feats) {
    const std::string_view key = feat.key;
    const auto skill = std::ranges::find_if(
        rules.skills, [key](const ro::sim::SurvivorsSkillRule& rule) { return key == rule.key; });
    if (skill == rules.skills.end()) {
      // Un exploit sans skill de même clé se nomme par la classe qu'il débloque.
      const auto unlocked = std::ranges::find_if(
          rules.classes,
          [key](const ro::sim::ClassRule& rule) { return ClassUnlockFeat(rule) == key; });
      if (unlocked == rules.classes.end()) continue;
      feat.name = ClassName(*unlocked, tables);
      if (!unlocked->starter_skills.empty()) {
        feat.icon = SurvivorsSkillIcon(unlocked->starter_skills.front(), tables);
      }
      continue;
    }
    feat.icon = SurvivorsSkillIcon(skill->skill_id, tables);
    feat.name = SkillName(skill->skill_id, tables);
  }
}

void SurvivorsViews::ComposeCredit(const SurvivorsStage& stage,
                                   const ro::sim::SurvivorsRules& rules,
                                   const SurvivorsViewFacts& facts, const SurvivorsTables& tables) {
  // Les succès d'abord : un carnet qui n'a pas pu être crédité ne les cache pas.
  TrophyRowsOf(facts.trophies, trophy_rows_);
  if (!trophy_rows_.empty()) {
    const ImTextureID trophy_icon = SurvivorsItemIcon(kTrophyIconItem, tables);
    for (ro::ui::SurvivorsTrophyRow& trophy : trophy_rows_) trophy.icon = trophy_icon;
  }
  summary_.trophies = trophy_rows_;
  const SurvivorsEnding* ending = stage.ending();
  if (facts.credit == nullptr || facts.save == nullptr || ending == nullptr) return;
  ro::ui::SurvivorsCreditRows rows =
      CreditRowsOf(*facts.credit, *ending, *facts.save, credit_rows_);
  const std::span<const std::uint16_t> found = ending->recap.cards_found;
  for (std::size_t rank = 0; rank < credit_rows_.dropped.size() && rank < found.size(); ++rank) {
    ro::ui::SurvivorsDroppedCardRow& row = credit_rows_.dropped[rank];
    const ro::ui::SkinImage art = SurvivorsCardIllustration(found[rank], tables);
    row.illustration = art.id;
    row.illustration_size = ImVec2(art.width, art.height);
    row.name = CardName(found[rank], tables);
  }
  NameFeats(credit_rows_.feats, rules, tables);
  summary_.credit = rows;
}

void SurvivorsViews::ComposeHudMeta(const SurvivorsStage& stage,
                                    const ro::sim::SurvivorsField& field,
                                    const SurvivorsTables& tables) {
  hud_charges_.clear();
  const std::array<std::pair<ro::sim::KafraService, std::uint8_t>, ro::sim::kKafraServiceCount>
      charges{{{ro::sim::KafraService::kMagnifier, field.rerolls_left},
               {ro::sim::KafraService::kFlyWing, field.skips_left},
               {ro::sim::KafraService::kButterflyWing, field.banishes_left},
               {ro::sim::KafraService::kYggdrasilLeaf, field.leaves_left}}};
  for (const auto& [service, count] : charges) {
    if (count == 0) continue;
    const ro::sim::KafraRule* rule = ro::sim::FindKafra(Meta(), service);
    hud_charges_.push_back(ro::ui::SurvivorsHudCharge{
        .icon = rule != nullptr ? SurvivorsItemIcon(rule->item_id, tables) : ImTextureID{0},
        .count = count});
  }
  hud_.charges = hud_charges_;
  hud_.lives = field.lives_left;
  if (hud_.lives > 0) {
    const ro::sim::BlessingRule* resurrection =
        ro::sim::FindBlessing(Meta(), ro::sim::Blessing::kResurrection);
    const ro::sim::SkillNode* node =
        resurrection != nullptr ? NodeNamed(resurrection->skill_name, tables) : nullptr;
    hud_.life_icon = node != nullptr ? SurvivorsSkillIcon(node->id, tables) : ImTextureID{0};
  }
  hud_.challenge = stage.board().kind == SurvivorsBoardKind::kChallenge;
  hud_.cursed_water = field.start.cursed_water;
}

}  // namespace moonclient
