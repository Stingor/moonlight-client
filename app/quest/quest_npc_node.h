#pragma once

// LE NŒUD `npc:` D'UNE QUÊTE, écrit tel que `data\yaml_files\quests.yml` le
// lit : l'outil du staff qui pose le PNJ d'une quête depuis le jeu.
//
// Le texte se colle sous la clé d'une quête, à la ligne : son indentation est
// celle des champs d'une quête (quatre espaces), ses sous-champs en ont six.

#include <cstdint>
#include <optional>
#include <string>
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

// LE NŒUD DU PNJ `actor_id` de la carte courante : sa classe nommée par la
// garde-robe, sa case telle que le monde la tient. Vide si l'acteur n'est plus
// là ; sans garde-robe, la classe s'écrit par son numéro.
[[nodiscard]] std::string QuestNpcNodeOf(const ro::sim::World& world, std::uint32_t actor_id,
                                         const std::optional<ro::render::ActorWardrobe>& wardrobe);

}  // namespace moonclient
