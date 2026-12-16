#include "survivors/survivors_book.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ro/core/i18n.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_meta.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_records.h"
#include "ro/sim/survivors_score.h"
#include "ro/sim/survivors_state.h"

namespace moonclient {
namespace {

// Sight se débloque par une partie survécue cinq minutes.
constexpr std::uint64_t kSightSurvivedMs = 5ULL * 60 * 1000;
// Frost Diver se débloque par 500 glaçages au cumul.
constexpr std::uint64_t kFrostDiverChills = 500;
// Earth Spike se débloque par 300 monstres Wind vaincus au cumul.
constexpr std::uint64_t kEarthSpikeWindKills = 300;
// Thunderstorm se débloque par le niveau 25 atteint en une partie.
constexpr std::uint64_t kThunderstormLevel = 25;
// Water Ball se débloque par 500 monstres Fire vaincus au cumul.
constexpr std::uint64_t kWaterBallFireKills = 500;
// Ice Wall se débloque par une partie survécue dix minutes.
constexpr std::uint64_t kIceWallSurvivedMs = 10ULL * 60 * 1000;

constexpr std::array<SurvivorsUnlock, 12> kUnlocks{{
    {.key = "golem_card", .condition = UnlockCondition::kCardFound},
    {.key = "mastering_card", .condition = UnlockCondition::kCardFound},
    {.key = "eclipse_card", .condition = UnlockCondition::kCardFound},
    {.key = "dragon_fly_card", .condition = UnlockCondition::kCardFound},
    {.key = "vagabond_wolf_card", .condition = UnlockCondition::kCardFound},
    {.key = "baphomet_card", .condition = UnlockCondition::kCardFound},
    {.key = "sight", .condition = UnlockCondition::kFeat},
    {.key = "frost_diver", .condition = UnlockCondition::kFeat},
    {.key = "earth_spike", .condition = UnlockCondition::kFeat},
    {.key = "thunderstorm", .condition = UnlockCondition::kFeat},
    {.key = "water_ball", .condition = UnlockCondition::kFeat},
    {.key = "ice_wall", .condition = UnlockCondition::kFeat},
}};

constexpr std::array<SurvivorsFeat, 10> kFeats{{
    {.key = "sight", .counter = FeatCounter::kBestSurvivedMs, .threshold = kSightSurvivedMs},
    {.key = "frost_diver", .counter = FeatCounter::kChills, .threshold = kFrostDiverChills},
    {.key = "earth_spike", .counter = FeatCounter::kWindKills, .threshold = kEarthSpikeWindKills},
    {.key = "thunderstorm", .counter = FeatCounter::kBestLevel, .threshold = kThunderstormLevel},
    {.key = "water_ball", .counter = FeatCounter::kFireKills, .threshold = kWaterBallFireKills},
    {.key = "ice_wall", .counter = FeatCounter::kBestSurvivedMs, .threshold = kIceWallSurvivedMs},
    {.key = kMeetingFeat.data(), .counter = FeatCounter::kMet, .threshold = 1},
    {.key = kArcherMeetingFeat.data(), .counter = FeatCounter::kMet, .threshold = 1},
    {.key = kMerchantMeetingFeat.data(), .counter = FeatCounter::kMet, .threshold = 1},
    {.key = kCrusaderMeetingFeat.data(), .counter = FeatCounter::kMet, .threshold = 1},
}};

// LES CLASSES QUI SE DÉBLOQUENT, chacune par un exploit du carnet. Le
// Chevalier partage celui d'Ice Wall ; le Voleur, l'Archer, le Marchand et le
// Croisé ont le leur.
struct ClassUnlock {
  std::string_view class_key;
  std::string_view feat_key;
};
constexpr std::array<ClassUnlock, 5> kClassUnlocks{{
    {.class_key = "knight", .feat_key = "ice_wall"},
    {.class_key = "thief", .feat_key = kMeetingFeat},
    {.class_key = "archer", .feat_key = kArcherMeetingFeat},
    {.class_key = "merchant", .feat_key = kMerchantMeetingFeat},
    {.class_key = "crusader", .feat_key = kCrusaderMeetingFeat},
}};

[[nodiscard]] std::uint64_t SaturatedAdd(std::uint64_t total, std::uint64_t amount) noexcept {
  constexpr std::uint64_t kMost = std::numeric_limits<std::uint64_t>::max();
  return amount > kMost - total ? kMost : total + amount;
}

// `zeny` majorés de `pct` %, arrondis vers le bas, sans jamais déborder.
[[nodiscard]] std::uint64_t MajoredZeny(std::uint64_t zeny, std::uint64_t pct) noexcept {
  constexpr std::uint64_t kPercent = 100;
  return SaturatedAdd(zeny, zeny / kPercent * pct + zeny % kPercent * pct / kPercent);
}

[[nodiscard]] std::int64_t FloorDivide(std::int64_t value, std::int64_t by) noexcept {
  const std::int64_t quotient = value / by;
  return (value % by != 0 && (value < 0) != (by < 0)) ? quotient - 1 : quotient;
}

[[nodiscard]] bool HasCard(const SurvivorsSave& save, std::string_view key) {
  // Une carte d'une autre forme, qu'un client plus récent a écrite, a été
  // trouvée elle aussi.
  return std::ranges::any_of(
             save.album.cards,
             [key](const SurvivorsAlbumCard& card) { return card.key == key && card.found > 0; }) ||
         std::ranges::any_of(save.album.foreign_cards, [key](const SurvivorsForeignEntry& entry) {
           return entry.key == key;
         });
}

[[nodiscard]] bool HasFeat(const SurvivorsSave& save, std::string_view key) {
  return std::ranges::find(save.album.feats, key) != save.album.feats.end() ||
         std::ranges::any_of(save.album.foreign_feats, [key](const SurvivorsForeignEntry& entry) {
           return entry.key == key;
         });
}

// L'Id d'un skill ou d'une carte de la réserve de la classe, par sa clé.
[[nodiscard]] std::optional<std::uint16_t> PoolIdOf(const ro::sim::SurvivorsRules& rules,
                                                    const ro::sim::ClassRule& class_rule,
                                                    std::string_view key) {
  for (const std::uint16_t skill_id : class_rule.skill_pool) {
    const ro::sim::SurvivorsSkillRule* skill = ro::sim::FindSkill(rules, skill_id);
    if (skill != nullptr && key == skill->key) return skill_id;
  }
  for (const std::uint16_t card_item_id : class_rule.card_pool) {
    const ro::sim::CardRule* card = ro::sim::FindCard(rules, card_item_id);
    if (card != nullptr && key == card->key) return card_item_id;
  }
  return std::nullopt;
}

[[nodiscard]] std::uint64_t CounterOf(const SurvivorsAlbumCounters& counters,
                                      FeatCounter counter) noexcept {
  switch (counter) {
    case FeatCounter::kBestSurvivedMs:
      return counters.best_survived_ms;
    case FeatCounter::kChills:
      return counters.chills;
    case FeatCounter::kWindKills:
      return counters.wind_kills;
    case FeatCounter::kBestLevel:
      return counters.best_level;
    case FeatCounter::kFireKills:
      return counters.fire_kills;
    // Une rencontre s'inscrit d'elle-même : aucun compteur ne l'atteint.
    case FeatCounter::kMet:
      break;
  }
  return 0;
}

// Les cartes ramassées entrent dans l'Album ; rend celles qui y entrent pour
// la première fois.
[[nodiscard]] std::vector<std::uint16_t> FileCards(const ro::sim::SurvivorsRules& rules,
                                                   SurvivorsAlbum& album,
                                                   std::span<const std::uint16_t> cards_found,
                                                   std::int64_t now_utc_s) {
  std::vector<std::uint16_t> new_cards;
  for (const std::uint16_t card_item_id : cards_found) {
    const ro::sim::CardRule* rule = ro::sim::FindCard(rules, card_item_id);
    if (rule == nullptr) continue;
    const std::string_view key = rule->key;
    auto card = std::ranges::find_if(
        album.cards, [key](const SurvivorsAlbumCard& kept) { return kept.key == key; });
    if (card == album.cards.end()) {
      album.cards.push_back(SurvivorsAlbumCard{.key = std::string(key)});
      card = std::prev(album.cards.end());
    }
    if (card->found == 0) {
      card->first_found_day = FloorDivide(now_utc_s, ro::sim::kSecondsPerDay);
      new_cards.push_back(card_item_id);
    }
    if (card->found < std::numeric_limits<std::uint32_t>::max()) ++card->found;
  }
  return new_cards;
}

// Les compteurs qu'une fin fait monter, le nombre de parties excepté.
void CountEnding(const ro::sim::SurvivorsRules& rules, SurvivorsAlbumCounters& counters,
                 const SurvivorsEnding& ending) {
  counters.chills = SaturatedAdd(counters.chills, ending.recap.chills);
  for (const ro::sim::SurvivorsCount& kills : ending.recap.kills_by_foe) {
    const ro::sim::FoeRule* foe = ro::sim::FindFoe(rules, kills.id);
    if (foe != nullptr && foe->element == ro::sim::SurvivorsElement::kWind) {
      counters.wind_kills = SaturatedAdd(counters.wind_kills, kills.value);
    }
    if (foe != nullptr && foe->element == ro::sim::SurvivorsElement::kFire) {
      counters.fire_kills = SaturatedAdd(counters.fire_kills, kills.value);
    }
  }
  counters.best_level = std::max(counters.best_level, ending.tally.level);
  const std::uint64_t survived_ms =
      std::uint64_t{ending.tally.survived_steps} * ro::sim::kSurvivorsStepMs;
  counters.best_survived_ms = static_cast<std::uint32_t>(std::max<std::uint64_t>(
      counters.best_survived_ms,
      std::min<std::uint64_t>(survived_ms, std::numeric_limits<std::uint32_t>::max())));
}

[[nodiscard]] std::vector<std::string> ReachFeats(SurvivorsSave& save) {
  std::vector<std::string> reached;
  for (const SurvivorsFeat& feat : kFeats) {
    if (HasFeat(save, feat.key)) continue;
    if (CounterOf(save.album.counters, feat.counter) < feat.threshold) continue;
    save.album.feats.emplace_back(feat.key);
    reached.emplace_back(feat.key);
  }
  return reached;
}

// Le tableau de mêmes clés, ajouté vide s'il manque.
[[nodiscard]] SurvivorsBoard& BoardOf(SurvivorsSave& save, std::string_view class_key,
                                      std::string_view arena_key, std::string_view board_key,
                                      const ro::sim::IsoWeek& week) {
  auto board = std::ranges::find_if(save.records, [&](const SurvivorsBoard& kept) {
    return kept.class_key == class_key && kept.arena_key == arena_key &&
           kept.board_key == board_key && kept.week == week;
  });
  if (board != save.records.end()) return *board;
  save.records.push_back(SurvivorsBoard{.class_key = std::string(class_key),
                                        .arena_key = std::string(arena_key),
                                        .board_key = std::string(board_key),
                                        .week = week});
  return save.records.back();
}

// Q11 : une semaine passée ne garde que sa meilleure partie.
void TrimPastChallengeWeeks(SurvivorsSave& save, const ro::sim::IsoWeek& current_week) {
  for (SurvivorsBoard& board : save.records) {
    if (board.board_key == kChallengeBoardKey && board.week != current_week &&
        board.runs.size() > 1) {
      board.runs.resize(1);
    }
  }
}

[[nodiscard]] RecordVerdict ChallengeVerdict(const ro::sim::SurvivorsRules& rules,
                                             const ro::sim::SurvivorsStart& start,
                                             const ro::sim::IsoWeek& week) {
  if (!ro::sim::IsNeutralStart(start)) return RecordVerdict::kNotNeutral;
  const ro::sim::ClassRule* class_rule = ro::sim::FindClass(rules, start.class_id);
  if (week.week == 0 || class_rule == nullptr ||
      start.seed != ro::sim::SeedOfWeek(week.year, week.week) ||
      start.first_skill_id != ChallengeFirstSkill(rules, week)) {
    return RecordVerdict::kNotThisWeek;
  }
  return RecordVerdict::kPlaced;
}

// LA PARTIE AUX RECORDS : son verdict, son rang quand elle est inscrite, et le
// score à battre quand elle reste dehors. Les semaines passées du défi sont
// ensuite ramenées à leur meilleure partie ; une partie qui y entre derrière
// cette meilleure n'y reste pas.
[[nodiscard]] RecordVerdict Inscribe(const ro::sim::SurvivorsRules& rules, SurvivorsSave& save,
                                     const SurvivorsEnding& ending,
                                     const ro::sim::SurvivorsStart& start, std::int64_t now_utc_s,
                                     SurvivorsCredit& credit) {
  const std::uint64_t score = credit.score;
  std::optional<std::size_t>& rank = credit.record_rank;
  const ro::sim::IsoWeek current_week = IsoWeekOfUtc(now_utc_s);
  TrimPastChallengeWeeks(save, current_week);
  const ro::sim::SurvivorsTally& tally = ending.tally;
  if (tally.outcome == ro::sim::SurvivorsOutcome::kAbandoned) return RecordVerdict::kAbandoned;
  // Une partie d'équipe compte pour les déblocages, mais ne se mêle pas aux records
  // d'un joueur seul.
  if (ending.board.coop) return RecordVerdict::kAbandoned;
  const bool challenge = ending.board.kind == SurvivorsBoardKind::kChallenge;
  const bool ranked = ending.board.kind == SurvivorsBoardKind::kRanked;
  if (challenge) {
    const RecordVerdict verdict = ChallengeVerdict(rules, start, ending.board.week);
    if (verdict != RecordVerdict::kPlaced) return verdict;
  }
  // Le tableau local des parties classées (Q8) ne garde que des départs neutres.
  if (ranked && !ro::sim::IsNeutralStart(start)) return RecordVerdict::kNotNeutral;
  const ro::sim::ClassRule* class_rule = ro::sim::FindClass(rules, start.class_id);
  const ro::sim::ArenaRule* arena_rule = ro::sim::FindArena(rules, start.arena_id);
  const ro::sim::SurvivorsSkillRule* first_skill = ro::sim::FindSkill(rules, start.first_skill_id);
  const ro::sim::IsoWeek week = challenge ? ending.board.week : ro::sim::IsoWeek{};
  const ro::sim::SurvivorsRecord record{
      .score = score,
      .survived_ms = static_cast<std::uint32_t>(
          std::min<std::uint64_t>(std::uint64_t{tally.survived_steps} * ro::sim::kSurvivorsStepMs,
                                  std::numeric_limits<std::uint32_t>::max())),
      .level = tally.level,
      .outcome = tally.outcome,
      .kills = tally.kills,
      .cursed_water = start.cursed_water,
      .ruleset = rules.ruleset_version,
      .first_skill_key = first_skill != nullptr ? first_skill->key : "",
      .seed = start.seed,
      .played_at_utc_s = now_utc_s,
      .week = week};
  const std::string_view board_key = challenge ? kChallengeBoardKey
                                     : ranked  ? kRankedBoardKey
                                               : kFreeBoardKey;
  SurvivorsBoard& board = BoardOf(save, class_rule != nullptr ? class_rule->key : "",
                                  arena_rule != nullptr ? arena_rule->key : "", board_key, week);
  rank = ro::sim::PlaceRecord(board.runs, record);
  TrimPastChallengeWeeks(save, current_week);
  if (rank.has_value() && *rank >= board.runs.size()) rank.reset();
  if (rank.has_value()) return RecordVerdict::kPlaced;
  // Le score à battre se lit parmi les seules parties des mêmes règles.
  for (const ro::sim::SurvivorsRecord& kept : board.runs) {
    if (kept.ruleset == record.ruleset) credit.score_to_beat = kept.score;
  }
  return RecordVerdict::kBelowBoard;
}

}  // namespace

std::span<const SurvivorsUnlock> ShippedSurvivorsUnlocks() { return kUnlocks; }

std::span<const SurvivorsFeat> ShippedSurvivorsFeats() { return kFeats; }

std::uint64_t FeatProgressOf(const SurvivorsSave& save, const SurvivorsFeat& feat) {
  if (feat.counter == FeatCounter::kMet) return HasFeat(save, feat.key) ? feat.threshold : 0;
  return CounterOf(save.album.counters, feat.counter);
}

bool FeatReached(const SurvivorsSave& save, const SurvivorsFeat& feat) {
  return HasFeat(save, feat.key);
}

bool InscribeFeat(SurvivorsSave& save, std::string_view key) {
  if (HasFeat(save, key)) return false;
  save.album.feats.emplace_back(key);
  return true;
}

const SurvivorsBoard* FindBoard(const SurvivorsSave& save, std::string_view class_key,
                                std::string_view arena_key, std::string_view board_key,
                                const ro::sim::IsoWeek& week) {
  const auto board = std::ranges::find_if(save.records, [&](const SurvivorsBoard& kept) {
    return kept.class_key == class_key && kept.arena_key == arena_key &&
           kept.board_key == board_key && kept.week == week;
  });
  return board != save.records.end() ? &*board : nullptr;
}

bool IsUnlocked(const SurvivorsSave& save, const SurvivorsUnlock& unlock) {
  switch (unlock.condition) {
    case UnlockCondition::kCardFound:
      return HasCard(save, unlock.key);
    case UnlockCondition::kFeat:
      return HasFeat(save, unlock.key);
  }
  return false;
}

std::vector<std::uint16_t> LockedIdsOf(const ro::sim::SurvivorsRules& rules,
                                       const ro::sim::ClassRule& class_rule,
                                       const SurvivorsSave& save) {
  std::vector<std::uint16_t> locked;
  for (const SurvivorsUnlock& unlock : kUnlocks) {
    if (IsUnlocked(save, unlock)) continue;
    const std::optional<std::uint16_t> id = PoolIdOf(rules, class_rule, unlock.key);
    if (id.has_value() && std::ranges::find(locked, *id) == locked.end()) locked.push_back(*id);
  }
  std::ranges::sort(locked);
  return locked;
}

const ro::sim::ArenaRule* DefaultArenaOf(const ro::sim::SurvivorsRules& rules) {
  return ro::sim::FirstRankedArena(rules);
}

const ro::sim::ArenaRule* FreeArenaOf(const ro::sim::SurvivorsRules& rules,
                                      std::uint16_t arena_id) {
  const ro::sim::ArenaRule* chosen = arena_id != 0 ? ro::sim::FindArena(rules, arena_id) : nullptr;
  return chosen != nullptr ? chosen : DefaultArenaOf(rules);
}

const char* ClassTitleOf(const ro::sim::ClassRule& class_rule) {
  const std::string_view key = class_rule.key;
  if (key == "mage") return ro::core::Tr("Wizard");
  if (key == "knight") return ro::core::Tr("Knight");
  if (key == "thief") return ro::core::Tr("Assassin");
  if (key == "archer") return ro::core::Tr("Hunter");
  if (key == "merchant") return ro::core::Tr("Alchemist");
  if (key == "crusader") return ro::core::Tr("Crusader");
  return nullptr;
}

std::string_view ClassUnlockFeat(const ro::sim::ClassRule& class_rule) {
  const auto found =
      std::ranges::find(kClassUnlocks, std::string_view(class_rule.key), &ClassUnlock::class_key);
  return found != kClassUnlocks.end() ? found->feat_key : std::string_view();
}

bool ClassUnlocked(const ro::sim::SurvivorsRules& rules, const ro::sim::ClassRule& class_rule,
                   const SurvivorsSave& save) {
  if (!rules.classes.empty() && rules.classes.front().class_id == class_rule.class_id) return true;
  const std::string_view feat = ClassUnlockFeat(class_rule);
  return feat.empty() || HasFeat(save, feat);
}

const ro::sim::ClassRule* ChosenClassOf(const ro::sim::SurvivorsRules& rules,
                                        const SurvivorsSave& save, std::uint16_t class_id) {
  if (rules.classes.empty()) return nullptr;
  const ro::sim::ClassRule* chosen = class_id != 0 ? ro::sim::FindClass(rules, class_id) : nullptr;
  if (chosen != nullptr && ClassUnlocked(rules, *chosen, save)) return chosen;
  return &rules.classes.front();
}

ro::sim::SurvivorsStart FreeStartOf(const ro::sim::SurvivorsRules& rules, const SurvivorsSave& save,
                                    std::uint64_t seed, std::uint16_t arena_id,
                                    std::uint16_t class_id) {
  const ro::sim::ArenaRule* arena = FreeArenaOf(rules, arena_id);
  const ro::sim::ClassRule* chosen_class = ChosenClassOf(rules, save, class_id);
  ro::sim::SurvivorsStart start{
      .seed = seed,
      .class_id = chosen_class == nullptr ? std::uint16_t{0} : chosen_class->class_id,
      .arena_id = arena == nullptr ? std::uint16_t{0} : arena->arena_id,
      .first_skill_id = 0,
      .loadout = {}};
  // Un carnet plus généreux que les règles ne fait pas refuser la partie : la
  // Cursed Water se ramène au plus haut rang que les règles connaissent.
  const std::size_t most_cursed_water =
      rules.cursed_water.empty() ? 0 : rules.cursed_water.size() - 1;
  start.cursed_water =
      static_cast<std::uint8_t>(std::min<std::size_t>(save.meta.cursed_water, most_cursed_water));
  if (chosen_class == nullptr) return start;
  const ro::sim::ClassRule& class_rule = *chosen_class;
  const ro::sim::SurvivorsMetaStart meta =
      ro::sim::LoadoutOf(ro::sim::ShippedSurvivorsMeta(), save.meta.ranks, class_rule);
  start.loadout = meta.loadout;
  start.lives = meta.lives;
  start.locked_ids = LockedIdsOf(rules, class_rule, save);
  return start;
}

ro::sim::IsoWeek IsoWeekOfUtc(std::int64_t utc_s) noexcept {
  return ro::sim::IsoWeekOfInstant(utc_s);
}

std::uint16_t ChallengeFirstSkill(const ro::sim::SurvivorsRules& rules,
                                  const ro::sim::IsoWeek& week) {
  return ro::sim::WeekChallengeSkill(rules, week);
}

ro::sim::SurvivorsStart ChallengeStartOf(const ro::sim::SurvivorsRules& rules,
                                         const ro::sim::IsoWeek& week, std::uint16_t class_id,
                                         std::uint16_t arena_id) {
  return ro::sim::WeekChallengeStart(rules, week, class_id, arena_id);
}

std::uint64_t WithoutMinimapZeny(std::uint64_t zeny, bool without_minimap) noexcept {
  return without_minimap ? MajoredZeny(zeny, kWithoutMinimapZenyPct) : zeny;
}

std::uint64_t WithoutRecipeHintsZeny(std::uint64_t zeny, bool without_recipe_hints) noexcept {
  return without_recipe_hints ? MajoredZeny(zeny, kWithoutRecipeHintsZenyPct) : zeny;
}

std::uint64_t WithoutPillarsZeny(std::uint64_t zeny, bool without_pillars) noexcept {
  return without_pillars ? MajoredZeny(zeny, kWithoutPillarsZenyPct) : zeny;
}

namespace {

// Les Zeny d'une fin, toutes majorations comprises.
[[nodiscard]] std::uint64_t ZenyOfEnding(const SurvivorsEnding& ending,
                                         const ro::sim::SurvivorsStart& start) {
  const bool free_board = ending.board.kind == SurvivorsBoardKind::kFree;
  return WithoutPillarsZeny(
      WithoutRecipeHintsZeny(
          WithoutMinimapZeny(ro::sim::CursedWaterZeny(
                                 ro::sim::RunZeny(ending.tally, ending.zeny, ending.tally.outcome),
                                 start.cursed_water),
                             ending.board.without_minimap && free_board),
          ending.board.without_recipe_hints && free_board),
      ending.board.without_pillars && free_board);
}

// La Nuit au tableau de sa classe et de son arène : son rang, ou rien.
[[nodiscard]] std::optional<std::size_t> InscribeNight(const ro::sim::SurvivorsRules& rules,
                                                       SurvivorsSave& save,
                                                       const SurvivorsEnding& ending,
                                                       const ro::sim::SurvivorsStart& start,
                                                       std::int64_t now_utc_s) {
  const std::uint32_t night_steps = ro::sim::NightStepsOf(ending.tally);
  const ro::sim::ClassRule* class_rule = ro::sim::FindClass(rules, start.class_id);
  const ro::sim::ArenaRule* arena_rule = ro::sim::FindArena(rules, start.arena_id);
  const ro::sim::SurvivorsSkillRule* first_skill = ro::sim::FindSkill(rules, start.first_skill_id);
  const ro::sim::SurvivorsRecord record{
      .score = night_steps,
      .survived_ms = night_steps * ro::sim::kSurvivorsStepMs,
      .level = ending.tally.level,
      .outcome = ending.tally.outcome,
      .kills = ending.tally.kills,
      .cursed_water = start.cursed_water,
      .ruleset = rules.ruleset_version,
      .first_skill_key = first_skill != nullptr ? first_skill->key : "",
      .seed = start.seed,
      .played_at_utc_s = now_utc_s};
  SurvivorsBoard& board =
      BoardOf(save, class_rule != nullptr ? class_rule->key : "",
              arena_rule != nullptr ? arena_rule->key : "",
              ending.board.coop ? kTeamNightBoardKey : kNightBoardKey, ro::sim::IsoWeek{});
  return ro::sim::PlaceRecord(board.runs, record);
}

}  // namespace

void CreditNight(const ro::sim::SurvivorsRules& rules, SurvivorsSave& save,
                 const SurvivorsEnding& ending, const ro::sim::SurvivorsStart& start,
                 std::int64_t now_utc_s, SurvivorsCredit& credit) {
  if (!ending.victory.has_value()) return;
  const SurvivorsEnding won = VictoryOf(ending);
  const std::uint64_t whole_zeny = ZenyOfEnding(ending, start);
  const std::uint64_t won_zeny = ZenyOfEnding(won, start);
  const std::uint64_t gained = whole_zeny > won_zeny ? whole_zeny - won_zeny : 0;
  save.meta.zeny = SaturatedAdd(save.meta.zeny, gained);
  save.meta.zeny_earned = SaturatedAdd(save.meta.zeny_earned, gained);
  credit.zeny = SaturatedAdd(credit.zeny, gained);
  credit.zeny_balance = save.meta.zeny;

  // CE QUI S'EST AJOUTÉ DEPUIS LA VICTOIRE : les cumuls en moins, les maximums
  // tels quels.
  SurvivorsEnding since = ending;
  const std::size_t won_cards =
      std::min(won.recap.cards_found.size(), since.recap.cards_found.size());
  since.recap.cards_found.erase(
      since.recap.cards_found.begin(),
      since.recap.cards_found.begin() + static_cast<std::ptrdiff_t>(won_cards));
  since.recap.chills -= std::min(since.recap.chills, won.recap.chills);
  for (const ro::sim::SurvivorsCount& before : won.recap.kills_by_foe) {
    const auto kills =
        std::ranges::find(since.recap.kills_by_foe, before.id, &ro::sim::SurvivorsCount::id);
    if (kills != since.recap.kills_by_foe.end()) {
      kills->value -= std::min(kills->value, before.value);
    }
  }
  const std::vector<std::uint16_t> cards =
      FileCards(rules, save.album, since.recap.cards_found, now_utc_s);
  credit.new_cards.insert(credit.new_cards.end(), cards.begin(), cards.end());
  CountEnding(rules, save.album.counters, since);
  for (std::string& feat : ReachFeats(save)) credit.new_feats.push_back(std::move(feat));
  credit.night_steps = ro::sim::NightStepsOf(ending.tally);
  if (credit.night_steps > 0) {
    credit.night_rank = InscribeNight(rules, save, ending, start, now_utc_s);
  }
}

SurvivorsCredit CreditRun(const ro::sim::SurvivorsRules& rules, SurvivorsSave& save,
                          const SurvivorsEnding& ending, const ro::sim::SurvivorsStart& start,
                          std::int64_t now_utc_s) {
  const ro::sim::SurvivorsTally& tally = ending.tally;
  SurvivorsCredit credit;
  credit.zeny = ZenyOfEnding(ending, start);
  save.meta.zeny = SaturatedAdd(save.meta.zeny, credit.zeny);
  save.meta.zeny_earned = SaturatedAdd(save.meta.zeny_earned, credit.zeny);
  credit.zeny_balance = save.meta.zeny;
  credit.score = ro::sim::FreeRunScore(tally, start.cursed_water);
  credit.new_cards = FileCards(rules, save.album, ending.recap.cards_found, now_utc_s);
  CountEnding(rules, save.album.counters, ending);
  if (save.album.counters.runs < std::numeric_limits<std::uint32_t>::max()) {
    ++save.album.counters.runs;
  }
  credit.new_feats = ReachFeats(save);

  credit.played_at_utc_s = now_utc_s;
  credit.record = Inscribe(rules, save, ending, start, now_utc_s, credit);
  return credit;
}

bool CreditSightings(SurvivorsSave& save, const SurvivorsCodexSeen& sightings) {
  return Merge(save.codex, sightings);
}

}  // namespace moonclient
