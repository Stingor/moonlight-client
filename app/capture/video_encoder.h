#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "ro/audio/sound_tap.h"
#include "ro/formats/image.h"

#include "capture/mp4_writer.h"
#include "capture/stereo_sound.h"

namespace moonclient {

// L'ENCODAGE D'UNE VIDÉO, SUR UN FIL À LUI, pendant que le jeu continue.
//
// 🔴 LA FILE EST COURTE ET ELLE REFUSE. Une machine trop lente laisserait sinon
// s'empiler des images de plusieurs mégaoctets jusqu'à épuiser la mémoire. Une
// image refusée n'est qu'une image sautée : chacune porte son heure, la vidéo
// garde donc la bonne vitesse.
//
// 🔴 LE SON NE MANQUE JAMAIS DERRIÈRE LES IMAGES. Un mélange qui se tait — le
// périphérique débranché, la fenêtre en veille — laisserait la piste de son
// s'arrêter là, et un lecteur couperait la vidéo avec elle : on comble de
// silence ce qui manque.
class VideoEncoder {
 public:
  // `heard` : la prise sur le mélange, déjà à l'écoute, quand le plan porte du
  // son ; nulle sinon.
  VideoEncoder(const Mp4Plan& plan, std::shared_ptr<ro::audio::SoundTap> heard);
  VideoEncoder(const VideoEncoder&) = delete;
  VideoEncoder& operator=(const VideoEncoder&) = delete;
  VideoEncoder(VideoEncoder&&) = delete;
  VideoEncoder& operator=(VideoEncoder&&) = delete;
  // Détruit avant la fin, il abandonne la vidéo.
  ~VideoEncoder();

  // Cède une image. Rend faux si elle n'a pas été prise.
  [[nodiscard]] bool Offer(ro::formats::Image image, std::uint32_t at_ms);
  // Plus d'image : ferme la vidéo dès que la file est vide.
  void Finish();

  // La taille demandée est atteinte : le fil ferme la vidéo de lui-même.
  [[nodiscard]] bool full() const noexcept { return full_.load(); }
  // Le fil a fini, avec ou sans vidéo.
  [[nodiscard]] bool done() const noexcept { return done_.load(); }
  [[nodiscard]] std::size_t spent_bytes() const noexcept { return spent_.load(); }
  [[nodiscard]] std::size_t frames() const noexcept { return frames_.load(); }

  // Le fichier, une fois `done`. Vide quand l'encodage a échoué ou n'a reçu
  // aucune image.
  [[nodiscard]] std::vector<std::uint8_t> TakeFile();

 private:
  struct Waiting {
    ro::formats::Image image;
    std::uint32_t at_ms = 0;
  };
  void Run();
  void Encode();
  // Relève la prise et encode ce qu'elle a recueilli, puis comble de silence
  // jusqu'à `video_ms` moins `slack_ms`.
  [[nodiscard]] bool CatchUpSound(Mp4Writer& writer, std::uint64_t slack_ms);

  Mp4Plan plan_;
  std::shared_ptr<ro::audio::SoundTap> heard_;
  StereoSound stereo_;
  std::vector<std::int16_t> sound_;
  std::mutex lock_;
  std::condition_variable wake_;
  std::deque<Waiting> queue_;
  bool finishing_ = false;
  bool abandoned_ = false;

  std::atomic<bool> full_{false};
  std::atomic<bool> done_{false};
  std::atomic<std::size_t> spent_{0};
  std::atomic<std::size_t> frames_{0};
  std::vector<std::uint8_t> file_;

  // ⚠ EN DERNIER : le fil part à la construction et lit tout ce qui précède.
  std::thread thread_;
};

}  // namespace moonclient
