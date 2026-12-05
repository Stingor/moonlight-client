#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/align_grid.h"
#include "ro/ui/hud_frame.h"
#include "ro/ui/skin_art.h"

namespace ro::ui {

// LA GRILLE D'ICÔNES DE MENU : les boutons qui ouvrent les fenêtres du jeu —
// statut, équipement, inventory, skills, guilde, options…
//
// 🔴 C'EST LA PORTE D'ENTRÉE DE CEUX QUI NE CONNAISSENT PAS LES TOUCHES. Tout ce
// qu'elle ouvre s'ouvre aussi au clavier ; mais un joueur qui arrive cherche une
// icône avant de chercher Alt+E, et une fenêtre sans icône est une fenêtre
// qu'il ne trouvera pas.
//
// ⚠ ELLE NE FAIT RIEN ELLE-MÊME. Elle rend la commande cliquée ; c'est `app`
// qui sait quelle fenêtre elle ouvre, et par le même chemin que la touche —
// deux chemins finiraient par se comporter autrement.
//
// ⚠ UNE ICÔNE DONT LA FENÊTRE N'EXISTE PAS ENCORE RESTE À SA PLACE. Le clic
// ouvre alors une fenêtre d'attente qui le dit, plutôt que de ne rien faire :
// un bouton muet se lit comme une panne. Et l'icône ne bougera pas le jour où
// sa fenêtre arrivera — les autres non plus.

// LES COMMANDES DE LA GRILLE, DANS L'ORDRE OÙ LE CLIENT LES POSE.
//
// 🔴 L'ORDRE EST CELUI DE LA GRILLE : une icône masquée ne laisse pas de trou,
// la suivante prend sa place. Le réordonner déplacerait toutes les icônes que
// le joueur a dans l'œil.
enum class MenuCommand : std::uint8_t {
  kStatus,
  kEquipment,
  kItem,
  kSkill,
  kBooking,
  kParty,
  kGuild,
  kBattleground,
  kQuest,
  kWorldMap,
  kNavigation,
  kOption,
  kBank,
  kReplay,
  kMail,
  kAchievement,
  kTip,
  kCashShop,
  kShortcut,
  kSocialNetwork,
  kAttendance,
  kAdventurerAgency,
  kReputation,
  kAdventureGuide,
  kProbability,
  // ── LES ICÔNES DE CE CLIENT, que le jeu n'a pas ───────────────────────────
  //
  // ⚠ APRÈS CELLES DU JEU, et c'est l'ordre qui le dit : elles prennent les
  // cases qui suivent la dernière icône du jeu, sans en déplacer aucune.
  //
  // Les trois premières ont un bitmap dans l'installation, aux conventions de
  // nom du jeu ; le nôtre passe avant lui — voir `OurMenuIconPath`.
  //
  // L'ALBUM DE CARTES, puis L'ATLAS DES RECETTES.
  kCardAlbum,
  kCraftAtlas,
  // LE CARNET DE CHASSE MVP : album, Atlas, puis carnet.
  kMvpTracker,
  // LA FICHE DU PET, que le jeu n'ouvre que par le menu du pet.
  //
  // ⚠ TOUTES LES SUIVANTES N'ONT AUCUN BITMAP DU JEU : leur art est le nôtre,
  // livré avec le client — voir `OurMenuIconPath`.
  kPetWindow,
  // LE TABLEAU DES CLASSEMENTS, que le jeu n'a pas.
  kRankingBoard,
  // LE MARCHÉ, qui remplace la recherche d'échoppes.
  kMarket,
  // LA BASE DE DONNÉES des objets et des monstres.
  kDatabase,
  // LES MINI-JEUX, un par jeu, que la salle du menu d'Échap ouvre aussi.
  //
  // 🔴 MASQUÉES À L'USINE : le joueur les allume une à une dans les options.
  // Un jeu n'est pas une fenêtre qu'on cherche en arrivant, et trois cases de
  // plus repousseraient la grille d'une rangée.
  kRojeweled,
  kRoggle,
  kSurvivors,
  // L'ARMURERIE, le storage d'équipement du compte Moonlight. ⚠ MONTRÉE MÊME
  // QUAND LE SERVEUR NE LA SERT PAS, comme l'album : le clic dit alors pourquoi
  // rien ne s'ouvre.
  kArmory,
  // ── HORS DE LA GRILLE ─────────────────────────────────────────────────────
  //
  // LE BOUTON DU VOTE SHOP, posé à part. C'est une icône du jeu,
  // mais pas une case de sa grille : il n'y prend aucun rang, et sa place
  // d'origine est la sienne. Le jeu le montre ou le cache par `/cashshop`.
  kCashShopButton,
};
inline constexpr std::size_t kMenuCommandCount =
    static_cast<std::size_t>(MenuCommand::kCashShopButton) + 1;

// UNE ENTRÉE DU CATALOGUE.
struct MenuIconEntry {
  MenuCommand command = MenuCommand::kStatus;
  // Le nom du bitmap, entre `bt_` et `.bmp` : `menu_icon\bt_<stem>.bmp`.
  std::string_view stem;
  // 🔴 LA GRILLE LA MONTRE-T-ELLE ? Six commandes du jeu n'ont pas d'icône
  // chez le client de ce serveur — des services que le serveur n'offre pas —,
  // et en dessiner une annoncerait une fonction qui n'existera jamais ici.
  bool shown = false;
  // A-t-elle un second bitmap, « nouveau », pour signaler du neuf (courrier non
  // lu, succès débloqué…) ? Six commandes seulement.
  bool has_news_art = false;
  // 🔴 HORS DE LA GRILLE : un bouton à part, dont l'unique bitmap vit dans
  // `basic_interface\` (voir `MenuButtonPath`). Il ne prend aucun rang, donc ne
  // décale aucune case, et sa place d'origine est `DefaultMenuButtonCorner`.
  bool off_grid = false;
};

// Le catalogue entier, dans l'ordre de `MenuCommand`.
[[nodiscard]] std::span<const MenuIconEntry> MenuIconCatalogue();
[[nodiscard]] const MenuIconEntry& MenuIconOf(MenuCommand command);

// Le libellé de l'infobulle, DÉJÀ TRADUIT.
[[nodiscard]] const char* MenuIconLabel(MenuCommand command);

// LES QUATRE BITMAPS D'UNE ICÔNE.
//
// ⚠ QUATRE FICHIERS, PAS UN ATLAS NI UNE TEINTE : l'état enfoncé et l'état
// « nouveau » sont dessinés à part, et chacun a sa taille — le « nouveau »
// déborde vers le haut.
enum class MenuIconArt : std::uint8_t {
  kNormal,
  kPressed,
  kNews,
  kNewsPressed,
};

// LE NOM DE FICHIER D'UNE ICÔNE, pour un Doram ou non.
//
// ⚠ LE STATUT D'UN DORAM A SON PROPRE DESSIN (`status_doram`) : c'est la seule
// icône qui dépende du personnage.
[[nodiscard]] std::string_view MenuIconStem(MenuCommand command, bool doram);

// Le chemin complet, sous le dossier d'interface, écrit en UTF-8.
[[nodiscard]] std::string MenuIconPath(std::string_view stem, MenuIconArt art);

// ── NOS ICÔNES, dessinées pour ce client ────────────────────────────────────
//
// 🔴 ELLES PASSENT AVANT CELLES DU JEU, état par état : la nôtre si elle est
// livrée, sinon le bitmap de l'installation, sinon le carré de secours.
//
// ⚠ DES NOMS À NOUS, À PLAT, EN PNG : `data\ui_icons\menu_<stem>.png`, puis
// `_pressed`, `_new` et `_new_pressed`. Le préfixe `menu_` rend le nom unique
// dans un dossier que toutes nos icônes partageront ; le PNG porte son alpha,
// sans clé magenta.
//
// 🔴 ELLES SONT DESSINÉES À DOUBLE DENSITÉ : un pixel d'interface y vaut
// `kOurIconDensity` pixels de côté. Elles prennent donc la place exacte du
// bitmap du jeu, et restent nettes quand l'échelle d'interface grandit.
//
// Elles se redessinent par `scripts/ui_icons/draw_menu_icons.py`.
inline constexpr std::string_view kOurIconFolder = "data\\ui_icons\\";
inline constexpr float kOurIconDensity = 2.0F;

// Le chemin de NOTRE image pour cet état, écrit en UTF-8.
[[nodiscard]] std::string OurMenuIconPath(std::string_view stem, MenuIconArt art);

// NOTRE IMAGE RAMENÉE À SA TAILLE D'INTERFACE : la texture reste entière, seule
// la place qu'elle prend se divise par la densité. Vide, elle reste vide.
[[nodiscard]] SkinImage AtOurDensity(SkinImage ours);

// L'IMAGE QU'UN ÉTAT MONTRE : la nôtre, ramenée à sa taille d'interface, quand
// elle est livrée ; sinon celle du jeu, vide quand l'installation ne l'a pas.
[[nodiscard]] SkinImage PreferredMenuIconArt(const SkinImage& ours, const SkinImage& native);

// LE CHEMIN DU BITMAP D'UN BOUTON HORS GRILLE : `basic_interface\<stem>.bmp`.
// ⚠ UN SEUL FICHIER pour les trois états — normal, survol, enfoncé.
[[nodiscard]] std::string MenuButtonPath(std::string_view stem);

// ── LA GÉOMÉTRIE DU CLIENT, en pixels d'interface à l'échelle 1 ─────────────
//
// Cinq icônes par rangée, au pas de 42 sur 43. ⚠ LE PAS, PAS LA TAILLE DU
// BITMAP : une icône qui n'aurait pas la taille attendue ne décale pas ses
// voisines.
inline constexpr std::size_t kMenuIconsPerRow = 5;
inline constexpr float kMenuIconColumnPitch = 42.0F;
inline constexpr float kMenuIconRowPitch = 43.0F;
// De combien l'icône « nouveau » monte au-dessus de la normale : son badge
// déborde en haut, et la place en est réservée au-dessus de la première rangée.
inline constexpr float kMenuIconNewsLift = 6.0F;
// Le côté du carré dessiné quand le bitmap manque à l'installation.
inline constexpr float kMenuIconFallbackSide = 32.0F;

// LE COIN D'UNE CASE, relatif au coin du contenu, pour la case de ce rang parmi
// les icônes MONTRÉES.
[[nodiscard]] ImVec2 MenuIconCellOffset(std::size_t shown_rank);

// La place de la grille entière pour ce nombre d'icônes, badge compris.
[[nodiscard]] ImVec2 MenuIconsGridSize(std::size_t shown_count);

// CE QU'UNE ICÔNE MONTRE, composé par `app`.
struct MenuIconView {
  MenuCommand command = MenuCommand::kStatus;
  SkinImage normal;
  SkinImage pressed;
  SkinImage news;
  SkinImage news_pressed;
  // 🔴 LA FENÊTRE EXISTE-T-ELLE DANS CE CLIENT ? Faux, le clic ouvre la fenêtre
  // d'attente au lieu de rendre la commande.
  bool ported = false;
  // Du neuf à signaler : le bitmap « nouveau » remplace alors le normal.
  bool news_lit = false;
  // UN ÉTAT EN COURS à signaler — en file au champ de bataille : une pastille
  // sur l'icône, pour celles qui n'ont pas de bitmap « nouveau ».
  bool dot_lit = false;
  // 🔴 SA FENÊTRE EST OUVERTE, et l'icône le montre en restant ENFONCÉE.
  //
  // ⚠ POUR LES ICÔNES DE CE CLIENT SEULEMENT. Chez le jeu, l'enfoncé ne dure
  // que le temps du clic ; les nôtres sont des BASCULES, et leur second bitmap
  // dit ce que fera le prochain clic. Sans lui, rien ne distingue une fenêtre
  // ouverte mais cachée derrière une autre d'une fenêtre jamais ouverte.
  bool shows_open = false;
  // La touche qui fait la même chose — « Alt+E » —, ou vide.
  std::string shortcut;
  // LE NOM QUE CE SERVEUR DONNE À CETTE FENÊTRE, quand il en a un à lui : il
  // remplace le libellé du catalogue. Vide, c'est celui-ci.
  std::string label;
};

struct MenuIconsState {
  // LA FENÊTRE D'ATTENTE, et la commande qu'elle remplace.
  bool placeholder_open = false;
  MenuCommand placeholder = MenuCommand::kStatus;
  // LE COIN SOUS LEQUEL LA GRILLE S'ACCROCHE, à l'écran : le bas-gauche de la
  // fenêtre « Basic Info » quand elle est montrée, posé à chaque image. Vide, la
  // grille part du coin de l'écran.
  //
  // 🔴 ACCROCHÉE, LA GRILLE EST CELLE DU JEU : chaque icône prend sa case sous
  // la fenêtre et la suit, figée. Les places rangées par le joueur restent dans
  // le fichier, intactes, et reviennent quand la fenêtre s'éteint. Le bouton
  // hors grille garde la sienne.
  std::optional<ImVec2> dock;
  // ACCROCHÉE, LA GRILLE S'OUVRE ET SE FERME par son bandeau de tête. ⚠ FERMÉE
  // À CHAQUE LANCEMENT, comme dans le jeu, qui ne retient son état que le temps
  // de la partie.
  bool grid_open = false;
};

// ── LA GRILLE ACCROCHÉE, EN PIXELS D'ART ────────────────────────────────────
//
// L'origine est le coin haut-gauche de la grille, QUATRE PIXELS AU-DESSUS du
// bas de la fenêtre : son bandeau de tête recouvre le bas de « Basic Info ».
inline constexpr float kMenuGridAboveDock = 4.0F;
inline constexpr float kMenuGridWidth = 220.0F;
// Haute de quatre rangées jusqu'à vingt icônes ; au-delà, de ses rangées
// entières — voir `MenuGridHeight`.
inline constexpr float kMenuGridHeight = 197.0F;
inline constexpr std::size_t kMenuGridTallAfter = 20;
// Le bandeau : 219 × 9, quatre pixels sous le haut ; celui du « nouveau »
// déborde de quatre pixels au-dessus et se pose au haut même.
inline constexpr float kMenuGridBandTop = 4.0F;
inline constexpr float kMenuGridBandWidth = 219.0F;
inline constexpr float kMenuGridBandHeight = 9.0F;
inline constexpr float kMenuGridNewsBandHeight = 13.0F;
// Le panneau sombre commence sous le bandeau.
inline constexpr float kMenuGridBackgroundTop = 13.0F;
// LE PIED DU PANNEAU : ses cinq dernières lignes, qui portent le liseré du bas,
// son ombre et le coin arrondi. Au-dessus de lui, toutes les lignes de l'image
// sont la même.
inline constexpr float kMenuGridPanelFoot = 5.0F;
// La première icône, depuis le coin de la grille.
inline constexpr float kMenuIconsDockLeft = 9.0F;
inline constexpr float kMenuIconsDockTop = 23.0F;

// LA HAUTEUR DE LA GRILLE ACCROCHÉE pour ce nombre de cases, en pixels d'art.
//
// 🔴 LE PANNEAU COUVRE TOUTES LES RANGÉES, y compris celles que le jeu n'a pas :
// son image s'arrête à la cinquième, et ce client en montre davantage. Au-delà
// de vingt icônes, la grille prend donc la hauteur de ses rangées entières —
// cinq font exactement celle où l'image du jeu finit —, et chaque rangée de
// plus l'allonge d'un pas.
[[nodiscard]] float MenuGridHeight(std::size_t grid_count);

inline constexpr const char* kMenuPlaceholderId = "menu_placeholder";

// ── LA PLACE DES ICÔNES, posée par le joueur ────────────────────────────────
//
// 🔴 CHAQUE ICÔNE EST UN CADRE LIBRE, SANS HABILLAGE. Le jeu les pose dans une
// grille nue, sans fenêtre autour ; ici le joueur les range une à une, où il
// veut, comme ses jauges : aimantées entre elles et à la grille d'alignement, et
// emportées en bloc au CTRL quand elles se touchent.
//
// ⚠ VERROUILLÉES, ELLES SE CLIQUENT ; déverrouillées, elles se déplacent et
// n'ouvrent rien. Un même geste ne peut pas vouloir dire les deux.

// La place d'une icône.
struct MenuIconPlace {
  // ⚠ NÉGATIF = JAMAIS POSÉE : l'icône prend alors sa case de la grille du jeu.
  // Une position posée est toujours dans l'écran, donc jamais négative.
  float x = -1.0F;
  float y = -1.0F;
  // Le bord d'ancrage de chaque axe, en rang d'`AnchorSide` : voir `HudRect`.
  int across = 0;
  int down = 0;
  // Masquée par le joueur. ⚠ ELLE GARDE SA PLACE : la remontrer la rend là où
  // elle était.
  bool hidden = false;
};

struct MenuIconsLook {
  // ⚠ VERROUILLÉES PAR DÉFAUT : une icône qui s'attrape par accident en pleine
  // mêlée est une icône perdue.
  bool locked = true;
  bool sticky = true;
  // CE QU'OUVRENT LE STATUT ET L'ÉQUIPEMENT : la fenêtre du jeu, ou la fiche de
  // personnage. ⚠ LA GRILLE NE LES LIT PAS : c'est `app` qui route le clic.
  // D'usine, chacune garde ce qu'elle ouvrait : la petite fenêtre de statut,
  // et la fiche.
  bool status_opens_game_window = true;
  bool equipment_opens_game_window = false;
  // Une place par commande du catalogue, indexée par son rang.
  std::array<MenuIconPlace, kMenuCommandCount> places{};
};

[[nodiscard]] bool MenuIconPlaced(const MenuIconPlace& place) noexcept;

// La marge entre la grille d'origine et les bords de l'écran.
inline constexpr float kMenuIconsScreenMargin = 8.0F;

// LE COIN QU'UNE ICÔNE JAMAIS POSÉE PREND : sa case dans la grille du jeu, la
// grille entière rangée au coin haut-GAUCHE de l'écran. Le coin haut-droit est
// celui de la minimap.
//
// 🔴 IL SE CALCULE ET NE SE PERSISTE PAS. Un défaut écrit dans le fichier serait
// celui d'UNE taille d'écran, et suivrait le joueur qui change de résolution.
//
// ⚠ `grid_rank` EST SON RANG PARMI LES ICÔNES QUE LE CATALOGUE MONTRE, masquées
// par le joueur comprises : masquer une icône ne déplace pas ses voisines.
[[nodiscard]] ImVec2 DefaultMenuIconCorner(std::size_t grid_rank, float scale);

// LE COIN D'ORIGINE D'UN BOUTON HORS GRILLE : sous la grille, contre le bord
// gauche.
//
// ⚠ PAS À SA DROITE : c'est là que la rangée des états commence, et elle
// grandit vers la droite — voir `MenuIconsHomeRight`.
inline constexpr float kMenuButtonGap = 8.0F;
[[nodiscard]] ImVec2 DefaultMenuButtonCorner(std::size_t grid_count, float scale);

// LE BORD DROIT DE LA GRILLE D'ORIGINE, à l'écran, pour ce qui se range à côté
// d'elle. Compté sur une rangée pleine : le catalogue montre bien plus de
// `kMenuIconsPerRow` icônes, et un voisin ne doit pas bouger quand le joueur en
// masque une.
[[nodiscard]] float MenuIconsHomeRight(float scale);

// Ce que la grille rend à l'appelant, pour cette image.
struct MenuIconsAnswer {
  std::optional<MenuCommand> clicked;
  // Une icône a bougé : à l'appelant de persister.
  bool moved = false;
};

// CE QUE PRODUIT LE CLIC SUR UNE ICÔNE.
//
// Une icône portée rend sa commande. Une icône qui ne l'est pas ouvre la
// fenêtre d'attente — ou la referme, si c'est déjà la sienne : un second clic
// sur le même bouton est le geste qu'on fait pour s'en débarrasser.
[[nodiscard]] std::optional<MenuCommand> PressMenuIcon(MenuIconsState& state,
                                                       const MenuIconView& icon);

// Dessine les icônes et la fenêtre d'attente.
//
// ⚠ `icons` NE PORTE QUE LES ICÔNES QUE LE CATALOGUE MONTRE, dans son ordre :
// c'est leur rang qui décide de la case d'origine — sauf pour un bouton hors
// grille, qui a la sienne. Celles que le joueur a masquées y sont, et ne se
// dessinent pas.
//
// ⚠ DÉVERROUILLÉES, LES ICÔNES JAMAIS POSÉES SE SÈMENT à leur case d'origine :
// le bloc CTRL les emporte, et il ne peut emporter qu'une place écrite.
[[nodiscard]] MenuIconsAnswer DrawMenuIcons(MenuIconsState& state,
                                            std::span<const MenuIconView> icons,
                                            MenuIconsLook& look, const AlignGrid& grid,
                                            HudGrip& grip, const SkinArt& art);

}  // namespace ro::ui
