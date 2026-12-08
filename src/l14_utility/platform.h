// l14_utility - the platform surfaces of svt_time.c and svt_malloc.h
// (A13, TM1 + AL1). References:
// third_party/SVT-AV1/Source/Lib/Codec/svt_time.c,
// third_party/SVT-AV1/Source/Lib/Codec/svt_malloc.h.
//
// LANDED (TM1): compute_overall_elapsed_time_ms (svt_time.c:31-:36).
// PARKED (named): svt_av1_get_time :38-:55 - the OS clock shell
// (_ftime_s / clock_gettime / gettimeofday).
//
// LANDED (AL1): the svt_malloc.h inline surface - align_addr :33,
// check_size_argument_overflow :36-:48, get_aligned_malloc_size :50-:52,
// the malloc-address location trio :54-:66, svt_aom_memalign :68-:82,
// svt_aom_malloc :84-:86, svt_aom_free :88-:93, svt_aom_memset16
// :95-:102, with ADDRESS_STORAGE_SIZE / DEFAULT_ALIGNMENT /
// AOM_MAX_ALLOCABLE_MEMORY (:29-:31).
// BRIEF CORRECTION (measured): the brief says the wrappers align to 32
// bytes - svt_aom_malloc aligns to DEFAULT_ALIGNMENT = 2 * sizeof(void*)
// = 16 on x64 (svt_malloc.h:30), and ALVALUE (the EB_MALLOC_ALIGNED
// alignment) is 64, not 32 (definitions.h:1966).
//
// PARKED (named): the EB_* macro family :139-:335 - macro-over-malloc
// shell bound to the debug tracking; the DEBUG_MEMORY_USAGE block of
// svt_malloc.c :20-:332 - debug-only (svt_malloc.h:23-:25 defines it
// only #ifndef NDEBUG, so the Release build compiles it out) + the
// svt_threads mutex wall; svt_print_alloc_fail_impl (svt_malloc.c:16-:18)
// - the SVT_FATAL logging wall (svt_log.c).
// Carrier-system replacement evidence (S9, covered-by-named-deviation):
// the AL1 inline surface below (svtAomMalloc/svtAomFree/svtAomMemalign/
// svtAomMemset16) IS the portable allocation core the EB_* macros wrap.
// In the Release build the EB_ADD_MEM_ENTRY/EB_REMOVE_MEM_ENTRY tracking
// reduces to the no-op stubs (svt_malloc.h:117-:137), so over the landed
// surface the EB_* family's only live content is the return-on-null
// (EB_CHECK_MEM, svt_malloc.h:147-:151 - caller-return semantics, not
// portable to a function) and the alloc-fail print (the SVT_FATAL wall).
// EB_CALLOC's calloc + the EB_NEW caller-return (object.h:58-:80) stay
// macro-shell. The DEBUG_MEMORY_USAGE hash-table tracking is config-dead
// in Release and threads the svt_threads mutex wall (svt_malloc.c:26-:43).
#pragma once

#include <cstddef>
#include <cstdint>

namespace l14_utility {

// compute_overall_elapsed_time_ms - svt_time.c:31-:36 verbatim.
double computeOverallElapsedTimeMs(std::uint64_t start_seconds, std::uint64_t start_useconds,
                                   std::uint64_t finish_seconds, std::uint64_t finish_useconds);

// ADDRESS_STORAGE_SIZE / DEFAULT_ALIGNMENT / AOM_MAX_ALLOCABLE_MEMORY -
// svt_malloc.h:29-:31.
constexpr std::size_t kAddressStorageSize = sizeof(std::size_t);
constexpr std::size_t kDefaultAlignment = 2 * sizeof(void*);
constexpr std::uint64_t kAomMaxAllocableMemory = 8589934592ull;  // 8 GB

// align_addr - svt_malloc.h:33 verbatim: round addr up to the boundary.
void* alignAddr(const void* addr, std::size_t align);

// check_size_argument_overflow - svt_malloc.h:36-:48 verbatim: 1 ok,
// 0 overflow.
std::int32_t checkSizeArgumentOverflow(std::uint64_t nmemb, std::uint64_t size);

// get_aligned_malloc_size - svt_malloc.h:50-:52 verbatim.
std::size_t getAlignedMallocSize(std::size_t size, std::size_t align);

// get/set/get_actual_malloc_address - svt_malloc.h:54-:66 verbatim: the
// raw malloc base stored one size_t below the aligned pointer.
std::size_t* getMallocAddressLocation(void* const mem);
void setActualMallocAddress(void* const mem, const void* const malloc_addr);
void* getActualMallocAddress(void* const mem);

// svt_aom_memalign - svt_malloc.h:68-:82 verbatim. Returns nullptr on
// the allocation-size overflow check.
void* svtAomMemalign(std::size_t align, std::size_t size);

// svt_aom_malloc - svt_malloc.h:84-:86 verbatim.
void* svtAomMalloc(std::size_t size);

// svt_aom_free - svt_malloc.h:88-:93 verbatim: recover the raw base and
// free it.
void svtAomFree(void* memblk);

// svt_aom_memset16 - svt_malloc.h:95-:102 verbatim: uint16 fill,
// returns dest.
void* svtAomMemset16(void* dest, std::int32_t val, std::size_t length);

// ------------------------------------------------------------------
// object.h base-object helpers (OB1).
// ------------------------------------------------------------------

// EbDctor - object.h:46 verbatim: the object destructor signature, the
// FIRST member of every EB_NEW-allocated object.
typedef void (*EbDctor)(void* pobj);

// EbBaseObject - the destructor-carrying object head the EB_DELETE
// family operates on (the dctor-first-member layout object.h:48-:53
// assumes).
struct EbBaseObject {
    EbDctor dctor;
};

// EB_DELETE_UNCHECKED - object.h:48-:53 verbatim body: run the
// destructor when present, then free the object through the landed
// svt_aom_free. The EB_NEW/EB_DELETE/EB_DELETE_PTR_ARRAY macro shells
// (object.h:58-:99) are PARKED named (macro-over-malloc + EB_CALLOC).
// Carrier-system replacement evidence (S9, covered-by-named-deviation):
// ebDeleteUnchecked below IS the EB_DELETE_UNCHECKED body and the port's
// object lifecycle calls it directly (or uses C++ RAII), so the EB_NEW
// calloc+caller-return shell and the EB_DELETE_PTR_ARRAY array-loop shell
// over the landed allocation surface are not separately carried; the
// EB_VA_ARGS zero-param-constructor trick (object.h:56) is a macro-only
// device with no portable surface.
void ebDeleteUnchecked(EbBaseObject* pobj);

}  // namespace l14_utility
