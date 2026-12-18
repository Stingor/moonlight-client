#include "capture/video_encoder.h"

#include <utility>

#include "ro/core/log.h"

namespace moonclient {
namespace {

// Un quart de seconde à trente images par seconde : assez pour un à-coup de
// l'encodeur, et une trentaine de mégaoctets au plus pour une zone ordinaire.
constexpr std::size_t kLongestQueue = 8;

}  // namespace

VideoEncoder::VideoEncoder(const Mp4Plan& plan) : plan_(plan), thread_([this] { Run(); }) {}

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
      wake_.wait(held, [this] { return abandoned_ || finishing_ || !queue_.empty(); });
      if (abandoned_) {
        return;
      }
      if (queue_.empty()) {
        break;
      }
      next = std::move(queue_.front());
      queue_.pop_front();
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
  auto file = writer->Finish();
  if (!file) {
    ro::core::LogError("vidéo impossible à fermer : {}", ro::core::Describe(file.error()));
    return;
  }
  ro::core::LogInfo("vidéo fermée : {} images, {} octets pour {} au plus", frames_.load(),
                    file->size(), plan_.largest_bytes);
  file_ = std::move(*file);
}

}  // namespace moonclient
