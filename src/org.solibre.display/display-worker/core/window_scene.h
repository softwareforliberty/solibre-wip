// One window's live model (R11, R46): it lays its committed tree out and
// resolves it into the frame that is drawn, only when its tree, its size, its
// variant or its theme changed, and says what that changed as damage. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WINDOW_SCENE_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WINDOW_SCENE_H_

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "field_editor.h"
#include "frame.h"
#include "interaction.h"
#include "layout.h"
#include "motion.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rows.h"
#include "scene_tree.h"
#include "text_layout.h"

namespace solibre::display {

/// What a window is laid out and resolved with, which the worker owns and
/// replaces at each theme.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair of pointers that the scene reads for one call.
struct Styling {
  const Theme *theme = nullptr;
  TextLayouter *text = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A field's new text, which an edit made (R34).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct FieldChange {
  NodeId node = 0;
  std::string text;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class WindowScene {
 public:
  /// A scene over window `id`'s committed tree, whose size is its content
  /// box. The tree outlives the scene, or is given again at the next
  /// `OnCommit`.
  WindowScene(WindowId id, const Tree &tree);

  /// A pointer event of the window at `now` (microseconds), against the frame
  /// shown.
  void OnPointer(const protocol::worker::Pointer &event, std::int64_t now);

  /// A key of the window (R23, R25, R26). Whether it is taken, so that it
  /// does not go to the app, nor do its repeats and its release.
  [[nodiscard]] bool OnKey(const protocol::worker::Key &key);

  /// The window gained or lost keyboard focus (R23, R25).
  void OnFocus(bool focused);

  /// The messages for the app that events gave since the last call.
  [[nodiscard]] std::vector<protocol::app::Region> TakeEvents();

  /// The new texts of the fields that edits changed since the last call, in
  /// order (R30, R31). The owner writes each into the tree.
  [[nodiscard]] std::vector<FieldChange> TakeChanges();

  /// The fields that Enter submitted since the last call (R25).
  [[nodiscard]] std::vector<protocol::app::Submitted> TakeSubmitted();

  /// The rows its lists want from the app, which the frames since the last
  /// call found due (R42).
  [[nodiscard]] std::vector<protocol::app::RowsWanted> TakeRowsWanted();

  /// The window was shown for the first time at `now`: the animations its
  /// tree holds start.
  void OnCreate(std::int64_t now, const Styling &styling);

  /// The window's tree was committed again at `now`: `tree` is the committed
  /// one and `changed` what the commit changed in it, which starts and ends
  /// motion.
  void OnCommit(const Tree &tree, const ChangedWindow &changed,
                std::int64_t now, const Styling &styling);

  /// The window's content box is now `size` units.
  void Resize(SizeD size);

  /// The window's variant.
  void SetVariant(Variant variant);

  /// The theme, its tokens or the text layouter changed: lay out again.
  void Restyle();

  /// Whether a frame should be made: something changed since the last one,
  /// or something moves (and the frame after the last move shows its end).
  [[nodiscard]] bool WantsFrame(std::int64_t now) const;

  /// Whether a transition or an animation moves or has moved since the last
  /// frame, which then comes at most every 16 ms (R46).
  [[nodiscard]] bool Animating(std::int64_t now) const;

  /// The animations that ended in the frames since the last call, which the
  /// owner of the tree drops (`SceneTrees::EndAnimation`).
  [[nodiscard]] std::vector<EndedMotion> TakeEnded();

  /// Lays out and resolves a frame, as the window is shown at `now`, and
  /// gives the damage: the pixels that differ from the frame before.
  [[nodiscard]] Region Frame(std::int64_t now, const Styling &styling);

  /// Adds the commands that draw the last frame within `region`.
  void Draw(DrawList &list, const Region &region) const;

  /// The layout and the frame of the last `Frame`.
  [[nodiscard]] const Layout &Laid() const { return layout_; }
  [[nodiscard]] const ResolvedFrame &Shown() const { return shown_; }

 private:
  /// Gives each list of the committed tree a tracker, and each tracker its
  /// list's rows, and drops the tracker of a list that is gone.
  void TrackRows();

  /// The ranges each list wants from the app that its frame found due.
  void FindWantedRows();

  WindowId id_;
  const Tree *tree_;
  SizeD size_;
  Variant variant_ = Variant::kLight;
  bool stale_ = true;
  /// Whether the last frame had something moving.
  bool animating_ = false;
  /// Keeps what an event of `interaction_` asked of the scene, at `now`.
  void Apply(const Effects &effects, std::int64_t now);

  /// What the editor of field `id` shows of it, over the layout of its text
  /// and the width its text has, at the scale.
  [[nodiscard]] std::optional<FieldShown> ShownField(NodeId id,
                                                     const TextLayout &layout,
                                                     double inner,
                                                     double scale);

  /// Makes one edit through the field's editor.
  void EditField(const FieldEdit &edit, std::int64_t now);

  Interaction interaction_;
  std::vector<protocol::app::Region> events_;
  std::vector<protocol::app::Submitted> submitted_;
  /// One editor for each field that has been edited or pressed, by its node.
  std::map<NodeId, FieldEditor> editors_;
  std::vector<FieldChange> changes_;
  /// One tracker for each list of the tree, by the list's node.
  std::map<NodeId, RowsTracker> rows_;
  std::vector<protocol::app::RowsWanted> wanted_;
  Animator motion_;
  std::vector<EndedMotion> ended_;
  Layout layout_;
  ResolvedFrame shown_;
  ResolvedFrame next_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WINDOW_SCENE_H_
