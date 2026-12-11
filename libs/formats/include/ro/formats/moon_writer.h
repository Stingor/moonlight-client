#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "ro/core/byte_sink.h"
#include "ro/core/error.h"

namespace ro::formats {

// LES CHOIX DE L'ÉCRIVAIN, que le format ne fixe pas : un lecteur lit toute
// archive conforme, quels qu'ils soient.
//
// Un bloc absent du cache du lecteur se décompresse EN ENTIER pour rendre un
// seul fichier : un bloc plus grand compresse mieux, mais chaque lecture
// isolée le paie. 128 Kio est le point que le banc a retenu (ADR 0164).
inline constexpr std::uint32_t kMoonDefaultBlockBytes = 128U * 1024U;
// Le niveau ne coûte qu'à la fabrication : la décompression va à la même
// vitesse à tous les niveaux.
inline constexpr int kMoonDefaultZstdLevel = 19;

// L'ORDRE DES FICHIERS DANS LES BLOCS.
enum class MoonFileOrder : std::uint8_t {
  // Par extension, puis par nom : les fichiers d'un même type se compressent
  // ensemble.
  kByExtension,
  // Par nom seul : un `.spr` et son `.act`, que le jeu lit ensemble, tombent
  // dans le même bloc.
  kByName,
};

struct MoonWriteOptions {
  // La taille visée d'un bloc, avant compression. Un fichier plus grand occupe
  // un bloc à lui seul.
  std::uint32_t block_bytes = kMoonDefaultBlockBytes;
  MoonFileOrder order = MoonFileOrder::kByName;
  int zstd_level = kMoonDefaultZstdLevel;
  // Combien de blocs se compressent à la fois.
  std::size_t compression_threads = 1;
};

struct MoonWriteReport {
  std::size_t files = 0;
  // Les fichiers dont les octets ne recopient aucun autre.
  std::size_t distinct_files = 0;
  std::size_t blocks = 0;
  // Ceux que zstd ne rétrécissait pas, gardés bruts.
  std::size_t stored_blocks = 0;
  // La somme des tailles de tous les fichiers, doublons compris.
  std::uint64_t file_bytes = 0;
  std::uint64_t archive_bytes = 0;
};

// Rend les octets du fichier de rang `file_index` dans la liste des noms. Il
// peut être appelé plusieurs fois pour un même fichier : c'est ainsi qu'un
// doublon se confirme sans garder en mémoire tout ce qui a été écrit.
using MoonFileReader = std::function<core::Result<std::vector<std::uint8_t>>(std::size_t)>;

// ÉCRIT UNE ARCHIVE `.moon` (ADR 0164) des fichiers nommés, dans `sink`, qui
// doit être vide.
//
// Les noms sont normalisés comme le client les cherche (`NormalizeGrfPath`) ;
// deux noms qui se normalisent pareil sont refusés : c'est à l'appelant de
// décider lequel l'emporte.
//
// Les fichiers se rangent dans l'ordre de `MoonWriteOptions::order` : ceux
// d'un même dossier se ressemblent, et se compressent mieux ensemble. Deux
// fichiers aux octets identiques n'en stockent qu'un : une empreinte groupe
// les candidats, et seule la comparaison de leurs octets décide.
//
// Rien n'est gardé en mémoire que les blocs en cours de compression et l'index.
[[nodiscard]] core::Result<MoonWriteReport> WriteMoonArchive(std::span<const std::string> names,
                                                             const MoonFileReader& read,
                                                             const MoonWriteOptions& options,
                                                             core::ByteSink& sink);

}  // namespace ro::formats
