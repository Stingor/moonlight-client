#pragma once

#include <string>

#include "ro/ui/chat_link.h"
#include "ro/ui/item_link_cell.h"
#include "ro/ui/rich_text.h"

namespace ro::ui {

// ── LE MENU D'UN LIEN DE TEXTE BALISÉ ───────────────────────────────────────
//
// Un texte du jeu — une description d'objet, de compétence — porte des liens
// d'objet, de monstre et de lieu. Le clic droit de chacun ouvre le menu de tout
// lien de son genre, celui du chat : un objet ou un monstre celui d'un objet ou
// d'un monstre, un lieu celui d'un lieu, `@warp` du staff compris. Une adresse
// n'en a pas, ni une recherche de navigation, qui est une question et pas un
// point.

// Ce que la fenêtre garde du menu, d'une image à l'autre. ⚠ ARMÉ AU DESSIN DU
// TEXTE, OUVERT AU NIVEAU DE LA FENÊTRE : le texte se dessine sous sa propre
// pile d'identifiants, et le surgissant ne s'y retrouverait pas.
struct RichLinkMenu {
  // Un objet ou un monstre.
  ItemLinkMenu thing;
  // Un lieu, et la tête de son menu : le texte du lien.
  bool place_armed = false;
  RichPlace place;
  std::string place_label;
};

// Ce qu'on a choisi dans le menu à cette image.
struct RichLinkMenuAsk {
  // Le geste sur un objet ou un monstre, au genre de `thing.kind`.
  ChatLinkAsk thing;
  // Le geste sur un lieu : `kDescribe` pour « Y aller », le guidage du lien.
  ChatLinkGesture place_gesture = ChatLinkGesture::kNothing;
  RichPlace place;
};

// ARME LE MENU du lien de rang `rank` de `laid` — celui que `DrawRichText` a
// rendu dans `RichTextAction::menu`. Un rang négatif, une adresse ou une
// recherche n'arment rien.
void ArmRichLinkMenu(const RichText& laid, int rank, RichLinkMenu& menu);

// LE MENU que le texte a armé, à appeler UNE FOIS par image au niveau de la
// fenêtre. `id` nomme les deux surgissants de la fenêtre ; `staff_warp` offre le
// `@warp` du staff sur un lieu.
void DrawRichLinkMenu(const char* id, RichLinkMenu& menu, ItemLinkFacts link_facts, bool staff_warp,
                      RichLinkMenuAsk& asked);

}  // namespace ro::ui
