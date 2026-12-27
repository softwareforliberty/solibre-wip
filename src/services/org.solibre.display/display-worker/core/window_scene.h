// One window's live model (R11, R46): it lays its committed tree out and
// resolves it into the frame that is drawn, only when its tree, its size, its
// variant or its theme changed, and says what that changed as damage. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WINDOW_SCENE_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WINDOW_SCENE_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "frame.h"
#include "grid_editor.h"
#include "grid_view.h"
#include "interaction.h"
#include "layout.h"
#include "motion.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rows.h"
#include "scene/area_caret.h"
#include "scene/area_editor.h"
#include "scene/area_layout.h"
#include "scene/field_editor.h"
#include "scene/limits.h"
#include "scene/text_layout.h"
#include "scene/unicode.h"
#include "scene_tree.h"
#include "scroller.h"
#include "tooltip.h"

namespace solibre::display {

/// What a window is laid out and resolved with, which the worker owns and
/// replaces at each theme.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair of pointers that the scene reads for one call.
struct Styling {
  const Theme *theme = nullptr;
  TextLayouter *text = nullptr;
  /// What a text area's paragraphs are analysed with; none gives the areas no
  /// layout.
  UnicodeText *unicode = nullptr;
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

/// An edit of a text area's text that an event made: the area's node and the
/// change, which the owner writes into the trees before `AreaEdited` (R9).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct AreaChangeOf {
  NodeId node = 0;
  AreaChange change;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class WindowScene {
 public:
  /// A scene over window `id`'s committed tree, whose size is its content
  /// box. The tree outlives the scene, or is given again at the next
  /// `OnCommit`.
  WindowScene(WindowId id, const Tree &tree);

  /// A pointer event of the window at `now` (microseconds), against the frame
  /// shown; its edits are made over the field's current text laid out with
  /// `styling` (R34).
  void OnPointer(const protocol::worker::Pointer &event, std::int64_t now,
                 const Styling &styling);

  /// A key of the window at `now` (R23, R25, R26). Whether it is taken, so
  /// that it does not go to the app, nor do its repeats and its release. Its
  /// edit is made over the field's current text laid out with `styling`
  /// (R34).
  [[nodiscard]] bool OnKey(const protocol::worker::Key &key, std::int64_t now,
                           const Styling &styling);

  /// A scroll event of the window at `now`: the innermost scroll or list under
  /// the pointer that can move that way takes it (R38); any glide of those
  /// under the pointer stops (R39).
  void OnScroll(const protocol::worker::Scroll &event, std::int64_t now);

  /// The clock reached `now`: a press held in a scroll bar's track pages
  /// again if it is due (R75).
  void OnTime(std::int64_t now);

  /// How many grid events the app's outbox can still keep, which a key or a
  /// press that would add more is taken without (R34).
  void SetGridRoom(std::size_t room) { grid_room_ = room; }

  /// The grid events since the last call, in order, for the app (R34).
  [[nodiscard]] std::vector<protocol::app::GridEvent> TakeGridEvents();

  /// A commit decided a grid's cell sets and the app's calls: the cells set
  /// are shown at once, and its selection and edit calls are made in order
  /// (R33, R34).
  void OnGrid(const GridAnswer &answer, std::int64_t now,
              const Styling &styling);

  /// The control that has the focus, if any (toolkit-showcase R4).
  [[nodiscard]] std::optional<NodeId> FocusedControl() const {
    return interaction_.Focused();
  }

  /// The modifiers the window's worker holds, as the app's `key` and `region`
  /// carry them (toolkit-parts R3).
  [[nodiscard]] std::uint8_t HeldModifiers() const {
    return interaction_.HeldModifiers();
  }

  /// The window gained or lost keyboard focus at `now` (R23, R25).
  void OnFocus(bool focused, std::int64_t now);

  /// When the focused field's caret next changes while it blinks, after
  /// `now`; nothing when it does not (R28, R46).
  [[nodiscard]] std::optional<std::int64_t> NextBlink(std::int64_t now) const;

  /// Whether the focused field's caret is in a half other than the one the
  /// last frame drew, so a frame is due (R28, R46).
  [[nodiscard]] bool CaretDue(std::int64_t now) const;

  /// When the window next needs the clock with nothing else happening, after
  /// `now`: the focused field's caret changing, or an indicator starting to
  /// fade (R28, R40, R46); nothing when neither waits.
  [[nodiscard]] std::optional<std::int64_t> NextDeadline(
      std::int64_t now) const;

  /// The messages for the app that events gave since the last call.
  [[nodiscard]] std::vector<protocol::app::Region> TakeEvents();

  /// The new texts of the fields that edits changed since the last call, in
  /// order (R30, R31). The owner writes each into the tree.
  [[nodiscard]] std::vector<FieldChange> TakeChanges();

  /// The app asked to undo or redo the step `serial` of the field or area
  /// `node` that joins its undo stack (toolkit-parts R51): the edit it makes
  /// comes out with the others, and a step that isn't the top one is stale.
  void UndoText(NodeId node, std::uint32_t serial, bool redo, std::int64_t now,
                const Styling &styling);

  /// The app ends the typing run of `node`, if its last step is `serial`.
  void TextBreak(NodeId node, std::uint32_t serial);

  /// Ends the typing run of every joined field and area, so its next edit is
  /// a new step: the worker calls it before it sends the app other input.
  void EndTypingRuns();

  /// The reports of the joined fields' steps and of the joined areas' since
  /// the last call, by node: the worker sends each after the edits it
  /// follows.
  [[nodiscard]] std::vector<std::pair<NodeId, TextStepEvent>> TakeFieldSteps();
  [[nodiscard]] std::vector<std::pair<NodeId, TextStepEvent>> TakeAreaSteps();

  /// The Super+Z (false) and Super+Shift+Z (true) that a joined field or area
  /// took, in order: the app's stack, not the field, orders the undo.
  [[nodiscard]] std::vector<bool> TakeUndoAsked();

  /// The edits of the text areas that events made since the last call, in
  /// order (R9). The owner writes each into the trees (`ApplyAreaEdit`), then
  /// gives it to `AreaEdited`.
  [[nodiscard]] std::vector<AreaChangeOf> TakeAreaChanges();

  /// What `TakeAreaCarets` gives.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain value that the worker sends.
  struct AreaCarets {
    /// The areas whose caret, anchor or text changed since their last
    /// report, with the report, by node.
    std::vector<std::pair<NodeId, CaretReport>> reports;
    /// The areas whose last report was made and that a commit has removed
    /// since.
    std::vector<NodeId> gone;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  /// The caret reports to send now (toolkit-polish R44): one for each text
  /// area whose caret, anchor or text changed since its last report, and the
  /// areas a commit removed.
  [[nodiscard]] AreaCarets TakeAreaCarets();

  /// The owner wrote `change` into the committed tree's text of area `node`:
  /// the area's layout follows it, the scroll offset moves with what its
  /// paragraphs above the shown text changed in height, and the area scrolls
  /// the least that shows the caret's line (R7, R45).
  void AreaEdited(NodeId node, const AreaChange &change, std::int64_t now,
                  const Styling &styling);

  /// The cursor shape the pointer is over, when it is not the one given the
  /// last time: `text` over an enabled field, `pointer` over an enabled link,
  /// `arrow` elsewhere (R50). The window starts with the arrow.
  [[nodiscard]] std::optional<protocol::worker::CursorShape> TakeCursor();

  /// The core knows no shape, as after a new core channel: the next
  /// `TakeCursor` gives it again if it is not the arrow.
  void ForgetCursor();

  /// The buttons that asked for it (`hover-events`) which the pointer left or
  /// came onto since the last call, in that order (desktop R26).
  [[nodiscard]] std::vector<protocol::app::Hovered> TakeHovered();

  /// The `box-sized` reports due since the last call: each box set
  /// `report-size` whose size, rounded to units, is not the one last reported,
  /// and each on its first layout (toolkit-showcase R21).
  [[nodiscard]] std::vector<protocol::app::BoxSized> TakeBoxSizes();

  /// The switches that a click or Space flipped since the last call, in
  /// order, which the owner flips in the trees (system-settings R12).
  [[nodiscard]] std::vector<NodeId> TakeFlips();

  /// The dividers a drag moved since the last call, in order, which the owner
  /// sets in the trees and tells the app (toolkit-showcase R9).
  [[nodiscard]] std::vector<DividerMove> TakeDividers();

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

  /// The commit asked that field `node` take the focus, or, with none, that
  /// the window have no focused control (files-app R37, R43): applied in the
  /// next frame, which has the commit's tree, the last request winning.
  void RequestFocus(std::optional<NodeId> node);

  /// The commit asked that `list` scroll to `row` (files-app R38): applied in
  /// the next frame, after its layout, by the least distance that shows the
  /// row, or to its top when the row is higher than the list; a row at or
  /// past the list's row count is ignored.
  void ScrollToRow(NodeId list, std::uint32_t row);

  /// The commit asked that `scroll` scroll to `target`, a node inside it
  /// (toolkit-showcase R12): applied in the next frame, after its layout, the
  /// target's top at the scroll's top as far as the content allows; a scroll
  /// or target that is gone, or no longer inside it, moves nothing.
  void ScrollToNode(NodeId scroll, NodeId target);

  /// The fields whose focused-control state changed since the last call, in
  /// order, as the app is told (files-app R44).
  [[nodiscard]] std::vector<protocol::app::FieldFocus> TakeFieldFocus();

  /// The presses and drags on plain fields since the last call, in order, as
  /// the app is told (file-tracking R39).
  [[nodiscard]] std::vector<protocol::app::TextPointer> TakeTextPointers();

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

  /// The ranges each list wants from the app that its frame found due, for
  /// the offsets it has at `now`.
  void FindWantedRows(std::int64_t now);

  /// Gives each scroll or list of the committed tree a scroller, and drops
  /// the scroller of one that is gone, and a finger gesture that moved it.
  void TrackScrollers();
  /// Keeps the boxes that ask for their size, and queues the sizes due.
  void NoteSizeBoxes();
  void ReportBoxSizes();
  /// Lays the tree out and queues the box sizes that made due.
  void LayOutTree(const Styling &styling);

  /// Gives each scroller the extent the layout just gave its node and the
  /// theme's durations.
  void UpdateScrollers(std::int64_t now, const Styling &styling);

  /// Whether any scroller moves or fades at `now`.
  [[nodiscard]] bool ScrollersAnimating(std::int64_t now) const;

  /// A finger's lift: it ends the gesture and gives the scroll it moved the
  /// glide.
  void LiftFinger(const protocol::worker::Scroll &event, std::int64_t now);

  /// Does what an event asked of a scroll bar's scroller.
  void ApplyBar(const BarCall &call, std::int64_t now);

  /// The scrolls and lists under the pointer in the shown frame that the
  /// committed tree still holds.
  [[nodiscard]] std::vector<NodeId> HeldScrollTargets() const;

  /// Scrolls the lists the commit asked to, once laid out.
  void ApplyScrollRequests(std::int64_t now);
  /// Brings each scroll's asked-for node to its top (R12).
  void ApplyScrollToNodes(std::int64_t now);
  /// The tooltip's node under the pointer in `frame` at `now` (microseconds);
  /// says whether what shows changed.
  bool UpdateTooltip(const ResolvedFrame &frame, std::int64_t now);
  void DismissTooltip();
  /// Takes the motions that ended by `now` and whether any still runs.
  void NoteEnded(std::int64_t now);
  /// Puts the tooltip that shows, if any, in the frame about to show.
  void ResolveShownTooltip(const Styling &styling, std::int64_t now);

  /// Stops the glide of each scroll or list under the pointer (R39).
  void StopGlides(std::int64_t now);

  /// Scrolls each scroll or list around node `id` the least that shows it
  /// (R41).
  void Reveal(NodeId id, std::int64_t now);

  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain record that the scene alone reads.
  struct GridState {
    GridState(std::uint32_t rows_in, std::uint32_t columns_in)
        : editor(rows_in, columns_in),
          view(rows_in, columns_in),
          rows(rows_in),
          columns(columns_in) {}
    GridEditor editor;
    GridView view;
    /// The edit field the app last opened an edit in.
    std::optional<NodeId> edit_field;
    std::uint32_t rows;
    std::uint32_t columns;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  void NoteGrids(std::int64_t now);
  [[nodiscard]] std::optional<NodeId> ScrollTarget(
      const protocol::worker::Scroll &event, std::int64_t now) const;
  void ScrollNode(NodeId id, const protocol::worker::Scroll &event,
                  std::int64_t now);
  [[nodiscard]] bool CanScroll(NodeId id, const protocol::worker::Scroll &event,
                               std::int64_t now) const;
  [[nodiscard]] std::optional<NodeId> GridOf(const GridInput &input) const;
  [[nodiscard]] GridEffects PressGrid(NodeId grid, GridState &state,
                                      const GridInput &input, std::int64_t now);
  void ApplyGridInput(const GridInput &input, std::int64_t now,
                      const Styling &styling);
  void ApplyGridEffects(NodeId grid, GridState &state,
                        const GridEffects &effects, std::int64_t now);
  void OpenGridEdit(NodeId grid, GridState &state, const GridCall &call,
                    std::int64_t now);
  [[nodiscard]] std::optional<GridPlace> PlaceOfGrid(NodeId id,
                                                     std::int64_t now,
                                                     const Styling &styling);
  [[nodiscard]] std::optional<NodeId> BarOf(NodeId grid) const;
  [[nodiscard]] std::optional<NodeId> FieldOf(const GridState &state,
                                              NodeId grid,
                                              GridField field) const;
  [[nodiscard]] std::string FieldTextOf(std::optional<NodeId> field) const;
  void SetFieldText(NodeId field, const std::string &text);
  void ApplyGridBar(const BarCall &call, GridState &state,
                    const ResolvedNode &node, std::int64_t now);

  WindowId id_;
  const Tree *tree_;
  SizeD size_;
  Variant variant_ = Variant::kLight;
  bool stale_ = true;
  /// Whether the last frame had something moving.
  bool animating_ = false;
  /// The field that had the focus, and whether its window had keyboard focus,
  /// when the caret last started.
  std::optional<NodeId> blinking_;
  bool blinking_keyboard_ = false;
  /// Whether the last frame drew the focused field's caret.
  bool caret_drawn_ = false;
  /// The node of a button asking for hover events that the app was last told
  /// the pointer is on.
  std::optional<NodeId> hover_told_;
  /// The shape the core was last given.
  protocol::worker::CursorShape cursor_ = protocol::worker::CursorShape::kArrow;
  /// Keeps what an event of `interaction_` asked of the scene, at `now`.
  void Apply(const Effects &effects, std::int64_t now);

  /// Makes the edits of `effects` over the fields' current text laid out with
  /// `styling` (R34), then keeps the rest of what it asked, as `Apply` does.
  void ApplyEdits(const Effects &effects, std::int64_t now,
                  const Styling &styling);

  /// What the editor of field `id` shows of it, over the layout of its text
  /// and the width its text has, at the scale.
  [[nodiscard]] std::optional<FieldShown> ShownField(NodeId id,
                                                     const TextLayout &layout,
                                                     double inner, double scale,
                                                     std::int64_t now);

  /// The focused field's editor, once it has one.
  [[nodiscard]] const FieldEditor *FocusedEditor() const;

  /// The editor of field `id` with text `props`, made when it has none: its
  /// caret at the end of the text.
  FieldEditor &EditorOf(NodeId id, const FieldProps &props);

  /// A key or pointer event at `now`, and the focus it may have moved: the
  /// field that took the focus, or the window's keyboard focus, starts its
  /// caret shown (R28).
  void NoteEvent(std::int64_t now, bool event);

  /// The focused node, when it is a field or a text area.
  [[nodiscard]] std::optional<NodeId> FocusedTextNode() const;

  /// Starts the caret of the field or area `id` shown, when it has just
  /// taken the keyboard focus, or else restarts its blink.
  void BlinkEditorOf(NodeId id, bool takes_focus, std::int64_t now);

  /// The fields whose text the commit changed: a text the app set that
  /// differs from the scene's puts the caret at its end at the next frame.
  void NoteSetTexts(const ChangedWindow &changed);

  /// Makes one edit through the field's editor.
  void EditField(const FieldEdit &edit, std::int64_t now,
                 const Styling &styling);

  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain record that the scene alone reads.
  /// A text area's editor, its layout once it has one, and what it was laid
  /// out for: the font, the width in device pixels, and the number of sets
  /// its text has had.
  struct AreaState {
    AreaEditor editor;
    std::unique_ptr<AreaLayout> layout;
    FontId font = 0;
    double width = 0;
    std::uint32_t sets = 0;
    /// The content's height, with the paddings, in units, as the scroller
    /// was last given it.
    double content = 0;
    /// The height of the shown part in device pixels and the scale, as last
    /// laid out, which a timer's scroll uses.
    double view_height = 0;
    double scale = 1;
  };
  /// Where an area's text goes in the window, in device pixels, and how tall
  /// the box's paddings are, in units.
  struct AreaGeometry {
    PointF origin;
    double inner_width = 0;
    double inner_height = 0;
    double padding = 0;
    double scale = 1;
  };
  /// What an edit of an area reads: its props, scroller, geometry, state and
  /// layout, with the box's height in units.
  struct AreaContext {
    const AreaProps *props = nullptr;
    Scroller *scroller = nullptr;
    AreaGeometry geometry;
    AreaState *state = nullptr;
    AreaLayout *layout = nullptr;
    double box_height = 0;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  /// The area `id`'s context, or none when it isn't a shown area with a
  /// scroller or the Unicode edge is missing.
  [[nodiscard]] std::optional<AreaContext> ContextOf(NodeId id,
                                                     const Styling &styling);
  /// Carries out `edit` through the area's editor, giving the change it made
  /// to the text.
  [[nodiscard]] static std::optional<AreaChange> RunAreaEdit(
      const AreaEdit &edit, const AreaContext &context, std::int64_t now);

  /// The area's state, made with its editor when it has none.
  AreaState &AreaOf(NodeId id, const AreaProps &props);
  /// The geometry of an area whose box is `box` units from the window's top
  /// left.
  [[nodiscard]] static AreaGeometry GeometryOf(const AreaProps &props,
                                               const RectF &box,
                                               const Theme &theme,
                                               double scale);
  /// The area's layout for its font and width, made or changed as it needs.
  static AreaLayout &LayoutOf(AreaState &state, const AreaProps &props,
                              const AreaGeometry &geometry,
                              const Styling &styling);
  /// Gives the area's scroller the height of its box and of its content.
  void UpdateAreaExtent(NodeId id, AreaState &state, const AreaProps &props,
                        const AreaGeometry &geometry, double box_height,
                        std::int64_t now);
  /// Makes one edit through the area's editor.
  void EditArea(const AreaEdit &edit, std::int64_t now, const Styling &styling);
  /// Scrolls the area the least that shows its caret's line (R7).
  void RevealCaret(NodeId id, AreaState &state, const AreaProps &props,
                   const AreaGeometry &geometry, std::int64_t now);
  /// What the area shows between its paddings, which are `width` by `height`
  /// device pixels (R2).
  [[nodiscard]] std::optional<AreaView> ShownArea(NodeId id, double width,
                                                  double height,
                                                  std::int64_t now,
                                                  const Styling &styling);
  /// The areas the commit changed: a set resets the editor, the layout and
  /// the scroll; one gone or disabled lets go of its press.
  void NoteAreas(const ChangedWindow &changed, std::int64_t now);
  /// Scrolls each area whose held press is outside its lines and due (R6).
  void AutoScrollAreas(std::int64_t now);
  /// The focused area, once it has an editor.
  [[nodiscard]] const AreaState *FocusedArea() const;

  Interaction interaction_;
  std::map<NodeId, GridState> grids_;
  std::vector<protocol::app::GridEvent> grid_events_;
  std::size_t grid_room_ = scene::kMaxKeptGridEvents;
  std::map<NodeId, AreaState> areas_;
  std::vector<AreaChangeOf> area_changes_;
  // What each area's last report was made from: its caret, anchor, edit
  // serial and sets.
  std::map<NodeId, std::array<std::uint64_t, 4>> reported_carets_;
  /// The layout of a text of no bytes, which a field with no text is edited
  /// by. A member, because a function's static would take a guard's call to
  /// the kernel when first used, which the worker's filter does not allow.
  TextLayout empty_layout_;
  std::vector<protocol::app::Region> events_;
  std::vector<protocol::app::Submitted> submitted_;
  std::vector<NodeId> flips_;
  std::vector<DividerMove> dividers_;
  /// The scrolls asked to scroll to a node, the last of each (R12).
  std::vector<std::pair<NodeId, NodeId>> scroll_to_nodes_;
  /// When the tooltip of the node under the pointer shows and goes (R47).
  Tooltip tooltip_;
  /// The boxes that ask for their size, each with the size last reported, and
  /// the reports not yet taken (R21).
  std::map<NodeId, std::optional<std::pair<int, int>>> sized_;
  std::vector<protocol::app::BoxSized> box_sizes_;
  /// The focus request of the last commit not yet applied, whose node is empty
  /// for a clear, and the scrolls asked for, in order (files-app R37, R38).
  std::optional<std::optional<NodeId>> focus_request_;
  std::vector<std::pair<NodeId, std::uint32_t>> scroll_requests_;
  std::vector<FieldFocus> field_focus_;
  std::vector<protocol::app::TextPointer> text_pointers_;
  /// A field's editor, the text the scene last saw of the field, whether the
  /// app set a different text since the last frame (R35), and the caret and
  /// anchor the editor was last given from the field's props (file-tracking
  /// R39).
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain record that the scene alone reads.
  struct Editing {
    /// An editor of the field `props`, the caret at the end of its text; the
    /// selection the props have is the one seen.
    explicit Editing(const FieldProps &props)
        : editor(props.text.size()),
          text(props.text),
          caret(props.caret),
          anchor(props.anchor) {}
    FieldEditor editor;
    std::string text;
    bool set_by_app = false;
    std::size_t caret;
    std::size_t anchor;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)
  /// One editor for each field that has been edited, pressed or focused, by
  /// its node.
  std::map<NodeId, Editing> editors_;
  std::vector<FieldChange> changes_;
  /// The `redo` of each Super+Z a joined field or area took.
  std::vector<bool> undo_asked_;
  /// One scroller for each scroll or list of the tree, by the node, and the
  /// scroll that a finger's gesture is moving, until it lifts.
  std::map<NodeId, Scroller> scrollers_;
  std::optional<NodeId> gesture_;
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
