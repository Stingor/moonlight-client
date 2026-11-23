#pragma once

#include <string_view>

#include "chat/chat_item_link.h"
#include "quest/quest_link.h"

namespace moonclient {

// LE LIEN À POSER DANS LA SAISIE pour cette quête : le libellé que le fil
// rendra, et la balise qui partira, son titre en repli. Un libellé vide quand
// ce joueur ne connaît pas la clé : rien ne se pose.
[[nodiscard]] PendingChatLink QuestPendingLink(const QuestLinkKey& key, const QuestLinkBook& book);

// RELIT LA CLÉ D'UN LIEN POSÉ dans la saisie, depuis sa balise, dans `into`.
// Faux, et rien n'est écrit, quand la balise ne se relit pas.
[[nodiscard]] bool ReadQuestLinkKey(std::string_view wire, ChatLinkTarget* into);

}  // namespace moonclient
