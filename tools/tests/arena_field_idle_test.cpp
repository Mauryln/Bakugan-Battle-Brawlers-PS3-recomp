#include "plugins/arena_continua/arena_field_idle.hpp"

#include <cmath>
#include <cstdio>
#include <limits>

using arena31::idle::Metadata;

namespace {
bool require(bool ok, const char* what) {
    if (!ok)
        std::fprintf(stderr, "FAIL: %s\n", what);
    return ok;
}
} // namespace

int main() {
    bool ok = true;
    ok &= require(arena31::idle::remap(3) == 4, "Ventus remaps to 4");
    ok &= require(arena31::idle::remap(1) == 5, "Pyrus remaps to 5");
    ok &= require(arena31::idle::remap(7) == 3, "other fields keep 3");

    const Metadata komba_ventus{3, 4, 30, 74};
    ok &= require(arena31::idle::alternate(komba_ventus, 4, 31, true), "Komba Ventus frame 31");
    ok &= require(arena31::idle::alternate(komba_ventus, 4, 30, true), "lower bound inclusive");
    ok &= require(arena31::idle::alternate(komba_ventus, 4, 74, true), "upper bound inclusive");
    ok &= require(!arena31::idle::alternate(komba_ventus, 4, 29, true), "below range");
    ok &= require(!arena31::idle::alternate(komba_ventus, 4, 75, true), "above range");
    ok &= require(!arena31::idle::alternate(komba_ventus, 4, 4, true), "clip 3 rest frame not reused");
    ok &= require(!arena31::idle::alternate(komba_ventus, 4, 31, false), "one-shot rejected");
    ok &= require(!arena31::idle::alternate(komba_ventus, 5, 31, true), "wrong remapped slot");
    ok &= require(!arena31::idle::alternate({1, 4, 30, 74}, 4, 31, true), "Pyrus expects slot 5");
    ok &= require(!arena31::idle::alternate({3, 5, 30, 74}, 5, 31, true), "Ventus expects slot 4");
    ok &= require(!arena31::idle::alternate(komba_ventus, 6, 31, true), "non idle slot");
    ok &= require(!arena31::idle::alternate({3, 4, 74, 30}, 4, 31, true), "reversed range");
    ok &= require(!arena31::idle::alternate({3, 4, 0, 601}, 4, 31, true), "range too long");
    ok &= require(!arena31::idle::alternate(
                      komba_ventus, 4, std::numeric_limits<double>::quiet_NaN(), true),
                  "NaN frame");

    const Metadata mascarado_ventus{3, 4, 10, 70};
    ok &= require(arena31::idle::alternate(mascarado_ventus, 4, 53, true),
                  "per-actor PMT range");
    ok &= require(!arena31::idle::alternate(mascarado_ventus, 4, 80, true),
                  "does not reuse Komba range");

    const Metadata pyrus{1, 5, 25, 60};
    ok &= require(arena31::idle::alternate(pyrus, 5, 30, true), "Pyrus alternate");
    ok &= require(!arena31::idle::alternate(pyrus, 5, 61, true), "Pyrus upper bound");

    const auto back = arena31::idle::restore_alternate(komba_ventus, 4, 31.0, true, true, true);
    ok &= require(back && back->clip == 4 && back->frame == 31.0 && back->loop,
                  "restore captured alternate pose");
    ok &= require(!arena31::idle::restore_alternate(komba_ventus, 4, 31.0, true, false, true),
                  "do not restore for another owner/model/shot");
    ok &= require(!arena31::idle::restore_alternate(komba_ventus, 4, 31.0, true, true, false),
                  "do not overwrite a new native pose");
    ok &= require(!arena31::idle::restore_alternate(komba_ventus, 4, 4.0, true, true, true),
                  "never restore default clip 3 rest frame");
    ok &= require(!arena31::idle::restore_alternate(komba_ventus, 4, 31.0, false, true, true),
                  "alternate restore requires looping capture");

    if (!ok)
        return 1;
    std::printf("Arena field idle test: PASS\n");
    return 0;
}
