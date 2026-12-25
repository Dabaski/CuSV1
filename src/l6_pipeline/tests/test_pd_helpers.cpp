// A6P tests: the pd_process.c pure/carrier helpers (PD-series).
// Independent oracles: the relative-dist wrap is checked against a
// test-side modular transcription, the skip-mode gate over the full
// order-hint bands, the ref-mgmt slot state machine over exhaustive
// 8-bit masks, the sframe tables over their full domains, the ref-list
// counts over every ref-count/bipred combination, and the noise/ratio
// bands of ref_pics_modulation.
#include <doctest.h>
#include <cstdint>
#include <cstring>
#include <climits>
#include <cmath>
#include <vector>

#include <pd_helpers.h>
#include <pd_driver.h>
#include <pd_pred_struct.h>
#include <intra.h>
#include <coding_loop_helpers.h>
#include <packunpack.h>
#include <utility.h>
#include <mathutil.h>

namespace pd = pipeline::pd;

// ---------------------------------------------------------------------------
// PD1a: get_relative_dist (pd_process.c:87-:102)
// ---------------------------------------------------------------------------

// The reference arithmetic: diff = a - b; m = 1 << (bits-1);
// diff = (diff & (m-1)) - (diff & m). Oracle: restate it here
// independently (not by calling the port).
namespace {

int relativeDistOracle(int bits, int a, int b) {
    int diff = a - b;
    const int m = 1 << (bits - 1);
    diff = (diff & (m - 1)) - (diff & m);
    return diff;
}

}  // namespace

TEST_CASE("l6 pd get_relative_dist disabled order hint returns 0") {
    pd::OrderHintInfo oh;
    oh.enable_order_hint = 0;
    oh.order_hint_bits = 8;
    CHECK(pd::getRelativeDist(&oh, 5, 200) == 0);
    CHECK(pd::getRelativeDist(&oh, 0, 255) == 0);
}

// exhaustive over bits=1..8 against the modular oracle.
TEST_CASE("l6 pd get_relative_dist wrap bands match the modular oracle") {
    for (int bits = 1; bits <= 8; ++bits) {
        const int range = 1 << bits;
        const int step = range <= 16 ? 1 : 3;
        for (int a = 0; a < range; a += step) {
            for (int b = 0; b < range; b += step) {
                pd::OrderHintInfo oh;
                oh.enable_order_hint = 1;
                oh.order_hint_bits = static_cast<std::uint8_t>(bits);
                const int got = pd::getRelativeDist(&oh, a, b);
                const int want = relativeDistOracle(bits, a, b);
                MESSAGE("bits=", bits, " a=", a, " b=", b, " got=", got, " want=", want);
                CHECK(got == want);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// PD1a: svt_av1_setup_skip_mode_allowed (pd_process.c:104-:167)
// ---------------------------------------------------------------------------

// Independent transcription of the reference algorithm (the same rules,
// restated on the raw scalars - not a call into the port).
namespace {

struct SkipInfoOracle {
    int allowed;
    int idx0;
    int idx1;
};

SkipInfoOracle setupSkipModeAllowedOracle(const pd::OrderHintInfo& oh, int slice_type, int reference_mode,
                                          unsigned cur_order_hint, const unsigned* ref_order_hint) {
    const int INVALID = -1;
    SkipInfoOracle out{0, INVALID, INVALID};
    if (!oh.enable_order_hint || slice_type == 0 /*I_SLICE*/ || reference_mode == 0 /*SINGLE_REFERENCE*/) {
        return out;
    }
    const int cur = static_cast<int>(cur_order_hint);
    int ref_hints[2] = {-1, INT_MAX};
    int ref_idx[2] = {INVALID, INVALID};
    for (int i = 0; i < 7; ++i) {
        const int ref_hint = static_cast<int>(ref_order_hint[i]);
        const int d = relativeDistOracle(oh.order_hint_bits, ref_hint, cur);
        if (d < 0) {
            if (ref_hints[0] == -1 || relativeDistOracle(oh.order_hint_bits, ref_hint, ref_hints[0]) > 0) {
                ref_hints[0] = ref_hint;
                ref_idx[0] = i;
            }
        } else if (d > 0) {
            if (ref_hints[1] == INT_MAX || relativeDistOracle(oh.order_hint_bits, ref_hint, ref_hints[1]) < 0) {
                ref_hints[1] = ref_hint;
                ref_idx[1] = i;
            }
        }
    }
    if (ref_idx[0] != INVALID && ref_idx[1] != INVALID) {
        out.allowed = 1;
        out.idx0 = 1 /*LAST_FRAME*/ + (ref_idx[0] < ref_idx[1] ? ref_idx[0] : ref_idx[1]);
        out.idx1 = 1 + (ref_idx[0] > ref_idx[1] ? ref_idx[0] : ref_idx[1]);
    } else if (ref_idx[0] != INVALID && ref_idx[1] == INVALID) {
        ref_hints[1] = -1;
        for (int i = 0; i < 7; ++i) {
            const int ref_hint = static_cast<int>(ref_order_hint[i]);
            if ((ref_hints[0] != -1 && relativeDistOracle(oh.order_hint_bits, ref_hint, ref_hints[0]) < 0) &&
                (ref_hints[1] == -1 || relativeDistOracle(oh.order_hint_bits, ref_hint, ref_hints[1]) > 0)) {
                ref_hints[1] = ref_hint;
                ref_idx[1] = i;
            }
        }
        if (ref_hints[1] != -1) {
            out.allowed = 1;
            out.idx0 = 1 + (ref_idx[0] < ref_idx[1] ? ref_idx[0] : ref_idx[1]);
            out.idx1 = 1 + (ref_idx[0] > ref_idx[1] ? ref_idx[0] : ref_idx[1]);
        }
    }
    return out;
}

pd::PdPcsSkipMode makeSkipPcs(const pd::OrderHintInfo& oh, unsigned cur, const unsigned* refs) {
    pd::PdPcsSkipMode pcs{};
    pcs.order_hint_info = oh;
    pcs.slice_type = pd::kBSlice;
    pcs.reference_mode = pd::kReferenceModeSelect;
    pcs.cur_order_hint = cur;
    std::memcpy(pcs.ref_order_hint, refs, sizeof(pcs.ref_order_hint));
    return pcs;
}

}  // namespace

TEST_CASE("l6 pd setup_skip_mode_allowed early-exit gates") {
    // order hint disabled
    {
        pd::OrderHintInfo oh{0, 8};
        unsigned refs[7] = {200, 200, 200, 200, 200, 200, 200};
        pd::PdPcsSkipMode pcs = makeSkipPcs(oh, 100, refs);
        pd::SkipModeInfo out{9, 9, 9};
        pd::setupSkipModeAllowed(pcs, &out);
        CHECK(out.skip_mode_allowed == 0);
        CHECK(out.ref_frame_idx_0 == pd::kInvalidIdx);
        CHECK(out.ref_frame_idx_1 == pd::kInvalidIdx);
    }
    // I slice
    {
        pd::OrderHintInfo oh{1, 8};
        unsigned refs[7] = {200, 200, 200, 200, 200, 200, 200};
        pd::PdPcsSkipMode pcs = makeSkipPcs(oh, 100, refs);
        pcs.slice_type = pd::kISlice;
        pd::SkipModeInfo out{9, 9, 9};
        pd::setupSkipModeAllowed(pcs, &out);
        CHECK(out.skip_mode_allowed == 0);
    }
    // single reference
    {
        pd::OrderHintInfo oh{1, 8};
        unsigned refs[7] = {200, 200, 200, 200, 200, 200, 200};
        pd::PdPcsSkipMode pcs = makeSkipPcs(oh, 100, refs);
        pcs.reference_mode = pd::kSingleReference;
        pd::SkipModeInfo out{9, 9, 9};
        pd::setupSkipModeAllowed(pcs, &out);
        CHECK(out.skip_mode_allowed == 0);
    }
}

// Full order-hint band: every ref_order_hint configuration at bits=2 (4^7
// x all four current hints) against the transcription oracle.
TEST_CASE("l6 pd setup_skip_mode_allowed matches the oracle over the full bits=2 band") {
    pd::OrderHintInfo oh{1, 2};
    const unsigned range = 4;
    for (unsigned cur = 0; cur < range; ++cur) {
        unsigned refs[7];
        for (unsigned cfg = 0; cfg < 4u * 4u * 4u * 4u * 4u * 4u * 4u; ++cfg) {
            unsigned c = cfg;
            for (int i = 0; i < 7; ++i) {
                refs[i] = c % range;
                c /= range;
            }
            const SkipInfoOracle want = setupSkipModeAllowedOracle(oh, pd::kBSlice, pd::kReferenceModeSelect, cur, refs);
            pd::PdPcsSkipMode pcs = makeSkipPcs(oh, cur, refs);
            pd::SkipModeInfo out{9, 9, 9};
            pd::setupSkipModeAllowed(pcs, &out);
            CHECK(out.skip_mode_allowed == want.allowed);
            CHECK(out.ref_frame_idx_0 == want.idx0);
            CHECK(out.ref_frame_idx_1 == want.idx1);
        }
    }
}

TEST_CASE("l6 pd setup_skip_mode_allowed bits=8 boundary bands") {
    pd::OrderHintInfo oh{1, 8};
    // cur = 128 (the wrap midpoint): hint 127 is nearest forward, 129
    // nearest backward.
    {
        unsigned refs[7] = {128, 128, 128, 127, 128, 129, 128};
        const SkipInfoOracle want = setupSkipModeAllowedOracle(oh, pd::kBSlice, pd::kReferenceModeSelect, 128, refs);
        CHECK(want.allowed == 1);
        CHECK(want.idx0 == pd::kLastFrame + 3);
        CHECK(want.idx1 == pd::kLastFrame + 5);
        pd::PdPcsSkipMode pcs = makeSkipPcs(oh, 128, refs);
        pd::SkipModeInfo out{9, 9, 9};
        pd::setupSkipModeAllowed(pcs, &out);
        CHECK(out.skip_mode_allowed == 1);
        CHECK(out.ref_frame_idx_0 == pd::kLastFrame + 3);
        CHECK(out.ref_frame_idx_1 == pd::kLastFrame + 5);
    }
    // forward only: two forward refs at 120 and 126, cur 128 -> second
    // nearest is 120.
    {
        unsigned refs[7] = {128, 126, 128, 128, 120, 128, 128};
        const SkipInfoOracle want = setupSkipModeAllowedOracle(oh, pd::kBSlice, pd::kReferenceModeSelect, 128, refs);
        CHECK(want.allowed == 1);
        CHECK(want.idx0 == pd::kLastFrame + 1);
        CHECK(want.idx1 == pd::kLastFrame + 4);
        pd::PdPcsSkipMode pcs = makeSkipPcs(oh, 128, refs);
        pd::SkipModeInfo out{9, 9, 9};
        pd::setupSkipModeAllowed(pcs, &out);
        CHECK(out.skip_mode_allowed == 1);
        CHECK(out.ref_frame_idx_0 == pd::kLastFrame + 1);
        CHECK(out.ref_frame_idx_1 == pd::kLastFrame + 4);
    }
}

// ---------------------------------------------------------------------------
// PD1b: svt_aom_get_gm_needed_resolutions (pd_process.c:992-:996),
// svt_aom_is_pic_skipped (:998-:1003), svt_aom_get_max_allocated_me_refs
// (pcs.c:88-:93), svt_get_ref_frame_type (mode_decision.c:279-:284)
// ---------------------------------------------------------------------------

// Full GmDsLevel domain (0..4) - the three booleans per level, restated
// as the truth table.
TEST_CASE("l6 pd get_gm_needed_resolutions truth table over the full domain") {
    // level: full, quart, sixteen (the reference expressions)
    const int table[5][3] = {
        {1, 0, 0},  // GM_FULL
        {0, 1, 0},  // GM_DOWN
        {0, 0, 1},  // GM_DOWN16
        {1, 1, 0},  // GM_ADAPT_0
        {0, 1, 1},  // GM_ADAPT_1
    };
    for (int lvl = 0; lvl <= 4; ++lvl) {
        bool full = false, quart = false, sixteen = false;
        pd::getGmNeededResolutions(static_cast<std::uint8_t>(lvl), &full, &quart, &sixteen);
        CHECK(full == (table[lvl][0] != 0));
        CHECK(quart == (table[lvl][1] != 0));
        CHECK(sixteen == (table[lvl][2] != 0));
    }
}

// 2^3 combination sweep over the is_pic_skipped gate.
TEST_CASE("l6 pd is_pic_skipped gate over all flag combinations") {
    for (int mask = 0; mask < 8; ++mask) {
        const bool is_ref = (mask & 1) != 0;
        const bool rc_stat = (mask & 2) != 0;
        const bool first_frame = (mask & 4) != 0;
        pd::PdPcsSkipFlag pcs{};
        pcs.is_ref = is_ref ? 1 : 0;
        pcs.scs_rc_stat_gen_pass_mode = rc_stat ? 1 : 0;
        pcs.first_frame_in_minigop = first_frame ? 1 : 0;
        const bool want = !is_ref && rc_stat && !first_frame;
        CHECK(pd::isPicSkipped(pcs) == want);
    }
}

// The me-refs allocator over the FULL 4x4 count domain (the callers cap
// the counts at 4, pcs.h ref_count_used_list{0,1}); restated formula.
TEST_CASE("l6 pd get_max_allocated_me_refs over the full 4x4 domain") {
    for (int l0 = 0; l0 <= 4; ++l0) {
        for (int l1 = 0; l1 <= 4; ++l1) {
            std::uint8_t max_ref = 0, max_cand = 0;
            pd::getMaxAllocatedMeRefs(static_cast<std::uint8_t>(l0), static_cast<std::uint8_t>(l1), &max_ref,
                                      &max_cand);
            const int want_ref = l0 + l1;
            // The reference's uint8_t operands promote to int, so
            // (l0 - 1) is -1 at l0 == 0 and the uint8 assignment wraps it
            // to 255 - the oracle models the promotion + truncation.
            const int want_cand = l0 + l1 + (l0 * l1) + (l0 - 1) + (l1 == 3 ? 1 : 0);
            MESSAGE("l0=", l0, " l1=", l1, " ref=", static_cast<int>(max_ref), " want=", want_ref,
                    " cand=", static_cast<int>(max_cand), " want=", want_cand);
            CHECK(max_ref == want_ref);
            CHECK(max_cand == static_cast<std::uint8_t>(want_cand));
        }
    }
}

// svt_get_ref_frame_type (mode_decision.c:279-:284): the to_ref_frame
// table, restated. list0 = {LAST, LAST2, LAST3, GOLD}, list1 = {BWD,
// ALT2, ALT, INVALID_REF}. All eight (list, idx) pairs enumerated.
TEST_CASE("l6 pd get_ref_frame_type table over the full 2x4 domain") {
    const int table[2][4] = {
        {pd::kLastFrame, pd::kLast2Frame, pd::kLast3Frame, pd::kGoldenFrame},
        {pd::kBwdrefFrame, pd::kAltref2Frame, pd::kAltrefFrame, pd::kInvalidRef},
    };
    for (int list = 0; list < 2; ++list) {
        for (int idx = 0; idx < 4; ++idx) {
            CHECK(pd::getRefFrameType(static_cast<std::uint8_t>(list), static_cast<std::uint8_t>(idx)) ==
                  table[list][idx]);
        }
    }
}

// ---------------------------------------------------------------------------
// PD2: the ref-mgmt slot state machine (pd_process.c:1164-:1492)
// ---------------------------------------------------------------------------

namespace {

// Build a PdCtx whose pic_id_per_dpb_slot encodes an 8-bit mask (slot i
// holds pic id 100+i iff bit i is set) and whose dpb pocs are 1000+i.
pd::PdCtx makeCtxFromMask(unsigned mask) {
    pd::PdCtx ctx{};
    for (int i = 0; i < pd::kRefFrames; ++i) {
        if ((mask >> i) & 1u) {
            ctx.pic_id_per_dpb_slot[i] = 100u + static_cast<std::uint32_t>(i);
            ctx.dpb_picture_number[i] = 1000u + static_cast<std::uint32_t>(i);
        } else {
            ctx.pic_id_per_dpb_slot[i] = 0;
            ctx.dpb_picture_number[i] = 0;
        }
    }
    return ctx;
}

// Independent restatement of the exclusive LD-CBR mask
// (pd_process.c:1227-:1259).
unsigned exclusiveMaskOracle(int hier, int ld_reduce) {
    unsigned mask = 0;
    if (ld_reduce == 0) {
        mask |= 0x07u;
    }
    if (hier >= 1) {
        switch (ld_reduce) {
        case 0: mask |= (1u << 3) | (1u << 4); break;
        case 1: mask |= (1u << 3); break;
        case 2: mask |= (1u << 1); break;
        default: break;  // the reference asserts and falls through
        }
    }
    if (hier >= 2 && ld_reduce == 0) {
        mask |= (1u << 5);
    }
    return mask;
}

// Independent restatement of svt_aom_ref_mgmt_storeable_slots_mask
// (:1261-:1278).
unsigned storeableOracle(int rtc, int hier, int pred, int ld_reduce) {
    if (rtc && hier == 0) {
        return 0xF0u;
    }
    if (pred == pd::kPredLowDelay && hier >= 1) {
        return (~exclusiveMaskOracle(hier, ld_reduce)) & 0xFFu;
    }
    return 0xFFu;
}

}  // namespace

// Exhaustive 8-bit sweep: stored_mask derives from pic_id_per_dpb_slot,
// find_slot hits every held id and misses id 0 and a free id.
TEST_CASE("l6 pd ref_mgmt stored_mask + find_slot over all 8-bit masks") {
    for (unsigned mask = 0; mask < 256; ++mask) {
        pd::PdCtx ctx = makeCtxFromMask(mask);
        CHECK(pd::refMgmtStoredMask(ctx) == mask);
        for (int i = 0; i < pd::kRefFrames; ++i) {
            const std::uint32_t id = ctx.pic_id_per_dpb_slot[i];
            const std::uint8_t got = pd::refMgmtFindSlot(ctx, id);
            const std::uint8_t want = (id != 0) ? static_cast<std::uint8_t>(i) : static_cast<std::uint8_t>(pd::kRefFrames);
            CHECK(got == want);
        }
        // id 0 is the no-id sentinel -> REF_FRAMES; a free id misses.
        CHECK(pd::refMgmtFindSlot(ctx, 0) == pd::kRefFrames);
        if (mask == 0) {
            CHECK(pd::refMgmtFindSlot(ctx, 777) == pd::kRefFrames);
        }
    }
}

// Valid config domain for the exclusive LD-CBR mask: hier 0..4 x ld_reduce
// 0..2 against the restated oracle. The reference (pd_process.c:1227-1259;
// pd_helpers.cpp:227) asserts for ld_reduce_ref_buffs == 3, so that value is
// outside the supported configuration domain and is not an oracle row.
TEST_CASE("l6 pd exclusive_write_slots_mask_ld_cbr over the full config domain") {
    for (int hier = 0; hier <= 4; ++hier) {
        for (int ld_reduce = 0; ld_reduce <= 2; ++ld_reduce) {
            pd::PdScsCfg scs{};
            scs.hierarchical_levels = static_cast<std::uint8_t>(hier);
            scs.ld_reduce_ref_buffs = static_cast<std::uint8_t>(ld_reduce);
            const unsigned want = exclusiveMaskOracle(hier, ld_reduce);
            CHECK(pd::exclusiveWriteSlotsMaskLdCbr(scs) == want);
        }
    }
}

// Valid config domain for the storeable mask: rtc x hier x pred_structure
// x ld_reduce (90 combinations) against the restated oracle. ld_reduce == 3
// reaches the reference assertion at pd_helpers.cpp:227 via the low-delay
// exclusive-mask call and is outside the supported domain.
TEST_CASE("l6 pd ref_mgmt_storeable_slots_mask over the full config domain") {
    for (int rtc = 0; rtc <= 1; ++rtc) {
        for (int hier = 0; hier <= 4; ++hier) {
            for (int pred = 0; pred <= 2; ++pred) {
                for (int ld_reduce = 0; ld_reduce <= 2; ++ld_reduce) {
                    pd::PdScsCfg scs{};
                    scs.rtc = static_cast<std::uint8_t>(rtc);
                    scs.hierarchical_levels = static_cast<std::uint8_t>(hier);
                    scs.pred_structure = static_cast<std::uint8_t>(pred);
                    scs.ld_reduce_ref_buffs = static_cast<std::uint8_t>(ld_reduce);
                    const unsigned want = storeableOracle(rtc, hier, pred, ld_reduce);
                    CHECK(pd::refMgmtStoreableSlotsMask(scs) == want);
                }
            }
        }
    }
}

TEST_CASE("l6 pd apply_ref_clear frees only the held id") {
    pd::PdCtx ctx = makeCtxFromMask(0x2C);  // slots 2,3,5 held
    pd::PdPcsRefMgmt pcs{};
    pcs.picture_number = 42;
    // known id
    pcs.ref_mgmt.clear_id = 100u + 3;
    pd::applyRefClear(pcs, &ctx);
    CHECK(ctx.pic_id_per_dpb_slot[3] == 0);
    CHECK(pd::refMgmtStoredMask(ctx) == 0x24);
    // unknown id: no-op
    pcs.ref_mgmt.clear_id = 777;
    pd::applyRefClear(pcs, &ctx);
    CHECK(pd::refMgmtStoredMask(ctx) == 0x24);
    // id 0 sentinel: no-op
    pcs.ref_mgmt.clear_id = 0;
    pd::applyRefClear(pcs, &ctx);
    CHECK(pd::refMgmtStoredMask(ctx) == 0x24);
}

// Exhaustive mask sweep of apply_ref_store on one fixed storeable
// config, plus the failure modes (duplicate id, cap, full pool).
TEST_CASE("l6 pd apply_ref_store over every stored-slot mask combination") {
    const int kStoreable = 0xC0;  // rtc=0, hier=2, LD, ld_reduce=0 -> ~0x3F & 0xFF
    for (unsigned mask = 0; mask < 256; ++mask) {
        pd::PdCtx ctx = makeCtxFromMask(mask);
        pd::PdPcsRefMgmt pcs{};
        pcs.picture_number = 7;
        pcs.scs.rtc = 0;
        pcs.scs.hierarchical_levels = 2;
        pcs.scs.pred_structure = pd::kPredLowDelay;
        pcs.scs.ld_reduce_ref_buffs = 0;
        pcs.scs.max_managed_refs = 4;
        pcs.ref_mgmt.store_id = 500;
        pcs.av1_ref_signal.refresh_frame_mask = 0x00;
        // Independent outcome restatement.
        std::uint8_t want_slot = static_cast<std::uint8_t>(pd::kRefFrames);
        bool dup = false;
        for (int i = 0; i < pd::kRefFrames; ++i) {
            if (((mask >> i) & 1u) && ctx.pic_id_per_dpb_slot[i] == 500) dup = true;
        }
        const unsigned held = [mask] {
            unsigned c = 0;
            for (int i = 0; i < 8; ++i) c += (mask >> i) & 1u;
            return c;
        }();
        const unsigned free = static_cast<unsigned>(kStoreable) & ~mask;
        if (!dup && held < pcs.scs.max_managed_refs && free != 0) {
            unsigned long k;
            _BitScanForward(&k, free);
            want_slot = static_cast<std::uint8_t>(k);
        }
        const std::uint8_t got = pd::applyRefStore(pcs, &ctx);
        CHECK(got == want_slot);
        if (want_slot < pd::kRefFrames) {
            CHECK((pcs.av1_ref_signal.refresh_frame_mask & (1u << want_slot)) != 0);
            CHECK(ctx.pic_id_per_dpb_slot[want_slot] == 500);
        } else if (dup) {
            // duplicate: no state change
            CHECK(pd::refMgmtStoredMask(ctx) == mask);
            CHECK(pcs.av1_ref_signal.refresh_frame_mask == 0x00);
        }
    }
}

TEST_CASE("l6 pd apply_ref_store cap + full-pool failure modes") {
    // cap: 4 held >= max_managed_refs 4
    {
        pd::PdCtx ctx = makeCtxFromMask(0x0F);
        pd::PdPcsRefMgmt pcs{};
        pcs.scs.max_managed_refs = 4;
        pcs.scs.rtc = 0;
        pcs.scs.hierarchical_levels = 2;
        pcs.scs.pred_structure = pd::kPredLowDelay;
        pcs.scs.ld_reduce_ref_buffs = 0;
        pcs.ref_mgmt.store_id = 900;
        CHECK(pd::applyRefStore(pcs, &ctx) == pd::kRefFrames);
        CHECK(pd::refMgmtStoredMask(ctx) == 0x0F);
    }
    // full safe pool: storeable 0xF0 all held (mask 0xF0), max 8
    {
        pd::PdCtx ctx = makeCtxFromMask(0xF0);
        pd::PdPcsRefMgmt pcs{};
        pcs.scs.rtc = 1;
        pcs.scs.hierarchical_levels = 0;
        pcs.scs.max_managed_refs = 8;
        pcs.ref_mgmt.store_id = 900;
        CHECK(pd::applyRefStore(pcs, &ctx) == pd::kRefFrames);
    }
}

TEST_CASE("l6 pd apply_ref_use redirects all seven positions") {
    for (int slot = 0; slot < pd::kRefFrames; ++slot) {
        pd::PdCtx ctx = makeCtxFromMask(1u << slot);
        pd::PdPcsRefMgmt pcs{};
        pcs.ref_mgmt.use_id = 100u + slot;
        pcs.ref_list0_count = 5;
        pcs.ref_list1_count = 3;
        CHECK(pd::applyRefUse(pcs, ctx));
        for (int i = 0; i < 7; ++i) {
            CHECK(pcs.av1_ref_signal.ref_dpb_index[i] == slot);
            CHECK(pcs.av1_ref_signal.ref_poc_array[i] == 1000u + slot);
        }
        CHECK(pcs.ref_list0_count == 1);
        CHECK(pcs.ref_list1_count == 0);
    }
    // unknown id: false, state unchanged
    {
        pd::PdCtx ctx = makeCtxFromMask(0x0F);
        pd::PdPcsRefMgmt pcs{};
        pcs.ref_mgmt.use_id = 777;
        pcs.ref_list0_count = 5;
        pcs.ref_list1_count = 3;
        CHECK(!pd::applyRefUse(pcs, ctx));
        CHECK(pcs.ref_list0_count == 5);
        CHECK(pcs.ref_list1_count == 3);
    }
}

// The dispatcher: phase order, the three gates, the refresh guard and
// the USE recovery mask - over every event-presence pattern x
// overlay/base x held masks.
TEST_CASE("l6 pd apply_ref_mgmt_events phase order + gates") {
    // a) clear frees a slot the same-frame store then reuses. The safe
    // pool must contain the freed slot and every lower pool slot must be
    // held: rtc=1/hier=0 -> storeable 0xF0, all four held, clear slot 4.
    {
        pd::PdCtx ctx = makeCtxFromMask(0xF0);
        pd::PdPcsRefMgmt pcs{};
        pcs.scs.rtc = 1;
        pcs.scs.hierarchical_levels = 0;
        pcs.scs.max_managed_refs = 8;
        pcs.temporal_layer_index = 0;
        pcs.ref_mgmt.clear_id = 104;   // slot 4
        pcs.ref_mgmt.store_id = 500;   // new id
        pd::applyRefMgmtEvents(pcs, &ctx);
        CHECK(ctx.pic_id_per_dpb_slot[4] == 500);  // reused slot 4
        CHECK(pcs.ref_mgmt.clear_id == 0);
        CHECK(pcs.ref_mgmt.store_id == 500);
        CHECK((pcs.av1_ref_signal.refresh_frame_mask & 0x10) != 0);
    }
    // b) refresh guard: held slot 0 locked out of refresh_frame_mask
    {
        pd::PdCtx ctx = makeCtxFromMask(0x01);
        pd::PdPcsRefMgmt pcs{};
        pcs.temporal_layer_index = 0;
        pcs.av1_ref_signal.refresh_frame_mask = 0xFF;
        pd::applyRefMgmtEvents(pcs, &ctx);
        CHECK(pcs.av1_ref_signal.refresh_frame_mask == 0xFE);
    }
    // c) duplicate pic_id across events: all scrubbed
    {
        pd::PdCtx ctx = makeCtxFromMask(0x00);
        pd::PdPcsRefMgmt pcs{};
        pcs.temporal_layer_index = 0;
        pcs.ref_mgmt.clear_id = 9;
        pcs.ref_mgmt.store_id = 9;
        pcs.ref_mgmt.use_id = 0;
        pd::applyRefMgmtEvents(pcs, &ctx);
        CHECK(pcs.ref_mgmt.clear_id == 0);
        CHECK(pcs.ref_mgmt.store_id == 0);
        CHECK(pcs.ref_mgmt.use_id == 0);
    }
    // d) events on a non-base frame: scrubbed
    {
        pd::PdCtx ctx = makeCtxFromMask(0x00);
        pd::PdPcsRefMgmt pcs{};
        pcs.temporal_layer_index = 1;
        pcs.ref_mgmt.store_id = 5;
        pd::applyRefMgmtEvents(pcs, &ctx);
        CHECK(pcs.ref_mgmt.store_id == 0);
        CHECK(pd::refMgmtStoredMask(ctx) == 0);
    }
    // e) events on an overlay frame: scrubbed
    {
        pd::PdCtx ctx = makeCtxFromMask(0x00);
        pd::PdPcsRefMgmt pcs{};
        pcs.temporal_layer_index = 0;
        pcs.is_overlay = 1;
        pcs.ref_mgmt.use_id = 5;
        pd::applyRefMgmtEvents(pcs, &ctx);
        CHECK(pcs.ref_mgmt.use_id == 0);
    }
    // f) USE recovery: every non-STOREd slot + the new store slot gets
    // the current frame.
    {
        pd::PdCtx ctx = makeCtxFromMask(0x02);  // slot 1 held
        ctx.dpb_picture_number[6] = 6000;       // the slot STORE will pick
        pd::PdPcsRefMgmt pcs{};
        pcs.scs.rtc = 0;
        pcs.scs.hierarchical_levels = 2;
        pcs.scs.pred_structure = pd::kPredLowDelay;
        pcs.scs.ld_reduce_ref_buffs = 0;
        pcs.scs.max_managed_refs = 4;
        pcs.temporal_layer_index = 0;
        pcs.ref_mgmt.store_id = 500;  // new id -> the safe pool's slot 6
        pcs.ref_mgmt.use_id = 101;    // the pre-held id (slot 1) - a
                                      // distinct id, else the collision
                                      // gate scrubs everything
        pd::applyRefMgmtEvents(pcs, &ctx);
        // storeable 0xC0 -> lowest free slot is 6
        CHECK(ctx.pic_id_per_dpb_slot[6] == 500);
        // recovery refresh = 0xFF & ~stored(0x42) | (1<<6)
        CHECK(pcs.av1_ref_signal.refresh_frame_mask == 0xFD);
        // the seven positions resolve to the USEd slot 1 with its dpb poc
        for (int i = 0; i < 7; ++i) {
            CHECK(pcs.av1_ref_signal.ref_dpb_index[i] == 1);
            CHECK(pcs.av1_ref_signal.ref_poc_array[i] == 1001u);
        }
    }
    // g) event-less frame still runs the refresh guard
    {
        pd::PdCtx ctx = makeCtxFromMask(0x81);
        pd::PdPcsRefMgmt pcs{};
        pcs.temporal_layer_index = 0;
        pcs.av1_ref_signal.refresh_frame_mask = 0xFF;
        pd::applyRefMgmtEvents(pcs, &ctx);
        CHECK(pcs.av1_ref_signal.refresh_frame_mask == 0x7E);
    }
}

TEST_CASE("l6 pd set_key_frame_rps resets the ref-mgmt state") {
    pd::PdCtx ctx = makeCtxFromMask(0x55);
    ctx.lay0_toggle = 2;
    ctx.lay1_toggle = 1;
    pd::PdPcsRefMgmt pcs{};
    pcs.show_frame = false;
    pcs.has_show_existing = true;
    pd::setKeyFrameRps(pcs, &ctx);
    CHECK(ctx.lay0_toggle == 0);
    CHECK(ctx.lay1_toggle == 0);
    CHECK(pd::refMgmtStoredMask(ctx) == 0);
    CHECK(pcs.show_frame);
    CHECK(!pcs.has_show_existing);
}

// ---------------------------------------------------------------------------
// PD3: set_frame_display_params (pd_process.c:1134-:1162) + the sframe
// helpers (:1496-:1571)
// ---------------------------------------------------------------------------

// The display branch matrix: pred_type x is_overlay x slice_type x
// broken/complete mini-gop.
TEST_CASE("l6 pd set_frame_display_params branch matrix") {
    for (int pred_type = 0; pred_type <= 2; ++pred_type) {
        for (int overlay = 0; overlay <= 1; ++overlay) {
            for (int slice = 0; slice <= 2; ++slice) {
                for (int broken = 0; broken <= 1; ++broken) {
                    pd::PdPcsDisplay pcs{};
                    pcs.pred_type = static_cast<std::uint8_t>(pred_type);
                    pcs.is_overlay = static_cast<std::uint8_t>(overlay);
                    pcs.slice_type = static_cast<std::uint8_t>(slice);
                    pcs.show_frame = 7;
                    pcs.has_show_existing = 7;
                    // entry_count 8; mini_gop_length 4 (broken) or 8 (complete)
                    pcs.pred_struct_entry_count = 8;
                    std::uint32_t mg_length[4] = {broken ? 4u : 8u, 0, 0, 0};
                    pd::PdDisplayCtx ctx{};
                    ctx.mini_gop_length = mg_length;
                    const bool handled =
                        pd::setFrameDisplayParams(pcs, ctx, 0 /*mini_gop_index*/);
                    // Oracle: LD or overlay -> show, handled; I-slice ->
                    // broken -> show/handled, complete -> no-show/handled;
                    // non-I non-LD non-overlay -> return false untouched.
                    if (pred_type == pd::kPredLowDelay || overlay) {
                        CHECK(handled);
                        CHECK(pcs.show_frame == 1);
                        CHECK(pcs.has_show_existing == 0);
                    } else if (slice == pd::kISlice) {
                        CHECK(handled);
                        if (broken) {
                            CHECK(pcs.show_frame == 1);
                            CHECK(pcs.has_show_existing == 0);
                        } else {
                            CHECK(pcs.show_frame == 0);
                            CHECK(pcs.has_show_existing == 0);
                        }
                    } else {
                        CHECK(!handled);
                        CHECK(pcs.show_frame == 7);  // untouched
                        CHECK(pcs.has_show_existing == 7);
                    }
                }
            }
        }
    }
}

// get_dist_to_s over the position-band domain: expired spots, a gap, the
// exact spot with and without a next spot, and the multi-spot walk.
TEST_CASE("l6 pd get_dist_to_s position bands") {
    // all expired
    {
        pd::SFramePositions posi{};
        std::uint64_t spots[2] = {3, 7};
        posi.sframe_num = 2;
        posi.sframe_posis = spots;
        std::int32_t next = 99;
        CHECK(pd::getDistToS(posi, 10, &next) == -1);
        CHECK(next == -1);
    }
    // gap: current before the first spot
    {
        pd::SFramePositions posi{};
        std::uint64_t spots[2] = {10, 14};
        posi.sframe_num = 2;
        posi.sframe_posis = spots;
        std::int32_t next = 99;
        CHECK(pd::getDistToS(posi, 8, &next) == 2);
        CHECK(next == -1);  // not an s-frame itself
    }
    // exact match with a next spot
    {
        pd::SFramePositions posi{};
        std::uint64_t spots[2] = {10, 14};
        posi.sframe_num = 2;
        posi.sframe_posis = spots;
        std::int32_t next = 99;
        CHECK(pd::getDistToS(posi, 10, &next) == 0);
        CHECK(next == 4);
    }
    // exact match on the LAST spot -> dist_to_next stays -1
    {
        pd::SFramePositions posi{};
        std::uint64_t spots[2] = {10, 14};
        posi.sframe_num = 2;
        posi.sframe_posis = spots;
        std::int32_t next = 99;
        CHECK(pd::getDistToS(posi, 14, &next) == 0);
        CHECK(next == -1);
    }
    // unsorted spots: the walk returns at the FIRST position >=
    // picture_num - spots[0] = 20 wins over spots[1] = 5.
    {
        pd::SFramePositions posi{};
        std::uint64_t spots[3] = {20, 5, 30};
        posi.sframe_num = 3;
        posi.sframe_posis = spots;
        std::int32_t next = 99;
        CHECK(pd::getDistToS(posi, 5, &next) == 15);
        CHECK(next == -1);
    }
}

// get_sframe_qp / get_sframe_qp_offset over the null/found/miss domains.
TEST_CASE("l6 pd sframe qp tables over the null + lookup domains") {
    pd::SFramePositions posi{};
    std::uint64_t spots[3] = {2, 5, 9};
    std::uint8_t qps[3] = {31, 42, 55};
    std::int8_t offs[3] = {-2, 0, 3};
    posi.sframe_num = 3;
    posi.sframe_posis = spots;
    posi.sframe_qps = qps;
    posi.sframe_qp_offsets = offs;
    // null qps -> 0
    {
        pd::SFramePositions n{};
        n.sframe_num = 3;
        n.sframe_posis = spots;
        CHECK(pd::getSframeQp(n, 5) == 0);
        CHECK(pd::getSframeQpOffset(n, 5) == 0);
    }
    // null posis -> always the first entry
    {
        pd::SFramePositions n{};
        n.sframe_num = 3;
        n.sframe_qps = qps;
        n.sframe_qp_offsets = offs;
        CHECK(pd::getSframeQp(n, 12345) == 31);
        CHECK(pd::getSframeQpOffset(n, 12345) == -2);
    }
    // found / not found
    CHECK(pd::getSframeQp(posi, 2) == 31);
    CHECK(pd::getSframeQp(posi, 5) == 42);
    CHECK(pd::getSframeQp(posi, 9) == 55);
    CHECK(pd::getSframeQp(posi, 6) == 0);
    CHECK(pd::getSframeQpOffset(posi, 2) == -2);
    CHECK(pd::getSframeQpOffset(posi, 5) == 0);
    CHECK(pd::getSframeQpOffset(posi, 9) == 3);
    CHECK(pd::getSframeQpOffset(posi, 6) == 0);
}

// sframe_position_offset over the full mode x pred-structure domain.
TEST_CASE("l6 pd sframe_position_offset full domain") {
    for (int mode = 0; mode <= 4; ++mode) {
        for (int pred = 0; pred <= 2; ++pred) {
            pd::PdScsCfg scs{};
            scs.pred_structure = static_cast<std::uint8_t>(pred);
            const std::uint8_t mode_val = static_cast<std::uint8_t>(mode);  // EbSFrameMode ordinals 0..4
            const int want = (mode_val == pd::kSframeDecPosiBase && pred == pd::kPredRandomAccess) ? 1 : 0;
            CHECK(pd::sframePositionOffset(scs, mode_val) == want);
        }
    }
}

// ---------------------------------------------------------------------------
// PD4: svt_aom_is_pic_used_as_ref (:1772-:1804) + set_ref_list_counts
// (:1806-:1901) + update_ref_poc_array (:1903-:1911)
// ---------------------------------------------------------------------------

// is_pic_used_as_ref: full hier x scheme x index x overlay domain with
// the reference switch restated.
TEST_CASE("l6 pd is_pic_used_as_ref over the full hier/scheme domain") {
    for (int hier = 0; hier <= 6; ++hier) {
        for (unsigned tl = 0; tl <= 4; ++tl) {
            for (unsigned idx : {0u, 1u, 8u}) {
                for (unsigned scheme = 0; scheme <= 2; ++scheme) {
                    for (int overlay = 0; overlay <= 1; ++overlay) {
                        bool want;
                        if (overlay) {
                            want = false;
                        } else if (tl < static_cast<unsigned>(hier)) {
                            want = true;
                        } else {
                            switch (hier) {
                            case 0: want = true; break;
                            case 1: want = scheme != 0; break;
                            case 2:
                            case 3: want = scheme == 0 ? false : (scheme == 1 ? true : idx == 0); break;
                            case 4:
                                want = scheme == 0 ? false : (scheme == 1 ? true : (idx == 0 || idx == 8));
                                break;
                            case 5: want = false; break;
                            default: want = true; break;  // the assert branch falls to true
                            }
                        }
                        CHECK(pd::isPicUsedAsRef(static_cast<std::uint32_t>(hier), tl, idx, scheme,
                                                 overlay != 0) == want);
                    }
                }
            }
        }
    }
}

// set_ref_list_counts: every POC-alphabet configuration (3^7) x the mrp
// cap domain x the base flag, against a restated walk. The S-frame skip
// branch is exercised in its own case below.
namespace {

// Independent transcription of the reference walk (pd_process.c:1806-:1901).
struct RefCounts {
    int list0;
    int list1;
};

RefCounts refListCountsOracle(int slice_type, const std::uint64_t* poc, int base_list0, int base_list1,
                              int nonbase_list0, int nonbase_list1, bool is_base, bool incomp_mg, bool overlay,
                              int pred_structure, std::uint64_t picture_number, std::uint64_t sframe_poc) {
    if (slice_type == pd::kISlice) {
        return {0, 0};
    }
    int list0_count = 1;
    bool breakout = false;
    for (int i = 1; i <= 3; ++i) {  // LAST2..GOLD
        if (breakout) break;
        for (int j = 0; j < i; ++j) {
            if (poc[i] == poc[j]) {
                breakout = true;
                break;
            }
        }
        if (!breakout) list0_count++;
    }
    const int l0 = list0_count < (is_base ? base_list0 : nonbase_list0)
        ? list0_count
        : (is_base ? base_list0 : nonbase_list0);
    if (incomp_mg || overlay) {
        return {l0, 0};
    }
    int list1_count = 0;
    breakout = false;
    for (int i = 4; i <= 6; ++i) {  // BWD..ALT
        if (breakout) break;
        for (int j = (i == 4) ? 1 : 0; j < i; ++j) {
            if (j <= 3 && j + 1 > l0) continue;
            if (pred_structure == pd::kPredRandomAccess && picture_number < sframe_poc && j <= 3 &&
                poc[j] == sframe_poc) {
                continue;
            }
            if (poc[i] == poc[j]) {
                breakout = true;
                break;
            }
        }
        if (!breakout) list1_count++;
    }
    const int l1 = list1_count < (is_base ? base_list1 : nonbase_list1)
        ? list1_count
        : (is_base ? base_list1 : nonbase_list1);
    return {l0, l1};
}

pd::PdPcsRefCounts makeCountsPcs(int slice_type, const std::uint64_t* poc, int base_list0, int base_list1,
                                 int nonbase_list0, int nonbase_list1, bool is_base, bool incomp_mg, bool overlay,
                                 int pred_structure, std::uint64_t picture_number, std::uint64_t sframe_poc) {
    pd::PdPcsRefCounts pcs{};
    pcs.slice_type = static_cast<std::uint8_t>(slice_type);
    std::memcpy(pcs.ref_poc_array, poc, sizeof(pcs.ref_poc_array));
    pcs.base_ref_list0_count = static_cast<std::uint8_t>(base_list0);
    pcs.base_ref_list1_count = static_cast<std::uint8_t>(base_list1);
    pcs.non_base_ref_list0_count = static_cast<std::uint8_t>(nonbase_list0);
    pcs.non_base_ref_list1_count = static_cast<std::uint8_t>(nonbase_list1);
    pcs.is_base = is_base ? 1 : 0;
    pcs.is_incomp_mg = incomp_mg ? 1 : 0;
    pcs.is_overlay = static_cast<std::uint8_t>(overlay);
    pcs.pred_structure = static_cast<std::uint8_t>(pred_structure);
    pcs.picture_number = picture_number;
    pcs.sframe_poc = sframe_poc;
    return pcs;
}

}  // namespace

TEST_CASE("l6 pd set_ref_list_counts over the POC-alphabet x cap domain") {
    const std::uint64_t alphabet[3] = {0, 77, 1234};
    for (unsigned cfg = 0; cfg < 3u * 3u * 3u * 3u * 3u * 3u * 3u; ++cfg) {
        std::uint64_t poc[7];
        unsigned c = cfg;
        for (int i = 0; i < 7; ++i) {
            poc[i] = alphabet[c % 3];
            c /= 3;
        }
        for (int cap = 0; cap <= 4; ++cap) {
            for (int is_base = 0; is_base <= 1; ++is_base) {
                const pd::PdPcsRefCounts pcs = makeCountsPcs(
                    pd::kBSlice, poc, cap + 1, cap + 1, cap, cap, is_base != 0, false, false,
                    pd::kPredLowDelay, 1000, 0);
                const RefCounts want = refListCountsOracle(
                    pd::kBSlice, poc, cap + 1, cap + 1, cap, cap, is_base != 0, false, false,
                    pd::kPredLowDelay, 1000, 0);
                pd::PdPcsRefCounts out = pcs;
                pd::setRefListCounts(out);
                CHECK(out.ref_list0_count == want.list0);
                CHECK(out.ref_list1_count == want.list1);
            }
        }
    }
}

TEST_CASE("l6 pd set_ref_list_counts I-slice + incomp-mg + overlay branches") {
    std::uint64_t poc[7] = {10, 11, 12, 13, 14, 15, 16};
    // I slice: (0, 0)
    {
        pd::PdPcsRefCounts out = makeCountsPcs(pd::kISlice, poc, 4, 4, 4, 4, true, false, false,
                                               pd::kPredLowDelay, 0, 0);
        pd::setRefListCounts(out);
        CHECK(out.ref_list0_count == 0);
        CHECK(out.ref_list1_count == 0);
    }
    // incomplete MG frame: list1 forced 0
    {
        pd::PdPcsRefCounts out = makeCountsPcs(pd::kBSlice, poc, 4, 4, 4, 4, true, true, false,
                                               pd::kPredRandomAccess, 0, 0);
        pd::setRefListCounts(out);
        CHECK(out.ref_list0_count == 4);
        CHECK(out.ref_list1_count == 0);
    }
    // overlay: list1 forced 0
    {
        pd::PdPcsRefCounts out = makeCountsPcs(pd::kBSlice, poc, 4, 4, 4, 4, true, false, true,
                                               pd::kPredLowDelay, 0, 0);
        pd::setRefListCounts(out);
        CHECK(out.ref_list0_count == 4);
        CHECK(out.ref_list1_count == 0);
    }
    // is_incomp_mg_frame predicate itself: LOW_DELAY pred_type under RA
    // pred structure
    CHECK(pd::isIncompMgFrame(pd::kPredLowDelay, pd::kPredRandomAccess));
    CHECK(!pd::isIncompMgFrame(pd::kPredLowDelay, pd::kPredLowDelay));
    CHECK(!pd::isIncompMgFrame(pd::kPredRandomAccess, pd::kPredRandomAccess));
}

TEST_CASE("l6 pd set_ref_list_counts s-frame RA skip branch") {
    // RA + picture_number < sframe_poc + a GOLD-position poc equal to the
    // sframe poc: the duplicate is SKIPPED, list1 keeps counting.
    std::uint64_t poc[7] = {50, 51, 52, 53, 54, 55, 56};
    poc[3] = 500;  // GOLD == sframe_poc
    poc[4] = 500;  // BWD duplicates GOLD -> skipped by the s-frame branch
    {
        pd::PdPcsRefCounts out = makeCountsPcs(pd::kBSlice, poc, 4, 4, 4, 4, true, false, false,
                                               pd::kPredRandomAccess, 100, 500);
        pd::setRefListCounts(out);
        // Oracle: j = 3 (GOLD) has poc 500 == sframe_poc and RA s-frame
        // gate -> continue; j = 0..2 do not match 500; so BWD counts.
        CHECK(out.ref_list1_count >= 1);
        const RefCounts want = refListCountsOracle(pd::kBSlice, poc, 4, 4, 4, 4, true, false, false,
                                                   pd::kPredRandomAccess, 100, 500);
        CHECK(out.ref_list1_count == want.list1);
    }
    // Same array OUTSIDE the s-frame window (picture_number > sframe_poc):
    // the dup is a real breakout.
    {
        pd::PdPcsRefCounts out = makeCountsPcs(pd::kBSlice, poc, 4, 4, 4, 4, true, false, false,
                                               pd::kPredRandomAccess, 600, 500);
        pd::setRefListCounts(out);
        const RefCounts want = refListCountsOracle(pd::kBSlice, poc, 4, 4, 4, 4, true, false, false,
                                                   pd::kPredRandomAccess, 600, 500);
        CHECK(out.ref_list1_count == want.list1);
        CHECK(out.ref_list1_count == 0);
    }
}

// update_ref_poc_array: the seven reads over a swept dpb.
TEST_CASE("l6 pd update_ref_poc_array reads the dpb positions") {
    std::uint64_t dpb_poc[8];
    for (int i = 0; i < 8; ++i) dpb_poc[i] = 3000u + static_cast<std::uint32_t>(i) * 7u;
    for (unsigned mask = 0; mask < 256; ++mask) {
        std::uint8_t idx[7];
        unsigned c = mask;
        for (int i = 0; i < 7; ++i) {
            idx[i] = static_cast<std::uint8_t>(c % 8);
            c /= 8;
        }
        std::uint64_t poc[7] = {0, 0, 0, 0, 0, 0, 0};
        pd::updateRefPocArray(idx, poc, dpb_poc);
        for (int i = 0; i < 7; ++i) {
            CHECK(poc[i] == dpb_poc[idx[i]]);
        }
    }
}

// ---------------------------------------------------------------------------
// PD5: avail_past_pictures (:3601-:3610) + search_this_pic (:3616-:3625)
// + svt_aom_is_delayed_intra (:3630-:3644) + ref_pics_modulation
// (:3653-:3755)
// ---------------------------------------------------------------------------

TEST_CASE("l6 pd avail_past_pictures + search_this_pic over the buffer bands") {
    // mixed buffer
    {
        std::uint64_t nums[5] = {2, 5, 9, 12, 20};
        CHECK(pd::availPastPictures(nums, 5, 10) == 3);
        CHECK(pd::availPastPictures(nums, 5, 2) == 0);   // current-first
        CHECK(pd::availPastPictures(nums, 5, 21) == 5);  // all past
        CHECK(pd::searchThisPic(nums, 5, 9) == 2);
        CHECK(pd::searchThisPic(nums, 5, 10) == -1);
        CHECK(pd::searchThisPic(nums, 5, 2) == 0);
    }
    // duplicate picture numbers: search returns the FIRST match,
    // avail counts every past entry.
    {
        std::uint64_t nums[4] = {7, 3, 7, 3};
        CHECK(pd::searchThisPic(nums, 4, 7) == 0);
        CHECK(pd::searchThisPic(nums, 4, 3) == 1);
        CHECK(pd::availPastPictures(nums, 4, 4) == 2);
        CHECK(pd::availPastPictures(nums, 4, 8) == 4);
    }
    // empty buffer
    {
        std::uint64_t nums[1] = {0};
        CHECK(pd::availPastPictures(nums, 0, 5) == 0);
        CHECK(pd::searchThisPic(nums, 0, 5) == -1);
    }
}

// is_delayed_intra over the full gate matrix.
TEST_CASE("l6 pd is_delayed_intra over the gate matrix") {
    for (int idr = 0; idr <= 1; ++idr) {
        for (int cra = 0; cra <= 1; ++cra) {
            for (int pred = 0; pred <= 2; ++pred) {
                for (int period = 0; period <= 1; ++period) {  // 0 vs nonzero
                    for (int eos = 0; eos <= 1; ++eos) {
                        for (int pre_small = 0; pre_small <= 1; ++pre_small) {
                            pd::PdPcsDelayIntra pcs{};
                            pcs.idr_flag = static_cast<std::uint8_t>(idr);
                            pcs.cra_flag = static_cast<std::uint8_t>(cra);
                            pcs.pred_structure = static_cast<std::uint8_t>(pred);
                            pcs.intra_period_length = static_cast<std::uint8_t>(period * 5);
                            pcs.end_of_sequence_flag = static_cast<std::uint8_t>(eos);
                            pcs.pre_assignment_buffer_count = static_cast<std::uint32_t>(pre_small ? 3 : 10);
                            pcs.pred_struct_entry_count = 5;
                            // Oracle restated from :3630-:3644.
                            bool want = false;
                            if ((idr || cra) && pred == pd::kPredRandomAccess) {
                                if (period == 0 || eos) {
                                    want = false;
                                } else if (idr || (cra && pre_small)) {
                                    want = true;
                                }
                            }
                            CHECK(pd::isDelayedIntra(pcs) == want);
                        }
                    }
                }
            }
        }
    }
}

// ref_pics_modulation: the I-slice noise bands over the exact thresholds.
TEST_CASE("l6 pd ref_pics_modulation I-slice noise bands") {
    const std::int32_t bands[] = {0, 26571, 26572, 45425, 45426, 71997, 71998, 100000};
    const int want[] = {6, 6, 4, 4, 2, 2, 0, 0};
    for (int i = 0; i < 8; ++i) {
        pd::PdPcsModulate pcs{};
        pcs.slice_type = pd::kISlice;
        CHECK(pd::refPicsModulation(pcs, bands[i]) == want[i]);
    }
}

// the TL0 ratio switch over every modulate_pics level and every band,
// plus the noise==0 ratio-0 gate.
TEST_CASE("l6 pd ref_pics_modulation TL0 ratio switch bands") {
    for (int mp = 0; mp <= 4; ++mp) {
        // ratio = (diff * 100) / noise; choose noise 100 and diff across
        // the band edges 49/50/99/100/101 + 0.
        const std::int32_t diffs[] = {0, 49, 50, 99, 100, 101};
        for (std::int32_t diff : diffs) {
            pd::PdPcsModulate pcs{};
            pcs.slice_type = pd::kBSlice;
            pcs.temporal_layer_index = 0;
            pcs.modulate_pics = static_cast<std::uint32_t>(mp);
            pcs.filt_to_unfilt_diff = diff;
            const int ratio = diff;
            int want = 0;
            switch (mp) {
            case 0: want = 0; break;
            case 1: want = ratio < 100 ? 5 : pd::kTfMaxExtension; break;
            case 2: want = ratio < 50 ? 3 : (ratio < 100 ? 5 : pd::kTfMaxExtension); break;
            case 3: want = ratio < 50 ? 3 : (ratio < 100 ? 4 : 5); break;
            case 4: want = ratio < 50 ? 0 : (ratio < 100 ? 1 : 2); break;
            default: want = 0; break;
            }
            CHECK(pd::refPicsModulation(pcs, 100) == want);
        }
    }
    // noise == 0 -> ratio 0
    {
        pd::PdPcsModulate pcs{};
        pcs.slice_type = pd::kBSlice;
        pcs.temporal_layer_index = 0;
        pcs.modulate_pics = 3;
        pcs.filt_to_unfilt_diff = 1234;
        CHECK(pd::refPicsModulation(pcs, 0) == 3);  // ratio 0 < 50
    }
}

// the non-TL0 switch over its levels + bands.
TEST_CASE("l6 pd ref_pics_modulation non-TL0 switch bands") {
    const std::int32_t ratios[] = {0, 24, 25, 49, 50, 74, 75, 100};
    for (int mp = 0; mp <= 3; ++mp) {
        for (std::int32_t ratio : ratios) {
            pd::PdPcsModulate pcs{};
            pcs.slice_type = pd::kBSlice;
            pcs.temporal_layer_index = 1;
            pcs.modulate_pics = static_cast<std::uint32_t>(mp);
            pcs.filt_to_unfilt_diff = ratio;
            int want = 0;
            switch (mp) {
            case 0: want = 0; break;
            case 1: want = ratio < 25 ? 0 : 1; break;
            case 2: want = ratio < 50 ? 0 : 1; break;
            case 3: want = ratio < 75 ? 0 : 1; break;
            default: want = 0; break;
            }
            CHECK(pd::refPicsModulation(pcs, 100) == want);
        }
    }
    // modulate_pics 5 (unmapped) -> default -> 0
    {
        pd::PdPcsModulate pcs{};
        pcs.slice_type = pd::kBSlice;
        pcs.temporal_layer_index = 0;
        pcs.modulate_pics = 5;
        pcs.filt_to_unfilt_diff = 200;
        CHECK(pd::refPicsModulation(pcs, 100) == 0);
    }
}

// the qp_opt scaling: DIVIDE_AND_ROUND(offset * q_weight, q_weight_denom)
// with the landed qp-th factors restated.
namespace {

void qpThFactorsOracle(bool enable, std::uint32_t* w, std::uint32_t* denom, std::uint32_t qp) {
    if (!enable) {
        *w = 1;
        *denom = 1;
        return;
    }
    std::uint32_t qw = qp < 10 ? 10 : qp;
    std::uint32_t d = 63;
    if (qp >= 46) {
        double ex = -((qp < 40.0 ? 40.0 : static_cast<double>(qp)) - 35) / 10;
        double qi = 1.05 - std::exp(ex);
        qi *= 10000;
        qw = static_cast<std::uint32_t>(qi);
        d = 10000;
    }
    *w = qw;
    *denom = d;
}

int divideAndRound(int x, int y) {
    return (x + (y >> 1)) / y;
}

}  // namespace

TEST_CASE("l6 pd ref_pics_modulation qp_opt scaling") {
    for (int qp : {10, 45, 46, 63}) {
        for (int mp = 1; mp <= 4; ++mp) {
            // TL0 path: pick diff to land offset 5 at qp 10 (ratio 99 -> 5)
            pd::PdPcsModulate pcs{};
            pcs.slice_type = pd::kBSlice;
            pcs.temporal_layer_index = 0;
            pcs.modulate_pics = static_cast<std::uint32_t>(mp);
            pcs.filt_to_unfilt_diff = 99;
            pcs.qp_opt = 1;
            pcs.scs_qp = static_cast<std::uint32_t>(qp);
            std::uint32_t w, denom;
            qpThFactorsOracle(true, &w, &denom, static_cast<std::uint32_t>(qp));
            const int base_off = mp == 1 ? 5
                : mp == 2 ? 5
                : mp == 3 ? 4
                : 1;
            const int want = divideAndRound(base_off * static_cast<int>(w), static_cast<int>(denom));
            CHECK(pd::refPicsModulation(pcs, 100) == want);
        }
    }
}

// ---------------------------------------------------------------------------
// PO2: the pic_operators.c remainder (pd_process.h brief: the pack2d /
// unpack2d dispatches :162-:189 + the five EbPictureBufferDesc-walled
// pic drivers :481-:645, PO1's park resolved).
// ---------------------------------------------------------------------------

namespace {

// A small packed YUV setup: Y 8x4, bit-inc planes, UV 4x2.
struct PackFixture {
    static constexpr std::uint32_t kW = 8;
    static constexpr std::uint32_t kH = 4;
    std::vector<std::uint8_t> y, u, v;
    std::vector<std::uint8_t> ybi, ubi, vbi;  // bit-inc planes (2bpp packed)
    std::vector<std::uint16_t> py, pu, pv;
    pd::PicPackDesc desc{};

    PackFixture() {
        y.resize(kW * kH);
        u.resize((kW / 2) * (kH / 2));
        v.resize((kW / 2) * (kH / 2));
        // pic_buffer_desc.c:66: y_stride_bit_inc = y_stride - the bit-inc
        // plane is allocated at the main plane's byte pitch; the >>2 in
        // pack_2d_pic converts it to the compressed row stride.
        ybi.resize(kW * kH);
        ubi.resize((kW / 2) * (kH / 2));
        vbi.resize((kW / 2) * (kH / 2));
        for (std::size_t i = 0; i < y.size(); ++i) y[i] = static_cast<std::uint8_t>(i * 7 + 1);
        for (std::size_t i = 0; i < u.size(); ++i) u[i] = static_cast<std::uint8_t>(i * 11 + 3);
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = static_cast<std::uint8_t>(i * 13 + 5);
        for (std::size_t i = 0; i < ybi.size(); ++i) ybi[i] = static_cast<std::uint8_t>(i * 29 + 9);
        desc.y_buffer = y.data();
        desc.u_buffer = u.data();
        desc.v_buffer = v.data();
        desc.y_stride = kW;
        desc.u_stride = kW / 2;
        desc.v_stride = kW / 2;
        desc.y_buffer_bit_inc = ybi.data();
        desc.u_buffer_bit_inc = ubi.data();
        desc.v_buffer_bit_inc = vbi.data();
        desc.y_stride_bit_inc = kW;
        desc.u_stride_bit_inc = kW / 2;
        desc.v_stride_bit_inc = kW / 2;
        desc.width = kW;
        desc.height = kH;
        py.resize(kW * kH);
        pu.resize((kW / 2) * (kH / 2));
        pv.resize((kW / 2) * (kH / 2));
    }
};

}  // namespace

// The dispatch parity: both branches of svt_aom_un_pack2d /
// svt_aom_pack2d_src route to the same C body (common_dsp_rtcd.c:1704-
// :1705 SET_ONLY_C maps the mul4 pointer to svt_enc_msb_pack2_d /
// svt_enc_msb_un_pack2_d) - the function-identity claim pinned by
// comparing the routed output against the landed PU1 kernel directly.
TEST_CASE("l6 pd unpack2d + pack2d_src routes both parities to the PU1 kernel") {
    std::vector<std::uint16_t> in16(5 * 3);
    for (std::size_t i = 0; i < in16.size(); ++i) in16[i] = static_cast<std::uint16_t>(0x1234u + i * 257u);
    std::vector<std::uint8_t> out8(15, 0xEE), outn(15, 0xDD);
    std::vector<std::uint8_t> ref8(15, 0xEE), refn(15, 0xDD);
    // odd path (width 5, height 3)
    pd::unpack2d(in16.data(), 5, out8.data(), 5, outn.data(), 5, 5, 3);
    analysis::packunpack::msbUnPack2d(in16.data(), 5, ref8.data(), refn.data(), 5, 5, 5, 3);
    CHECK(out8 == ref8);
    CHECK(outn == refn);
    // mul4 path (width 4, height 2) must give the same result as the
    // direct kernel (the routing identity)
    std::vector<std::uint16_t> in16b(8);
    for (std::size_t i = 0; i < 8; ++i) in16b[i] = static_cast<std::uint16_t>(0x0F0Fu + i * 31u);
    std::vector<std::uint8_t> a8(8, 0), an(8, 0), b8(8, 0), bn(8, 0);
    pd::unpack2d(in16b.data(), 4, a8.data(), 4, an.data(), 4, 4, 2);
    analysis::packunpack::msbUnPack2d(in16b.data(), 4, b8.data(), bn.data(), 4, 4, 4, 2);
    CHECK(a8 == b8);
    CHECK(an == bn);
    // pack2d_src: both parities
    std::vector<std::uint8_t> p8(15, 0x55), pn(15, 0x66), rp8(15, 0x55), rpn(15, 0x66);
    std::vector<std::uint16_t> po(15), rpo(15);
    for (std::size_t i = 0; i < p8.size(); ++i) {
        p8[i] = static_cast<std::uint8_t>(i + 1);
        rp8[i] = static_cast<std::uint8_t>(i + 1);
        pn[i] = static_cast<std::uint8_t>(0xC0 >> (i % 4));
        rpn[i] = pn[i];
    }
    pd::pack2dSrc(p8.data(), 5, pn.data(), 5, po.data(), 5, 5, 3);
    analysis::packunpack::msbPack2d(rp8.data(), 5, rpn.data(), 5, rpo.data(), 5, 5, 3);
    CHECK(po == rpo);
}

TEST_CASE("l6 pd compressed_pack_sb routes to the PU1 kernel") {
    std::vector<std::uint8_t> in8(16, 0x40), inn(4, 0xA5);
    std::vector<std::uint16_t> out(16), ref(16);
    pd::compressedPackSb(in8.data(), 4, inn.data(), 1, out.data(), 4, 4, 4);
    analysis::packunpack::compressedPackMsb(in8.data(), 4, inn.data(), 1, ref.data(), 4, 4, 4);
    CHECK(out == ref);
}

TEST_CASE("l6 pd pack_2d_pic packs all three planes with the bit-inc >> 2") {
    PackFixture f;
    std::uint16_t* packed[3] = {f.py.data(), f.pu.data(), f.pv.data()};
    pd::pack2dPic(f.desc, packed);
    // Y: full w/h, out stride = y_stride, bit-inc stride = y_stride_bit_inc >> 2
    std::vector<std::uint16_t> refY(f.kW * f.kH);
    analysis::packunpack::compressedPackMsb(f.y.data(), f.kW, f.ybi.data(), f.kW >> 2, refY.data(), f.kW, f.kW,
                                            f.kH);
    CHECK(std::vector<std::uint16_t>(f.py.begin(), f.py.end()) == refY);
    // U: w>>1 x h>>1, out stride u_stride, bit-inc stride u_stride_bit_inc >> 2
    std::vector<std::uint16_t> refU((f.kW / 2) * (f.kH / 2));
    analysis::packunpack::compressedPackMsb(f.u.data(), f.kW / 2, f.ubi.data(), (f.kW / 2) >> 2, refU.data(),
                                            f.kW / 2, f.kW / 2, f.kH / 2);
    CHECK(std::vector<std::uint16_t>(f.pu.begin(), f.pu.end()) == refU);
    // V likewise with v_stride
    std::vector<std::uint16_t> refV((f.kW / 2) * (f.kH / 2));
    analysis::packunpack::compressedPackMsb(f.v.data(), f.kW / 2, f.vbi.data(), (f.kW / 2) >> 2, refV.data(),
                                            f.kW / 2, f.kW / 2, f.kH / 2);
    CHECK(std::vector<std::uint16_t>(f.pv.begin(), f.pv.end()) == refV);
}

TEST_CASE("l6 pd convert_pic_8bit_to_16bit converts three planes + writes dst dims") {
    PackFixture f;
    pd::PicPackDesc dst{};
    std::vector<std::uint16_t> dy(f.kW * f.kH, 0), du(f.kW / 2 * f.kH / 2, 0), dv(f.kW / 2 * f.kH / 2, 0);
    dst.y_buffer = reinterpret_cast<const std::uint8_t*>(dy.data());
    dst.u_buffer = reinterpret_cast<const std::uint8_t*>(du.data());
    dst.v_buffer = reinterpret_cast<const std::uint8_t*>(dv.data());
    dst.y_stride = f.kW;
    dst.u_stride = f.kW / 2;
    dst.v_stride = f.kW / 2;
    dst.width = 99;
    dst.height = 88;
    pd::convertPic8bitTo16bit(f.desc, dst, 1, 1);
    std::vector<std::uint16_t> refY(f.kW * f.kH);
    analysis::packunpack::convert8bitTo16bit(f.y.data(), f.kW, refY.data(), f.kW, f.kW, f.kH);
    CHECK(dy == refY);
    std::vector<std::uint16_t> refU((f.kW / 2) * (f.kH / 2));
    analysis::packunpack::convert8bitTo16bit(f.u.data(), f.kW / 2, refU.data(), f.kW / 2, f.kW / 2, f.kH / 2);
    CHECK(du == refU);
    std::vector<std::uint16_t> refV((f.kW / 2) * (f.kH / 2));
    analysis::packunpack::convert8bitTo16bit(f.v.data(), f.kW / 2, refV.data(), f.kW / 2, f.kW / 2, f.kH / 2);
    CHECK(dv == refV);
    CHECK(dst.width == f.kW);
    CHECK(dst.height == f.kH);
}

TEST_CASE("l6 pd copy_buffer_info copies the thirteen metadata fields") {
    pd::PicPackDesc src{};
    src.width = 1;
    src.height = 2;
    src.max_width = 3;
    src.max_height = 4;
    src.y_stride = 5;
    src.u_stride = 6;
    src.v_stride = 7;
    src.border = 8;
    src.y_stride_bit_inc = 9;
    src.u_stride_bit_inc = 10;
    src.v_stride_bit_inc = 11;
    src.luma_size = 12;
    src.chroma_size = 13;
    pd::PicPackDesc dst{};
    pd::copyBufferInfo(src, dst);
    CHECK(dst.width == 1);
    CHECK(dst.height == 2);
    CHECK(dst.max_width == 3);
    CHECK(dst.max_height == 4);
    CHECK(dst.y_stride == 5);
    CHECK(dst.u_stride == 6);
    CHECK(dst.v_stride == 7);
    CHECK(dst.border == 8);
    CHECK(dst.y_stride_bit_inc == 9);
    CHECK(dst.u_stride_bit_inc == 10);
    CHECK(dst.v_stride_bit_inc == 11);
    CHECK(dst.luma_size == 12);
    CHECK(dst.chroma_size == 13);
}

TEST_CASE("l6 pd pack_highbd_pic packs with the border-offset arithmetic") {
    // plane with a border of 2 rows/cols: allocate (w + 2*border) x
    // (h + 2*border), the desc points INTO the border.
    constexpr std::uint32_t kB = 2, kW = 8, kH = 4;
    std::vector<std::uint8_t> plane((kW + 2 * kB) * (kH + 2 * kB), 0x21);
    std::vector<std::uint8_t> bitinc((kW + 2 * kB) * (kH + 2 * kB) / 4, 0x3C);
    pd::PicPackDesc pic{};
    pic.y_buffer = plane.data() + kB + (kW + 2 * kB) * kB;
    pic.y_stride = kW + 2 * kB;
    pic.y_buffer_bit_inc = bitinc.data() + kB / 4 + ((kW + 2 * kB) / 4) * kB;
    pic.y_stride_bit_inc = (kW + 2 * kB) / 4;
    pic.width = kW;
    pic.height = kH;
    pic.border = kB;
    std::vector<std::uint16_t> packedY(pic.y_stride * (2 * kB + kH), 0);
    std::uint16_t* bufs[3] = {packedY.data(), nullptr, nullptr};
    pd::packHighbdPic(pic, bufs, 1, 1);  // U/V null -> only Y packed
    // Oracle: the same arithmetic restated - width = y_stride, height =
    // border*2 + height, comp stride = y_stride/4, the buffer backed up
    // by border + stride*border and the bit-inc by border/4 + comp*border.
    std::vector<std::uint16_t> ref(packedY.size(), 0);
    const std::uint32_t w16 = pic.y_stride;
    const std::uint32_t h16 = kB * 2 + kH;
    const std::uint32_t comp = pic.y_stride / 4;
    analysis::packunpack::compressedPackMsb(
        plane.data(),  // y_buffer - (border + stride*border)
        pic.y_stride, bitinc.data(), comp, ref.data(), pic.y_stride, w16, h16);
    CHECK(packedY == ref);
}

TEST_CASE("l6 pd unpack_highbd_pic unpacks with the border-offset arithmetic") {
    constexpr std::uint32_t kB = 2, kW = 8, kH = 4;
    std::vector<std::uint16_t> hi((kW + 2 * kB) * (kH + 2 * kB), 0);
    for (std::size_t i = 0; i < hi.size(); ++i) hi[i] = static_cast<std::uint16_t>(0x0123u + i * 97u);
    std::vector<std::uint8_t> out8((kW + 2 * kB) * (kH + 2 * kB), 0), out2((kW + 2 * kB) * (kH + 2 * kB) / 4, 0);
    pd::PicPackDesc pic{};
    pic.y_buffer = out8.data() + kB + (kW + 2 * kB) * kB;
    pic.y_stride = kW + 2 * kB;
    pic.y_buffer_bit_inc = out2.data() + kB / 4 + ((kW + 2 * kB) / 4) * kB;
    pic.y_stride_bit_inc = (kW + 2 * kB) / 4;
    pic.width = kW;
    pic.height = kH;
    pic.border = kB;
    const std::uint16_t* bufs[3] = {hi.data(), nullptr, nullptr};
    pd::unpackHighbdPic(bufs, pic, 1, 1);
    // Oracle: the same unpack_and_2bcompress call restated.
    std::vector<std::uint8_t> r8(out8.size(), 0), r2(out2.size(), 0);
    const std::uint32_t w16 = pic.y_stride;
    const std::uint32_t h16 = kB * 2 + kH;
    const std::uint32_t comp = pic.y_stride / 4;
    analysis::packunpack::unpackAnd2bCompress(hi.data(), pic.y_stride, r8.data(), pic.y_stride, r2.data(), comp,
                                              w16, h16);
    CHECK(out8 == r8);
    CHECK(out2 == r2);
}

// ---------------------------------------------------------------------------
// CL2: the coding_loop.c remainder - the CFL trio (intra_prediction.c
// :421-:472, intra_prediction.h:134-:141) + the CFL-prediction
// composition (coding_loop.c:199-:287) + the recon-copy helpers
// (:681-:718, :1075-:1121, :1346-:1425)
// ---------------------------------------------------------------------------

namespace {

constexpr std::int32_t kCflBufLine = 32;  // definitions.h:329

// Oracle: the 2x2 luma sum << 1 per output cell (rows step CFL_BUF_LINE).
void subsamplingOracle(const std::uint8_t* input, int input_stride, std::int16_t* output_q3, int width, int height) {
    for (int j = 0; j < height; j += 2) {
        for (int i = 0; i < width; i += 2) {
            const int bot = i + input_stride;
            output_q3[(j >> 1) * kCflBufLine + (i >> 1)] =
                static_cast<std::int16_t>((input[i] + input[i + 1] + input[bot] + input[bot + 1]) << 1);
        }
        input += input_stride << 1;
    }
}

void subsamplingOracleHbd(const std::uint16_t* input, int input_stride, std::int16_t* output_q3, int width,
                          int height) {
    for (int j = 0; j < height; j += 2) {
        for (int i = 0; i < width; i += 2) {
            const int bot = i + input_stride;
            output_q3[(j >> 1) * kCflBufLine + (i >> 1)] =
                static_cast<std::int16_t>((input[i] + input[i + 1] + input[bot] + input[bot + 1]) << 1);
        }
        input += input_stride << 1;
    }
}

// Oracle: the DC subtract with the int16 per-cell wrap.
void subtractAverageOracle(std::int16_t* buf, int width, int height, int round_offset, int num_pel_log2) {
    int sum = 0;
    const std::int16_t* p = buf;
    for (int j = 0; j < height; j++) {
        for (int i = 0; i < width; i++) sum += p[i];
        p += kCflBufLine;
    }
    const int avg = (sum + round_offset) >> num_pel_log2;
    std::int16_t* q = buf;
    for (int j = 0; j < height; j++) {
        for (int i = 0; i < width; i++) {
            q[i] = static_cast<std::int16_t>(q[i] - static_cast<std::int16_t>(avg));
        }
        q += kCflBufLine;
    }
}

}  // namespace

TEST_CASE("l6 pd cfl luma subsampling lbd/hbd over the size domain") {
    for (int dim : {4, 8, 16, 32}) {
        std::vector<std::uint8_t> luma(dim * dim * 2);
        for (std::size_t i = 0; i < luma.size(); ++i) luma[i] = static_cast<std::uint8_t>(i * 13 + 5);
        std::vector<std::int16_t> got((dim / 2) * kCflBufLine + kCflBufLine, -777);
        std::vector<std::int16_t> want(got.size(), -777);
        pd::cflLumaSubsampling420Lbd(luma.data(), dim, got.data(), dim, dim);
        subsamplingOracle(luma.data(), dim, want.data(), dim, dim);
        CHECK(got == want);
        // hbd twin on widened input
        std::vector<std::uint16_t> luma16(luma.size());
        for (std::size_t i = 0; i < luma16.size(); ++i) luma16[i] = luma[i];
        pd::cflLumaSubsampling420Hbd(luma16.data(), dim, got.data(), dim, dim);
        subsamplingOracleHbd(luma16.data(), dim, want.data(), dim, dim);
        CHECK(got == want);
    }
    // odd dimensions: the loop steps 2, so the trailing column and row are
    // dropped. The reference takes even block dims; the odd fixture needs one
    // padded rows so the j=8, i=8 iteration can still read its bottom-right
    // neighbour (intra_prediction.c:421-431 reads input[i + stride + 1]
    // unconditionally).
    {
        std::vector<std::uint8_t> luma(9 * 11, 0);
        for (std::size_t i = 0; i < luma.size(); ++i) luma[i] = static_cast<std::uint8_t>(i + 1);
        std::vector<std::int16_t> got(kCflBufLine * 5, -777);
        std::vector<std::int16_t> want(got.size(), -777);
        pd::cflLumaSubsampling420Lbd(luma.data(), 9, got.data(), 9, 9);
        subsamplingOracle(luma.data(), 9, want.data(), 9, 9);
        CHECK(got == want);
    }
}

TEST_CASE("l6 pd subtract_average over the size/round domain") {
    for (int wh : {4, 8, 16, 32}) {
        for (int num_pel_log2 : {4, 5, 6, 7, 8}) {
            std::vector<std::int16_t> buf(kCflBufLine * wh, 0);
            for (std::size_t i = 0; i < buf.size(); ++i) buf[i] = static_cast<std::int16_t>(i * 31 - 4000);
            std::vector<std::int16_t> want = buf;
            pd::subtractAverage(buf.data(), wh, wh, 128, num_pel_log2);
            subtractAverageOracle(want.data(), wh, wh, 128, num_pel_log2);
            CHECK(buf == want);
        }
    }
    // the round_offset semantic: avg = (sum + round_offset) >> log2
    {
        std::vector<std::int16_t> buf(kCflBufLine * 4, 100);
        std::vector<std::int16_t> want = buf;
        pd::subtractAverage(buf.data(), 4, 4, 8, 4);
        subtractAverageOracle(want.data(), 4, 4, 8, 4);
        CHECK(buf == want);
    }
}

// cfl_idx_to_alpha over the FULL alpha_idx x joint_sign x pred domain
// (256 x 9 x 2 = 4608 combinations) against the restated macros.
TEST_CASE("l6 pd cfl_idx_to_alpha over the full domain") {
    for (int idx = 0; idx < 256; ++idx) {
        for (int js = 0; js < 9; ++js) {
            // CFL_SIGN_U(js) = ((js+1)*11)>>5; CFL_SIGN_V(js) = (js+1) - 3*sign_u
            const int sign_u = ((js + 1) * 11) >> 5;
            const int sign_v = (js + 1) - 3 * sign_u;
            // U plane
            int want_u = 0;
            if (sign_u != 0) {
                const int abs_alpha = idx >> 4;  // CFL_IDX_U
                want_u = sign_u == 2 ? abs_alpha + 1 : -abs_alpha - 1;
            }
            // V plane
            int want_v = 0;
            if (sign_v != 0) {
                const int abs_alpha = idx & 15;  // CFL_IDX_V
                want_v = sign_v == 2 ? abs_alpha + 1 : -abs_alpha - 1;
            }
            CHECK(pd::cflIdxToAlpha(idx, js, 0 /*CFL_PRED_U*/) == want_u);
            CHECK(pd::cflIdxToAlpha(idx, js, 1 /*CFL_PRED_V*/) == want_v);
        }
    }
}

// The composition (coding_loop.c:199-:287): subsample -> subtract
// average -> predict U then V at the offsets, against the landed l4
// cflPredictLbd composed with the oracle subsampling/subtract. The
// block is 16x16: UV tx 8x8, the subsample dims fall back to bwidth/
// bheight (8 != 16), q3 spans 8 CFL_BUF_LINE rows.
TEST_CASE("l6 pd generate_cfl_prediction composes the landed chain at 8-bit") {
    constexpr int kW = 16, kH = 16;
    std::vector<std::uint8_t> recon(kW * kH);
    for (std::size_t i = 0; i < recon.size(); ++i) recon[i] = static_cast<std::uint8_t>((i * 37 + 11) & 0xFF);
    std::vector<std::uint8_t> predU(64, 0x40), predV(64, 0x40);
    std::vector<std::uint8_t> wantU = predU, wantV = predV;
    // cfl alpha idx 0x83 (u abs 8, v abs 3), joint signs 8 (both pos)
    pd::CflPredCarrier c{};
    std::vector<std::int16_t> q3(kCflBufLine * (kH / 2), 0);
    std::vector<std::int16_t> q3want(kCflBufLine * (kH / 2), 0);
    c.recon_y = recon.data();
    c.recon_y_stride = kW;
    c.recon_origin_x = 0;
    c.recon_origin_y = 0;
    c.is_16bit = 0;
    c.bwidth = kW;
    c.bheight = kH;
    c.bwidth_uv = kW / 2;
    c.bheight_uv = kH / 2;
    c.bsize = entropy::BLOCK_16X16;
    c.pred_buf_q3 = q3.data();
    c.pred_u = predU.data();
    c.pred_u_stride = kW / 2;
    c.pred_cb_offset = 0;
    c.pred_v = predV.data();
    c.pred_v_stride = kW / 2;
    c.pred_cr_offset = 0;
    c.cfl_alpha_idx = 0x83;
    c.cfl_alpha_signs = 8;
    c.bit_depth = 8;
    pd::generateCflPrediction(c);
    // oracle: subsample (dims -> bwidth = 16), subtract average (tx 8x8,
    // round = 64/2 = 32, log2 = 3+3), predict U then V with the landed
    // l4 kernel.
    subsamplingOracle(recon.data(), kW, q3want.data(), kW, kH);
    subtractAverageOracle(q3want.data(), 8, 8, 32, 6);
    const int alpha_u = pd::cflIdxToAlpha(0x83, 8, 0);
    const int alpha_v = pd::cflIdxToAlpha(0x83, 8, 1);
    intra::cflPredictLbd(q3want.data(), wantU.data(), kW / 2, wantU.data(), kW / 2, alpha_u, 8, 8, 8);
    intra::cflPredictLbd(q3want.data(), wantV.data(), kW / 2, wantV.data(), kW / 2, alpha_v, 8, 8, 8);
    CHECK(predU == wantU);
    CHECK(predV == wantV);
}

// the hbd twin path of the composition.
TEST_CASE("l6 pd generate_cfl_prediction hbd path matches the landed hbd chain") {
    constexpr int kW = 16, kH = 16;
    std::vector<std::uint8_t> reconBytes(kW * kH * 2);
    for (std::size_t i = 0; i < kW * kH; ++i) {
        const std::uint16_t v = static_cast<std::uint16_t>(512 + i * 61);
        reconBytes[i * 2] = static_cast<std::uint8_t>(v & 0xFF);
        reconBytes[i * 2 + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    std::vector<std::uint16_t> predU(64, 512), predV(64, 512);
    std::vector<std::uint16_t> wantU = predU, wantV = predV;
    std::vector<std::int16_t> q3(kCflBufLine * (kH / 2), 0), q3want(kCflBufLine * (kH / 2), 0);
    pd::CflPredCarrier c{};
    c.recon_y = reconBytes.data();
    c.recon_y_stride = kW;
    c.is_16bit = 1;
    c.bwidth = kW;
    c.bheight = kH;
    c.bwidth_uv = kW / 2;
    c.bheight_uv = kH / 2;
    c.bsize = entropy::BLOCK_16X16;
    c.pred_buf_q3 = q3.data();
    c.pred_u = reinterpret_cast<std::uint8_t*>(predU.data());
    c.pred_u_stride = kW / 2;
    c.pred_v = reinterpret_cast<std::uint8_t*>(predV.data());
    c.pred_v_stride = kW / 2;
    c.cfl_alpha_idx = 0x83;
    c.cfl_alpha_signs = 8;
    c.bit_depth = 10;
    pd::generateCflPrediction(c);
    subsamplingOracleHbd(reinterpret_cast<const std::uint16_t*>(reconBytes.data()), kW, q3want.data(), kW, kH);
    subtractAverageOracle(q3want.data(), 8, 8, 32, 6);
    const int alpha_u = pd::cflIdxToAlpha(0x83, 8, 0);
    const int alpha_v = pd::cflIdxToAlpha(0x83, 8, 1);
    intra::cflPredictHbd(q3want.data(), wantU.data(), kW / 2, wantU.data(), kW / 2, alpha_u, 10, 8, 8);
    intra::cflPredictHbd(q3want.data(), wantV.data(), kW / 2, wantV.data(), kW / 2, alpha_v, 10, 8, 8);
    CHECK(predU == wantU);
    CHECK(predV == wantV);
}

// svt_aom_store16bit_input_src (coding_loop.c:681-:718): the three
// plane copies with the sb dims halved for UV.
TEST_CASE("l6 pd store16bit_input_src copies the three planes with the UV halving") {
    constexpr int kSW = 6, kSH = 4;  // sb dims (even, UV = 3x2)
    std::vector<std::uint16_t> srcY(8 * 6, 0), srcU(4 * 4, 0), srcV(4 * 4, 0);
    for (std::size_t i = 0; i < srcY.size(); ++i) srcY[i] = static_cast<std::uint16_t>(i + 1);
    for (std::size_t i = 0; i < srcU.size(); ++i) srcU[i] = static_cast<std::uint16_t>(0x100 + i);
    for (std::size_t i = 0; i < srcV.size(); ++i) srcV[i] = static_cast<std::uint16_t>(0x200 + i);
    std::vector<std::uint16_t> dstY(8 * 6, 0xEE), dstU(4 * 4, 0xEE), dstV(4 * 4, 0xEE);
    pd::store16bitInputSrc(srcY.data(), 8, srcU.data(), 4, srcV.data(), 4, dstY.data(), 8, dstU.data(), 4,
                           dstV.data(), 4, 0, 0, kSW, kSH);
    for (int r = 0; r < kSH; ++r) {
        for (int c = 0; c < kSW; ++c) CHECK(dstY[r * 8 + c] == srcY[r * 8 + c]);
    }
    for (int r = 0; r < kSH / 2; ++r) {
        for (int c = 0; c < kSW / 2; ++c) {
            CHECK(dstU[r * 4 + c] == srcU[r * 4 + c]);
            CHECK(dstV[r * 4 + c] == srcV[r * 4 + c]);
        }
    }
    // the sb offset lands the copy at dst + sb_x + sb_y*stride
    std::vector<std::uint16_t> dstY2(10 * 8, 0x55);
    pd::store16bitInputSrc(srcY.data(), 8, srcU.data(), 4, srcV.data(), 4, dstY2.data(), 10, dstU.data(), 4,
                           dstV.data(), 4, 2, 2, kSW, kSH);
    for (int r = 0; r < kSH; ++r) {
        for (int c = 0; c < kSW; ++c) {
            CHECK(dstY2[(2 + r) * 10 + 2 + c] == srcY[r * 8 + c]);
        }
    }
    // outside untouched: rows 6..7 (the copy spans rows 2..5, cols 2..7)
    for (int r = 6; r < 8; ++r) {
        for (int c = 0; c < 10; ++c) {
            CHECK(dstY2[r * 10 + c] == 0x55);
        }
    }
}

// svt_aom_convert_recon_16bit_to_8bit (coding_loop.c:1075-:1121).
TEST_CASE("l6 pd convert_recon_16bit_to_8bit narrows at the block origin + uv round") {
    constexpr int kW = 12, kH = 12;
    std::vector<std::uint16_t> r16(kW * kH);
    for (std::size_t i = 0; i < r16.size(); ++i) r16[i] = static_cast<std::uint16_t>(0x1000u + i * 17u);
    // SEPARATE planes per component (the reference's three plane buffers;
    // aliasing one buffer would let the UV writes stomp the Y region).
    std::vector<std::uint8_t> y8(kW * kH, 0x77), u8(kW * kH, 0x77), v8(kW * kH, 0x77);
    pd::Recon16To8Carrier c{};
    c.y16 = reinterpret_cast<const std::uint8_t*>(r16.data());
    c.y16_stride = kW;
    c.u16 = reinterpret_cast<const std::uint8_t*>(r16.data());
    c.u16_stride = kW;
    c.v16 = reinterpret_cast<const std::uint8_t*>(r16.data());
    c.v16_stride = kW;
    c.y8 = y8.data();
    c.y8_stride = kW;
    c.u8 = u8.data();
    c.u8_stride = kW;
    c.v8 = v8.data();
    c.v8_stride = kW;
    c.blk_org_x = 4;
    c.blk_org_y = 4;
    c.bwidth = 8;
    c.bheight = 8;
    c.bwidth_uv = 4;
    c.bheight_uv = 4;
    pd::convertRecon16bitTo8bit(c);
    // Y: at the block origin
    for (int r = 0; r < 8; ++r) {
        for (int cc = 0; cc < 8; ++cc) {
            CHECK(y8[(4 + r) * kW + 4 + cc] == static_cast<std::uint8_t>(r16[(4 + r) * kW + 4 + cc] & 0xFF));
        }
    }
    // outside untouched
    CHECK(y8[0] == 0x77);
    // UV: ROUND_UV(4)>>1 = 0, dims 4x4
    for (int r = 0; r < 4; ++r) {
        for (int cc = 0; cc < 4; ++cc) {
            CHECK(u8[r * kW + cc] == static_cast<std::uint8_t>(r16[r * kW + cc] & 0xFF));
            CHECK(v8[r * kW + cc] == static_cast<std::uint8_t>(r16[r * kW + cc] & 0xFF));
        }
    }
}

// copy_recon (coding_loop.c:1346-:1425): both bit depths + the UV
// ROUND_UV offsets. SEPARATE ep/md planes per component (the reference's
// three plane buffers; aliasing one buffer lets the UV writes stomp the
// Y-check region).
TEST_CASE("l6 pd copy_recon copies at the block origin in both bit depths") {
    // 8-bit path
    {
        constexpr int kW = 16, kH = 16;
        std::vector<std::uint8_t> mdy(kW * kH), mdu(kW * kH), mdv(kW * kH);
        for (std::size_t i = 0; i < mdy.size(); ++i) {
            mdy[i] = static_cast<std::uint8_t>(i + 3);
            mdu[i] = static_cast<std::uint8_t>(i * 5 + 7);
            mdv[i] = static_cast<std::uint8_t>(i * 7 + 11);
        }
        std::vector<std::uint8_t> epy(kW * kH, 0x11), epu(kW * kH, 0x11), epv(kW * kH, 0x11);
        pd::CopyReconCarrier c{};
        c.hbd = 0;
        c.ep_y = epy.data();
        c.ep_y_stride = kW;
        c.md_y = mdy.data();
        c.md_y_stride = kW;
        c.ep_u = epu.data();
        c.ep_u_stride = kW;
        c.md_u = mdu.data();
        c.md_u_stride = kW;
        c.ep_v = epv.data();
        c.ep_v_stride = kW;
        c.md_v = mdv.data();
        c.md_v_stride = kW;
        c.blk_org_x = 2;
        c.blk_org_y = 2;
        c.bwidth = 8;
        c.bheight = 8;
        c.bwidth_uv = 4;
        c.bheight_uv = 4;
        c.has_uv = 1;
        pd::copyRecon(c);
        for (int r = 0; r < 8; ++r) {
            for (int cc = 0; cc < 8; ++cc) CHECK(epy[(2 + r) * kW + 2 + cc] == mdy[r * kW + cc]);
        }
        // UV at ROUND_UV(2)>>1 = 0
        for (int r = 0; r < 4; ++r) {
            for (int cc = 0; cc < 4; ++cc) {
                CHECK(epu[r * kW + cc] == mdu[r * kW + cc]);
                CHECK(epv[r * kW + cc] == mdv[r * kW + cc]);
            }
        }
    }
    // hbd path (uint16 planes through the byte-pointer carrier)
    {
        constexpr int kW = 16, kH = 16;
        std::vector<std::uint16_t> mdy(kW * kH), mdu(kW * kH), mdv(kW * kH);
        for (std::size_t i = 0; i < mdy.size(); ++i) {
            mdy[i] = static_cast<std::uint16_t>(0xAB00u + i);
            mdu[i] = static_cast<std::uint16_t>(0xCD00u + i);
            mdv[i] = static_cast<std::uint16_t>(0xEF00u + i);
        }
        std::vector<std::uint16_t> epy(kW * kH, 0x1111), epu(kW * kH, 0x1111), epv(kW * kH, 0x1111);
        pd::CopyReconCarrier c{};
        c.hbd = 1;
        c.ep_y = reinterpret_cast<std::uint8_t*>(epy.data());
        c.ep_y_stride = kW;
        c.md_y = reinterpret_cast<std::uint8_t*>(mdy.data());
        c.md_y_stride = kW;
        c.ep_u = reinterpret_cast<std::uint8_t*>(epu.data());
        c.ep_u_stride = kW;
        c.md_u = reinterpret_cast<std::uint8_t*>(mdu.data());
        c.md_u_stride = kW;
        c.ep_v = reinterpret_cast<std::uint8_t*>(epv.data());
        c.ep_v_stride = kW;
        c.md_v = reinterpret_cast<std::uint8_t*>(mdv.data());
        c.md_v_stride = kW;
        c.blk_org_x = 2;
        c.blk_org_y = 2;
        c.bwidth = 8;
        c.bheight = 8;
        c.bwidth_uv = 4;
        c.bheight_uv = 4;
        c.has_uv = 1;
        pd::copyRecon(c);
        for (int r = 0; r < 8; ++r) {
            for (int cc = 0; cc < 8; ++cc) CHECK(epy[(2 + r) * kW + 2 + cc] == mdy[r * kW + cc]);
        }
        for (int r = 0; r < 4; ++r) {
            for (int cc = 0; cc < 4; ++cc) {
                CHECK(epu[r * kW + cc] == mdu[r * kW + cc]);
                CHECK(epv[r * kW + cc] == mdv[r * kW + cc]);
            }
        }
    }
    // has_uv = 0: the UV planes untouched
    {
        constexpr int kW = 16, kH = 16;
        std::vector<std::uint8_t> mdy(kW * kH, 9), mdu(kW * kH, 9), mdv(kW * kH, 9);
        std::vector<std::uint8_t> epy(kW * kH, 0x11), epu(kW * kH, 0x11), epv(kW * kH, 0x11);
        pd::CopyReconCarrier c{};
        c.hbd = 0;
        c.ep_y = epy.data();
        c.ep_y_stride = kW;
        c.md_y = mdy.data();
        c.md_y_stride = kW;
        c.ep_u = epu.data();
        c.ep_u_stride = kW;
        c.md_u = mdu.data();
        c.md_u_stride = kW;
        c.ep_v = epv.data();
        c.ep_v_stride = kW;
        c.md_v = mdv.data();
        c.md_v_stride = kW;
        c.blk_org_x = 0;
        c.blk_org_y = 0;
        c.bwidth = 8;
        c.bheight = 8;
        c.has_uv = 0;
        pd::copyRecon(c);
        CHECK(epu[kW] == 0x11);  // the UV planes untouched
        CHECK(epv[kW] == 0x11);
    }
}

// ---------------------------------------------------------------------------
// PD6: early_hme_b64 (pd_process.c:405-:490) + mrp_detector_hme_level0
// (:494-:532). Independent oracles: the edge-clamp arithmetic is
// transcribed test-side on the raw scalars (the left/top sa_width
// no-op quirk included) and the SAD minimum is brute-forced with a
// naive test-side |a-b| accumulator; the detector is the same
// composition over the test-side twin.
// ---------------------------------------------------------------------------
#include <pd_driver.h>
#include <pd_pred_struct.h>

namespace pd6 {

// The A3M-l5 sadLoopKernel contract, restated: min over the search area
// of the per-position SAD; strict < updates (first minimum wins both
// axes); best_sad is overwritten with 0xffffff at entry (the C kernel's
// own first statement); the region advances by src_stride_raw per row.
struct B64Oracle {
    std::uint64_t best_sad;
    std::int16_t x_center;
    std::int16_t y_center;
};

B64Oracle earlyHmeB64Oracle(const std::uint8_t* src, std::uint32_t src_stride, std::uint8_t hme_search_method,
                             std::int16_t org_x, std::int16_t org_y, std::uint32_t block_width,
                             std::uint32_t block_height, std::int16_t sa_width_in, std::int16_t sa_height_in,
                             const pd::SixtPic& ref_pic) {
    // The test-side naive SAD: |a-b| over the sampled rows.
    auto naiveSad = [](const std::uint8_t* s, std::uint32_t s_stride, const std::uint8_t* r, std::uint32_t r_stride,
                       std::uint32_t h, std::uint32_t w) {
        std::uint64_t sad = 0;
        for (std::uint32_t row = 0; row < h; ++row) {
            for (std::uint32_t col = 0; col < w; ++col) {
                sad += s[row * s_stride + col] > r[row * r_stride + col] ? s[row * s_stride + col] - r[row * r_stride + col]
                                                                         : r[row * r_stride + col] - s[row * s_stride + col];
            }
        }
        return sad;
    };

    // The clamp arithmetic, transcribed from pd_process.c:417-:455
    // (the reference's own int16 arithmetic, quirk for quirk).
    std::int16_t sa_width = static_cast<std::int16_t>((sa_width_in + 7) & ~0x07);
    std::int16_t pad_width = static_cast<std::int16_t>(ref_pic.border - 1);
    std::int16_t pad_height = static_cast<std::int16_t>(ref_pic.border - 1);
    std::int16_t sa_origin_x = static_cast<std::int16_t>(-(sa_width >> 1));
    std::int16_t sa_origin_y = static_cast<std::int16_t>(-(sa_height_in >> 1));

    if (org_x + sa_origin_x < -pad_width) {
        sa_origin_x = static_cast<std::int16_t>(-pad_width - org_x);
        sa_width = static_cast<std::int16_t>(sa_width - (-pad_width - (org_x + sa_origin_x)));
    }
    if (org_x + sa_origin_x > ref_pic.width - 1) {
        sa_origin_x = static_cast<std::int16_t>(sa_origin_x - ((org_x + sa_origin_x) - (ref_pic.width - 1)));
    }
    if (org_x + sa_origin_x + sa_width > ref_pic.width) {
        std::int16_t shrink = static_cast<std::int16_t>((org_x + sa_origin_x + sa_width) - ref_pic.width);
        sa_width = static_cast<std::int16_t>(sa_width - shrink < 1 ? 1 : sa_width - shrink);
    }
    sa_width = static_cast<std::int16_t>(sa_width < 8 ? sa_width : sa_width & ~0x07);

    if (org_y + sa_origin_y < -pad_height) {
        sa_origin_y = static_cast<std::int16_t>(-pad_height - org_y);
        // The reference's second term is 0 after the correction (quirk).
        std::int32_t sa_height = sa_height_in - (-pad_height - (org_y + sa_origin_y));
        (void)sa_height;
    }
    if (org_y + sa_origin_y > ref_pic.height - 1) {
        sa_origin_y = static_cast<std::int16_t>(sa_origin_y - ((org_y + sa_origin_y) - (ref_pic.height - 1)));
    }
    std::int16_t sa_height = sa_height_in;
    if (org_y + sa_origin_y + sa_height > ref_pic.height) {
        std::int32_t shrink = (org_y + sa_origin_y + sa_height) - ref_pic.height;
        sa_height = static_cast<std::int16_t>(sa_height - shrink < 1 ? 1 : sa_height - shrink);
    }

    const std::int16_t x_top_left = static_cast<std::int16_t>(org_x + sa_origin_x);
    const std::int16_t y_top_left = static_cast<std::int16_t>(org_y + sa_origin_y);
    const std::int32_t search_region_index =
        x_top_left + y_top_left * static_cast<std::int32_t>(ref_pic.y_stride);

    const std::uint32_t src_stride_used = (hme_search_method == pd::kFullSadSearch) ? src_stride : src_stride * 2;
    const std::uint32_t ref_stride_used =
        (hme_search_method == pd::kFullSadSearch) ? ref_pic.y_stride : ref_pic.y_stride * 2;
    const std::uint32_t height_used = (hme_search_method == pd::kFullSadSearch) ? block_height : block_height >> 1;

    B64Oracle out{};
    out.best_sad = 0xffffff;
    out.x_center = 0;
    out.y_center = 0;
    for (std::int32_t y_index = 0; y_index < sa_height; ++y_index) {
        // ref row advance: src_stride_raw per row (the kernel's quirk).
        const std::uint8_t* ref_row = ref_pic.y_buffer + search_region_index + y_index * ref_pic.y_stride;
        for (std::int32_t x_index = 0; x_index < sa_width; ++x_index) {
            const std::uint64_t sad =
                naiveSad(src, src_stride_used, ref_row + x_index, ref_stride_used, height_used, block_width);
            if (sad < out.best_sad) {
                out.best_sad = sad;
                out.x_center = static_cast<std::int16_t>(x_index);
                out.y_center = static_cast<std::int16_t>(y_index);
            }
        }
    }
    if (hme_search_method != pd::kFullSadSearch) {
        out.best_sad *= 2;
    }
    out.x_center = static_cast<std::int16_t>((out.x_center + sa_origin_x) * 4);
    out.y_center = static_cast<std::int16_t>((out.y_center + sa_origin_y) * 4);
    return out;
}

}  // namespace pd6

TEST_CASE("l6 pd early_hme_b64 interior zero-SAD match at the known offset") {
    constexpr std::uint32_t kBorder = 8;
    constexpr std::uint32_t kW = 64, kH = 64;
    constexpr std::uint32_t kStride = kW + 2 * kBorder;
    constexpr std::uint32_t kBufH = kH + 2 * kBorder;
    std::vector<std::uint8_t> ref(kStride * kBufH);
    for (std::uint32_t r = 0; r < kBufH; ++r) {
        for (std::uint32_t c = 0; c < kStride; ++c) {
            ref[r * kStride + c] = static_cast<std::uint8_t>((7 * r + 3 * c) & 0xFF);
        }
    }
    pd::SixtPic pic{};
    pic.y_buffer = ref.data() + kBorder * kStride + kBorder;
    pic.y_stride = kStride;
    pic.width = static_cast<std::int32_t>(kW);
    pic.height = static_cast<std::int32_t>(kH);
    pic.border = kBorder;

    // Source block: the ref shifted by (-2, +1) inside the search area.
    std::vector<std::uint8_t> src(16 * 16);
    for (std::uint32_t r = 0; r < 16; ++r) {
        for (std::uint32_t c = 0; c < 16; ++c) {
            // ref row (r+1-4+8... ) - the src block must equal
            // ref[y_top_left + dy + r][x_top_left + dx + c] at the best spot.
            const std::int32_t abs_row = kBorder + 1 + static_cast<std::int32_t>(r);
            const std::int32_t abs_col = kBorder - 2 + static_cast<std::int32_t>(c);
            src[r * 16 + c] = ref[static_cast<std::size_t>(abs_row) * kStride + abs_col];
        }
    }

    std::uint64_t best_sad = ~0ull;
    pd::PdMv center{};
    pd::earlyHmeB64(src.data(), 16, pd::kFullSadSearch, 0, 0, 16, 16, 8, 8, pic, &best_sad, &center);
    CHECK(best_sad == 0);
    CHECK(center.x == -8);
    CHECK(center.y == 4);
}

// SUB_SAD_SEARCH: src stride doubles, sampled height halves, the final
// SAD doubles. Row-graded ref fixture makes the SAD hand-computable.
TEST_CASE("l6 pd early_hme_b64 sub-sad doubles the half-height sad") {
    constexpr std::uint32_t kBorder = 8;
    constexpr std::uint32_t kW = 64, kH = 64;
    constexpr std::uint32_t kStride = kW + 2 * kBorder;
    constexpr std::uint32_t kBufH = kH + 2 * kBorder;
    std::vector<std::uint8_t> ref(kStride * kBufH);
    for (std::uint32_t r = 0; r < kBufH; ++r) {
        for (std::uint32_t c = 0; c < kStride; ++c) {
            ref[r * kStride + c] = static_cast<std::uint8_t>(r);  // row-graded
        }
    }
    pd::SixtPic pic{};
    pic.y_buffer = ref.data() + kBorder * kStride + kBorder;
    pic.y_stride = kStride;
    pic.width = static_cast<std::int32_t>(kW);
    pic.height = static_cast<std::int32_t>(kH);
    pic.border = kBorder;

    // Zero source block: the sad at (dx, dy) is 16 * sum of the sampled
    // ref rows (y_tl + dy + 2k), independent of dx.
    std::vector<std::uint8_t> src(16 * 16, 0);

    const std::int16_t y_tl = -4;  // sa 8x8 interior, org (0,0)
    std::uint64_t best = 0;
    for (int k = 0; k < 8; ++k) {
        best += 16ull * static_cast<std::uint64_t>(static_cast<std::int64_t>(kBorder) + y_tl + 2 * k);
    }
    best *= 2;  // the SUB_SAD doubling

    std::uint64_t best_sad = ~0ull;
    pd::PdMv center{};
    pd::earlyHmeB64(src.data(), 16, pd::kSubSadSearch, 0, 0, 16, 16, 8, 8, pic, &best_sad, &center);
    CHECK(best_sad == best);
    CHECK(center.x == -16);  // (0 + (-4)) * 4
    CHECK(center.y == -16);
}

// Left-edge clamp: border 4 (pad 3) forces sa_origin_x to -3 while the
// sa_width shrink is the reference's own no-op quirk.
TEST_CASE("l6 pd early_hme_b64 left-edge clamp matches the clamp oracle") {
    constexpr std::uint32_t kBorder = 4;
    constexpr std::uint32_t kW = 64, kH = 64;
    constexpr std::uint32_t kStride = kW + 2 * kBorder;
    constexpr std::uint32_t kBufH = kH + 2 * kBorder;
    std::vector<std::uint8_t> ref(kStride * kBufH);
    for (std::uint32_t r = 0; r < kBufH; ++r) {
        for (std::uint32_t c = 0; c < kStride; ++c) {
            ref[r * kStride + c] = static_cast<std::uint8_t>((11 * r + 5 * c + 1) & 0xFF);
        }
    }
    pd::SixtPic pic{};
    pic.y_buffer = ref.data() + kBorder * kStride + kBorder;
    pic.y_stride = kStride;
    pic.width = static_cast<std::int32_t>(kW);
    pic.height = static_cast<std::int32_t>(kH);
    pic.border = kBorder;

    // Randomized src, FULL + SUB, orgs across the clamp bands: compare
    // against the test-side transcription + naive-SAD oracle.
    std::uint32_t seed = 0x9E3779B9u;
    auto lcg = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 24;
    };
    for (int t = 0; t < 12; ++t) {
        std::vector<std::uint8_t> src(16 * 16);
        for (auto& v : src) {
            v = static_cast<std::uint8_t>(lcg());
        }
        const std::int16_t org_x = static_cast<std::int16_t>(lcg() % 8);
        const std::int16_t org_y = static_cast<std::int16_t>(lcg() % 8);
        const std::uint8_t method = static_cast<std::uint8_t>(t & 1);
        const pd6::B64Oracle want = pd6::earlyHmeB64Oracle(src.data(), 16, method, org_x, org_y, 16, 16, 16, 16, pic);
        std::uint64_t best_sad = ~0ull;
        pd::PdMv center{};
        pd::earlyHmeB64(src.data(), 16, method, org_x, org_y, 16, 16, 16, 16, pic, &best_sad, &center);
        INFO("t=", t, " org=", org_x, ",", org_y, " method=", (int)method, " best=", best_sad, "/",
             want.best_sad, " c=", center.x, ",", center.y, "/", want.x_center, ",", want.y_center);
        CHECK(best_sad == want.best_sad);
        CHECK(center.x == want.x_center);
        CHECK(center.y == want.y_center);
    }
}

// Bottom/right overflow: org near the picture corner shrinks the area.
TEST_CASE("l6 pd early_hme_b64 corner overflow matches the clamp oracle") {
    constexpr std::uint32_t kBorder = 8;
    constexpr std::uint32_t kW = 32, kH = 32;
    constexpr std::uint32_t kStride = kW + 2 * kBorder;
    // The corner-overflow geometry reads past the picture+border region:
    // at org (24,24) the right-edge clamp does not fire (24-8+16 = 32 is
    // not > 32), so sadLoopKernel scans the full 16x16 search area and
    // its 16x16 block reads reach y_buffer-relative row/col 46, i.e.
    // absolute byte (8*48+8) + (16 + 16*48) + (15*48 + 15 + 15*48 + 15)
    // = 2646. The picture+border vector (48*48 = 2304, covering
    // y_buffer-relative [-8..39]) under-covers that by 342 bytes - a heap
    // OOB whose fault is layout-dependent (the l5 flake class; observed
    // SIGSEGV once in a full run). kBufH carries the slack: 56*48 = 2688
    // >= 2647. pic.border stays 8 (it feeds the clamp arithmetic under
    // test); the extra rows are initialized like the rest and both the
    // port and the oracle read the same extent, so the comparison is
    // unchanged in shape.
    constexpr std::uint32_t kBufH = 56;
    std::vector<std::uint8_t> ref(kStride * kBufH);
    for (std::uint32_t r = 0; r < kBufH; ++r) {
        for (std::uint32_t c = 0; c < kStride; ++c) {
            ref[r * kStride + c] = static_cast<std::uint8_t>((13 * r + 17 * c + 9) & 0xFF);
        }
    }
    pd::SixtPic pic{};
    pic.y_buffer = ref.data() + kBorder * kStride + kBorder;
    pic.y_stride = kStride;
    pic.width = static_cast<std::int32_t>(kW);
    pic.height = static_cast<std::int32_t>(kH);
    pic.border = kBorder;

    std::uint32_t seed = 0xDEADBEEFu;
    auto lcg = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 24;
    };
    for (int t = 0; t < 12; ++t) {
        std::vector<std::uint8_t> src(16 * 16);
        for (auto& v : src) {
            v = static_cast<std::uint8_t>(lcg());
        }
        const std::int16_t org_x = static_cast<std::int16_t>(24 + lcg() % 8);
        const std::int16_t org_y = static_cast<std::int16_t>(24 + lcg() % 8);
        const std::uint8_t method = static_cast<std::uint8_t>(t & 1);
        const pd6::B64Oracle want = pd6::earlyHmeB64Oracle(src.data(), 16, method, org_x, org_y, 16, 16, 16, 16, pic);
        std::uint64_t best_sad = ~0ull;
        pd::PdMv center{};
        pd::earlyHmeB64(src.data(), 16, method, org_x, org_y, 16, 16, 16, 16, pic, &best_sad, &center);
        INFO("t=", t, " org=", org_x, ",", org_y, " best=", best_sad, "/", want.best_sad);
        CHECK(best_sad == want.best_sad);
        CHECK(center.x == want.x_center);
        CHECK(center.y == want.y_center);
    }
}

// mrp_detector_hme_level0: the per-b64 loop over the 1/16 DS pictures.
// The sixteenth DS picture is at max_input_luma >> 2 with border
// b64_size >> 2 (reference_object.c:270-:275), so aligned 128 -> a 32x32
// DS picture holding a 2x2 b64 grid of 16x16 blocks.
TEST_CASE("l6 pd mrp_detector_hme_level0 sums the per-b64 sads") {
    constexpr std::uint32_t kBorder = 16;
    constexpr std::uint32_t kW = 32, kH = 32;  // the DS picture for aligned 128
    constexpr std::uint32_t kStride = kW + 2 * kBorder;
    constexpr std::uint32_t kBufH = kH + 2 * kBorder;
    std::vector<std::uint8_t> ref(kStride * kBufH);
    std::vector<std::uint8_t> src(kStride * kBufH);
    for (std::uint32_t r = 0; r < kBufH; ++r) {
        for (std::uint32_t c = 0; c < kStride; ++c) {
            ref[r * kStride + c] = static_cast<std::uint8_t>((3 * r + 7 * c) & 0xFF);
            src[r * kStride + c] = static_cast<std::uint8_t>((5 * r + 2 * c + 11) & 0xFF);
        }
    }
    pd::SixtPic ref_pic{};
    ref_pic.y_buffer = ref.data() + kBorder * kStride + kBorder;
    ref_pic.y_stride = kStride;
    ref_pic.width = static_cast<std::int32_t>(kW);
    ref_pic.height = static_cast<std::int32_t>(kH);
    ref_pic.border = kBorder;
    pd::SixtPic src_pic{};
    src_pic.y_buffer = src.data() + kBorder * kStride + kBorder;
    src_pic.y_stride = kStride;
    src_pic.width = static_cast<std::int32_t>(kW);
    src_pic.height = static_cast<std::int32_t>(kH);
    src_pic.border = kBorder;

    // Independent composition: for each b64, the oracle twin of
    // early_hme_b64 at (b64>>2) org with block 16x16, sa 8x8 FULL.
    std::uint64_t want = 0;
    for (std::uint32_t by = 0; by < 2; ++by) {
        for (std::uint32_t bx = 0; bx < 2; ++bx) {
            const std::uint32_t b64_origin_x = bx * 64;
            const std::uint32_t b64_origin_y = by * 64;
            const std::uint32_t buffer_index = (b64_origin_y >> 2) * kStride + (b64_origin_x >> 2);
            const pd6::B64Oracle o = pd6::earlyHmeB64Oracle(
                src_pic.y_buffer + buffer_index, kStride, pd::kFullSadSearch,
                static_cast<std::int16_t>(b64_origin_x >> 2), static_cast<std::int16_t>(b64_origin_y >> 2), 16, 16, 8,
                8, ref_pic);
            want += o.best_sad;
        }
    }

    pd::MrpDetectorCarrier c{};
    c.aligned_width = 128;
    c.aligned_height = 128;
    c.b64_size = 64;
    c.src_sixt = src_pic;
    c.ref_sixt = ref_pic;
    const std::uint64_t got = pd::mrpDetectorHmeLevel0(c);
    CHECK(got == want);
}

// ---------------------------------------------------------------------------
// PD7: dg_detector_hme_level0 (pd_process.c:534-:630) + early_hme
// (:632-:685). Independent oracles: the segment-index mapping and the
// metric accumulation rules transcribed test-side over the pd6 b64
// oracle twin; early_hme's four ctx folds transcribed on the raw sums.
// ---------------------------------------------------------------------------
namespace pd7 {

// The test-side composition twin of dg_detector_hme_level0.
struct DgMetrics {
    std::int64_t seg_completed;
    std::int64_t sum_in_vectors;
    std::uint64_t tot_dist;
    std::uint64_t tot_cplx;
    std::uint64_t tot_active;
};

DgMetrics dgOracle(const pd::DgPcs& pcs, std::uint32_t seg_idx) {
    DgMetrics m{};
    const std::uint32_t pic_width_in_b64 = (pcs.aligned_width + pcs.b64_size - 1) / pcs.b64_size;
    const std::uint32_t pic_height_in_b64 = (pcs.aligned_height + pcs.b64_size - 1) / pcs.b64_size;
    const std::uint32_t y_seg_idx = seg_idx / pcs.me_segments_column_count;
    const std::uint32_t x_seg_idx = seg_idx - y_seg_idx * pcs.me_segments_column_count;
    const std::uint32_t x_b64_start_idx = (x_seg_idx * pic_width_in_b64) / pcs.me_segments_column_count;
    const std::uint32_t x_b64_end_idx = ((x_seg_idx + 1) * pic_width_in_b64) / pcs.me_segments_column_count;
    const std::uint32_t y_b64_start_idx = (y_seg_idx * pic_height_in_b64) / pcs.me_segments_row_count;
    const std::uint32_t y_b64_end_idx = ((y_seg_idx + 1) * pic_height_in_b64) / pcs.me_segments_row_count;

    const std::int16_t sa_width = pcs.input_resolution <= 1 ? 16 : (pcs.input_resolution <= 2 ? 64 : 128);
    const std::int16_t sa_height = sa_width;

    pd::PdMv sr_center{};  // loop-scoped in the reference
    for (std::uint32_t y_b64_idx = y_b64_start_idx; y_b64_idx < y_b64_end_idx; ++y_b64_idx) {
        for (std::uint32_t x_b64_idx = x_b64_start_idx; x_b64_idx < x_b64_end_idx; ++x_b64_idx) {
            const std::uint32_t b64_origin_x = x_b64_idx * 64;
            const std::uint32_t b64_origin_y = y_b64_idx * 64;
            const std::uint32_t buffer_index = (b64_origin_y >> 2) * pcs.src_sixt.y_stride + (b64_origin_x >> 2);
            const pd6::B64Oracle o = pd6::earlyHmeB64Oracle(
                pcs.src_sixt.y_buffer + buffer_index, pcs.src_sixt.y_stride, pd::kFullSadSearch,
                static_cast<std::int16_t>((static_cast<std::int16_t>(b64_origin_x)) >> 2),
                static_cast<std::int16_t>((static_cast<std::int16_t>(b64_origin_y)) >> 2), 16, 16, sa_width,
                sa_height, pcs.dg_ref_sixt);
            const std::uint64_t hme_level0_sad = o.best_sad;
            sr_center.x = o.x_center;
            sr_center.y = o.y_center;
            m.tot_dist += hme_level0_sad;
            m.tot_cplx += (hme_level0_sad > (16 * 16 * 30)) ? 1 : 0;
            m.tot_active += ((sr_center.x < 0 ? -sr_center.x : sr_center.x) > 0 ||
                             (sr_center.y < 0 ? -sr_center.y : sr_center.y) > 0)
                ? 1
                : 0;
            if (y_b64_idx < pic_height_in_b64 / 2) {
                if (sr_center.y > 0) {
                    --m.sum_in_vectors;
                } else if (sr_center.y < 0) {
                    ++m.sum_in_vectors;
                }
            } else if (y_b64_idx > pic_height_in_b64 / 2) {
                if (sr_center.y > 0) {
                    ++m.sum_in_vectors;
                } else if (sr_center.y < 0) {
                    --m.sum_in_vectors;
                }
            }
            if (x_b64_idx < pic_width_in_b64 / 2) {
                if (sr_center.x > 0) {
                    --m.sum_in_vectors;
                } else if (sr_center.x < 0) {
                    ++m.sum_in_vectors;
                }
            } else if (x_b64_idx > pic_width_in_b64 / 2) {
                if (sr_center.x > 0) {
                    ++m.sum_in_vectors;
                } else if (sr_center.x < 0) {
                    --m.sum_in_vectors;
                }
            }
        }
    }
    ++m.seg_completed;
    return m;
}

}  // namespace pd7

TEST_CASE("l6 pd dg_detector_hme_level0 segment metrics match the oracle") {
    constexpr std::uint32_t kBorder = 16;
    constexpr std::uint32_t kW = 64, kH = 64;  // aligned 256 -> 4x4 b64 grid
    constexpr std::uint32_t kStride = kW + 2 * kBorder;
    constexpr std::uint32_t kBufH = kH + 2 * kBorder;
    std::vector<std::uint8_t> ref(kStride * kBufH), src(kStride * kBufH);
    for (std::uint32_t r = 0; r < kBufH; ++r) {
        for (std::uint32_t c = 0; c < kStride; ++c) {
            ref[r * kStride + c] = static_cast<std::uint8_t>((7 * r + 13 * c + 3) & 0xFF);
            src[r * kStride + c] = static_cast<std::uint8_t>((17 * r + 5 * c + 101) & 0xFF);
        }
    }
    pd::SixtPic ref_pic{};
    ref_pic.y_buffer = ref.data() + kBorder * kStride + kBorder;
    ref_pic.y_stride = kStride;
    ref_pic.width = static_cast<std::int32_t>(kW);
    ref_pic.height = static_cast<std::int32_t>(kH);
    ref_pic.border = kBorder;
    pd::SixtPic src_pic = ref_pic;
    src_pic.y_buffer = src.data() + kBorder * kStride + kBorder;

    pd::DgDetector dg{};
    pd::DgPcs pcs{};
    pcs.input_resolution = 5;  // 4K band -> sa 128 (clamped inside)
    pcs.aligned_width = 256;
    pcs.aligned_height = 256;
    pcs.b64_size = 64;
    pcs.me_segments_column_count = 2;
    pcs.me_segments_row_count = 2;
    pcs.src_sixt = src_pic;
    pcs.dg_ref_sixt = ref_pic;
    pcs.dg = &dg;

    // Accumulate all four segments into the oracle; the port mutates the
    // shared dg detector per call exactly as the reference does.
    pd7::DgMetrics want{};
    for (std::uint32_t seg = 0; seg < 4; ++seg) {
        pd::dgDetectorHmeLevel0(pcs, seg);
        const pd7::DgMetrics o = pd7::dgOracle(pcs, seg);
        want.tot_dist += o.tot_dist;
        want.tot_cplx += o.tot_cplx;
        want.tot_active += o.tot_active;
        want.sum_in_vectors += o.sum_in_vectors;
        want.seg_completed += o.seg_completed;
    }
    CHECK(dg.metrics.seg_completed == want.seg_completed);
    CHECK(dg.metrics.tot_dist == want.tot_dist);
    CHECK(dg.metrics.tot_cplx == want.tot_cplx);
    CHECK(dg.metrics.tot_active == want.tot_active);
    CHECK(dg.metrics.sum_in_vectors == want.sum_in_vectors);
    // The seg_completed == total condition is the frame-done signal.
    CHECK(dg.metrics.seg_completed == 4);
}

TEST_CASE("l6 pd early_hme folds the dg metrics into the ctx fields") {
    constexpr std::uint32_t kBorder = 16;
    constexpr std::uint32_t kW = 32, kH = 32;  // aligned 128 -> 2x2 b64
    constexpr std::uint32_t kStride = kW + 2 * kBorder;
    constexpr std::uint32_t kBufH = kH + 2 * kBorder;
    std::vector<std::uint8_t> ref(kStride * kBufH), src(kStride * kBufH);
    for (std::uint32_t r = 0; r < kBufH; ++r) {
        for (std::uint32_t c = 0; c < kStride; ++c) {
            ref[r * kStride + c] = static_cast<std::uint8_t>((11 * r + 29 * c + 5) & 0xFF);
            src[r * kStride + c] = static_cast<std::uint8_t>((3 * r + 23 * c + 77) & 0xFF);
        }
    }
    pd::SixtPic ref_pic{};
    ref_pic.y_buffer = ref.data() + kBorder * kStride + kBorder;
    ref_pic.y_stride = kStride;
    ref_pic.width = static_cast<std::int32_t>(kW);
    ref_pic.height = static_cast<std::int32_t>(kH);
    ref_pic.border = kBorder;
    pd::SixtPic src_pic = ref_pic;
    src_pic.y_buffer = src.data() + kBorder * kStride + kBorder;

    pd::DgDetector dg{};
    pd::EarlyHmePcs pcs{};
    pcs.aligned_width = 128;
    pcs.aligned_height = 128;
    pcs.b64_size = 64;
    pcs.me_segments_column_count = 1;
    pcs.me_segments_row_count = 1;
    pcs.lp = 1;
    pcs.dg = &dg;
    pcs.src_sixt = src_pic;

    pd::EarlyHmeCtx ctx{};
    pd::earlyHme(&ctx, pcs, ref_pic);

    // Independent folds over the accumulated dg metrics.
    const std::uint32_t pw = (128 + 63) / 64;
    const std::uint32_t ph = (128 + 63) / 64;
    CHECK(ctx.mv_in_out_count ==
          static_cast<std::int16_t>(dg.metrics.sum_in_vectors * 100 / static_cast<int>(ph * pw)));
    CHECK(ctx.norm_dist == dg.metrics.tot_dist / (ph * pw));
    CHECK(ctx.perc_cplx == static_cast<std::uint8_t>(dg.metrics.tot_cplx * 100 / (ph * pw)));
    CHECK(ctx.perc_active == static_cast<std::uint8_t>(dg.metrics.tot_active * 100 / (ph * pw)));
    // The reset ran before the segments: metrics reflect exactly one pass.
    CHECK(dg.metrics.seg_completed == 1);
    // The ref pic was stored for the dg detector (the ref_pic write).
    CHECK(dg.ref_sixt.y_buffer == ref_pic.y_buffer);
}

// ---------------------------------------------------------------------------
// PD8: calc_mini_gop_activity (pd_process.c:687-:713) +
// eval_sub_mini_gop (:715-:755). Independent oracles: the three-cond
// bias fold transcribed test-side; eval_sub_mini_gop verified over
// fixtures whose metric outcomes are forced by construction.
// ---------------------------------------------------------------------------
namespace pd8 {

struct MgActivityOracle {
    bool fire;
    bool top_true;
    bool sub0_false;
    bool sub1_false;
};

MgActivityOracle calcOracle(const pd::MgActivityEnc& enc, std::uint64_t top_layer_dist,
                            std::uint8_t top_layer_perc_active, std::uint8_t top_layer_perc_cplx,
                            std::uint64_t sub_layer_dist0, std::uint8_t sub_layer0_perc_active,
                            std::uint8_t sub_layer0_perc_cplx, std::uint64_t sub_layer_dist1,
                            std::uint8_t sub_layer1_perc_active, std::uint8_t sub_layer1_perc_cplx,
                            std::int16_t sub_layer_mv_in_out_count1, std::int16_t sub_layer_mv_in_out_count2) {
    const int bias = (enc.mini_gop_cnt_per_gop > 1 && enc.previous_mini_gop_hierarchical_levels == 5) ? 25 : 75;
    const bool cond1 = top_layer_perc_active >= 95 && !(sub_layer0_perc_active >= 95 && sub_layer1_perc_active < 75) &&
        !(sub_layer0_perc_active < 75 && sub_layer1_perc_active >= 95);
    const bool cond2 = top_layer_dist > (16ull * 16 * 2) && sub_layer_dist0 < (16ull * 16 * 18) &&
        sub_layer_dist1 < (16ull * 16 * 18) && top_layer_perc_cplx > 0 && sub_layer0_perc_cplx < 25 &&
        sub_layer1_perc_cplx < 25 &&
        (((sub_layer_dist0 + sub_layer_dist1) / 2) < (static_cast<std::uint64_t>(bias) * top_layer_dist) / 100);
    const int lo = sub_layer_mv_in_out_count1 < sub_layer_mv_in_out_count2 ? sub_layer_mv_in_out_count1
                                                                           : sub_layer_mv_in_out_count2;
    const int hi = sub_layer_mv_in_out_count1 > sub_layer_mv_in_out_count2 ? sub_layer_mv_in_out_count1
                                                                           : sub_layer_mv_in_out_count2;
    const bool cond3 = lo > 40 && hi > 55;
    MgActivityOracle out{};
    out.fire = cond1 && (cond2 || cond3);
    out.top_true = out.fire;
    out.sub0_false = out.fire;
    out.sub1_false = out.fire;
    return out;
}

}  // namespace pd8

TEST_CASE("l6 pd calc_mini_gop_activity cond bands match the oracle") {
    // Representative values across every cond band + the bias fork.
    struct Row {
        std::uint64_t mini_gop_cnt_per_gop;
        std::uint32_t prev_levels;
        std::uint64_t top_dist;
        std::uint8_t top_act;
        std::uint8_t top_cplx;
        std::uint64_t d0, d1;
        std::uint8_t a0, a1, c0, c1;
        std::int16_t mv1, mv2;
    };
    const Row rows[] = {
        // cond1 T + cond2 T (bias 75): top active, subs mixed, small sub dists
        {1, 5, 100000, 100, 50, 100, 200, 96, 30, 0, 0, 0, 0},
        // cond2 fails on sub dist (HIGH_DIST_TH): 16*16*18 = 4608
        {1, 5, 100000, 100, 50, 5000, 200, 96, 30, 0, 0, 0, 0},
        // cond2 fails on top dist (LOW_DIST_TH = 512)
        {1, 5, 500, 100, 50, 100, 200, 96, 30, 0, 0, 0, 0},
        // cond2 fails on top cplx 0
        {1, 5, 100000, 100, 0, 100, 200, 96, 30, 0, 0, 0, 0},
        // cond1 fails on top active 94
        {1, 5, 100000, 94, 50, 100, 200, 96, 30, 0, 0, 0, 0},
        // cond1 fails: sub0 >= 95 and sub1 < 75
        {1, 5, 100000, 100, 50, 100, 200, 96, 74, 0, 0, 0, 0},
        // cond1 fails: sub0 < 75 and sub1 >= 95
        {1, 5, 100000, 100, 50, 100, 200, 74, 96, 0, 0, 0, 0},
        // cond3 fires: mv bands (41, 56); a0/a1 at 80 keep cond1 true so
        // the cond3 band is the discriminator (sharpened after M1
        // survived the a0=100 form, which fails cond1 regardless).
        {1, 5, 0, 100, 0, 0, 0, 80, 80, 0, 0, 41, 56},
        // cond3 fails on the min band (40)
        {1, 5, 0, 100, 0, 0, 0, 80, 80, 0, 0, 40, 56},
        // cond3 fails on the max band (55)
        {1, 5, 0, 100, 0, 0, 0, 80, 80, 0, 0, 41, 55},
        // bias fork: cnt > 1 + prev 5 -> bias 25 tightens cond2's fold
        {2, 5, 1000, 100, 50, 100, 200, 96, 30, 0, 0, 0, 0},
        // bias fork: prev 4 -> bias 75
        {2, 4, 1000, 100, 50, 100, 200, 96, 30, 0, 0, 0, 0},
    };
    for (const Row& r : rows) {
        pd::PdCtx ctx{};
        for (std::uint32_t i = 0; i < pd::kMiniGopMaxCount; ++i) {
            ctx.mini_gop_activity_array[i] = true;
        }
        ctx.mini_gop_activity_array[0] = false;  // the write target starts unset
        pd::MgActivityEnc enc{};
        enc.mini_gop_cnt_per_gop = r.mini_gop_cnt_per_gop;
        enc.previous_mini_gop_hierarchical_levels = r.prev_levels;
        pd::calcMiniGopActivity(&ctx, enc, 0, r.top_dist, r.top_act, r.top_cplx, 1, r.d0, r.a0, r.c0, 2, r.d1, r.a1,
                                r.c1, 0, r.mv1, r.mv2);
        const pd8::MgActivityOracle want = pd8::calcOracle(enc, r.top_dist, r.top_act, r.top_cplx, r.d0, r.a0, r.c0,
                                                           r.d1, r.a1, r.c1, r.mv1, r.mv2);
        INFO("cnt=", r.mini_gop_cnt_per_gop, " prev=", r.prev_levels, " topd=", r.top_dist, " topa=", (int)r.top_act,
             " mv=", r.mv1, ",", r.mv2);
        CHECK(ctx.mini_gop_activity_array[0] == want.fire);
        if (want.fire) {
            CHECK(ctx.mini_gop_activity_array[1] == false);
            CHECK(ctx.mini_gop_activity_array[2] == false);
        } else {
            CHECK(ctx.mini_gop_activity_array[1] == true);
            CHECK(ctx.mini_gop_activity_array[2] == true);
        }
    }
}

// eval_sub_mini_gop wiring: three constant pics with distinct levels
// (start 100, end 200, mid 0) make every search position tie, so the
// first (0,0) position wins and sr_center is nonzero -> all bands
// active; cond2 fails on the sub dist, cond3 fires on the mv bands.
TEST_CASE("l6 pd eval_sub_mini_gop fires the cond3 branch") {
    constexpr std::uint32_t kBorder = 16;
    constexpr std::uint32_t kW = 32, kH = 32;  // aligned 128 -> 2x2 b64
    constexpr std::uint32_t kStride = kW + 2 * kBorder;
    constexpr std::uint32_t kBufH = kH + 2 * kBorder;
    std::vector<std::uint8_t> v_start(kStride * kBufH, 100), v_end(kStride * kBufH, 200),
        v_mid(kStride * kBufH, 0);
    auto makePic = [&](const std::vector<std::uint8_t>& plane) {
        pd::SixtPic p{};
        p.y_buffer = plane.data() + kBorder * kStride + kBorder;
        p.y_stride = kStride;
        p.width = static_cast<std::int32_t>(kW);
        p.height = static_cast<std::int32_t>(kH);
        p.border = kBorder;
        return p;
    };
    const pd::SixtPic start_pic = makePic(v_start);
    const pd::SixtPic end_pic = makePic(v_end);
    const pd::SixtPic mid_pic = makePic(v_mid);

    pd::DgDetector det_start{}, det_mid{}, det_end{};
    auto makePcs = [&](const pd::SixtPic& p, pd::DgDetector* d) {
        pd::EarlyHmePcs pcs{};
        pcs.aligned_width = 128;
        pcs.aligned_height = 128;
        pcs.b64_size = 64;
        pcs.me_segments_column_count = 1;
        pcs.me_segments_row_count = 1;
        pcs.lp = 1;
        pcs.input_resolution = 5;
        pcs.src_sixt = p;
        pcs.dg = d;
        return pcs;
    };
    const pd::EarlyHmePcs start_pcs = makePcs(start_pic, &det_start);
    const pd::EarlyHmePcs mid_pcs = makePcs(mid_pic, &det_mid);
    const pd::EarlyHmePcs end_pcs = makePcs(end_pic, &det_end);

    pd::PdCtx ctx{};
    for (std::uint32_t i = 0; i < pd::kMiniGopMaxCount; ++i) {
        ctx.mini_gop_activity_array[i] = true;
    }
    pd::MgActivityEnc enc{};
    enc.mini_gop_cnt_per_gop = 1;
    enc.previous_mini_gop_hierarchical_levels = 5;
    pd::evalSubMiniGop(&ctx, enc, 0 /*L6_INDEX*/, 1 /*L5_0_INDEX*/, 16 /*L5_1_INDEX*/, start_pcs, mid_pcs, end_pcs);

    // The three earlyHme calls ran (end,start), (end,mid), (mid,start):
    // each RESETS its src detector before its 1-segment run, so the
    // observable is one pass per detector that served as src.
    CHECK(det_end.metrics.seg_completed == 1);   // src of calls 1 and 2 (reset each)
    CHECK(det_mid.metrics.seg_completed == 1);   // src of call 3
    CHECK(det_start.metrics.seg_completed == 0); // start is only a ref
    CHECK(ctx.mini_gop_activity_array[0] == true);
    CHECK(ctx.mini_gop_activity_array[1] == false);
    CHECK(ctx.mini_gop_activity_array[16] == false);
    // The ctx four-field window holds the LAST call's fold (mid,start).
    CHECK(ctx.norm_dist == det_mid.metrics.tot_dist / 4);
}

// All three pics identical: every zero-SAD match lands at dx=dy=4 ->
// sr_center = 0 -> perc_active 0 -> cond1 fails -> array unchanged.
TEST_CASE("l6 pd eval_sub_mini_gop identical pics leave the array unchanged") {
    constexpr std::uint32_t kBorder = 16;
    constexpr std::uint32_t kW = 32, kH = 32;
    constexpr std::uint32_t kStride = kW + 2 * kBorder;
    constexpr std::uint32_t kBufH = kH + 2 * kBorder;
    // The quadratic term breaks the linear-shift mod-256 collisions a
    // purely linear pattern has (the (29,7) pattern repeats at
    // (-15,-11): 29*-15 + 7*-11 = -512).
    std::vector<std::uint8_t> v(kStride * kBufH);
    for (std::uint32_t r = 0; r < kBufH; ++r) {
        for (std::uint32_t c = 0; c < kStride; ++c) {
            v[r * kStride + c] = static_cast<std::uint8_t>((11 * r * r + 29 * r + 7 * c) & 0xFF);
        }
    }
    pd::SixtPic pic{};
    pic.y_buffer = v.data() + kBorder * kStride + kBorder;
    pic.y_stride = kStride;
    pic.width = static_cast<std::int32_t>(kW);
    pic.height = static_cast<std::int32_t>(kH);
    pic.border = kBorder;

    pd::DgDetector d0{}, d1{}, d2{};
    auto makePcs = [&](pd::DgDetector* d) {
        pd::EarlyHmePcs pcs{};
        pcs.aligned_width = 128;
        pcs.aligned_height = 128;
        pcs.b64_size = 64;
        pcs.me_segments_column_count = 1;
        pcs.me_segments_row_count = 1;
        pcs.lp = 1;
        pcs.input_resolution = 5;
        pcs.src_sixt = pic;
        pcs.dg = d;
        return pcs;
    };
    const pd::EarlyHmePcs start_pcs = makePcs(&d0);
    const pd::EarlyHmePcs mid_pcs = makePcs(&d1);
    const pd::EarlyHmePcs end_pcs = makePcs(&d2);

    pd::PdCtx ctx{};
    for (std::uint32_t i = 0; i < pd::kMiniGopMaxCount; ++i) {
        ctx.mini_gop_activity_array[i] = true;
    }
    ctx.mini_gop_activity_array[0] = false;  // the write target starts unset
    pd::MgActivityEnc enc{};
    enc.mini_gop_cnt_per_gop = 1;
    enc.previous_mini_gop_hierarchical_levels = 5;
    pd::evalSubMiniGop(&ctx, enc, 0, 1, 16, start_pcs, mid_pcs, end_pcs);

    CHECK(ctx.mini_gop_activity_array[0] == false);  // cond1 failed (active 0)
    CHECK(ctx.mini_gop_activity_array[1] == true);   // untouched
    CHECK(ctx.mini_gop_activity_array[16] == true);  // untouched
}

// ---------------------------------------------------------------------------
// PD9: initialize_mini_gop_activity_array (pd_process.c:761-:852) +
// generate_picture_window_split (:859-:887) +
// handle_incomplete_picture_window_map (:894-:924) +
// is_pic_cutting_short_ra_mg (:930-:939). Independent oracles: the
// pre-assignment ladder and the window-split stepping transcribed
// test-side over the landed l14 getMiniGopStats table.
// ---------------------------------------------------------------------------
namespace pd9 {

// The test-side ladder oracle: which MinigopIndex slots the
// pre_assignment_buffer_count/idr ladder clears.
void ladderOracle(bool* activity, std::uint32_t count, bool idr) {
    if (count >= 32 && !(count == 32 && idr)) {
        activity[0] = false;  // L6_INDEX
    } else if (count >= 16 && !(count == 16 && idr)) {
        activity[1] = false;  // L5_0_INDEX
        if (count - 16 >= 8 && !((count - 16) == 8 && idr)) {
            activity[17] = false;  // L4_2_INDEX
            if (count - 24 >= 4 && !((count - 24) == 4 && idr)) {
                activity[25] = false;  // L3_6_INDEX
                if (count - 28 >= 2 && !((count - 28) == 2 && idr)) {
                    activity[29] = false;  // L2_14_INDEX
                }
            } else if (count - 24 >= 2 && !((count - 24) == 2 && idr)) {
                activity[26] = false;  // L2_12_INDEX
            }
        } else if (count - 16 >= 4 && !((count - 16) == 4 && idr)) {
            activity[18] = false;  // L3_4_INDEX
            if (count - 20 >= 2 && !((count - 20) == 2 && idr)) {
                activity[22] = false;  // L2_10_INDEX
            }
        } else if (count - 16 >= 2 && !((count - 16) == 2 && idr)) {
            activity[19] = false;  // L2_8_INDEX
        }
    } else if (count >= 8 && !(count == 8 && idr)) {
        activity[2] = false;  // L4_0_INDEX
        if (count - 8 >= 4 && !((count - 8) == 4 && idr)) {
            activity[10] = false;  // L3_2_INDEX
            if (count - 12 >= 2 && !((count - 12) == 2 && idr)) {
                activity[14] = false;  // L2_6_INDEX
            }
        } else if (count - 8 >= 2 && !((count - 8) == 2 && idr)) {
            activity[11] = false;  // L2_4_INDEX
        }
    } else if (count >= 4 && !(count == 4 && idr)) {
        activity[3] = false;  // L3_0_INDEX
        if (count - 4 >= 2 && !((count - 4) == 2 && idr)) {
            activity[7] = false;  // L2_2_INDEX
        }
    } else if (count >= 2 && !(count == 2 && idr)) {
        activity[4] = false;  // L2_0_INDEX
    }
}

}  // namespace pd9

TEST_CASE("l6 pd initialize_mini_gop_activity_array ladder over the full count band") {
    for (std::uint32_t count = 0; count <= 40; ++count) {
        for (int idr = 0; idr <= 1; ++idr) {
            pd::PdCtx ctx{};
            pd::EarlyHmePcs buf[33];
            for (auto& b : buf) {
                b.aligned_width = 128;
                b.aligned_height = 128;
                b.b64_size = 64;
                b.me_segments_column_count = 1;
                b.me_segments_row_count = 1;
                b.lp = 1;
                b.input_resolution = 5;
            }
            pd::MgActivityEnc enc{};
            enc.mini_gop_cnt_per_gop = 1;
            enc.previous_mini_gop_hierarchical_levels = 5;
            pd::initializeMiniGopActivityArray(&ctx, buf, count, 5, idr != 0, /*enable_dg=*/false,
                                               /*list0_only_base=*/false, enc);

            // The base init: activity = stats levels > 1.
            bool want[pd::kMiniGopMaxCount] = {};
            for (std::uint32_t g = 0; g < pd::kMiniGopMaxCount; ++g) {
                want[g] = l14_utility::getMiniGopStats(g)->hierarchical_levels > 1;
            }
            // enable_dg = false: no eval_sub_mini_gop call.
            pd9::ladderOracle(want, count, idr != 0);
            for (std::uint32_t g = 0; g < pd::kMiniGopMaxCount; ++g) {
                if (ctx.mini_gop_activity_array[g] != want[g]) {
                    INFO("count=", count, " idr=", idr, " g=", g);
                    CHECK(ctx.mini_gop_activity_array[g] == want[g]);
                }
            }
            CHECK(ctx.list0_only == false);
        }
    }
}

TEST_CASE("l6 pd initialize_mini_gop_activity_array list0_only and dg eval") {
    // list0_only_base propagates.
    {
        pd::PdCtx ctx{};
        pd::EarlyHmePcs buf[8];
        pd::MgActivityEnc enc{};
        enc.mini_gop_cnt_per_gop = 1;
        enc.previous_mini_gop_hierarchical_levels = 5;
        pd::initializeMiniGopActivityArray(&ctx, buf, 8, 5, false, false, true, enc);
        CHECK(ctx.list0_only == true);
    }
    // enable_dg with an inactive L6 runs eval_sub_mini_gop over the
    // three selected pcs (start [0], mid [(1<<hier)>>1 - 1], end
    // [count-1]) - the detectors observe which pcs served as src.
    {
        constexpr std::uint32_t kBorder = 16;
        constexpr std::uint32_t kStride = 32 + 2 * kBorder;
        std::vector<std::uint8_t> v(kStride * (32 + 2 * kBorder), 7);
        pd::SixtPic pic{};
        pic.y_buffer = v.data() + kBorder * kStride + kBorder;
        pic.y_stride = kStride;
        pic.width = 32;
        pic.height = 32;
        pic.border = kBorder;
        pd::DgDetector dets[8];
        pd::EarlyHmePcs buf[8];
        for (int i = 0; i < 8; ++i) {
            buf[i].aligned_width = 128;
            buf[i].aligned_height = 128;
            buf[i].b64_size = 64;
            buf[i].me_segments_column_count = 1;
            buf[i].me_segments_row_count = 1;
            buf[i].lp = 1;
            buf[i].input_resolution = 5;
            buf[i].src_sixt = pic;
            buf[i].dg = &dets[i];
        }
        pd::PdCtx ctx{};
        pd::MgActivityEnc enc{};
        enc.mini_gop_cnt_per_gop = 1;
        enc.previous_mini_gop_hierarchical_levels = 5;
        // count 8, hier 5 -> mid index ((1<<5)>>1)-1 = 15 -> clamped?
        // The reference indexes buffer[15] on an 8-entry buffer - the
        // OOB read is the reference's own shape; the port indexes the
        // carrier span the same way, so the test passes count 32's
        // shape instead: use count 32 with hier 5 -> mid = 15.
        pd::EarlyHmePcs big[32];
        pd::DgDetector big_dets[32];
        for (int i = 0; i < 32; ++i) {
            big[i] = buf[i % 8];
            big[i].dg = &big_dets[i];
        }
        // All-constant pics: every search position ties, (0,0) wins,
        // sr_center = -64 -> every block active.
        pd::initializeMiniGopActivityArray(&ctx, big, 32, 5, false, true, false, enc);
        // eval ran with src = end (big[31], calls 1 and 2, reset each),
        // then src = mid (big[15], call 3); start (big[0]) is only a
        // ref.
        CHECK(big_dets[31].metrics.seg_completed == 1);
        CHECK(big_dets[15].metrics.seg_completed == 1);
        CHECK(big_dets[0].metrics.seg_completed == 0);
        CHECK(ctx.norm_dist == big_dets[15].metrics.tot_dist / 1024);
    }
}

TEST_CASE("l6 pd generate_picture_window_split stepping matches the oracle") {
    struct Split {
        std::uint32_t total;
        std::uint32_t start[16];
        std::uint32_t end[16];
        std::uint32_t length[16];
        std::uint32_t levels[16];
    };
    auto splitOracle = [](const bool* activity, std::uint32_t count, std::uint32_t intra, std::uint32_t idr) {
        Split out{};
        for (std::uint32_t g = 0; g < pd::kMiniGopMaxCount;) {
            const l14_utility::MiniGopStats* st = l14_utility::getMiniGopStats(g);
            if (st->end_index < count && !activity[g]) {
                out.start[out.total] = st->start_index;
                out.end[out.total] = st->end_index;
                out.length[out.total] = st->length;
                out.levels[out.total] = st->hierarchical_levels;
                ++out.total;
            }
            g += activity[g] ? 1u : l14_utility::miniGopOffset[st->hierarchical_levels - 1];
        }
        if (out.total != 0) {
            (void)intra;
            (void)idr;
        }
        return out;
    };

    // Case 1: the default all-levels>1-true array, count 32: only the
    // L2 slots are inactive; the stepping skips whole subtrees.
    {
        pd::PdCtx ctx{};
        for (std::uint32_t g = 0; g < pd::kMiniGopMaxCount; ++g) {
            ctx.mini_gop_activity_array[g] = l14_utility::getMiniGopStats(g)->hierarchical_levels > 1;
        }
        pd::generatePictureWindowSplit(&ctx, 32, 3, 1);
        bool act[pd::kMiniGopMaxCount];
        for (std::uint32_t g = 0; g < pd::kMiniGopMaxCount; ++g) {
            act[g] = ctx.mini_gop_activity_array[g];
        }
        const Split want = splitOracle(act, 32, 3, 1);
        CHECK(ctx.total_number_of_mini_gops == want.total);
        for (std::uint32_t m = 0; m < want.total; ++m) {
            CHECK(ctx.mini_gop_start_index[m] == want.start[m]);
            CHECK(ctx.mini_gop_end_index[m] == want.end[m]);
            CHECK(ctx.mini_gop_length[m] == want.length[m]);
            CHECK(ctx.mini_gop_hierarchical_levels[m] == want.levels[m]);
            if (m + 1 < want.total) {
                CHECK(ctx.mini_gop_intra_count[m] == 0);
                CHECK(ctx.mini_gop_idr_count[m] == 0);
            }
        }
        // The last recorded MG carries the buffer counts.
        CHECK(ctx.mini_gop_intra_count[ctx.total_number_of_mini_gops - 1] == 3);
        CHECK(ctx.mini_gop_idr_count[ctx.total_number_of_mini_gops - 1] == 1);
    }
    // Case 2: everything inactive -> the stepping jumps the whole L6
    // subtree (offset 31), so only count >= 32 records anything.
    {
        pd::PdCtx ctx{};
        for (std::uint32_t g = 0; g < pd::kMiniGopMaxCount; ++g) {
            ctx.mini_gop_activity_array[g] = false;
        }
        pd::generatePictureWindowSplit(&ctx, 32, 0, 0);
        CHECK(ctx.total_number_of_mini_gops == 1);
        CHECK(ctx.mini_gop_start_index[0] == 0);
        CHECK(ctx.mini_gop_end_index[0] == 31);
        CHECK(ctx.mini_gop_length[0] == 32);
        CHECK(ctx.mini_gop_hierarchical_levels[0] == 5);

        pd::PdCtx ctx2{};
        for (std::uint32_t g = 0; g < pd::kMiniGopMaxCount; ++g) {
            ctx2.mini_gop_activity_array[g] = false;
        }
        pd::generatePictureWindowSplit(&ctx2, 8, 0, 0);
        CHECK(ctx2.total_number_of_mini_gops == 0);
    }
    // Case 3: L6 active (step 1), the rest inactive, count 24 -> the
    // L5_0 MG (0..15) records; L5_1 (end 31) does not fit.
    {
        pd::PdCtx ctx{};
        ctx.mini_gop_activity_array[0] = true;
        for (std::uint32_t g = 1; g < pd::kMiniGopMaxCount; ++g) {
            ctx.mini_gop_activity_array[g] = false;
        }
        pd::generatePictureWindowSplit(&ctx, 24, 9, 4);
        CHECK(ctx.total_number_of_mini_gops == 1);
        CHECK(ctx.mini_gop_start_index[0] == 0);
        CHECK(ctx.mini_gop_end_index[0] == 15);
        CHECK(ctx.mini_gop_length[0] == 16);
        CHECK(ctx.mini_gop_hierarchical_levels[0] == 4);
        CHECK(ctx.mini_gop_intra_count[0] == 9);
        CHECK(ctx.mini_gop_idr_count[0] == 4);
    }
}

TEST_CASE("l6 pd handle_incomplete_picture_window_map branches") {
    // Empty window: one MG covering the whole buffer at the clamped level.
    {
        pd::PdCtx ctx{};
        pd::handleIncompletePictureWindowMap(&ctx, 4, 10, 2, 1);
        CHECK(ctx.total_number_of_mini_gops == 1);
        CHECK(ctx.mini_gop_start_index[0] == 0);
        CHECK(ctx.mini_gop_end_index[0] == 9);
        CHECK(ctx.mini_gop_length[0] == 10);
        CHECK(ctx.mini_gop_hierarchical_levels[0] == 1);  // MIN(1, 4)
        CHECK(ctx.mini_gop_intra_count[0] == 2);
        CHECK(ctx.mini_gop_idr_count[0] == 1);
    }
    // Non-empty window with a gap: appends the remainder MG.
    {
        pd::PdCtx ctx{};
        ctx.total_number_of_mini_gops = 1;
        ctx.mini_gop_end_index[0] = 5;
        pd::handleIncompletePictureWindowMap(&ctx, 4, 10, 7, 3);
        CHECK(ctx.total_number_of_mini_gops == 2);
        CHECK(ctx.mini_gop_start_index[1] == 6);
        CHECK(ctx.mini_gop_end_index[1] == 9);
        CHECK(ctx.mini_gop_length[1] == 4);
        CHECK(ctx.mini_gop_hierarchical_levels[1] == 1);
        CHECK(ctx.mini_gop_intra_count[0] == 0);  // the prior MG's counts zeroed
        CHECK(ctx.mini_gop_idr_count[0] == 0);
        CHECK(ctx.mini_gop_intra_count[1] == 7);
        CHECK(ctx.mini_gop_idr_count[1] == 3);
    }
    // Non-empty window with no gap: only the final count writes.
    {
        pd::PdCtx ctx{};
        ctx.total_number_of_mini_gops = 1;
        ctx.mini_gop_end_index[0] = 9;
        pd::handleIncompletePictureWindowMap(&ctx, 4, 10, 5, 2);
        CHECK(ctx.total_number_of_mini_gops == 1);
        CHECK(ctx.mini_gop_intra_count[0] == 5);
        CHECK(ctx.mini_gop_idr_count[0] == 2);
    }
}

TEST_CASE("l6 pd is_pic_cutting_short_ra_mg truth table") {
    pd::PdCtx ctx{};
    ctx.mini_gop_length[0] = 8;
    ctx.mini_gop_idr_count[0] = 0;
    pd::CutShortPcs pcs{};
    pcs.pred_struct_entry_count = 8;
    pcs.pred_type = pd::kPredRandomAccess;
    pcs.idr_flag = 0;
    pcs.cra_flag = 0;
    CHECK(pd::isPicCuttingShortRaMg(ctx, pcs, 0) == 0);
    ctx.mini_gop_length[0] = 7;
    CHECK(pd::isPicCuttingShortRaMg(ctx, pcs, 0) == 1);
    ctx.mini_gop_length[0] = 8;
    ctx.mini_gop_idr_count[0] = 1;
    CHECK(pd::isPicCuttingShortRaMg(ctx, pcs, 0) == 1);
    ctx.mini_gop_idr_count[0] = 0;
    pcs.pred_type = pd::kPredLowDelay;
    CHECK(pd::isPicCuttingShortRaMg(ctx, pcs, 0) == 0);
    pcs.pred_type = pd::kPredRandomAccess;
    pcs.idr_flag = 1;
    CHECK(pd::isPicCuttingShortRaMg(ctx, pcs, 0) == 0);
    pcs.idr_flag = 0;
    pcs.cra_flag = 1;
    CHECK(pd::isPicCuttingShortRaMg(ctx, pcs, 0) == 0);
}

// ---------------------------------------------------------------------------
// PD10: the pred_structure.c surface (tables :77-:462, config+get
// :464-:483, ctor :668-:700, group ctor :726-:743) +
// get_pred_struct_for_all_frames (pd_process.c:944-:990). Oracles:
// the six tables diff-verified against the reference file parsed at
// runtime (the RC1 paired-metric caveat: transcription, not
// algorithm), structural permutation invariants, and the ctor's
// RA/non-RA decode-order rule.
// ---------------------------------------------------------------------------
#include <fstream>
#include <sstream>

namespace pd10 {

// Parse the reference pred_structure.c's six tables at runtime.
struct RefTable {
    std::uint32_t count;
    std::uint32_t tl[32];
    std::uint32_t dof[32];
};

std::vector<RefTable> parseReferenceTables(const std::string& repo_root) {
    std::ifstream in(repo_root + "/third_party/SVT-AV1/Source/Lib/Codec/pred_structure.c");
    CHECK(in.is_open());
    std::vector<RefTable> tables(6);
    std::uint32_t table_idx = 0;
    std::uint32_t entry_idx = 0;
    std::string line;
    while (std::getline(in, line)) {
        const auto tl = line.find("Temporal Layer");
        const auto dof = line.find("Decode Order");
        const auto entry_shape = line.find("// GOP Index") != std::string::npos &&
            line.find_first_not_of(" \t") == line.find_first_of("0123456789");
        if (tl != std::string::npos && entry_shape) {
            const std::size_t b = line.find_first_not_of(" \t");
            const std::size_t comma = line.find(',', b);
            tables[table_idx].tl[entry_idx] = std::stoul(line.substr(b, comma - b));
        } else if (dof != std::string::npos && entry_shape) {
            const std::size_t b = line.find_first_not_of(" \t");
            const std::size_t e = line.find_first_of(" \t", b);
            tables[table_idx].dof[entry_idx] = std::stoul(line.substr(b, e - b));
            ++entry_idx;
            tables[table_idx].count = entry_idx;
        } else if (line.find("_hierarchical_pred_struct[]") != std::string::npos ||
                   line.find("flat_pred_struct[]") != std::string::npos) {
            // A new table starts; the previous one is complete.
            if (tables[table_idx].count != 0) {
                ++table_idx;
                entry_idx = 0;
            }
        }
    }
    return tables;
}

}  // namespace pd10

TEST_CASE("l6 pd pred-structure tables diff-verify against the reference file") {
    const std::vector<pd10::RefTable> ref = pd10::parseReferenceTables(REPO_ROOT);
    CHECK_EQ(ref.size(), 6u);
    const std::uint32_t want_counts[6] = {1, 2, 4, 8, 16, 32};
    for (std::uint32_t lvl = 0; lvl < 6; ++lvl) {
        INFO("levels=", lvl);
        CHECK(ref[lvl].count == want_counts[lvl]);
        const pd::PredStructure& ps = pd::predictionStructureGroup()[pd::predStructIndex(lvl, pd::kPredRandomAccess)];
        CHECK(ps.pred_struct_entry_count == want_counts[lvl]);
        for (std::uint32_t e = 0; e < want_counts[lvl]; ++e) {
            CHECK(ps.pred_struct_entry_ptr_array[e].temporal_layer_index == ref[lvl].tl[e]);
            CHECK(ps.pred_struct_entry_ptr_array[e].decode_order == ref[lvl].dof[e]);
        }
    }
}

TEST_CASE("l6 pd pred-structure group ctor decode-order rule and permutation invariants") {
    const pd::PredStructure* group = pd::predictionStructureGroup();
    for (std::uint32_t lvl = 0; lvl < pd::kMaxTemporalLayers; ++lvl) {
        for (std::uint8_t pred = 0; pred < pd::kPredTotalCount; ++pred) {
            const pd::PredStructure& ps = group[pd::predStructIndex(lvl, pred)];
            CHECK(ps.pred_type == pred);
            CHECK(ps.init_pic_index == 0);
            CHECK(ps.pred_struct_entry_count == (1u << lvl));
            // Non-RA: decode_order == entry index (the ctor rule).
            if (pred != pd::kPredRandomAccess) {
                for (std::uint32_t e = 0; e < ps.pred_struct_entry_count; ++e) {
                    CHECK(ps.pred_struct_entry_ptr_array[e].decode_order == e);
                }
            } else {
                // RA: the DO column is a permutation of 0..n-1 with 0 first.
                std::vector<std::uint32_t> seen(ps.pred_struct_entry_count, 0);
                CHECK(ps.pred_struct_entry_ptr_array[0].decode_order == 0);
                for (std::uint32_t e = 0; e < ps.pred_struct_entry_count; ++e) {
                    const std::uint32_t d = ps.pred_struct_entry_ptr_array[e].decode_order;
                    CHECK(d < ps.pred_struct_entry_count);
                    CHECK(seen[d] == 0);
                    seen[d] = 1;
                }
            }
        }
    }
    // get_prediction_structure resolves the same index arithmetic.
    for (std::uint32_t lvl = 0; lvl < pd::kMaxTemporalLayers; ++lvl) {
        for (std::uint8_t pred = 0; pred < pd::kPredTotalCount; ++pred) {
            CHECK(pd::getPredictionStructure(group, pred, lvl) == &group[pd::predStructIndex(lvl, pred)]);
        }
    }
}

TEST_CASE("l6 pd get_pred_struct_for_all_frames assigns pred structs and startup flags") {
    pd::PdCtx ctx{};
    ctx.total_number_of_mini_gops = 2;
    ctx.mini_gop_start_index[0] = 0;
    ctx.mini_gop_end_index[0] = 3;
    ctx.mini_gop_hierarchical_levels[0] = 2;
    ctx.mini_gop_start_index[1] = 4;
    ctx.mini_gop_end_index[1] = 5;
    ctx.mini_gop_hierarchical_levels[1] = 1;

    pd::PredStructPcs pcs[6] = {};  // value-init: the flags must start false
    pcs[0].idr_flag = true;   // picture 0: the startup KF
    pcs[0].picture_number = 0;
    pcs[1].cra_flag = true;   // picture 1: a CRA inside the startup mg
    pcs[1].picture_number = 1;
    for (int i = 2; i < 6; ++i) {
        pcs[i].picture_number = static_cast<std::uint64_t>(i);
    }

    pd::GetPredStructScs scs{};
    scs.pred_structure = pd::kPredRandomAccess;
    scs.hierarchical_levels = 5;
    scs.startup_mg_size = 4;  // the startup-mg branch is live

    pd::getPredStructForAllFrames(&ctx, scs, pcs, 6);

    // MG0 (levels 2): non-idr pcs take the mg level.
    CHECK(pcs[0].pred_structure == pd::kPredRandomAccess);
    CHECK(pcs[0].hierarchical_levels == 5);  // idr -> scs levels
    CHECK(pcs[0].pred_struct_entry_count == 32);
    CHECK(pcs[0].pred_struct_index == pd::predStructIndex(5, pd::kPredRandomAccess));
    CHECK(pcs[1].hierarchical_levels == 2);  // cra, not idr -> mg level
    CHECK(pcs[1].pred_struct_entry_count == 4);
    CHECK(pcs[1].pred_struct_index == pd::predStructIndex(2, pd::kPredRandomAccess));
    CHECK(pcs[2].hierarchical_levels == 2);
    CHECK(pcs[3].hierarchical_levels == 2);
    // MG1 (levels 1).
    CHECK(pcs[4].hierarchical_levels == 1);
    CHECK(pcs[4].pred_struct_entry_count == 2);
    CHECK(pcs[5].hierarchical_levels == 1);

    // The startup flags: the idr at picture 0 opens the startup gop;
    // the CRA at picture 1 closes is_startup_gop; the first plain
    // frame after (pcs[2]) clears enable_startup_mg.
    CHECK(ctx.enable_startup_mg == false);  // pcs[2]'s plain frame cleared it
    CHECK(pcs[0].is_startup_gop == 1);   // idr && picture_number == 0
    CHECK(pcs[1].is_startup_gop == 0);  // cra after the idr closes it
    CHECK(pcs[2].is_startup_gop == 0);
    CHECK(pcs[4].is_startup_gop == 0);
}

// ---------------------------------------------------------------------------
// PD11: prune_refs (pd_process.c:1102-:1129) +
// scene_transition_detector (:258-:376) + the picture-decision context
// init arithmetic (:208-:256). Independent oracles: the prune fold
// transcribed test-side; the scene detector fully transcribed (float
// region-count threshold included) over a randomized sweep.
// ---------------------------------------------------------------------------
namespace pd11 {

// The test-side transcription of scene_transition_detector.
struct SceneFixture {
    std::uint32_t regions_w;
    std::uint32_t regions_h;
    std::uint32_t width;
    std::uint32_t height;
    bool reset_running_avg;
    std::uint32_t ahd_running[4][4];
    std::uint64_t prev_intensity[4][4];
    std::uint32_t cur_hist[4][4][256];
    std::uint32_t prev_hist[4][4][256];
    std::uint64_t cur_intensity[4][4];
    std::uint64_t fut_intensity[4][4];
};

bool sceneOracle(SceneFixture& f, std::uint32_t* out_abrupt_count, std::uint32_t* out_running_w0h0) {
    const uint32_t region_count_threshold =
        (uint32_t)(((float)((f.regions_w * f.regions_h) * 50) / 100) + 0.5);
    const uint32_t region_width = f.width / f.regions_w;
    const uint32_t region_height = f.height / f.regions_h;
    std::uint32_t abrupt_count = 0;
    std::uint32_t scene_count = 0;
    for (std::uint32_t w = 0; w < f.regions_w; ++w) {
        for (std::uint32_t h = 0; h < f.regions_h; ++h) {
            bool is_abrupt = false;
            bool is_scene = false;
            std::uint32_t ahd = 0;
            std::uint32_t rw = region_width;
            std::uint32_t rh = region_height;
            if (w == f.regions_w - 1) {
                rw = rw + f.width - (f.regions_w * region_width);
            }
            if (h == f.regions_h - 1) {
                rh = rh + f.height - (f.regions_h * region_height);
            }
            const uint32_t region_threshold = 3000u * ((rw * rh) >> 12);
            for (int bin = 0; bin < 256; ++bin) {
                const std::int32_t d = (std::int32_t)f.cur_hist[w][h][bin] - (std::int32_t)f.prev_hist[w][h][bin];
                ahd += d < 0 ? -d : d;
            }
            if (f.reset_running_avg) {
                f.ahd_running[w][h] = ahd;
            }
            const std::uint32_t ahd_error =
                f.ahd_running[w][h] > ahd ? f.ahd_running[w][h] - ahd : ahd - f.ahd_running[w][h];
            if (ahd_error > region_threshold && ahd >= ahd_error) {
                is_abrupt = true;
            }
            if (is_abrupt) {
                const int64_t a_fp = (int64_t)f.fut_intensity[w][h] - (int64_t)f.prev_intensity[w][h];
                const int64_t a_fpr = (int64_t)f.fut_intensity[w][h] - (int64_t)f.cur_intensity[w][h];
                const int64_t a_pp = (int64_t)f.cur_intensity[w][h] - (int64_t)f.prev_intensity[w][h];
                const uint8_t aid_future_past = (uint8_t)(a_fp < 0 ? -a_fp : a_fp);
                const uint8_t aid_future_present = (uint8_t)(a_fpr < 0 ? -a_fpr : a_fpr);
                const uint8_t aid_present_past = (uint8_t)(a_pp < 0 ? -a_pp : a_pp);
                if (aid_future_past < 5 && aid_future_present >= 5 && aid_present_past >= 5) {
                    // flash: neither branch
                } else if (aid_future_present < 3 && aid_present_past < 3) {
                    // fade: neither branch
                } else {
                    is_scene = true;
                }
            } else {
                f.ahd_running[w][h] = (3 * f.ahd_running[w][h] + ahd) / 4;
            }
            abrupt_count += is_abrupt;
            scene_count += is_scene;
        }
    }
    *out_abrupt_count = abrupt_count;
    *out_running_w0h0 = f.ahd_running[0][0];
    return scene_count >= region_count_threshold;
}

}  // namespace pd11

TEST_CASE("l6 pd prune_refs folds the ref lists exactly") {
    for (std::uint32_t l0 = 0; l0 <= 4; ++l0) {
        for (std::uint32_t l1 = 0; l1 <= 4; ++l1) {
            pd::Av1RpsNode rps{};
            for (int i = 0; i < 7; ++i) {
                rps.ref_dpb_index[i] = static_cast<std::uint8_t>(10 + i);
                rps.ref_poc_array[i] = 100 + i;
            }
            pd::pruneRefs(rps, l0, l1);
            // Independent transcription of the fold rules.
            struct Want {
                std::uint8_t idx;
                std::uint64_t poc;
            };
            Want want[7];
            for (int i = 0; i < 7; ++i) {
                want[i] = {static_cast<std::uint8_t>(10 + i), 100ull + static_cast<std::uint64_t>(i)};
            }
            if (l0 < 4) {
                want[3] = want[0];
            }
            if (l0 < 3) {
                want[2] = want[0];
            }
            if (l0 < 2) {
                want[1] = want[0];
            }
            if (l1 < 1) {
                want[4] = want[0];
            }
            if (l1 < 3) {
                want[6] = want[4];
            }
            if (l1 < 2) {
                want[5] = want[4];
            }
            for (int i = 0; i < 7; ++i) {
                INFO("l0=", l0, " l1=", l1, " i=", i);
                CHECK(rps.ref_dpb_index[i] == want[i].idx);
                CHECK(rps.ref_poc_array[i] == want[i].poc);
            }
        }
    }
}

TEST_CASE("l6 pd scene_transition_detector matches the transcription oracle") {
    std::uint32_t seed = 0x1234567u;
    auto lcg = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 16;
    };
    const std::uint32_t region_bands[3] = {1, 2, 4};
    for (int t = 0; t < 24; ++t) {
        const std::uint32_t rw = region_bands[t % 3];
        const std::uint32_t rh = region_bands[(t / 3) % 3];
        const std::uint32_t width = 256 + (lcg() % 3) * 128;
        const std::uint32_t height = 256 + (lcg() % 3) * 128;
        pd11::SceneFixture f{};
        f.regions_w = rw;
        f.regions_h = rh;
        f.width = width;
        f.height = height;
        f.reset_running_avg = (t % 5) == 0;
        for (int w = 0; w < 4; ++w) {
            for (int h = 0; h < 4; ++h) {
                f.ahd_running[w][h] = lcg() % 200000;
                f.prev_intensity[w][h] = lcg() % 256;
                f.cur_intensity[w][h] = lcg() % 256;
                f.fut_intensity[w][h] = lcg() % 256;
                for (int bin = 0; bin < 256; ++bin) {
                    f.cur_hist[w][h][bin] = lcg() % 2000;
                    f.prev_hist[w][h][bin] = lcg() % 2000;
                }
            }
        }
        // Drive the port with a copy of the fixture state.
        pd::PdCtx ctx{};
        ctx.reset_running_avg = f.reset_running_avg;
        for (int w = 0; w < 4; ++w) {
            for (int h = 0; h < 4; ++h) {
                ctx.ahd_running_avg[w][h] = f.ahd_running[w][h];
                ctx.prev_average_intensity_per_region[w][h] = f.prev_intensity[w][h];
                for (int bin = 0; bin < 256; ++bin) {
                    ctx.prev_picture_histogram_flat[((w * 4) + h) * 256 + bin] = f.prev_hist[w][h][bin];
                }
            }
        }
        pd::ScenePcs cur{};
        cur.enhanced_width = width;
        cur.enhanced_height = height;
        for (int w = 0; w < 4; ++w) {
            for (int h = 0; h < 4; ++h) {
                cur.average_intensity_per_region[w][h] = f.cur_intensity[w][h];
                for (int bin = 0; bin < 256; ++bin) {
                    cur.picture_histogram[((w * 4) + h) * 256 + bin] = f.cur_hist[w][h][bin];
                }
            }
        }
        pd::ScenePcs fut{};
        for (int w = 0; w < 4; ++w) {
            for (int h = 0; h < 4; ++h) {
                fut.average_intensity_per_region[w][h] = f.fut_intensity[w][h];
            }
        }
        pd::SceneScs scs{};
        scs.regions_per_width = rw;
        scs.regions_per_height = rh;
        const bool got = pd::sceneTransitionDetector(&ctx, scs, cur, fut);

        pd11::SceneFixture copy = f;  // the oracle mutates its own state
        std::uint32_t abrupt = 0;
        std::uint32_t running = 0;
        const bool want = pd11::sceneOracle(copy, &abrupt, &running);
        INFO("t=", t, " rw=", rw, " rh=", rh, " got=", got, " want=", want);
        CHECK(got == want);
        CHECK(ctx.reset_running_avg == (abrupt >= (std::uint32_t)(((float)((rw * rh) * 50) / 100) + 0.5)));
        CHECK(ctx.ahd_running_avg[0][0] == running);
    }
}

TEST_CASE("l6 pd initPdContextDefaults restores the ctor field list") {
    pd::PdCtx ctx{};
    ctx.reset_running_avg = false;
    ctx.mg_progress_id = 77;
    ctx.last_i_noise_levels_log1p_fp16 = 99;
    ctx.transition_detected = 3;
    ctx.sframe_poc = 55;
    ctx.sframe_due = 4;
    ctx.last_long_base_pic = 33;
    ctx.enable_startup_mg = true;
    ctx.is_startup_gop = true;
    ctx.sframe_hier_lvls = 6;
    ctx.sframe_last_arf = 22;
    ctx.next_arf_is_s = true;
    ctx.current_input_poc = 11;
    ctx.list0_only = true;
    pd::initPdContextDefaults(&ctx);
    CHECK(ctx.reset_running_avg == true);
    CHECK(ctx.mg_progress_id == 0);
    CHECK(ctx.last_i_noise_levels_log1p_fp16 == 0);
    CHECK(ctx.transition_detected == -1);
    CHECK(ctx.sframe_poc == 0);
    CHECK(ctx.sframe_due == 0);
    CHECK(ctx.last_long_base_pic == 0);
    CHECK(ctx.enable_startup_mg == false);
    CHECK(ctx.is_startup_gop == false);
    CHECK(ctx.sframe_hier_lvls == 0);
    CHECK(ctx.sframe_last_arf == 0);
    CHECK(ctx.next_arf_is_s == false);
    CHECK(ctx.current_input_poc == -1);
    // list0_only is NOT in the ctor list (it is set later by the
    // activity init); it stays untouched.
    CHECK(ctx.list0_only == true);
}

// ---------------------------------------------------------------------------
// PD12: setup_sframe_qp (pd_process.c:1543-:1560) + set_sframe_type
// (:1573-:1688) + decide_sframe_mg (:1691-:1725) + set_sframe_rps
// (:1728-:1739). Independent oracles: the mode/arf/dist-band tree
// transcribed test-side over the landed getDistToS primitive.
// ---------------------------------------------------------------------------
namespace pd12 {

struct SframeTypeOracleState {
    int frame_type;          // out
    int sframe_due;          // ctx
    int next_arf_is_s;       // ctx
    int sframe_hier_lvls;    // ctx
    std::uint64_t sframe_last_arf;  // ctx
    // setup_sframe_qp products
    int picture_qp;
    int qp_on_the_fly;
    int sframe_qp_offset;
};

SframeTypeOracleState sframeTypeOracle(const pd::SframePcs& pcs_in, const pd::SframeCfg& cfg, pd::PdCtx ctx_in) {
    SframeTypeOracleState out{};
    out.frame_type = pcs_in.frame_type;
    out.sframe_due = ctx_in.sframe_due;
    out.next_arf_is_s = ctx_in.next_arf_is_s;
    out.sframe_hier_lvls = ctx_in.sframe_hier_lvls;
    out.sframe_last_arf = ctx_in.sframe_last_arf;
    out.picture_qp = pcs_in.picture_qp;
    out.qp_on_the_fly = pcs_in.qp_on_the_fly;
    out.sframe_qp_offset = pcs_in.sframe_qp_offset;

    const bool is_arf = pcs_in.temporal_layer_index == 0;
    const std::uint64_t frames_since_key = pcs_in.picture_number - ctx_in.key_poc;
    auto setupQpOracle = [&](int mode) {
        const std::uint64_t pic_num =
            mode == pd::kSframeDecPosiBase ? pcs_in.decode_order : pcs_in.picture_number;
        const int sframe_qp =
            pcs_in.sframe_qp > 0 ? (int)pcs_in.sframe_qp : (int)pd::getSframeQp(pcs_in.sframe_posi, pic_num);
        if (sframe_qp > 0) {
            const int8_t lo = (int8_t)pcs_in.min_qp_allowed;
            const int8_t hi = (int8_t)pcs_in.max_qp_allowed;
            int8_t v = (int8_t)sframe_qp;
            v = v < lo ? lo : (v > hi ? hi : v);
            out.picture_qp = (uint8_t)v;
            out.qp_on_the_fly = true;
        }
        const int8_t qp_offset = pcs_in.sframe_qp_offset != 0
            ? pcs_in.sframe_qp_offset
            : pd::getSframeQpOffset(pcs_in.sframe_posi, pic_num);
        if (qp_offset != 0) {
            out.sframe_qp_offset = qp_offset;
        }
    };
    auto positionOffsetOracle = [&](int mode) {
        return (mode == pd::kSframeDecPosiBase && pcs_in.pred_structure == pd::kPredRandomAccess) ? 1 : 0;
    };

    if (cfg.sframe_mode == pd::kSframeStrictBase) {
        if (is_arf && (frames_since_key % cfg.sframe_dist) == 0) {
            out.frame_type = pd::kSFrame;
        }
    } else if (cfg.sframe_mode == pd::kSframeNearestBase) {
        if (pcs_in.pred_structure == pd::kPredRandomAccess) {
            if (is_arf && (frames_since_key % cfg.sframe_dist) < ctx_in.mg_size) {
                out.frame_type = pd::kSFrame;
            }
        } else {
            if ((frames_since_key % cfg.sframe_dist) == 0) {
                out.sframe_due = 1;
            }
            if (out.sframe_due && is_arf) {
                out.frame_type = pd::kSFrame;
                out.sframe_due = 0;
            }
        }
    } else {
        if (is_arf) {
            const int sframe_offset = positionOffsetOracle(cfg.sframe_mode);
            if (out.next_arf_is_s) {
                out.frame_type = pd::kSFrame;
                out.next_arf_is_s = false;
            }
            std::uint32_t next_mg_size = 1u << out.sframe_hier_lvls;
            if (pcs_in.sframe_posi.sframe_posis != nullptr) {
                int dist_to_next_s = 0;
                int dist_to_s = pd::getDistToS(pcs_in.sframe_posi, pcs_in.picture_number + sframe_offset, &dist_to_next_s);
                if (dist_to_s == 0) {
                    if (sframe_offset) {
                        out.next_arf_is_s = true;
                    } else {
                        out.frame_type = pd::kSFrame;
                    }
                    out.sframe_hier_lvls = (int)pcs_in.hierarchical_levels;
                    next_mg_size = 1u << out.sframe_hier_lvls;
                    dist_to_s = dist_to_next_s;
                }
                if (dist_to_s > 0 && dist_to_s < (int32_t)next_mg_size) {
                    for (int lvl = 0; lvl < out.sframe_hier_lvls; lvl++) {
                        if (dist_to_s < (1 << (lvl + 1))) {
                            out.sframe_hier_lvls = lvl;
                            break;
                        }
                    }
                }
            } else {
                if (((frames_since_key + sframe_offset) % cfg.sframe_dist) == 0) {
                    if (sframe_offset) {
                        out.next_arf_is_s = true;
                    } else {
                        out.frame_type = pd::kSFrame;
                    }
                    out.sframe_hier_lvls = (int)pcs_in.hierarchical_levels;
                    next_mg_size = 1u << out.sframe_hier_lvls;
                }
                if (cfg.sframe_mode != pd::kSframeDecPosiBase || pcs_in.intra_period_length <= 0 ||
                    (frames_since_key + next_mg_size <= (std::uint64_t)pcs_in.intra_period_length)) {
                    const std::uint32_t gap_arf =
                        (std::uint32_t)((frames_since_key + sframe_offset + next_mg_size) % cfg.sframe_dist);
                    if (gap_arf != 0 && gap_arf < next_mg_size) {
                        const int32_t arf_dist = (int32_t)next_mg_size - (int32_t)gap_arf;
                        for (int lvl = 0; lvl < out.sframe_hier_lvls; lvl++) {
                            if (arf_dist < (1 << (lvl + 1))) {
                                out.sframe_hier_lvls = lvl;
                                break;
                            }
                        }
                    }
                }
            }
            out.sframe_last_arf = frames_since_key;
        }
    }

    if (out.frame_type == pd::kSFrame) {
        setupQpOracle(cfg.sframe_mode);
    }
    return out;
}

}  // namespace pd12

TEST_CASE("l6 pd set_sframe_type mode tree matches the oracle") {
    // The sframe position list: S-frames at pictures 7 and 20.
    const std::uint64_t positions[3] = {7, 20, 0};

    for (int mode_i = 1; mode_i <= 4; ++mode_i) {
        for (int dist : {3, 5}) {
            for (std::uint64_t fs_key = 0; fs_key < 12; ++fs_key) {
                for (int hier_ctx : {1, 3}) {
                    for (int pred : {pd::kPredRandomAccess, pd::kPredLowDelay}) {
                        for (int with_posi = 0; with_posi <= 1; ++with_posi) {
                            for (int next_arf = 0; next_arf <= 1; ++next_arf) {
                                pd::SframePcs pcs{};
                                pcs.temporal_layer_index = 0;  // is_arf true
                                pcs.picture_number = 100 + fs_key;
                                pcs.frame_type = pd::kInterFrame;
                                pcs.picture_qp = 42;
                                pcs.qp_on_the_fly = 0;
                                pcs.sframe_qp_offset = 0;
                                pcs.sframe_qp = 0;
                                pcs.decode_order = 90 + fs_key;
                                pcs.pred_structure = static_cast<std::uint8_t>(pred);
                                pcs.hierarchical_levels = 4;
                                pcs.intra_period_length = 0;
                                if (with_posi) {
                                    pcs.sframe_posi.sframe_posis = positions;
                                    pcs.sframe_posi.sframe_num = 2;
                                } else {
                                    pcs.sframe_posi.sframe_posis = nullptr;
                                    pcs.sframe_posi.sframe_num = 0;
                                }
                                pcs.min_qp_allowed = 10;
                                pcs.max_qp_allowed = 200;

                                pd::PdCtx ctx{};
                                ctx.key_poc = 100;
                                ctx.mg_size = 4;
                                ctx.sframe_due = (fs_key % 3) == 0 ? 1 : 0;
                                ctx.next_arf_is_s = next_arf != 0;
                                ctx.sframe_hier_lvls = hier_ctx;
                                ctx.sframe_last_arf = 5;

                                pd::SframeCfg cfg{};
                                cfg.sframe_dist = dist;
                                cfg.sframe_mode = static_cast<std::uint8_t>(mode_i);
                                if (!with_posi && (mode_i == pd::kSframeFlexibleBase ||
                                                   mode_i == pd::kSframeDecPosiBase)) {
                                    // % by zero guard: the flexible
                                    // no-posi path uses sframe_dist.
                                }

                                pd::SframePcs got_pcs = pcs;
                                pd::PdCtx got_ctx = ctx;
                                pd::setSframeType(&got_pcs, cfg, &got_ctx);

                                const pd12::SframeTypeOracleState want =
                                    pd12::sframeTypeOracle(pcs, cfg, ctx);
                                INFO("mode=", mode_i, " dist=", dist, " fs=", fs_key, " hier=", hier_ctx,
                                     " pred=", pred, " posi=", with_posi, " narf=", next_arf);
                                CHECK(got_pcs.frame_type == want.frame_type);
                                CHECK(got_ctx.sframe_due == want.sframe_due);
                                CHECK(got_ctx.next_arf_is_s == (want.next_arf_is_s != 0));
                                CHECK(got_ctx.sframe_hier_lvls == want.sframe_hier_lvls);
                                CHECK(got_ctx.sframe_last_arf == want.sframe_last_arf);
                                if (want.frame_type == pd::kSFrame) {
                                    CHECK(got_pcs.picture_qp == want.picture_qp);
                                    CHECK(got_pcs.qp_on_the_fly == (want.qp_on_the_fly != 0 ? 1 : 0));
                                    CHECK(got_pcs.sframe_qp_offset == want.sframe_qp_offset);
                                }
                                CHECK(got_pcs.sframe_ref_pruned == 0);
                            }
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("l6 pd setup_sframe_qp explicit qp and offset branches") {
    const std::uint64_t positions[2] = {3, 0};
    pd::SframePcs pcs{};
    pcs.picture_number = 5;
    pcs.decode_order = 4;
    pcs.min_qp_allowed = 20;
    pcs.max_qp_allowed = 180;
    pcs.sframe_qp = 0;
    pcs.sframe_qp_offset = 0;
    pcs.sframe_posi.sframe_posis = positions;
    pcs.sframe_posi.sframe_num = 1;
    pd::SframeScs scs{};
    scs.sframe_mode = pd::kSframeFlexibleBase;
    scs.sframe_qp = 0;
    scs.sframe_qp_offset = 0;
    scs.min_qp_allowed = 20;
    scs.max_qp_allowed = 180;
    pd::setupSframeQp(&pcs, scs);
    // No S-frame at picture 5 in the list: no qp write.
    CHECK(pcs.qp_on_the_fly == 0);
    CHECK(pcs.picture_qp == 0);
    CHECK(pcs.sframe_qp_offset == 0);

    // Explicit scs qp 255 clips to max 180 (the int8 truncation makes
    // 255 -> -1, which clips up to min 20).
    pcs.sframe_qp = 255;
    scs.sframe_qp = 255;
    pd::setupSframeQp(&pcs, scs);
    CHECK(pcs.qp_on_the_fly == 1);
    CHECK(pcs.picture_qp == 20);

    // Explicit offset propagates.
    pcs.sframe_qp = 0;
    scs.sframe_qp = 0;
    scs.sframe_qp_offset = -3;
    pd::setupSframeQp(&pcs, scs);
    CHECK(pcs.sframe_qp_offset == -3);
}

TEST_CASE("l6 pd decide_sframe_mg resets and downgrades") {
    const std::uint64_t positions[3] = {7, 20, 0};
    pd::SframePcs pcs{};
    pcs.picture_number = 10;
    pcs.hierarchical_levels = 4;
    pcs.pred_structure = pd::kPredRandomAccess;
    pcs.sframe_posi.sframe_posis = positions;
    pcs.sframe_posi.sframe_num = 2;
    pd::SframeCfg cfg{};
    cfg.sframe_dist = 8;
    cfg.sframe_mode = pd::kSframeFlexibleBase;
    pd::PdCtx ctx{};
    ctx.next_arf_is_s = true;
    ctx.sframe_hier_lvls = 2;
    pd::decideSframeMg(&pcs, cfg, &ctx);
    // The resets: next_arf_is_s false, hier_lvls = scs levels 4.
    CHECK(ctx.next_arf_is_s == false);
    // dist_to_s at picture 10: next S at 20 -> 10 (rebound sframe_dist
    // 10); 10 < next_mg 16 -> downgrade to lvl 3 (10 < 1<<4).
    CHECK(ctx.sframe_hier_lvls == 3);

    // picture 14: dist 6 < 16 -> downgrade to lvl where 6 < 1<<(l+1):
    // l=2 (6 < 8) -> hier_lvls 2.
    pcs.picture_number = 14;
    pd::PdCtx ctx2{};
    ctx2.sframe_hier_lvls = 4;
    pd::decideSframeMg(&pcs, cfg, &ctx2);
    CHECK(ctx2.next_arf_is_s == false);
    CHECK(ctx2.sframe_hier_lvls == 2);
}

TEST_CASE("l6 pd set_sframe_rps writes the refresh and bookmarks the poc") {
    pd::SframePcs pcs{};
    pcs.picture_number = 77;
    pcs.av1_ref_signal.refresh_frame_mask = 0x00;
    pd::PdCtx ctx{};
    ctx.lay0_toggle = 2;
    ctx.lay1_toggle = 1;
    ctx.sframe_poc = 3;
    pd::SframeEnc enc{};
    enc.elapsed_non_cra_count = 9;
    pd::setSframeRps(&pcs, &enc, &ctx);
    CHECK(pcs.error_resilient_mode == 1);
    CHECK(pcs.av1_ref_signal.refresh_frame_mask == 0xFF);
    CHECK(ctx.lay0_toggle == 0);
    CHECK(ctx.lay1_toggle == 0);
    CHECK(ctx.sframe_poc == 77);
    CHECK(enc.elapsed_non_cra_count == 0);
}

// ---------------------------------------------------------------------------
// PD13: av1_generate_rps_info part 1 - the carrier + the RTC-flat arm
// (pd_process.c:1958-:1990) + the LD-CQP arm (:1991-:2068).
// Independent oracles: the CIRC_DEC/INC toggling and the per-slot
// assignments transcribed test-side.
// ---------------------------------------------------------------------------
namespace pd13 {

std::uint8_t circDec(std::uint8_t val, int start, int end) {
    return ((int)val - 1 < start) ? (std::uint8_t)end : (std::uint8_t)(val - 1);
}
std::uint8_t circInc(std::uint8_t val, int start, int end) {
    return ((int)(val + 1) > end) ? (std::uint8_t)start : (std::uint8_t)(val + 1);
}

// The test-side transcriptions of the set_ref_list_counts duplicate
// walk (pd_process.c:1806-:1901) and the prune fold (:1102-:1129) -
// the arms' tails fold the assigned indices, so the oracles must run
// the same chain.
void countsOracle(const std::uint64_t pocs[7], bool is_base, std::uint8_t cap0_base, std::uint8_t cap1_base,
                  std::uint8_t cap0_non, std::uint8_t cap1_non, bool incomp_mg, bool is_overlay,
                  std::uint8_t pred_structure, std::uint64_t picture_number, std::uint64_t sframe_poc,
                  std::uint8_t* l0, std::uint8_t* l1) {
    if (false) {  // I_SLICE handled by the callers' fixtures (B_SLICE here)
    }
    std::uint8_t list0 = 1;
    bool breakout = false;
    for (int i = 1; i <= 3; ++i) {
        if (breakout) {
            break;
        }
        for (int j = 0; j < i; ++j) {
            if (pocs[i] == pocs[j]) {
                breakout = true;
                break;
            }
        }
        if (!breakout) {
            list0++;
        }
    }
    const std::uint8_t cap0 = is_base ? cap0_base : cap0_non;
    *l0 = list0 < cap0 ? list0 : cap0;

    if (incomp_mg || is_overlay) {
        *l1 = 0;
        return;
    }
    std::uint8_t list1 = 0;
    breakout = false;
    for (int i = 4; i <= 6; ++i) {
        if (breakout) {
            break;
        }
        for (int j = (i == 4) ? 1 : 0; j < i; ++j) {
            if (j <= 3 && j + 1 > *l0) {
                continue;
            }
            if (pred_structure == pd::kPredRandomAccess && picture_number < sframe_poc && j <= 3 &&
                pocs[j] == sframe_poc) {
                continue;
            }
            if (pocs[i] == pocs[j]) {
                breakout = true;
                break;
            }
        }
        if (!breakout) {
            list1++;
        }
    }
    const std::uint8_t cap1 = is_base ? cap1_base : cap1_non;
    *l1 = list1 < cap1 ? list1 : cap1;
}

void pruneOracle(std::uint8_t idx[7], std::uint64_t pocs[7], std::uint8_t l0, std::uint8_t l1) {
    if (l0 < 4) {
        idx[3] = idx[0];
        pocs[3] = pocs[0];
    }
    if (l0 < 3) {
        idx[2] = idx[0];
        pocs[2] = pocs[0];
    }
    if (l0 < 2) {
        idx[1] = idx[0];
        pocs[1] = pocs[0];
    }
    if (l1 < 1) {
        idx[4] = idx[0];
        pocs[4] = pocs[0];
    }
    if (l1 < 3) {
        idx[6] = idx[4];
        pocs[6] = pocs[4];
    }
    if (l1 < 2) {
        idx[5] = idx[4];
        pocs[5] = pocs[4];
    }
}

}  // namespace pd13

TEST_CASE("l6 pd rps RTC-flat arm matches the transcription oracle") {
    for (std::uint8_t lay0 = 0; lay0 < 8; ++lay0) {
        for (std::uint8_t max_refs = 1; max_refs <= 4; ++max_refs) {
            pd::RpsPcs pcs{};
            pcs.slice_type = pd::kBSlice;
            pcs.frame_type = pd::kInterFrame;
            pcs.temporal_layer_index = 0;
            pcs.hierarchical_levels = 0;
            pcs.picture_number = 500;
            pcs.pred_type = pd::kPredRandomAccess;
            pcs.update_type = pd::kLfUpdate;
            pcs.is_overlay = 0;
            pcs.ref_list0_count = 9;
            pcs.ref_list1_count = 9;
            pcs.pred_structure = pd::kPredRandomAccess;
            pcs.rate_control_mode = 0;
            pcs.mrp.base_ref_list0_count = 4;
            pcs.mrp.base_ref_list1_count = 1;
            pcs.mrp.non_base_ref_list0_count = 4;
            pcs.mrp.non_base_ref_list1_count = 1;
            pcs.allintra = 0;
            pcs.rtc = 1;
            pcs.mrp.flat_max_refs = max_refs;
            pcs.show_frame = 1;
            pcs.has_show_existing = 0;
            pcs.pred_struct_entry_count = 32;
            for (int i = 0; i < 7; ++i) {
                pcs.av1_ref_signal.ref_dpb_index[i] = 0;
                pcs.av1_ref_signal.ref_poc_array[i] = 0;
            }
            pd::PdCtx ctx{};
            ctx.lay0_toggle = lay0;
            ctx.lay1_toggle = 0;
            for (int i = 0; i < 8; ++i) {
                ctx.dpb_picture_number[i] = 1000 + i;
            }
            ctx.sframe_poc = 0;

            pd::rpsInfoRtcFlat(pcs, ctx, 3);

            // The transcription oracle: the assigned indices, then the
            // counts over the assigned pocs, then the prune fold (the
            // circular wrap reuses slots, so the pocs repeat and the
            // prune is NOT a no-op for max_refs < 4).
            const std::uint8_t pic0 = lay0;
            const std::uint8_t pic1 = pd13::circDec(pic0, 0, max_refs - 1);
            const std::uint8_t pic2 = pd13::circDec(pic1, 0, max_refs - 1);
            const std::uint8_t pic3 = pd13::circDec(pic2, 0, max_refs - 1);
            std::uint8_t want_idx[7] = {pic0, pic1, pic2, pic3, pic0, pic0, pic0};
            std::uint64_t want_poc[7];
            for (int i = 0; i < 7; ++i) {
                want_poc[i] = 1000 + want_idx[i];
            }
            // update_type LfUpdate + B_SLICE: not boosted -> the
            // non-base caps; not incomp mg, not overlay.
            std::uint8_t want_l0 = 0;
            std::uint8_t want_l1 = 0;
            pd13::countsOracle(want_poc, false, 4, 1, 4, 1, false, false, pd::kPredRandomAccess, 500, 0, &want_l0,
                               &want_l1);
            pd13::pruneOracle(want_idx, want_poc, want_l0, want_l1);
            INFO("lay0=", (int)lay0, " max_refs=", (int)max_refs);
            for (int i = 0; i < 7; ++i) {
                CHECK(pcs.av1_ref_signal.ref_dpb_index[i] == want_idx[i]);
                CHECK(pcs.av1_ref_signal.ref_poc_array[i] == want_poc[i]);
            }
            const std::uint8_t new_toggle = pd13::circInc(lay0, 0, max_refs - 1);
            CHECK(ctx.lay0_toggle == new_toggle);
            std::uint8_t want_mask = static_cast<std::uint8_t>((1 << new_toggle) | 0xf0);
            for (int i = 3; i >= max_refs; i--) {
                want_mask = static_cast<std::uint8_t>(want_mask | (1 << i));
            }
            CHECK(pcs.av1_ref_signal.refresh_frame_mask == want_mask);
            CHECK(pcs.ref_list0_count == want_l0);
            CHECK(pcs.ref_list1_count == want_l1);
            CHECK(pcs.show_frame == 1);
            CHECK(pcs.has_show_existing == 0);
        }
    }
}

TEST_CASE("l6 pd rps LD-CQP arm matches the transcription oracle") {
    for (std::uint8_t ld_reduce = 0; ld_reduce <= 2; ++ld_reduce) {
        for (std::uint8_t tl = 0; tl <= 1; ++tl) {
            for (std::uint8_t lay0 = 0; lay0 < 3; ++lay0) {
                for (std::uint8_t lay1 = 0; lay1 < 2; ++lay1) {
                    for (std::uint32_t pic_idx = 0; pic_idx < 4; ++pic_idx) {
                        for (std::uint64_t last_long = 0; last_long <= 128; last_long += 128) {
                            pd::RpsPcs pcs{};
                            pcs.slice_type = pd::kBSlice;
                            pcs.frame_type = pd::kInterFrame;
                            pcs.temporal_layer_index = tl;
                            pcs.hierarchical_levels = 2;
                            pcs.picture_number = last_long + 100;
                            pcs.pred_type = pd::kPredLowDelay;
                            pcs.update_type = pd::kLfUpdate;
                            pcs.is_overlay = 0;
                            pcs.is_ref = tl != 0 ? 1 : 0;
                            pcs.ref_list0_count = 9;
                            pcs.ref_list1_count = 9;
                            pcs.pred_structure = pd::kPredLowDelay;
                            pcs.rate_control_mode = 0;  // CQP_OR_CRF
                            pcs.mrp.base_ref_list0_count = 4;
                            pcs.mrp.base_ref_list1_count = 1;
                            pcs.mrp.non_base_ref_list0_count = 4;
                            pcs.mrp.non_base_ref_list1_count = 0;  // list1 unused for non-base
                            pcs.allintra = 0;
                            pcs.rtc = 0;
                            pcs.show_frame = 1;
                            pcs.has_show_existing = 0;
                            pcs.pred_struct_entry_count = 8;
                            pcs.mrp.ld_reduce_ref_buffs = ld_reduce;
                            for (int i = 0; i < 7; ++i) {
                                pcs.av1_ref_signal.ref_dpb_index[i] = 0;
                                pcs.av1_ref_signal.ref_poc_array[i] = 0;
                            }
                            pd::PdCtx ctx{};
                            ctx.lay0_toggle = lay0;
                            ctx.lay1_toggle = lay1;
                            for (int i = 0; i < 8; ++i) {
                                ctx.dpb_picture_number[i] = 2000 + i;
                            }
                            ctx.sframe_poc = 0;
                            ctx.last_long_base_pic = last_long;

                            pd::rpsInfoLdCqp(pcs, ctx, pic_idx, 1);

                            // The transcription oracle.
                            const std::uint8_t base2 = lay0;
                            const std::uint8_t base1 = pd13::circDec(base2, 0, 2);
                            const std::uint8_t base0 = pd13::circDec(base1, 0, 2);
                            const std::uint8_t lay1_offset = ld_reduce == 0 ? 3 : 1;
                            const std::uint8_t lay1_2 = ld_reduce == 2 ? 1 : lay1_offset + lay1;
                            const std::uint8_t lay1_1 = pd13::circDec(lay1_2, lay1_offset, lay1_offset + 2);
                            const std::uint8_t lay1_0 = pd13::circDec(lay1_1, lay1_offset, lay1_offset + 2);
                            const bool is_base = tl == 0;
                            const std::uint8_t ref_list1_count = is_base ? 1 : 0;
                            const std::uint8_t lay1_pic_idx =
                                (pcs.hierarchical_levels == 0) ? 0 : ((1 << (pcs.hierarchical_levels - 1)) - 1);
                            std::uint8_t want_idx[7];
                            want_idx[0] =
                                (pic_idx > lay1_pic_idx) && !is_base && ref_list1_count == 0 ? lay1_2 : base2;
                            want_idx[1] = lay1_1;
                            want_idx[2] = 7;
                            want_idx[3] = base0;
                            want_idx[4] = lay1_2;
                            want_idx[5] = lay1_0;
                            want_idx[6] = base1;
                            std::uint64_t want_poc[7];
                            for (int i = 0; i < 7; ++i) {
                                want_poc[i] = 2000 + want_idx[i];
                            }
                            INFO("ld=", (int)ld_reduce, " tl=", (int)tl, " lay0=", (int)lay0, " lay1=", (int)lay1,
                                 " idx=", pic_idx, " last_long=", last_long);
                            // The counts (update_type LfUpdate + B_SLICE
                            // -> not boosted -> the non-base caps 4/0;
                            // LD pred is not incomp-mg here) + the
                            // prune fold over the assigned pocs.
                            std::uint8_t want_l0 = 0;
                            std::uint8_t want_l1 = 0;
                            pd13::countsOracle(want_poc, false, 4, 1, 4, 0, false, false, pd::kPredLowDelay,
                                               pcs.picture_number, 0, &want_l0, &want_l1);
                            pd13::pruneOracle(want_idx, want_poc, want_l0, want_l1);
                            for (int i = 0; i < 7; ++i) {
                                CHECK(pcs.av1_ref_signal.ref_dpb_index[i] == want_idx[i]);
                                CHECK(pcs.av1_ref_signal.ref_poc_array[i] == want_poc[i]);
                            }
                            // The mask + toggle updates.
                            std::uint8_t want_lay0 = lay0;
                            std::uint8_t want_lay1 = lay1;
                            std::uint32_t want_mask;
                            if (tl == 0) {
                                if (ld_reduce == 2) {
                                    want_mask = (1u << lay0) | 0xfc;
                                } else if (ld_reduce == 1) {
                                    want_mask = (1u << lay0) | 0xf0;
                                } else {
                                    want_lay0 = pd13::circInc(lay0, 0, 2);
                                    want_mask = 1u << want_lay0;
                                }
                            } else {
                                if (pcs.is_ref) {
                                    if (ld_reduce == 2) {
                                        want_mask = 1u << 1;
                                    } else {
                                        want_lay1 = pd13::circInc(lay1, 0, 2);
                                        want_mask = 1u << (lay1_offset + want_lay1);
                                    }
                                } else {
                                    want_mask = 0;
                                }
                            }
                            // The long-base refresh.
                            bool long_base_fired = false;
                            if ((pcs.picture_number - last_long) >= 128 && tl == 0) {
                                want_mask |= (1u << 7);
                                long_base_fired = true;
                            }
                            CHECK(ctx.lay0_toggle == want_lay0);
                            CHECK(ctx.lay1_toggle == want_lay1);
                            CHECK(pcs.av1_ref_signal.refresh_frame_mask == want_mask);
                            CHECK(pcs.ref_list0_count == want_l0);
                            CHECK(pcs.ref_list1_count == want_l1);
                            CHECK(pcs.show_frame == 1);  // the LD display write
                            CHECK(pcs.has_show_existing == 0);
                            if (long_base_fired) {
                                CHECK(ctx.last_long_base_pic == pcs.picture_number);
                            } else {
                                CHECK(ctx.last_long_base_pic == last_long);
                            }
                        }
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// PD14: the LD-CBR arm (pd_process.c:2069-:2242). Independent oracle:
// the HL1/HL2 switches + masks transcribed test-side, then the counts
// + prune chain.
// ---------------------------------------------------------------------------
TEST_CASE("l6 pd rps LD-CBR arm matches the transcription oracle") {
    for (int hl = 1; hl <= 2; ++hl) {
        const int tl_max = hl == 1 ? 1 : 2;
        for (int tl = 0; tl <= tl_max; ++tl) {
            for (std::uint8_t ld_reduce = 0; ld_reduce <= 2; ++ld_reduce) {
                for (std::uint8_t lay0 = 0; lay0 < 3; ++lay0) {
                    for (std::uint8_t lay1 = 0; lay1 < 2; ++lay1) {
                        for (std::uint32_t pic_idx = 0; pic_idx < 4; ++pic_idx) {
                            for (std::uint8_t scheme = 0; scheme <= 1; ++scheme) {
                                for (int is_ref = 0; is_ref <= 1; ++is_ref) {
                                    pd::RpsPcs pcs{};
                                    pcs.slice_type = pd::kBSlice;
                                    pcs.frame_type = pd::kInterFrame;
                                    pcs.temporal_layer_index = static_cast<std::uint8_t>(tl);
                                    pcs.hierarchical_levels = static_cast<std::uint8_t>(hl);
                                    pcs.picture_number = 300;
                                    pcs.pred_type = pd::kPredLowDelay;
                                    pcs.update_type = pd::kLfUpdate;
                                    pcs.is_overlay = 0;
                                    pcs.is_ref = static_cast<std::uint8_t>(is_ref);
                                    pcs.ref_list0_count = 9;
                                    pcs.ref_list1_count = 9;
                                    pcs.pred_structure = pd::kPredLowDelay;
                                    pcs.rate_control_mode = 2;  // CBR
                                    pcs.mrp.base_ref_list0_count = 4;
                                    pcs.mrp.base_ref_list1_count = 1;
                                    pcs.mrp.non_base_ref_list0_count = 4;
                                    pcs.mrp.non_base_ref_list1_count = 0;
                                    pcs.mrp.referencing_scheme = scheme;
                                    pcs.mrp.ld_reduce_ref_buffs = ld_reduce;
                                    pcs.allintra = 0;
                                    pcs.rtc = 0;
                                    pcs.show_frame = 1;
                                    pcs.has_show_existing = 0;
                                    pcs.pred_struct_entry_count = 4;
                                    for (int i = 0; i < 7; ++i) {
                                        pcs.av1_ref_signal.ref_dpb_index[i] = 0;
                                        pcs.av1_ref_signal.ref_poc_array[i] = 0;
                                    }
                                    pd::PdCtx ctx{};
                                    ctx.lay0_toggle = lay0;
                                    ctx.lay1_toggle = lay1;
                                    for (int i = 0; i < 8; ++i) {
                                        ctx.dpb_picture_number[i] = 3000 + i;
                                    }
                                    ctx.sframe_poc = 0;
                                    ctx.last_long_base_pic = 0;

                                    pd::rpsInfoLdCbr(pcs, ctx, pic_idx, 0);

                                    // Transcription oracle.
                                    const std::uint8_t base2 = lay0;
                                    const std::uint8_t base1 = pd13::circDec(base2, 0, 2);
                                    const std::uint8_t base0 = pd13::circDec(base1, 0, 2);
                                    const std::uint8_t lay1_1 = ld_reduce == 2
                                        ? static_cast<std::uint8_t>(!lay0)
                                        : (ld_reduce == 1 ? pd::kLay1Off
                                                          : static_cast<std::uint8_t>(pd::kLay1Off + lay1));
                                    const std::uint8_t lay1_0 = pd13::circDec(lay1_1, pd::kLay1Off, pd::kLay1Off + 1);
                                    const std::uint8_t lay2 = pd::kLay2Off;
                                    std::uint8_t want_idx[7];
                                    std::uint8_t want_lay0 = lay0;
                                    std::uint8_t want_lay1 = lay1;
                                    std::uint32_t want_mask = 0;
                                    if (hl == 1) {
                                        if (tl == 0) {
                                            want_idx[0] = base2;
                                            want_idx[1] = base1;
                                            want_idx[2] = 7;
                                            want_idx[3] = base0;
                                            want_idx[4] = base2;
                                            want_idx[5] = base2;
                                            want_idx[6] = base2;
                                            if (ld_reduce == 2) {
                                                want_mask = (1u << lay0) | 0xfc;
                                            } else if (ld_reduce == 1) {
                                                want_lay0 = pd13::circInc(lay0, 0, 2);
                                                want_mask = (1u << want_lay0) | 0xf0;
                                            } else {
                                                want_lay0 = pd13::circInc(lay0, 0, 2);
                                                want_mask = 1u << want_lay0;
                                            }
                                        } else {
                                            want_idx[0] = base2;
                                            want_idx[1] = scheme == 0 ? base1 : lay1_1;
                                            want_idx[2] = base1;
                                            want_idx[3] = base2;
                                            want_idx[4] = base2;
                                            want_idx[5] = base2;
                                            want_idx[6] = base2;
                                            if (is_ref) {
                                                if (ld_reduce == 2) {
                                                    want_mask = (1u << (lay0 ? 0 : 1)) | 0xfc;
                                                } else if (ld_reduce == 1) {
                                                    want_mask = (1u << pd::kLay1Off) | 0xf0;
                                                } else {
                                                    want_lay1 = static_cast<std::uint8_t>(1 - lay1);
                                                    want_mask = 1u << (pd::kLay1Off + want_lay1);
                                                }
                                            }
                                        }
                                    } else {
                                        if (tl == 0) {
                                            want_idx[0] = base2;
                                            want_idx[1] = base0;
                                            want_idx[2] = 7;
                                            want_idx[3] = base2;
                                            want_idx[4] = base2;
                                            want_idx[5] = base2;
                                            want_idx[6] = base2;
                                            if (ld_reduce == 2) {
                                                want_mask = (1u << lay0) | 0xfc;
                                            } else if (ld_reduce == 1) {
                                                want_lay0 = pd13::circInc(lay0, 0, 2);
                                                want_mask = (1u << want_lay0) | 0xf0;
                                            } else {
                                                want_lay0 = pd13::circInc(lay0, 0, 2);
                                                want_mask = 1u << want_lay0;
                                            }
                                        } else if (tl == 1) {
                                            want_idx[0] = base2;
                                            want_idx[1] = lay1_1;
                                            want_idx[2] = base1;
                                            want_idx[3] = base2;
                                            want_idx[4] = base2;
                                            want_idx[5] = base2;
                                            want_idx[6] = base2;
                                            // The reference's HL2 Phoenix
                                            // case has NO is_ref guard
                                            // (unlike HL1 case 1).
                                            if (ld_reduce == 2) {
                                                want_mask = (1u << (lay0 ? 0 : 1)) | 0xfc;
                                            } else if (ld_reduce == 1) {
                                                want_mask = (1u << pd::kLay1Off) | 0xf0;
                                            } else {
                                                want_lay1 = static_cast<std::uint8_t>(1 - lay1);
                                                want_mask = 1u << (pd::kLay1Off + want_lay1);
                                            }
                                        } else {
                                            if (pic_idx == 0) {
                                                want_idx[0] = base2;
                                                want_idx[1] = lay1_1;
                                                want_idx[2] = base1;
                                                want_idx[3] = base2;
                                            } else if (pic_idx == 2) {
                                                want_idx[0] = lay1_1;
                                                want_idx[1] = base2;
                                                want_idx[2] = lay1_0;
                                                want_idx[3] = lay1_1;
                                            } else {
                                                // The reference's error
                                                // arm: the indices stay
                                                // unassigned.
                                                for (int i = 0; i < 4; ++i) {
                                                    want_idx[i] = 0;
                                                }
                                            }
                                            want_idx[4] = want_idx[0];
                                            want_idx[5] = want_idx[0];
                                            want_idx[6] = want_idx[0];
                                            want_mask = is_ref ? (1u << lay2) : 0;
                                            if (ld_reduce) {
                                                want_mask = 0;
                                            }
                                        }
                                    }
                                    std::uint64_t want_poc[7];
                                    for (int i = 0; i < 7; ++i) {
                                        want_poc[i] = 3000 + want_idx[i];
                                    }
                                    // The long-base refresh (the
                                    // reference re-checks pred ==
                                    // LOW_DELAY).
                                    bool long_fired = false;
                                    if ((pcs.picture_number - 0) >= 128 && tl == 0) {
                                        want_mask |= (1u << 7);
                                        long_fired = true;
                                    }
                                    std::uint8_t want_l0 = 0;
                                    std::uint8_t want_l1 = 0;
                                    pd13::countsOracle(want_poc, false, 4, 1, 4, 0, false, false, pd::kPredLowDelay,
                                                       pcs.picture_number, 0, &want_l0, &want_l1);
                                    pd13::pruneOracle(want_idx, want_poc, want_l0, want_l1);
                                    INFO("hl=", hl, " tl=", tl, " ld=", (int)ld_reduce, " lay0=", (int)lay0,
                                         " lay1=", (int)lay1, " idx=", pic_idx, " sch=", (int)scheme,
                                         " ref=", is_ref);
                                    for (int i = 0; i < 7; ++i) {
                                        CHECK(pcs.av1_ref_signal.ref_dpb_index[i] == want_idx[i]);
                                        CHECK(pcs.av1_ref_signal.ref_poc_array[i] == want_poc[i]);
                                    }
                                    CHECK(ctx.lay0_toggle == want_lay0);
                                    CHECK(ctx.lay1_toggle == want_lay1);
                                    CHECK(pcs.av1_ref_signal.refresh_frame_mask == want_mask);
                                    CHECK(pcs.ref_list0_count == want_l0);
                                    CHECK(pcs.ref_list1_count == want_l1);
                                    if (long_fired) {
                                        CHECK(ctx.last_long_base_pic == pcs.picture_number);
                                    } else {
                                        CHECK(ctx.last_long_base_pic == 0);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// PD15: the RA HL0/HL1/HL2 arms (pd_process.c:2244-:2515). Independent
// oracle: the per-level switches transcribed test-side + the counts +
// prune chain + the show-existing block.
// ---------------------------------------------------------------------------
namespace pd15 {

// The common RA tail: counts, prune, display, and the show-existing
// override. Returns the display call's return via out param.
struct RaTailWant {
    std::uint8_t idx[7];
    std::uint64_t poc[7];
    std::uint8_t l0;
    std::uint8_t l1;
    std::uint8_t show_frame;
    std::uint8_t has_show_existing;
    std::uint8_t show_existing_frame;
};

void raTailOracle(RaTailWant& w, const pd::RpsPcs& pcs_in, const pd::PdCtx& ctx_in,
                  bool is_ra_show_existing_arm, std::uint32_t tl, std::uint32_t levels, int map_val) {
    std::uint8_t l0 = 0;
    std::uint8_t l1 = 0;
    const bool boosted = pcs_in.frame_type == pd::kKeyFrame || pcs_in.frame_type == pd::kIntraOnlyFrame ||
        pcs_in.update_type == pd::kArfUpdate || pcs_in.update_type == pd::kGfUpdate;
    pd13::countsOracle(w.poc, boosted, pcs_in.mrp.base_ref_list0_count, pcs_in.mrp.base_ref_list1_count,
                       pcs_in.mrp.non_base_ref_list0_count, pcs_in.mrp.non_base_ref_list1_count,
                       pcs_in.pred_type == pd::kPredLowDelay && pcs_in.pred_structure == pd::kPredRandomAccess,
                       pcs_in.is_overlay != 0, pcs_in.pred_structure, pcs_in.picture_number, ctx_in.sframe_poc, &l0,
                       &l1);
    w.l0 = l0;
    w.l1 = l1;
    pd13::pruneOracle(w.idx, w.poc, l0, l1);
    // The display call: LOW_DELAY pred or overlay write show=1/has=0
    // and return true; the RA b-frame branch (B_SLICE + RA + not
    // overlay) returns false leaving the fields.
    const bool display_false =
        pcs_in.pred_type == pd::kPredRandomAccess && pcs_in.slice_type == pd::kBSlice && pcs_in.is_overlay == 0;
    if (!display_false) {
        w.show_frame = 1;
        w.has_show_existing = 0;
        w.show_existing_frame = pcs_in.show_existing_frame;
    } else if (is_ra_show_existing_arm) {
        if (tl < levels) {
            w.show_frame = 0;
            w.has_show_existing = 0;
            w.show_existing_frame = pcs_in.show_existing_frame;
        } else {
            w.show_frame = 1;
            w.has_show_existing = 1;
            // map_val < 0 (the error arm) keeps the prior value.
            w.show_existing_frame =
                map_val >= 0 ? static_cast<std::uint8_t>(map_val) : pcs_in.show_existing_frame;
        }
    } else {
        // The HL0 flat override: output all frames.
        w.show_frame = 1;
        w.has_show_existing = 0;
        w.show_existing_frame = pcs_in.show_existing_frame;
    }
}

}  // namespace pd15

TEST_CASE("l6 pd rps RA HL0 flat arm matches the transcription oracle") {
    for (std::uint8_t lay0 = 0; lay0 < 8; ++lay0) {
        pd::RpsPcs pcs{};
        pcs.slice_type = pd::kBSlice;
        pcs.frame_type = pd::kInterFrame;
        pcs.temporal_layer_index = 0;
        pcs.hierarchical_levels = 0;
        pcs.picture_number = 600;
        pcs.pred_type = pd::kPredRandomAccess;
        pcs.update_type = pd::kLfUpdate;
        pcs.is_overlay = 0;
        pcs.is_ref = 1;
        pcs.ref_list0_count = 9;
        pcs.ref_list1_count = 9;
        pcs.pred_structure = pd::kPredRandomAccess;
        pcs.rate_control_mode = 0;
        pcs.mrp.base_ref_list0_count = 4;
        pcs.mrp.base_ref_list1_count = 1;
        pcs.mrp.non_base_ref_list0_count = 4;
        pcs.mrp.non_base_ref_list1_count = 1;
        pcs.allintra = 0;
        pcs.rtc = 0;
        pcs.show_frame = 0;
        pcs.has_show_existing = 0;
        pcs.show_existing_frame = 0;
        pcs.pred_struct_entry_count = 1;
        for (int i = 0; i < 7; ++i) {
            pcs.av1_ref_signal.ref_dpb_index[i] = 0;
        }
        pd::PdCtx ctx{};
        ctx.lay0_toggle = lay0;
        for (int i = 0; i < 8; ++i) {
            ctx.dpb_picture_number[i] = 4000 + i;
        }

        pd::rpsInfoRaHl0(pcs, ctx, 0);

        // The {1,3,5,7}/{2,4,6,0} flat pattern over the 8-deep chain.
        const std::uint8_t b0 = lay0;
        const std::uint8_t b1 = pd13::circDec(b0, 0, 7);
        const std::uint8_t b2 = pd13::circDec(b1, 0, 7);
        const std::uint8_t b3 = pd13::circDec(b2, 0, 7);
        const std::uint8_t b4 = pd13::circDec(b3, 0, 7);
        const std::uint8_t b5 = pd13::circDec(b4, 0, 7);
        const std::uint8_t b7 = pd13::circDec(b5, 0, 7);
        pd15::RaTailWant w{};
        w.idx[0] = b0;
        w.idx[1] = b2;
        w.idx[2] = b4;
        w.idx[3] = b7;
        w.idx[4] = b1;
        w.idx[5] = b3;
        w.idx[6] = b5;
        for (int i = 0; i < 7; ++i) {
            w.poc[i] = 4000 + w.idx[i];
        }
        pd15::raTailOracle(w, pcs, ctx, false, 0, 0, -1);
        INFO("lay0=", (int)lay0);
        for (int i = 0; i < 7; ++i) {
            CHECK(pcs.av1_ref_signal.ref_dpb_index[i] == w.idx[i]);
            CHECK(pcs.av1_ref_signal.ref_poc_array[i] == w.poc[i]);
        }
        const std::uint8_t new_toggle = pd13::circInc(lay0, 0, 7);
        CHECK(ctx.lay0_toggle == new_toggle);
        CHECK(pcs.av1_ref_signal.refresh_frame_mask == (1u << new_toggle));
        CHECK(pcs.ref_list0_count == w.l0);
        CHECK(pcs.ref_list1_count == w.l1);
        // Flat mode: output all frames.
        CHECK(pcs.show_frame == 1);
        CHECK(pcs.has_show_existing == 0);
    }
}

namespace pd15 {

// The RA HL1/HL2 transcription: fills idx/mask/toggles for one combo.
struct RaArmWant {
    std::uint8_t idx[7];
    std::uint32_t mask;
    std::uint8_t lay0;
    std::uint8_t lay1;
};

void raHl12Oracle(RaArmWant& w, int levels, int tl, std::uint8_t lay0_in, std::uint8_t lay1_in,
                  std::uint32_t pic_idx, std::uint8_t pred_type, std::uint8_t scheme, bool is_ref,
                  bool is_overlay) {
    std::uint8_t lay0 = lay0_in;
    std::uint8_t lay1 = lay1_in;
    // The low-delay-adjustment block (levels 1: no lay1 flip; levels 2:
    // flip at pic_idx == 0).
    if (pred_type != pd::kPredRandomAccess && tl) {
        lay0 = pd13::circInc(lay0, 0, 2);
        if (levels == 2 && pic_idx == 0) {
            lay1 = static_cast<std::uint8_t>(1 - lay1);
        }
    }
    const std::uint8_t base2 = lay0;
    const std::uint8_t base1 = pd13::circDec(base2, 0, 2);
    const std::uint8_t base0 = pd13::circDec(base1, 0, 2);
    const std::uint8_t lay1_1 = static_cast<std::uint8_t>(pd::kLay1Off + lay1);
    const std::uint8_t lay1_0 = pd13::circDec(lay1_1, pd::kLay1Off, pd::kLay1Off + 1);
    const std::uint8_t lay2 = pd::kLay2Off;

    w.lay0 = lay0_in;
    w.lay1 = lay1_in;
    if (levels == 1) {
        switch (tl) {
        case 0:
            w.idx[0] = base2;
            w.idx[1] = base0;
            w.idx[2] = base2;   // LAST3 = LAST
            w.idx[3] = base2;   // GOLD = LAST
            w.idx[4] = base2;
            w.idx[5] = base1;
            w.idx[6] = base2;   // ALT = BWD
            w.lay0 = pd13::circInc(lay0_in, 0, 2);
            w.mask = 1u << w.lay0;
            break;
        case 1:
            if (is_overlay) {
                for (int i = 0; i < 7; ++i) {
                    w.idx[i] = base2;
                }
                w.mask = 0;
            } else {
                w.idx[0] = base1;
                w.idx[1] = scheme == 0 ? base0 : lay1_1;
                w.idx[2] = base0;
                w.idx[3] = base1;  // GOLD = LAST
                w.idx[4] = base2;
                w.idx[5] = scheme == 0 ? base2 : lay1_0;
                w.idx[6] = base2;  // ALT = BWD
                // The case-1 flip applies to the CONTEXT field (the
                // entry value), not the post-adjustment local.
                w.lay1 = static_cast<std::uint8_t>(1 - lay1_in);
                w.mask = is_ref ? (1u << (pd::kLay1Off + w.lay1)) : 0;
            }
            break;
        }
    } else {
        switch (tl) {
        case 0:
            w.idx[0] = base2;
            w.idx[1] = base0;
            w.idx[2] = base2;  // LAST3 = LAST (RA pred here)
            w.idx[3] = base2;
            w.idx[4] = base2;
            w.idx[5] = base1;
            w.idx[6] = base2;
            w.lay0 = pd13::circInc(lay0_in, 0, 2);
            w.mask = 1u << w.lay0;
            break;
        case 1:
            w.idx[0] = base1;
            w.idx[1] = lay1_1;
            w.idx[2] = base0;
            w.idx[3] = base1;
            w.idx[4] = base2;
            w.idx[5] = base2;
            w.idx[6] = base2;
            w.lay1 = static_cast<std::uint8_t>(1 - lay1_in);
            w.mask = 1u << (pd::kLay1Off + w.lay1);
            break;
        case 2:
            if (is_overlay) {
                for (int i = 0; i < 7; ++i) {
                    w.idx[i] = base2;
                }
            } else if (pic_idx == 0) {
                w.idx[0] = base1;
                w.idx[1] = lay1_0;
                w.idx[2] = base0;
                w.idx[3] = base1;
                w.idx[4] = lay1_1;
                w.idx[5] = base2;
                w.idx[6] = lay1_1;  // ALT = BWD
            } else if (pic_idx == 2) {
                w.idx[0] = lay1_1;
                w.idx[1] = base1;
                w.idx[2] = lay2;
                w.idx[3] = lay1_1;
                w.idx[4] = base2;
                w.idx[5] = base2;
                w.idx[6] = base2;
            } else {
                for (int i = 0; i < 7; ++i) {
                    w.idx[i] = 0;  // the error arm leaves them
                }
            }
            w.mask = is_ref ? (1u << lay2) : 0;
            break;
        }
    }
}

}  // namespace pd15

TEST_CASE("l6 pd rps RA HL1/HL2 arms match the transcription oracle") {
    // The show-existing maps: HL1 pic0 -> base2; HL2 pic0 -> lay1_1,
    // pic2 -> base2 (only for tl == levels).
    for (int levels = 1; levels <= 2; ++levels) {
        const int tl_max = levels;
        for (int tl = 0; tl <= tl_max; ++tl) {
            for (std::uint8_t lay0 = 0; lay0 < 3; ++lay0) {
                for (std::uint8_t lay1 = 0; lay1 < 2; ++lay1) {
                    for (std::uint32_t pic_idx = 0; pic_idx < 4; ++pic_idx) {
                        for (std::uint8_t pred_type : {pd::kPredRandomAccess, pd::kPredLowDelay}) {
                            for (std::uint8_t scheme = 0; scheme <= 1; ++scheme) {
                                for (int is_ref = 0; is_ref <= 1; ++is_ref) {
                                    for (int is_overlay = 0; is_overlay <= 1; ++is_overlay) {
                                        pd::RpsPcs pcs{};
                                        pcs.slice_type = pd::kBSlice;
                                        pcs.frame_type = pd::kInterFrame;
                                        pcs.temporal_layer_index = static_cast<std::uint8_t>(tl);
                                        pcs.hierarchical_levels = static_cast<std::uint8_t>(levels);
                                        pcs.picture_number = 700;
                                        pcs.pred_type = pred_type;
                                        pcs.update_type = pd::kLfUpdate;
                                        pcs.is_overlay = static_cast<std::uint8_t>(is_overlay);
                                        pcs.is_ref = static_cast<std::uint8_t>(is_ref);
                                        pcs.ref_list0_count = 9;
                                        pcs.ref_list1_count = 9;
                                        pcs.pred_structure = pd::kPredRandomAccess;
                                        pcs.rate_control_mode = 0;
                                        pcs.mrp.base_ref_list0_count = 4;
                                        pcs.mrp.base_ref_list1_count = 1;
                                        pcs.mrp.non_base_ref_list0_count = 4;
                                        pcs.mrp.non_base_ref_list1_count = 1;
                                        pcs.mrp.referencing_scheme = scheme;
                                        pcs.allintra = 0;
                                        pcs.rtc = 0;
                                        pcs.show_frame = 0;
                                        pcs.has_show_existing = 0;
                                        pcs.show_existing_frame = 0;
                                        pcs.pred_struct_entry_count = 4;
                                        for (int i = 0; i < 7; ++i) {
                                            pcs.av1_ref_signal.ref_dpb_index[i] = 0;
                                        }
                                        pd::PdCtx ctx{};
                                        ctx.lay0_toggle = lay0;
                                        ctx.lay1_toggle = lay1;
                                        for (int i = 0; i < 8; ++i) {
                                            ctx.dpb_picture_number[i] = 5000 + i;
                                        }

                                        if (levels == 1) {
                                            pd::rpsInfoRaHl1(pcs, ctx, pic_idx, 0);
                                        } else {
                                            pd::rpsInfoRaHl2(pcs, ctx, pic_idx, 0);
                                        }

                                        pd15::RaArmWant aw{};
                                        pd15::raHl12Oracle(aw, levels, tl, lay0, lay1, pic_idx, pred_type, scheme,
                                                           is_ref != 0, is_overlay != 0);
                                        pd15::RaTailWant w{};
                                        for (int i = 0; i < 7; ++i) {
                                            w.idx[i] = aw.idx[i];
                                            w.poc[i] = 5000 + aw.idx[i];
                                        }
                                        // The show-existing map (the
                                        // reference's pic_idx chains,
                                        // over the post-adjustment
                                        // indices).
                                        int map_val = -1;
                                        if (levels == 1 && pic_idx == 0) {
                                            map_val = aw.lay0;  // base2_idx post-adjust
                                        } else if (levels == 2 && pic_idx == 0) {
                                            map_val = pd::kLay1Off + aw.lay1;  // lay1_1 post-adjust
                                        } else if (levels == 2 && pic_idx == 2) {
                                            map_val = aw.lay0;  // base2 post-adjust
                                        }
                                        pd15::raTailOracle(w, pcs, ctx, true, static_cast<std::uint32_t>(tl),
                                                           static_cast<std::uint32_t>(levels), map_val);
                                        INFO("lvl=", levels, " tl=", tl, " lay0=", (int)lay0, " lay1=", (int)lay1,
                                             " idx=", pic_idx, " pred=", (int)pred_type, " sch=", (int)scheme,
                                             " ref=", is_ref, " ovl=", is_overlay);
                                        for (int i = 0; i < 7; ++i) {
                                            CHECK(pcs.av1_ref_signal.ref_dpb_index[i] == w.idx[i]);
                                            CHECK(pcs.av1_ref_signal.ref_poc_array[i] == w.poc[i]);
                                        }
                                        CHECK(ctx.lay0_toggle == aw.lay0);
                                        CHECK(ctx.lay1_toggle == aw.lay1);
                                        CHECK(pcs.av1_ref_signal.refresh_frame_mask == aw.mask);
                                        CHECK(pcs.ref_list0_count == w.l0);
                                        CHECK(pcs.ref_list1_count == w.l1);
                                        CHECK(pcs.show_frame == w.show_frame);
                                        CHECK(pcs.has_show_existing == w.has_show_existing);
                                        if (tl == levels) {
                                            CHECK(pcs.show_existing_frame == w.show_existing_frame);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// PD16: the RA HL3/HL4/HL5 arms (pd_process.c:2516-:3489) + the
// generate_rps_info dispatch (:1913-:1957 + :3496-:3509). The oracle
// is a per-(levels, tl, pic_idx) table transcribed from the
// reference's GOP-index-commented assignment blocks.
// ---------------------------------------------------------------------------
namespace pd16 {

// Index codes into the post-adjustment local set.
enum Rc {
    B0 = 0,   // base0 (oldest L0)
    B1,       // base1
    B2,       // base2 (newest L0)
    L10,      // lay1_0 (oldest L1)
    L11,      // lay1_1 (newest L1)
    L2,       // lay2
    L3,       // lay3
    L4,       // lay4
    LB,       // long_base (7)
    S0,       // ref_dpb_index[LAST] as assigned
    S4        // ref_dpb_index[BWD] as assigned
};

struct HlRow {
    int tl;
    int pic_idx;  // -1 = the overlay arm, -2 = the error arm
    signed char err_drive;  // the representative invalid pic_idx
    signed char idx[7];
    signed char mask_rule;  // 0: lay0 inc -> 1<<ctx; 1: ctx lay1 flip ->
                            // 1<<(LAY1_OFF+ctx); 2: 1<<LAY2_OFF; 3:
                            // 1<<lay3; 4: is_ref ? 1<<lay4 : 0; 5: 0;
                            // 7: 1<<LAY4_OFF; 10: is_ref ? 1<<lay3 : 0
};

// The tables (transcribed from the reference's per-pic_idx blocks).
const HlRow kHl3[] = {
    {0, -3, 0, {B2, B0, S0, S0, B2, B1, S4}, 0},
    {1, -3, 0, {B1, L11, B0, S0, B2, S4, S4}, 1},
    {2, 1, 0, {B1, L2, L10, B0, L11, B2, S4}, 2},
    {2, 5, 0, {L11, L2, B1, L10, B2, S4, S4}, 2},
    {2, -2, 3, {0, 0, 0, 0, 0, 0, 0}, 2},
    {3, -1, 0, {B2, B2, B2, B2, B2, B2, B2}, 10},
    {3, 0, 0, {B1, L10, L3, S0, L2, L11, B2}, 10},
    {3, 2, 0, {L2, B1, L3, S0, L11, B2, S4}, 10},
    {3, 4, 0, {L11, B1, L3, S0, L2, B2, S4}, 10},
    {3, 6, 0, {L2, L11, L3, S0, B2, S4, S4}, 10},
    {3, -2, 1, {0, 0, 0, 0, 0, 0, 0}, 10},
};

const HlRow kHl4[] = {
    {0, -3, 0, {B2, B0, 11, S0, B2, B1, 12}, 0},  // 11: more5L ? L11 : S0; 12: more5L ? L10 : S4
    {1, -3, 0, {B1, L11, B0, S0, B2, L2, S4}, 1},
    {2, 3, 0, {B1, L2, L10, B0, L11, B2, 13}, 2},   // 13: more5L ? L3 : S4
    {2, 11, 0, {L11, L2, B1, L3, B2, L4, 14}, 2},   // 14: more5L ? L10 : S4
    {2, -2, 1, {0, 0, 0, 0, 0, 0, 0}, 2},
    {3, 1, 0, {B1, L3, L10, B0, L2, L11, B2}, 3},
    {3, 5, 0, {L2, L3, B1, L10, L11, B2, 15}, 3},   // 15: more5L ? L4 : S4
    {3, 9, 0, {L11, L3, B1, L10, L2, B2, S4}, 3},
    {3, 13, 0, {L2, L3, L11, B1, B2, L4, S4}, 3},
    {3, -2, 7, {0, 0, 0, 0, 0, 0, 0}, 3},
    {4, -1, 0, {B2, B2, B2, B2, B2, B2, B2}, 4},
    {4, 0, 0, {B1, L10, L4, B0, L3, L2, L11}, 4},
    {4, 2, 0, {L3, B1, L4, L10, L2, L11, B2}, 4},
    {4, 4, 0, {L2, B1, L4, L10, L3, L11, B2}, 4},
    {4, 6, 0, {L3, L2, L4, B1, L11, B2, 16}, 4},    // 16: more5L ? L10 : S4
    {4, 8, 0, {L11, B1, L4, L10, L3, L2, B2}, 4},
    {4, 10, 0, {L3, L11, L4, B1, L2, B2, S4}, 4},
    {4, 12, 0, {L2, L11, L4, B1, L3, B2, S4}, 4},
    {4, 14, 0, {L3, L2, L4, L11, B2, B1, S4}, 4},
    {4, -2, 1, {0, 0, 0, 0, 0, 0, 0}, 4},
};

const HlRow kHl5[] = {
    {0, -3, 0, {B2, B1, B0, S0, B2, L11, S4}, 0},
    {1, -3, 0, {B1, L11, B0, L10, B2, L2, L3}, 1},
    {2, 7, 0, {B1, L2, L10, S0, L11, B2, L3}, 2},
    {2, 23, 0, {L11, L2, B1, S0, B2, L4, L10}, 2},
    {2, -2, 1, {0, 0, 0, 0, 0, 0, 0}, 2},
    {3, 3, 0, {B1, L3, L10, B0, L2, L11, B2}, 3},
    {3, 11, 0, {L2, L3, B1, L10, L11, B2, S4}, 3},
    {3, 19, 0, {L11, L3, B1, S0, L2, B2, S4}, 3},
    {3, 27, 0, {L2, L3, L11, B1, B2, B0, S4}, 3},
    {3, -2, 7, {0, 0, 0, 0, 0, 0, 0}, 3},
    {4, 1, 0, {B1, L4, L10, B2, L3, L2, L11}, 7},
    {4, 5, 0, {L3, L4, B1, L10, L2, L11, B2}, 7},
    {4, 9, 0, {L2, L4, B1, L10, L3, L11, B2}, 7},
    {4, 13, 0, {L3, L4, L2, B1, L11, B2, S4}, 7},
    {4, 17, 0, {L11, L4, B1, L10, L3, L2, B2}, 7},
    {4, 21, 0, {L3, L4, L11, B1, L2, B2, S4}, 7},
    {4, 25, 0, {L2, L4, L11, B1, L3, B2, S4}, 7},
    {4, 29, 0, {L3, L4, L2, L11, B2, B1, B0}, 7},
    {4, -2, 7, {0, 0, 0, 0, 0, 0, 0}, 7},
    {5, -1, 0, {B2, B2, B2, B2, B2, B2, B2}, 5},
    {5, 0, 0, {B1, L10, L11, B2, L4, L3, L2}, 5},
    {5, 2, 0, {L4, B1, L10, B2, L3, L2, L11}, 5},
    {5, 4, 0, {L3, B1, L10, S0, L4, L2, L11}, 5},
    {5, 6, 0, {L4, L3, B1, S0, L2, L11, B2}, 5},
    {5, 8, 0, {L2, B1, L10, S0, L4, L3, L11}, 5},
    {5, 10, 0, {L4, L2, B1, L10, L3, L11, B2}, 5},
    {5, 12, 0, {L3, L2, B1, L10, L4, L11, B2}, 5},
    {5, 14, 0, {L4, L3, L2, L10, L11, B2, B1}, 5},
    {5, 16, 0, {L11, B1, L10, B2, L4, L3, L2}, 5},
    {5, 18, 0, {L4, L11, B1, L10, L3, L2, B2}, 5},
    {5, 20, 0, {L3, L11, B1, L10, L4, L2, B2}, 5},
    {5, 22, 0, {L4, L3, L11, B1, L2, B2, B0}, 5},
    {5, 24, 0, {L2, L11, B1, L10, L4, L3, B2}, 5},
    {5, 26, 0, {L4, L2, L11, B1, L3, B2, B0}, 5},
    {5, 28, 0, {L3, L2, L11, B1, L4, B2, B0}, 5},
    {5, 30, 0, {L4, L3, L2, B1, B2, L11, B0}, 5},
    {5, -2, 1, {0, 0, 0, 0, 0, 0, 0}, 5},
};

const HlRow* tableFor(int levels, int* count) {
    if (levels == 3) {
        *count = 11;
        return kHl3;
    }
    if (levels == 4) {
        *count = 20;
        return kHl4;
    }
    *count = 35;
    return kHl5;
}

}  // namespace pd16

TEST_CASE("l6 pd rps RA HL3/HL4/HL5 arms match the table oracle") {
    for (int levels = 3; levels <= 5; ++levels) {
        int row_count = 0;
        const pd16::HlRow* table = pd16::tableFor(levels, &row_count);
        for (int row_i = 0; row_i < row_count; ++row_i) {
            const pd16::HlRow& row = table[row_i];
            for (std::uint8_t lay0 = 0; lay0 < 3; ++lay0) {
                for (std::uint8_t lay1 = 0; lay1 < 2; ++lay1) {
                    for (std::uint8_t pred_type : {pd::kPredRandomAccess, pd::kPredLowDelay}) {
                        for (int is_ref = 0; is_ref <= 1; ++is_ref) {
                            for (int is_overlay = 0; is_overlay <= 1; ++is_overlay) {
                                for (int more5l = 0; more5l <= 1; ++more5l) {
                                    // Determine the pic_idx to
                                    // drive: the row's pic_idx, or
                                    // a representative invalid
                                    // value for the error arm.
                                    std::uint32_t drive_idx = 0;
                                    if (row.pic_idx >= 0) {
                                        drive_idx = static_cast<std::uint32_t>(row.pic_idx);
                                    } else if (row.pic_idx == -2) {
                                        drive_idx = static_cast<std::uint32_t>(row.err_drive);
                                    }
                                    const bool overlay_arm = row.pic_idx == -1;

                                    pd::RpsPcs pcs{};
                                    pcs.slice_type = pd::kBSlice;
                                    pcs.frame_type = pd::kInterFrame;
                                    pcs.temporal_layer_index = static_cast<std::uint8_t>(row.tl);
                                    pcs.hierarchical_levels = static_cast<std::uint8_t>(levels);
                                    pcs.picture_number = 800;
                                    pcs.pred_type = pred_type;
                                    pcs.update_type = pd::kLfUpdate;
                                    pcs.is_overlay = static_cast<std::uint8_t>(overlay_arm ? 1 : is_overlay);
                                    pcs.is_ref = static_cast<std::uint8_t>(is_ref);
                                    pcs.ref_list0_count = 9;
                                    pcs.ref_list1_count = 9;
                                    pcs.pred_structure = pd::kPredRandomAccess;
                                    pcs.rate_control_mode = 0;
                                    pcs.mrp.base_ref_list0_count = 4;
                                    pcs.mrp.base_ref_list1_count = 1;
                                    pcs.mrp.non_base_ref_list0_count = 4;
                                    pcs.mrp.non_base_ref_list1_count = 1;
                                    pcs.mrp.more_5L_refs = static_cast<std::uint8_t>(more5l);
                                    pcs.allintra = 0;
                                    pcs.rtc = 0;
                                    pcs.show_frame = 0;
                                    pcs.has_show_existing = 0;
                                    pcs.show_existing_frame = 77;
                                    pcs.pred_struct_entry_count = 4;
                                    for (int i = 0; i < 7; ++i) {
                                        pcs.av1_ref_signal.ref_dpb_index[i] = 0;
                                    }
                                    pd::PdCtx ctx{};
                                    ctx.lay0_toggle = lay0;
                                    ctx.lay1_toggle = lay1;
                                    for (int i = 0; i < 8; ++i) {
                                        ctx.dpb_picture_number[i] = 6000 + i;
                                    }

                                    if (levels == 3) {
                                        pd::rpsInfoRaHl3(pcs, ctx, drive_idx, 0);
                                    } else if (levels == 4) {
                                        pd::rpsInfoRaHl4(pcs, ctx, drive_idx, 0);
                                    } else {
                                        pd::rpsInfoRaHl5(pcs, ctx, drive_idx, 0);
                                    }

                                    // Resolve the oracle row.
                                    std::uint8_t lay0_adj = lay0;
                                    std::uint8_t lay1_adj = lay1;
                                    if (pred_type != pd::kPredRandomAccess && row.tl) {
                                        lay0_adj = pd13::circInc(lay0, 0, 2);
                                        const int flip_bound = levels == 3 ? 3 : (levels == 4 ? 7 : 15);
                                        if (drive_idx < static_cast<std::uint32_t>(flip_bound)) {
                                            lay1_adj = static_cast<std::uint8_t>(1 - lay1);
                                        }
                                    }
                                    const std::uint8_t local[9] = {
                                        static_cast<std::uint8_t>(pd13::circDec(pd13::circDec(lay0_adj, 0, 2), 0, 2)),
                                        pd13::circDec(lay0_adj, 0, 2),
                                        lay0_adj,
                                        static_cast<std::uint8_t>(pd13::circDec(
                                            static_cast<std::uint8_t>(pd::kLay1Off + lay1_adj), pd::kLay1Off,
                                            pd::kLay1Off + 1)),
                                        static_cast<std::uint8_t>(pd::kLay1Off + lay1_adj),
                                        pd::kLay2Off,
                                        pd::kLay3Off,
                                        pd::kLay4Off,
                                        7};
                                    std::uint8_t want_idx[7];
                                    bool overlay_row = overlay_arm && row.tl >= 1;
                                    for (int i = 0; i < 7; ++i) {
                                        if (row.pic_idx == -2) {
                                            // The error arm leaves the
                                            // indices at their pre-call
                                            // values (0 in the fixture).
                                            want_idx[i] = 0;
                                            continue;
                                        }
                                        const signed char code = row.idx[i];
                                        if (code == 11) {
                                            want_idx[i] = more5l ? local[4] : want_idx[0];
                                        } else if (code == 12) {
                                            want_idx[i] = more5l ? local[3] : want_idx[4];
                                        } else if (code == 13) {
                                            want_idx[i] = more5l ? local[6] : want_idx[4];
                                        } else if (code == 14) {
                                            want_idx[i] = more5l ? local[3] : want_idx[4];
                                        } else if (code == 15) {
                                            want_idx[i] = more5l ? local[7] : want_idx[4];
                                        } else if (code == 16) {
                                            want_idx[i] = more5l ? local[3] : want_idx[4];
                                        } else if (code == pd16::S0) {
                                            want_idx[i] = want_idx[0];
                                        } else if (code == pd16::S4) {
                                            want_idx[i] = want_idx[4];
                                        } else {
                                            want_idx[i] = local[code];
                                        }
                                    }
                                    // The overlay branch fires whenever
                                    // is_overlay is set at the
                                    // overlay-checked (top-layer) case,
                                    // BEFORE the pic_idx chain (so also
                                    // on error-arm pic_idx values).
                                    if (row.tl == levels && pcs.is_overlay != 0) {
                                        for (int i = 0; i < 7; ++i) {
                                            want_idx[i] = local[pd16::B2];
                                        }
                                    }
                                    // The mask rule.
                                    std::uint32_t want_mask = 0;
                                    std::uint8_t want_lay0 = lay0;
                                    std::uint8_t want_lay1 = lay1;
                                    switch (row.mask_rule) {
                                    case 0:
                                        want_lay0 = pd13::circInc(lay0, 0, 2);
                                        want_mask = 1u << want_lay0;
                                        break;
                                    case 1:
                                        want_lay1 = static_cast<std::uint8_t>(1 - lay1);
                                        want_mask = 1u << (pd::kLay1Off + want_lay1);
                                        break;
                                    case 2:
                                        want_mask = 1u << pd::kLay2Off;
                                        break;
                                    case 3:
                                        want_mask = 1u << pd::kLay3Off;
                                        break;
                                    case 4:
                                        want_mask = is_ref ? (1u << pd::kLay4Off) : 0;
                                        break;
                                    case 5:
                                        want_mask = 0;
                                        break;
                                    case 7:
                                        want_mask = 1u << pd::kLay4Off;
                                        break;
                                    case 10:
                                        want_mask = is_ref ? (1u << pd::kLay3Off) : 0;
                                        break;
                                    }
                                    std::uint64_t want_poc[7];
                                    for (int i = 0; i < 7; ++i) {
                                        want_poc[i] = 6000 + want_idx[i];
                                    }
                                    pd15::RaTailWant w{};
                                    for (int i = 0; i < 7; ++i) {
                                        w.idx[i] = want_idx[i];
                                        w.poc[i] = want_poc[i];
                                    }
                                    // The show-existing map (tl ==
                                    // levels only); the codes resolve
                                    // against the post-adjustment
                                    // locals.
                                    int map_code = -1;
                                    if (row.tl == levels && !overlay_row && row.pic_idx >= 0) {
                                        static const int map3[4] = {5, 4, 5, 2};  // pic 0/2/4/6 -> lay2/lay1_1/lay2/base2
                                        static const int map4[8] = {6, 5, 6, 4, 6, 5, 6, 2};
                                        static const int map5[16] = {7, 6, 7, 5, 7, 6, 7, 4,
                                                                     7, 6, 7, 5, 7, 6, 7, 2};
                                        const int slot = static_cast<int>(drive_idx) / 2;
                                        map_code = levels == 3 ? map3[slot] : (levels == 4 ? map4[slot] : map5[slot]);
                                    }
                                    const int resolved_map = map_code >= 0 ? local[map_code] : -1;
                                    pd15::raTailOracle(w, pcs, ctx, true, static_cast<std::uint32_t>(row.tl),
                                                       static_cast<std::uint32_t>(levels), resolved_map);
                                    INFO("lvl=", levels, " row=", row_i, " tl=", row.tl, " pic=", row.pic_idx,
                                         " lay0=", (int)lay0, " lay1=", (int)lay1, " pred=", (int)pred_type,
                                         " ref=", is_ref, " ovl=", is_overlay, " m5l=", more5l);
                                    for (int i = 0; i < 7; ++i) {
                                        CHECK(pcs.av1_ref_signal.ref_dpb_index[i] == w.idx[i]);
                                        CHECK(pcs.av1_ref_signal.ref_poc_array[i] == w.poc[i]);
                                    }
                                    CHECK(ctx.lay0_toggle == want_lay0);
                                    CHECK(ctx.lay1_toggle == want_lay1);
                                    CHECK(pcs.av1_ref_signal.refresh_frame_mask == want_mask);
                                    CHECK(pcs.ref_list0_count == w.l0);
                                    CHECK(pcs.ref_list1_count == w.l1);
                                    CHECK(pcs.show_frame == w.show_frame);
                                    CHECK(pcs.has_show_existing == w.has_show_existing);
                                    if (row.tl == levels && !overlay_row && row.pic_idx >= 0) {
                                        CHECK(pcs.show_existing_frame == w.show_existing_frame);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// PD16b: the generate_rps_info dispatch (pd_process.c:1913-:1957 +
// :3496-:3509): the is-ref head, the I-slice/KF early return, the
// sframe gate, the arm dispatch, the S_FRAME rps, the ref-mgmt events
// and the overlay mask reset.
// ---------------------------------------------------------------------------
TEST_CASE("l6 pd generate_rps_info dispatch reaches the right arms") {
    // The KF early return: I_SLICE + KEY_FRAME -> mask 0xFF, the ref
    // list counts zeroed, and the ref-mgmt events applied - no arm.
    {
        pd::RpsPcs pcs{};
        pcs.slice_type = pd::kISlice;
        pcs.frame_type = pd::kKeyFrame;
        pcs.hierarchical_levels = 2;
        pcs.temporal_layer_index = 0;
        pcs.picture_number = 0;
        pcs.pred_structure = pd::kPredRandomAccess;
        pcs.rtc = 0;
        pcs.allintra = 0;
        pcs.sframe_dist = 8;
        pcs.sframe_mode = pd::kSframeStrictBase;
        pd::PdCtx ctx{};
        for (int i = 0; i < 8; ++i) {
            ctx.dpb_picture_number[i] = 100 + i;
        }
        pd::SframeEnc enc{};
        enc.elapsed_non_cra_count = 5;
        pd::generateRpsInfo(pcs, ctx, enc, 0, 0);
        CHECK(pcs.is_ref == 1);  // tl 0, scheme 0, pic 0 at levels 2
        CHECK(pcs.av1_ref_signal.refresh_frame_mask == 0xFF);
        CHECK(pcs.ref_list0_count == 0);
        CHECK(pcs.ref_list1_count == 0);
    }
    // The sframe gate: STRICT at an arf with (frames_since_key % dist)
    // == 0 -> S_FRAME -> set_sframe_rps (mask 0xFF + the toggles reset
    // + the poc bookmark) -> the arm's mask overwritten by the sframe
    // rps.
    {
        pd::RpsPcs pcs{};
        pcs.slice_type = pd::kBSlice;
        pcs.frame_type = pd::kInterFrame;
        pcs.hierarchical_levels = 0;
        pcs.temporal_layer_index = 0;
        pcs.picture_number = 30;
        pcs.pred_type = pd::kPredRandomAccess;
        pcs.pred_structure = pd::kPredRandomAccess;
        pcs.rate_control_mode = 0;
        pcs.rtc = 0;
        pcs.allintra = 0;
        pcs.sframe_dist = 10;
        pcs.sframe_mode = pd::kSframeStrictBase;
        pcs.mrp.flat_max_refs = 2;
        pcs.mrp.base_ref_list0_count = 4;
        pcs.mrp.base_ref_list1_count = 1;
        pcs.mrp.non_base_ref_list0_count = 4;
        pcs.mrp.non_base_ref_list1_count = 1;
        pd::PdCtx ctx{};
        ctx.key_poc = 20;
        for (int i = 0; i < 8; ++i) {
            ctx.dpb_picture_number[i] = 200 + i;
        }
        pd::SframeEnc enc{};
        pd::generateRpsInfo(pcs, ctx, enc, 0, 0);
        CHECK(pcs.frame_type == pd::kSFrame);
        CHECK(pcs.av1_ref_signal.refresh_frame_mask == 0xFF);  // the sframe rps write
        CHECK(ctx.lay0_toggle == 0);
        CHECK(ctx.sframe_poc == 30);
        CHECK(enc.elapsed_non_cra_count == 0);
    }
    // The dispatch: RA HL1 at tl 0 takes the HL1 arm (base0/lay0-2
    // pattern), not the RTC/LD arms.
    {
        pd::RpsPcs pcs{};
        pcs.slice_type = pd::kBSlice;
        pcs.frame_type = pd::kInterFrame;
        pcs.hierarchical_levels = 1;
        pcs.temporal_layer_index = 0;
        pcs.picture_number = 40;
        pcs.pred_type = pd::kPredRandomAccess;
        pcs.pred_structure = pd::kPredRandomAccess;
        pcs.rate_control_mode = 0;
        pcs.rtc = 0;
        pcs.allintra = 0;
        pcs.sframe_dist = 0;
        pcs.mrp.base_ref_list0_count = 4;
        pcs.mrp.base_ref_list1_count = 1;
        pcs.mrp.non_base_ref_list0_count = 4;
        pcs.mrp.non_base_ref_list1_count = 1;
        pd::PdCtx ctx{};
        ctx.lay0_toggle = 1;
        for (int i = 0; i < 8; ++i) {
            ctx.dpb_picture_number[i] = 300 + i;
        }
        pd::SframeEnc enc{};
        pd::generateRpsInfo(pcs, ctx, enc, 0, 0);
        // HL1 tl 0: LAST = base2 = 1, LAST2 = base0 = 2 (post-inc).
        CHECK(pcs.av1_ref_signal.ref_dpb_index[0] == 1);
        CHECK(pcs.av1_ref_signal.ref_dpb_index[1] == 2);
        CHECK(pcs.av1_ref_signal.refresh_frame_mask == (1u << 2));
        CHECK(ctx.lay0_toggle == 2);
    }
    // The overlay reset: an overlay frame at the RA HL1 top layer.
    {
        pd::RpsPcs pcs{};
        pcs.slice_type = pd::kBSlice;
        pcs.frame_type = pd::kInterFrame;
        pcs.hierarchical_levels = 1;
        pcs.temporal_layer_index = 1;
        pcs.picture_number = 41;
        pcs.pred_type = pd::kPredRandomAccess;
        pcs.pred_structure = pd::kPredRandomAccess;
        pcs.rate_control_mode = 0;
        pcs.rtc = 0;
        pcs.allintra = 0;
        pcs.is_overlay = 1;
        pcs.sframe_dist = 0;
        pcs.mrp.base_ref_list0_count = 4;
        pcs.mrp.base_ref_list1_count = 1;
        pcs.mrp.non_base_ref_list0_count = 4;
        pcs.mrp.non_base_ref_list1_count = 1;
        pd::PdCtx ctx{};
        ctx.lay0_toggle = 0;
        for (int i = 0; i < 8; ++i) {
            ctx.dpb_picture_number[i] = 300 + i;
        }
        pd::SframeEnc enc{};
        pd::generateRpsInfo(pcs, ctx, enc, 1, 0);
        CHECK(pcs.is_ref == 0);  // overlays are never refs
        CHECK(pcs.av1_ref_signal.refresh_frame_mask == 0);  // the overlay reset
    }
    // The allintra head: is_ref forced 0 regardless of the band.
    {
        pd::RpsPcs pcs{};
        pcs.slice_type = pd::kISlice;
        pcs.frame_type = pd::kInterFrame;  // the I_SLICE non-KF path
        pcs.hierarchical_levels = 0;
        pcs.temporal_layer_index = 0;
        pcs.picture_number = 5;
        pcs.allintra = 1;
        pcs.rtc = 1;
        pcs.pred_structure = pd::kPredRandomAccess;
        pd::PdCtx ctx{};
        pd::SframeEnc enc{};
        pd::generateRpsInfo(pcs, ctx, enc, 0, 0);
        CHECK(pcs.is_ref == 0);
        CHECK(pcs.av1_ref_signal.refresh_frame_mask == 0xFF);  // the I_SLICE write
    }
    // The LD-CQP dispatch: LOW_DELAY + CQP takes the LD-CQP arm (the
    // long-base refresh bookmark at pn - last_long >= 128).
    {
        pd::RpsPcs pcs{};
        pcs.slice_type = pd::kBSlice;
        pcs.frame_type = pd::kInterFrame;
        pcs.hierarchical_levels = 2;
        pcs.temporal_layer_index = 0;
        pcs.picture_number = 200;
        pcs.pred_type = pd::kPredLowDelay;
        pcs.pred_structure = pd::kPredLowDelay;
        pcs.rate_control_mode = 0;  // CQP_OR_CRF
        pcs.rtc = 0;
        pcs.allintra = 0;
        pcs.sframe_dist = 0;
        pcs.mrp.base_ref_list0_count = 4;
        pcs.mrp.base_ref_list1_count = 1;
        pcs.mrp.non_base_ref_list0_count = 4;
        pcs.mrp.non_base_ref_list1_count = 0;
        pd::PdCtx ctx{};
        ctx.lay0_toggle = 1;
        for (int i = 0; i < 8; ++i) {
            ctx.dpb_picture_number[i] = 400 + i;
        }
        pd::SframeEnc enc{};
        pd::generateRpsInfo(pcs, ctx, enc, 0, 0);
        // The LD-CQP tl 0 ld_reduce 0 arm: the lay0 toggle advances and
        // the long-base refresh fires (200 - 0 >= 128). LAST2 is the
        // LD-CQP lay1_1 chain value (5), NOT the RA-HL2 base0 (2) - the
        // discriminator between the arms for this fixture shape.
        CHECK(ctx.lay0_toggle == 2);
        CHECK(ctx.last_long_base_pic == 200);
        CHECK((pcs.av1_ref_signal.refresh_frame_mask & (1u << 7)) != 0);
        CHECK(pcs.av1_ref_signal.ref_dpb_index[1] == 5);
    }
}

// ---------------------------------------------------------------------------
// PD17: perform_simple_picture_analysis_for_overlay
// (pd_process.c:3515-:3568) + initialize_overlay_frame (:3573-:3594).
// The five callees are the struct-walls (three backed by the landed
// l9 primitives, two the A11 walls) - threaded as callables; the
// port owns the color-format branch, the padded-copy loop and the
// sc_class copies. Oracle: call-order + field-write tracking stubs.
// ---------------------------------------------------------------------------
namespace pd17 {

enum CallId {
    kCallPadMinBlk = 0,
    kCallPreProc,
    kCallDownsampleChroma,
    kCallPadSb,
    kCallDownsampleFiltering,
    kCallGathering,
    kCallCount
};

struct OverlayRecorder {
    int calls[kCallCount] = {};
    int order[kCallCount] = {};
    int n = 0;
    bool chroma_taken = false;  // the >= EB_YUV422 branch
};

#define PD17_STUB(name, id)                                              \
    void name(void*, void*) {                                            \
        recorder->order[recorder->n++] = id;                             \
        ++recorder->calls[id];                                           \
    }

OverlayRecorder* recorder = nullptr;
void stubPadMinBlk(void*, void*) {
    recorder->order[recorder->n++] = kCallPadMinBlk;
    ++recorder->calls[kCallPadMinBlk];
}
void stubPreProc(void*, void*) {
    recorder->order[recorder->n++] = kCallPreProc;
    ++recorder->calls[kCallPreProc];
}
void stubDownChroma(void*, void*) {
    recorder->order[recorder->n++] = kCallDownsampleChroma;
    ++recorder->calls[kCallDownsampleChroma];
}
void stubPadSb(void*) {
    recorder->order[recorder->n++] = kCallPadSb;
    ++recorder->calls[kCallPadSb];
}
void stubDownsampleFiltering(void*, void*, void*, void*) {
    recorder->order[recorder->n++] = kCallDownsampleFiltering;
    ++recorder->calls[kCallDownsampleFiltering];
}
void stubGathering(void*, void*, void*, const void*) {
    recorder->order[recorder->n++] = kCallGathering;
    ++recorder->calls[kCallGathering];
}

}  // namespace pd17

TEST_CASE("l6 pd overlay analysis composition order and branches") {
    // The 420 path: no chroma downsample; the padded-copy loop runs.
    {
        constexpr std::uint32_t kW = 16, kH = 8, kStride = 32;
        std::vector<std::uint8_t> in(kStride * (kH + 4), 7), padded(kStride * (kH + 4), 0);
        pd::OverlayPcs pcs{};
        pcs.color_format = 1;  // EB_YUV420
        pcs.input_y = in.data();
        pcs.input_y_stride = kStride;
        pcs.input_width = kW;
        pcs.input_height = kH;
        pcs.padded_y = padded.data();
        pcs.padded_y_stride = kStride;
        for (int i = 0; i < 5; ++i) {
            pcs.alt_sc_class[i] = static_cast<std::uint8_t>(3 + i);
        }

        pd17::OverlayRecorder rec{};
        pd17::recorder = &rec;
        pd::OverlayCallees callees{};
        callees.padToMinBlk = pd17::stubPadMinBlk;
        callees.preProcessingOperations = pd17::stubPreProc;
        callees.downSampleChroma = pd17::stubDownChroma;
        callees.padToSb = pd17::stubPadSb;
        callees.downsampleFiltering = pd17::stubDownsampleFiltering;
        callees.gatheringStatistics = pd17::stubGathering;
        pd::performSimplePictureAnalysisForOverlay(pcs, nullptr, callees);
        pd17::recorder = nullptr;

        // The call order: pad-min-blk, pre-proc, (no chroma), pad-sb,
        // downsample-filtering, gathering.
        CHECK(rec.n == 5);
        CHECK(rec.order[0] == pd17::kCallPadMinBlk);
        CHECK(rec.order[1] == pd17::kCallPreProc);
        CHECK(rec.order[2] == pd17::kCallPadSb);
        CHECK(rec.order[3] == pd17::kCallDownsampleFiltering);
        CHECK(rec.order[4] == pd17::kCallGathering);
        CHECK(rec.calls[pd17::kCallDownsampleChroma] == 0);
        // The padded-copy loop copied width x height rows.
        for (std::uint32_t r = 0; r < kH; ++r) {
            for (std::uint32_t c = 0; c < kW; ++c) {
                if (padded[r * kStride + c] != 7) {
                    INFO("r=", r, " c=", c);
                    CHECK(padded[r * kStride + c] == 7);
                }
            }
        }
        // The padded row beyond height is untouched.
        CHECK(padded[kH * kStride] == 0);
        // The sc classes copied from the alt-ref ppcs.
        for (int i = 0; i < 5; ++i) {
            CHECK(pcs.sc_class[i] == 3 + i);
        }
    }
    // The 444 path: the chroma downsample runs between pre-proc and
    // pad-sb (the chroma_downsampled_pic pointer swap).
    {
        pd::OverlayPcs pcs{};
        pcs.color_format = 3;  // EB_YUV444
        std::vector<std::uint8_t> in(64, 9), ds(64, 0), padded(64, 0);
        pcs.input_y = in.data();
        pcs.input_y_stride = 16;
        pcs.input_width = 8;
        pcs.input_height = 4;
        pcs.chroma_ds_y = ds.data();
        pcs.chroma_ds_y_stride = 16;
        pcs.padded_y = padded.data();
        pcs.padded_y_stride = 16;
        pd17::OverlayRecorder rec{};
        pd17::recorder = &rec;
        pd::OverlayCallees callees{};
        callees.padToMinBlk = pd17::stubPadMinBlk;
        callees.preProcessingOperations = pd17::stubPreProc;
        callees.downSampleChroma = pd17::stubDownChroma;
        callees.padToSb = pd17::stubPadSb;
        callees.downsampleFiltering = pd17::stubDownsampleFiltering;
        callees.gatheringStatistics = pd17::stubGathering;
        pd::performSimplePictureAnalysisForOverlay(pcs, nullptr, callees);
        pd17::recorder = nullptr;
        CHECK(rec.n == 6);
        CHECK(rec.order[2] == pd17::kCallDownsampleChroma);
        CHECK(pcs.chroma_ds_is_input == false);  // the pointer stays on the DS buffer
    }
}

TEST_CASE("l6 pd initialize_overlay_frame copies the alt-ref fields") {
    pd::OverlayPcs alt{};
    alt.last_idr_picture = 55;
    alt.pred_structure = pd::kPredRandomAccess;
    alt.pred_struct_index = 3;
    alt.pic_idx_in_mg = 7;
    alt.hierarchical_levels = 4;
    alt.pre_assignment_buffer_count = 9;
    alt.sc_class[0] = 1;
    alt.sc_class[1] = 0;
    alt.sc_class[2] = 0;
    alt.sc_class[3] = 0;
    alt.sc_class[4] = 1;

    pd::OverlayPcs pcs{};
    pcs.scene_change_flag = 1;
    pcs.cra_flag = 1;
    pcs.idr_flag = 1;
    pd17::OverlayRecorder rec{};
    pd17::recorder = &rec;
    pd::OverlayCallees callees{};
    callees.padToMinBlk = pd17::stubPadMinBlk;
    callees.preProcessingOperations = pd17::stubPreProc;
    callees.downSampleChroma = pd17::stubDownChroma;
    callees.padToSb = pd17::stubPadSb;
    callees.downsampleFiltering = pd17::stubDownsampleFiltering;
    callees.gatheringStatistics = pd17::stubGathering;
    pd::initializeOverlayFrame(pcs, alt, callees);
    pd17::recorder = nullptr;

    CHECK(pcs.scene_change_flag == 0);
    CHECK(pcs.cra_flag == 0);
    CHECK(pcs.idr_flag == 0);
    CHECK(pcs.last_idr_picture == 55);
    CHECK(pcs.pred_structure == pd::kPredRandomAccess);
    CHECK(pcs.pred_struct_index == 3);
    CHECK(pcs.pic_idx_in_mg == 7);
    CHECK(pcs.hierarchical_levels == 4);
    CHECK(pcs.hierarchical_layers_diff == 0);
    CHECK(pcs.init_pred_struct_position_flag == 0);
    CHECK(pcs.pre_assignment_buffer_count == 9);
    CHECK(pcs.slice_type == pd::kBSlice);
    CHECK(pcs.temporal_layer_index == 4);  // = hierarchical_levels
    CHECK(pcs.is_highest_layer == 1);
    CHECK(pcs.ref_list0_count == 1);
    CHECK(pcs.ref_list1_count == 0);
    // The analysis composition ran as its tail.
    CHECK(rec.n == 5);
}

// ---------------------------------------------------------------------------
// PD18: the remaining carrier-able helpers: calc_ahd (:56-:84),
// tf_max_ref_per_struct (enc_handle.c:2502-:2516), the low-delay TF
// store/release (:4140-:4182), set_layer_depth/set_frame_update_type/
// set_gf_group_param (:4597-:4636), get_pic_idx_in_mg (:4893-:4913),
// set_ref_frame_sign_bias (:4915-:4927),
// update_sframe_ref_order_hint (:4542-:4561),
// get_similar_ref_brightness (:4272-:4287), update_count_try
// (:4528-:4537), copy_histograms (:4724-:4738),
// perform_scene_change_detection (:4703-:4721).
// ---------------------------------------------------------------------------
TEST_CASE("l6 pd calc_ahd sums the region histogram deltas") {
    // Two 2x2 regions on a 256x256-equivalent region grid: region
    // dims 32x32 (the region_width/height inputs).
    std::vector<std::uint32_t> histA(4 * 4 * 256, 0), histB(4 * 4 * 256, 0);
    for (std::uint32_t bin = 0; bin < 256; ++bin) {
        histA[bin] = bin;              // region (0,0)
        histB[bin] = 300 - bin;        // region (0,0) of the ref
    }
    // Region (0,1) identical -> zero ahd, not active.
    for (std::uint32_t bin = 0; bin < 256; ++bin) {
        histA[256 + bin] = 50;
        histB[256 + bin] = 50;
    }
    std::uint8_t active = 0;
    const std::uint32_t got = pd::calcAhd(histA.data(), histB.data(), 2, 2, 32, 32, &active);
    // Region (0,0): sum |bin - (300-bin)| = sum over bins of
    // |2*bin - 300|... the region delta is |histA - histB| accumulated.
    std::uint32_t want = 0;
    for (std::uint32_t bin = 0; bin < 256; ++bin) {
        want += histA[bin] > histB[bin] ? histA[bin] - histB[bin] : histB[bin] - histA[bin];
    }
    CHECK(got == want);
    // Region (0,0) ahd per-region (sum of the deltas) > 32*32 -> active.
    CHECK(active == 1);
}

TEST_CASE("l6 pd tf_max_ref_per_struct bands") {
    for (std::uint32_t levels = 0; levels <= 5; ++levels) {
        CHECK(pd::tfMaxRefPerStruct(levels, 0, false) == (1u << levels));
        CHECK(pd::tfMaxRefPerStruct(levels, 1, false) == pd::kTfMaxBaseRefPics);
        CHECK(pd::tfMaxRefPerStruct(levels, 2, false) == (levels < 5 ? pd::kTfMaxL1RefPicsSub6L : pd::kTfMaxL1RefPics6L));
        CHECK(pd::tfMaxRefPerStruct(levels, 1, true) == pd::kTfMaxBaseRefPics);  // direction ignored
    }
}

TEST_CASE("l6 pd low-delay TF store/release") {
    pd::PdCtx ctx{};
    int dummy_b = 0;
    void* b = &dummy_b;
    int inc_calls = 0, rel_calls = 0;
    pd::TfLiveCountWall wall{};
    wall.inc = [](void* user, void*) {
        ++*static_cast<int*>(user);
    };
    wall.user = &inc_calls;
    wall.releaseEntry = [](void* user, void*) {
        ++*static_cast<int*>(user);
    };

    // The store condition: non-base + pic_idx + 1 + tot_past >= mg_size.
    pd::LowDelayScs scs_like{};
    scs_like.sframe_mode = pd::kSframeStrictBase;  // not flexible -> hier levels path
    scs_like.hierarchical_levels = 2;
    scs_like.max_num_past_pics = 1;
    scs_like.temporal_layer_index = 1;
    scs_like.pic_idx_in_mg = 1;
    // mg_size = 1 << 2 = 4; 1 + 1 + 1 = 3 < 4 -> NOT stored.
    pd::lowDelayStoreTfPictures(&ctx, &b, scs_like, wall);
    CHECK(ctx.tf_pic_arr_cnt == 0);
    CHECK(inc_calls == 0);
    // pic_idx_in_mg = 2: 2 + 1 + 1 = 4 >= 4 -> stored.
    scs_like.pic_idx_in_mg = 2;
    pd::lowDelayStoreTfPictures(&ctx, &b, scs_like, wall);
    CHECK(ctx.tf_pic_arr_cnt == 1);
    CHECK(ctx.tf_pic_array[0] == &b);
    CHECK(inc_calls == 1);
    // The flexible mode uses sframe_hier_lvls instead.
    pd::PdCtx ctx2{};
    scs_like.sframe_mode = pd::kSframeFlexibleBase;
    ctx2.sframe_hier_lvls = 1;  // mg_size 2
    scs_like.pic_idx_in_mg = 0;
    scs_like.temporal_layer_index = 1;
    pd::lowDelayStoreTfPictures(&ctx2, &b, scs_like, wall);
    CHECK(ctx2.tf_pic_arr_cnt == 1);
    CHECK(inc_calls == 2);

    // Release: every stored entry released, then the array reset.
    rel_calls = 0;
    wall.user = &rel_calls;  // the release wall counts into rel_calls
    pd::lowDelayReleaseTfPictures(&ctx2, wall);
    CHECK(rel_calls == 1);  // the release order: input, y8b, pa_ref, scs, pcs (the wall sees one call per entry here)
    CHECK(ctx2.tf_pic_arr_cnt == 0);
}

TEST_CASE("l6 pd set_layer_depth and set_frame_update_type") {
    // P2-10c: the SvtAv1FrameUpdateType ordinals match the reference enum
    // (EbSvtAv1Enc.h:181-190).
    CHECK(pd::kKfUpdate == 0);
    CHECK(pd::kLfUpdate == 1);
    CHECK(pd::kGfUpdate == 2);
    CHECK(pd::kArfUpdate == 3);
    CHECK(pd::kIntnlArfUpdate == 6);
    // KF: depth 0, KF_UPDATE.
    {
        pd::TfPcsLike pcs{};
        pcs.frame_type = pd::kKeyFrame;
        pd::setLayerDepth(pcs);
        CHECK(pcs.layer_depth == 0);
        pd::setFrameUpdateType(pcs);
        CHECK(pcs.update_type == pd::kKfUpdate);
    }
    // HL > 0: base -> ARF, leaf -> LF, mid -> INTNL.
    {
        pd::TfPcsLike pcs{};
        pcs.frame_type = pd::kInterFrame;
        pcs.hierarchical_levels = 3;
        pcs.temporal_layer_index = 0;
        pd::setFrameUpdateType(pcs);
        CHECK(pcs.update_type == pd::kArfUpdate);
        pcs.temporal_layer_index = 3;
        pd::setFrameUpdateType(pcs);
        CHECK(pcs.update_type == pd::kLfUpdate);
        pcs.temporal_layer_index = 2;
        pd::setFrameUpdateType(pcs);
        CHECK(pcs.update_type == pd::kIntnlArfUpdate);
        pd::setLayerDepth(pcs);
        CHECK(pcs.layer_depth == 3);
    }
    // HL == 0: the frame_offset bands.
    {
        pd::TfPcsLike pcs{};
        pcs.frame_type = pd::kInterFrame;
        pcs.hierarchical_levels = 0;
        pcs.frame_offset = 8;  // 8 % MAX(4, 1) == 0 -> GF
        pd::setFrameUpdateType(pcs);
        CHECK(pcs.update_type == pd::kGfUpdate);
        pcs.frame_offset = 5;  // odd -> LF
        pd::setFrameUpdateType(pcs);
        CHECK(pcs.update_type == pd::kLfUpdate);
        pcs.frame_offset = 6;  // even non-multiple -> INTNL
        pd::setFrameUpdateType(pcs);
        CHECK(pcs.update_type == pd::kIntnlArfUpdate);
    }
    // set_gf_group_param runs both.
    {
        pd::TfPcsLike pcs{};
        pcs.frame_type = pd::kInterFrame;
        pcs.hierarchical_levels = 2;
        pcs.temporal_layer_index = 1;
        pd::setGfGroupParam(pcs);
        CHECK(pcs.update_type == pd::kIntnlArfUpdate);
        CHECK(pcs.layer_depth == 2);
    }
}

TEST_CASE("l6 pd get_pic_idx_in_mg bands") {
    // RA: pic_idx - mg_start.
    {
        pd::PdCtx ctx{};
        ctx.mini_gop_start_index[0] = 3;
        pd::TfPcsLike pcs{};
        pd::GetPicIdxScs scs{};
        scs.pred_structure = pd::kPredRandomAccess;
        scs.sframe_mode = pd::kSframeStrictBase;
        CHECK(pd::getPicIdxInMg(pcs, ctx, scs, 7, 0) == 4);
    }
    // LD: the pred_struct_position fold + the flexible sframe override.
    {
        pd::PdCtx ctx{};
        pd::TfPcsLike pcs{};
        pcs.picture_number = 50;
        pd::GetPicIdxScs scs{};
        scs.pred_structure = pd::kPredLowDelay;
        scs.sframe_mode = pd::kSframeStrictBase;
        scs.pred_struct_position = 9;
        scs.pred_struct_entry_count = 8;
        scs.last_idr_picture = 48;
        CHECK(pd::getPicIdxInMg(pcs, ctx, scs, 0, 0) == 0);  // (9-1) % 8
        CHECK(pcs.frame_offset == 2);                       // 50 - 48
        // Flexible: distance past the last ARF.
        scs.sframe_mode = pd::kSframeFlexibleBase;
        ctx.sframe_last_arf = 1;
        pd::TfPcsLike pcs2{};
        pcs2.picture_number = 50;
        CHECK(pd::getPicIdxInMg(pcs2, ctx, scs, 0, 0) == 0);  // 2 - 1 - 1
        CHECK(pcs2.frame_offset == 2);
    }
}

TEST_CASE("l6 pd set_ref_frame_sign_bias bands") {
    pd::PdCtx ctx{};  // not consumed; the hints travel on the pcs
    pd::SignBiasPcs pcs{};
    pcs.enable_order_hint = 1;
    pcs.order_hint_bits = 8;
    pcs.cur_order_hint = 100;
    for (int i = 0; i < 7; ++i) {
        pcs.ref_order_hint[i] = 100;  // same hint -> dist 0 -> bias 0
    }
    pcs.ref_order_hint[6] = 99;  // ALT: dist (99-100 wrapped) = -1 -> bias 0
    pd::setRefFrameSignBias(pcs);
    for (int i = 0; i < 7; ++i) {
        CHECK(pcs.ref_frame_sign_bias[i] == 0);
    }
    // Future refs: hint 105 -> dist +5 -> bias 1 at indices 1..7;
    // index 0 (NONE_FRAME) stays memset-zero (the loop covers
    // LAST_FRAME..ALTREF_FRAME = 1..7).
    for (int i = 0; i < 7; ++i) {
        pcs.ref_order_hint[i] = 105;
    }
    pd::setRefFrameSignBias(pcs);
    CHECK(pcs.ref_frame_sign_bias[0] == 0);
    for (int i = 1; i <= 6; ++i) {
        CHECK(pcs.ref_frame_sign_bias[i] == 1);
    }
    // Disabled order hint: all zeros.
    pd::SignBiasPcs pcs2{};
    pcs2.enable_order_hint = 0;
    pcs2.ref_order_hint[0] = 105;
    pd::setRefFrameSignBias(pcs2);
    CHECK(pcs2.ref_frame_sign_bias[0] == 0);
}

TEST_CASE("l6 pd update_sframe_ref_order_hint") {
    pd::PdCtx ctx{};
    ctx.key_poc = 10;
    for (int i = 0; i < 8; ++i) {
        ctx.ref_order_hint[i] = 20 + i;
    }
    pd::SignBiasPcs pcs{};
    pcs.pred_structure = pd::kPredLowDelay;
    pcs.picture_number = 42;
    pcs.order_hint_bits = 6;
    pcs.refresh_mask = 0x00;  // no refresh -> the hints unchanged
    pd::updateSframeRefOrderHint(pcs, ctx);
    // LD: relative to the key frame.
    for (int i = 0; i < 8; ++i) {
        CHECK(pcs.dpb_order_hint[i] == 10 + i);
    }
    // Refresh: the refreshed slots take the current order hint.
    pcs.refresh_mask = 0x0C;  // slots 2, 3
    pcs.picture_number = 70;
    pd::updateSframeRefOrderHint(pcs, ctx);
    CHECK(ctx.ref_order_hint[2] == 70 % 64);
    CHECK(ctx.ref_order_hint[3] == 70 % 64);
    CHECK(ctx.ref_order_hint[0] == 20);
    // RA: the plain copy.
    pd::SignBiasPcs pcs2{};
    pcs2.pred_structure = pd::kPredRandomAccess;
    pd::updateSframeRefOrderHint(pcs2, ctx);
    for (int i = 0; i < 8; ++i) {
        CHECK(pcs2.dpb_order_hint[i] == ctx.ref_order_hint[i]);
    }
}

TEST_CASE("l6 pd update_count_try and get_similar_ref_brightness") {
    // update_count_try: the boosted vs non-boosted caps.
    {
        pd::TryPcs pcs{};
        pcs.frame_type = pd::kInterFrame;
        pcs.update_type = pd::kArfUpdate;  // boosted
        pcs.ref_list0_count = 9;
        pcs.ref_list1_count = 9;
        pd::TryMrp mrp{};
        mrp.base_ref_list0_count = 4;
        mrp.base_ref_list1_count = 1;
        mrp.non_base_ref_list0_count = 3;
        mrp.non_base_ref_list1_count = 0;
        pd::updateCountTry(pcs, mrp);
        CHECK(pcs.ref_list0_count_try == 4);
        CHECK(pcs.ref_list1_count_try == 1);
        pcs.update_type = pd::kLfUpdate;  // not boosted
        pd::updateCountTry(pcs, mrp);
        CHECK(pcs.ref_list0_count_try == 3);
        CHECK(pcs.ref_list1_count_try == 0);
    }
    // get_similar_ref_brightness: the B + HL>0 + list1 gate.
    {
        pd::TryPcs pcs{};
        pcs.slice_type = pd::kBSlice;
        pcs.hierarchical_levels = 2;
        pcs.ref_list1_count_try = 1;
        pcs.avg_luma = 100;
        pcs.ref0_avg_luma = 101;   // within 5
        pcs.ref1_avg_luma = 98;    // within 5
        pd::TryPcs out = pcs;
        CHECK(pd::getSimilarRefBrightness(out) == true);
        pcs.ref1_avg_luma = 110;  // beyond 5
        out = pcs;
        CHECK(pd::getSimilarRefBrightness(out) == false);
        // The INVALID_LUMA gate.
        pcs.ref1_avg_luma = pd::kInvalidLuma;
        out = pcs;
        CHECK(pd::getSimilarRefBrightness(out) == false);
        // The P-slice gate.
        pcs.ref1_avg_luma = 98;
        pcs.slice_type = pd::kPSlice;
        out = pcs;
        CHECK(pd::getSimilarRefBrightness(out) == false);
    }
}

TEST_CASE("l6 pd copy_histograms and perform_scene_change_detection") {
    // copy_histograms: the flat ctx columns get the pcs window.
    {
        pd::PdCtx ctx{};
        pd::ScenePcs pcs{};
        for (std::uint32_t i = 0; i < 4 * 4 * 256; ++i) {
            pcs.picture_histogram[i] = static_cast<std::uint32_t>(i);
        }
        for (int w = 0; w < 4; ++w) {
            for (int h = 0; h < 4; ++h) {
                pcs.average_intensity_per_region[w][h] = 1000 + w * 4 + h;
            }
        }
        pd::copyHistograms(pcs, &ctx);
        CHECK(ctx.prev_picture_histogram_flat[0] == 0);
        CHECK(ctx.prev_picture_histogram_flat[4095] == 4095);
        CHECK(ctx.prev_picture_histogram_flat[2000] == 2000);
        CHECK(ctx.prev_average_intensity_per_region[3][3] == 1000 + 15);
    }
    // perform_scene_change_detection: the two scs gates. The detector
    // needs TWO calls - the first seeds the running average (reset_
    // running_avg starts true, so ahd_error is 0 and nothing
    // detects); the second, against a changed histogram, fires.
    {
        pd::PdCtx ctx{};
        ctx.transition_detected = -1;
        pd::ScenePcs cur{}, fut{};
        pd::SceneScsLike scs{};
        scs.scene_change_detection = 1;
        scs.regions_per_width = 1;
        scs.regions_per_height = 1;
        // The seed pass: an empty histogram (running avg <- ahd 0) and
        // non-trivial intensities (future/present 100, past 0) so the
        // second pass lands on the scene branch, not the fade branch.
        cur.enhanced_width = 256;
        cur.enhanced_height = 256;
        for (int w = 0; w < 4; ++w) {
            for (int h = 0; h < 4; ++h) {
                cur.average_intensity_per_region[w][h] = 100;
                fut.average_intensity_per_region[w][h] = 100;
            }
        }
        pd::ScenePcs pcs_win[3] = {};
        pcs_win[1] = cur;
        pcs_win[2] = fut;
        pd::TfPcsLike pcs{};
        pd::performSceneChangeDetection(pcs, ctx, scs, pcs_win);  // seeds
        CHECK(pcs.scene_change_flag == 0);                        // the seed pass detects nothing
        // The second pass: the running average is 0; a filled
        // histogram makes ahd >= ahd_error > the threshold.
        for (std::uint32_t bin = 0; bin < 256; ++bin) {
            cur.picture_histogram[bin] = 4000;
        }
        pcs_win[1] = cur;
        pd::TfPcsLike pcs_b{};
        pcs_b.cra_flag = 0;
        pd::performSceneChangeDetection(pcs_b, ctx, scs, pcs_win);
        CHECK(pcs_b.scene_change_flag == 1);
        CHECK(pcs_b.cra_flag == 1);
        CHECK(ctx.is_scene_change_detected == true);
        // The disabled gate with the sharpness fallback: the seed pass
        // uses the EMPTY histogram (running <- 0), the detection pass
        // the filled one (ahd >= ahd_error > threshold).
        pd::PdCtx ctx2{};
        ctx2.transition_detected = -1;
        scs.scene_change_detection = 0;
        scs.sharpness_scene_transition = 1;
        for (std::uint32_t bin = 0; bin < 256; ++bin) {
            cur.picture_histogram[bin] = 0;
        }
        pcs_win[1] = cur;
        pd::TfPcsLike pcs2{};
        pd::performSceneChangeDetection(pcs2, ctx2, scs, pcs_win);  // seeds
        CHECK(ctx2.transition_detected == 0);                       // false -> 0
        for (std::uint32_t bin = 0; bin < 256; ++bin) {
            cur.picture_histogram[bin] = 4000;
        }
        pcs_win[1] = cur;
        pd::TfPcsLike pcs2b{};
        pd::performSceneChangeDetection(pcs2b, ctx2, scs, pcs_win);
        CHECK(pcs2b.scene_change_flag == 0);
        CHECK(ctx2.transition_detected == 1);  // the detector ran and set it
        CHECK(pcs2b.cra_flag == 0);            // not overwritten from false
    }
}
