#pragma once

// L'ATLAS DES QUÊTES : celles que le serveur sert vraiment, rangées par région,
// avec le PNJ qui les donne et les monstres que chaque étape fait chasser. Il
// se lit dans `data\yaml_files\quest_atlas.yml`, que produit
// `scripts/yaml_tables/quest_atlas.py` depuis les scripts du serveur.
//
// Les titres et les descriptions n'y sont pas : ils restent au catalogue des
// quêtes, sous l'identifiant de la première étape.
//
// LA PAGE D'iRO WIKI d'une quête d'épisode se lit à part, dans
// `data\yaml_files\quest_wiki.yml` (`scripts/yaml_tables/quest_wiki.py`), et
// se pose sur l'atlas déjà lu : `AttachWiki`.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ro/core/error.h"

namespace moonclient {

inline constexpr std::string_view kQuestAtlasPath = "data\\yaml_files\\quest_atlas.yml";
inline constexpr std::string_view kQuestWikiPath = "data\\yaml_files\\quest_wiki.yml";

// La région des cartes d'instance ; son nom se traduit au client.
inline constexpr std::string_view kAtlasInstanceRegion = "instances";

struct AtlasRegion {
  // La ville, « instances », ou la carte elle-même.
  std::string key;
  // Le nom affiché ; vide pour « instances ».
  std::string name;
};

// LE PNJ QUI DONNE LA QUÊTE.
struct AtlasGiver {
  // Le nom que le joueur lit ; vide pour un PNJ sans nom affiché.
  std::string name;
  std::string map_name;
  int cell_x = 0;
  int cell_y = 0;
};

// LE PNJ QUI POSE UNE ÉTAPE SUIVANTE, d'après les scripts du serveur.
struct AtlasStepGiver {
  std::uint32_t quest_id = 0;
  AtlasGiver giver;
};

// UNE CHASSE D'UNE ÉTAPE : le monstre, combien en abattre, et son nom.
struct AtlasHunt {
  std::uint32_t quest_id = 0;
  std::uint32_t mob_id = 0;
  std::uint32_t count = 0;
  std::string mob_name;
};

struct AtlasQuest {
  // La première étape : la clé de l'entrée, celle de son titre au catalogue.
  std::uint32_t first_quest_id = 0;
  std::string region;
  std::optional<AtlasGiver> giver;
  // Toutes ses étapes, dans l'ordre ; la première en tête.
  std::vector<std::uint32_t> steps;
  // Le PNJ qui pose chacune des étapes suivantes, quand un PNJ placé la donne.
  std::vector<AtlasStepGiver> step_givers;
  // Les chasses de toutes ses étapes, étape par étape.
  std::vector<AtlasHunt> hunts;
  // L'adresse entière de sa page sur iRO Wiki ; vide : le wiki n'en a pas de
  // sûre.
  std::string wiki_address;
  // Vrai quand l'adresse est celle de la page de son épisode, faute d'une page
  // à elle.
  bool wiki_whole_episode = false;
  // SES ÉTAPES SE SUIVENT UNE À UNE : chacune est remplacée par la suivante, et
  // par elle seule. Alors seulement le rang d'une étape dit où l'on en est.
  bool linear = false;

  // LE PNJ QUI POSE CETTE ÉTAPE : `giver` pour la première, celui de
  // `step_givers` pour une suivante ; nullptr quand on ne le sait pas.
  [[nodiscard]] const AtlasGiver* GiverOfStep(std::uint32_t quest_id) const;

  // LE PNJ À VOIR MAINTENANT. Avec une étape au journal : celui qui pose
  // l'étape qui la suit dans l'ordre, à défaut celui qui a posé celle-là, à
  // défaut celui qui donne la quête. Sans étape au journal — `journal_quest_id`
  // nul, ou d'une autre quête — : celui qui donne la quête. nullptr : aucun
  // n'est connu.
  [[nodiscard]] const AtlasGiver* GiverToSee(std::uint32_t journal_quest_id) const;
};

class QuestAtlas {
 public:
  // Refuse un texte qui n'est pas du YAML ou dont `version` n'est pas 1 ; une
  // entrée mal formée s'écarte seule.
  [[nodiscard]] static ro::core::Result<QuestAtlas> Parse(std::string_view yaml_text);

  // Dans l'ordre du fichier : celui des noms affichés, « instances » en dernier.
  [[nodiscard]] const std::vector<AtlasRegion>& regions() const noexcept { return regions_; }
  [[nodiscard]] const AtlasRegion* FindRegion(std::string_view key) const;
  // Rangées par première étape.
  [[nodiscard]] const std::vector<AtlasQuest>& quests() const noexcept { return quests_; }
  // Les rangs dans `quests()` des quêtes de la région de ce rang dans
  // `regions()`, par première étape. Une région que l'en-tête ne déclare pas
  // y est ajoutée, nommée de sa clé.
  [[nodiscard]] const std::vector<std::size_t>& QuestsIn(std::size_t region_rank) const {
    return by_region_[region_rank];
  }
  // L'entrée dont c'est la première étape ; nullptr sinon.
  [[nodiscard]] const AtlasQuest* Find(std::uint32_t first_quest_id) const;
  // L'entrée qui compte cette étape parmi les siennes ; nullptr sinon.
  [[nodiscard]] const AtlasQuest* FindByStep(std::uint32_t quest_id) const;

  // LES QUÊTES DÉPASSÉES : celles qu'une quête de `reached` (en cours ou
  // achevée) a remplacées, de proche en proche. Le serveur EFFACE une quête
  // qu'il remplace : seule cette remontée la sait faite. Rangées, sans doublon.
  [[nodiscard]] std::vector<std::uint32_t> Overtaken(std::span<const std::uint32_t> reached) const;

  // LES ÉTAPES NON EMPRUNTÉES : les fins exclusives d'un embranchement. Une
  // quête que plusieurs quêtes remplacent ne l'est qu'une fois — le serveur
  // l'efface en posant la première — : la sœur d'une quête de `reached`
  // (atteinte, ou dépassée) que celle-ci ne rejoint pas de proche en proche ne
  // sera plus posée par ce chemin. Rangées, sans doublon.
  [[nodiscard]] std::vector<std::uint32_t> Bypassed(std::span<const std::uint32_t> reached) const;

  // POSE LES PAGES D'iRO WIKI de `quest_wiki.yml` sur les entrées dont elles
  // nomment une étape ; deux pages pour une entrée : celle de la quête avant
  // celle de l'épisode, puis celle de la première étape. Rend combien en ont
  // reçu une. Refuse un texte qui n'est pas du YAML, dont `version` n'est pas 1,
  // ou sans `base` en « https:// » ; une entrée qui ne nomme aucune étape de
  // l'atlas s'ignore.
  [[nodiscard]] ro::core::Result<std::size_t> AttachWiki(std::string_view yaml_text);

  [[nodiscard]] std::size_t skipped() const noexcept { return skipped_; }

 private:
  std::vector<AtlasRegion> regions_;
  std::vector<AtlasQuest> quests_;
  // Une liste par région, au rang de `regions_`.
  std::vector<std::vector<std::size_t>> by_region_;
  // Étape -> rang de son entrée dans `quests_`, rangé par étape.
  std::vector<std::pair<std::uint32_t, std::size_t>> step_index_;
  // (remplaçante, remplacée), rangé par remplaçante.
  std::vector<std::pair<std::uint32_t, std::uint32_t>> replacing_;
  // (remplacée, remplaçante), rangé par remplacée.
  std::vector<std::pair<std::uint32_t, std::uint32_t>> replaced_by_;
  std::size_t skipped_ = 0;

  // Les quêtes qui suivent `quest_id` de remplacement en remplacement, rangées.
  [[nodiscard]] std::vector<std::uint32_t> Ahead(std::uint32_t quest_id) const;
};

}  // namespace moonclient
