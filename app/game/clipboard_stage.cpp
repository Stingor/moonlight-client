#include "game/clipboard_stage.h"

#include <optional>

#include "ro/ui/chat_window.h"

#include "capture/clipboard_desk.h"
#include "capture/zone_recorder.h"
#include "character/doll_gif_export.h"
#include "game/game_settings.h"
#include "game/ui_windows.h"
#include "options/clipboard_options.h"
#include "options/game_options.h"
#include "options/option_pages.h"

namespace moonclient {

ClipboardDeskAsk AdvanceClipboard(ClipboardDesk& desk, const ClipboardReporters& reporters,
                                  UiWindows& windows, GameSettings& settings,
                                  const OptionTargets& to, const ClipboardLinkContext& context,
                                  std::uint32_t now_ms) {
  ClipboardHistory* history = &desk.history();
  if (reporters.recorder != nullptr) {
    reporters.recorder->ReportCopiesTo(history);
  }
  if (reporters.doll_gif != nullptr) {
    reporters.doll_gif->ReportCopiesTo(history);
  }
  const bool recording = settings.options().pages().clipboard->recording();
  ClipboardDeskAsk wanted =
      desk.Advance(*windows.clipboard, recording, &windows.chat->main.input, context);
  if (wanted.recording.has_value() && *wanted.recording != recording) {
    settings.ApplyOptionsAside(ClipboardOptions::RecordingAsked(*wanted.recording), windows.options,
                               to, now_ms);
  }
  return wanted;
}

}  // namespace moonclient
