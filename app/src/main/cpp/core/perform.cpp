#include "perform.hpp"

namespace pd {

void PerformRecorder::begin(Content& c, int startLocal, float motionFilter) {
  active_ = true;
  content_ = &c;
  start_ = last_ = startLocal;
  filter_ = clamp01(motionFilter);
  havePrev_ = false;
  written_.clear();
}

void PerformRecorder::sample(int local, const Params& target) {
  if (!active_ || !content_ || local < 0) return;
  Params v = target;
  if (havePrev_) {
    const float a = 1.0f - 0.9f * filter_;  // filtro alto = movimento mais suave
    for (std::size_t i = 0; i < v.size(); ++i) v[i] = std::lerp(prev_[i], target[i], a);
  }
  prev_ = v;
  havePrev_ = true;
  content_->ensureKeyTrack(KeyKind::MoveScale).set(local, v, Easing::Linear);
  written_.insert(local);
  last_ = std::max(last_, local);
  if (local + 1 > content_->dur) content_->dur = local + 1;  // a performance estende o content
}

void PerformRecorder::end() {
  if (!active_ || !content_) return;
  if (KeyTrack* kt = content_->keyTrack(KeyKind::MoveScale)) {
    std::erase_if(kt->keys, [&](const Key& k) { return k.frame >= start_ && k.frame <= last_ && !written_.contains(k.frame); });
  }
  active_ = false;
  content_ = nullptr;
}

}  // namespace pd
