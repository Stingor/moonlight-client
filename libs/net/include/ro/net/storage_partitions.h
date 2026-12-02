#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "ro/core/error.h"
#include "ro/net/connection.h"
#include "ro/net/world_update.h"
#include "ro/sim/world_fwd.h"

namespace ro::net {

// LES PARTITIONS DU COFFRE — `ZC 0x0F74`, et les demandes `CZ 0x0F72` (la
// partition affichée) et `CZ 0x0F73` (ranger une case). Réservés aux clients
// ayant donné leur poignée de main (ADR 0040).
//
// 🔴 LE SERVEUR NE DÉPLACE AUCUN OBJET. Le coffre de compte est unique, et le
// joueur le range comme un disque en partitions : une MARQUE par case
// (0 = non classé), que le serveur garde avec la case. Les noms et les icônes
// des partitions sont au client (`StorageTabNames`, par numéro).
//
// ⚠ AUCUNE DEMANDE NE PART AVANT LA RÈGLE `kStoragePartitionMax` : un serveur qui
// ne la dit pas ne connaît pas ces trames, et un opcode inconnu y coupe la
// liaison.
//
// ⚠ LA LISTE DES MARQUES SUIT CELLE DU COFFRE. La première trame (drapeau
// `kStoragePartitionsFirst`) remet toutes les cases à zéro, puis donne les cases
// classées ; les suivantes ne changent que les cases qu'elles citent (un dépôt,
// un rangement). Chacune redit la partition affichée.
[[nodiscard]] FrameOutcome ApplyStoragePartitionsFrame(const Frame& frame, sim::World& world);

// « Affiche-moi cette partition : mes dépôts iront là. » Le serveur confirme
// par une trame sans entrée.
[[nodiscard]] core::Result<void> RequestStoragePartition(Connection& link, std::uint8_t partition);

// « Range cette case dans cette partition. » Rien ne bouge dans le coffre ; le
// serveur redit la marque de la case. Il ignore une case vide ou une partition
// au-delà de son plafond.
[[nodiscard]] core::Result<void> RequestMoveToStoragePartition(Connection& link,
                                                               std::uint16_t client_slot,
                                                               std::uint8_t partition);

// ── LE GESTIONNAIRE DE PARTITIONS (`ZC 0x0F75`, `CZ 0x0F76`) ─────────────────
//
// Le joueur crée, supprime, redimensionne, renomme, décore et ordonne ses
// partitions ; le serveur les garde et applique leurs QUOTAS. Il répond à chaque
// opération par la liste entière et un verdict.
[[nodiscard]] FrameOutcome ApplyStoragePartitionDefsFrame(const Frame& frame, sim::World& world);

// Les opérations, telles que le serveur les numérote (`e_storage_partition_op`).
enum class StoragePartitionOp : std::uint8_t {
  kCreate = 1,
  kDelete = 2,
  kResize = 3,
  kRename = 4,
  kIcon = 5,
  kOrder = 6,
};

// Les verdicts (`e_storage_partition_result`). 🔴 GRAVÉS côté serveur.
enum class StoragePartitionResult : std::uint8_t {
  kOk = 0,
  kClosed = 1,        // le coffre n'est pas ouvert
  kNoSlot = 2,        // déjà dix partitions
  kNoSpace = 3,       // le raw n'a pas cette place à céder
  kBelowContent = 4,  // plus petite que ce qu'elle contient
  kUnknown = 5,       // partition inconnue
  kInvalid = 6,
  kUnavailable = 7,  // définitions non lues, ou base qui refuse (R5)
  kBusy = 8,         // opérations trop rapprochées (R5)
};

// Une opération. Les champs que l'opération ne lit pas sont ignorés ; le nom
// part en CP1252, coupé à 23 octets.
struct StoragePartitionEdit {
  StoragePartitionOp op = StoragePartitionOp::kCreate;
  std::uint8_t id = 0;
  std::uint8_t order = 0;
  std::uint16_t size = 0;
  std::uint32_t icon_item_id = 0;
  std::string_view name;
};
[[nodiscard]] core::Result<void> RequestStoragePartitionEdit(Connection& link,
                                                             const StoragePartitionEdit& edit);

inline constexpr std::size_t kStoragePartitionDefsFixedSize = 6;
// `[id:1][order:1][size:2][icon_item_id:4][name:24]`.
inline constexpr std::size_t kStoragePartitionNameSize = 24;
inline constexpr std::size_t kStoragePartitionDefEntrySize = 8 + kStoragePartitionNameSize;

// ── LES FAVORIS DU COFFRE, PAR PILE (`ZC 0x0F78`, `CZ 0x0F77`, `CZ 0x0F79`) ──
//
// Le serveur garde un drapeau par pile, porté par la liste du coffre ; cette
// trame-ci le redit pour une seule case (bascule, dépôt d'un objet favori).
[[nodiscard]] FrameOutcome ApplyStorageFavoriteFrame(const Frame& frame, sim::World& world);

// « Cette pile du coffre ouvert devient favorite, ou ne l'est plus. »
[[nodiscard]] core::Result<void> RequestStorageFavorite(Connection& link, std::uint16_t client_slot,
                                                        bool favorite);

// LA REPRISE, une fois : les identifiants que ce client gardait. Chaque pile du
// coffre de ces objets devient favorite côté serveur.
[[nodiscard]] core::Result<void> RequestStorageFavoriteImport(
    Connection& link, std::span<const std::uint32_t> item_ids);

// ── CE QUE LA STRUCTURE ENGENDRÉE NE PORTE PAS ──────────────────────────────
//
// Le générateur s'arrête au bloc fixe : le paquet déclare un `count` et pas ses
// entrées. Les décalages se nomment donc ici.
inline constexpr std::size_t kStoragePartitionsFixedSize = 8;

// `[index:2][partition:1]` : la case comme le client la numérote.
inline constexpr std::size_t kStoragePartitionsEntrySize = 3;

// Le drapeau de la première trame d'une liste neuve : toutes les marques
// repartent de zéro.
inline constexpr std::uint8_t kStoragePartitionsFirst = 0x01;

}  // namespace ro::net
