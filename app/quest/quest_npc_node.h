#pragma once

// LE NŒUD `npc:` D'UNE QUÊTE, écrit tel que `data\yaml_files\quests.yml` le
// lit : l'outil du staff qui pose le PNJ d'une quête depuis le jeu.
//
// Le texte se colle sous la clé d'une quête, à la ligne : son indentation est
// celle des champs d'une quête (quatre espaces), ses sous-champs en ont six.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "ro/render/actor_wardrobe.h"
#include "ro/sim/world_fwd.h"

namespace moonclient {

// Ce que le nœud désigne : le sprite du PNJ, sa carte, sa case.
struct QuestNpcPlace {
  std::string sprite;
  std::string map_name;
  int cell_x = 0;
  int cell_y = 0;
};

// Le nom de sprite d'une classe de PNJ, lu dans `class_sprites.yml`. Une
// classe que la table ne nomme pas s'écrit par son numéro : le catalogue des
// sprites lit aussi cette forme.
[[nodiscard]] std::string QuestNpcSprite(
    const std::unordered_map<std::uint32_t, std::string>& class_sprites, std::uint32_t job);

// Le nœud, fin de ligne comprise.
[[nodiscard]] std::string QuestNpcNode(const QuestNpcPlace& place);

// LE PNJ `actor_id` de la carte courante : sa classe nommée par la garde-robe,
// sa case telle que le monde la tient. Rien si l'acteur n'est plus là ; sans
// garde-robe, la classe s'écrit par son numéro.
[[nodiscard]] std::optional<QuestNpcPlace> QuestNpcPlaceOf(
    const ro::sim::World& world, std::uint32_t actor_id,
    const std::optional<ro::render::ActorWardrobe>& wardrobe);

// Son nœud ; vide si l'acteur n'est plus là.
[[nodiscard]] std::string QuestNpcNodeOf(const ro::sim::World& world, std::uint32_t actor_id,
                                         const std::optional<ro::render::ActorWardrobe>& wardrobe);

// ── LES BALISES À COLLER DANS UN TEXTE DU JEU ─────────────────────────────
//
// Celles que lisent les descriptions (voir `ro/ui/rich_text.h`) : le lien qui
// guide jusqu'à un PNJ, celui qui guide jusqu'aux apparitions d'un monstre sur
// sa carte, et celui d'un objet. Le trajet `101` permet les services de
// transport et l'aéroport, pas les parchemins.

// `<NAVI>nom<INFO>carte,x,y,2,101,0</INFO></NAVI>`. Le nom est la partie
// visible : un dièse ouvre la partie cachée d'un nom de PNJ.
[[nodiscard]] std::string NpcNaviTag(std::string_view npc_name, std::string_view map_name,
                                     int cell_x, int cell_y);

// `<NAVI>nom<INFO>carte,x,y,3,101,1,classe</INFO></NAVI>` : la classe de
// sprite du monstre, celle que la navigation reconnaît.
[[nodiscard]] std::string MonsterNaviTag(std::string_view monster_name, std::string_view map_name,
                                         int cell_x, int cell_y, std::uint32_t monster_class);

// `<NAVI>nom<INFO>carte,0,0,1,101,0</INFO></NAVI>` pour une carte entière (case
// nulle) : y entrer suffit. Avec une case, `<NAVI>nom<INFO>carte,x,y,0,101,0…` :
// la case elle-même. `shown_name` est la partie visible ; vide, le nom interne.
[[nodiscard]] std::string PlaceNaviTag(std::string_view shown_name, std::string_view map_name,
                                       int cell_x, int cell_y);

// `<NAVI>nom<INFO>nom,0,0,3,-222</INFO></NAVI>` : la recherche de ce monstre dans
// la navigation, qui montre où il apparaît. ⚠ UNE VIRGULE couperait la charge :
// elle disparaît du terme cherché, pas du nom qu'on lit.
[[nodiscard]] std::string MonsterSearchNaviTag(std::string_view monster_name);

// `<ITEM>[nom]<INFO>id</INFO></ITEM>`.
[[nodiscard]] std::string ItemTag(std::string_view item_name, std::uint32_t item_id);

// La même, sous le nom identifié que la table des items de la garde-robe
// donne ; `shown_name` sert quand elle ne le connaît pas.
[[nodiscard]] std::string ItemTagOf(std::uint32_t item_id,
                                    const std::optional<ro::render::ActorWardrobe>& wardrobe,
                                    std::string_view shown_name);

}  // namespace moonclient
