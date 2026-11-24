// La ligne qu'une annonce du traceur écrit dans la conversation.

#include "game/staff_trace_stage.h"

#include <catch2/catch_test_macros.hpp>

#include "ro/net/staff_trace.h"

using ro::net::StaffTraceKind;
using ro::net::StaffTraceNotice;
using ro::net::StaffTraceScope;
using ro::net::StaffTraceSource;

TEST_CASE("Traceur : une variable de perso dit son PNJ et sa fonction", "[app][staff]") {
  StaffTraceNotice notice;
  notice.kind = StaffTraceKind::kVariable;
  notice.scope = StaffTraceScope::kCharacter;
  notice.source = StaffTraceSource::kScript;
  notice.variable_name = "ep13_dorance";
  notice.before_num = 2;
  notice.after_num = 3;
  notice.npc_name = "Dorance#ep13";
  notice.function_name = "F_Ring";

  CHECK(moonclient::StaffTraceLine(notice) ==
        "[Trace] perso ep13_dorance : 2 -> 3 — PNJ Dorance#ep13 · fonction F_Ring");
}

TEST_CASE("Traceur : une chaîne de tableau, posée par une commande", "[app][staff]") {
  StaffTraceNotice notice;
  notice.kind = StaffTraceKind::kVariable;
  notice.scope = StaffTraceScope::kAccount;
  notice.source = StaffTraceSource::kCommand;
  notice.is_string = true;
  notice.variable_name = "#mots$";
  notice.array_index = 2;
  notice.before_text = "";
  notice.after_text = "oui";

  CHECK(moonclient::StaffTraceLine(notice) ==
        "[Trace] compte #mots$[2] : \"\" -> \"oui\" — commande");
}

TEST_CASE("Traceur : une quête passe d'absente à active", "[app][staff]") {
  StaffTraceNotice notice;
  notice.kind = StaffTraceKind::kQuest;
  notice.source = StaffTraceSource::kServer;
  notice.quest_id = 7123;
  notice.before_num = ro::net::kStaffTraceQuestAbsent;
  notice.after_num = ro::net::kStaffTraceQuestActive;

  CHECK(moonclient::StaffTraceLine(notice) == "[Trace] quête 7123 : absente -> active — serveur");
}

TEST_CASE("Traceur : le plafond dit combien se sont tues", "[app][staff]") {
  StaffTraceNotice notice;
  notice.kind = StaffTraceKind::kDropped;
  notice.before_num = 42;

  CHECK(moonclient::StaffTraceLine(notice) ==
        "[Trace] 42 changements tus : plus de 200 par seconde.");
}
