#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "ro/core/error.h"
#include "ro/render/accessory_look.h"
#include "ro/render/actor_layers.h"
#include "ro/render/body_sprite_key.h"
#include "ro/render/sprite_tables.h"
#include "ro/vfs/item_table.h"
#include "ro/vfs/monster_skill_actions.h"
#include "ro/vfs/vfs.h"

namespace ro::render {

// De l'APPARENCE d'un acteur aux FICHIERS qui la dessinent.
//
// Le serveur ne nomme aucun fichier : il annonce des identifiants — un métier,
// une coiffure, un accessoire, un objet tenu, une robe — et c'est le client qui
// les traduit, avec trois sources que ce module reproduit :
//
//   - ses tables de données, converties sous data\yaml_files\ (voir
//     `sprite_tables.h`) : le nom d'un monstre, d'un PNJ, d'un accessoire,
//     d'une arme, d'une cape ; et, pour la cape, de quel côté du corps elle
//     passe, image par image ;
//   - sa table des objets : la classe d'une arme, la forme d'un bouclier ;
//   - son exécutable : le nom de corps d'un métier joueur, le numéro de
//     fichier d'une coiffure, le dossier de ses armes. Voir client_tables.cpp.
//
// Cette couche ne lit ni le réseau ni la simulation : app lui remet des
// nombres et reçoit des chemins.

// Ce que le serveur dit d'un acteur, réduit à ce qui choisit ses fichiers.
struct ActorLook {
  // Un joueur se compose de pièces — corps, tête, coiffes, ce qu'il tient, sa
  // cape. Tout le reste est un sprite unique, dont le métier est une classe de
  // monstre ou de PNJ — ou, pour un objet au sol, un identifiant d'objet.
  bool player = false;
  bool item = false;
  std::uint32_t job = 0;
  // 0 = femme, 1 = homme, comme le serveur.
  std::uint8_t sex = 0;
  // La coiffure telle qu'annoncée. Ce n'est PAS un numéro de fichier : les
  // premières coupes sont permutées, et pas de la même façon selon le sexe.
  std::uint16_t hair = 0;
  // Le costume ; zéro est la tenue ordinaire.
  std::uint16_t body_style = 0;
  // Bas, milieu, haut : des identifiants d'accessoire, zéro pour rien.
  std::array<std::uint16_t, 3> headgears{};
  // Ce que chaque main tient : des identifiants d'OBJET — ou une vue, si la
  // base d'objets du serveur en déclare une. Zéro pour rien. Une arme à deux
  // mains ne se dit qu'à droite ; ce que la main gauche tient est un bouclier,
  // ou une seconde arme.
  std::uint32_t weapon = 0;
  std::uint32_t shield = 0;
  // La cape : un identifiant de robe, zéro pour rien.
  std::uint16_t robe = 0;
  // Monté sur une monture cash-shop : le corps devient celui de la
  // monture, la cape le suit, et les mains se vident. C'est un ÉTAT que le
  // serveur pose et retire, pas un champ de l'apparence.
  bool cash_mount = false;
  // Zéro = la palette du .spr.
  std::int16_t hair_palette = 0;
  std::int16_t body_palette = 0;
  // Faux : `body_palette` est la couleur de vêtement du serveur, que le client
  // traduit en numéro de fichier (voir `BodyPalettePath`). Vrai : elle nomme
  // body_<n>.pal tel quel, comme le fait une recette de style.
  bool body_palette_names_file = false;
  // LE STYLE : l'identifiant d'une recette de couleurs que la garde-robe
  // connaît, ou zéro pour l'apparence native. Voir `ActorWardrobe::SetStyle`.
  //
  // 🔴 IL FAIT PARTIE DE L'APPARENCE, ET C'EST OBLIGATOIRE. La garde-robe range
  // ses tenues par apparence : sans ce champ, deux joueurs de même classe et
  // même couleur de vêtement PARTAGERAIENT leur tenue, donc la palette de
  // l'un repeindrait l'autre.
  //
  // 🔴 UNE RECETTE MODIFIÉE PREND UN NOUVEL IDENTIFIANT. Voir `SetStyle` : ce
  // qui est déjà dessiné ne se mute pas.
  std::uint32_t style = 0;
  // LA TÊTE D'ORC : la tête du joueur cède la place au visage d'orc des effets,
  // sans palette de cheveux. Un ÉTAT, comme la monture, et pas un champ de
  // l'apparence que le joueur choisit.
  bool orc_head = false;
  // LA COMBINAISON DE MADOGEAR, et non la machine : sur un corps de Madogear
  // (`IsMadogearJob`), le corps et la lueur prennent l'armure (« 마도아머 »
  // au lieu de « 마도기어 », MEISTER_MADOGEAR2 au lieu de 1), et l'ombre
  // s'élargit. Un ÉTAT encore : la valeur d'EFST_MADOGEAR_TYPE.
  bool madogear_suit = false;
  // L'HABIT DU GM, sur un joueur : le corps et l'épée du personnage GM
  // remplacent ceux du métier — désarmé, il la tient encore —, et la traînée
  // de l'arme s'éteint. La coupe, les coiffes, le bouclier et la cape restent
  // ceux du métier, comme dans le client.
  //
  // 🔴 L'HABIT GARDE LES COULEURS DE SON .SPR : ni la couleur de vêtement ni la
  // recette de style ne le teignent. Leurs index sont ceux du corps du métier,
  // et sur l'habit ils peindraient au hasard. La tête le suit : sous l'habit,
  // la couleur de cheveux ne charge aucune palette, et la coupe garde celle de
  // son propre .spr, assortie à l'habit.
  bool gm_outfit = false;
  // L'ACCESSOIRE D'UN PET : l'apparence que le serveur annonce, zéro pour
  // rien. Il ne pose pas de coiffe : il remplace le .act du corps — voir
  // `PetAccessoryAnimationPath`. Ignoré hors d'un pet.
  std::uint16_t pet_accessory = 0;
  // L'ACCESSOIRE MONTRÉ SEUL, à la place du corps : l'oiseau ou le chariot de
  // cette clé de teinture. Hors d'un joueur seulement ; `job` reste nul.
  AccessoryKind accessory = AccessoryKind::kNone;
  std::uint8_t accessory_key = 0;
};

// Ce qui traduit une apparence en fichiers.
struct SpriteCatalog {
  // LES TABLES DE SPRITES — voir `ro/render/sprite_tables.h`.
  SpriteTables tables;
  // LA TABLE DES OBJETS, entière — voir `ro/vfs/item_table.h`. Le renderer n'en
  // lit que deux nombres, l'apparence et le nom de ressource ; l'interface, qui
  // la reçoit par le même chemin, en lit le texte. Treize méga-octets ne se
  // lisent pas deux fois.
  //
  // Vide si le fichier manque — plus rien ne se tient alors en main.
  vfs::ItemTable items;
  // LE GESTE D'UNE CRÉATURE POUR UNE COMPÉTENCE — voir
  // `ro/vfs/monster_skill_actions.h`. Vide si la table manque : aucune
  // créature ne bouge alors en employant une compétence.
  vfs::MonsterSkillActionTable monster_skill_actions;
};

// LE NOM DE RESSOURCE d'une classe qui n'est pas un métier joueur — celui qui
// nomme son sprite, et sous lequel la table des gestes la range.
[[nodiscard]] std::string NonPlayerResourceName(const SpriteCatalog& catalog, std::uint32_t job);

// Lit les tables de sprites, la table des objets et les gestes de créature.
// Un fichier absent laisse sa table vide ; un fichier illisible refuse le
// catalogue, en se nommant.
[[nodiscard]] core::Result<SpriteCatalog> LoadSpriteCatalog(vfs::Vfs& vfs);

// Une pièce à charger.
struct ActorPieceFiles {
  ActorPart part = ActorPart::kBody;
  // Les chemins à essayer dans l'ordre, SANS extension, en UTF-8 : le premier
  // qui existe l'emporte. Une coiffe a une variante Doram que la plupart des
  // chapeaux n'ont pas ; le client l'essaie, puis retombe sur le chemin humain.
  std::vector<std::string> candidates;
  // La palette de remplacement, ou vide pour celle du .spr.
  std::string palette_path;
  // Vrai quand l'absence de TOUS les chemins est un cas ordinaire et non une
  // anomalie : le client sonde ses armes, ses traînées, ses boucliers et ses
  // capes, et n'en dessine aucun sans un mot quand le fichier manque.
  bool optional = false;
  // Le .act, quand il ne porte pas le nom du .spr retenu ; vide sinon. Deux
  // pièces seulement ont leurs deux fichiers à des chemins différents : la cape,
  // et la tête d'un Doram sans coupe.
  std::string animation_path;
  // La priorité de dessin de cette coiffe ou de cette cape ; nullopt pour une
  // pièce qui se range dans l'ordre d'émission. Voir `PartDrawOrder`.
  std::optional<LayerPriority> layer_priority;
  // ANCRÉE À LA TÊTE alors que sa partie ne l'est pas : une cape-coiffe.
  bool head_anchored = false;
  // Une coiffe qui garde sa hauteur à pied sur une monture : voir
  // `IgnoresRiding`.
  bool ignores_riding = false;
};

// Le sprite d'OMBRE, le même pour tout le monde. Le client le charge à part de
// l'acteur, par son nom nu.
inline constexpr std::string_view kShadowSpritePath = "data\\sprite\\shadow";

// De combien l'ombre d'un acteur est grandie, ou ZÉRO s'il n'en porte pas.
//
// DEUX SOURCES, dans cet ordre, comme le client.
// D'abord le RAYON au sol : quand la classe y figure, l'échelle vaut deux fois
// le rayon plus un. Sinon le FACTEUR d'ombre, que le client relève classe par
// classe au démarrage en appelant ReqshadowFactor de zéro à trente-deux mille,
// et qu'il garde en cache. Un pour ce qui ne figure ni dans l'une
// ni dans l'autre.
//
// La tombe d'un monstre n'en a aucune : le client l'écarte nommément. Un
// portail non plus, mais c'est la table qui le dit, par un facteur nul. Un objet
// au sol en porte une petite, quatre dixièmes, que ni l'une ni l'autre table ne
// règle. Et la combinaison de Madogear passe outre les deux tables : une fois et
// demie, 1,12 pour le bébé.
//
// ⚠ L'ÉCHELLE NE DIT PAS SI L'OMBRE SE PEINT À CETTE IMAGE : un joueur assis ou
// mort n'en porte pas, une créature à demi transparente non plus. C'est `app`
// qui en décide, d'après l'état de l'acteur.
[[nodiscard]] float ShadowScaleFor(const SpriteCatalog& catalog, const ActorLook& look);

// Le sprite de corps. Pour un joueur, d'après son métier, son sexe et sa
// race ; pour un objet au sol, d'après la ressource que la table des objets
// lui donne ; pour les autres, d'après la table des noms et la plage de la
// classe, qui choisit le dossier. nullopt quand la classe désigne un modèle
// 3D, que rien ici ne dessine, ou un objet que la table ne connaît pas.
//
// ⚠ Le style de corps ne désigne un COSTUME que dans la plage des classes de
// tenue alternative ; partout ailleurs c'est le corps ordinaire. Le serveur met
// dans ce champ la classe du personnage lui-même quand il ne porte aucune tenue
// alternative, et le lire comme un numéro de costume fait chercher un fichier
// qui n'existe pas.
[[nodiscard]] std::optional<std::string> BodySpritePath(const SpriteCatalog& catalog,
                                                        const ActorLook& look);

// Vrai quand la classe se dessine en modèle 3D : elle n'a alors aucun sprite.
[[nodiscard]] bool DrawnAsModel(const SpriteCatalog& catalog, const ActorLook& look);

// Le corps, puis ce sur quoi se rabattre s'il manque : une tenue alternative
// absente de l'installation laisse le corps ordinaire, plutôt qu'un acteur
// invisible — rien ne s'ancre sans corps.
[[nodiscard]] std::vector<std::string> BodySpritePaths(const SpriteCatalog& catalog,
                                                       const ActorLook& look);

// LE .IMF DU CORPS D'UN JOUEUR, `data\imf\<nom>_<sexe>.imf`, ou rien pour ce
// qui n'en lit pas : un acteur non joueur, un objet, un accessoire seul,
// l'habit du GM.
//
// ⚠ SON NOM N'EST PAS CELUI DU CORPS : le client le prend dans une table à
// part, où un métier avancé reprend souvent le fichier de son métier de base.
// Un métier que la table ne nomme pas lit celui du novice.
[[nodiscard]] std::optional<std::string> BodyImfPath(const ActorLook& look);

// La tête d'un joueur.
[[nodiscard]] std::string HeadSpritePath(const ActorLook& look);

// Une coiffe, ou rien si la table ne connaît pas l'accessoire.
[[nodiscard]] std::vector<std::string> HeadgearSpritePaths(const SpriteCatalog& catalog,
                                                           const ActorLook& look,
                                                           std::uint16_t accessory);

// LE .ACT DU CORPS D'UN PET PARÉ, sans extension, à côté de `body_path` : celui
// que `SpriteTables::pet_accessory_acts` nomme pour l'accessoire. Le .spr reste
// celui de l'espèce, qui porte déjà les images de l'accessoire.
//
// Vide quand l'acteur n'est pas un pet paré, ou que la table ne connaît pas
// l'accessoire : le corps garde alors son propre .act.
[[nodiscard]] std::string PetAccessoryAnimationPath(const SpriteCatalog& catalog,
                                                    const ActorLook& look,
                                                    std::string_view body_path);

// L'arme tenue, dans l'ordre où le client la cherche : par le nom propre de sa
// classe d'abord, par le nom de sa famille ensuite. Deux armes en main se
// dessinent en une seule pièce, nommée par le couple.
[[nodiscard]] std::vector<std::string> WeaponSpritePaths(const SpriteCatalog& catalog,
                                                         const ActorLook& look);

// La traînée de l'arme — le trait de lumière qui suit une lame —, quand son
// fichier existe.
[[nodiscard]] std::vector<std::string> WeaponTrailPaths(const SpriteCatalog& catalog,
                                                        const ActorLook& look);

// LES DEUX ARMES D'UN AMBIDEXTRE, CHACUNE SOUS SON PROPRE SPRITE.
//
// Le client d'origine dessine deux armes en main d'une seule pièce, nommée par
// leur couple : deux dagues différentes deviennent la même paire générique.
// Ici, chaque main garde le sprite de son objet — celui que WeaponSpritePaths
// donnerait si elle le tenait seule —, la droite au rang de l'arme et la gauche
// au rang de la traînée, qu'elle remplace.
//
// nullopt quand la main gauche ne tient pas d'arme — un bouclier, ou rien — ou
// que rien ne se dessine en main. `main_hand` est vide quand seule la gauche
// est armée. C'est la garde-robe qui juge, fichiers en main, si la séparation
// tient : voir ActorWardrobe.
struct DualWieldFiles {
  std::vector<std::string> main_hand;
  std::vector<std::string> off_hand;
};
[[nodiscard]] std::optional<DualWieldFiles> DualWieldSpritePaths(const SpriteCatalog& catalog,
                                                                 const ActorLook& look);

// Le bouclier : la variante propre à l'objet d'abord, la forme générique
// ensuite — et rien pour les métiers auxquels le client n'en dessine pas.
[[nodiscard]] std::vector<std::string> ShieldSpritePaths(const SpriteCatalog& catalog,
                                                         const ActorLook& look);

// La cape. Le client cherche son .spr d'abord À PLAT, sous le nom de la robe —
// suffixé pour un Doram —, puis dans la disposition par métier ; son .act, lui,
// toujours par métier. nullopt sans cape, pour une robe qu'aucune table ne nomme,
// et pour la mécanicienne en Madogear, à qui le client n'en dessine pas.
//
// UNE CAPE-COIFFE se dessine en coiffe : son sprite est celui de l'accessoire de
// même numéro, ancré à la tête (`head_anchored`), sans aucune des exclusions de
// la cape — Madogear compris. Voir `IsHelmRobe`.
[[nodiscard]] std::optional<ActorPieceFiles> GarmentFiles(const SpriteCatalog& catalog,
                                                          const ActorLook& look);

// VRAI POUR UNE CAPE-COIFFE : une apparence de cape que headgear_layers.yml
// marque `helm_robe`, ou que la table des capes ne nomme pas et que celle des
// coiffes nomme. Un costume équipé dans l'emplacement de la cape (Angelic Long,
// ou une coiffe déclarée « Garment » par le serveur) porte ainsi le numéro
// d'une coiffe.
[[nodiscard]] bool IsHelmRobe(const SpriteCatalog& catalog, std::uint16_t robe);

// LA PRIORITÉ DE DESSIN d'une apparence portée à cet emplacement — une coiffe,
// ou la cape pour une cape-coiffe —, direction par direction : celle que
// headgear_layers.yml donne à cette direction, sinon à l'apparence, sinon à
// l'emplacement. Une autre partie ne se dessine pas (`kUndrawnPriority`).
[[nodiscard]] LayerPriority HeadgearLayerPriority(const SpriteTables& tables, ActorPart slot,
                                                  std::uint32_t view);

// VRAI POUR UNE APPARENCE que headgear_layers.yml marque `ignore_riding` — une
// coiffe, ou la cape d'une cape-coiffe, sous le même numéro. Sur un joueur en
// selle (`RidingFootLook`), elle se pose en hauteur sur l'ancre du corps à pied.
[[nodiscard]] bool IgnoresRiding(const SpriteTables& tables, std::uint32_t view);

// L'APPARENCE À PIED D'UN JOUEUR EN SELLE : le métier à pied de celui qu'il
// montre (`FootJobOf`), sans monture du shop ni combinaison de Madogear, le
// style de corps gardé. Le métier montré se lit en selle, monture du shop
// comprise : un Genetic transcendé sur la sienne retombe sur le Genetic.
// La monture du shop suffit à mettre en selle, même un métier qui n'en a pas
// de corps. nullopt pour qui n'est ni joueur ni en selle.
[[nodiscard]] std::optional<ActorLook> RidingFootLook(const ActorLook& look);

// LA PRIORITÉ D'UNE CAPE dessinée devant le corps : celle d'une cape-coiffe ;
// `kTopLayerGarmentPriority` pour une cape du dessus ; nullopt pour une autre,
// qui suit le corps, sous la tête et les coiffes.
[[nodiscard]] std::optional<LayerPriority> GarmentLayerPriority(const SpriteCatalog& catalog,
                                                                std::uint16_t robe);

// Où la cape se dessine, image par image, d'après les tables de couches du
// client. Vide — devant, toujours — sans cape, sans table, ou pour une
// cape-coiffe, qui se range parmi les coiffes.
[[nodiscard]] GarmentPlacement GarmentPlacementFor(const SpriteCatalog& catalog,
                                                   const ActorLook& look);

// Le rang d'animation d'ATTAQUE : dix ou onze pour un joueur, selon son métier
// et ce qu'il tient ; deux pour une créature. Les taekwons tirent au sort à chaque coup ;
// chance_tenth, de zéro à neuf, en tient lieu. Un HOMONCULE tire aussi au sort,
// une fois sur deux entre son rang deux et son rang six — un dixième pair
// donne le six —, sauf Eleanor, qui frappe toujours au deux.
[[nodiscard]] std::size_t AttackAnimation(const SpriteCatalog& catalog, const ActorLook& look,
                                          std::uint8_t chance_tenth);

// LE RANG D'ATTAQUE QUE L'ARME SEULE DÉCIDE, sans le tirage du taekwon : celui
// de l'état d'action neuf, la variante d'attaque des compétences de barde et de
// danseuse. Deux pour une créature.
[[nodiscard]] std::size_t AttackVariantAnimation(const SpriteCatalog& catalog,
                                                 const ActorLook& look);

// L'image de l'attaque où le coup d'un JOUEUR porte — c'est là que la cible
// bronche —, comptée depuis le début de l'animation, d'après une table par
// métier et par arme. Une créature n'y passe pas : son image est celle du
// marqueur du coup de son .act, voir `ActorOutfit::AttackSoundFrame`.
[[nodiscard]] float DamageFrame(const ActorLook& look, std::size_t attack_animation);

// Le facteur de cadence de l'attaque : la durée que le serveur lui donne,
// rapportée aux 432 ms d'une attaque à vitesse un — plafonnée à un, sauf pour
// un arc. Il multiplie la durée de chaque image.
[[nodiscard]] float AttackMotionFactor(const SpriteCatalog& catalog, const ActorLook& look,
                                       std::uint32_t attack_motion_ms);

// LA DURÉE D'IMAGE QUE L'IMPACT D'UNE COMPÉTENCE IMPOSE à son lanceur, en pas
// de vingt-quatre millisecondes, par-dessus celle de l'attaque — ou rien. Fatal
// Menace, sur un coup qui éclabousse (sorte 5), pose quatre fois le quotient de
// sa durée d'attaque par 432 ms, sans plafond ; une durée nulle ne pose rien.
[[nodiscard]] std::optional<float> ImpactFramePeriodSteps(std::uint16_t skill_id,
                                                          std::uint8_t damage_type,
                                                          std::uint32_t attack_motion_ms);

// Le facteur de cadence de la BLESSURE : la durée que le serveur donne au coup
// pour sa CIBLE, rapportée aux 288 ms d'une blessure à vitesse un. Il multiplie lui aussi la
// durée de chaque image, et il n'est PAS plafonné.
//
// ⚠ Ce n'est ni la même unité ni le même plafond que l'attaque, et surtout ce
// n'est pas une DURÉE : le serveur annonce 288 pour la plupart des monstres,
// et la prendre pour une durée fait broncher tout le monde pendant exactement
// 288 ms, quel que soit ce que son .act déclare.
//
// La SORTE du coup entre ici parce que le défaut d'une durée nulle en dépend :
// le client y substitue 1440 ms, sauf pour un coup ordinaire ou encaissé, qu'il
// laisse à zéro — et zéro veut alors dire « la cadence que le
// fichier déclare », donc un.
[[nodiscard]] float HurtMotionFactor(std::uint32_t hurt_motion_ms, std::uint8_t damage_type);

// LA CADENCE QU'UNE BLESSURE LAISSE, en pas de vingt-quatre millisecondes par
// image — celle qu'une méthode nommée relit ensuite sur l'acteur.
//
// La posture de blessure part à la cadence du fichier (`file_steps`, déjà
// relevée à un pas), sans facteur : le facteur de cadence ne sert qu'à
// l'attaque, et le client le remet à un après chaque action. C'est ENSUITE que
// le quotient de la blessure (la durée du serveur sur 288, zéro pour un coup
// ordinaire sans durée) la retouche, et pas de la même façon selon la cible :
//   - un JOUEUR voit sa cadence MULTIPLIÉE par le quotient quand il ne dépasse
//     pas un ;
//   - une CRÉATURE la voit REMPLACÉE par le quotient lui-même, sans plancher ;
//   - au-delà de un, la cadence reste celle du fichier des deux côtés — le
//     quotient va alors à un autre réglage, que cette cadence ne lit pas.
[[nodiscard]] float HurtCadenceSteps(float file_steps, std::uint32_t hurt_motion_ms,
                                     std::uint8_t damage_type, bool player_class);

// LA CADENCE D'UNE ACTION QUI COMMENCE, en pas de vingt-quatre millisecondes
// par image : celle que son fichier déclare, relevée à un pas au moins.
[[nodiscard]] float FileCadenceSteps(float frame_interval_ms);

// LA BLESSURE TELLE QU'ELLE SE JOUE : sa cadence (voir `HurtCadenceSteps`) et
// le nombre de PASSAGES qu'elle tient. Au-delà de un, le quotient ne touche pas
// la cadence : il allonge la tenue, la dernière image restant affichée jusqu'à
// ce que ce nombre de passages soit écoulé.
struct HurtPlay {
  float cadence_steps = 1.0F;
  float passes = 1.0F;
};
[[nodiscard]] HurtPlay HurtPlayFor(float file_steps, std::uint32_t hurt_motion_ms,
                                   std::uint8_t damage_type, bool player_class);

// L'IMAGE DE LA BLESSURE `since_ms` après qu'elle a porté, ou RIEN quand elle
// n'a pas commencé ou qu'elle est finie. Elle défile à sa cadence, se TIENT sur
// sa dernière image, et finit quand les passages sont écoulés — un au moins.
[[nodiscard]] std::optional<std::size_t> HurtFrameAt(const HurtPlay& play, std::size_t frame_count,
                                                     float since_ms);

// CE QUE L'IMAGE DE FRAPPE D'UN JOUEUR RECULE POUR SON PROJECTILE, en
// millisecondes : huit pas pour la flèche d'un arc, vingt-quatre pour le trait
// d'une baguette (voir `ShootsWandBolts`), huit pour l'âme qu'un Doram tire
// sous l'état qui la donne — l'arme et l'âme s'ajoutent. Rien pour une
// créature, dont le geste ne recule pas. C'est la part du retard que l'attaque
// elle-même pose, et que le coup d'une compétence d'état deux pose aussi.
[[nodiscard]] float ArrowDelayMs(const SpriteCatalog& catalog, const ActorLook& look,
                                 bool shoots_souls);

// Le retard du coup ORDINAIRE sur la cible, en millisecondes, quand un
// projectile lent le porte : la flèche d'un archer, le trait d'une baguette,
// l'âme d'un Doram, et celui de quelques monstres — un rattrapage par espèce,
// ajouté au coup et non au geste.
[[nodiscard]] float ProjectileDelayMs(const SpriteCatalog& catalog, const ActorLook& look,
                                      bool shoots_souls = false);

// Le rattrapage par espèce du coup d'une COMPÉTENCE : le client n'en garde
// que l'Archer Squelette et sa variante, à huit pas. Rien pour un joueur, dont
// la flèche est déjà dans son image de frappe.
[[nodiscard]] float SkillHitProjectileDelayMs(const ActorLook& look);

// LE VOL D'UNE FLÈCHE D'ARC : huit pas de vingt-quatre millisecondes, et c'est aussi de cela que la
// blessure de la cible est retardée.
inline constexpr float kArrowFlightMs = 192.0F;
// LE SPRITE DE CETTE FLÈCHE, celui que le client donne à tout tireur qui n'a pas le sien — un
// joueur, quel qu'il soit —, sans dossier ni extension : « monstre\flèche d'archer squelette ».
inline constexpr std::string_view kArrowSpriteBase = "data\\sprite\\몬스터\\skel_archer_arrow";
// Combien de haut la flèche vole, au départ comme à l'arrivée : le client
// retranche dix à l'ordonnée des deux bouts, et son ordonnée descend.
inline constexpr float kArrowFlightHeight = 10.0F;
// SOUS QUELLE DISTANCE LA FLÈCHE NE RALENTIT PLUS : en deçà de quarante unités,
// le client garde cinq unités par pas et raccourcit le vol d'autant.
inline constexpr float kArrowFullFlightDistance = 40.0F;

// VRAI QUAND CET ACTEUR TIRE DES FLÈCHES en frappant : son arme est de la
// classe des arcs, celle que la liste `BowTypeList` du Lua du client nomme,
// interrogée à chaque attaque. C'est ce qui fait naître le projectile ; rien d'autre.
[[nodiscard]] bool ShootsArrows(const SpriteCatalog& catalog, const ActorLook& look);

// ── Le trait de la baguette ─────────────────────────────────────────────────
//
// ⚠ ÉCART VOULU AU CLIENT D'ORIGINE : chez lui, un bâton frappe sans rien
// tirer. Ici, un JOUEUR dont l'arme est de la famille des
// bâtons — le bâton et le bâton à deux mains, sous-types repliés sur eux —
// tire un trait à chaque attaque ordinaire, comme l'arc tire sa flèche : même
// sommeil jusqu'à l'image de frappe, même hauteur, même ligne droite, même
// raccourci sous quarante unités, mêmes images que la flèche. Mais son
// horloge va TROIS FOIS moins vite : le vol, et le défilement des images avec
// lui, durent trois fois plus, et la blessure de la cible attend d'autant.
[[nodiscard]] bool ShootsWandBolts(const SpriteCatalog& catalog, const ActorLook& look);
// Son sprite, sans extension, dans le dossier des monstres.
inline constexpr std::string_view kWandBoltSpriteBase = "data\\sprite\\몬스터\\baguette_shot";
// De combien son horloge est divisée par rapport à celle de la flèche.
inline constexpr std::int32_t kWandBoltSlowdown = 3;
// Son vol plein, et ce dont la blessure de la cible est retardée.
inline constexpr float kWandBoltFlightMs = kArrowFlightMs * static_cast<float>(kWandBoltSlowdown);
// CE QUE SON IMAGE TOURNE EN PLUS DE L'ANGLE D'ÉCRAN D'UNE FLÈCHE, en degrés :
// son `.act` n'est pas dessiné sur l'axe de la flèche.
inline constexpr std::int32_t kWandBoltTurnDegrees = 270;

// LES MÉTIERS DORAM — l'invocateur et les siens : les seuls dont un coup ordinaire tire une âme.
[[nodiscard]] bool IsDoramJob(std::uint32_t job);

// VRAI POUR UN HOMONCULE : les seize premiers et les cinq mutants, hors de la
// plage des mercenaires humains qui les sépare.
[[nodiscard]] bool IsHomunculusJob(std::uint32_t job);

// VRAI QUAND CETTE CLASSE EST UN MÉTIER JOUEUR, donc un corps que l'on COMPOSE
// — tête, coiffes, armes — plutôt qu'un sprite unique.
//
// ⚠ UN PNJ PEUT EN PORTER UN. Le serveur annonce alors un PNJ ordinaire dont
// la classe est un métier : le lire comme une classe de PNJ ne trouve aucun
// nom, et dessine un Poring à la place.
[[nodiscard]] bool IsPlayerClass(std::uint32_t job);

// L'ÂME QU'UN DORAM TIRE, sans dossier ni extension : le sprite que le client
// donne aux métiers 4217 à 4221, 4308 et 4315.
inline constexpr std::string_view kSoulAttackSpriteBase = "data\\sprite\\몬스터\\su_soulattack";

// LE PROJECTILE QUE CET ACTEUR TIRE EN FRAPPANT, sans dossier ni extension —
// ou VIDE quand il n'en tire pas. Il vole comme la flèche : il dort le temps
// du geste, puis huit pas jusqu'à la cible.
//
// Un joueur tire par son ARME — la flèche générique, voir `ShootsArrows`, ou
// le trait de la baguette, voir `ShootsWandBolts` — ou par son ÂME : un Doram
// sous `EFST_SOULATTACK` tire `su_soulattack` à chaque coup, et `shoots_souls`
// dit si l'état est posé. Le client teste l'arme puis l'âme, l'une après
// l'autre.
//
// Une créature tire par son ESPÈCE : l'aiguillage du client sur l'identifiant
// de monstre mène à DEUX sortes de projectile qui volent pareil — la flèche de
// l'archer, et l'effet 2404, la balle de monstre habillée selon l'espèce. Même
// sommeil jusqu'à l'image de frappe, même vol de huit pas des pieds du tireur
// aux pieds de la cible, dix unités au-dessus et en ligne droite, même
// raccourci sous quarante unités, même face du vol. Ce qui les sépare —
// l'avance des images, la troncature de l'angle — est dit par
// `ProjectileImageRule`.
//
// ⚠ LA TROISIÈME CLASSE NE VOLE PAS : voir `StrikeSpriteOf`. Ses espèces
// rendent VIDE ici.
[[nodiscard]] std::string_view ArrowSpriteOf(const SpriteCatalog& catalog, const ActorLook& look,
                                             bool shoots_souls);

// COMMENT UN PROJECTILE FAIT DÉFILER SES IMAGES EN VOL, ET COMMENT IL TOURNE.
// Les deux classes de projectile d'acteur du client volent pareil, mais chacune
// dessine à sa façon ce qu'elle porte.
enum class ProjectileImageRule : std::uint8_t {
  // La flèche d'un arc, et les munitions que sa table habille : la première
  // image tenue huit mises à jour, puis une image par mise à jour, figée sur la
  // dernière ; l'angle d'écran tronqué au degré.
  kArrow,
  // La munition en sprite d'un monstre — l'effet 2404 — : une image par mise à
  // jour dès la première, en boucle ; l'angle d'écran en degrés réels.
  kSpriteBullet,
};

// Combien de mises à jour la flèche tient sa première image.
inline constexpr std::int32_t kArrowFirstImageHoldTicks = 8;

// La règle du projectile de cet acteur : celle de la munition en sprite pour
// les espèces que l'aiguillage du client envoie à cette classe, celle de la
// flèche pour tout autre tireur — un joueur, ou une espèce à flèche propre.
[[nodiscard]] ProjectileImageRule ProjectileImageRuleOf(const ActorLook& look);

// COMMENT LE PROJECTILE D'UN ACTEUR VOLE ET SE DESSINE, au-delà de son trajet.
struct ProjectileFlight {
  ProjectileImageRule image_rule = ProjectileImageRule::kArrow;
  // De combien son horloge est divisée : le vol ET la tenue de chaque image
  // durent autant de fois plus. Un pour tout projectile du client.
  std::int32_t clock_slowdown = 1;
  // Ce que son image tourne en plus de la face de son vol, en degrés d'écran,
  // sur [0, 360).
  std::int32_t turn_degrees = 0;
  // LA LUEUR ÉLÉMENTAIRE qui l'accompagne, en rouge, vert, bleu, alpha : la
  // même image, un peu plus grande, ajoutée au décor sur le même vol. Rien :
  // aucune. Voir `ro/render/element_glow.h`.
  std::optional<std::array<std::uint8_t, 4>> glow_tint;
  // LA BOULE D'ÉNERGIE qui remplace le sprite, en rouge, vert, bleu : le
  // projectile se dessine alors en boule de cette couleur, sans son image ni
  // sa lueur. Rien : le sprite. Voir `ro/render/wand_orb.h`.
  std::optional<std::array<std::uint8_t, 3>> wand_orb_rgb;
};

// Le vol du projectile que cet acteur tire en frappant : celui du trait pour
// qui tient une baguette, la règle de `ProjectileImageRuleOf` à l'horloge du
// client sinon.
[[nodiscard]] ProjectileFlight ProjectileFlightOf(const SpriteCatalog& catalog,
                                                  const ActorLook& look);

// La vie à donner à ce vol pour qu'il dure `flight_ms` en tout : son horloge
// divisée multiplie la vie, qui se divise donc d'avance. Un tic au moins.
[[nodiscard]] std::int32_t FlightLifeTicksOf(std::uint32_t flight_ms,
                                             const ProjectileFlight& flight);

// L'IMPACT DE CES COMPÉTENCES LÈVE SUR LEUR LANCEUR UN DRAPEAU que le PROCHAIN
// tir de flèche dépense sans partir : elles dessinent leurs propres traits.
// Triangle Shot et deux tirs de l'Abyss Chaser en dur, trois autres par leur
// action enregistrée. Le drapeau survit à un coup qui ne tire rien.
[[nodiscard]] bool ImpactSuppressesNextArrow(std::uint16_t skill_id);

// LE COUP QUI S'ABAT SUR LA CIBLE : un sprite d'acteur joué UNE fois à ses
// pieds, à l'instant du geste et sans vol — la morsure de la Mandragore, la
// tête de l'Hydre. Le client le pose sur la cible avec un retard NUL, et il
// meurt au bout de son action zéro, à la cadence que le `.act` déclare — sauf
// l'Hydre, forcée à deux tics par image.
struct CreatureStrikeSprite {
  std::string_view sprite_base;
  // La cadence FORCÉE, en tics de vingt-quatre millisecondes par image ; zéro
  // pour celle du fichier.
  float frame_period_units = 0.0F;
};

// Le coup de cette espèce, ou rien : les trente et une espèces que l'aiguillage
// du client mène à ce coup.
[[nodiscard]] std::optional<CreatureStrikeSprite> StrikeSpriteOf(const ActorLook& look);

// Les palettes de remplacement. Vides pour zéro, qui veut dire « celle du
// .spr » : le client n'en charge alors aucune.
[[nodiscard]] std::string BodyPalettePath(const ActorLook& look);
[[nodiscard]] std::string HairPalettePath(const ActorLook& look);

// Toutes les pièces d'un acteur, dans l'ordre des DÉPENDANCES d'ancrage : le
// corps, puis la tête, puis les coiffes qui s'y accrochent, puis ce que les
// mains tiennent, puis la cape. Vide quand l'acteur n'a pas de sprite.
// UN MERCENAIRE HUMAIN, que le client habille comme un joueur — tête, arme,
// coiffes — à partir de sa seule classe.
//
// 🔴 ET QU'IL FIGE AU REPOS : dans l'attente, corps, tête et coiffes se lisent
// sur leur image zéro, jamais déroulée. Les images de repos d'une tête sont les
// orientations du regard ; les dérouler la fait tourner sans fin.
[[nodiscard]] bool IsHumanMercenaryClass(std::uint32_t job);

[[nodiscard]] std::vector<ActorPieceFiles> ActorFiles(const SpriteCatalog& catalog,
                                                      const ActorLook& look);

}  // namespace ro::render
