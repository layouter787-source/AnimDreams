#pragma once
// Desfazer/Refazer: comandos de estrutura (cópia da árvore), de pixels (deltas de tiles) e grupos.
#include <memory>
#include <algorithm>
#include <vector>

#include "brush.hpp"
#include "model.hpp"

namespace pd {

struct Command {
  virtual ~Command() = default;
  virtual void undo(Movie& m) = 0;
  virtual void redo(Movie& m) = 0;
};

struct StructCmd final : Command {
  Structure before, after;
  StructCmd(Structure b, Structure a) : before(std::move(b)), after(std::move(a)) {}
  void undo(Movie& m) override { m.s = before; }
  void redo(Movie& m) override { m.s = after; }
};

struct TileCmd final : Command {
  Id art{};
  std::vector<TileDelta> deltas;
  TileCmd(Id a, std::vector<TileDelta> d) : art(a), deltas(std::move(d)) {}
  void apply(Movie& m, bool useAfter) const {
    Bitmap* bm = m.art(art);
    if (!bm) return;
    for (const auto& d : deltas) {
      const auto& src = useAfter ? d.after : d.before;
      if (src.empty()) { bm->removeTile(d.tx, d.ty); continue; }
      Tile& t = bm->ensure(d.tx, d.ty);
      std::copy(src.begin(), src.end(), t.px.begin());
      t.touch();
    }
  }
  void undo(Movie& m) override { apply(m, false); }
  void redo(Movie& m) override { apply(m, true); }
};

struct GroupCmd final : Command {
  std::vector<std::unique_ptr<Command>> cmds;
  void undo(Movie& m) override { for (auto it = cmds.rbegin(); it != cmds.rend(); ++it) (*it)->undo(m); }
  void redo(Movie& m) override { for (auto& c : cmds) c->redo(m); }
};

class History {
 public:
  void push(std::unique_ptr<Command> c) {
    done_.push_back(std::move(c));
    undone_.clear();
    if (done_.size() > 200) done_.erase(done_.begin());
  }
  bool canUndo() const { return !done_.empty(); }
  bool canRedo() const { return !undone_.empty(); }
  bool undo(Movie& m) {
    if (done_.empty()) return false;
    done_.back()->undo(m);
    undone_.push_back(std::move(done_.back()));
    done_.pop_back();
    return true;
  }
  bool redo(Movie& m) {
    if (undone_.empty()) return false;
    undone_.back()->redo(m);
    done_.push_back(std::move(undone_.back()));
    undone_.pop_back();
    return true;
  }
  void clear() { done_.clear(); undone_.clear(); }

 private:
  std::vector<std::unique_ptr<Command>> done_, undone_;
};

}  // namespace pd
