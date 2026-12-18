// A compile-fail probe: each function drops the answer of one module_surface
// call, which must not compile while warnings are errors. sdk/CMakeLists.txt
// builds it once per macro and expects the compiler's unused-result warning.
#include <phalanx/module.hpp>

#if defined(PHALANX_PROBE_OBSERVE)
void drop_observe(const phalanx::module_surface& surface, const phalanx_observer_decl& observer) {
    surface.observe(observer);
}
#elif defined(PHALANX_PROBE_SUBMIT)
void drop_submit(const phalanx::module_surface& surface) { surface.submit("/a"); }
#endif
