// An app's icon and the tile that holds it (toolkit-parts R29, R30).
#ifndef SOLIBRE_TOOLKIT_APP_ICON_H_
#define SOLIBRE_TOOLKIT_APP_ICON_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <expected>
#include <functional>
#include <memory>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Application;
class Image;

/// The icon of an app, drawn `size` units across: the icon `icon` of the
/// bundle folder `bundle` (its files `icons/<icon>-1x.pam` and
/// `icons/<icon>-2x.pam`, 48 units across as an app's icon is), or, when
/// `icon` is empty or either raster cannot be read, the toolkit's generic app
/// icon. The raster the scale needs is drawn scaled to the size, and again at
/// each change of scale.
class SOLIBRE_TOOLKIT_EXPORT AppIcon final : public Widget {
 public:
  /// The side an icon has unless a size outside `kLeast` to `kMost` is given.
  static constexpr int kDefaultSize = 48;
  /// The least side an icon is drawn, in units.
  static constexpr int kLeast = 16;
  /// The greatest side an icon is drawn, in units.
  static constexpr int kMost = 256;

  /// An icon of the app `application`, which must outlive it and be connected
  /// for the icon to show, `size` units across; a `size` outside 16 to 256
  /// shows it 48 across, as `SetSize` would refuse the other.
  AppIcon(Application &application, const std::string &bundle,
          const std::string &icon, int size = kDefaultSize);
  AppIcon(const AppIcon &) = delete;
  AppIcon &operator=(const AppIcon &) = delete;
  AppIcon(AppIcon &&) = delete;
  AppIcon &operator=(AppIcon &&) = delete;
  /// Takes the icon out of its window.
  ~AppIcon() override;

  /// Draws the icon `size` units across; `Error::kOutOfRange`, changing
  /// nothing, for a `size` outside 16 to 256.
  [[nodiscard]] std::expected<void, Error> SetSize(int size);
  /// The side the icon is drawn, in units.
  [[nodiscard]] int Size() const { return size_; }

 private:
  int size_;
  std::unique_ptr<Image> image_;
};

/// A square button holding an app's icon, as the dock's tiles are: its side
/// the icon's and 8 units, its corners 12 units round, its accessible label
/// the app's name. Its fill is a color role of the theme, `dock.tile` until
/// the app sets another for the app's state, which gives the role's hover and
/// pressed fills too.
class SOLIBRE_TOOLKIT_EXPORT IconTile final : public Widget {
 public:
  /// A tile of the app `name`, whose icon is `icon` of `bundle` (as
  /// `AppIcon` takes them), `icon_size` units across, 16 to 256 (48 for
  /// another).
  IconTile(Application &application, const std::string &bundle,
           const std::string &icon, const std::string &name,
           int icon_size = AppIcon::kDefaultSize);
  IconTile(const IconTile &) = delete;
  IconTile &operator=(const IconTile &) = delete;
  IconTile(IconTile &&) = delete;
  IconTile &operator=(IconTile &&) = delete;
  /// Takes the tile out of its window.
  ~IconTile() override;

  /// Sets the tile's fill, a color role or token of the theme, or `#rrggbb`.
  [[nodiscard]] std::expected<void, Error> SetFill(const std::string &colour);
  /// Sets what runs, on the thread of the event loop, when the tile is
  /// clicked.
  void OnClicked(std::function<void()> handler);

 private:
  std::unique_ptr<AppIcon> icon_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_APP_ICON_H_
