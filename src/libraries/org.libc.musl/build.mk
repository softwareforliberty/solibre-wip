# musl's build settings (R9, R14): variables only, no rules. The Makefile
# includes this after paths.mk, and defines MUSL_PREFIX and MUSL_SYSLIBDIR.

# The loader's folder is <bundle>/<abi major> (R17).
MUSL_ABI_MAJOR := 1

# configure writes the loader's path into the compiler wrapper it installs,
# which links Bash and toybox with that path as their program interpreter
# (R12). The static library is not needed.
MUSL_CONFIGURE_ARGS = CC=$(CC) --prefix=$(MUSL_PREFIX) \
    --syslibdir=$(MUSL_SYSLIBDIR) --disable-static
