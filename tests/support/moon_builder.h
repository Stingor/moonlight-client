#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ro/formats/moon_archive.h"
#include "ro/formats/moon_writer.h"

namespace ro::test_support {

// UNE ARCHIVE `.moon` POSÉE À LA MAIN, champ par champ.
//
// L'écrivain du client ne produit que des archives conformes ; un lecteur doit
// aussi refuser les autres. `MakeMoonLayout` dispose des blocs comme
// l'écrivain le ferait, puis l'essai fausse le champ qu'il veut, et
// `BuildMoon` écrit le résultat tel quel, sans rien vérifier.

struct MoonEntrySpec {
  // Les octets du nom, tels qu'ils iront dans l'index.
  std::string name;
  std::uint32_t block = 0;
  std::uint32_t offset = 0;
  std::uint32_t size = 0;
};

struct MoonLayout {
  std::string signature{formats::kMoonSignature};
  std::uint32_t version = formats::kMoonVersion;
  std::uint32_t reserved = 0;
  // Les octets de chaque bloc tels qu'ils iront dans le fichier, et sa fiche
  // dans l'index. Les deux se faussent séparément.
  std::vector<std::vector<std::uint8_t>> payloads;
  std::vector<formats::MoonBlock> blocks;
  // Écrites dans cet ordre, sans tri ni normalisation.
  std::vector<MoonEntrySpec> entries;
  // Des octets ajoutés à l'index après la dernière entrée.
  std::vector<std::uint8_t> index_tail;
  // Ajouté à la taille d'index que l'en-tête annonce.
  std::int64_t index_size_error = 0;
};

// Chaque contenu devient un bloc zstd (ou brut, si `stored`), rangé à la suite
// du précédent. Les entrées sont à fournir par l'essai.
[[nodiscard]] MoonLayout MakeMoonLayout(const std::vector<std::vector<std::uint8_t>>& contents,
                                        bool stored = false);

[[nodiscard]] std::vector<std::uint8_t> BuildMoon(const MoonLayout& layout);

// UNE ARCHIVE CONFORME, écrite par l'écrivain du client, pour qui a besoin
// d'un `.moon` et non d'un `.moon` faussé. Les noms sont des octets CP949.
struct MoonFileSpec {
  std::string name;
  std::vector<std::uint8_t> content;
};
// `block_bytes` à 1 range chaque fichier dans son propre bloc.
[[nodiscard]] std::vector<std::uint8_t> PackMoonFiles(
    const std::vector<MoonFileSpec>& files,
    std::uint32_t block_bytes = formats::kMoonDefaultBlockBytes);

}  // namespace ro::test_support
