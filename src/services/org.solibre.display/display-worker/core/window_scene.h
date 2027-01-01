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

#include "area_drawing.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "field_drawing.h"
#include "frame.h"
#include "grid_view.h"
#include "interaction.h"
#include "layout.h"
#include "motion.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rows.h"
#include "scene/area_layout.h"
#include "scene/grid_keys.h"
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

  /// The presses on grids and their fields since the last call, in order,
  /// for the app's grid editor (file-tracking R39).
  [[nodiscard]] std::vector<protocol::app::GridPointer> TakeGridPointers();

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

  /// The shown size and top shown paragraph of each text area whose view
  /// changed since the last call, as the app is told (file-tracking R45);
  /// `window` is the scene's.
  [[nodiscard]] std::vector<protocol::app::TextViewport> TakeTextViewports();

  /// The text areas whose keyboard focus changed since the last call, in
  /// order, as the toolkit's text input is told (file-tracking R40).
  [[nodiscard]] std::vector<protocol::app::TextFocus> TakeAreaFocus();

  /// The cursor shape the pointer is over, when it is not the one given the
  /// last time: `text` over an enabled field, `pointer` over an enabled link,
  /// `arrow` elsewhere (R50). The window starts with the arrow.
  [[nodiscard]] std::optional<protocol::worker::CursorShape> TakeCursor();

  /// The core knows no shape, as after a new core channel: the next
  /// `TakeCursor` gives it again if it is not the arrow.
  void ForgetCursor();

  /// The releases due are lost, as after a new core channel: every press ends
  /// and clicks nothing. A box press ends with a `cancel`, which
  /// `TakeBoxPointers` gives, and a text area's with a release, which
  /// `TakeTextPointers` gives.
  void ForgetPresses(std::int64_t now, const Styling &styling);

  /// The buttons that asked for it (`hover-events`) which the pointer left or
  /// came onto since the last call, in that order (desktop R26).
  [[nodiscard]] std::vector<protocol::app::Hovered> TakeHovered();

  /// The `box-sized` reports due since the last call: each box set
  /// `report-size` whose size, rounded to units, is not the one last reported,
  /// and each on its first layout (toolkit-showcase R21).
  [[nodiscard]] std::vector<protocol::app::BoxSized> TakeBoxSizes();

  /// The switches and choices clicked since the last call, by the pointer or
  /// a key, in order, which the owner tells the app
  /// (controls-state-in-app-part-1 R6).
  [[nodiscard]] std::vector<NodeId> TakeFlips();

  /// The dividers a drag moved since the last call, in order, which the owner
  /// sets in the trees and tells the app (toolkit-showcase R9).
  [[nodiscard]] std::vector<DividerMove> TakeDividers();

  /// The rows its lists want from the app, which the frames since the last
  /// call found due (R42).
  [[nodiscard]] std::vector<protocol::app::RowsWanted> TakeRowsWanted();

  /// The window was shown for the first time at `now`: the animations its
  /// tree holds start, and the boxes that ask for their size are noted, so
  /// that the first layout reports them.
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

  /// The commit asked for a move of the focus inside a group: applied while
  /// the next frame is made, so that frame shows it, with or without keyboard
  /// focus. A request of the same commit comes after it
  /// (controls-state-in-app-part-1 R12).
  void MoveFocusWithin(const FocusMove &move);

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

  /// The presses, drags, releases and cancels of boxes since the last call,
  /// in order, as the app is told.
  [[nodiscard]] std::vector<protocol::app::BoxPointer> TakeBoxPointers();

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
  /// What the views' scrollers take from one frame: the scroll bar's width,
  /// whether a commit came since the last, and the time.
  struct ViewUpdate {
    double bar = 0;
    bool committed = false;
    std::int64_t now = 0;
  };
  /// The extents of one view's scrollers, `down` and, of a two-way view, the
  /// one across.
  void UpdateViewExtents(NodeId id, Scroller &down, const RectF &box,
                         const ViewUpdate &update);

  /// Whether any scroller moves or fades at `now`.
  [[nodiscard]] bool ScrollersAnimating(std::int64_t now) const;

  /// Calls `visit` with every scroller of the window, on each axis.
  template <typename Self, typename Visit>
  static void VisitScrollers(Self &self, const Visit &visit);

  /// A node's scrollers: `across` is null where it scrolls only down, and
  /// `down` where it doesn't scroll.
  template <typename Found>
  struct Scrollers {
    Found across;
    Found down;
  };
  /// The scrollers of node `id`.
  template <typename Self>
  static auto ScrollersOf(Self &self, NodeId id);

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
  /// Moves the focus as the commit asked, before the frame is resolved.
  void ApplyFocusMoves(std::int64_t now);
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
        : view(rows_in, columns_in), rows(rows_in), columns(columns_in) {}
    /// What the app's grid editor has told the worker to draw.
    GridDrawn drawn;
    GridView view;
    /// The field an edit is open in, as the app's `open-edit` said.
    std::optional<GridField> open;
    std::uint32_t rows;
    std::uint32_t columns;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  void NoteGrids(std::int64_t now);
  [[nodiscard]] protocol::worker::Scroll ShiftedAcross(
      protocol::worker::Scroll event) const;
  [[nodiscard]] std::optional<NodeId> ScrollTarget(
      const protocol::worker::Scroll &event, std::int64_t now) const;
  void ScrollNode(NodeId id, const protocol::worker::Scroll &event,
                  std::int64_t now);
  [[nodiscard]] bool CanScroll(NodeId id, const protocol::worker::Scroll &event,
                               std::int64_t now) const;
  /// Tells the app of a press the grid took, as a `grid-pointer`.
  void ApplyGridInput(const GridInput &input, std::int64_t now);
  /// One of the app's draw and edit calls on a grid.
  void ApplyGridCall(NodeId grid, GridState &state, const GridCall &call,
                     std::int64_t now);
  [[nodiscard]] std::optional<GridPlace> PlaceOfGrid(NodeId id,
                                                     std::int64_t now,
                                                     const Styling &styling);
  [[nodiscard]] std::optional<NodeId> LinkedFieldOf(NodeId grid) const;
  /// The field the grid holds as its cell editor, if it holds one.
  [[nodiscard]] std::optional<NodeId> CellEditorOf(NodeId grid) const;
  /// Whether `id` names a field of the window.
  [[nodiscard]] bool IsField(NodeId id) const;
  void ApplyGridBar(const BarCall &call, GridState &state,
                    const ResolvedNode &node, std::int64_t now);

  WindowId id_;
  const Tree *tree_;
  SizeD size_;
  Variant variant_ = Variant::kLight;
  bool stale_ = true;
  /// Whether a commit came since the last frame: only that keeps a view's
  /// center, not a window's resize (R23).
  bool committed_ = false;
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

  /// What the drawing of field `id` shows of it, over the layout of its text
  /// and the width its text has.
  [[nodiscard]] std::optional<FieldShown> ShownField(NodeId id,
                                                     const TextLayout &layout,
                                                     double inner,
                                                     std::int64_t now);

  /// The focused field's drawing, once it has one.
  [[nodiscard]] const FieldDrawing *FocusedDrawing() const;

  /// The drawing of field `id` with text `props`, made when it has none: its
  /// caret and selection the props'.
  FieldDrawing &DrawingOf(NodeId id, const FieldProps &props);

  /// A key or pointer event at `now`, and the focus it may have moved: the
  /// field that took the focus, or the window's keyboard focus, starts its
  /// caret shown (R28).
  void NoteEvent(std::int64_t now, bool event);

  /// The focused node, when it is a field or a text area.
  [[nodiscard]] std::optional<NodeId> FocusedTextNode() const;

  /// Starts the caret of the field or area `id` shown, when it has just
  /// taken the keyboard focus, or else restarts its blink.
  void BlinkDrawingOf(NodeId id, bool takes_focus, std::int64_t now);

  /// The fields whose text the commit changed: a text the app set that
  /// differs from the scene's puts the caret at its end at the next frame.
  void NoteSetTexts(const ChangedWindow &changed);

  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain record that the scene alone reads.
  /// A text area's editor, its layout once it has one, and what it was laid
  /// out for: the font, the width in device pixels, and the number of sets
  /// its text has had.
  struct AreaState {
    AreaDrawing editor;
    std::unique_ptr<AreaLayout> layout;
    FontId font = 0;
    double width = 0;
    std::uint32_t sets = 0;
    /// The serial of the text the layout was made of, and whether the caret
    /// is to be scrolled into view at the next frame (file-tracking R45).
    std::uint32_t serial = 0;
    bool reveal = false;
    /// What the app was last told of the shown part (`text-viewport`).
    std::optional<protocol::app::TextViewport> told;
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
  /// Turns a press, drag or release on an area into the `text-pointer` the
  /// app's text input places the caret by, the point as the paragraph it is
  /// in and the x and y within it (file-tracking R39, R44), and holds the
  /// press for the area's auto-scroll (R6).
  void EditArea(const AreaEdit &edit, std::int64_t now, const Styling &styling);
  /// Scrolls the area the least that shows its caret's line (R7, R45), with
  /// the layout of the shown part, `offset` device pixels from the top; the
  /// new offset.
  double RevealCaret(NodeId id, const AreaProps &props, AreaState &state,
                     double offset, double height, std::int64_t now);
  /// Notes the shown part of the area for the app's `text-viewport` when it
  /// changed.
  void NoteViewport(NodeId id, AreaState &state, const AreaProps &props,
                    double width, double height, double offset);
  /// What the area shows between its paddings, which are `width` by `height`
  /// device pixels (R2).
  [[nodiscard]] std::optional<AreaView> ShownArea(NodeId id, double width,
                                                  double height,
                                                  std::int64_t now,
                                                  const Styling &styling);
  /// How the scroller of node `id` shows at `now`: its offset, its bars'
  /// opacities and its thumb's state, and an area's content. None when the
  /// node has no scroller.
  [[nodiscard]] std::optional<ScrollShown> ShownScroll(NodeId id,
                                                       std::int64_t now) const;
  /// How one of the node's scrollers shows at `now`.
  [[nodiscard]] ScrollAxisShown ShownAxis(NodeId id, ScrollAxis axis,
                                          const Scroller &scroller,
                                          std::int64_t now) const;
  /// The areas the commit changed: a set resets the editor, the layout and
  /// the scroll; one gone or disabled lets go of its press.
  void NoteAreas(const ChangedWindow &changed, std::int64_t now);
  /// An area whose text, caret or anchor the toolkit changed.
  void NoteAreaChange(NodeId node, const AreaProps &props, AreaState &state,
                      std::int64_t now);
  /// Scrolls each area whose held press is outside its lines and due (R6).
  void AutoScrollAreas(std::int64_t now);
  /// The focused area, once it has an editor.
  [[nodiscard]] const AreaState *FocusedArea() const;

  Interaction interaction_;
  std::map<NodeId, GridState> grids_;
  std::vector<protocol::app::GridPointer> grid_pointers_;
  std::map<NodeId, AreaState> areas_;
  std::vector<protocol::app::TextViewport> text_viewports_;
  std::vector<protocol::app::TextFocus> area_focus_;
  std::vector<protocol::app::Region> events_;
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
  /// The focus moves of the commits not yet applied, in order.
  std::vector<FocusMove> focus_moves_;
  std::vector<std::pair<NodeId, std::uint32_t>> scroll_requests_;
  std::vector<FieldFocus> field_focus_;
  std::vector<protocol::app::TextPointer> text_pointers_;
  std::vector<protocol::app::BoxPointer> box_pointers_;
  /// A field's drawing, the text the scene last saw of the field, whether the
  /// app set a different text since the last frame (R35), and the caret and
  /// anchor the drawing was last given from the field's props (file-tracking
  /// R39).
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain record that the scene alone reads.
  struct FieldState {
    /// A drawing of the field `props`, its caret and selection the props'
    /// (which are the ones seen).
    explicit FieldState(const FieldProps &props)
        : drawing(props.text.size()),
          text(props.text),
          caret(props.caret),
          anchor(props.anchor) {
      drawing.Select(caret, anchor);
    }
    FieldDrawing drawing;
    std::string text;
    bool set_by_app = false;
    std::size_t caret;
    std::size_t anchor;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)
  /// One drawing for each field that has been pressed or focused, by its
  /// node.
  std::map<NodeId, FieldState> field_states_;
  /// One scroller for each scroll or list of the tree, by the node, and the
  /// scroll that a finger's gesture is moving, until it lifts.
  std::map<NodeId, Scroller> scrollers_;
  /// The scroller across of each two-way view, whose one in `scrollers_` goes
  /// down (R20).
  std::map<NodeId, Scroller> across_;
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
