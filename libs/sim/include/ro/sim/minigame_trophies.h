#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "ro/core/i18n.h"

namespace ro::sim {

class Match3Game;
class PegGame;

// ── LES TROPHÉES DES MINI-JEUX ET LES MEILLEURS SCORES ───────────────────────
//
// 🔴 TENUS PAR LE CLIENT SEUL : le serveur ne voit pas une partie de
// mini-jeu, et un trophée ne rapporte rien. Ils se rangent avec les réglages
// du joueur, dans `savedata`.
//
// ⚠ UN TROPHÉE SE GAGNE PENDANT LA PARTIE, dès que sa condition tient — une
// cascade de quatre n'attend pas la fin des coups. Le meilleur score, lui, ne
// s'inscrit qu'à la fin : une partie abandonnée ne compte pas. Les trophées
// du mode survivors, eux, se comptent à la fin de la partie : voir
// `ro/sim/survivors_trophies.h`.
//
// 🔴 UN TROPHÉE S'AJOUTE EN FIN D'ÉNUMÉRATION, jamais ailleurs : son rang est
// ce que `CZ 0x0F4B` dit au serveur, qui en tire le numéro de succès (910001
// pour le rang 0, et ainsi de suite). Un rang déplacé achèverait le succès
// d'un autre trophée.

enum class MinigameTrophy : std::uint8_t {
  kRojeweledFinished,
  kRojeweledScore5000,
  kRojeweledScore15000,
  kRojeweledCombo4,
  kRoggleWon,
  kRoggleFlawless,
  kRoggleThreeCatches,
  kRoggleScore20000,
  kSurvivorsFiveMinutes,
  kSurvivorsVictory,
  kSurvivorsFirstEvolution,
  kSurvivorsKills1000,
  kSurvivorsLevel40,
  kSurvivorsFirstCard,
  kSurvivorsPyromaniac,
  kSurvivorsPureMind,
  kSurvivorsStormGust,
  kSurvivorsJupitelThunder,
  kSurvivorsLordOfVermilion,
  kSurvivorsHeavensDrive,
  kSurvivorsNapalmVulcan,
  kSurvivorsGrandWizard,
  kSurvivorsDeepFreeze,
  kSurvivorsBlindVictory,
  kSurvivorsFireBall,
  kSurvivorsWaterBall,
  kSurvivorsIceWall,
  kSurvivorsCrimsonRock,
  kSurvivorsJackFrost,
  kRoggleBothPowers,
  kRoggleDailyWon,
  kRoggleBigShot,
  kRoggleFreeBall,
  kRoggleFirstItem,
  kRoggleTenItems,
  kRoggleTwentyFiveItems,
  kSurvivorsHeadCrush,
  kSurvivorsSpiralPierce,
  kSurvivorsJointBeat,
  kSurvivorsAuraBlade,
  kSurvivorsConcentration,
  kSurvivorsFrenzy,
  kSurvivorsIgnitionBreak,
  kSurvivorsGrandKnight,
  kSurvivorsSonicBlow,
  kSurvivorsSoulDestroyer,
  kSurvivorsVenomSplasher,
  kSurvivorsEnchantDeadlyPoison,
  kSurvivorsCloaking,
  kSurvivorsThrowVenomKnife,
  kSurvivorsMeteorAssault,
  kSurvivorsGrandThief,
  kSurvivorsBeastStrafing,
  kSurvivorsSharpShooting,
  kSurvivorsFalconAssault,
  kSurvivorsTrueSight,
  kSurvivorsClaymoreTrap,
  kSurvivorsBlastMine,
  kSurvivorsPhantasmicArrow,
  kSurvivorsGrandArcher,
  kSurvivorsAcidDemonstration,
  kSurvivorsSlimPotionPitcher,
  kSurvivorsFullChemicalProtection,
  kSurvivorsPlantCultivation,
  kSurvivorsCartCannon,
  kSurvivorsCartTornado,
  kSurvivorsSbr44,
  kSurvivorsBioExplosion,
  kSurvivorsMentalChange,
  kSurvivorsBloodLust,
  kSurvivorsGrandAlchemist,
  kSurvivorsPressure,
  kSurvivorsRayOfGenesis,
  kSurvivorsShieldChain,
  kSurvivorsGospel,
  kSurvivorsPrestige,
  kSurvivorsReflectDamage,
  kSurvivorsSacrifice,
  kSurvivorsGrandPaladin,
  kSurvivorsNightThreeMinutes,
  kSurvivorsNightFiveMinutes,
  kSurvivorsNightTenMinutes,
};

inline constexpr std::size_t kMinigameTrophyCount = 82;
static_assert(kMinigameTrophyCount ==
                  static_cast<std::size_t>(MinigameTrophy::kSurvivorsNightTenMinutes) + 1,
              "le compte suit le dernier trophée de l'énumération");

struct MinigameTrophyText {
  MinigameTrophy trophy = MinigameTrophy::kRojeweledFinished;
  // La clé de fichier, stable d'une version à l'autre.
  const char* key = "";
  // Des textes à traduire.
  const char* name = "";
  const char* description = "";
};

// Le catalogue, dans l'ordre de l'énumération.
[[nodiscard]] std::span<const MinigameTrophyText, kMinigameTrophyCount> MinigameTrophies();

struct MinigameRecord {
  int rojeweled_best = 0;
  int roggle_best = 0;
  // LE MEILLEUR SCORE DU DÉFI DU JOUR de Roggle, et ce jour, compté depuis
  // l'époque Unix ; nul tant qu'aucun défi n'est fini.
  std::uint32_t roggle_daily_day = 0;
  int roggle_daily_best = 0;
  // LE CARNET DE ROGGLE : les objets dont le plateau a été vidé de son orange,
  // croissants et sans doublon.
  std::vector<std::uint32_t> roggle_revealed;
  // LE CHOIX DU JOUEUR : une partie libre écarte les objets du carnet.
  bool roggle_skip_revealed = false;
  std::array<bool, kMinigameTrophyCount> unlocked = {};
  // LES CLÉS DE TROPHÉE QUE CE CATALOGUE NE CONNAÎT PAS, telles que lues : un
  // client plus récent les a gagnées, et elles se réécrivent avec le reste.
  std::vector<std::string> foreign_trophy_keys;
  // LES SKILLS ÉVOLUÉS DU MODE SURVIVORS obtenus au moins une fois, croissants
  // et sans doublon : « Grand Wizard » veut tous ceux du Magicien, « Grand
  // Knight » tous ceux du Chevalier, « Grand Assassin » tous ceux du Voleur,
  // « Grand Hunter » tous ceux de l'Archer. Un Id que les règles ne connaissent
  // plus se garde.
  std::vector<std::uint16_t> survivors_evolved;

  [[nodiscard]] bool operator==(const MinigameRecord&) const = default;
  [[nodiscard]] bool Has(MinigameTrophy trophy) const noexcept {
    return unlocked[static_cast<std::size_t>(trophy)];
  }
};

// LES TROPHÉES QUE L'ÉTAT DE CETTE PARTIE GAGNE, et le meilleur score d'une
// partie finie. Rend les trophées gagnés à l'instant, dans l'ordre du
// catalogue ; vide quand rien ne change.
[[nodiscard]] std::vector<MinigameTrophy> RecordRojeweled(MinigameRecord& record,
                                                          const Match3Game& game);
[[nodiscard]] std::vector<MinigameTrophy> RecordRoggle(MinigameRecord& record, const PegGame& game);

// LES OBJETS QU'UNE PARTIE LIBRE PEUT TIRER : tous, ou ceux que le carnet n'a pas
// encore quand le joueur écarte les autres. Un carnet complet les rend tous : il
// reste de quoi jouer.
[[nodiscard]] std::vector<std::uint32_t> RoggleItemChoices(std::span<const std::uint32_t> items,
                                                           const MinigameRecord& record);

// DEUX ENREGISTREMENTS EN UN : le meilleur de chaque score, chaque trophée
// gagné de l'un ou de l'autre, chaque clé étrangère une seule fois.
void MergeMinigameRecord(MinigameRecord& into, const MinigameRecord& from);

}  // namespace ro::sim
