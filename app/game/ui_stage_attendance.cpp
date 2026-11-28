// LA FENÊTRE DE PRÉSENCE, dans la trame de l'interface. À part de
// `ui_stage.cpp`, qui n'a plus la place de la porter.

#include "game/attendance_stage.h"
#include "game/ui_stage.h"
#include "game/ui_windows.h"

namespace moonclient {

void UiStage::DrawAttendanceWindows(AttendanceWindows& attendance) {
  attendance.answer = ro::ui::DrawAttendanceWindow(attendance.window, attendance.view, skin_);
}

void UiStage::RegisterAttendanceEscapes(AttendanceWindows& attendance) {
  escape_.Register(ro::ui::kAttendanceWindowId, &attendance.window.open);
}

}  // namespace moonclient
