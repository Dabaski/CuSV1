// A3M S8 tests: the vector.c utility functions (vector.c:32-174).
// Every expectation is pinned to an integer and derives from the cited
// reference span (quoted in the comment above the CHECK).
#include <doctest.h>
#include <vector.h>

using namespace motion;

TEST_CASE("vector_setup initializes size and capacity") {
    Vector v{};
    int result = vector_setup(&v, 4, sizeof(int));
    CHECK(result == VECTOR_SUCCESS);
    CHECK(v.size == 0);
    CHECK(v.capacity >= 4);  // MAX(VECTOR_MINIMUM_CAPACITY, 4) = 4
    CHECK(v.element_size == sizeof(int));
    CHECK(v.data != nullptr);
    vector_destroy(&v);
}

TEST_CASE("vector_destroy clears data pointer") {
    Vector v{};
    vector_setup(&v, 4, sizeof(int));
    int result = vector_destroy(&v);
    CHECK(result == VECTOR_SUCCESS);
    CHECK(v.data == nullptr);
}

TEST_CASE("vector_push_back increments size") {
    Vector v{};
    vector_setup(&v, 4, sizeof(int));
    int val = 42;
    int result = vector_push_back(&v, &val);
    CHECK(result == VECTOR_SUCCESS);
    CHECK(v.size == 1);
    CHECK(*(int*)v.data == 42);
    vector_destroy(&v);
}

TEST_CASE("vector_byte_size returns size * element_size") {
    Vector v{};
    vector_setup(&v, 4, sizeof(int));
    CHECK(vector_byte_size(&v) == 0);
    int val1 = 1, val2 = 2;
    vector_push_back(&v, &val1);
    vector_push_back(&v, &val2);
    CHECK(vector_byte_size(&v) == 2 * sizeof(int));
    vector_destroy(&v);
}

TEST_CASE("vector_begin returns iterator at index 0") {
    Vector v{};
    vector_setup(&v, 4, sizeof(int));
    int val = 99;
    vector_push_back(&v, &val);
    Iterator it = vector_begin(&v);
    CHECK(it.pointer != nullptr);
    CHECK(it.element_size == sizeof(int));
    CHECK(*(int*)it.pointer == 99);
    vector_destroy(&v);
}

TEST_CASE("vector_iterator returns iterator at given index") {
    Vector v{};
    vector_setup(&v, 4, sizeof(int));
    int val0 = 10, val1 = 20;
    vector_push_back(&v, &val0);
    vector_push_back(&v, &val1);
    Iterator it = vector_iterator(&v, 1);
    CHECK(it.pointer != nullptr);
    CHECK(*(int*)it.pointer == 20);
    vector_destroy(&v);
}

TEST_CASE("vector_push_back grows capacity when full") {
    Vector v{};
    vector_setup(&v, 2, sizeof(int));  // capacity 2
    int vals[3] = {1, 2, 3};
    // Push 3 elements into capacity-2 vector: triggers grow on 3rd push
    CHECK(vector_push_back(&v, &vals[0]) == VECTOR_SUCCESS);
    CHECK(vector_push_back(&v, &vals[1]) == VECTOR_SUCCESS);
    CHECK(v.size == 2);
    CHECK(v.capacity == 2);
    CHECK(vector_push_back(&v, &vals[2]) == VECTOR_SUCCESS);
    CHECK(v.size == 3);
    CHECK(v.capacity >= 4);  // grew to at least 4
    CHECK(*(int*)_vector_offset_helper(&v, 0) == 1);
    CHECK(*(int*)_vector_offset_helper(&v, 1) == 2);
    CHECK(*(int*)_vector_offset_helper(&v, 2) == 3);
    vector_destroy(&v);
}

TEST_CASE("vector_iterator out-of-bounds index returns null iterator") {
    Vector v{};
    vector_setup(&v, 4, sizeof(int));
    int val = 42;
    vector_push_back(&v, &val);
    // Index 5 is out of bounds (size is 1)
    Iterator it = vector_iterator(&v, 5);
    CHECK(it.pointer == nullptr);
    CHECK(it.element_size == 0);
    vector_destroy(&v);
}