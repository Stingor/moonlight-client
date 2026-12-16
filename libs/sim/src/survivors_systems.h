#pragma once

// LES SYSTÈMES D'UNE PARTIE DU MODE SURVIVORS : une fonction libre par système,
// sur le champ entier. SurvivorsRun::Step les appelle dans un ordre fixé, écrit
// à un seul endroit (survivors_run.cpp) ; aucun système n'en appelle un autre,
// sauf les aides de dégâts, de statistiques et d'offres déclarées en fin de
// fichier. Deux systèmes d'un même fichier peuvent partager une aide interne :
// MoveHorde reconstruit la grille pour sa séparation par la même aide de
// survivors_horde.cpp que RebuildGrid. Les aides que plusieurs fichiers
// partagent (pourcentages saturés, niveau d'un skill, glissement contre les
// murs, cadre d'apparition, impasses du champ, monstre par serial, rayons)
// sont dans survivors_space.h ; celles que les archétypes de skill partagent
// (visée, plafonds, statuts) dans survivors_volley.h.
//
// En-tête PRIVÉ de `libs/sim/src`.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

namespace ro::sim::survivors {

// ── Les systèmes, dans l'ordre du pas ──────────────────────────────────────

// survivors_hero.cpp. Le héros prend le cap reçu, ramené dans [0,
// kHeadingSteps) (rien sur kNoHeading), puis avance de sa marche, axe par axe,
// contre les murs. Sous une Speed Potion, sa marche est majorée de l'objet.
void MoveHero(SurvivorsField& field, SurvivorsInput input);
// survivors_horde.cpp. Le champ de poursuite suit la case du héros.
void RefreshFlow(SurvivorsField& field);
// survivors_spawner.cpp. Vagues (et leurs meutes), plancher et boss.
void SpawnFoes(SurvivorsField& field);
// survivors_events.cpp. Les événements arrivés à leur heure (essaim, raid,
// anneau, groupe), sous le plafond des monstres, puis l'élite due, hors
// plafond.
void SpawnEvents(SurvivorsField& field);

// La flaque d'un comportement en `at` (survivors_progress.cpp) : armée dès ce
// pas, rien sans dégâts, rayon ou durée, ni au plafond des menaces au sol.
void LeavePuddle(SurvivorsField& field, const FoeBehaviour& behaviour, FieldPoint at);
// survivors_bosses.cpp. Le séisme `move` (BossMoveKind::kQuake) autour du
// héros le plus proche de `near`, annoncé au nom de `source_serial` (0 : aucun
// monstre), et la coulée qu'il laisse.
void StrikeQuake(SurvivorsField& field, FieldPoint near, std::uint32_t source_serial,
                 const BossMoveRule& move);
// survivors_bosses.cpp. Les scripts des boss en vie, dans l'ordre de leur
// naissance : l'escorte à l'arrivée, puis chaque coup actif dans sa phase de
// PV et prêt (invocation, bond, charge, séisme, hurlement, fuite), et le coup
// en cours qui mène le corps du boss. Le suivi d'un boss parti s'efface.
void RunBossScripts(SurvivorsField& field);
// survivors_behaviours.cpp. Le pas que mène le comportement d'un monstre :
// essaims et raids qui filent (et quittent la partie au loin), actes annoncés
// puis joués (tir, charge, bond, cachette), volant, voleur, tireur, immobile.
// Pose `previous_position` et `steered` de chaque monstre, sauf d'un boss
// qu'un coup mène (RunBossScripts les a posés).
void SteerFoes(SurvivorsField& field);
// survivors_horde.cpp. Recul (à la place du rappel et de la poursuite), rappel
// (jamais d'un essaim, jamais pour impasse d'un monstre qui traverse les murs),
// poursuite (aucune pour un gelé ni pour un monstre que SteerFoes a mené),
// séparation (sur une grille refaite après la poursuite, sans les monstres
// au-dessus de la horde), poussée du héros ; un monstre gelé y compte comme
// immobile.
void MoveHorde(SurvivorsField& field);
// survivors_barriers.cpp. LES BLOCS RETIENNENT LA HORDE, après sa marche : un
// monstre qui chevauche un bloc en est repoussé le long de son bord ; s'il
// peut frapper, il frappe le bloc et gèle. Un boss ou un mini-boss le brise.
void HoldBarriers(SurvivorsField& field);
// survivors_horde.cpp. `foe_points` et `foe_grid` reflètent `foes`.
void RebuildGrid(SurvivorsField& field);
// survivors_skills.cpp. Les salves dues, aiguillées par archétype : frappes
// promises, tirs chercheurs ou droits, orbites, éclats, novas, murs, piliers.
// Un niveau que CheckSurvivorsRules aurait refusé (quantité nulle, période ou
// vie d'orbite nulle, vitesse ou vie de tir nulle, aire ou longueur nulle) ne
// tire rien, sans diviser par zéro.
void FireSkills(SurvivorsField& field);
// Annonce `kind` pour chaque orbite allumée du héros en scène : un héros qui tombe
// les éteint et un héros relevé les rallume, sans attendre leur phase.
void TellOrbits(SurvivorsField& field, CastKind kind);
// survivors_skills.cpp. Les frappes arrivées à leur pas, et leurs rebonds.
void LandStrikes(SurvivorsField& field);
// survivors_blasts.cpp. Les éclats et les novas arrivés à leur pas.
void LandBlasts(SurvivorsField& field);
// survivors_shots.cpp. Les projectiles avancent, touchent, expirent.
void AdvanceShots(SurvivorsField& field);
// survivors_zones.cpp. Les murs et les piliers touchent, puis s'éteignent.
void AdvanceZones(SurvivorsField& field);
// survivors_summons.cpp. LES INVOCATIONS du héros en scène, dans l'ordre de
// leur naissance : celle dont le skill a quitté son emplacement ou dont la vie
// est finie part ; les autres, si le héros est debout, marchent, échangent leur
// place avec lui, soignent ou frappent.
void AdvanceSummons(SurvivorsField& field);
// survivors_skills.cpp. Les tics de poison dus sur les monstres que le héros en
// scène a empoisonnés. Un tic n'est ni un coup ni un critique ; il n'épargne pas
// le monstre, et il attend qu'un monstre caché reparaisse.
void TickPoison(SurvivorsField& field);
// survivors_progress.cpp. Les monstres à PV nuls tombent et laissent leur gemme,
// celle de l'XP qu'un voleur portait, leur flaque, et le coffre d'une élite ou
// d'un mini-boss. La chute du boss final pose kOver, kVictory.
void BuryFoes(SurvivorsField& field);
// survivors_threats.cpp. Les tirs des monstres avancent et touchent le héros ;
// les flaques et les séismes armés le blessent.
void AdvanceThreats(SurvivorsField& field);
// survivors_hero.cpp. Le contact des monstres, sauf des gelés et des cachés ;
// PV à 0 : kOver, kFell.
void TouchHero(SurvivorsField& field);
// survivors_progress.cpp. L'aimant, le ramassage, les montées de niveau.
void GatherGems(SurvivorsField& field);
// survivors_loot.cpp. Le héros casse les plantes qu'il touche, puis ramasse
// les objets à son contact et en applique l'effet, coffres compris. Une carte
// ramassée s'inscrit au récapitulatif, sans autre effet.
void GatherPickups(SurvivorsField& field);
// survivors_hero.cpp. Les PV par minute, accumulés pas à pas.
void Regenerate(SurvivorsField& field);
// survivors_plants.cpp. LA PLANTE DES TUÉS, au plus une par pas : quand les
// tués depuis la dernière naissance (`tally.kills` − `plant_kills_mark`)
// atteignent `plant_kills_per_minute` × m, où m = pas ÷ kStepsPerMinute + 1 est
// la minute en cours au début du pas (prolongation comprise), et que moins de
// `most_live_plants` plantes vivent (0 : sans plafond), une plante naît hors de
// l'écran :
// jusqu'à `spawn_tries_per_foe` essais TryFramePoint du flux décor (deux
// tirages chacun ; une case qui porte déjà une plante vaut un essai manqué),
// puis un PickWeighted de l'espèce. Le compteur repart alors
// de zéro ; l'excédent se perd. Au plafond, ou sans place, le compteur
// continue de compter et la naissance attend un pas où elle se fait. Rien
// pour des plantes posées par blocs.
void SowPlants(SurvivorsField& field);

// ── Les aides ──────────────────────────────────────────────────────────────

// survivors_plants.cpp. Au départ : par bloc de `plant_block_cells` de côté,
// lignes du sud au nord puis colonnes d'ouest en est, un Chance du flux décor
// de (cases praticables du bloc) sur `plant_cells_per_plant` ; si oui, un
// Below pour la case, parmi les praticables du bloc dans le même ordre, et un
// PickWeighted pour l'espèce. Rien sans plantes posées par blocs, ni sur un
// sol généré, qui n'a pas de bord à paver.
void PlantField(SurvivorsField& field);
// survivors_plants.cpp. LES PLANTES DU DÉPART des plantes au fil des tués :
// la i-ème sur le cap kPlantStartHeadings[i], à `plant_start_cells` cases de
// la case du héros sur chaque axe que le cap nomme, ramenée à la case
// praticable la plus proche dans l'anneau de recherche ; une case introuvable
// ou déjà plantée ne pose rien et ne tire rien. Un PickWeighted du flux décor
// par plante posée, pour l'espèce.
void SowStartPlants(SurvivorsField& field);
// survivors_plants.cpp. Après la marche du héros, retire, dans l'ordre de
// pose, chaque plante plus loin de lui que `plant_forget_units` en distance
// de Tchebychev, sur tout sol. Rien si `plant_forget_units` est nul.
void ForgetFarPlants(SurvivorsField& field);

// Comment naît un monstre, au-delà de son espèce et de sa place.
struct HatchOptions {
  const BossRule* boss = nullptr;           // un boss : sa marche propre
  bool elite = false;                       // majorations de EliteRule
  std::uint8_t drift_heading = kNoHeading;  // un essaim ou un raid file à ce cap
  // Les PV au moins, avant les majorations qui suivent la croissance.
  std::int32_t hp_floor = 0;
};
// survivors_spawner.cpp. La majoration des PV du boss final : la plus forte des
// classes de l'équipe, héros tombés compris. Ni l'ordre des héros, ni celui qui
// est en scène, ni qui est encore debout ne la changent.
[[nodiscard]] std::int32_t FinalBossHpBonusPct(const SurvivorsField& field);
// survivors_spawner.cpp. Le monstre `rule` naît en `at` : numéro suivant, PV
// grandis de la minute en cours (au taux des boss pour un mini-boss ou un
// boss), majorés pour une élite, marche à l'échelle du réglage (celle des boss,
// ou la marche propre du BossRule), contact prêt tout de suite, tourné vers le
// héros. Rend son numéro.
std::uint32_t HatchFoe(SurvivorsField& field, const FoeRule& rule, FieldPoint at,
                       const HatchOptions& options = {});
// survivors_events.cpp. Un monstre `rule` né près de `wanted`, au centre de la
// case praticable la plus proche à un anneau au plus, sous le plafond des
// monstres. Faux, sans naissance, au plafond ou sans case praticable à portée.
bool HatchNear(SurvivorsField& field, const FoeRule& rule, FieldPoint wanted,
               const HatchOptions& options = {});
// survivors_bosses.cpp. Le suivi du boss `serial`, né à ce pas de la règle
// `rules.bosses[rule_index]` : chaque coup prêt `first_ms` après sa naissance,
// l'escorte encore due.
void TrackBoss(SurvivorsField& field, std::uint32_t serial, std::size_t rule_index);
// survivors_bosses.cpp. Vrai si `serial` est un boss suivi dont la règle est
// le boss final.
[[nodiscard]] bool IsFinalBoss(const SurvivorsField& field, std::uint32_t serial);
// survivors_bosses.cpp. Les PV de catalogue du dernier mini-boss paru du
// déroulé : le plancher de ceux qui s'invoquent. 0 avant le premier.
[[nodiscard]] std::int32_t LatestMiniBossHp(const SurvivorsField& field);
// survivors_night.cpp. Le vote de Nuit d'une équipe qui vient de gagner : son
// ouverture, puis un de ses tics, dépouillement compris.
void OpenNightVote(SurvivorsField& field);
void AdvanceNightVote(SurvivorsField& field, std::span<const SurvivorsTeamInput> inputs);
// survivors_night.cpp. LA NUIT SANS FIN. Sans Nuit ouverte : zéro minute, cent
// pour cent, le plancher tel quel, et aucune naissance.
[[nodiscard]] bool OpenNight(SurvivorsField& field);
[[nodiscard]] std::int64_t NightFoeHpPct(const SurvivorsField& field) noexcept;
// Un coup de la horde, contact ou tir, grandi de la Nuit. Le contact d'un boss
// et les coups annoncés au sol, déjà mortels, gardent leur force.
[[nodiscard]] std::int32_t NightDamage(const SurvivorsField& field, std::int32_t damage) noexcept;
[[nodiscard]] std::size_t NightFloor(const SurvivorsField& field, std::size_t wave_floor) noexcept;
void SpawnNightBosses(SurvivorsField& field);
// survivors_bosses.cpp. LA DEAD BRANCH RAMASSÉE : l'un des mini-boss qu'elle
// peut invoquer (un Below du flux du déroulé) naît à `summon_cells` cases au
// cap du héros, sur la case praticable la plus proche, sans escorte, aux PV au
// moins du dernier mini-boss paru, suivi et annoncé comme un boss. Rend son
// numéro ; rien sans mini-boss à invoquer ni case à portée.
std::optional<std::uint32_t> SummonBranchBoss(SurvivorsField& field);
// survivors_spawner.cpp. Le point du périmètre du cadre à l'abscisse
// curviligne `along`, poussé vers l'extérieur de `outward`. Le périmètre se
// parcourt dans le sens horaire vu du ciel : le côté nord d'ouest en est, l'est
// du nord au sud, le sud d'est en ouest, l'ouest du sud au nord.
[[nodiscard]] FieldPoint PerimeterPoint(const SpawnFrame& frame, FieldPoint hero,
                                        std::int64_t along, std::int32_t outward) noexcept;
// survivors_spawner.cpp. Vrai si le périmètre du cadre se tire en 32 bits et
// que sa marge n'est pas négative.
[[nodiscard]] bool FramePerimeterDrawable(const SpawnFrame& frame) noexcept;
// survivors_spawner.cpp. UN ESSAI DE NAISSANCE HORS DE L'ÉCRAN, d'un cadre
// tirable : un point du périmètre du cadre (un Below du périmètre), poussé
// d'une marge (un Below de la marge plus un), ramené au centre de la case
// praticable la plus proche dans l'anneau de recherche. Exactement deux
// tirages de `random` ; rien pour une case introuvable, qui retombe dans le
// cadre, ou une impasse que le champ de poursuite connaît.
[[nodiscard]] std::optional<FieldPoint> TryFramePoint(const SurvivorsField& field,
                                                      core::Pcg32& random);
// survivors_spawner.cpp. Un point de naissance d'un monstre : jusqu'à
// `spawn_tries_per_foe` essais (TryFramePoint) du flux des apparitions, chaque
// refus compté.
[[nodiscard]] std::optional<FieldPoint> DrawSpawnPoint(SurvivorsField& field);

// survivors_progress.cpp. Ce que BuryFoes fait des monstres à PV nuls, pour un
// objet qui tue hors de son passage (Holy Water).
void BuryFallen(SurvivorsField& field);
// survivors_loot.cpp. La carte que `foe`, de règle `rule`, lâche peut-être en
// tombant : à coup sûr pour le premier tué de son espèce de mini-boss ou de
// boss, sinon par un Chance(1, common_odds) du flux des cartes, tiré pour
// chaque tué qui porte une carte et pour lui seul. Posée au sol hors plafond,
// sous un numéro de carte. `kHand` : elle va droit au héros, ramassée à ce pas
// — celle du boss final, dont la chute arrête la partie avant qu'il ne
// l'atteigne.
enum class CardLanding : std::uint8_t { kGround, kHand };
void DropCard(SurvivorsField& field, const SurvivorsFoe& foe, const FoeRule& rule,
              CardLanding landing);

// survivors_progress.cpp. `hero.stats` (loadout + cartes), `max_hp` (un gain
// s'ajoute aux PV courants), `units_per_step` et `magnet_units` du héros.
void RecomputeStats(SurvivorsField& field);
// survivors_progress.cpp. Remplace `offers` par un tirage du flux des offres :
// `caps.offers`, plus une si la chance sourit, au plus kMostOffers. Un Id banni
// n'est plus offert, ni en nouveauté ni en montée de niveau.
void BuildOffers(SurvivorsField& field);
// survivors_progress.cpp. Valide et applique une réponse au choix ouvert, puis
// rouvre un choix ou rend la partie à kRunning. Faux, sans rien changer, pour
// une réponse refusée (voir SurvivorsRun::Answer). Appelée en kChoosing seul.
// Un skill acquis prend `ready_step = step` ; une orbite acquise ou montée de
// niveau prend aussi `phase_step = step`, et repart au début de sa phase active.
[[nodiscard]] bool ApplyAnswer(SurvivorsField& field, SurvivorsAnswer answer);

// survivors_progress.cpp. Le bulletin est recevable : voir SurvivorsRun::BallotValid.
[[nodiscard]] bool BallotAccepted(const SurvivorsField& field, SurvivorsAnswer ballot);
// survivors_progress.cpp. UN TIC DE VOTE : les bulletins reçus, puis la
// clôture à la majorité absolue, quand tous ont voté, ou à la fin des tics.
// L'option la plus votée gagne ; à égalité, ou faute de bulletin parmi les
// offres, un tirage du flux des offres.
void AdvanceVote(SurvivorsField& field, std::span<const SurvivorsTeamInput> inputs);
// survivors_hero.cpp. Le héros en scène se relève : PV, invulnérabilité et onde
// de ReviveRule.
void RaiseHero(SurvivorsField& field);

// survivors_summons.cpp. Le héros `hero_index`, en écriture : celui en scène ou
// l'équipement d'un coéquipier.
[[nodiscard]] SurvivorsHero& HeroRef(SurvivorsField& field, std::size_t hero_index);

// survivors_hero.cpp. `damage` moins l'armure du héros, au moins 1, retiré de
// ses PV et compté dans `hero_hurt` ; rien pendant l'invulnérabilité d'une
// relève ou d'un réflexe. En coop, un coéquipier qui tient une dévotion en
// prend d'abord sa part (SkillArchetype::kDevotion). Debout, le coup peut
// déclencher son réflexe (TriggerReflex). PV à 0 : une vie de réserve le relève
// (ReviveRule) et rend faux ; sans vie, kOver, kFell, et vrai.
bool HurtHero(SurvivorsField& field, std::int32_t damage);
// survivors_skills.cpp. Le réflexe du héros en scène part, s'il en a un de prêt
// et que ses PV sont sous son seuil : invulnérable dès ce pas et pendant
// `life_ms`, sa recharge comptée de ce pas, et un SurvivorsCast kStanceOn.
void TriggerReflex(SurvivorsField& field);

// Des dégâts calculés contre un monstre, et l'efficacité d'élément appliquée.
struct SurvivorsDamage {
  std::int32_t amount = 0;
  std::int32_t efficiency_pct = 100;
};
// survivors_skills.cpp. `base` majoré des bonus de dégâts du héros (cartes et
// niveau, plafonné), puis de l'élément contre l'élément de défense de `foe`
// (Water s'il est gelé), puis de la part de plus d'un maudit ; au moins 1 si
// l'élément ne l'annule pas.
[[nodiscard]] SurvivorsDamage DamageAgainst(const SurvivorsField& field, std::int32_t base,
                                            SurvivorsElement attack, const SurvivorsFoe& foe);
// Ce qu'un coup inflige en plus des dégâts : un gel, un recul au cap
// `knock_heading`, un aveuglement, une malédiction, un poison et un
// étourdissement.
struct SurvivorsStatus {
  std::uint32_t freeze_ms = 0;
  std::int32_t knockback_units = 0;
  std::uint8_t knock_heading = 0;
  std::uint32_t blind_ms = 0;
  std::uint32_t curse_ms = 0;
  std::uint32_t poison_ms = 0;
  std::int32_t poison_tick_damage = 0;
  std::uint32_t stun_ms = 0;
};
// survivors_skills.cpp. Double le coup s'il est critique : le premier après un
// réflexe qui le promet, sinon par un Chance du flux du combat, tiré pour un
// héros qui a une chance de critique et pour lui seul, et jamais pour un coup
// nul. Puis retire les PV, pose `hurt_step`, ajoute `damage_dealt`, applique
// `status` à un monstre qui survit (ApplyStatus), publie un SurvivorsHit qui dit
// s'il a gelé ou repoussé et s'il est critique.
void HurtFoe(SurvivorsField& field, SurvivorsFoe& foe, SurvivorsDamage damage,
             std::uint16_t skill_id, const SurvivorsStatus& status = {});
// Les salves des archétypes d'aire et de zone, que FireSkills aiguille : vrai
// quand une salve part, faux, sans rien émettre, quand le skill doit attendre
// (aucune cible, plafond atteint). survivors_shots.cpp : le projectile droit.
[[nodiscard]] bool FireLinear(SurvivorsField& field, std::uint8_t slot,
                              const SurvivorsSkillRule& rule, const SkillLevel& level);
// survivors_blasts.cpp : l'éclat visé et la nova.
[[nodiscard]] bool FireClusterBlast(SurvivorsField& field, const SurvivorsSkillRule& rule,
                                    const SkillLevel& level);
// L'ÉCLAT D'UN COUP : chaque monstre vivant que le disque de `radius_units`
// autour de `center` chevauche, sauf `spared_serial` qui a déjà pris le coup,
// prend `damage × splash_pct / 100` avant bonus et élément, sans gel ni recul.
struct SurvivorsSplash {
  FieldPoint center;
  std::uint32_t spared_serial = 0;
  std::int32_t damage = 0;
  std::int32_t radius_units = 0;
  std::int32_t splash_pct = 0;
  std::uint16_t skill_id = 0;
  SurvivorsElement element = SurvivorsElement::kNeutral;
};
// survivors_blasts.cpp.
void SplashAround(SurvivorsField& field, const SurvivorsSplash& splash);
// survivors_blasts.cpp : le cône devant le héros ; tourné vers l'arrière, il
// lance le bond de Back Slide (`kBackSlideLeapCells`).
[[nodiscard]] bool FireCone(SurvivorsField& field, const SurvivorsSkillRule& rule,
                            const SkillLevel& level);
// survivors_barriers.cpp : la barrière.
[[nodiscard]] bool FireBarrier(SurvivorsField& field, std::uint8_t slot,
                               const SurvivorsSkillRule& rule, const SkillLevel& level);
[[nodiscard]] bool FireNova(SurvivorsField& field, const SurvivorsSkillRule& rule,
                            const SkillLevel& level);
// survivors_zones.cpp : le mur et le cercle de piliers.
[[nodiscard]] bool FireWall(SurvivorsField& field, std::uint8_t slot,
                            const SurvivorsSkillRule& rule, const SkillLevel& level);
[[nodiscard]] bool FireRing(SurvivorsField& field, std::uint8_t slot,
                            const SurvivorsSkillRule& rule, const SkillLevel& level);
// survivors_summons.cpp : l'invocation, sous `amount` alliés de l'emplacement
// et sous le plafond de l'équipe, et le soin du héros le plus blessé à portée.
[[nodiscard]] bool FireSummon(SurvivorsField& field, std::uint8_t slot,
                              const SurvivorsSkillRule& rule, const SkillLevel& level);
[[nodiscard]] bool FireMend(SurvivorsField& field, const SurvivorsSkillRule& rule,
                            const SkillLevel& level);
// survivors_zones.cpp : l'orage.
[[nodiscard]] bool FireStorm(SurvivorsField& field, std::uint8_t slot,
                             const SurvivorsSkillRule& rule, const SkillLevel& level);
// survivors_skills.cpp. Les orbes du DERNIER pas exécuté (`field.step − 1`, ou
// le pas 0 avant le premier), par le même calcul que FireSkills : celles qui
// ont touché, alignées sur la position des monstres. Une orbite dont la phase
// part au pas suivant (acquise ou montée pendant le choix) n'en montre aucune.
// Ajoutées à `out`.
void CollectOrbs(const SurvivorsField& field, std::vector<SurvivorsOrb>& out);

}  // namespace ro::sim::survivors
