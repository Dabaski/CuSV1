// A3M S8: the vector.c utility functions (vector.c:32-174).
// 1:1 with the vendored reference, EB_MALLOC/EB_FREE replaced with malloc/free.
#include "vector.h"

#include <cstdlib>
#include <cstring>

namespace motion {

// Private helpers first (vector.c:121-174).
static bool _vector_should_grow(const Vector* vector) {
    return vector->size == vector->capacity;
}

static void* _vector_offset(Vector* vector, std::size_t index) {
    return (unsigned char*)vector->data + (index * vector->element_size);
}

static void _vector_assign(Vector* vector, std::size_t index, void* element) {
    void* offset = _vector_offset(vector, index);
    std::memcpy(offset, element, vector->element_size);
}

static int _vector_reallocate(Vector* vector, std::uint32_t new_capacity) {
    std::size_t new_capacity_in_bytes;
    void* old;

    if (new_capacity < VECTOR_MINIMUM_CAPACITY) {
        if (vector->capacity > VECTOR_MINIMUM_CAPACITY) {
            new_capacity = VECTOR_MINIMUM_CAPACITY;
        } else {
            return VECTOR_SUCCESS;
        }
    }

    new_capacity_in_bytes = new_capacity * vector->element_size;
    old = vector->data;

    vector->data = std::malloc(new_capacity_in_bytes);
    if (vector->data == nullptr) {
        return VECTOR_ERROR;
    }
    std::memcpy(vector->data, old, (std::size_t)vector->size * vector->element_size);

    vector->capacity = new_capacity;

    std::free(old);

    return VECTOR_SUCCESS;
}

static int _vector_adjust_capacity(Vector* vector) {
    return _vector_reallocate(vector, (vector->size * VECTOR_GROWTH_FACTOR > 1) ? vector->size * VECTOR_GROWTH_FACTOR : 1);
}

// Public functions (vector.c:32-82).
// vector.c:32-45 svt_aom_vector_setup, verbatim (EB_MALLOC_NO_CHECK -> malloc).
int vector_setup(Vector* vector, std::uint32_t capacity, std::uint32_t element_size) {
    if (vector == nullptr) {
        return VECTOR_ERROR;
    }

    vector->size = 0;
    vector->capacity = (capacity > VECTOR_MINIMUM_CAPACITY) ? capacity : VECTOR_MINIMUM_CAPACITY;
    vector->element_size = element_size;
    vector->data = std::malloc(vector->capacity * element_size);

    return vector->data == nullptr ? VECTOR_ERROR : VECTOR_SUCCESS;
}

// vector.c:47-58 svt_aom_vector_destroy, verbatim (EB_FREE -> free).
int vector_destroy(Vector* vector) {
    if (vector == nullptr) {
        return VECTOR_ERROR;
    }

    std::free(vector->data);
    vector->data = nullptr;

    return VECTOR_SUCCESS;
}

// vector.c:61-76 svt_aom_vector_push_back, verbatim.
int vector_push_back(Vector* vector, void* element) {
    if (_vector_should_grow(vector)) {
        if (_vector_adjust_capacity(vector) == VECTOR_ERROR) {
            return VECTOR_ERROR;
        }
    }

    _vector_assign(vector, vector->size, element);

    ++vector->size;

    return VECTOR_SUCCESS;
}

// vector.c:80-82 svt_aom_vector_byte_size, verbatim.
std::size_t vector_byte_size(const Vector* vector) {
    return (std::size_t)vector->size * vector->element_size;
}

// vector.c:85-87 svt_aom_vector_begin, verbatim.
Iterator vector_begin(Vector* vector) {
    return vector_iterator(vector, 0);
}

// vector.c:89-108 svt_aom_vector_iterator, verbatim.
Iterator vector_iterator(Vector* vector, std::size_t index) {
    Iterator iterator = {nullptr, 0};

    if (vector == nullptr) {
        return iterator;
    }
    if (index > vector->size) {
        return iterator;
    }
    if (vector->element_size == 0) {
        return iterator;
    }

    iterator.pointer = _vector_offset(vector, index);
    iterator.element_size = vector->element_size;

    return iterator;
}

// Test helper: expose _vector_offset for testing.
void* _vector_offset_helper(Vector* vector, std::size_t index) {
    return _vector_offset(vector, index);
}

}  // namespace motion