#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ro/core/error.h"
#include "ro/vfs/vfs.h"

namespace ro::vfs {

// LES EFFETS QUE LE CLIENT DÉSIGNE PAR UN NOM, et non par un numéro.
//
// C'est une FAMILLE À PART ENTIÈRE, à côté des `.str` numérotés et des effets
// procéduraux. Huit des douze fabriques d'unité au sol ne nomment pas leur
// effet par un identifiant mais par une chaîne — `kunaiarea_01_start`,
// `jack_frost_nova_loop`, `totem_of_tutelary_bottom_start`. Le client les
// résout dans une table de DONNÉES, qui donne pour chaque nom un fichier
// `.str`, un son et sa façon de le jouer.
//
// Ces chemins ne sont pas écrits dans le code du client : seule cette table les
// donne.
//
// ⚠ UN NOM DEMANDÉ PAR LE CODE PEUT MANQUER À LA TABLE. `new_cross_rain_bottom`
// en est le cas. Ce n'est pas une erreur de lecture : c'est un effet que ce
// client connaît et que ces données ne décrivent pas.

// La table, que `scripts/yaml_tables/install_text_tables.py` tire de
// `data\contentdata\effectdata\ez2streffect.bson` de l'installation :
//
//     version: 1
//     effects:
//       kunaiarea_01_start:
//         file: SHINKIRO_SHIRANUI\NPC_KINAI\kunaiarea_01_start.str
//         sound: effect\SHINKIRO_SHIRANUI\SS_KUNAIAREA_1.wav
//         offset_y: 9.0
inline constexpr std::string_view kNamedEffectTablePath = "data\\yaml_files\\named_effects.yml";

// Ce qu'un nom décrit. Un champ que la table n'écrit pas vaut le défaut posé
// ici.
//
// Les chemins sont RELATIFS : le fichier au dossier des effets, le son à celui
// des sons. Le dossier ne se déduit pas de la table, il vient du client.
struct NamedEffect {
  // Le nom, en minuscules. Le client abaisse la clé avant de la ranger.
  std::string name;
  // Relatif au dossier des effets, en CP949. Vide : aucune image.
  std::string file;
  // Relatif au dossier des sons, en CP949. Vide : muet.
  std::string sound;

  // Le décalage que le client écrit dans la position de l'effet, en unités du
  // monde, le troisième axe étant mis à zéro. `offset_y` est la HAUTEUR.
  float offset_x = 0.0F;
  float offset_y = 0.0F;

  // En MILLISECONDES. Le client le divise par seize pour en faire des tics ; le
  // son part un tic APRÈS l'effet.
  std::int32_t start_delay_ms = 0;
  // En TICS cette fois. Négatif veut dire AUCUNE secousse.
  std::int32_t quake_delay_ticks = -1;

  // L'IMAGE repart d'elle-même : l'effet ne meurt pas seul.
  bool is_infinite = false;
  // Deux valeurs du mot de rendu de l'hôte, 13 et 517. Elles s'excluent en
  // pratique.
  bool is_floor = false;
  bool is_above_ui = false;
  // Le BRUIT repart avec l'image. Une fiche infinie qui ne le porte pas sonne
  // une fois et dure ensuite en silence.
  bool is_sound_loop = false;
  bool is_to_ground = false;
};

// La table entière, triée par nom.
//
// Le tri est celui du client : une table ordonnée par la clé minusculée, octet
// par octet. Suivre le même ordre garde ouverte la seule chose qui s'en déduise
// — le RANG d'une fiche, dont le client fait un identifiant en lui ajoutant dix
// mille.
class NamedEffectTable {
 public:
  // Le texte de `named_effects.yml`. Refuse un texte qui n'est pas du YAML,
  // dont `version` n'est pas 1, sans table `effects` ou vide, dont une fiche
  // n'est pas une table, ou dont un champ n'entre pas dans son type.
  [[nodiscard]] static core::Result<NamedEffectTable> Parse(std::string_view yaml_text);

  // Nul si le nom est absent. La recherche abaisse la casse, comme le client.
  [[nodiscard]] const NamedEffect* Find(std::string_view name) const;

  [[nodiscard]] std::span<const NamedEffect> entries() const noexcept { return entries_; }

 private:
  std::vector<NamedEffect> entries_;
};

// Lit la table. ABSENTE, c'est une erreur `kNotFound` : sans elle aucun effet
// nommé ne paraît, et l'appelant le dit au journal.
[[nodiscard]] core::Result<NamedEffectTable> ReadNamedEffects(Vfs& vfs);

}  // namespace ro::vfs
