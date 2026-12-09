// A3M S8: the vector.c utility functions (vector.c:32-174).
// Standalone C-style dynamic array, 1:1 with the vendored reference.
#ifndef MOTION_VECTOR_H
#define MOTION_VECTOR_H

#include <cstddef>
#include <cstdint>

namespace motion {

#define VECTOR_MINIMUM_CAPACITY 2
#define VECTOR_GROWTH_FACTOR 2

#define VECTOR_ERROR -1
#define VECTOR_SUCCESS 0

struct Vector {
    std::uint32_t size;
    std::uint32_t capacity;
    std::uint32_t element_size;
    void* data;
};

// vector.c:32-45 svt_aom_vector_setup
int vector_setup(Vector* vector, std::uint32_t capacity, std::uint32_t element_size);

// vector.c:47-58 svt_aom_vector_destroy
int vector_destroy(Vector* vector);

// vector.c:61-76 svt_aom_vector_push_back
int vector_push_back(Vector* vector, void* element);

// vector.c:80-82 svt_aom_vector_byte_size
std::size_t vector_byte_size(const Vector* vector);

// Iterator struct (vector.h:49-52).
struct Iterator {
    void* pointer;
    std::size_t element_size;
};

// vector.c:85-87 svt_aom_vector_begin
Iterator vector_begin(Vector* vector);

// vector.c:89-108 svt_aom_vector_iterator
Iterator vector_iterator(Vector* vector, std::size_t index);

// Test helper: expose _vector_offset for testing.
void* _vector_offset_helper(Vector* vector, std::size_t index);

}  // namespace motion

#endif  // MOTION_VECTOR_H