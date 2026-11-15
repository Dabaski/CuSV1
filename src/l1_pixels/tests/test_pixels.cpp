#include <doctest.h>
#include <pixels.h>

TEST_CASE("plane reports its width") {
    pixels::Plane p(8, 4, 4);
    CHECK(p.width() == 8);
}

TEST_CASE("plane stride includes left and right padding") {
    pixels::Plane p(8, 4, 4);
    CHECK(p.stride() == 16);
}

TEST_CASE("plane reports its height") {
    pixels::Plane p(8, 4, 4);
    CHECK(p.height() == 4);
}

TEST_CASE("plane stores a sample at (0,0)") {
    pixels::Plane p(8, 4, 4);
    p.at(0, 0) = 42;
    CHECK(p.at(0, 0) == 42);
}

TEST_CASE("plane round-trips the full padded region incl. top padding rows") {
    pixels::Plane p(8, 4, 4);
    // The full padded region: y in [-4, 7] (4 top + 4 height + 4 bottom),
    // x in [-4, 11]. Writing the TOP padding rows is what discriminates a
    // dropped y+padding row offset: y = -1 then maps to a negative index.
    for (int y = -4; y < 8; ++y) {
        for (int x = -4; x < 12; ++x) {
            p.at(x, y) = static_cast<core::Sample>(((y + 4) * 16 + (x + 4)) & 0xFF);
        }
    }
    bool ok = true;
    for (int y = -4; y < 8; ++y) {
        for (int x = -4; x < 12; ++x) {
            const int expected = ((y + 4) * 16 + (x + 4)) & 0xFF;
            if (p.at(x, y) != expected) ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("plane buffer covers the full padded region (large-padding geometry)") {
    // A buffer-undersize defect cannot be observed through the self-consistent
    // at() map; it is observable only when the writes cross out of the
    // allocation. With padding 4095 the bottom-padding rows start
    // (height+padding) * stride bytes in, i.e. ~33 MB past a ~33 MB
    // allocation, which faults instead of landing in heap slack.
    const int pad = 4095;
    pixels::Plane p(1, 1, pad);
    const int stride = 1 + 2 * pad;
    for (int y = -pad; y < 1 + pad; ++y) {
        for (int x = -pad; x < 1 + pad; ++x) {
            p.at(x, y) = static_cast<core::Sample>(((y + pad) * stride + (x + pad)) & 0xFF);
        }
    }
    bool ok = true;
    for (int y = -pad; y < 1 + pad; ++y) {
        for (int x = -pad; x < 1 + pad; ++x) {
            const int expected = ((y + pad) * stride + (x + pad)) & 0xFF;
            if (p.at(x, y) != expected) ok = false;
        }
    }
    CHECK(ok);
}
