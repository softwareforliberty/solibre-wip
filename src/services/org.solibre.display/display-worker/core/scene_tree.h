// The worker's scene trees: one tree per window with a pending copy that the
// app's messages change and a committed copy that is drawn (R24), the rules
// of [Tree rules] and the counts of [Limits]. A node keeps what the app said,
// parsed once, and nothing laid out. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_TREE_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_TREE_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "app_role.h"
#include "grid_cells.h"
#include "menu_list.h"
#include "pop_up_menu.h"
#include "protocol/app.h"
#include "scene/grid_geometry.h"
#include "scene/menus.h"
#include "scene/rules.h"
#include "scene/text_rope.h"
#include "scene/values.h"

namespace solibre::display {

using WindowId = std::uint32_t;
using NodeId = std::uint32_t;

/// A surface's pixels, `pixel_width` by `pixel_height` with no padding, which
/// the worker copied out of the app's memfd.
using SurfacePixels = std::shared_ptr<const std::vector<std::uint32_t>>;

/// An opacity of 255: the node draws as it is.
inline constexpr std::uint8_t kFullOpacity = 255;

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// The properties below are plain values that the tree's owner and the drawing
// read.

/// The common and item properties of every kind ([Scene nodes], [Layout
/// properties]). A length of -1 is `auto` (`width`, `height`) or `none`
/// (`max-`).
struct Item {
  std::string role;
  std::string label;
  std::uint8_t opacity = kFullOpacity;
  scene::Offset offset_x;
  scene::Offset offset_y;
  int x = 0;
  int y = 0;
  int width = -1;
  int height = -1;
  int min_width = 0;
  int min_height = 0;
  int max_width = scene::kNoMaximum;
  int max_height = scene::kNoMaximum;
  std::uint16_t grow = 0;
  std::uint16_t shrink = 1;
  protocol::app::AlignSelf align_self = protocol::app::AlignSelf::kAuto;
  /// The node's own enabled setting (toolkit-polish R1): the one copy, read
  /// through `OwnEnabled` alone (ADR 0037).
  bool enabled = true;
  /// Whether the node's inner selection is its focus indicator, so it draws
  /// no ring (R24).
  bool selection_focus = false;
  /// Whether the node draws a focus ring while it is focused (R55).
  bool focus_ring = true;
  /// Whether the node is out of its parent's flow, at a corner of it (R27).
  protocol::app::Overlay overlay = protocol::app::Overlay::kNone;
  friend bool operator==(const Item &, const Item &) = default;
};

/// A container's padding, each side a theme name or a number of units.
struct Padding {
  scene::Quantity top;
  scene::Quantity right;
  scene::Quantity bottom;
  scene::Quantity left;
  friend bool operator==(const Padding &, const Padding &) = default;
};

/// The corners of a box that take its radius (toolkit-polish R53), decoded
/// once from the wire's bits: top-left 1, top-right 2, bottom-right 4,
/// bottom-left 8. All four until set.
struct BoxCorners {
  bool top_left = true;
  bool top_right = true;
  bool bottom_right = true;
  bool bottom_left = true;
  friend bool operator==(const BoxCorners &, const BoxCorners &) = default;
};

/// The edges of a box that carry its border (R53), decoded once from the
/// wire's bits: top 1, right 2, bottom 4, left 8. All four until set.
struct BoxEdges {
  bool top = true;
  bool right = true;
  bool bottom = true;
  bool left = true;
  friend bool operator==(const BoxEdges &, const BoxEdges &) = default;
};

/// What a container draws and pads: the colours and the radius stay text for
/// the theme to resolve ([Tokens]).
struct Container {
  std::string fill;
  std::string border;
  std::uint8_t border_width = 0;
  std::string radius;
  BoxCorners radius_corners;
  BoxEdges border_edges;
  bool clip = false;
  Padding padding;
  friend bool operator==(const Container &, const Container &) = default;
};

/// A box's, and a button's, flexible layout.
struct Flex {
  protocol::app::Direction direction = protocol::app::Direction::kNone;
  protocol::app::Justify justify = protocol::app::Justify::kStart;
  protocol::app::Align align = protocol::app::Align::kStart;
  scene::Quantity gap;
  friend bool operator==(const Flex &, const Flex &) = default;
};

struct BoxProps {
  Container container;
  Flex flex;
  /// Whether the box and everything in it has no box, draws nothing and takes
  /// no press and no focus (R70).
  bool hidden = false;
  /// A control inside the box that is the box's one Tab stop, or -1
  /// (toolkit-showcase R4).
  std::int32_t focus_stop = -1;
  /// Whether the worker reports the box's size as `box-sized` (R21).
  bool report_size = false;
  /// The buttons whose presses on the box are reported (left 1, right 2,
  /// middle 4; 0 takes none), and which of its drags are kept while the app
  /// can't take messages.
  std::uint8_t pointer_buttons = 0;
  protocol::app::KeepDrags keep_drags = protocol::app::KeepDrags::kNewest;
  /// Whether the box is a control: a Tab stop, whose states its contents
  /// show. A box inside it with `takes_ring` draws its focus ring.
  bool focusable = false;
  bool takes_ring = false;
  friend bool operator==(const BoxProps &, const BoxProps &) = default;
};
struct ButtonProps {
  Container container;
  Flex flex;
  /// The app asked to hear the pointer come and go (desktop R26).
  bool hover_events = false;
  friend bool operator==(const ButtonProps &, const ButtonProps &) = default;
};
struct ScrollProps {
  Container container;
  /// Which ways it scrolls, and whether a change of its content's size keeps
  /// the point at the view's center (R20, R23).
  protocol::app::ScrollAxes axes = protocol::app::ScrollAxes::kVertical;
  bool keep_center = false;
  friend bool operator==(const ScrollProps &, const ScrollProps &) = default;
};
struct ListProps {
  Container container;
  std::uint32_t rows = 0;
  int row_height = 1;
  friend bool operator==(const ListProps &, const ListProps &) = default;
};
struct TextProps {
  std::string text;
  std::string font;
  std::string colour;
  protocol::app::TextAlign align = protocol::app::TextAlign::kStart;
  protocol::app::TextWrap wrap = protocol::app::TextWrap::kNone;
  std::uint16_t max_lines = 0;
  protocol::app::Overflow overflow = protocol::app::Overflow::kClip;
  /// The control the text names, or -1 (toolkit-polish R15).
  std::int32_t label_for = -1;
  friend bool operator==(const TextProps &, const TextProps &) = default;
};
struct FieldProps {
  Container container;
  std::string text;
  std::string placeholder;
  std::string font;
  std::string colour;
  std::uint16_t max_length = 1;
  /// Whether the field may take its window's first focus (files-app R42).
  bool first_focus = true;
  /// The caret and the end of the selection that stays put, as bytes of the
  /// text, which the toolkit sends with the text (file-tracking R39). Both are
  /// on character boundaries of the text, and at its end for a text a
  /// `set-field` set.
  std::size_t caret = 0;
  std::size_t anchor = 0;
  friend bool operator==(const FieldProps &, const FieldProps &) = default;
};
/// A text area's text in memory the worker maps and never copies: `keeper`
/// keeps the mapping, which `bytes` lies in, alive (R10).
struct MappedText {
  std::shared_ptr<const void> keeper;
  std::string_view bytes;
  friend bool operator==(const MappedText &, const MappedText &) = default;
};

/// What the worker answers the app of a text it was sent of `serial` that the
/// commit tells it: `area-set` for the app's set, or `area-refused` for a set
/// or a change the worker could not hold for want of memory (file-tracking
/// R40).
struct SetAnswer {
  std::uint32_t serial = 0;
  std::optional<protocol::app::AreaRefusal> refusal;
  friend bool operator==(const SetAnswer &, const SetAnswer &) = default;
};

/// A text area: the look of a field, and the text it keeps for the app, which
/// the pending and committed copies of the node share (R2); a copy of the
/// node copies no text.
struct AreaProps {
  Container container;
  scene::TextRope text;
  /// The serial of the text the toolkit sent last and the worker applied; 0
  /// before any (file-tracking R40).
  std::uint32_t serial = 0;
  /// The caret and the end of the selection that stays put, as bytes of the
  /// text, on character boundaries of it; at its end after a set.
  std::size_t caret = 0;
  std::size_t anchor = 0;
  std::string font;
  std::string colour;
  /// What the commit answers of the texts sent since the last one, in the
  /// pending copy alone.
  std::vector<SetAnswer> answers;
  /// How many sets the text has had, which a commit reports as a change of
  /// the text even when a set leaves it equal (R10).
  std::uint32_t sets = 0;
  friend bool operator==(const AreaProps &, const AreaProps &) = default;
};
/// A switch: whether it is on, and the serial of its latest flip, 0 before
/// any (R13).
struct SwitchProps {
  bool on = false;
  std::uint32_t serial = 0;
  friend bool operator==(const SwitchProps &, const SwitchProps &) = default;
};
/// A checkbox or a radio option: a container with its text, its look, its
/// state, and the serial of its latest change, 0 before any (toolkit-showcase
/// R22, R23).
struct ChoiceProps {
  Container container;
  Flex flex;
  protocol::app::ChoiceShape shape = protocol::app::ChoiceShape::kBox;
  protocol::app::ChoiceState state = protocol::app::ChoiceState::kOff;
  std::uint32_t serial = 0;
  friend bool operator==(const ChoiceProps &, const ChoiceProps &) = default;
};
/// The divider between a split view's panes (toolkit-showcase R9): the
/// sibling box it sizes, that box's width in units and the range the width
/// is held within, and the serial of its latest change, 0 before any.
struct DividerProps {
  NodeId pane = 0;
  int width = 0;
  int min = 0;
  int max = 0;
  std::uint32_t serial = 0;
  friend bool operator==(const DividerProps &, const DividerProps &) = default;
};
/// One of the app's grid calls on a node, kept until the commit and given to
/// the window in the order the app made them (R34).
struct GridCall {
  enum class Kind : std::uint8_t {
    kSelect,
    kOpen,
    kEnd,
    /// The pending text to draw, or none (`grid-draw-pending`).
    kPending,
    /// A commit's text to draw on `cell` (`grid-draw-commit`).
    kCommit
  };
  Kind kind = Kind::kSelect;
  scene::CellPos cell;
  /// An `open-edit`'s field node and text, a pending or commit text.
  NodeId field = 0;
  std::string text;
  /// A pending text draws (false drops it), in place of the cell's text, in
  /// the linked field; a commit follows the cell's input.
  bool present = false;
  bool by_typing = false;
  bool in_linked_field = false;
  bool after_input = false;
  friend bool operator==(const GridCall &, const GridCall &) = default;
};

/// A grid: its look, its size and its linked field, and its cells, which the
/// pending and committed copies of the node share: `SceneTrees` makes them with
/// its allocator, keeps a transaction's cell sets in `group` as they arrive,
/// and changes `cells` only at the commit (R33). The selection and the edit are
/// the window's own.
struct GridProps {
  Container container;
  std::uint32_t rows = 1;
  std::uint32_t columns = 1;
  /// The grid's linked field, a `field` node of its window, or -1.
  std::int64_t linked_field = -1;
  std::shared_ptr<GridCells> cells;
  std::shared_ptr<GridGroup> group;
  /// How many cell groups have been applied, so a commit reports the grid as
  /// changed.
  std::uint32_t sets = 0;
  /// Since the last commit, in the pending copy alone: the smallest size the
  /// grid had, which the table is cut to first; whether a `set-cells` came;
  /// and the app's calls in order.
  std::uint32_t cut_rows = std::numeric_limits<std::uint32_t>::max();
  std::uint32_t cut_columns = std::numeric_limits<std::uint32_t>::max();
  bool set_received = false;
  std::vector<GridCall> calls;
  friend bool operator==(const GridProps &, const GridProps &) = default;
};
struct SurfaceProps {
  SurfacePixels pixels;
  int pixel_width = 0;
  int pixel_height = 0;
  /// Premultiplied ARGB8888 pixels, not XRGB8888 (desktop R41).
  bool alpha = false;
  friend bool operator==(const SurfaceProps &, const SurfaceProps &) = default;
};
struct RegionProps {
  friend bool operator==(const RegionProps &, const RegionProps &) = default;
};

/// The properties of a node's kind.
using Props =
    std::variant<BoxProps, ButtonProps, ScrollProps, ListProps, TextProps,
                 FieldProps, AreaProps, SwitchProps, ChoiceProps, DividerProps,
                 GridProps, SurfaceProps, RegionProps>;

/// A transition of one property (`set-transition`): its duration and easing.
struct Transition {
  scene::Quantity duration;
  protocol::app::Easing easing = protocol::app::Easing::kLinear;
  friend bool operator==(const Transition &, const Transition &) = default;
};

/// An animation of one property (`animate`), its ends parsed.
struct Animation {
  scene::AnimatedValue from;
  scene::AnimatedValue to;
  scene::Quantity duration;
  protocol::app::Easing easing = protocol::app::Easing::kLinear;
  std::uint16_t repeat = 0;
  bool alternate = false;
  friend bool operator==(const Animation &, const Animation &) = default;
};

/// A node's tooltip (toolkit-showcase R47): its text, and `beside`, the node
/// whose trailing edge the tooltip sits after, or -1 for below the node.
struct TooltipText {
  std::string text;
  std::int32_t beside = -1;
  friend bool operator==(const TooltipText &, const TooltipText &) = default;
};

/// A node of any kind: the common `Item`, the properties of its kind, and its
/// place in the tree. Nothing laid out, and no worker state.
struct Node {
  protocol::app::NodeKind kind = protocol::app::NodeKind::kBox;
  NodeId parent = 0;
  /// A list row's index, under a list.
  std::uint32_t row = 0;
  Item item;
  Props props;
  /// The tooltip the app set, if any (toolkit-showcase R47).
  std::optional<TooltipText> tooltip;
  /// A container's children, in drawing order.
  std::vector<NodeId> children;
  std::map<protocol::app::Property, Transition> transitions;
  std::map<protocol::app::Property, Animation> animations;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The nodes of one window. Node 0, the content box, is always there.
class Tree {
 public:
  Tree(int width, int height);

  [[nodiscard]] int Width() const { return width_; }
  [[nodiscard]] int Height() const { return height_; }
  [[nodiscard]] std::size_t Size() const { return nodes_.size(); }
  [[nodiscard]] const Node *Find(NodeId id) const;
  /// The node and every node below it, parents before children.
  [[nodiscard]] std::vector<NodeId> Subtree(NodeId id) const;
  /// How far below node 0 the node is: 0 for node 0, 1 for its children.
  [[nodiscard]] int DepthOf(NodeId id) const;
  /// Every node's id, ascending.
  [[nodiscard]] std::vector<NodeId> Ids() const;

 private:
  friend class SceneTrees;

  Node *Mutable(NodeId id);

  int width_;
  int height_;
  std::map<NodeId, Node> nodes_;
};

/// A window as the app made it.
struct Window {
  std::string title;
  Tree tree;
  int min_width = 0;
  int min_height = 0;
  bool resizable = false;
  /// A desktop window's kind and place (desktop R35), and the node of the bar
  /// a `menu` is anchored to, or -1.
  protocol::app::WindowKind kind = protocol::app::WindowKind::kNormal;
  int x = 0;
  int y = 0;
  int anchor = -1;
  /// The title-bar buttons, 1 close, 2 minimize and 4 zoom (R10), and the
  /// window this one is kept above, or 0 for none (R12).
  std::uint8_t buttons = 1;
  WindowId owner = 0;
  /// An app's pop-up menu, which the worker builds (R24): it is a window of its
  /// own, owned by the window it is shown in, that the app asks to close only
  /// by closing the pop-up.
  bool pop_up = false;
  /// Whether the worker builds the tree from `items`, a pop-up's or a desktop
  /// `menu`'s, so that no node message of the app may name it (ADR 0027).
  bool built = false;
  /// The window a `menu`'s submenu opens in, which the app reserved (R36), or
  /// 0 for none.
  WindowId submenu_window = 0;
};

/// A property that has a transition and changed: its value before the commit.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the commit's reader takes.
struct OldValue {
  protocol::app::Property property = protocol::app::Property::kFill;
  scene::AnimatedValue value;
};

/// What a commit changed in one node.
struct NodeChange {
  NodeId node = 0;
  /// Added, removed, moved to another parent or among its siblings.
  bool structure = false;
  /// A size, a place, an offset, a padding or a flex property.
  bool layout = false;
  /// A colour, an opacity, a clip, pixels or a state.
  bool paint = false;
  /// A text, a placeholder or a font.
  bool text = false;
  /// Its `clip` changed, so what lies below it is re-clipped.
  bool reclips = false;
  /// The old value of each property with a transition that changed.
  std::vector<OldValue> old_values;
  /// The properties an `animate` started, or a `stop-animation` stopped.
  std::vector<protocol::app::Property> started;
  std::vector<protocol::app::Property> stopped;
};

/// Whether the node is a box set `hidden`: it and everything in it has no
/// box, draws nothing and takes no press and no focus (R70).
[[nodiscard]] bool IsHidden(const Node &node);

/// Whether `node` is in the tree and below `box`, at any depth.
[[nodiscard]] bool IsBelow(const Tree &tree, NodeId node, NodeId box);

/// Whether the node, or any node above it, is hidden.
[[nodiscard]] bool IsHiddenIn(const Tree &tree, NodeId id);

/// Whether a node's own setting is enabled: its item's, the one copy of the
/// setting, which no other reader of the worker's core touches (ADR 0037).
[[nodiscard]] bool OwnEnabled(const Node &node);

/// Whether the node is in the tree, and it and every node above it are
/// enabled (toolkit-polish R2).
[[nodiscard]] bool IsEnabledIn(const Tree &tree, NodeId id);

/// The control the text `label` names, if the label is a linked text and the
/// control is in the tree and no text; none otherwise, and never an error
/// (toolkit-polish R15, R19).
[[nodiscard]] std::optional<NodeId> LinkedControl(const Tree &tree,
                                                  NodeId label);

/// The container a node draws and pads, if its kind is one.
[[nodiscard]] const Container *ContainerOf(const Node &node);

/// The radio group of a node (toolkit-showcase R23): its parent's radio
/// `choice` children in order, or nothing when the node is no radio option.
[[nodiscard]] std::vector<NodeId> RadioGroupOf(const Tree &tree, NodeId id);

/// Whether the node is a container's frame: node 0, a scroll or a list, from
/// whose top-left its children's boxes are.
[[nodiscard]] bool IsFrame(NodeId id, const Node &node);

/// A window the commit shows for the first time.
struct NewWindow {
  WindowId id = 0;
  std::string title;
  int width = 0;
  int height = 0;
  int min_width = 0;
  int min_height = 0;
  bool resizable = false;
};

/// The nodes of a window already shown that the commit changed.
struct ChangedWindow {
  WindowId id = 0;
  std::vector<NodeChange> nodes;
  /// The nodes the commit removed, one added again under the same id
  /// included, which `nodes` may not show.
  std::set<NodeId> removed;
};

/// What a commit decided of a text area's `set-area-text`: the set, or why it
/// was refused (R10).
struct AreaAnswer {
  WindowId window = 0;
  NodeId node = 0;
  /// The serial of the text answered.
  std::uint32_t serial = 0;
  std::optional<protocol::app::AreaRefusal> refusal;
};

/// A window's focus request of the commit: the field to focus, or none for
/// a `clear-focus` (files-app R37, R43).
struct FocusRequest {
  WindowId window = 0;
  std::optional<NodeId> node;
  friend bool operator==(const FocusRequest &, const FocusRequest &) = default;
};

/// A move of the focus inside a group that the commit asks for: `node` takes
/// it if the focus is below `within`, and `reveal` scrolls it into view
/// (controls-state-in-app-part-1 R12).
struct FocusMove {
  WindowId window = 0;
  NodeId within = 0;
  NodeId node = 0;
  bool reveal = true;
  friend bool operator==(const FocusMove &, const FocusMove &) = default;
};

/// A scroll request of the commit: a list's row (files-app R38), or a node
/// inside a scroll to bring to its top (toolkit-showcase R12), when `target`
/// is given.
struct ScrollRequest {
  WindowId window = 0;
  NodeId node = 0;
  std::uint32_t row = 0;
  std::optional<NodeId> target;
  friend bool operator==(const ScrollRequest &,
                         const ScrollRequest &) = default;
};

/// Whether a commit applied the cell sets of a grid.
enum class GridSet : std::uint8_t { kSet, kRefused };

/// What a commit decided of a grid: whether its cell sets were applied, the
/// cells they set, and the app's calls in order.
struct GridAnswer {
  WindowId window = 0;
  NodeId node = 0;
  /// Nothing when no `set-cells` came this transaction.
  std::optional<GridSet> set;
  std::vector<scene::CellPos> cells;
  std::vector<GridCall> calls;
};

/// A choice's change by the worker: its serial and new state.
struct ChoiceChange {
  std::uint32_t serial = 0;
  protocol::app::ChoiceState state = protocol::app::ChoiceState::kOff;
  friend bool operator==(const ChoiceChange &, const ChoiceChange &) = default;
};

/// A divider's change by the worker: its serial and new width in units.
struct DividerChange {
  std::uint32_t serial = 0;
  int width = 0;
  friend bool operator==(const DividerChange &,
                         const DividerChange &) = default;
};

/// What `Commit` made visible, by ascending window id. A window destroyed and
/// created again in one transaction is in both `destroyed` and `created`.
struct CommitResult {
  std::vector<WindowId> destroyed;
  std::vector<NewWindow> created;
  std::vector<ChangedWindow> changed;
  /// The menus of the app, or whether it handles Settings, changed
  /// (desktop R22).
  bool menus = false;
  /// The windows already shown whose title a `set-title` changed, with the
  /// new title (desktop R54).
  std::vector<std::pair<WindowId, std::string>> retitled;
  /// The text areas' sets this commit decided, by window and node.
  std::vector<AreaAnswer> areas;
  /// Each window's last focus request, and each list's last scroll, of the
  /// commit (files-app R39).
  std::vector<FocusRequest> focus;
  std::vector<ScrollRequest> scrolls;
  /// The focus moves of the commit, each window's in the app's order, which
  /// come before its focus request (controls-state-in-app-part-1 R12).
  std::vector<FocusMove> moves;
  /// The grids' cell sets and calls this commit decided, by window and node.
  std::vector<GridAnswer> grids;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The windows' trees, pending and committed.
class SceneTrees {
 public:
  /// The scale that `create-window`'s device-pixel limit is checked at.
  explicit SceneTrees(double scale) : scale_(scale) {}

  /// Sets the scale the next `create-window` is checked at.
  void SetScale(double scale) { scale_ = scale; }

  /// Sets the screen's height, which a menu window's room is cut at (R43);
  /// 0 while not known, which leaves a menu all the room it needs.
  void SetScreenHeight(int height) { screen_height_ = height; }

  /// What the app is, which says whether it may make desktop windows,
  /// which only the desktop may (desktop R34). The role outlives the trees.
  void SetRole(const AppRole &role) { role_ = &role; }

  /// A fitted window's size and place, once it is laid out: its tree and
  /// place in both copies.
  void Fit(WindowId id, int x, int y, int width, int height);

  /// Applies one of the app's scene messages to the pending trees, giving
  /// the problem when it breaks a rule of Tree rules or Limits, which is a
  /// protocol error, and changing nothing. Every rule is tested through
  /// `scene/rules.h`, and every string value is parsed once through
  /// `scene/values.h`. `pixels` are a `set-surface`'s, copied out of its
  /// memfd, and none for one that leaves them out, which keeps the node's.
  [[nodiscard]] std::expected<void, std::string> Apply(
      const protocol::app::FromApp &message, const SurfacePixels &pixels = {},
      const MappedText &text = {});

  /// Makes the ropes of the sets the commit decides through `allocator`,
  /// which outlives the trees.
  void SetRopeAllocator(scene::RopeAllocator &allocator) {
    allocator_ = &allocator;
  }

  /// Gathers the menu lists that follow by `can_hold`, the heap's by
  /// default, which a test gives its own to run out of memory with. Between
  /// two lists only.
  void SetMenuMemory(scene::ItemList::CanHold can_hold) {
    gathering_ = MenuList(can_hold);
  }

  /// Throws away every pending change, and every window created since the
  /// last commit: the pending trees are the committed ones again.
  void DropPending();

  /// Checks the menu calls of the transaction as a whole by the Limits
  /// rules, as the `commit` that ends it needs (desktop R22, R49): a
  /// breach is the problem, and the working copy is the current menus
  /// again.
  [[nodiscard]] std::expected<void, std::string> CheckPendingMenus();

  /// Makes every pending change visible and says what changed.
  [[nodiscard]] CommitResult Commit();

  /// The menus of the app as of the last commit.
  [[nodiscard]] const scene::AppMenus &Menus() const { return menus_; }

  /// The committed window, or nothing.
  [[nodiscard]] const Window *Committed(WindowId id) const;

  /// Makes an app's pop-up menu, the window `id` owned by `owner`, at `x`, `y`
  /// of the owner's content, of no size so that it takes its content's (R24).
  /// It is committed at once, apart from the app's pending changes. A problem
  /// when `id` is in use or the app holds the most windows.
  [[nodiscard]] std::expected<void, std::string> CreatePopUp(WindowId id,
                                                             WindowId owner,
                                                             int x, int y,
                                                             PopUpMenu menu);

  /// Makes the submenu window `id` of a menu window, which owns it: a `menu`
  /// window of no size, built from `menu`, committed at once and placed by the
  /// worker (R36).
  [[nodiscard]] std::expected<void, std::string> CreateSubmenu(WindowId id,
                                                               WindowId owner,
                                                               PopUpMenu menu);

  /// The menu of a committed window the worker built: a pop-up, or a `menu`
  /// window made from items. Nothing for any other window.
  [[nodiscard]] const PopUpMenu *MenuOf(WindowId id) const;

  /// As `MenuOf`, which the worker scrolls (R43).
  [[nodiscard]] PopUpMenu *ScrollableMenuOf(WindowId id);

  /// When a menu's next scroll step is due; nothing when none is.
  [[nodiscard]] std::optional<std::int64_t> MenuDeadline() const;

  /// Takes the scroll step each menu has due at `now`, and gives the menus
  /// that are to be built again.
  [[nodiscard]] std::vector<WindowId> StepMenus(std::int64_t now);

  /// Builds the committed menu `id` again, from the items its scroll shows,
  /// in the window's pending tree, for the next commit. Nothing for a window
  /// that is no menu.
  std::expected<void, std::string> RebuildMenu(WindowId id);

  /// Makes the rebuilt menu window `id` visible and nothing else: the app's
  /// other pending changes wait for its own commit (R24).
  [[nodiscard]] CommitResult CommitMenu(WindowId id);

  /// Drops a window of the worker's own making, pending and committed, as the
  /// app's next commit would a destroyed one.
  void Discard(WindowId id);

  /// An animation that ended: dropped from the pending and committed copies,
  /// so the window's count is the running count (Limits).
  void EndAnimation(WindowId window, NodeId node,
                    protocol::app::Property property);

  /// The text of the committed text area, which is empty when the window or
  /// node isn't one (R2).
  [[nodiscard]] const scene::TextRope &Text(WindowId window, NodeId node) const;

  /// The worker's flip of a switch (system-settings R12): its `on` turned
  /// over in the pending and committed copies so a commit never loses it. It
  /// gives the flip's serial, numbered from 1, or nothing when the window or
  /// node isn't a switch.
  [[nodiscard]] std::optional<std::uint32_t> Flip(WindowId window, NodeId node);
  /// The worker's change of a checkbox or radio option at once
  /// (toolkit-showcase R22, R23): a box goes off or mixed to on and on to
  /// off; a radio option goes on and turns the others of its group off, the
  /// group sharing one serial. Both copies change. It gives the new serial
  /// and state, or nothing when the node isn't an enabled choice, or is a
  /// radio option that is on already.
  [[nodiscard]] std::optional<ChoiceChange> Choose(WindowId window,
                                                   NodeId node);
  /// The worker's move of a divider at once (toolkit-showcase R9): its pane's
  /// width set to `width`, held within the divider's range, in the pending
  /// and committed copies. It gives the new serial and width, or nothing when
  /// the node isn't an enabled divider.
  [[nodiscard]] std::optional<DividerChange> Divide(WindowId window,
                                                    NodeId node, int width);

 private:
  /// A window being changed: its tree, whether it was created since the
  /// last commit, the nodes touched since and what it holds.
  struct Pending {
    Window window;
    bool fresh = false;
    std::set<NodeId> touched;
    /// The nodes removed since the last commit.
    std::set<NodeId> removed;
    /// The (node, property) pairs the app sent an `animate` or a
    /// `stop-animation` for since the last commit.
    std::set<std::pair<NodeId, protocol::app::Property>> motion_sent;
    scene::WindowCounts counts;
    /// The window's last focus request since the last commit, whose node is
    /// empty for a clear, and each list's last scroll row (files-app R39).
    std::optional<std::optional<NodeId>> focus;
    std::map<NodeId, ScrollRequest> scrolls;
    /// The window's focus moves since the last commit, in order.
    std::vector<FocusMove> moves;
  };

  /// What each of the app's messages does to the pending trees.
  std::expected<void, std::string> Handle(
      const protocol::app::CreateWindow &message);
  /// What is wrong with a window's panel kind and owner, when something is
  /// (R14).
  /// Builds the tree of a window from the menu: the worker's own messages.
  [[nodiscard]] std::expected<void, std::string> BuildMenu(WindowId window,
                                                           PopUpMenu menu);
  /// Gives a menu window's menu the room it has on the screen (R43).
  void FitToScreen(PopUpMenu &menu,
                   const protocol::app::CreateWindow &message) const;
  [[nodiscard]] std::optional<std::string> SizeProblem(
      const protocol::app::CreateWindow &message) const;
  [[nodiscard]] std::optional<std::string> OptionsProblem(
      const protocol::app::CreateWindow &message,
      const std::vector<scene::MenuItemSpec> &items) const;
  /// Makes the window, a menu window with its whole list of `items`.
  [[nodiscard]] std::expected<void, std::string> Create(
      const protocol::app::CreateWindow &message,
      std::vector<scene::MenuItemSpec> items);
  /// A list's batches and its end (R42).
  std::expected<void, std::string> Handle(
      const protocol::app::MenuItems &message);
  std::expected<void, std::string> Handle(
      const protocol::app::MenuItemsEnd &message);
  [[nodiscard]] std::expected<void, std::string> SetSubmenu(
      const protocol::app::MenuItemsEnd &end,
      std::optional<std::vector<scene::MenuItemSpec>> items);
  [[nodiscard]] static Window BuiltWindow(protocol::app::WindowKind kind,
                                          WindowId owner, int x, int y);
  [[nodiscard]] std::expected<void, std::string> CreateBuilt(WindowId id,
                                                             Window window,
                                                             PopUpMenu menu);
  [[nodiscard]] std::expected<void, std::string> SetWindowSubmenu(
      const protocol::app::MenuItemsEnd &end,
      std::optional<std::vector<scene::MenuItemSpec>> items);
  /// The window's owner, or 0 for none.
  [[nodiscard]] static WindowId OwnerOf(
      const protocol::app::CreateWindow &message);
  /// What is wrong with a window of a desktop kind, when something is.
  [[nodiscard]] std::optional<std::string> DesktopWindowProblem(
      const protocol::app::CreateWindow &message) const;
  /// What is wrong with the anchor of a window of a desktop kind.
  [[nodiscard]] std::optional<std::string> AnchorProblem(
      const protocol::app::CreateWindow &message) const;
  /// Makes the pending changes of a window committed before visible.
  void CommitKept(WindowId id, Pending &pending, CommitResult &result);
  std::expected<void, std::string> Handle(
      const protocol::app::DestroyWindow &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetTitle &message);
  std::expected<void, std::string> Handle(
      const protocol::app::NodeAdd &message);
  std::expected<void, std::string> Handle(
      const protocol::app::NodeRemove &message);
  std::expected<void, std::string> Handle(const protocol::app::SetBox &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetButton &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetChoice &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetScroll &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetList &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetText &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetField &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetSwitch &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetTextArea &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetRegion &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetSurface &message, const SurfacePixels &pixels);
  std::expected<void, std::string> Handle(
      const protocol::app::SetAreaText &message, const MappedText &text);
  /// An area's change and caret move, applied as `DrawnText` takes them
  /// (file-tracking R40).
  std::expected<void, std::string> Handle(
      const protocol::app::ChangeAreaText &message, const MappedText &text);
  std::expected<void, std::string> Handle(
      const protocol::app::SetCaret &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetGrid &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetCells &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SelectCell &message);
  std::expected<void, std::string> Handle(
      const protocol::app::OpenEdit &message);
  std::expected<void, std::string> Handle(
      const protocol::app::EndEdit &message);
  std::expected<void, std::string> Handle(
      const protocol::app::GridDrawPending &message);
  std::expected<void, std::string> Handle(
      const protocol::app::GridDrawCommit &message);
  /// Runs `use` on the pending grid `node` of `window`, or gives the problem
  /// with it.
  template <typename Use>
  std::expected<void, std::string> WithGrid(WindowId window, NodeId node,
                                            Use use);
  /// What is wrong with a node as a grid's linked field or cell editor, when
  /// something is: it is a `field` of the pending tree of the window.
  [[nodiscard]] std::optional<std::string> FieldProblem(WindowId window,
                                                        NodeId node);
  /// Applies each grid's group, cut and calls, and answers them (R33, R34).
  void DecideGrids(CommitResult &result);
  /// The commit of one grid, nothing when it had nothing to decide.
  [[nodiscard]] static std::optional<GridAnswer> DecideGrid(GridProps &grid);
  /// Decides each pending set against the serial as it stands now (R10).
  void DecideSets(CommitResult &result);
  std::expected<void, std::string> Handle(
      const protocol::app::SetTransition &message);
  std::expected<void, std::string> Handle(
      const protocol::app::Animate &message);
  std::expected<void, std::string> Handle(
      const protocol::app::StopAnimation &message);
  /// The menu calls change the working copy of the menus as they come,
  /// the index of a `set-menu` checked against the count alone, so the
  /// copy never holds more than 8 menus; the rest is left to
  /// `CheckPendingMenus` (desktop R22).
  std::expected<void, std::string> Handle(
      const protocol::app::SetMenu &message);
  std::expected<void, std::string> Handle(
      const protocol::app::RemoveMenu &message);
  std::expected<void, std::string> Handle(const protocol::app::SetApp &message);
  std::expected<void, std::string> Handle(
      const protocol::app::FocusField &message);
  /// A field's whole text with its caret and anchor, checked as `DrawnText`
  /// takes it and by the field's `max-length`: the field has them at the next
  /// commit.
  std::expected<void, std::string> Handle(
      const protocol::app::SetFieldText &message);
  std::expected<void, std::string> Handle(
      const protocol::app::ClearFocus &message);
  std::expected<void, std::string> Handle(
      const protocol::app::ScrollToRow &message);
  std::expected<void, std::string> Handle(
      const protocol::app::ScrollTo &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetTooltip &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetDivider &message);
  template <typename Other>
  std::expected<void, std::string> Handle(const Other &message);

  /// The pending window with that id.
  std::expected<Pending *, std::string> PendingOf(WindowId window);

  /// Counts the text of `node`, in the pending `window`, as `after` bytes
  /// instead of what it holds, or says the window has no room for it.
  std::expected<void, std::string> ChargeText(WindowId window, const Node &node,
                                              std::size_t after);

  /// The pending node of that kind, marked touched.
  std::expected<Node *, std::string> Target(WindowId window, NodeId node,
                                            protocol::app::NodeKind kind);

  /// The props of the pending text area, marked touched.
  std::expected<AreaProps *, std::string> AreaTarget(WindowId window,
                                                     NodeId node);

  /// The pending node of any kind, marked touched.
  std::expected<Node *, std::string> TargetAny(WindowId window, NodeId node);

  /// What `Handle` does with the pending node of any kind and a duration's text
  /// parsed.
  using WithDuration = std::function<std::expected<void, std::string>(
      Node &target, const scene::Quantity &duration)>;

  /// Runs `then` on the pending node of any kind and the duration's text
  /// parsed, or gives the first error: the target's before the duration's.
  std::expected<void, std::string> TargetAndDuration(WindowId window,
                                                     NodeId node,
                                                     const std::string &text,
                                                     const WithDuration &then);

  /// A window's size in device pixels at the scale.
  [[nodiscard]] std::int64_t DevicePixelsOf(int width, int height) const;

  double scale_;
  int screen_height_ = 0;
  scene::RopeAllocator *allocator_ = &scene::DefaultRopeAllocator();
  const AppRole *role_ = nullptr;
  /// Whether the messages being applied are the worker's own, which may name a
  /// built window.
  bool building_ = false;
  /// The menu of each window built from items, by window.
  std::map<WindowId, PopUpMenu> built_menus_;
  /// Changes applied since the last commit.
  std::size_t changes_ = 0;
  std::map<WindowId, Pending> pending_;
  std::map<WindowId, Window> committed_;
  /// The menus of the app now, and the working copy the transaction
  /// changes.
  scene::AppMenus menus_;
  scene::AppMenus pending_menus_;
  /// The list of a menu or a menu window now gathering, and the begin it
  /// belongs to (R42): a `set-menu` or a menu window's `create-window`.
  MenuList gathering_;
  std::optional<protocol::app::SetMenu> held_menu_;
  std::optional<protocol::app::CreateWindow> held_window_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_TREE_H_
