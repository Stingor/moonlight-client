#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "ro/ui/description_placement.h"
#include "ro/ui/rich_link_menu.h"
#include "ro/ui/rich_text.h"
#include "ro/ui/skin_art.h"

namespace ro::ui {

// ── LA MÊME FENÊTRE, POUR UNE COMPÉTENCE ────────────────────────────────────
//
// 🔴 DEUX FENÊTRES, UN SEUL DESSIN. Le client en a deux — `0xc` pour un objet,
// `0x2e` pour une compétence — et ce client les rend avec les mêmes aides :
// même texte balisé, même sélection, mêmes liens. Ce qui diffère est ce
// qu'elles PORTENT, et rien d'autre.
//
// ⚠ ET ELLES S'OUVRENT ENSEMBLE SANS SE GÊNER : une description d'objet ouverte
// ne ferme pas celle d'une compétence. Deux états, deux fenêtres.

// LE CAST D'UNE COMPÉTENCE À UN RANG, tout en millisecondes.
//
// 🔴 DEUX TEMPS D'INCANTATION, ET ILS NE SE RÉDUISENT PAS PAREIL : le VARIABLE
// tombe avec la DEX et l'INT et se coupe à l'interruption, le FIXE ne bouge que
// sous certains états. Les additionner perdrait la moitié de ce qu'on vient
// demander.
struct SkillCastLevelView {
  int cast_variable_ms = 0;
  int cast_fixed_ms = 0;
  int cooldown_ms = 0;
  int after_delay_ms = 0;
};

// L'ESTIMATION DE DÉGÂTS, telle que le serveur la rend.
struct SkillDamageView {
  // ⚠ FAUX TANT QUE RIEN N'EST ARRIVÉ, et ce n'est pas « zéro dégât » : la
  // fenêtre doit dire qu'elle attend plutôt que d'écrire un compte inventé.
  bool told = false;
  // 0 : l'estimation vaut. 1 : la compétence ne fait pas de dégâts. 2 : cible
  // refusée ou introuvable.
  int status = 0;
  // Ce que le coup EST aux yeux du serveur : 1 arme, 2 magie, le reste divers.
  int attack_kind = 0;
  int level = 0;
  int hits = 0;
  std::int64_t least = 0;
  std::int64_t most = 0;
  std::int64_t average = 0;
  // ⚠ LE ZÉRO N'EST PAS « AUCUNE CIBLE » : c'est le mannequin neutre sans
  // défense. Le reste est un vrai monstre.
  std::uint32_t target_mob_id = 0;
  std::string_view target_name;
};

// Ce que la fenêtre de compétence montre.
struct SkillDescriptionView {
  std::uint16_t skill_id = 0;
  // Le libellé du client — « Heal ». ⚠ PAS LE NOM INTERNE, qui nomme le
  // fichier de l'icône.
  std::string_view name;
  // Les lignes de la table, BALISAGE COMPRIS. Voir `rich_text.h`.
  //
  // ⚠ LES DEUX PREMIÈRES SONT L'EN-TÊTE — « Heal - ID:28 » puis
  // « Max Level: 10 ». Le client les tient dans une boîte à part, au-dessus du
  // corps ; nous les laissons à leur place dans le fichier, qui est la même.
  std::span<const std::string> lines;
  SkinImage icon;
  // LE COÛT EN POINTS DE COMPÉTENCE, au rang qui compte. Zéro quand la table n'en
  // donne aucun — une compétence passive n'en coûte pas.
  int sp_cost = 0;
  // Le menu d'un lieu du texte offre le `@warp` du staff.
  bool staff_warp = false;

  // ── CE QUE LE SERVEUR SEUL SAIT ───────────────────────────────────────────
  //
  // ⚠ VIDES TANT QU'ON N'A PAS DEMANDÉ, et c'est le cas NORMAL : ces deux-là ne
  // viennent pas avec la description, ils se demandent quand on ouvre leur
  // onglet. La fenêtre dit alors qu'elle attend.
  std::span<const SkillCastLevelView> cast;
  SkillDamageView damage;
};

// Ce que la fenêtre de compétence garde d'une image à l'autre. Mêmes règles que
// celle d'un objet : voir `DescriptionWindowState`.
struct SkillDescriptionWindowState {
  bool open = false;
  std::uint16_t skill_id = 0;
  // LE BOUTON « SIGNALER UN BUG » de sa barre de titre, posé par `app` depuis
  // les réglages.
  bool bug_report = false;
  bool place_at_mouse = false;
  bool raise = false;
  // Où elle s'ouvre, posé par `app` depuis les réglages ; et si elle l'était à
  // l'image d'avant — seule une OUVERTURE la replace.
  DescriptionPlacement placement;
  bool was_open = false;
  RichTextSelect text_select = RichTextSelect::kWithModifier;

  // ⚠ LE TITRE PORTE AUSSI LE COÛT EN SP, qui change avec le niveau décrit :
  // il fait partie de la clé, sans quoi Gloria niveau 5 montrerait le coût du 1.
  std::string title;
  std::string title_for;
  std::size_t title_language = 0;
  int title_sp_cost = 0;

  // ── LES TROIS ONGLETS ─────────────────────────────────────────────────────
  //
  // 🔴 LE CAST ET LES DÉGÂTS NE SONT PAS DANS LA DESCRIPTION, et ils ne peuvent
  // pas y être : ils se CALCULENT, sur l'équipement et les états du personnage,
  // et changent d'une minute à l'autre. Le texte du jeu, lui, est écrit une fois
  // pour toutes. Deux natures différentes, deux onglets.
  int tab = 0;
  // La cible de l'estimation : le numéro de monstre saisi.
  //
  // ⚠ ZÉRO EST UNE CIBLE, pas une absence : c'est le mannequin neutre sans
  // défense, celui qui donne les dégâts BRUTS.
  int damage_target = 0;
  // Le menu d'un lien du texte : objet, monstre ou lieu.
  RichLinkMenu text_menu;
};

inline constexpr const char* kSkillDescriptionWindowId = "skill_description";

// CE QUE LE JOUEUR A DEMANDÉ À LA FENÊTRE D'UNE COMPÉTENCE.
//
// ⚠ À PART DE CELLE D'UN OBJET : elle porte les mêmes liens, et DEUX DEMANDES de
// plus. Les mêler ferait porter à la description d'une potion des champs qui ne
// la concernent pas.
struct SkillDescriptionAction {
  // L'adresse d'un lien qu'il vient de suivre, vide sinon. Voir
  // `DescriptionWindowAction` : `ui` ne l'ouvre pas.
  std::string followed;
  RichLinkKind followed_kind = RichLinkKind::kAddress;
  // Ce qu'on a choisi dans le menu d'un lien du texte.
  RichLinkMenuAsk text_menu;
  // « Signaler un bug » : `app` compose le contexte de la compétence montrée.
  bool report_bug = false;

  // La compétence dont on veut la table de cast, zéro sinon.
  //
  // ⚠ DEMANDÉE À CHAQUE IMAGE OÙ L'ONGLET EST OUVERT : c'est `app` qui décide de
  // ne pas harceler le serveur, parce que c'est lui qui sait ce qu'il a déjà.
  std::uint16_t want_cast = 0;
  // Et celle dont on veut l'estimation, avec la cible visée.
  std::uint16_t want_damage = 0;
  std::uint32_t damage_target = 0;
  // 🔴 REDEMANDER MÊME SI L'ON A DÉJÀ : le bouton « Calculer ». Ces chiffres
  // dépendent de l'équipement et des états, et rien n'avertit qu'ils ont changé.
  bool refresh = false;
};

// COMBIEN DE LIGNES D'EN-TÊTE la table écrit avant le corps.
//
// 🔴 DEUX, TOUJOURS : « <nom> - ID:<n> » puis « Max Level: <n> ». Le client les
// range dans une boîte de texte SÉPARÉE du corps, et c'est ce qui prouve que le
// découpage est une règle de la table et non une coïncidence.
inline constexpr std::size_t kSkillDescriptionHeaderLines = 2;

// DEMANDER LA DESCRIPTION D'UNE COMPÉTENCE : l'ouvre, ou la REFERME quand elle
// montre déjà celle-là. Le geste qui ouvre est donc aussi celui qui ferme,
// sans aller chercher la croix.
//
// ⚠ UNE AUTRE COMPÉTENCE REMPLACE LE CONTENU et fait remonter la fenêtre sous
// le curseur : son contenu changerait sinon derrière une fenêtre qu'on ne voit
// plus.
void AskSkillDescription(SkillDescriptionWindowState& state, std::uint16_t skill_id);

// LA FENÊTRE D'UNE COMPÉTENCE : celle qu'on ouvre au Ctrl + clic droit.
[[nodiscard]] SkillDescriptionAction DrawSkillDescriptionWindow(SkillDescriptionWindowState& state,
                                                                const SkillDescriptionView& view,
                                                                const SkinArt& art);

}  // namespace ro::ui
