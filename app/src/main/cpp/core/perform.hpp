#pragma once
// Modo Perform: grava o movimento do dedo/caneta como keyframes de Move & Scale,
// com filtro de movimento (suavização) e extensão automática do content.
#include <set>

#include "model.hpp"

namespace pd {

class PerformRecorder {
 public:
  bool active() const { return active_; }
  void begin(Content& c, int startLocal, float motionFilter);
  void sample(int local, const Params& target);  // chamado a cada frame do filme enquanto grava
  void end();
  float motionFilter() const { return filter_; }

 private:
  bool active_{false};
  Content* content_{nullptr};
  int start_{0}, last_{0};
  float filter_{0.3f};
  bool havePrev_{false};
  Params prev_{};
  std::set<int> written_;
};

}  // namespace pd
