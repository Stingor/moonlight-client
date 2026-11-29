#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "game/save_folder.h"

namespace moonclient {

// CE QUE LE CLIENT RETIENT DE L'ENCART D'ACCUEIL, SUR LE DISQUE : l'accueil que
// le joueur a masqué, tel qu'il était, et les nouveautés qu'il a déjà vues.
//
// ⚠ L'ACCUEIL MASQUÉ SE RETIENT PAR SON TEXTE ENTIER, et non par un numéro qu'on
// oublierait de monter : toute retouche le fait reparaître une fois.
//
// ⚠ C'EST ENTIÈREMENT CLIENT : le serveur n'en sait rien.

inline constexpr std::string_view kMotdMemoryFileName = "accueil.yml";

struct MotdMemory {
  // L'accueil tel qu'il était quand le joueur l'a masqué ; vide, il paraît.
  std::string welcome_hidden;
  // Les ids des nouveautés déjà vues, dans l'ordre où elles l'ont été.
  std::vector<std::string> seen_news;

  [[nodiscard]] bool Saw(std::string_view news_id) const;
  // Rend vrai si l'id est neuf.
  bool See(std::string_view news_id);
  // N'en garde que ceux que `known` nomme encore : une nouveauté retirée du
  // fichier n'a plus rien à retenir.
  void KeepOnly(const std::vector<std::string>& known);
};

[[nodiscard]] std::filesystem::path MotdMemoryPath(const std::filesystem::path& client_root);

// Un fichier absent ou illisible laisse les défauts : tout paraît.
void LoadMotdMemory(const std::filesystem::path& client_root, MotdMemory& into);

[[nodiscard]] bool SaveMotdMemory(const std::filesystem::path& client_root, const MotdMemory& from);

}  // namespace moonclient
