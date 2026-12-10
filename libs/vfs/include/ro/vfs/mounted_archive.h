#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "ro/core/error.h"
#include "ro/core/file_stamp.h"
#include "ro/formats/grf.h"
#include "ro/formats/moon_archive.h"

namespace ro::vfs {

// UNE ARCHIVE DE L'INSTALLATION : un GRF ou un `.moon` (ADR 0164), reconnu à
// sa signature et non à son extension. Le reste du client ne sait pas lequel
// il lit.
//
// Toutes les clés sont NORMALISÉES (`formats::NormalizeGrfPath`) : des octets
// CP949, A-Z abaissés, antislashs.
//
// ⚠ ELLE NE SE PARTAGE PAS ENTRE FILS, pas plus que les deux lecteurs qu'elle
// enveloppe.
class MountedArchive {
 public:
  enum class Kind : std::uint8_t { kGrf, kMoon };

  [[nodiscard]] static core::Result<MountedArchive> OpenFile(const std::filesystem::path& path);

  // Le chemin d'où elle vient — indispensable pour dire LAQUELLE a servi quand
  // deux archives portent le même fichier.
  [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }
  [[nodiscard]] Kind kind() const noexcept;
  // La version de son format : 0x200 pour un GRF 2.0, 1 pour un `.moon` v1.
  [[nodiscard]] std::uint32_t version() const noexcept;
  [[nodiscard]] std::size_t entry_count() const noexcept;

  // Tous ses noms, triés. Bâtis à la demande : énumérer toute une archive est
  // un geste d'outil.
  [[nodiscard]] const std::vector<std::string>& names() const;
  // ⚠ DES VUES SUR L'ARCHIVE : elles ne vivent pas plus qu'elle.
  [[nodiscard]] std::vector<std::string_view> NamesStartingWith(std::string_view prefix) const;

  [[nodiscard]] bool Contains(std::string_view key) const;
  // Erreur `kNotFound` si elle ne porte pas la clé.
  [[nodiscard]] core::Result<std::vector<std::uint8_t>> Read(std::string_view key);

  // L'état de l'entrée, vide si elle ne la porte pas. Pour un `.moon`, dont
  // un fichier n'est pas stocké seul, l'offset réunit le bloc (32 bits de
  // poids fort) et la place dans le bloc décompressé, et la taille stockée est
  // celle du bloc.
  [[nodiscard]] std::optional<core::FileStamp> Stamp(std::string_view key) const;

 private:
  MountedArchive(std::filesystem::path path,
                 std::variant<formats::GrfArchive, formats::MoonArchive> archive);

  std::filesystem::path path_;
  std::variant<formats::GrfArchive, formats::MoonArchive> archive_;
};

}  // namespace ro::vfs
