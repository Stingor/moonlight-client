#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ro/core/error.h"
#include "ro/vfs/vfs.h"

#include "game/yaml_text.h"

namespace moonclient {

// ── LE FICHIER DE L'ACCUEIL ─────────────────────────────────────────────────
//
// `data\yaml_files\motd.yml`, livré par la mise à jour : le message de bienvenue
// du serveur, et les nouveautés du client que l'encart d'accueil présente. La
// source vit dans le dépôt, sous `dist/data/yaml_files/motd.yml`, qui en
// documente le schéma.
//
// ⚠ CE QUI NE CHANGE QUE D'UNE VERSION À L'AUTRE. L'état du serveur à l'instant
// de la connexion — WoE ou event en cours — n'y a pas sa place : il vient du
// serveur.

inline constexpr std::string_view kMotdTablePath = "data\\yaml_files\\motd.yml";

// La seule version de schéma que ce lecteur comprend.
inline constexpr int kMotdTableVersion = 1;

// UNE LIGNE DE L'ACCUEIL, et sa couleur en 0xRRGGBB ; sans couleur, celle du
// texte.
struct MotdWelcomeLine {
  YamlText text;
  std::optional<std::uint32_t> rgb;
};

// UNE NOUVEAUTÉ.
struct MotdNews {
  // 🔴 STABLE : c'est lui que la mémoire du joueur retient comme vu. Le changer
  // remontre la nouveauté à tout le monde.
  std::string id;
  // « AAAA-MM-JJ ». La plus récente vient en tête.
  std::string date;
  // « AAAA-MM-JJ » : passé ce jour, la nouveauté ne paraît plus d'elle-même et
  // ne se lit plus qu'à la demande. Vide : jamais.
  std::string expires;
  YamlText title;
  YamlText text;
  // La ligne que le bouton tape dans la conversation, comme si le joueur
  // l'avait écrite.
  std::string command;
  // L'adresse en « https:// » que le bouton ouvre dans le navigateur.
  // 🔴 L'UN OU L'AUTRE : une nouveauté qui porte les deux est écartée. Sans
  // aucun des deux, pas de bouton.
  std::string url;
  // Le libellé du bouton ; vide, le libellé par défaut, qui suit son geste.
  YamlText button;
  // L'item dont l'icône accompagne la nouveauté ; zéro, aucune.
  std::uint32_t icon_item_id = 0;
};

class MotdTable {
 public:
  // Le texte de `motd.yml`. Refuse un texte qui n'est pas du YAML ou dont la
  // version n'est pas gérée. Une nouveauté mal formée — sans id, sans date
  // lisible, sans titre, avec une adresse qui n'est pas en « https:// » ou à
  // côté d'une commande, ou dont l'id se répète — est écartée et dite au
  // journal ; les autres restent.
  [[nodiscard]] static ro::core::Result<MotdTable> Parse(std::string_view yaml_text);

  [[nodiscard]] const std::vector<MotdWelcomeLine>& welcome() const noexcept { return welcome_; }
  // Du plus récent au plus ancien ; à date égale, dans l'ordre du fichier.
  [[nodiscard]] const std::vector<MotdNews>& news() const noexcept { return news_; }

  // L'ACCUEIL ENTIER, toutes langues comprises, pour savoir s'il a changé
  // depuis que le joueur l'a masqué. Vide sans accueil.
  [[nodiscard]] std::string WelcomeWording() const;

  // Les nouveautés écartées à la lecture, pour le journal.
  [[nodiscard]] const std::vector<std::string>& refused() const noexcept { return refused_; }

 private:
  std::vector<MotdWelcomeLine> welcome_;
  std::vector<MotdNews> news_;
  std::vector<std::string> refused_;
};

// Vrai pour une date « AAAA-MM-JJ » qui existe au calendrier.
[[nodiscard]] bool IsMotdDate(std::string_view date);

// Le jour courant, « AAAA-MM-JJ », en temps universel.
[[nodiscard]] std::string MotdToday();

// La table de l'installation. Absente ou illisible, elle est vide, et le dit au
// journal : l'encart ne paraît pas.
[[nodiscard]] MotdTable LoadMotdTable(ro::vfs::Vfs& vfs);

}  // namespace moonclient
