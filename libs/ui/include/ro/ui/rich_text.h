#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

namespace ro::ui {

// LE TEXTE BALISÉ DU CLIENT : couleurs, liens, et de quoi le sélectionner.
//
// Les descriptions d'objets et de compétences arrivent avec le balisage du jeu,
// et `vfs` le conserve exprès. Ce module le LIT et en fait une disposition :
// une boîte par glyphe, avec sa couleur, son lien et sa place.
//
// 🔴 IMGUI NE SAIT PAS SÉLECTIONNER DU TEXTE COLORÉ. Ses widgets de texte sont
// d'un seul ton et ne rendent aucune position ; `InputText` en lecture seule
// perdrait les couleurs et les liens. Il n'y a pas de demi-chemin : ou l'on
// renonce à la sélection, ou l'on pose soi-même chaque glyphe. Ce module fait
// la seconde.
//
// ── LE BALISAGE, TEL QUE LE CLIENT L'ÉCRIT ──────────────────────────────────
//
// `^RRGGBB`   change la couleur. ⚠ `^000000` NE VEUT PAS DIRE NOIR : c'est le
//             retour à la couleur par défaut du bloc.
// `<URL>texte<INFO>adresse</INFO></URL>`   un lien vers le dehors.
// `<NAVI>texte<INFO>carte,x,y,…</INFO></NAVI>`   un lien vers un lieu.
// `<ITEM>nom<INFO>id</INFO></ITEM>`   un lien vers un objet, par son
//             identifiant. Une charge qui n'en est pas un ne fait pas de lien :
//             le nom reste du texte, dans la couleur du flux.
// `<MOBL>id:rang:nom</MOBL>`   un lien vers la fiche d'un monstre. Le nom se
//             lit, l'identifiant devient la charge ; le rang ne se montre pas.
//             Mal formée — fermante absente, champ manquant, identifiant nul —,
//             la balise reste du texte, chevrons compris.
// `<TIPBOX>texte<INFO>id</INFO></TIPBOX>`   une fiche d'aide, par son rang.
//             Le client ne lit pas ces fiches : balises et charge s'effacent,
//             le texte se lit comme le reste du flux.
//
// 🔴 LA COULEUR EST UN FLUX, PAS UN ATTRIBUT DE LIGNE. Un `^RRGGBB` ouvert
// reste actif sur les lignes SUIVANTES jusqu'à sa fermeture : les tables du jeu
// écrivent la couleur une fois, en tête de paragraphe, et la referment plusieurs
// lignes plus bas. Réinitialiser à chaque ligne décolorerait tout sauf la
// première.

// CE QU'UN LIEN VISE.
enum class RichLinkKind : std::uint8_t {
  // Le dehors : une adresse http. ⚠ `ui` NE L'OUVRE PAS — elle rend l'intention,
  // et `app` décide. Ouvrir un navigateur depuis une donnée du jeu est un geste
  // vers l'extérieur, et il ne se prend pas au fond d'une couche de dessin.
  kAddress,
  // Un lieu : « carte,x,y,… ». Le client y envoie le personnage.
  kPlace,
  // Un objet : son identifiant en décimal. Le clic le décrit, Maj + clic le
  // repose dans la saisie, le clic droit ouvre son menu — les gestes de tout
  // lien d'objet.
  kItem,
  // Un monstre : son identifiant en décimal. Le clic ouvre sa fiche, le clic
  // droit le menu de tout lien de monstre.
  kMonster,
};

// ── LA CHARGE D'UN LIEU : `carte,x,y[,cible,trajet,fenêtre[,monstre]]` ──────
//
// Les trois premiers champs suffisent : le lien vise alors le PNJ posé sur la
// case, par n'importe quel trajet, et ouvre la fenêtre de navigation. Dès qu'un
// quatrième champ paraît, chaque champ absent vaut zéro.

// CE QUE LE LIEN VISE (4ᵉ champ).
enum class RichPlaceTarget : std::uint8_t {
  // La case `x,y` elle-même.
  kCell,
  // La carte : y entrer suffit, `x,y` ne sert pas.
  kMap,
  // Le PNJ des tables de navigation posé EXACTEMENT sur `x,y`.
  kNpc,
  // Une apparition de monstres de la carte, par sa classe de sprite (7ᵉ champ) ;
  // comme pour la carte, y entrer suffit.
  kMonster,
};

// CE QU'UNE RECHERCHE MONTRE : le 4ᵉ champ, quand le 5ᵉ demande une recherche.
enum class RichPlaceSearch : std::uint8_t { kAll, kMaps, kNpcs, kMonsters };

// Le 5ᵉ champ qui change le guidage en recherche : le 1ᵉʳ champ est alors le
// terme cherché, et non une carte.
inline constexpr int kRichPlaceSearchCode = -222;

// UN LIEU, lu dans la charge d'un lien `kPlace`.
struct RichPlace {
  // Le nom interne de la carte — ou le terme, pour une recherche.
  std::string map;
  int x = 0;
  int y = 0;
  RichPlaceTarget target = RichPlaceTarget::kNpc;

  // Le lien ouvre la recherche de la navigation sur `map`, au lieu de guider.
  bool search = false;
  RichPlaceSearch search_shows = RichPlaceSearch::kAll;

  // CE QUE LE TRAJET S'AUTORISE (5ᵉ champ, un chiffre décimal par permission) :
  // centaines, les services de transport et les warps vers les donjons ;
  // dizaines, les parchemins de téléportation ; unités, l'aéroport.
  bool allow_transport_services = true;
  bool allow_scrolls = false;
  bool allow_airport = true;

  // Le guidage ouvre la fenêtre de navigation (6ᵉ champ non nul).
  bool open_window = true;
  // La classe de sprite du monstre visé (7ᵉ champ), pour `kMonster`.
  std::uint32_t monster_class = 0;
};

// Rien quand la charge ne commence pas par « carte,x,y », ou que sa cible — ou
// la famille de sa recherche — n'est pas l'une de celles ci-dessus.
[[nodiscard]] std::optional<RichPlace> ReadRichPlace(std::string_view payload);

// L'OBJET, lu dans la charge d'un lien `kItem` : un identifiant décimal non
// nul, seul. Rien sinon.
[[nodiscard]] std::optional<std::uint32_t> ReadRichItem(std::string_view payload);

// LE MONSTRE, lu dans la charge d'un lien `kMonster` : même forme qu'un objet.
[[nodiscard]] std::optional<std::uint32_t> ReadRichMonster(std::string_view payload);

struct RichLink {
  RichLinkKind kind = RichLinkKind::kAddress;
  // La charge, telle qu'elle est écrite entre `<INFO>` et `</INFO>`. ⚠ ELLE NE
  // S'AFFICHE PAS : seul le texte qui l'entoure se montre.
  std::string payload;
};

// UNE BOÎTE = UN GLYPHE AFFICHÉ.
//
// 🔴 UN GLYPHE, PAS UN OCTET. Un caractère non-ASCII tient sur plusieurs octets
// en UTF-8 ; le découper en octets le dessinerait et le sélectionnerait morceau
// par morceau — des losanges à l'écran, et une copie coupée en plein accent.
struct RichBox {
  float left = 0.0F;
  float right = 0.0F;
  // Le haut de la rangée, en pixels depuis le début du bloc.
  float top = 0.0F;
  int row = 0;
  // Où ce glyphe commence dans le texte plat, et sa longueur en octets. C'est
  // par là que passent la sélection et la copie.
  int offset = 0;
  int length = 0;
  ImU32 color = 0;
  // Le rang du lien qui le porte, ou moins un.
  int link = -1;
};

// LE BLOC DISPOSÉ : le texte plat, ses glyphes, ses liens.
//
// ⚠ LE TEXTE PLAT N'EST PAS LA SOURCE : le balisage en est retiré, les fins de
// ligne y sont des `\n`, et les replis doux ajoutent une espace. C'est ce qu'on
// copie, parce que c'est ce qu'on lit.
struct RichText {
  std::string text;
  std::vector<RichBox> boxes;
  std::vector<RichLink> links;
  // La hauteur occupée, en pixels.
  float height = 0.0F;
  // 🔴 LA LARGEUR SUR LAQUELLE IL A ÉTÉ DISPOSÉ, et c'est le dessin qui en a
  // besoin : sa zone de souris doit couvrir le bloc, et il ne peut pas la
  // redemander à la place courante. Dans une INFOBULLE, qui se dimensionne sur
  // son contenu, cette place vaut presque zéro — la zone se réduisait à un trait
  // et la sélection ne mordait plus nulle part.
  float width = 0.0F;
};

// COMMENT MESURER UN MORCEAU DE TEXTE.
//
// ⚠ PASSÉE PLUTÔT QUE PRISE À IMGUI, et c'est ce qui rend la disposition
// ESSAYABLE : le repli, la coupure d'un mot et le regroupement des octets d'un
// caractère sont exactement là où les fautes se logent, et un banc d'essai n'a
// ni police ni fenêtre. On lui donne une règle à lui — un pixel par octet — et
// les distances deviennent des nombres qu'on peut écrire dans un essai.
using RichMeasure = float (*)(std::string_view piece, void* owner);

// La disposition d'un bloc.
//
// `lines` sont les lignes de la source, balisage compris. `wrap_width` est la
// largeur où le texte se replie, `line_height` le pas d'une rangée.
[[nodiscard]] RichText LayOutRichText(std::span<const std::string> lines, ImU32 default_color,
                                      float wrap_width, float line_height, RichMeasure measure,
                                      void* owner);

// UN BLOC DISPOSÉ, COUPÉ EN COLONNES d'au plus `rows_per_column` rangées, pour ce
// qui ne peut pas défiler : une infobulle ne reçoit pas la molette.
//
// Chaque colonne est un bloc complet, à dessiner seul, dont les rangées repartent
// de zéro. Couper APRÈS la disposition garde les replis et les couleurs ouvertes,
// qu'une coupe sur les lignes de la source perdrait.
//
// Une colonne préfère finir sur une fin de section — une rangée vide ou un trait
// de soulignés — si elle en trouve une dans le dernier tiers de sa hauteur ; la
// suivante ne commence jamais par du vide. Un bloc qui tient en `rows_per_column`
// rangées ressort entier, tel quel.
//
// ⚠ `most_columns` PRIME : la dernière colonne permise prend tout le reste, quitte
// à dépasser sa hauteur.
[[nodiscard]] std::vector<RichText> SplitRichTextColumns(RichText laid, float line_height,
                                                         int rows_per_column, int most_columns);

// LE TEXTE QUE MONTRE UN LIEN, tiré du texte plat : la tête de son menu.
[[nodiscard]] std::string RichLinkText(const RichText& laid, int link);

// LA LONGUEUR VISIBLE D'UNE LIGNE : ce qu'elle montre, tokens de couleur et
// balises retirés. Sert à qui doit juger de la largeur d'une ligne SOURCE.
[[nodiscard]] int VisibleLength(std::string_view line);

// Les deux octets d'un couple hexadécimal, ou moins un si ce n'en est pas un.
[[nodiscard]] int HexByte(std::string_view pair);

// LA DISPOSITION D'UN BLOC AVEC LA POLICE COURANTE. C'est `LayOutRichText` dont
// la mesure et la hauteur de ligne viennent d'ImGui.
[[nodiscard]] RichText LayOutRichTextHere(std::span<const std::string> lines, ImU32 default_color,
                                          float wrap_width);

// LES COULEURS D'UN BLOC RENDUES LISIBLES SUR UN PAPIER : celles que le texte
// porte en `^RRGGBB`, choisies pour un fond clair. Une couleur qui s'y lit
// assez ne bouge pas. Sur un papier clair, voir `ReadableOn` ; sur un sombre,
// la règle des scripts, `ScriptInkOn`.
void KeepReadable(RichText& laid, ImU32 paper);

// CE QUE LE JOUEUR A FAIT DANS UN BLOC.
struct RichTextAction {
  // Le rang du lien qu'il vient d'activer, ou moins un. ⚠ `ui` NE L'OUVRE PAS :
  // suivre une adresse est un geste vers le DEHORS, et il se décide chez
  // l'appelant — pas au fond d'une couche de dessin.
  int followed = -1;
  // Maj était tenu à ce clic : un lien d'objet se repose au lieu de s'ouvrir.
  bool followed_with_shift = false;
  // Le rang du lien survolé, ou moins un : l'aperçu n'attend pas un clic.
  int hovered = -1;
  // Le rang du lien sous un clic droit relâché, ou moins un : son menu.
  int menu = -1;
};

// QUAND LE TEXTE D'UN BLOC SE SÉLECTIONNE.
enum class RichTextSelect : std::uint8_t {
  // Au glisser, toujours : le bloc prend la souris, et la fenêtre ne se déplace
  // plus en le tirant.
  kFree,
  // Maj ou Ctrl tenu au clic. Sans eux, le glisser déplace la fenêtre comme
  // sur un fond nu ; un lien se suit toujours d'un clic.
  kWithModifier,
};

// DESSINE UN BLOC, ET LE LAISSE SE SÉLECTIONNER.
//
// ⚠ L'ÉTAT DE SÉLECTION VIT DANS LE RANGEMENT D'IMGUI, par identifiant de bloc
// et dans la fenêtre courante. `ui` ne possède rien de global, et une sélection
// qui survivrait à sa fenêtre désignerait un texte qui n'existe plus.
//
// ⚠ LE BLOC EST DESSINÉ TEL QU'IL A ÉTÉ DISPOSÉ : la disposition ne dépend pas
// de l'endroit — ses distances partent du coin du bloc —, et c'est ce dessin-ci
// qui y ajoute la position courante.
[[nodiscard]] RichTextAction DrawRichText(const char* id, const RichText& laid, float line_height,
                                          RichTextSelect select = RichTextSelect::kFree);

}  // namespace ro::ui
