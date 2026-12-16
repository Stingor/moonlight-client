#pragma once

// LES TABLES LIVRÉES DU MODE SURVIVORS, une par fonction. Chacune rend un span
// sur un tableau constexpr de portée de fichier : son initialisation est
// constante, donc sans ordre d'initialisation entre unités de traduction.
// ShippedSurvivorsRules les assemble.
//
// En-tête PRIVÉ de `libs/sim/src`.

#include <cstddef>
#include <cstdint>
#include <span>

#include "ro/sim/survivors_rules.h"

namespace ro::sim::survivors {

// ── Les Id que plusieurs fichiers du catalogue nomment ─────────────────────
// Compétence RO pour un skill, objet RO pour une carte ou un coffre, classe RO
// (monster_list) pour un monstre.

inline constexpr std::uint16_t kFireBoltId = 19;
inline constexpr std::uint16_t kSightId = 10;
inline constexpr std::uint16_t kFireWallId = 18;
inline constexpr std::uint16_t kFrostDiverId = 15;
inline constexpr std::uint16_t kColdBoltId = 14;
inline constexpr std::uint16_t kLightningBoltId = 20;
inline constexpr std::uint16_t kSoulStrikeId = 13;
inline constexpr std::uint16_t kNapalmBeatId = 11;
inline constexpr std::uint16_t kEarthSpikeId = 90;
inline constexpr std::uint16_t kThunderstormId = 21;
inline constexpr std::uint16_t kFireBallId = 17;
inline constexpr std::uint16_t kWaterBallId = 86;
inline constexpr std::uint16_t kIceWallId = 87;
// Les évolués.
inline constexpr std::uint16_t kMeteorStormId = 83;
inline constexpr std::uint16_t kSightrasherId = 81;
inline constexpr std::uint16_t kFirePillarId = 80;
inline constexpr std::uint16_t kFrostNovaId = 88;
inline constexpr std::uint16_t kStormGustId = 89;
inline constexpr std::uint16_t kJupitelThunderId = 84;
inline constexpr std::uint16_t kLordOfVermilionId = 85;
inline constexpr std::uint16_t kHeavensDriveId = 91;
inline constexpr std::uint16_t kNapalmVulcanId = 400;
inline constexpr std::uint16_t kCrimsonRockId = 2211;
inline constexpr std::uint16_t kJackFrostId = 2204;
// Le Chevalier, puis ses évolués.
inline constexpr std::uint16_t kBashId = 5;
inline constexpr std::uint16_t kMagnumBreakId = 7;
inline constexpr std::uint16_t kPierceId = 56;
inline constexpr std::uint16_t kBrandishSpearId = 57;
inline constexpr std::uint16_t kSpearStabId = 58;
inline constexpr std::uint16_t kSpearBoomerangId = 59;
inline constexpr std::uint16_t kBowlingBashId = 62;
inline constexpr std::uint16_t kEndureId = 8;
inline constexpr std::uint16_t kTwoHandQuickenId = 60;
inline constexpr std::uint16_t kSpiralPierceId = 397;
inline constexpr std::uint16_t kHeadCrushId = 398;
inline constexpr std::uint16_t kJointBeatId = 399;
inline constexpr std::uint16_t kAuraBladeId = 355;
inline constexpr std::uint16_t kConcentrationId = 357;
inline constexpr std::uint16_t kFrenzyId = 359;
inline constexpr std::uint16_t kIgnitionBreakId = 2006;
// Le Voleur, puis ses évolués.
inline constexpr std::uint16_t kDoubleAttackId = 48;
inline constexpr std::uint16_t kEnvenomId = 52;
inline constexpr std::uint16_t kThrowStoneId = 152;
inline constexpr std::uint16_t kSprinkleSandId = 149;
inline constexpr std::uint16_t kBackSlideId = 150;
inline constexpr std::uint16_t kGrimtoothId = 137;
inline constexpr std::uint16_t kVenomDustId = 140;
inline constexpr std::uint16_t kEnchantPoisonId = 138;
inline constexpr std::uint16_t kImproveDodgeId = 49;
inline constexpr std::uint16_t kHidingId = 51;
inline constexpr std::uint16_t kSonicBlowId = 136;
inline constexpr std::uint16_t kSoulDestroyerId = 379;
inline constexpr std::uint16_t kVenomSplasherId = 141;
inline constexpr std::uint16_t kEnchantDeadlyPoisonId = 378;
inline constexpr std::uint16_t kCloakingId = 135;
inline constexpr std::uint16_t kThrowVenomKnifeId = 1004;
inline constexpr std::uint16_t kMeteorAssaultId = 406;
// L'Archer, puis ses évolués.
inline constexpr std::uint16_t kDoubleStrafeId = 46;
inline constexpr std::uint16_t kArrowShowerId = 47;
inline constexpr std::uint16_t kChargeArrowId = 148;
inline constexpr std::uint16_t kImproveConcentrationId = 45;
inline constexpr std::uint16_t kBlitzBeatId = 129;
inline constexpr std::uint16_t kAnkleSnareId = 117;
inline constexpr std::uint16_t kLandMineId = 116;
inline constexpr std::uint16_t kSkidTrapId = 115;
inline constexpr std::uint16_t kFreezingTrapId = 121;
inline constexpr std::uint16_t kBeastStrafingId = 499;
inline constexpr std::uint16_t kSharpShootingId = 382;
inline constexpr std::uint16_t kFalconAssaultId = 381;
inline constexpr std::uint16_t kTrueSightId = 380;
inline constexpr std::uint16_t kClaymoreTrapId = 123;
inline constexpr std::uint16_t kBlastMineId = 122;
inline constexpr std::uint16_t kPhantasmicArrowId = 1009;
// Le Marchand, ses homoncules, puis ses évolués.
inline constexpr std::uint16_t kMammoniteId = 42;
inline constexpr std::uint16_t kCartRevolutionId = 153;
inline constexpr std::uint16_t kAcidTerrorId = 230;
inline constexpr std::uint16_t kCrazyUproarId = 155;
inline constexpr std::uint16_t kDemonstrationId = 229;
inline constexpr std::uint16_t kSphereMineId = 233;
inline constexpr std::uint16_t kBioCannibalizeId = 232;
inline constexpr std::uint16_t kPotionPitcherId = 231;
inline constexpr std::uint16_t kChemicalProtectionArmorId = 236;
inline constexpr std::uint16_t kMoonlightId = 8009;
inline constexpr std::uint16_t kCapriceId = 8013;
inline constexpr std::uint16_t kTouchOfHealId = 8001;
inline constexpr std::uint16_t kCastlingId = 8005;
inline constexpr std::uint16_t kAcidDemonstrationId = 490;
inline constexpr std::uint16_t kSlimPotionPitcherId = 478;
inline constexpr std::uint16_t kFullChemicalProtectionId = 479;
inline constexpr std::uint16_t kPlantCultivationId = 491;
inline constexpr std::uint16_t kCartCannonId = 2477;
inline constexpr std::uint16_t kCartTornadoId = 2476;
inline constexpr std::uint16_t kSbr44Id = 8012;
inline constexpr std::uint16_t kBioExplosionId = 8016;
inline constexpr std::uint16_t kMentalChangeId = 8004;
inline constexpr std::uint16_t kBloodLustId = 8008;
// Le Croisé, puis ses évolués, du Paladin et du Royal Guard.
inline constexpr std::uint16_t kHolyCrossId = 253;
inline constexpr std::uint16_t kShieldChargeId = 250;
inline constexpr std::uint16_t kShieldBoomerangId = 251;
inline constexpr std::uint16_t kGrandCrossId = 254;
inline constexpr std::uint16_t kHealId = 28;
inline constexpr std::uint16_t kAutoGuardId = 249;
inline constexpr std::uint16_t kDefenderId = 257;
inline constexpr std::uint16_t kSpearQuickenId = 258;
inline constexpr std::uint16_t kPressureId = 367;
inline constexpr std::uint16_t kRayOfGenesisId = 2321;
inline constexpr std::uint16_t kShieldChainId = 480;
inline constexpr std::uint16_t kGospelId = 369;
inline constexpr std::uint16_t kPrestigeId = 2318;
inline constexpr std::uint16_t kReflectShieldId = 252;
inline constexpr std::uint16_t kReflectDamageId = 2311;
inline constexpr std::uint16_t kDevotionId = 255;
inline constexpr std::uint16_t kSacrificeId = 368;

inline constexpr std::uint16_t kHornetCardId = 4019;
inline constexpr std::uint16_t kChonchonCardId = 4009;
inline constexpr std::uint16_t kGolemCardId = 4072;
inline constexpr std::uint16_t kMasteringCardId = 4197;
inline constexpr std::uint16_t kPupaCardId = 4003;
inline constexpr std::uint16_t kPoringCardId = 4001;
inline constexpr std::uint16_t kSporeCardId = 4022;
inline constexpr std::uint16_t kThiefBugCardId = 4016;
inline constexpr std::uint16_t kEclipseCardId = 4266;
inline constexpr std::uint16_t kDragonFlyCardId = 4179;
inline constexpr std::uint16_t kVagabondWolfCardId = 4183;
inline constexpr std::uint16_t kBaphometCardId = 4147;
inline constexpr std::uint16_t kPecoPecoCardId = 4031;
inline constexpr std::uint16_t kSmokieCardId = 4044;
inline constexpr std::uint16_t kWhisperCardId = 4102;
inline constexpr std::uint16_t kArcherSkeletonCardId = 4094;
inline constexpr std::uint16_t kHunterFlyCardId = 4115;
inline constexpr std::uint16_t kPhreeoniCardId = 4121;
inline constexpr std::uint16_t kWillowCardId = 4010;
inline constexpr std::uint16_t kRockerCardId = 4021;
inline constexpr std::uint16_t kYoyoCardId = 4051;
inline constexpr std::uint16_t kAndreCardId = 4043;
inline constexpr std::uint16_t kMukaCardId = 4036;
inline constexpr std::uint16_t kIceTitanCardId = 4417;
inline constexpr std::uint16_t kMarinCardId = 4196;
inline constexpr std::uint16_t kSasquatchCardId = 4216;
inline constexpr std::uint16_t kCookieCardId = 4293;
inline constexpr std::uint16_t kSeyrenCardId = 4358;
inline constexpr std::uint16_t kPaladinRandelCardId = 4565;
inline constexpr std::uint16_t kFreezerCardId = 4319;
inline constexpr std::uint16_t kIsisCardId = 4116;
inline constexpr std::uint16_t kRandelCardId = 4572;
inline constexpr std::uint16_t kGeminiCardId = 4354;
// Les cartes du coup de l'arme, dans la réserve de toutes les classes.
inline constexpr std::uint16_t kMantisCardId = 4079;
inline constexpr std::uint16_t kOrcSkeletonCardId = 4085;
inline constexpr std::uint16_t kNightmareCardId = 4127;

// LES ARMES DES CLASSES, objets RO : au départ, puis dès la première évolution.
inline constexpr std::uint16_t kRodItemId = 1601;
inline constexpr std::uint16_t kKnifeItemId = 1201;
inline constexpr std::uint16_t kJurItemId = 1250;  // un katar
inline constexpr std::uint16_t kSwordItemId = 1101;
inline constexpr std::uint16_t kJavelinItemId = 1401;
inline constexpr std::uint16_t kGuardItemId = 2101;
inline constexpr std::uint16_t kAxeItemId = 1301;
inline constexpr std::uint16_t kHollgrehennHammerItemId = 1535;  // une masse
inline constexpr std::uint16_t kBowItemId = 1701;
inline constexpr std::uint16_t kHunterBowItemId = 1718;

// LES COUPS DE L'ARME : des identifiants hors des compétences RO, qu'aucun
// arbre de compétences ne nomme.
inline constexpr std::uint16_t kRodShotSkillId = 60001;
inline constexpr std::uint16_t kDaggerStabSkillId = 60002;
inline constexpr std::uint16_t kSwordSlashSkillId = 60003;
inline constexpr std::uint16_t kAxeBlowSkillId = 60004;
inline constexpr std::uint16_t kBowShotSkillId = 60005;

inline constexpr std::uint16_t kLunaticId = 1063;
inline constexpr std::uint16_t kPoringId = 1002;
inline constexpr std::uint16_t kChonchonId = 1011;
inline constexpr std::uint16_t kPupaId = 1008;
inline constexpr std::uint16_t kHornetId = 1004;
inline constexpr std::uint16_t kFamiliarId = 1005;
inline constexpr std::uint16_t kThiefBugId = 1051;
inline constexpr std::uint16_t kSporeId = 1014;
inline constexpr std::uint16_t kWolfId = 1013;
inline constexpr std::uint16_t kGoblinId = 1122;
inline constexpr std::uint16_t kGhoulId = 1036;
inline constexpr std::uint16_t kBaphometJrId = 1101;
inline constexpr std::uint16_t kMasteringId = 1090;
inline constexpr std::uint16_t kEclipseId = 1093;
inline constexpr std::uint16_t kDragonFlyId = 1091;
inline constexpr std::uint16_t kVagabondWolfId = 1092;
inline constexpr std::uint16_t kBaphometId = 1039;
// Ceux de la prairie que le désert fait naître aussi.
inline constexpr std::uint16_t kDropsId = 1113;
inline constexpr std::uint16_t kCondorId = 1009;
inline constexpr std::uint16_t kGolemId = 1040;
inline constexpr std::uint16_t kMummyId = 1041;

inline constexpr std::uint32_t kMinuteMs = 60000;

// Les règles de terrain de la prairie et du désert, que nomment les arènes
// générées.
inline constexpr std::uint16_t kPlainsTerrainId = 1;
inline constexpr std::uint16_t kDesertTerrainId = 2;
inline constexpr std::uint16_t kSnowTerrainId = 3;
inline constexpr std::uint16_t kLabTerrainId = 4;
inline constexpr std::uint16_t kMagmaTerrainId = 5;
// La cuve à monstre du labo, la pièce que rompt EventKind::kTanks.
inline constexpr std::uint16_t kLabTankPieceId = 1;

// survivors_rules_mage.cpp : les classes, les skills et les cartes. Les skills
// sont ceux de la réserve du Magicien, puis les évolués de
// ShippedEvolvedSkills, puis ceux du Chevalier et ceux du Voleur : une seule
// table, que FindSkill parcourt.
[[nodiscard]] std::span<const ClassRule> ShippedClasses();
[[nodiscard]] std::span<const SurvivorsSkillRule> ShippedSkills();
[[nodiscard]] std::span<const CardRule> ShippedCards();

// survivors_rules_wizard.cpp : les skills évolués, que seul un coffre donne,
// et les évolutions qui les nomment.
inline constexpr std::size_t kShippedEvolvedSkillCount = 11;
[[nodiscard]] std::span<const SurvivorsSkillRule> ShippedEvolvedSkills();
[[nodiscard]] std::span<const EvolutionRule> ShippedEvolutions();

// survivors_rules_knight.cpp : le Chevalier, ses skills — la réserve, puis les
// évolués — et ses évolutions. ShippedClasses, ShippedSkills et
// ShippedEvolutions les mettent après ceux du Magicien.
inline constexpr std::size_t kKnightPoolSkillCount = 9;
inline constexpr std::size_t kKnightEvolvedSkillCount = 7;
// Ses cartes propres, que ShippedCards met après celles du Magicien.
inline constexpr std::size_t kKnightCardCount = 1;
[[nodiscard]] const ClassRule& KnightClass();
[[nodiscard]] std::span<const CardRule> KnightCards();
[[nodiscard]] std::span<const SurvivorsSkillRule> KnightSkills();
[[nodiscard]] std::span<const EvolutionRule> KnightEvolutions();

// survivors_rules_thief.cpp : le Voleur, sur le même plan, après le Chevalier.
inline constexpr std::size_t kThiefPoolSkillCount = 10;
inline constexpr std::size_t kThiefEvolvedSkillCount = 7;
inline constexpr std::size_t kThiefCardCount = 2;
[[nodiscard]] const ClassRule& ThiefClass();
[[nodiscard]] std::span<const CardRule> ThiefCards();
[[nodiscard]] std::span<const SurvivorsSkillRule> ThiefSkills();
[[nodiscard]] std::span<const EvolutionRule> ThiefEvolutions();

// survivors_rules_archer.cpp : l'Archer, sur le même plan, après le Voleur.
inline constexpr std::size_t kArcherPoolSkillCount = 9;
inline constexpr std::size_t kArcherEvolvedSkillCount = 7;
inline constexpr std::size_t kArcherCardCount = 6;
[[nodiscard]] const ClassRule& ArcherClass();
[[nodiscard]] std::span<const CardRule> ArcherCards();
[[nodiscard]] std::span<const SurvivorsSkillRule> ArcherSkills();
[[nodiscard]] std::span<const EvolutionRule> ArcherEvolutions();

// survivors_rules_merchant.cpp : le Marchand, sur le même plan, après l'Archer.
inline constexpr std::size_t kMerchantPoolSkillCount = 13;
inline constexpr std::size_t kMerchantEvolvedSkillCount = 10;
inline constexpr std::size_t kMerchantCardCount = 6;
[[nodiscard]] const ClassRule& MerchantClass();
[[nodiscard]] std::span<const CardRule> MerchantCards();
[[nodiscard]] std::span<const SurvivorsSkillRule> MerchantSkills();
[[nodiscard]] std::span<const EvolutionRule> MerchantEvolutions();
// survivors_rules_homunculi.cpp : ses quatre homoncules et leurs évolués, que
// la réserve et les évolutions du Marchand nomment. ShippedSkills les met après
// ses autres skills, qui en sont d'autant moins nombreux.
inline constexpr std::size_t kHomunculusSkillCount = 8;
[[nodiscard]] std::span<const SurvivorsSkillRule> HomunculusSkills();

// survivors_rules_crusader.cpp : le Croisé, sur le même plan, après le Marchand.
inline constexpr std::size_t kCrusaderPoolSkillCount = 10;
inline constexpr std::size_t kCrusaderEvolvedSkillCount = 7;
inline constexpr std::size_t kCrusaderCardCount = 6;
[[nodiscard]] const ClassRule& CrusaderClass();
[[nodiscard]] std::span<const CardRule> CrusaderCards();
[[nodiscard]] std::span<const SurvivorsSkillRule> CrusaderSkills();
[[nodiscard]] std::span<const EvolutionRule> CrusaderEvolutions();

// survivors_rules_weapons.cpp : le coup de l'arme de chaque classe, et les
// cartes qui ne touchent que lui. ShippedSkills et ShippedCards les mettent en
// dernier.
inline constexpr std::size_t kWeaponSkillCount = 5;
inline constexpr std::size_t kWeaponCardCount = 3;
[[nodiscard]] std::span<const SurvivorsSkillRule> WeaponSkills();
[[nodiscard]] std::span<const CardRule> WeaponCards();

// survivors_rules_foes.cpp : les monstres, leurs vagues, les arènes, la courbe
// d'XP et la table des éléments.
[[nodiscard]] std::span<const FoeRule> ShippedFoes();
[[nodiscard]] std::span<const WaveRule> ShippedWaves();
[[nodiscard]] std::span<const ArenaRule> ShippedArenas();
[[nodiscard]] std::span<const ExpSegment> ShippedExpCurve();
[[nodiscard]] std::span<const ElementRow> ShippedElements();

// survivors_rules_desert.cpp : les monstres propres au désert de Morroc, et
// ses vagues, ses boss et ses événements. ShippedFoes les met après ceux de
// la prairie ; l'arène du désert porte le contenu.
inline constexpr std::size_t kDesertFoeCount = 23;
[[nodiscard]] std::span<const FoeRule> DesertFoes();
[[nodiscard]] ArenaContent DesertContent();

// survivors_rules_snow.cpp : les monstres propres aux neiges de Lutie, et
// leurs vagues, leurs boss et leurs événements. ShippedFoes les met après
// ceux du désert ; l'arène de la neige porte le contenu.
inline constexpr std::size_t kSnowFoeCount = 19;
[[nodiscard]] std::span<const FoeRule> SnowFoes();
[[nodiscard]] ArenaContent SnowContent();

// survivors_rules_lab.cpp : les monstres propres au labo de Lighthalzen, ses
// vagues, ses boss et ses événements, et les jeux de boss dont la partie tire
// le sien. ShippedFoes les met après ceux de la neige.
inline constexpr std::size_t kLabFoeCount = 28;
[[nodiscard]] std::span<const FoeRule> LabFoes();
[[nodiscard]] ArenaContent LabContent();
[[nodiscard]] std::span<const std::span<const BossRule>> LabBossDraws();

// survivors_rules_magma.cpp : les monstres propres au donjon de magma, ses
// vagues, Ifrit, son MVP final, et ses coulées. ShippedFoes les met après ceux
// du labo.
inline constexpr std::size_t kMagmaFoeCount = 17;
[[nodiscard]] std::span<const FoeRule> MagmaFoes();
[[nodiscard]] ArenaContent MagmaContent();

// survivors_rules_bosses.cpp : le boss final de la prairie ; ses mini-boss,
// candidats de ses créneaux, et leurs coups.
[[nodiscard]] std::span<const BossRule> ShippedBosses();

// survivors_rules_events.cpp : les réserves d'événements de la prairie, les élites, le coffre, les
// plantes et les objets au sol.
[[nodiscard]] EliteRule ShippedElites();
[[nodiscard]] ChestRule ShippedChest();
[[nodiscard]] std::span<const PlantRule> ShippedPlants();
[[nodiscard]] std::span<const PickupRule> ShippedPickups();

// ── LE DÉROULÉ TIRÉ de chaque arène (DrawSchedule) ─────────────────────────
struct ArenaDraws {
  std::span<const EventActRule> event_acts;
  std::span<const BossSlotRule> boss_slots;
};
// survivors_rules_events.cpp et survivors_rules_bosses.cpp : la prairie.
[[nodiscard]] std::span<const EventActRule> PlainsEventActs();
[[nodiscard]] std::span<const BossSlotRule> PlainsBossSlots();
// Chaque biome dans son fichier.
[[nodiscard]] ArenaDraws DesertDraws();
[[nodiscard]] ArenaDraws SnowDraws();
[[nodiscard]] ArenaDraws LabDraws();
[[nodiscard]] ArenaDraws MagmaDraws();

// Les trois actes du déroulé : l'après-midi (0–7 min), le crépuscule (7–11)
// et la nuit (11–15).
inline constexpr std::size_t kScheduleActCount = 3;
// LA RONDE : un anneau, puis un second plus serré, trois secondes après.
inline constexpr std::uint32_t kRoundTighteningMs = 3000;
// Une naissance d'un événement de réserve, `after_ms` après l'instant tiré.
[[nodiscard]] constexpr EventRule Part(EventKind kind, std::uint16_t foe_id, std::uint8_t count,
                                       std::int32_t radius_units = 0,
                                       std::uint32_t after_ms = 0) noexcept {
  return EventRule{.at_ms = after_ms,
                   .kind = kind,
                   .foe_id = foe_id,
                   .count = count,
                   .radius_units = radius_units};
}
// Le boss `boss` paru à `at_ms` : un candidat d'un créneau.
[[nodiscard]] constexpr BossRule At(BossRule boss, std::uint32_t at_ms) noexcept {
  boss.at_ms = at_ms;
  return boss;
}

// survivors_rules_wagers.cpp : les paris — la Dead Branch, le Golden Thief
// Bug, son coffre et sa carte, que ShippedCards met en dernier.
inline constexpr std::uint16_t kGoldenThiefBugId = 1086;
inline constexpr std::uint16_t kGoldenThiefBugCardId = 4128;
inline constexpr std::uint16_t kDeadBranchId = 604;
inline constexpr std::uint16_t kOldPurpleBoxId = 617;
inline constexpr std::size_t kWagerCardCount = 1;
[[nodiscard]] DeadBranchRule ShippedDeadBranch();
[[nodiscard]] GoldenThiefBugRule ShippedGoldenThiefBug();
[[nodiscard]] ChestRule ShippedGoldenChest();
[[nodiscard]] std::span<const CardRule> WagerCards();

// survivors_rules_night.cpp : la montée de la Nuit sans fin.
[[nodiscard]] NightRule ShippedNight();

// survivors_rules_terrain.cpp : les règles de terrain des arènes générées.
[[nodiscard]] std::span<const TerrainRule> ShippedTerrains();

}  // namespace ro::sim::survivors
