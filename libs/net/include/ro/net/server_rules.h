#pragma once

#include <cstdint>

#include "ro/net/world_update.h"
#include "ro/sim/world_fwd.h"

namespace ro::net {

// LES RÈGLES DU SERVEUR : `ZC_MOONLIGHT_SERVER_RULES 0x0F38`.
//
//     0f38 <len>.W { <clé>.W <valeur>.L }*
//
// Des paires clé / valeur, rangées dans `sim::SessionSettings`. Le serveur les
// envoie dès que le client annonce savoir les lire (`kUiCapServerRules`), donc à
// chaque connexion à un serveur de carte, puis de nouveau à tous les clients qui
// l'ont annoncé quand le staff recharge sa configuration de combat
// (`@reloadbattleconf`).
//
// ⚠ UNE CLÉ INCONNUE EST IGNORÉE, et c'est ce qui laisse le serveur en ajouter
// sans casser ce client. Une longueur qui ne tombe pas sur un nombre entier de
// paires, ou qui contredit la trame, rend la trame indécodable : rien n'en est
// retenu. Une valeur hors de son domaine (un rayon nul, un niveau nul, un délai
// ou un seuil négatif, une taxe hors de 0 à 10 000 dix-millièmes) est ignorée,
// et le défaut ou la valeur précédente reste.
enum class ServerRuleKey : std::uint16_t {
  kViewCells = 1,
  kHomunculusMaxLevel = 2,
  kHomunculusSMaxLevel = 3,
  kHomunculusTeleportHoldMs = 4,
  kVendingTaxPermyriad = 5,
  kVendingTaxMinZeny = 6,
  // La portée du JEU, `area_size` : la clé 1 est celle de la VUE de ce joueur,
  // plus grande pour moonclient ; celle-ci borne ce que le serveur tolère hors
  // de la vue (laisse d'un compagnon, distance d'un PNJ ou d'une échoppe).
  kGameAreaCells = 7,
  // Le plus long chemin que le serveur accepte pour une marche, en pas.
  kMaxWalkPathSteps = 8,
  // LE PLAFOND DE LA BANQUE, un `int64` qu'une valeur de quatre octets ne porte
  // pas : deux clés, chacune les trente-deux bits de sa moitié en motif brut.
  // ⚠ ELLES NE VALENT QU'ENSEMBLE, DANS LA MÊME TRAME : une moitié seule, ou un
  // plafond qui ne serait pas strictement positif, est ignoré.
  kBankZenyMaxLow = 9,
  kBankZenyMaxHigh = 10,
  // LES COULEURS DU PERSONNAGE. La cadence des calques est la preuve que le
  // serveur sait recevoir leurs teintures.
  kStyleLayersCadenceMs = 11,
  kStyleBodyVariantsMax = 12,
  kStyleLayersMax = 13,
  kHairStyleMin = 14,
  kHairStyleMax = 15,
  kHairColorMin = 16,
  kHairColorMax = 17,
  kClothColorMin = 18,
  kClothColorMax = 19,
  kStyleLayersBytesPerMinute = 20,
  kStyleAtelierCells = 21,
  // LES TENUES. La cadence est la preuve que le serveur sait les recevoir.
  kStyleOutfitCadenceMs = 22,
  kStyleWardrobeSlots = 23,
  // LE PROFIL MIXTE : les retouches qu'un calque porte au plus. Sa présence est
  // la preuve que le serveur accepte le reste et les retouches d'une entrée.
  kStyleLayerRetouchesMost = 24,
  // LE DERNIER NUMÉRO DE CALQUE que le serveur accepte. Sa présence, à 6 au
  // moins, est la preuve qu'il range la peau du corps.
  kStyleLayerLast = 25,
  // LES STYLES HORS DE VUE. La cadence est la preuve que le serveur sert leur
  // demande.
  kStyleAbsentCadenceMs = 26,
  kStyleAbsentIdsMost = 27,
  // LA TABLÉE : le serveur de PERSONNAGES sert le CH 0x0F65. Elle ne se dit
  // qu'en jeu, et le cache de la tablée la garde pour la sélection suivante.
  kStyleCharSelect = 28,
  // LE PLAFOND DE LA POCHE (`MAX_ZENY`), en deux moitiés comme celui de la
  // banque, et aux mêmes conditions.
  kZenyMaxLow = 29,
  kZenyMaxHigh = 30,
  // LA PLUS GRANDE PILE D'UN OBJET (`MAX_AMOUNT`). Un plafond nul ou négatif est
  // ignoré.
  kItemAmountMax = 31,
  // LE POIDS QUE LES PIÈCES JOINTES D'UN COURRIER PORTENT AU PLUS
  // (`mail_attachment_weight`). Zéro : aucune limite. Négatif : ignoré.
  kMailAttachmentWeightMax = 32,
  // LE SAC DE QUÊTE : sa première place, numérotée comme dans les trames
  // d'objets, et ce qu'il contient au plus. Rangé dans le sac du monde
  // (`sim::Inventory::SetQuestBag`), pas dans les réglages de session.
  // ⚠ ELLES NE VALENT QU'ENSEMBLE, DANS LA MÊME TRAME. Zéro place : le serveur
  // n'a pas de sac de quête. Une première place hors d'un numéro de case, ou un
  // nombre de places négatif, fait ignorer la paire.
  kQuestBagFirstSlot = 33,
  kQuestBagSlots = 34,
  // LA PLUS GRANDE PILE DU COFFRE DE COMPTE (`MAX_STORAGE_AMOUNT`). Un plafond
  // nul ou négatif est ignoré ; sans elle, le coffre suit `kItemAmountMax`.
  kStorageAmountMax = 35,
  // LE PLUS GRAND NUMÉRO DE PARTITION DU COFFRE (`MAX_STORAGE_PARTITION`), et la
  // preuve que le serveur sert `CZ 0x0F72` / `0x0F73`. Nul ou négatif : ignoré.
  kStoragePartitionMax = 36,
  // LES FAVORIS DU COFFRE SONT AU SERVEUR, par pile : la preuve qu'il sert
  // `CZ 0x0F77` / `0x0F79` et `ZC 0x0F78`.
  kStorageFavorites = 37,
  // LA VERSION DU PROTOCOLE DE L'ARMURERIE, et la preuve que le serveur la sert
  // (`CZ 0x0F7A`, `ZC 0x0F7B` à `0x0F80`). Négative : ignorée.
  kArmory = 38,
  // LA VERSION DU PROTOCOLE DE LA COLLECTION DE LOOKS, et la preuve que le
  // serveur la sert (commande `LOOKS`, `ZC 0x0F84` et `0x0F85`). Nulle ou
  // négative : pas de collection.
  kArmoryLooks = 39,
  // LA VERSION DU PROTOCOLE DE L'ORGANISATION DE L'ARMURERIE, et la preuve que
  // le serveur la sert (commandes 17 à 21, `ZC 0x0F86` et `0x0F87`). Nulle ou
  // négative : ni gestes groupés, ni marque, ni verrou, ni ordre, ni journal.
  kArmoryOrganize = 40,
  // LA VERSION DU PROTOCOLE DE LA GARDE-ROBE, et la preuve que le serveur la
  // sert (commandes 22 à 24, le drapeau de `LOOKS`, `ZC 0x0F88`). Nulle :
  // fermée pour la séance, ou la collection l'est.
  kArmoryWardrobe = 41,
};

[[nodiscard]] FrameOutcome ApplyServerRulesFrame(const Frame& frame, sim::World& world);

}  // namespace ro::net
