#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace moonclient {

// LES MVP IGNORÉS DU CARNET DE CHASSE, sur le disque :
// `savedata\mvp_tracker_ignored.yml`, clés anglaises, HORS des profils — comme
// les lignes détachées, une liste que le joueur tient sur ce poste.
inline constexpr const char* kMvpIgnoredFileName = "mvp_tracker_ignored.yml";

// UN MVP IGNORÉ : la clé STABLE (monstre, carte) — jamais le rang du créneau,
// que le serveur refait à chaque démarrage.
struct MvpIgnoredMvp {
  // Zéro : créneau scripté, que la carte identifie.
  std::uint16_t mob_id = 0;
  std::string map;
  bool operator==(const MvpIgnoredMvp&) const = default;
};

[[nodiscard]] std::string WriteMvpIgnored(const std::vector<MvpIgnoredMvp>& ignored);
// Faux : texte illisible, et `into` intact. Une entrée sans carte, ou d'un
// monstre hors des seize bits du fil, est sautée ; un doublon aussi.
[[nodiscard]] bool ReadMvpIgnored(std::string_view text, std::vector<MvpIgnoredMvp>& into);
// Absent : liste vide ET succès. Illisible : faux — et le fichier ne doit pas
// être réécrit tant qu'on ne l'a pas relu proprement, pour ne pas effacer ce
// que le joueur corrigerait à la main.
[[nodiscard]] bool LoadMvpIgnored(const std::filesystem::path& client_root,
                                  std::vector<MvpIgnoredMvp>& into);
[[nodiscard]] bool SaveMvpIgnored(const std::filesystem::path& client_root,
                                  const std::vector<MvpIgnoredMvp>& ignored);

}  // namespace moonclient
