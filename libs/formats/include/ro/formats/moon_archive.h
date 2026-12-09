#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ro/core/byte_source.h"
#include "ro/core/error.h"

namespace ro::formats {

// ARCHIVE `.moon`, version 1, en lecture seule (ADR 0164).
//
// Les fichiers y sont rangés dans des BLOCS, bruts ou compressés par zstd, et
// plusieurs entrées peuvent désigner les mêmes octets. Le fichier :
//
//   en-tête   32 octets : signature, version, réservé, puis l'offset et les
//             deux tailles de l'index
//   blocs     les uns à la suite des autres
//   index     compressé par zstd : les blocs, puis les entrées triées par nom
//
// Les noms sont la CLÉ DU CLIENT, celle de `NormalizeGrfPath` : des octets
// CP949, A-Z abaissés, séparateurs en antislash. Un GRF et un `.moon` se
// cherchent donc par la même clé.

// « MOONARC » suivi d'un octet nul.
inline constexpr std::string_view kMoonSignature{"MOONARC\0", 8};
inline constexpr std::uint32_t kMoonVersion = 1;
inline constexpr std::uint64_t kMoonHeaderSize = 32;

// LES BORNES DU LECTEUR, confrontées aux tailles annoncées AVANT toute
// allocation : un fichier qui déclarerait un bloc de plusieurs gibioctets ne
// doit rien faire allouer. Le plus gros fichier d'une installation (une vidéo)
// reste sous les 100 Mio, et l'index d'une installation entière sous les
// 30 Mio : les deux bornes laissent une marge large.
inline constexpr std::uint32_t kMoonLargestBlockBytes = 512U * 1024U * 1024U;
inline constexpr std::uint32_t kMoonLargestIndexBytes = 256U * 1024U * 1024U;

// Les blocs décompressés que garde une archive ouverte : des fichiers voisins
// se lisent ensemble, et un bloc en porte des centaines.
inline constexpr std::size_t kMoonCachedBlocks = 8;

enum class MoonBlockCodec : std::uint8_t {
  kStored = 0,
  kZstd = 1,
};

struct MoonBlock {
  // Où le bloc commence dans le fichier.
  std::uint64_t offset = 0;
  // Sa taille dans le fichier, puis une fois décompressé. Égales pour un bloc
  // brut.
  std::uint32_t stored_size = 0;
  std::uint32_t size = 0;
  MoonBlockCodec codec = MoonBlockCodec::kStored;
};

struct MoonEntry {
  std::uint32_t block = 0;
  // Où ses octets commencent dans le bloc DÉCOMPRESSÉ, et combien il y en a.
  std::uint32_t offset = 0;
  std::uint32_t size = 0;
};

// LA SIGNATURE SEULE, pour qui doit choisir le lecteur d'un fichier : le
// format se reconnaît à ses premiers octets, pas à son extension.
[[nodiscard]] bool HasMoonSignature(core::ByteSource& source);

class MoonArchive {
 public:
  MoonArchive(const MoonArchive&) = delete;
  MoonArchive& operator=(const MoonArchive&) = delete;
  MoonArchive(MoonArchive&&) = default;
  MoonArchive& operator=(MoonArchive&&) = default;
  ~MoonArchive() = default;

  // Lit l'en-tête et l'index, et vérifie tout ce qui se vérifie sans lire un
  // bloc : chaque bloc dans le fichier et sous la borne, chaque entrée dans son
  // bloc, chaque nom déjà normalisé, les noms triés et sans doublon.
  [[nodiscard]] static core::Result<MoonArchive> Open(std::unique_ptr<core::ByteSource> source);
  [[nodiscard]] static core::Result<MoonArchive> OpenFile(const std::filesystem::path& path);

  [[nodiscard]] std::uint32_t version() const noexcept { return kMoonVersion; }
  [[nodiscard]] std::size_t entry_count() const noexcept { return entries_.size(); }
  [[nodiscard]] const std::vector<MoonBlock>& blocks() const noexcept { return blocks_; }

  // Noms normalisés, triés : des OCTETS CP949, comme ceux de `GrfArchive`.
  // Bâtie à la demande, comme la sienne : énumérer toute une archive est un
  // geste d'outil.
  [[nodiscard]] const std::vector<std::string>& names() const;

  // Les noms qui commencent par ce préfixe, écrit dans n'importe quelle casse et
  // avec l'un ou l'autre séparateur, dans l'ordre de l'index.
  //
  // ⚠ DES VUES SUR L'INDEX DE L'ARCHIVE : elles ne vivent pas plus qu'elle.
  [[nodiscard]] std::vector<std::string_view> NamesStartingWith(std::string_view prefix) const;

  [[nodiscard]] const MoonEntry* Find(std::string_view path) const;
  [[nodiscard]] bool Contains(std::string_view path) const { return Find(path) != nullptr; }

  // Erreur si l'entrée est absente, ou si son bloc ne se décompresse pas à la
  // taille annoncée.
  [[nodiscard]] core::Result<std::vector<std::uint8_t>> Read(std::string_view path);
  // La même lecture, pour une entrée DÉJÀ trouvée par `Find`. `reported_path`
  // ne sert qu'aux messages d'erreur.
  [[nodiscard]] core::Result<std::vector<std::uint8_t>> Read(const MoonEntry& entry,
                                                             std::string_view reported_path);

 private:
  MoonArchive() = default;

  // Le bloc décompressé, pris dans le cache ou lu puis gardé.
  [[nodiscard]] core::Result<const std::vector<std::uint8_t>*> DecompressedBlock(
      std::uint32_t block_index);

  std::unique_ptr<core::ByteSource> source_;
  std::vector<MoonBlock> blocks_;
  // ⚠ L'INDEX DÉCOMPRESSÉ EST GARDÉ, ET C'EST LUI QUI PORTE LES NOMS : les clés
  // de `entries_` sont des vues sur ses octets. Un `vector` déplacé emporte son
  // tampon sans le bouger, donc les vues survivent au déplacement de l'archive ;
  // `index_` ne doit plus jamais être vidé ni réalloué tant que `entries_` vit.
  std::vector<std::uint8_t> index_;
  // Triées par nom, comme l'index les écrit : la recherche est dichotomique.
  std::vector<std::pair<std::string_view, MoonEntry>> entries_;
  // Les blocs zstd décompressés le plus récemment, le plus récent à la fin.
  std::vector<std::pair<std::uint32_t, std::vector<std::uint8_t>>> cache_;
  mutable std::vector<std::string> names_;
  mutable bool names_listed_ = false;
};

}  // namespace ro::formats
