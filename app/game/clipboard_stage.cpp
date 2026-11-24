#include "game/clipboard_stage.h"

#include <optional>
#include <utility>

#include "ro/ui/chat_window.h"

#include "capture/clipboard_desk.h"
#include "capture/clipboard_history_file.h"
#include "capture/zone_recorder.h"
#include "character/doll_gif_export.h"
#include "chat/chat_tab_view.h"
#include "game/game_settings.h"
#include "game/ui_windows.h"
#include "options/clipboard_options.h"
#include "options/game_options.h"
#include "options/option_pages.h"

namespace moonclient {

ClipboardDeskAsk AdvanceClipboard(ClipboardDesk& desk, const ClipboardReporters& reporters,
                                  UiWindows& windows, GameSettings& settings,
                                  const OptionTargets& to, const ClipboardLinkContext& context,
                                  const std::filesystem::path& client_root, std::uint32_t now_ms) {
  ClipboardHistory* history = &desk.history();
  if (reporters.recorder != nullptr) {
    reporters.recorder->ReportCopiesTo(history);
  }
  if (reporters.doll_gif != nullptr) {
    reporters.doll_gif->ReportCopiesTo(history);
  }
  const ClipboardOptions& options = *settings.options().pages().clipboard;
  const bool recording = options.recording();
  const ClipboardKeeping keeping{.recording = recording,
                                 .saved = options.saved(),
                                 .capacity = options.capacity(),
                                 .file = ClipboardHistoryPath(client_root)};
  ClipboardDeskAsk wanted =
      desk.Advance(*windows.clipboard, keeping, &windows.chat->main.input, context);
  if (wanted.recording.has_value() && *wanted.recording != recording) {
    settings.ApplyOptionsAside(ClipboardOptions::RecordingAsked(*wanted.recording), windows.options,
                               to, now_ms);
  }
  return wanted;
}

void FollowClipboardDock(ClipboardRound& clipboard, ChatTabsView& tabs,
                         ro::ui::ChatWindows& windows) {
  const bool was_docked = clipboard.docked;
  tabs.FollowPanelDock(ChatTabContent::kClipboard, clipboard.docked, windows);
  if (was_docked && !clipboard.docked) {
    clipboard.state.open = true;
  }
  if (!clipboard.docked) {
    return;
  }
  if (std::exchange(clipboard.state.raise, false)) {
    tabs.ShowPanel(ChatTabContent::kClipboard, windows);
  }
  clipboard.state.open = false;
}

}  // namespace moonclient
