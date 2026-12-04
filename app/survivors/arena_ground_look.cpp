#include "survivors/arena_ground_look.h"

#include <array>

#include "ro/core/i18n.h"

namespace moonclient {
namespace {

// ── LA PRAIRIE DE MIDGARD ───────────────────────────────────────────────────
// Un catalogue : chaque entrée est courte et se lit seule. Les places des
// modèles se mesurent sur les emprises de `survivors_rules_terrain.cpp`, le
// nord en haut : le solide de chaque modèle, sous tous ses angles, tombe dans
// l'emprise de sa pièce (`roc-cli survivors emprises`, essai
// `arena_piece_solids_test`). Un arbre se pose au milieu du carré de 2 × 2
// cases que bloque son tronc.

// Le tronc de `나무02` est au sud-est de son pivot.
constexpr std::array<GroundModelChoice, 2> kTrees{{
    {.model = "나무잡초꽃\\나무01.rsm", .scale = 1.0F, .weight = 5, .shade_cells = 3.0F},
    {.model = "나무잡초꽃\\나무02.rsm",
     .scale = 0.9F,
     .weight = 1,
     .shade_cells = 3.0F,
     .centre_east_cells = 0.16F,
     .centre_north_cells = -0.39F},
}};
// Un rocher : la pierre ronde de `바위01`, seule ; la pierre penchée de
// `바위02` ne se pose pas sur la prairie.
constexpr std::array<GroundModelChoice, 1> kRocks{{
    {.model = "나무잡초꽃\\바위01.rsm", .scale = 0.6F, .weight = 1, .shade_cells = 1.2F},
}};
constexpr std::array<GroundModelChoice, 2> kBushes{{
    {.model = "나무잡초꽃\\덤불01.rsm", .scale = 0.25F, .weight = 1, .shade_cells = 1.0F},
    {.model = "나무잡초꽃\\덤불02.rsm", .scale = 0.25F, .weight = 1, .shade_cells = 1.0F},
}};
constexpr std::array<GroundModelChoice, 1> kWindmill{{
    {.model = "외부소품\\풍차.rsm",
     .scale = 0.4F,
     .weight = 1,
     .shade_cells = 4.0F,
     .centre_east_cells = -0.08F,
     .centre_north_cells = 0.41F},
}};
// Le fond du puits est à 5 unités sous le pied de sa margelle.
constexpr std::array<GroundModelChoice, 1> kWell{{
    {.model = "외부소품\\우물.rsm",
     .scale = 1.0F,
     .weight = 1,
     .shade_cells = 2.0F,
     .sink_units = 5.0F},
}};
// Le pan de mur, jusqu'à la tête du héros, tient dans son carré de 3 × 3.
constexpr std::array<GroundModelChoice, 1> kRuinedWall{{
    {.model = "외부소품\\유적02.rsm", .scale = 0.97F, .weight = 1, .shade_cells = 2.0F},
}};
constexpr std::array<GroundModelChoice, 2> kRuinedPillars{{
    {.model = "외부소품\\유적기둥01.rsm", .scale = 1.0F, .weight = 2, .shade_cells = 0.8F},
    {.model = "외부소품\\유적기둥03.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 0.8F},
}};

// Un arbre : 2 × 2 cases ; un rocher : 4 × 4.
constexpr std::array<PieceModelSlot, 1> kTreeSlots{
    {{.east_cells = 1.0F, .north_cells = 1.0F, .models = kTrees}}};
constexpr std::array<PieceModelSlot, 1> kRockSlots{
    {{.east_cells = 2.0F, .north_cells = 2.0F, .models = kRocks}}};
// Le bosquet en L : un arbre sur chacun de ses trois carrés de 2 × 2.
constexpr std::array<PieceModelSlot, 3> kGroveSlots{{
    {.east_cells = 1.0F, .north_cells = 3.0F, .models = kTrees},
    {.east_cells = 1.0F, .north_cells = 1.0F, .models = kTrees},
    {.east_cells = 3.0F, .north_cells = 1.0F, .models = kTrees},
}};
// Le fourré de 4 × 3 : deux buissons serrés, franchissables.
constexpr std::array<PieceModelSlot, 2> kThicketSlots{{
    {.east_cells = 1.5F, .north_cells = 1.5F, .models = kBushes},
    {.east_cells = 2.5F, .north_cells = 1.5F, .models = kBushes},
}};
// Les repères suivent le quart de tour de leur pièce, au milieu de leur
// emprise : le pied de la tour du moulin, de 8 × 7, la margelle du puits, de
// 5 × 5.
constexpr std::array<PieceModelSlot, 1> kWindmillSlots{
    {{.east_cells = 4.0F, .north_cells = 3.5F, .models = kWindmill, .any_yaw = false}}};
constexpr std::array<PieceModelSlot, 1> kWellSlots{
    {{.east_cells = 2.5F, .north_cells = 2.5F, .models = kWell, .any_yaw = false}}};
// Les ruines de 8 × 5 : un pan de mur à chaque coin du nord, un pilier au
// milieu d'une case sur chaque aile.
constexpr std::array<PieceModelSlot, 6> kRuinsSlots{{
    {.east_cells = 1.5F, .north_cells = 3.5F, .models = kRuinedWall, .any_yaw = false},
    {.east_cells = 6.5F, .north_cells = 3.5F, .models = kRuinedWall, .any_yaw = false},
    {.east_cells = 0.5F, .north_cells = 1.5F, .models = kRuinedPillars},
    {.east_cells = 7.5F, .north_cells = 1.5F, .models = kRuinedPillars},
    {.east_cells = 1.5F, .north_cells = 0.5F, .models = kRuinedPillars},
    {.east_cells = 6.5F, .north_cells = 0.5F, .models = kRuinedPillars},
}};

constexpr std::array<PieceLook, 7> kPlainsPieces{{
    {.key = "rock", .slots = kRockSlots},
    {.key = "tree", .slots = kTreeSlots},
    {.key = "grove", .slots = kGroveSlots},
    {.key = "thicket", .slots = kThicketSlots},
    {.key = "windmill", .slots = kWindmillSlots},
    {.key = "well", .slots = kWellSlots},
    {.key = "ruins", .slots = kRuinsSlots},
}};

// L'herbe des champs de Prontera : `prt_초원01` se raccorde à elle-même ;
// `prt_초원04` est une tache de terre ronde bordée d'herbe, qui tourne sans
// couture. Les pierriers, les falaises et la tache carrée de `prt_초원05` sont
// des bords dessinés pour leurs voisines, ou trahissent la grille, et ne se
// posent pas seuls.
//
// Les chemins prennent les carreaux des chemins des champs : la terre de
// `prt_흙02` ; la bande de terre de `prt_초원02`, à cheval sur ses colonnes
// ouest et est : la colonne 0, terre à l'ouest et herbe à l'est, et la
// colonne 3, l'inverse, lisière au milieu ; le cube (1, 2) de `prt_초원03`,
// terre au seul coin nord-ouest ; le cube (1, 1) de `prt_초원04`, herbe au
// seul coin sud-ouest, lisière en biais.
constexpr std::array<GroundTextureLook, 7> kPlainsTextures{{
    {.texture = "필드바닥\\prt_초원01.bmp"},
    {.texture = "필드바닥\\prt_초원04.bmp", .role = GroundTextureRole::kPatch},
    {.texture = "필드바닥\\prt_초원04.bmp", .role = GroundTextureRole::kScatter},
    {.texture = "필드바닥\\prt_흙02.bmp", .role = GroundTextureRole::kPathFull},
    {.texture = "필드바닥\\prt_초원02.bmp",
     .role = GroundTextureRole::kPathEdge,
     .east_quarter_u = 3},
    {.texture = "필드바닥\\prt_초원03.bmp",
     .role = GroundTextureRole::kPathOuter,
     .quarter_u = 1,
     .quarter_v = 2},
    {.texture = "필드바닥\\prt_초원04.bmp",
     .role = GroundTextureRole::kPathInner,
     .quarter_u = 1,
     .quarter_v = 1},
}};

// LES CHAMPIGNONS se posent à 0,65 de leur taille : entier, le plus
// voyant, l'orange, est presque aussi large que le héros (les trois modèles ont
// la même forme).
constexpr float kMushroomScale = 0.65F;

// Le long des chemins : des touffes, des buissons bas, un champignon sur huit.
constexpr std::array<SeedLook, 3> kPlainsVergeSeeds{{
    {.model = "나무잡초꽃\\덤불06.rsm", .scale = 0.8F, .weight = 4},
    {.model = "나무잡초꽃\\덤불05.rsm", .scale = 0.6F, .weight = 3},
    {.model = "나무잡초꽃\\버섯03.rsm", .scale = kMushroomScale, .weight = 1},
}};

// Un champignon sur quatre ; souches et touffes font le reste.
constexpr std::array<SeedLook, 6> kPlainsSeeds{{
    {.model = "나무잡초꽃\\버섯01.rsm", .scale = kMushroomScale, .weight = 1},
    {.model = "나무잡초꽃\\버섯02.rsm", .scale = kMushroomScale, .weight = 1},
    {.model = "나무잡초꽃\\버섯03.rsm", .scale = kMushroomScale, .weight = 1},
    {.model = "나무잡초꽃\\나무조각01.rsm", .weight = 2},
    {.model = "나무잡초꽃\\나무조각02.rsm", .weight = 3},
    {.model = "나무잡초꽃\\덤불06.rsm", .scale = 0.8F, .weight = 4},
}};

// ── LE DÉSERT DE MORROC ─────────────────────────────────────────────────────
// Les modèles des champs de Sograt (moc_fild01) : palmiers, cactus,
// ossements, piliers et pans de ruines du désert. Les emprises sont celles de
// `survivors_rules_terrain.cpp` ; un palmier se pose au milieu du carré de
// 2 × 2 cases que bloque son tronc, comme un arbre de la prairie.
constexpr std::array<GroundModelChoice, 2> kPalms{{
    {.model = "나무잡초꽃\\야자수01.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 3.0F},
    {.model = "나무잡초꽃\\야자수02.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 3.0F},
}};
constexpr std::array<GroundModelChoice, 3> kCacti{{
    {.model = "나무잡초꽃\\선인장01.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 0.8F},
    {.model = "나무잡초꽃\\선인장02.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 0.8F},
    {.model = "나무잡초꽃\\선인장03.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 0.8F},
}};
constexpr std::array<GroundModelChoice, 1> kBonesModel{{
    {.model = "외부소품\\뼈다구04.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 1.0F},
}};
constexpr std::array<GroundModelChoice, 2> kDesertPillars{{
    {.model = "외부소품\\사막유적기둥01.rsm", .scale = 0.6F, .weight = 2, .shade_cells = 0.8F},
    {.model = "외부소품\\사막유적기둥03.rsm", .scale = 0.6F, .weight = 1, .shade_cells = 0.8F},
}};
constexpr std::array<GroundModelChoice, 1> kFallenRuinModel{{
    {.model = "외부소품\\사막유적기둥04.rsm", .scale = 0.6F, .weight = 1, .shade_cells = 0.8F},
}};
constexpr std::array<GroundModelChoice, 1> kDesertWall{{
    {.model = "외부소품\\사막유적02.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 2.0F},
}};

constexpr std::array<PieceModelSlot, 1> kPalmSlots{
    {{.east_cells = 1.0F, .north_cells = 1.0F, .models = kPalms}}};
// Le bouquet en L : un palmier sur chacun de ses trois carrés de 2 × 2.
constexpr std::array<PieceModelSlot, 3> kPalmGroveSlots{{
    {.east_cells = 1.0F, .north_cells = 3.0F, .models = kPalms},
    {.east_cells = 1.0F, .north_cells = 1.0F, .models = kPalms},
    {.east_cells = 3.0F, .north_cells = 1.0F, .models = kPalms},
}};
constexpr std::array<PieceModelSlot, 1> kCactusSlots{
    {{.east_cells = 2.5F, .north_cells = 2.5F, .models = kCacti}}};
constexpr std::array<PieceModelSlot, 1> kBonesSlots{
    {{.east_cells = 1.5F, .north_cells = 1.5F, .models = kBonesModel}}};
constexpr std::array<PieceModelSlot, 1> kRuinPillarSlots{
    {{.east_cells = 0.5F, .north_cells = 0.5F, .models = kDesertPillars}}};
constexpr std::array<PieceModelSlot, 1> kFallenRuinSlots{
    {{.east_cells = 3.0F, .north_cells = 3.0F, .models = kFallenRuinModel}}};
// Le repère : un pan des ruines du désert, au milieu de son carré de 4 × 4.
constexpr std::array<PieceModelSlot, 1> kDesertRuinsSlots{
    {{.east_cells = 2.0F, .north_cells = 2.0F, .models = kDesertWall, .any_yaw = false}}};

constexpr std::array<PieceLook, 7> kDesertPieces{{
    {.key = "palm", .slots = kPalmSlots},
    {.key = "palm_grove", .slots = kPalmGroveSlots},
    {.key = "cactus", .slots = kCactusSlots},
    {.key = "bones", .slots = kBonesSlots},
    {.key = "ruin_pillar", .slots = kRuinPillarSlots},
    {.key = "fallen_ruin", .slots = kFallenRuinSlots},
    {.key = "desert_ruins", .slots = kDesertRuinsSlots},
}};

// Le sable plein de Sograt, `moc_맨땅08`, le seul de la série qui se raccorde à
// lui-même : les autres sont des bords de rocher ou de sable clair, dessinés
// pour leurs voisins, et quadrillent le sol posés seuls ; la tache claire de
// `moc_맨땅06` y paraît en carré, son sable n'ayant pas la teinte de `08`.
// Éparses, un rocher et les deux fossiles, tous trois sur le même sable. Le
// désert n'a ni taches sous ses pièces ni chemins : leurs carreaux sont le
// sable lui-même.
constexpr std::array<GroundTextureLook, 7> kDesertTextures{{
    {.texture = "필드바닥\\moc_맨땅08.bmp"},
    {.texture = "필드바닥\\moc_맨땅04.bmp", .role = GroundTextureRole::kScatter},
    {.texture = "필드바닥\\moc_화석01.bmp", .role = GroundTextureRole::kScatter, .weight = 2},
    {.texture = "필드바닥\\moc_화석02.bmp", .role = GroundTextureRole::kScatter},
    {.texture = "필드바닥\\moc_맨땅08.bmp", .role = GroundTextureRole::kPathFull},
    {.texture = "필드바닥\\moc_맨땅08.bmp", .role = GroundTextureRole::kPathEdge},
    {.texture = "필드바닥\\moc_맨땅08.bmp", .role = GroundTextureRole::kPathOuter},
}};

// Le semis : de petits cactus et quelques os épars.
constexpr float kSmallCactusScale = 0.5F;
constexpr std::array<SeedLook, 2> kDesertSeeds{{
    {.model = "나무잡초꽃\\선인장03.rsm", .scale = kSmallCactusScale, .weight = 3},
    {.model = "외부소품\\뼈다구04.rsm", .scale = kSmallCactusScale, .weight = 1},
}};

// ── LES NEIGES DE LUTIE ─────────────────────────────────────────────────────
// Les modèles du champ de Lutie (xmas_fild01) : sapins, bonshommes de neige,
// clôtures, cadeaux et traîneau. Les emprises sont celles de
// `survivors_rules_terrain.cpp` ; un sapin se pose au milieu du carré de 2 × 2
// cases que bloque son tronc. Il se pose au double de sa taille : plus petit,
// ses branches basses descendent sous la tête du héros et murent 5 × 5 cases.
constexpr std::array<GroundModelChoice, 2> kFirs{{
    {.model = "크리스마스마을\\xmas_나무1.rsm", .scale = 2.0F, .weight = 2, .shade_cells = 3.0F},
    {.model = "크리스마스마을\\xmas_나무2.rsm", .scale = 2.0F, .weight = 3, .shade_cells = 3.0F},
}};
// Les bonshommes de neige suivent le quart de tour de leur pièce : de face,
// ils tiennent dans leur carré de 2 × 2.
constexpr std::array<GroundModelChoice, 2> kSnowmen{{
    {.model = "크리스마스마을\\xmas_눈사람2.rsm", .scale = 0.75F, .weight = 1, .shade_cells = 1.2F},
    {.model = "크리스마스마을\\xmas_눈사람4.rsm", .scale = 0.6F, .weight = 1, .shade_cells = 1.2F},
}};
constexpr std::array<GroundModelChoice, 1> kFenceModel{{
    {.model = "크리스마스마을\\xmas_울타리.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 1.0F},
}};
constexpr std::array<GroundModelChoice, 2> kGiftModels{{
    {.model = "크리스마스마을\\xmas_상자1.rsm", .scale = 0.6F, .weight = 2, .shade_cells = 0.6F},
    {.model = "크리스마스마을\\xmas_상자2.rsm", .scale = 0.6F, .weight = 1, .shade_cells = 0.6F},
}};
// Les paquets au pied du sapin du repère, en retrait du bord de son emprise.
constexpr std::array<GroundModelChoice, 1> kGreatGift{{
    {.model = "크리스마스마을\\xmas_상자1.rsm", .scale = 0.9F, .weight = 1, .shade_cells = 0.8F},
}};
constexpr std::array<GroundModelChoice, 1> kSleighModel{{
    {.model = "크리스마스마을\\xmas_썰매1.rsm", .scale = 0.66F, .weight = 1, .shade_cells = 1.2F},
}};
// Le sapin du repère, que ses paquets distinguent.
constexpr std::array<GroundModelChoice, 1> kGreatFir{{
    {.model = "크리스마스마을\\xmas_나무1.rsm", .scale = 2.0F, .weight = 1, .shade_cells = 4.0F},
}};

constexpr std::array<PieceModelSlot, 1> kFirSlots{
    {{.east_cells = 1.0F, .north_cells = 1.0F, .models = kFirs}}};
constexpr std::array<PieceModelSlot, 3> kFirGroveSlots{{
    {.east_cells = 1.0F, .north_cells = 3.0F, .models = kFirs},
    {.east_cells = 1.0F, .north_cells = 1.0F, .models = kFirs},
    {.east_cells = 3.0F, .north_cells = 1.0F, .models = kFirs},
}};
constexpr std::array<PieceModelSlot, 1> kSnowmanSlots{
    {{.east_cells = 1.0F, .north_cells = 1.0F, .models = kSnowmen, .any_yaw = false}}};
// La clôture suit le quart de tour de sa pièce, couchée le long de sa ligne.
constexpr std::array<PieceModelSlot, 1> kFenceSlots{
    {{.east_cells = 3.0F, .north_cells = 0.5F, .models = kFenceModel, .any_yaw = false}}};
// Les cadeaux de 3 × 3 : trois paquets épars, franchissables.
constexpr std::array<PieceModelSlot, 3> kGiftSlots{{
    {.east_cells = 0.8F, .north_cells = 0.8F, .models = kGiftModels},
    {.east_cells = 2.2F, .north_cells = 1.2F, .models = kGiftModels},
    {.east_cells = 1.3F, .north_cells = 2.3F, .models = kGiftModels},
}};
constexpr std::array<PieceModelSlot, 1> kSleighSlots{
    {{.east_cells = 1.0F, .north_cells = 1.0F, .models = kSleighModel, .any_yaw = false}}};
// Le repère de 4 × 4 : le grand sapin au milieu, un paquet à chaque coin.
constexpr std::array<PieceModelSlot, 5> kXmasTreeSlots{{
    {.east_cells = 2.0F, .north_cells = 2.0F, .models = kGreatFir},
    {.east_cells = 0.8F, .north_cells = 0.8F, .models = kGreatGift, .any_yaw = false},
    {.east_cells = 3.2F, .north_cells = 0.8F, .models = kGreatGift, .any_yaw = false},
    {.east_cells = 0.8F, .north_cells = 3.2F, .models = kGreatGift, .any_yaw = false},
    {.east_cells = 3.2F, .north_cells = 3.2F, .models = kGreatGift, .any_yaw = false},
}};

constexpr std::array<PieceLook, 7> kSnowPieces{{
    {.key = "fir", .slots = kFirSlots},
    {.key = "fir_grove", .slots = kFirGroveSlots},
    {.key = "snowman", .slots = kSnowmanSlots},
    {.key = "fence", .slots = kFenceSlots},
    {.key = "gifts", .slots = kGiftSlots},
    {.key = "sleigh", .slots = kSleighSlots},
    {.key = "xmas_tree", .slots = kXmasTreeSlots},
}};

// La neige pleine `xmas_눈바닥01` se raccorde à elle-même. `05`, une tache de
// neige tassée au milieu de son carreau, se pose sous les pièces ; `02`, des
// traces légères, et `06`, des touffes d'herbe sous la neige, s'éparpillent.
// `03` est une bande et `04` un bord en biais : posés seuls, ils
// quadrilleraient le sol. Les chemins sont la neige pleine, comme le sable du
// désert.
constexpr std::array<GroundTextureLook, 8> kSnowTextures{{
    {.texture = "필드바닥\\xmas_눈바닥01.bmp"},
    {.texture = "필드바닥\\xmas_눈바닥05.bmp", .role = GroundTextureRole::kPatch},
    {.texture = "필드바닥\\xmas_눈바닥02.bmp", .role = GroundTextureRole::kScatter, .weight = 2},
    {.texture = "필드바닥\\xmas_눈바닥06.bmp", .role = GroundTextureRole::kScatter},
    {.texture = "필드바닥\\xmas_눈바닥01.bmp", .role = GroundTextureRole::kPathFull},
    {.texture = "필드바닥\\xmas_눈바닥01.bmp", .role = GroundTextureRole::kPathEdge},
    {.texture = "필드바닥\\xmas_눈바닥01.bmp", .role = GroundTextureRole::kPathOuter},
    {.texture = "필드바닥\\xmas_눈바닥01.bmp", .role = GroundTextureRole::kPathInner},
}};

// Le semis : l'herbe sous la neige, et quelques boules de Noël tombées. Une
// boule mesure près de quatre cases à l'échelle 1 : c'est une décoration de
// sapin, que les cartes de Lutie posent entre 0,04 et 0,24. Tombée au sol,
// elle garde la taille d'une boule du grand sapin, sous la case.
constexpr std::array<SeedLook, 3> kSnowSeeds{{
    {.model = "크리스마스마을\\xmas_풀.rsm", .scale = 0.6F, .weight = 6},
    {.model = "크리스마스마을\\xmas_구슬2.rsm", .scale = 0.2F, .weight = 1},
    {.model = "크리스마스마을\\xmas_구슬3.rsm", .scale = 0.24F, .weight = 1},
}};

// ── LE LABORATOIRE DE LIGHTHALZEN ───────────────────────────────────────────
// Les modèles des quatre étages du labo (lhz_dun01..04). Les emprises sont
// celles de `survivors_rules_terrain.cpp`, et chaque modèle suit le quart de
// tour de sa pièce : de biais, les caisses, la barricade et le tuyau
// sortiraient de leur emprise.
constexpr std::array<GroundModelChoice, 1> kTankModel{{
    {.model = "유노추가\\유노_몬실험관1.rsm",
     .scale = 1.0F,
     .weight = 1,
     .shade_cells = 2.0F,
     .centre_north_cells = 0.34F},
}};
// LA CLOCHE DE VERRE d'une cuve, comme les cartes du labo la posent : à sa
// taille, au milieu du solide de la machine, son pied cinq unités au-dessus du
// sien. Seule, sans sa machine, elle ne se pose pas.
constexpr std::array<GroundModelChoice, 1> kVatGlassModel{{
    {.model = "유노추가\\유노_실험관유리2.rsm",
     .scale = 1.0F,
     .weight = 1,
     .shade_cells = 0.0F,
     .sink_units = -5.0F},
}};
// Une caisse mesure 3,5 cases de côté à sa taille : à 0,55, elle tient dans
// son carré de 2 × 2.
constexpr std::array<GroundModelChoice, 2> kCrateModels{{
    {.model = "아인브로크\\박스02.rsm", .scale = 0.55F, .weight = 1, .shade_cells = 1.0F},
    {.model = "아인브로크\\박스04.rsm", .scale = 0.55F, .weight = 1, .shade_cells = 1.0F},
}};
constexpr std::array<GroundModelChoice, 3> kBrokenTubeModels{{
    {.model = "리히타르젠\\깨진시험관07.rsm", .scale = 0.8F, .weight = 1, .shade_cells = 1.5F},
    {.model = "리히타르젠\\깨진시험관02.rsm", .scale = 0.8F, .weight = 1, .shade_cells = 1.5F},
    {.model = "리히타르젠\\깨진시험관01.rsm", .scale = 0.8F, .weight = 1, .shade_cells = 1.5F},
}};
constexpr std::array<GroundModelChoice, 1> kPipeModel{{
    {.model = "리히타르젠\\파이프B02.rsm", .scale = 0.75F, .weight = 1, .shade_cells = 0.6F},
}};
constexpr std::array<GroundModelChoice, 1> kBarricadeModel{{
    {.model = "아인브로크\\바리케이트.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 1.0F},
}};
constexpr std::array<GroundModelChoice, 2> kBeakerModels{{
    {.model = "흑마법사방\\비이커1.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 0.3F},
    {.model = "흑마법사방\\비이커2.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 0.3F},
}};
constexpr std::array<GroundModelChoice, 1> kPumpModel{{
    {.model = "내부소품\\도구점펌프01.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 3.0F},
}};

// La cuve de 4 × 4 : la machine, et sa cloche de verre sur le même milieu.
// Une cuve rompue perd sa cloche ; la machine reste debout.
constexpr std::array<PieceModelSlot, 2> kTankSlots{{
    {.east_cells = 2.0F, .north_cells = 2.0F, .models = kTankModel, .any_yaw = false},
    {.east_cells = 2.0F,
     .north_cells = 2.0F,
     .models = kVatGlassModel,
     .any_yaw = false,
     .hides_when_burst = true},
}};
// Les caisses en L : une sur chacun de ses trois carrés de 2 × 2.
constexpr std::array<PieceModelSlot, 3> kCrateSlots{{
    {.east_cells = 1.0F, .north_cells = 3.0F, .models = kCrateModels, .any_yaw = false},
    {.east_cells = 1.0F, .north_cells = 1.0F, .models = kCrateModels, .any_yaw = false},
    {.east_cells = 3.0F, .north_cells = 1.0F, .models = kCrateModels, .any_yaw = false},
}};
constexpr std::array<PieceModelSlot, 1> kBrokenTubeSlots{
    {{.east_cells = 2.0F, .north_cells = 2.0F, .models = kBrokenTubeModels}}};
constexpr std::array<PieceModelSlot, 1> kPipeSlots{
    {{.east_cells = 1.5F, .north_cells = 0.5F, .models = kPipeModel, .any_yaw = false}}};
constexpr std::array<PieceModelSlot, 1> kBarricadeSlots{
    {{.east_cells = 1.5F, .north_cells = 1.0F, .models = kBarricadeModel, .any_yaw = false}}};
// Les béchers de 3 × 3 : trois flacons épars, franchissables.
constexpr std::array<PieceModelSlot, 3> kBeakerSlots{{
    {.east_cells = 0.8F, .north_cells = 0.8F, .models = kBeakerModels},
    {.east_cells = 2.2F, .north_cells = 1.2F, .models = kBeakerModels},
    {.east_cells = 1.3F, .north_cells = 2.3F, .models = kBeakerModels},
}};
// La pompe, le repère, au milieu de son socle de 5 × 6.
constexpr std::array<PieceModelSlot, 1> kPumpSlots{
    {{.east_cells = 2.5F, .north_cells = 3.0F, .models = kPumpModel, .any_yaw = false}}};

constexpr std::array<PieceLook, 7> kLabPieces{{
    {.key = "tank", .slots = kTankSlots},
    {.key = "crates", .slots = kCrateSlots},
    {.key = "broken_tube", .slots = kBrokenTubeSlots},
    {.key = "pipe", .slots = kPipeSlots},
    {.key = "barricade", .slots = kBarricadeSlots},
    {.key = "beakers", .slots = kBeakerSlots},
    {.key = "pump", .slots = kPumpSlots},
}};

// Les dalles grises `dun-Lin011` se raccordent à elles-mêmes ; les dalles
// brisées et moussues `lhz_dun_b02` se posent sous les pièces, l'acide
// `lhz_dun_b01` et les dalles claires `dun-Lin019` s'éparpillent. Les portes et
// les couloirs sont de tôle rivetée, `dun-Lin012`, à bord franc. Les murs
// montrent la pierre aux étagères de `dun-Lin003`, et leur dessus le noir des
// cartes du labo.
constexpr std::array<GroundTextureLook, 7> kLabTextures{{
    {.texture = "필드바닥\\dun-Lin011.bmp"},
    {.texture = "lighthalzen\\lhz_dun_b02.bmp", .role = GroundTextureRole::kPatch},
    {.texture = "lighthalzen\\lhz_dun_b01.bmp", .role = GroundTextureRole::kScatter},
    {.texture = "필드바닥\\dun-Lin019.bmp", .role = GroundTextureRole::kScatter, .weight = 2},
    {.texture = "필드바닥\\dun-Lin012.bmp", .role = GroundTextureRole::kPathFull},
    {.texture = "필드바닥\\dun-Lin003.bmp", .role = GroundTextureRole::kWall},
    {.texture = "BLACK.BMP", .role = GroundTextureRole::kWallTop},
}};

// Le semis : des béchers, des feuillets, un os.
constexpr std::array<SeedLook, 3> kLabSeeds{{
    {.model = "흑마법사방\\비이커1.rsm", .scale = 0.8F, .weight = 3},
    {.model = "외부소품\\해골_팔.rsm", .scale = 0.8F, .weight = 1},
    {.model = "흑마법사방\\마법방_책종이1.rsm", .scale = 1.0F, .weight = 2, .lift_units = 0.5F},
}};

// ── LE DONJON DE MAGMA ──────────────────────────────────────────────────────
// Les modèles de Nogg Road (mag_dun01..03), de Comodo et du volcan de Thor. Les
// emprises sont celles de `survivors_rules_terrain.cpp` ; les mares n'ont pas
// de modèle : leur lave est la nappe de la carte (`arena_ground_lava.h`).
constexpr std::array<GroundModelChoice, 1> kLavaColumnModel{{
    {.model = "용암동굴\\유노_용암기둥.rsm", .scale = 1.7F, .weight = 1, .shade_cells = 2.0F},
}};
constexpr std::array<GroundModelChoice, 1> kSmallColumnModel{{
    {.model = "용암동굴\\유노_용암기둥2.rsm", .scale = 1.2F, .weight = 1, .shade_cells = 1.0F},
}};
constexpr std::array<GroundModelChoice, 2> kComodoRocks{{
    {.model = "comodo\\rock_s_04.rsm", .scale = 0.78F, .weight = 2, .shade_cells = 2.0F},
    {.model = "comodo\\rock_s_05.rsm", .scale = 1.4F, .weight = 1, .shade_cells = 2.0F},
}};
constexpr std::array<GroundModelChoice, 2> kVolcanoRocks{{
    {.model = "토르화산\\용암돌01.rsm", .scale = 0.37F, .weight = 1, .shade_cells = 1.5F},
    {.model = "토르화산\\용암돌02.rsm", .scale = 0.28F, .weight = 1, .shade_cells = 1.5F},
}};
constexpr std::array<GroundModelChoice, 3> kMagmaBoneModels{{
    {.model = "외부소품\\해골_팔.rsm", .scale = 1.0F, .weight = 2, .shade_cells = 0.4F},
    {.model = "외부소품\\해골_대가리.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 0.4F},
    {.model = "외부소품\\해골_몸.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 0.6F},
}};
constexpr std::array<GroundModelChoice, 1> kCartModel{{
    {.model = "외부소품\\수레01.rsm", .scale = 1.0F, .weight = 1, .shade_cells = 1.5F},
}};
constexpr std::array<GroundModelChoice, 1> kGreatColumnModel{{
    {.model = "용암동굴\\유노_용암기둥3.rsm", .scale = 1.35F, .weight = 1, .shade_cells = 4.0F},
}};
constexpr std::array<GroundModelChoice, 1> kDragonModel{{
    {.model = "용암동굴\\유노_드래곤.rsm",
     .scale = 1.3F,
     .weight = 1,
     .shade_cells = 5.0F,
     .centre_east_cells = 0.42F},
}};

constexpr std::array<PieceModelSlot, 1> kLavaColumnSlots{
    {{.east_cells = 1.5F, .north_cells = 1.5F, .models = kLavaColumnModel}}};
constexpr std::array<PieceModelSlot, 1> kSmallColumnSlots{
    {{.east_cells = 1.0F, .north_cells = 1.0F, .models = kSmallColumnModel}}};
constexpr std::array<PieceModelSlot, 1> kComodoRockSlots{
    {{.east_cells = 2.0F, .north_cells = 2.0F, .models = kComodoRocks}}};
constexpr std::array<PieceModelSlot, 1> kVolcanoRockSlots{
    {{.east_cells = 1.5F, .north_cells = 1.5F, .models = kVolcanoRocks}}};
// Les ossements de 3 × 3 : trois os épars, franchissables.
constexpr std::array<PieceModelSlot, 3> kMagmaBonesSlots{{
    {.east_cells = 0.8F, .north_cells = 0.8F, .models = kMagmaBoneModels},
    {.east_cells = 2.2F, .north_cells = 1.2F, .models = kMagmaBoneModels},
    {.east_cells = 1.3F, .north_cells = 2.3F, .models = kMagmaBoneModels},
}};
constexpr std::array<PieceModelSlot, 1> kCartSlots{
    {{.east_cells = 1.5F, .north_cells = 2.0F, .models = kCartModel, .any_yaw = false}}};
constexpr std::array<PieceModelSlot, 1> kGreatColumnSlots{
    {{.east_cells = 2.0F, .north_cells = 2.0F, .models = kGreatColumnModel}}};
// Le dragon pétrifié suit le quart de tour de sa pièce, couché d'ouest en est
// au milieu de ses 7 × 5.
constexpr std::array<PieceModelSlot, 1> kDragonSlots{
    {{.east_cells = 3.5F, .north_cells = 2.5F, .models = kDragonModel, .any_yaw = false}}};

constexpr std::array<PieceLook, 13> kMagmaPieces{{
    {.key = "lava_column", .slots = kLavaColumnSlots},
    {.key = "small_column", .slots = kSmallColumnSlots},
    {.key = "comodo_rock", .slots = kComodoRockSlots},
    {.key = "volcano_rock", .slots = kVolcanoRockSlots},
    {.key = "magma_bones", .slots = kMagmaBonesSlots},
    {.key = "cart", .slots = kCartSlots},
    {.key = "lava_pool", .slots = {}},
    {.key = "lava_pond", .slots = {}},
    {.key = "lava_rill", .slots = {}},
    {.key = "lava_ford", .slots = {}},
    {.key = "great_column", .slots = kGreatColumnSlots},
    {.key = "lava_lake", .slots = {}},
    {.key = "dragon", .slots = kDragonSlots},
}};

// La roche de `용암던젼_15` se raccorde à elle-même ; le cratère sombre de `16`
// se pose sous les pièces et les mares ; `08` et `10`, aux bords les plus
// proches du fond, s'éparpillent. Les portes et les couloirs sont de `12`, les
// murs de `09`, leur dessus noir comme au labo.
constexpr std::array<GroundTextureLook, 7> kMagmaTextures{{
    {.texture = "필드바닥\\용암던젼_15.bmp"},
    {.texture = "필드바닥\\용암던젼_16.bmp", .role = GroundTextureRole::kPatch},
    {.texture = "필드바닥\\용암던젼_08.bmp", .role = GroundTextureRole::kScatter},
    {.texture = "필드바닥\\용암던젼_10.bmp", .role = GroundTextureRole::kScatter},
    {.texture = "필드바닥\\용암던젼_12.bmp", .role = GroundTextureRole::kPathFull},
    {.texture = "필드바닥\\용암던젼_09.bmp", .role = GroundTextureRole::kWall},
    {.texture = "BLACK.BMP", .role = GroundTextureRole::kWallTop},
}};

// Le semis : des éclats de roche de lave, un os, une épée rouillée.
constexpr std::array<SeedLook, 3> kMagmaSeeds{{
    {.model = "용암동굴\\유노_용암돌조각.rsm", .scale = 0.6F, .weight = 4},
    {.model = "외부소품\\해골_팔.rsm", .scale = 0.8F, .weight = 2},
    {.model = "글래스트\\글래스트_칼1.rsm", .scale = 0.8F, .weight = 1},
}};

constexpr std::array<BiomeLook, 5> kBiomes{{
    {.terrain_key = "midgard_plains",
     .reference_map = "prt_fild08",
     .display_name = ro::core::TrText("Prairie de Midgard"),
     .sign_background = "field_s2",
     .field_track = "bgm\\12.mp3",
     .textures = kPlainsTextures,
     .pieces = kPlainsPieces,
     .seeds = kPlainsSeeds,
     .seeds_per_chunk = 12,
     .verge_seeds = kPlainsVergeSeeds,
     .verge_per_mille = 120,
     .patch_per_mille = 800,
     .scatter_per_mille = 40},
    {.terrain_key = "morroc_desert",
     .reference_map = "moc_fild01",
     .display_name = ro::core::TrText("Désert de Sograt"),
     .sign_background = "field_s2",
     .field_track = "bgm\\24.mp3",
     .textures = kDesertTextures,
     .pieces = kDesertPieces,
     .seeds = kDesertSeeds,
     .seeds_per_chunk = 6,
     .patch_per_mille = 0,
     .scatter_per_mille = 20},
    {.terrain_key = "lutie_snowfield",
     .reference_map = "xmas_fild01",
     .display_name = ro::core::TrText("Neiges de Lutie"),
     .sign_background = "field_s2",
     .field_track = "bgm\\55.mp3",
     .textures = kSnowTextures,
     .pieces = kSnowPieces,
     .seeds = kSnowSeeds,
     .seeds_per_chunk = 8,
     .patch_per_mille = 500,
     .scatter_per_mille = 40},
    {.terrain_key = "lighthalzen_biolab",
     .reference_map = "lhz_dun01",
     .display_name = ro::core::TrText("Laboratoire de Lighthalzen"),
     .sign_background = "dungeon_s2",
     .field_track = "bgm\\92.mp3",
     .textures = kLabTextures,
     .pieces = kLabPieces,
     .seeds = kLabSeeds,
     .seeds_per_chunk = 6,
     .patch_per_mille = 400,
     .scatter_per_mille = 60,
     .square_paths = true,
     .wall_height_units = 20.0F,
     .darkness = ArenaDarkness::kBlackout},
    {.terrain_key = "nogg_road_magma",
     .reference_map = "mag_dun01",
     .display_name = ro::core::TrText("Donjon de magma"),
     .sign_background = "dungeon_s2",
     .field_track = "bgm\\06.mp3",
     .textures = kMagmaTextures,
     .pieces = kMagmaPieces,
     .seeds = kMagmaSeeds,
     .seeds_per_chunk = 6,
     .patch_per_mille = 500,
     .scatter_per_mille = 50,
     .square_paths = true,
     .wall_height_units = 20.0F},
}};

}  // namespace

const BiomeLook* FindBiomeLook(std::string_view terrain_key) {
  for (const BiomeLook& biome : kBiomes) {
    if (biome.terrain_key == terrain_key) return &biome;
  }
  return nullptr;
}

const PieceLook* FindPieceLook(const BiomeLook& biome, std::string_view key) {
  for (const PieceLook& piece : biome.pieces) {
    if (piece.key == key) return &piece;
  }
  return nullptr;
}

}  // namespace moonclient
