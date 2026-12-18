// LES RANGÉES DE L'ENREGISTREUR DE ZONE.
//
// ⚠ À PART DU CATALOGUE : celui-ci touche déjà les sept cents lignes, et le
// plafond du dépôt est à huit cents. La section a en plus deux textes composés
// à la volée, que les lignes ordinaires n'ont pas.
//
// 🔴 CE QUE LA SECTION DOIT DIRE, ET QU'AUCUN CURSEUR NE DIT TOUT SEUL : la
// CONSÉQUENCE. « Largeur max : 640 » et « Durée : 6 s » ne renseignent ni sur le
// nombre d'images, ni sur ce que cela pèsera en mémoire — et l'infobulle de l'un
// ne peut pas y répondre, puisque la réponse dépend de l'autre. D'où la ligne de
// note, qui les additionne.

#include <algorithm>
#include <string>
#include <vector>

#include "ro/core/i18n.h"
#include "ro/core/printed.h"
#include "ro/ui/zone_capture.h"

#include "capture/mp4_writer.h"
#include "options/game_options.h"

namespace moonclient {
namespace {

using ro::core::Tr;
using ro::ui::OptionKind;
using ro::ui::OptionRowView;

constexpr double kBytesPerMegabyte = 1024.0 * 1024.0;

// La coupure entre deux paragraphes d'une infobulle.
constexpr const char* kParagraph = "\n\n";

[[nodiscard]] OptionRowView Slider(GameOption which, const char* label, int value, int lowest,
                                   int highest, const char* format) {
  return OptionRowView{.id = static_cast<int>(which),
                       .label = label,
                       .kind = OptionKind::kSlider,
                       .value = static_cast<float>(value),
                       .lowest = static_cast<float>(lowest),
                       .highest = static_cast<float>(highest),
                       .format = format};
}

// Les rangs de la liste des formats.
constexpr int kGifChoice = 0;
constexpr int kSilentVideoChoice = 1;
constexpr int kSoundVideoChoice = 2;

// Le rang d'un plafond dans la liste ; celui d'usine si elle ne le porte pas.
[[nodiscard]] int RankOfLimit(int limit_mb) {
  const auto found = std::ranges::find(ro::ui::kVideoLimitsMb, limit_mb);
  return static_cast<int>(found - ro::ui::kVideoLimitsMb.begin());
}

}  // namespace

void GameOptions::ChangeCapture(GameOption which, const ro::ui::OptionsWindowAction& asked) {
  const int value = static_cast<int>(asked.value);
  switch (which) {
    case GameOption::kCaptureFramesPerSecond:
      capture_.frames_per_second = value;
      return;
    case GameOption::kCaptureSeconds:
      capture_.seconds = value;
      return;
    case GameOption::kCaptureWidth:
      capture_.widest_output = value;
      return;
    case GameOption::kCaptureDelay:
      capture_.start_delay_seconds = value;
      return;
    case GameOption::kCaptureFormat:
      capture_.video = asked.chosen != kGifChoice;
      capture_.video_sound = asked.chosen == kSoundVideoChoice;
      return;
    case GameOption::kCaptureVideoLimit: {
      const int last = static_cast<int>(ro::ui::kVideoLimitsMb.size()) - 1;
      capture_.video_limit_mb =
          ro::ui::kVideoLimitsMb[static_cast<std::size_t>(std::clamp(asked.chosen, 0, last))];
      return;
    }
    case GameOption::kCaptureVideoQuality:
      capture_.video_quality = asked.chosen;
      return;
    case GameOption::kCaptureVideoFramesPerSecond:
      capture_.video_frames_per_second = value;
      return;
    case GameOption::kCaptureVideoWidth:
      capture_.video_widest_output = value;
      return;
    default:
      return;
  }
}

void GameOptions::BuildCaptureRows() {
  const ro::ui::ZoneCaptureSettings how = capture();
  capture_rows_.clear();

  if (how.zone.empty()) {
    capture_text_.zone_label = Tr("Définir la zone");
  } else {
    // ⚠ LE RECTANGLE EST DIT EN TOUTES LETTRES, place comprise : deux zones de
    // même taille à deux endroits différents sont deux zones, et c'est
    // justement ce qu'on revient vérifier.
    capture_text_.zone_label =
        ro::core::Printed(Tr("Redéfinir la zone  (%d x %d en %d, %d)"), how.zone.width,
                          how.zone.height, how.zone.left, how.zone.top);
  }
  capture_rows_.push_back(OptionRowView{
      .id = static_cast<int>(GameOption::kCaptureZone),
      .label = capture_text_.zone_label.c_str(),
      .help = Tr("Trace un rectangle à la souris, comme l'outil de capture du système. "
                 "La zone est retenue d'une partie à l'autre : ensuite, les touches "
                 "suffisent."),
      .kind = OptionKind::kAction});

  // 🔴 LES PARAGRAPHES SONT DES ENTRÉES SÉPARÉES, RECOLLÉES ICI. Le catalogue de
  // traduction range UNE entrée par LIGNE : un saut de ligne à l'intérieur d'une
  // clé la couperait en deux, et la moitié du bas ne serait jamais traduite.
  capture_text_.record_help =
      Tr("L'image enregistrée est celle que tu vois — le monde ET les "
         "fenêtres. Le cadre et le témoin, eux, se tiennent en dehors de "
         "la zone : ils n'entrent jamais dans le clip.");
  capture_text_.record_help += kParagraph;
  capture_text_.record_help +=
      Tr("À la fin, le clip part dans le presse-papier : un Ctrl+V le "
         "poste, animation comprise. Ce que tu y avais mis est perdu.");
  capture_text_.record_help += kParagraph;
  capture_text_.record_help += Tr("Un second appui arrête avant la fin.");
  capture_text_.picture_help =
      Tr("La MÊME zone, en une seule image prise à l'instant du clic : "
         "ni décompte, ni durée, rien à arrêter.");
  capture_text_.picture_help += kParagraph;
  capture_text_.picture_help +=
      Tr("Elle sort à la taille réelle de la zone — la largeur maximale "
         "ci-dessous ne concerne que le clip, où elle sert à contenir le "
         "poids d'une animation.");

  capture_rows_.push_back(
      OptionRowView{.id = static_cast<int>(GameOption::kCaptureRecord),
                    .label = Tr("Filmer"),
                    // ⚠ « FILMER » ET NON « ENREGISTRER » : ce dernier mot est celui des
                    // boutons qui SAUVEGARDENT, partout ailleurs dans ce client. Sur un
                    // bouton qui lance une capture, il dirait le contraire de ce qu'il fait.
                    .help = capture_text_.record_help.c_str(),
                    .kind = OptionKind::kAction,
                    .disabled = how.zone.empty()});

  capture_rows_.push_back(OptionRowView{.id = static_cast<int>(GameOption::kCapturePicture),
                                        .label = Tr("Capturer une image"),
                                        .help = capture_text_.picture_help.c_str(),
                                        .kind = OptionKind::kAction,
                                        .disabled = how.zone.empty()});

  // ⚠ UN FORMAT QUE LA MACHINE N'A PAS RESTE QUITTABLE : un profil venu d'un
  // autre poste peut l'avoir choisi, et une liste grisée l'y enfermerait.
  const bool video_supported = VideoCaptureSupported();
  capture_text_.formats = {"GIF", Tr("Vidéo MP4 (sans son)"), Tr("Vidéo MP4 (avec le son du jeu)")};
  capture_rows_.push_back(OptionRowView{
      .id = static_cast<int>(GameOption::kCaptureFormat),
      .label = Tr("Format du clip"),
      .help = video_supported
                  ? Tr("Le GIF se lit partout, mais il pèse lourd : quelques secondes. La "
                       "vidéo tient bien plus longtemps dans la même taille, en plus fluide "
                       "et sans perte de couleurs. Son son est celui que tu entends, musique "
                       "comprise ; le chat vocal n'y entre jamais.")
                  : Tr("La vidéo demande le pack multimédia de Windows, absent de cette "
                       "machine."),
      .kind = OptionKind::kChoice,
      .chosen =
          !how.video ? kGifChoice : (how.video_sound ? kSoundVideoChoice : kSilentVideoChoice),
      .choices = capture_text_.formats,
      .disabled = !video_supported && !how.video});
  if (how.video) {
    BuildCaptureVideoRows(how);
    return;
  }

  capture_rows_.push_back(Slider(GameOption::kCaptureFramesPerSecond, Tr("Images par seconde"),
                                 how.frames_per_second, ro::ui::kSlowestCapture,
                                 ro::ui::kFastestCapture, "%.0f"));
  capture_rows_.push_back(Slider(GameOption::kCaptureSeconds, Tr("Durée"), how.seconds,
                                 ro::ui::kShortestCapture, ro::ui::kLongestCapture, "%.0f s"));
  capture_rows_.push_back(Slider(GameOption::kCaptureWidth, Tr("Largeur maximale"),
                                 how.widest_output, ro::ui::kNarrowestOutput, ro::ui::kWidestOutput,
                                 "%.0f px"));
  capture_rows_.back().help =
      Tr("La zone est réduite à cette largeur, proportions gardées, avant d'entrer "
         "dans le GIF. C'est le réglage qui pèse le plus lourd : la mémoire et la "
         "taille du fichier montent avec le CARRÉ de la largeur.");
  AddCaptureDelayRow(how);

  const ro::ui::ZoneRect out = ro::ui::OutputSize(how.zone, how.widest_output);
  const std::size_t bytes = ro::ui::CaptureBytes(how);
  capture_text_.note = ro::core::Printed(Tr("%d images en %d x %d — %.0f Mo en mémoire"),
                                         how.frames_per_second * how.seconds, out.width, out.height,
                                         static_cast<double>(bytes) / kBytesPerMegabyte);
  if (bytes > ro::ui::kLargestCaptureBytes) {
    // ⚠ DIT AVANT LE DÉPART, ET NON APRÈS : les images sont réservées d'un bloc,
    // et un refus qui n'arriverait qu'au moment de filmer laisserait croire à
    // une panne du bouton.
    capture_text_.note += "  ";
    capture_text_.note += Tr("— au-delà du budget : réduis la durée ou la largeur.");
  }
  capture_rows_.push_back(OptionRowView{.id = static_cast<int>(GameOption::kCaptureZone),
                                        .label = capture_text_.note.c_str(),
                                        .kind = OptionKind::kNote});
}

void GameOptions::AddCaptureDelayRow(const ro::ui::ZoneCaptureSettings& how) {
  capture_rows_.push_back(Slider(GameOption::kCaptureDelay, Tr("Délai avant départ"),
                                 how.start_delay_seconds, 0, ro::ui::kLongestDelay, "%.0f s"));
  capture_rows_.back().help =
      Tr("Le temps de refermer ce panneau et de te placer avant que "
         "ça tourne.");
}

void GameOptions::BuildCaptureVideoRows(const ro::ui::ZoneCaptureSettings& how) {
  capture_text_.limit_labels.clear();
  for (const int limit_mb : ro::ui::kVideoLimitsMb) {
    capture_text_.limit_labels.push_back(ro::core::Printed(Tr("%d Mo"), limit_mb));
  }
  capture_text_.limits.clear();
  for (const std::string& label : capture_text_.limit_labels) {
    capture_text_.limits.push_back(label.c_str());
  }
  capture_rows_.push_back(
      OptionRowView{.id = static_cast<int>(GameOption::kCaptureVideoLimit),
                    .label = Tr("Taille maximale"),
                    .help = Tr("La vidéo s'arrête d'elle-même juste avant cette taille. Sur "
                               "Discord : 20 Mo pour un compte gratuit, 50 Mo avec Nitro Basic ; "
                               "10 Mo si l'envoi est refusé."),
                    .kind = OptionKind::kChoice,
                    .chosen = RankOfLimit(how.video_limit_mb),
                    .choices = capture_text_.limits});

  capture_text_.qualities = {Tr("Légère (plus longue)"), Tr("Normale"), Tr("Fine (plus courte)")};
  capture_rows_.push_back(OptionRowView{
      .id = static_cast<int>(GameOption::kCaptureVideoQuality),
      .label = Tr("Qualité"),
      .help = Tr("Ce que chaque seconde pèse : à taille égale, une image plus fine dure moins "
                 "longtemps."),
      .kind = OptionKind::kChoice,
      .chosen = how.video_quality,
      .choices = capture_text_.qualities});
  capture_rows_.push_back(Slider(GameOption::kCaptureVideoFramesPerSecond, Tr("Images par seconde"),
                                 how.video_frames_per_second, ro::ui::kSlowestVideo,
                                 ro::ui::kFastestVideo, "%.0f"));
  capture_rows_.push_back(Slider(GameOption::kCaptureVideoWidth, Tr("Largeur maximale"),
                                 how.video_widest_output, ro::ui::kNarrowestVideo,
                                 ro::ui::kWidestVideo, "%.0f px"));
  AddCaptureDelayRow(how);

  const ro::ui::ZoneRect out = ro::ui::VideoOutputSize(how);
  capture_text_.note =
      ro::core::Printed(Tr("%d x %d — environ %d s, davantage si la scène est calme"), out.width,
                        out.height, ro::ui::VideoSeconds(how));
  capture_rows_.push_back(OptionRowView{.id = static_cast<int>(GameOption::kCaptureZone),
                                        .label = capture_text_.note.c_str(),
                                        .kind = OptionKind::kNote});
}

}  // namespace moonclient
