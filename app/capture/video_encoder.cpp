#include "capture/video_encoder.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "ro/core/log.h"

namespace moonclient {
namespace {

// Un quart de seconde à trente images par seconde : assez pour un à-coup de
// l'encodeur, et une trentaine de mégaoctets au plus pour une zone ordinaire.
constexpr std::size_t kLongestQueue = 8;
// Le fil relève le son à ce rythme quand aucune image ne le réveille.
constexpr std::chrono::milliseconds kSoundPoll{100};
// Le retard du son sur les images au-delà duquel on le comble de silence : la
// prise en a toujours un peu d'avance, dans le tampon que le fil n'a pas encore
// relevé.
constexpr std::uint64_t kSoundLagMs = 500;
constexpr std::uint64_t kSilenceSlackMs = 250;

}  // namespace

VideoEncoder::VideoEncoder(const Mp4Plan& plan, std::shared_ptr<ro::audio::SoundTap> heard)
    : plan_(plan),
      heard_(plan.sound_rate_hz > 0 ? std::move(heard) : nullptr),
      stereo_(heard_ != nullptr ? heard_->rate_hz() : 0, plan.sound_rate_hz),
      thread_([this] { Run(); }) {}

VideoEncoder::~VideoEncoder() {
  {
    const std::scoped_lock held(lock_);
    abandoned_ = true;
  }
  wake_.notify_one();
  if (thread_.joinable()) {
    thread_.join();
  }
}

bool VideoEncoder::Offer(ro::formats::Image image, std::uint32_t at_ms) {
  {
    const std::scoped_lock held(lock_);
    if (finishing_ || full_.load() || done_.load() || queue_.size() >= kLongestQueue) {
      return false;
    }
    queue_.push_back(Waiting{.image = std::move(image), .at_ms = at_ms});
  }
  wake_.notify_one();
  return true;
}

void VideoEncoder::Finish() {
  {
    const std::scoped_lock held(lock_);
    finishing_ = true;
  }
  wake_.notify_one();
}

std::vector<std::uint8_t> VideoEncoder::TakeFile() {
  if (thread_.joinable()) {
    thread_.join();
  }
  return std::move(file_);
}

void VideoEncoder::Run() {
  Encode();
  // 🔴 POSÉ EN DERNIER : tout ce que le fil écrit doit être visible avant lui.
  done_.store(true);
}

void VideoEncoder::Encode() {
  auto writer = Mp4Writer::Open(plan_);
  if (!writer) {
    ro::core::LogError("vidéo impossible à ouvrir : {}", ro::core::Describe(writer.error()));
    return;
  }
  while (!full_.load()) {
    Waiting next;
    {
      std::unique_lock held(lock_);
      wake_.wait_for(held, kSoundPoll,
                     [this] { return abandoned_ || finishing_ || !queue_.empty(); });
      if (abandoned_) {
        return;
      }
      if (queue_.empty() && finishing_) {
        break;
      }
      if (!queue_.empty()) {
        next = std::move(queue_.front());
        queue_.pop_front();
      }
    }
    if (!CatchUpSound(*writer, kSoundLagMs)) {
      return;
    }
    if (next.image.empty()) {
      continue;
    }
    const auto room_left = writer->Add(next.image, next.at_ms);
    if (!room_left) {
      ro::core::LogError("vidéo interrompue : {}", ro::core::Describe(room_left.error()));
      return;
    }
    spent_.store(writer->spent_bytes());
    frames_.fetch_add(1);
    full_.store(!*room_left);
  }
  if (frames_.load() == 0) {
    return;
  }
  // La fin : tout le son recueilli, puis du silence jusqu'à la dernière image.
  if (!CatchUpSound(*writer, 0)) {
    return;
  }
  auto file = writer->Finish();
  if (!file) {
    ro::core::LogError("vidéo impossible à fermer : {}", ro::core::Describe(file.error()));
    return;
  }
  ro::core::LogInfo("vidéo fermée : {} images, {} octets pour {} au plus", frames_.load(),
                    file->size(), plan_.largest_bytes);
  file_ = std::move(*file);
}

bool VideoEncoder::CatchUpSound(Mp4Writer& writer, std::uint64_t slack_ms) {
  if (plan_.sound_rate_hz <= 0) {
    return true;
  }
  sound_.clear();
  if (heard_ != nullptr) {
    stereo_.Convert(heard_->Drain(), sound_);
  }
  // ⚠ RIEN À COMBLER AVANT LA PREMIÈRE IMAGE : c'est elle qui donne l'heure que
  // le son doit rattraper.
  if (frames_.load() > 0) {
    const auto rate = static_cast<std::uint64_t>(plan_.sound_rate_hz);
    const std::uint64_t heard_ms = writer.sound_ms() + sound_.size() / 2U * 1000U / rate;
    const std::uint64_t wanted_ms = writer.video_ms();
    if (heard_ms + slack_ms < wanted_ms) {
      // En cours de route, on laisse au son un peu de retard : celui que la prise
      // a recueilli et que le fil n'a pas encore relevé.
      const std::uint64_t until_ms = slack_ms > 0 ? wanted_ms - kSilenceSlackMs : wanted_ms;
      sound_.resize(sound_.size() + (until_ms - heard_ms) * rate / 1000U * 2U, 0);
    }
  }
  const auto added = writer.AddSound(sound_);
  if (!added) {
    ro::core::LogError("son de la vidéo interrompu : {}", ro::core::Describe(added.error()));
    return false;
  }
  return true;
}

}  // namespace moonclient
