#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "ro/core/error.h"
#include "ro/formats/icon_tint.h"
#include "ro/vfs/item_info_text.h"
#include "ro/vfs/vfs.h"

namespace ro::vfs {

// LA TABLE DES OBJETS DU CLIENT : tout ce que le fil ne dit pas.
//
// Le fil ne porte qu'un identifiant. L'apparence, la description, l'icône, le
// nombre d'emplacements de carte viennent d'`item_info.yml`.
//
// 🔴 LE NOM VIENT DU SERVEUR, ET DE LUI SEUL : il se lit dans `item_db.yml`,
// l'export de sa base. Le client ne tient aucune liste de noms ; un objet que le
// serveur ne connaît pas n'a donc pas de nom.
//
// ⚠ ELLE VIT DANS `vfs` ET NON DANS `render`. Le catalogue de sprites n'en
// lisait que deux nombres, ce qui suffisait tant qu'on ne dessinait que des
// armes ; l'interface en veut le texte. Une table de treize méga-octets ne se
// lit pas deux fois, et « catalogue de sprites » aurait fini par désigner un
// endroit où l'on range les noms d'objets.

// Un objet, tel que la table le décrit.
struct ItemEntry {
  // Le nom affiché, en UTF-8 : le `Name` du serveur, sans le « [N] » final que
  // certains portent — ce suffixe se compose depuis `card_slots`. Vide pour un
  // objet que le serveur ne connaît pas.
  //
  // ⚠ LA RECHERCHE D'ÉCHOPPES COMPARE PAR CE NOM : un nom de la table qui mêle
  // du coréen à l'anglais ne se retrouve qu'en tapant ce coréen.
  std::string name;

  // Le nom de RESSOURCE : celui du fichier, dans l'archive.
  //
  // ⚠ IL EST EN CP949. C'est un chemin d'archive, et les archives sont indexées
  // dans cet encodage : en UTF-8, il ferait chercher un fichier qui n'existe
  // nulle part.
  std::string resource;

  // La description, une entrée par ligne, en UTF-8.
  //
  // ⚠ LE BALISAGE DU CLIENT EST CONSERVÉ : les jetons de couleur `^RRGGBB` et les
  // liens `<URL>` et `<NAVI>`. Les retirer ici priverait de couleur qui saura les
  // rendre ; ce n'est pas à la lecture d'en décider.
  //
  // ⚠ CE NE SONT PAS LES LIGNES DE LA TABLE : `DescribeItem` en pose trois en
  // tête, et chaque `#` final y est devenu une ligne `kDescriptionRule`. Qui veut
  // le texte de l'objet seul passe par `ItemOwnLines`.
  std::vector<std::string> description;

  // L'APPARENCE que l'objet donne quand on le porte — la classe d'une arme, la
  // forme d'un bouclier.
  std::uint16_t view_id = 0;

  // Combien de cartes l'objet peut recevoir. C'est ce nombre qui compose le
  // suffixe « [N] » du nom affiché.
  std::uint8_t card_slots = 0;

  // La couleur posée sur son icône au chargement ; `kNone` : l'icône telle que
  // l'installation la donne.
  formats::IconTint tint = formats::IconTint::kNone;
};

class ItemTable {
 public:
  void Put(std::uint32_t item_id, ItemEntry entry);

  // Nomme un objet. Un objet absent entre dans la table, avec la description
  // d'un objet dont `item_info.yml` ne dit rien.
  void SetName(std::uint32_t item_id, std::string_view name);

  [[nodiscard]] const ItemEntry* Find(std::uint32_t item_id) const;

  // L'apparence d'un objet, ou zéro s'il n'en donne pas — et zéro aussi pour un
  // objet que la table ignore. Les deux se dessinent pareil : les mains vides.
  [[nodiscard]] std::uint16_t ViewOf(std::uint32_t item_id) const;

  // Son nom de ressource, EN CP949, ou vide.
  [[nodiscard]] std::string_view ResourceOf(std::uint32_t item_id) const;

  [[nodiscard]] std::size_t size() const noexcept { return by_id_.size(); }
  [[nodiscard]] bool empty() const noexcept { return by_id_.empty(); }

  // Tout ce que la table porte, pour qui la RELÈVE — un outil hors jeu, un
  // compte. ⚠ SANS ORDRE : deux parcours ne rendent pas la même suite, et rien
  // de ce qui s'affiche ne doit en dépendre.
  [[nodiscard]] const std::unordered_map<std::uint32_t, ItemEntry>& entries() const noexcept {
    return by_id_;
  }

 private:
  std::unordered_map<std::uint32_t, ItemEntry> by_id_;
};

// LA TABLE : `data\yaml_files\item_info.yml`, une source éditée (ADR 0112) que
// l'éditeur de tables corrige. Une ligne par objet (coupée ici pour la
// lecture), ses champs tous facultatifs :
//
//     version: 1
//     items: {
//       1201: {resource: "나이프", slots: 3, view: 1,
//              description: ["Une lame courte.#", "^0000CCPoids :^000000 40"]},
//     }
//
// Le texte est en UTF-8, la ressource comprise : le lecteur la retranscode en
// CP949, l'encodage des archives.
//
// ⚠ C'EST DU YAML, MAIS LU SANS BIBLIOTHÈQUE YAML : la table pèse une douzaine
// de méga-octets, qu'un analyseur général lit en secondes. Le lecteur n'accepte
// que cette forme — une ligne par objet, des textes entre guillemets doubles aux
// échappements de JSON — et refuse le reste plutôt que de le lire de travers.
inline constexpr std::string_view kItemInfoPath = "data\\yaml_files\\item_info.yml";

// ── CE QUE LE SCRIPT DE CHARGEMENT AJOUTE, ET QUE NOUS DEVONS AJOUTER AUSSI ──
//
// 🔴 LA TABLE N'EST PAS LA DESCRIPTION. Le client ne l'affiche pas telle quelle :
// le script de chargement de l'installation — `SystemEN\itemInfo.lua` — ajoute
// trois lignes AVANT le texte de l'objet :
//
//     AddItemIdentifiedDesc(id, URL_PREFIX .. id .. URL_MID .. id .. URL_SUFFIX)
//     if DESC.ViewID > 0 then AddItemIdentifiedDesc(id, "ViewID : " .. ViewID) end
//     AddItemIdentifiedDesc(id, " ")
//
// Ses règles se recopient ICI, où elles sont vérifiables, et c'est la seule
// raison pour laquelle le lien de base de données et le numéro d'apparence
// apparaissent dans une description : ils ne sont dans AUCUNE donnée.
//
// ⚠ L'ADRESSE EST CELLE DE CE SERVEUR-LÀ. Elle vit dans son dossier de jeu, et
// c'est lui qui la choisit ; la recopier ici est un emprunt assumé, pas une
// dépendance que le client irait chercher ailleurs.
//
// ⚠ C'EST LA FICHE DU NOUVEAU SITE (/objets/<id>) : l'ancienne page du forum
// disparaît avec sa migration, et le site y redirigera les anciens liens.
inline constexpr std::string_view kDatabaseLinkPrefix = "<URL>ItemID : ";
// Le balisage qui entoure l'adresse dans une ligne de description.
inline constexpr std::string_view kDatabaseLinkInfo = "<INFO>";
inline constexpr std::string_view kDatabasePageUrl = "https://site.moonlight-destiny.fr/objets/";
inline constexpr std::string_view kDatabaseLinkSuffix = "</INFO></URL>";
// ⚠ UNE ESPACE, PAS UNE LIGNE VIDE : c'est ce que le script écrit, et une ligne
// vide ne se replierait pas de la même façon.
inline constexpr std::string_view kDescriptionGap = " ";

// LE TRAIT DE SÉPARATION DU CLIENT : vingt-quatre soulignés, ni plus ni moins.
//
// 🔴 CE N'EST PAS UN DESSIN MAIS DU TEXTE, et c'est le script du client qui
// l'écrit. Un vrai filet — pleine largeur, épaisseur du thème — ne serait pas ce
// que le joueur voit : le sien s'arrête net au bout de vingt-quatre caractères,
// et il se sélectionne et se copie avec le reste.
inline constexpr std::string_view kDescriptionRule = "________________________";

// L'ADRESSE DE LA FICHE D'UN OBJET, sans le balisage qui l'entoure dans une
// description. ⚠ COMPOSÉE ICI ET NULLE PART AILLEURS : c'est la même adresse que
// la première ligne d'une description, et deux endroits qui l'assemblent
// finiraient par ne plus pointer au même endroit.
[[nodiscard]] std::string ItemDatabaseUrl(std::uint32_t item_id);

// L'OBJET TEL QUE LE CLIENT LE MONTRE, au nom près, tiré d'une entrée de la table : la
// ressource retranscodée en CP949, les trois lignes du script de chargement en
// tête de la description, et chaque `#` final changé en trait. Refuse une
// ressource que le CP949 ne sait pas écrire à l'identique, et une teinte dont
// le mot n'est pas celui d'une `formats::IconTint`.
//
// ⚠ C'EST LA RÈGLE QUE `ParseItemTable` APPLIQUE À CHAQUE ENTRÉE, et la seule :
// qui montre une entrée hors de la table — l'éditeur de tables, pour son
// aperçu — passe par elle, et voit ce que le jeu verra.
[[nodiscard]] core::Result<ItemEntry> DescribeItem(ItemInfoRecord record);

// LES LIGNES DE L'OBJET LUI-MÊME : sa description sans celles que `DescribeItem`
// pose en tête — le lien de base de données, l'apparence, le blanc. Les traits
// nés d'un `#` final y restent.
//
// ⚠ QUI RÉSUME UN OBJET PART D'ELLES, pas de `description` : l'en-tête ne dit
// rien de ce que l'objet fait, et son lien est du balisage qu'un texte nu
// montrerait chevrons compris.
//
// Une description qui ne s'ouvre pas par le lien ressort entière.
[[nodiscard]] std::span<const std::string> ItemOwnLines(const ItemEntry& entry);

// Lit la table, et les noms dans l'item_db du serveur (`kServerItemDbPath`). Une
// table ABSENTE rend une table VIDE, pas une erreur : le jeu
// se joue sans, en montrant des numéros là où il montrerait des noms. Une table
// ILLISIBLE, elle, est une erreur — mieux vaut le savoir que jouer aveugle.
[[nodiscard]] core::Result<ItemTable> ReadItemTable(Vfs& vfs);

// Le texte d'`item_info.yml`, et celui de l'item_db du serveur qui nomme les
// objets. Un objet que seul le serveur connaît entre dans la table avec son nom.
// Un item_db VIDE laisse tous les noms vides : ce n'est pas une erreur.
//
// Refuse un texte qui n'a pas la forme que le script écrit (voir plus haut),
// dont `version` n'est pas 1, ou dont une ressource n'existe pas en CP949.
[[nodiscard]] core::Result<ItemTable> ParseItemTable(std::string_view item_info_text,
                                                     std::string_view item_db_text = {});

}  // namespace ro::vfs
