// One function object from several, for `std::visit` over a variant.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_OVERLOADED_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_OVERLOADED_H_

namespace solibre::display {

/// The handlers' call operators, as one function object.
template <typename... Handlers>
struct Overloaded : Handlers... {
  using Handlers::operator()...;
};
template <typename... Handlers>
Overloaded(Handlers...) -> Overloaded<Handlers...>;

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_OVERLOADED_H_
