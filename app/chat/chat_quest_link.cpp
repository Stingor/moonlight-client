#include "chat/chat_quest_link.h"

#include <string>
#include <string_view>
#include <utility>

namespace moonclient {

PendingChatLink QuestPendingLink(const QuestLinkKey& key, const QuestLinkBook& book) {
  const QuestLinkTarget target = ResolveQuestLink(key, book);
  if (!target.known()) {
    return {};
  }
  std::string wire =
      BuildQuestLink(QuestLink{.key = QuestLinkKeyText(key), .fallback = target.name});
  if (wire.empty()) {
    return {};
  }
  return PendingChatLink{.shown = QuestLinkLabel(target),
                         .wire = std::move(wire),
                         .kind = ro::ui::ChatLinkKind::kQuest};
}

bool ReadQuestLinkKey(std::string_view wire, ChatLinkTarget* into) {
  QuestLink link;
  if (into == nullptr || ParseQuestLink(wire, &link, nullptr) != QuestLinkRead::kRead) {
    return false;
  }
  into->quest_key = std::move(link.key);
  return true;
}

}  // namespace moonclient
