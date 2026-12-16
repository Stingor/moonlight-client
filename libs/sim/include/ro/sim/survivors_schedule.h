#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "ro/core/pcg32.h"
#include "ro/sim/survivors_rules.h"

namespace ro::sim {

// LE FLUX DU DÉROULÉ, le septième d'une partie : le tirage du départ, puis les
// Dead Branch (leur chute d'une élite, le mini-boss qu'elles invoquent). Rien
// d'autre ne le tire : un tirage de plus n'y décale ni les vagues ni les offres.
inline constexpr std::uint64_t kScheduleStream = 7;

// LE DÉROULÉ D'UNE PARTIE, tiré au départ par DrawSchedule.
struct SurvivorsSchedule {
  std::vector<EventRule> events;        // triés par at_ms
  std::vector<BossRule> bosses;         // triés par at_ms, le final en dernier
  std::vector<BossRule> branch_bosses;  // sans escorte, chaque espèce une fois
  std::vector<BossRule> night_bosses;   // les finals, qui ne le sont plus
};

// LE TIRAGE, dans cet ordre, sur `schedule_random` :
// - chaque acte de `arena.event_acts` : `picks` événements distincts de sa
//   réserve (un Below par tirage, sur ceux qui restent), puis, dans l'ordre de
//   la réserve, l'instant de chacun (un Below des secondes de sa fenêtre) ;
// - chaque créneau de `arena.boss_slots` : un Below de ses candidats ;
// - le Golden Thief Bug des règles, s'il en a : un Below de `odds` (0 : il
//   vient), puis un Below des secondes de sa fenêtre, tirés même quand il ne
//   vient pas.
// Les événements et les boss du contenu (`ContentOf` sous la graine) s'y
// ajoutent, puis chaque liste est triée, stable, par instant. Les mini-boss
// d'une Dead Branch sont les candidats des créneaux, dans leur ordre, chacun
// une fois ; sans créneau, les boss non finals du contenu.
[[nodiscard]] SurvivorsSchedule DrawSchedule(const SurvivorsRules& rules, const ArenaRule& arena,
                                             std::uint64_t run_seed, core::Pcg32& schedule_random);

// Vrai pour une arène dont le déroulé se tire : des actes ou des créneaux.
[[nodiscard]] bool DrawsSchedule(const ArenaRule& arena) noexcept;

// TOUT CE QUE LES RÈGLES PEUVENT FAIRE NAÎTRE, contenu par contenu : celui des
// règles, celui de chaque arène qui a le sien et chacun de ses tirages de boss,
// puis, pour chaque arène à déroulé tiré, son contenu POSSIBLE — chaque
// événement de ses réserves à l'ouverture de sa fenêtre, chaque candidat de
// ses créneaux une fois au plus tôt, et le Golden Thief Bug à l'ouverture de
// la sienne. L'objet tient les listes des contenus possibles : il ne se copie
// pas.
class SurvivorsContents {
 public:
  SurvivorsContents() = default;
  SurvivorsContents(const SurvivorsContents&) = delete;
  SurvivorsContents& operator=(const SurvivorsContents&) = delete;
  SurvivorsContents(SurvivorsContents&&) noexcept = default;
  SurvivorsContents& operator=(SurvivorsContents&&) noexcept = default;
  ~SurvivorsContents() = default;

  [[nodiscard]] auto begin() const noexcept { return contents_.begin(); }
  [[nodiscard]] auto end() const noexcept { return contents_.end(); }
  [[nodiscard]] std::size_t size() const noexcept { return contents_.size(); }
  [[nodiscard]] const ArenaContent& operator[](std::size_t index) const { return contents_[index]; }

 private:
  friend SurvivorsContents AllContents(const SurvivorsRules& rules);
  std::vector<ArenaContent> contents_;
  std::vector<std::vector<EventRule>> held_events_;
  std::vector<std::vector<BossRule>> held_bosses_;
};
[[nodiscard]] SurvivorsContents AllContents(const SurvivorsRules& rules);

}  // namespace ro::sim
