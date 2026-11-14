// The base of a pure interface (a port): polymorphic and never copied or
// moved, which its implementations then need not say.
#ifndef SOLIBRE_DISPLAY_SHARED_INTERFACE_H_
#define SOLIBRE_DISPLAY_SHARED_INTERFACE_H_

namespace solibre::display {

class Interface {
 public:
  virtual ~Interface() = default;
  Interface(const Interface &) = delete;
  Interface &operator=(const Interface &) = delete;
  Interface(Interface &&) = delete;
  Interface &operator=(Interface &&) = delete;

 protected:
  Interface() = default;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SHARED_INTERFACE_H_
