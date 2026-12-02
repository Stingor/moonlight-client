#pragma once

#include "ro/ui/skin_art.h"
#include "ro/ui/storage_window.h"

// LE BANC : le gestionnaire de partitions du coffre (lot 5 ter du serveur).
//
// Le coffre est un DISQUE : le raw (partition 0) et les partitions que le joueur
// crée, chacune à sa taille — un quota de cases que le serveur applique. Le banc
// les montre comme le gestionnaire de disques de Windows : une barre, une
// partition par segment à la largeur de sa taille, remplie à proportion de son
// contenu ; et les gestes — créer, supprimer, redimensionner, renommer,
// décorer, déplacer.
//
// ⚠ IL NE DÉCIDE RIEN. Il propose ce que les nombres permettent et rend un
// geste ; le serveur accepte ou refuse, et son refus revient par
// `StorageWindowView::bench_refusal`.
//
// En-tête PRIVÉ, comme celui des onglets.
namespace ro::ui {

// Dessine le banc, fenêtre à part, tant que `state.bench_open` le veut.
void DrawStoragePartitionBench(StorageWindowState& state, const StorageWindowView& view,
                               const SkinArt& art, StorageWindowAction& action);

}  // namespace ro::ui
