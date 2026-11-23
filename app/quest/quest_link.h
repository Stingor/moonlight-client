#pragma once

// ── LE LIEN D'UNE QUÊTE : `<QSTL>clé:libellé</QSTL>` ────────────────────────
//
// Écrit par un script de PNJ, ou posé dans le chat d'un Maj+clic dans le
// journal : il mène le lecteur à la quête dont on lui parle, dans SON journal.
//
// LA CLÉ dit ce qu'on désigne, sans `:` :
//
//   `r113`            l'affiche recommandée 113
//   `r113.guardian`   l'étape `guardian` de son parcours
//   `q3135`           la quête 3135 du catalogue
//
// 🔴 C'EST LA CLÉ QUI FAIT FOI, ET LE LECTEUR QUI NOMME. Chacun lit le titre
// dans la langue de son catalogue ; le libellé que la balise transporte n'est
// que le repli d'un lecteur qui ne connaît pas la destination — il reste alors
// en texte simple, entre crochets, et ne prétend mener nulle part.
//
// ⚠ LA CLÉ S'ARRÊTE AU PREMIER `:`, et le libellé court jusqu'à la fermante :
// « Épisode 13.1 : Ash Vacuum » y passe entier.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace moonclient {

class QuestCatalog;
class RecommendedCatalog;
struct RecommendedQuest;
struct QuestChainStep;

inline constexpr std::string_view kQuestLinkOpen = "<QSTL>";
inline constexpr std::string_view kQuestLinkClose = "</QSTL>";

// CE QU'UNE CLÉ DÉSIGNE.
enum class QuestLinkKind : std::uint8_t {
  // Une quête du catalogue, par son identifiant.
  kQuest,
  // Une affiche recommandée, ou l'une des étapes de son parcours.
  kRecommended,
};

struct QuestLinkKey {
  QuestLinkKind kind = QuestLinkKind::kQuest;
  // La quête, ou l'affiche.
  std::uint32_t id = 0;
  // L'étape du parcours de l'affiche ; vide : l'affiche entière.
  std::string step;
};

// La clé lue, ou rien : préfixe inconnu, identifiant nul ou illisible, étape
// vide après son point.
[[nodiscard]] std::optional<QuestLinkKey> ParseQuestLinkKey(std::string_view text);

// La clé écrite, telle que la balise la porte.
[[nodiscard]] std::string QuestLinkKeyText(const QuestLinkKey& key);

struct QuestLink {
  std::string key;
  // Le libellé de repli, tel qu'il a voyagé.
  std::string fallback;
};

enum class QuestLinkRead : std::uint8_t {
  kRead,
  // La fermante manque : la ligne a été coupée.
  kUnclosed,
  // Le corps n'a pas de `:`.
  kNoSeparator,
};

// La balise. VIDE quand la clé ne se lit pas, ou que le libellé porte
// l'ouvrante ou la fermante : il couperait la balise.
[[nodiscard]] std::string BuildQuestLink(const QuestLink& link);

// Relit une balise qui COMMENCE à `text[0]`. `after` reçoit ce qui suit la
// fermante, ou ce qui suit l'ouvrante quand la fermante manque : les liens
// d'après se lisent encore.
[[nodiscard]] QuestLinkRead ParseQuestLink(std::string_view text, QuestLink* out,
                                           std::size_t* after);

// Où commence la prochaine balise à partir de `from`, ou `npos`.
[[nodiscard]] std::size_t FindQuestLink(std::string_view text, std::size_t from);

// CE QUE LE LECTEUR CONNAÎT. Un catalogue nul ne connaît rien.
struct QuestLinkBook {
  const QuestCatalog* quests = nullptr;
  const RecommendedCatalog* recommended = nullptr;
};

// CE QUE LA CLÉ DÉSIGNE CHEZ CE LECTEUR : l'affiche, son étape, ou la quête.
// Tout nul quand il ne la connaît pas.
struct QuestLinkTarget {
  const RecommendedQuest* entry = nullptr;
  const QuestChainStep* step = nullptr;
  std::uint32_t quest_id = 0;
  // Le titre, dans la langue du catalogue du lecteur.
  std::string name;

  [[nodiscard]] bool known() const noexcept { return !name.empty(); }
};

[[nodiscard]] QuestLinkTarget ResolveQuestLink(const QuestLinkKey& key, const QuestLinkBook& book);

// LE LIBELLÉ D'UN LIEN : « [Quête: Guardian of Yggdrasil] ». ⚠ DES CROCHETS,
// comme un réglage : un lien de quête n'a pas de menu d'objet.
[[nodiscard]] std::string QuestLinkLabel(const QuestLinkTarget& target);

// Le libellé d'une clé chez ce lecteur, ou une chaîne vide s'il ne la connaît
// pas — ce qui décide qu'il n'y a pas de lien.
[[nodiscard]] std::string QuestLinkLabelOf(std::string_view key, const QuestLinkBook& book);

// LE CHEMIN, pour l'infobulle : « Recommandées › Épisode 13.1 › Gardien ».
[[nodiscard]] std::string QuestLinkPath(const QuestLinkTarget& target);

// L'AFFICHE QUI COMPTE CETTE QUÊTE DANS SON PARCOURS, et l'étape : là où un
// lien de quête mène le lecteur qui ne l'a pas dans son journal. Rien : aucune.
[[nodiscard]] std::optional<QuestLinkKey> RecommendedStepOfQuest(std::uint32_t quest_id,
                                                                 const RecommendedCatalog& book);

}  // namespace moonclient
