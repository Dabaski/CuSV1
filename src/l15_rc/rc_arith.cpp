#include "rc_arith.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "rc_tables.h"

namespace l15_rc {

// ASSIGN_MINQ_TABLE (rc_tables.h:36-39): with CONFIG_ENABLE_HIGH_BIT_DEPTH=0
// the bit-depth argument is consumed and the 8-bit table is selected.
const std::int32_t* minqTable(const char* baseName, int bitDepth) {
    (void)bitDepth;
    std::string name(baseName);
    name += "_8";
    std::int32_t len = 0;
    return findTable(name.c_str(), len);
}

// get_active_quality (rc_vbr_cbr.c:31-45): verbatim.
int getActiveQuality(int q, int boost, int low, int high, const std::int32_t* lowMotionMinq,
                     const std::int32_t* highMotionMinq) {
    if (boost > high) {
        return lowMotionMinq[q];
    }
    if (boost < low) {
        return highMotionMinq[q];
    }
    const int gap = high - low;
    const int offset = high - boost;
    const int qdiff = highMotionMinq[q] - lowMotionMinq[q];
    const int adjustment = (offset * qdiff + (gap >> 1)) / gap;
    return lowMotionMinq[q] + adjustment;
}

// get_kf_active_quality_tpl (rc_vbr_cbr.c:47-54): verbatim.
int getKfActiveQualityTpl(const RcControl& rc, int q, int bitDepth) {
    const std::int32_t* lowMotionMinq = minqTable("kf_low_motion_minq_cqp", bitDepth);
    const std::int32_t* highMotionMinq = minqTable("kf_high_motion_minq", bitDepth);
    return getActiveQuality(q, rc.kfBoost, kBoostKfLow, kBoostKfHigh, lowMotionMinq, highMotionMinq);
}

// get_gf_active_quality_tpl_la (rc_vbr_cbr.c:56-63): verbatim.
int getGfActiveQualityTplLa(const RcControl& rc, int q, int bitDepth) {
    const std::int32_t* lowMotionMinq = minqTable("arfgf_low_motion_minq", bitDepth);
    const std::int32_t* highMotionMinq = minqTable("arfgf_high_motion_minq", bitDepth);
    return getActiveQuality(
        q, rc.gfuBoost, kBoostGfLowTplLa, kBoostGfHighTplLa, lowMotionMinq, highMotionMinq);
}

// get_gf_high_motion_quality (rc_vbr_cbr.c:65-69): verbatim.
int getGfHighMotionQuality(int q, int bitDepth) {
    const std::int32_t* highMotionMinq = minqTable("arfgf_high_motion_minq", bitDepth);
    return highMotionMinq[q];
}

// av1_calc_pframe_target_size_one_pass_cbr (rc_vbr_cbr.c:71-95): verbatim.
int calcPframeTargetSizeOnePassCbr(const RcControl& rc, const RcConfig& rcCfg) {
    const std::int64_t diff = rc.optimalBufferLevel - rc.bufferLevel;
    const std::int64_t onePctBits = 1 + rc.optimalBufferLevel / 100;
    const int minFrameTarget = std::max(rc.avgFrameBandwidth >> 4, kFrameOverheadBits);
    int target = rc.avgFrameBandwidth;

    if (diff > 0) {
        const int pctLow = static_cast<int>(std::min(diff / onePctBits, static_cast<std::int64_t>(rcCfg.underShootPct)));
        target -= (target * pctLow) / 200;
    } else if (diff < 0) {
        const int pctHigh = static_cast<int>(std::min(-diff / onePctBits, static_cast<std::int64_t>(rcCfg.overShootPct)));
        target += (target * pctHigh) / 200;
    }
    if (rcCfg.maxInterBitratePct) {
        const int maxRate = rc.avgFrameBandwidth * rcCfg.maxInterBitratePct / 100;
        target = std::min(target, maxRate);
    }
    return std::max(minFrameTarget, target);
}

// svt_aom_reset_update_frame_target (rc_vbr_cbr.c:97-104): verbatim.
void resetUpdateFrameTarget(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs) {
    rc.bufferLevel = rc.optimalBufferLevel;
    rc.bitsOffTarget = rc.optimalBufferLevel;
    ppcs.thisFrameTarget = calcPframeTargetSizeOnePassCbr(rc, rcCfg);
}

// av1_rc_clamp_iframe_target_size (rc_vbr_cbr.c:518-531): verbatim.
int rcClampIframeTargetSize(const RcControl& rc, const RcConfig& rcCfg, int target) {
    if (rcCfg.maxIntraBitratePct) {
        const int maxRate = rc.avgFrameBandwidth * rcCfg.maxIntraBitratePct / 100;
        target = std::min(target, maxRate);
    }
    if (target > rc.maxFrameBandwidth) {
        target = rc.maxFrameBandwidth;
    }
    return target;
}

// av1_calc_iframe_target_size_one_pass_cbr (rc_vbr_cbr.c:534-551): verbatim.
int calcIframeTargetSizeOnePassCbr(const RcControl& rc, const RcConfig& rcCfg, const PcsCarrier& pcs,
                                   double frameRate) {
    int target;
    if (pcs.pictureNumber == 0) {
        target = (rc.startingBufferLevel / 2) > INT_MAX ? INT_MAX : static_cast<int>(rc.startingBufferLevel / 2);
    } else {
        int kfBoost = 32;
        kfBoost = std::max(kfBoost, static_cast<int>(2 * frameRate - 16));
        if (rc.framesSinceKey < frameRate / 2) {
            kfBoost = static_cast<int>(kfBoost * rc.framesSinceKey / (frameRate / 2));
        }
        target = ((16 + kfBoost) * rc.avgFrameBandwidth) >> 4;
    }
    return rcClampIframeTargetSize(rc, rcCfg, target);
}

// set_rc_buffer_sizes (rc_vbr_cbr.c:591-603): verbatim.
void setRcBufferSizes(RcControl& rc, const RcConfig& rcCfg, std::int64_t bandwidth) {
    const std::int64_t starting = rcCfg.startingBufferLevelMs;
    const std::int64_t optimal = rcCfg.optimalBufferLevelMs;
    const std::int64_t maximum = rcCfg.maximumBufferSizeMs;

    rc.startingBufferLevel = starting * bandwidth / 1000;
    rc.optimalBufferLevel = (optimal == 0) ? bandwidth / 8 : optimal * bandwidth / 1000;
    rc.maximumBufferSize = (maximum == 0) ? bandwidth / 8 : maximum * bandwidth / 1000;
}

// update_buffer_level (rc_vbr_cbr.c:1475-1490): verbatim.
void updateBufferLevel(RcControl& rc, const PcsCarrier& ppcs, int encodedFrameSize) {
    if (!ppcs.showableFrame) {
        rc.bitsOffTarget -= encodedFrameSize;
    } else {
        rc.bitsOffTarget += rc.avgFrameBandwidth - encodedFrameSize;
    }
    rc.bitsOffTarget = std::min(rc.bitsOffTarget, rc.maximumBufferSize);
    rc.bufferLevel = rc.bitsOffTarget;
}

// ---- RC2c Wave A: the D-series dependency helpers ----

namespace {

// CLIP3 (the reference macro): value < min ? min : (value > max ? max : value).
template <typename T>
T clip3(T v, T lo, T hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// rc_aq.c:67-68, :70-74.
constexpr int kVarBoostMaxQstepRatioBoost = 8;
constexpr int kVarBoostMaxDeltaqRange = 80;  // VAR_BOOST_MAX_DELTAQ_RANGE

}  // namespace

// P4-10: the reference 10/12-bit qtx tables (inv_transforms.c:3375-3464,
// the CONFIG_ENABLE_HIGH_BIT_DEPTH=1 surface absent from the pinned
// HBD=0 build; copied verbatim from transform_hbd.cpp:1225-1300 / the
// reference arrays). diff-verified entry-for-entry by
// src/l15_rc/tests/test_p4_10_qtx.cpp against expected_p4hbd.txt.
static const int16_t dc_qlookup_10_QTX[256] = {
    4,    9,    10,   13,   15,   17,   20,   22,   25,   28,   31,   34,   37,   40,   43,   47,   50,   53,   57,
    60,   64,   68,   71,   75,   78,   82,   86,   90,   93,   97,   101,  105,  109,  113,  116,  120,  124,  128,
    132,  136,  140,  143,  147,  151,  155,  159,  163,  166,  170,  174,  178,  182,  185,  189,  193,  197,  200,
    204,  208,  212,  215,  219,  223,  226,  230,  233,  237,  241,  244,  248,  251,  255,  259,  262,  266,  269,
    273,  276,  280,  283,  287,  290,  293,  297,  300,  304,  307,  310,  314,  317,  321,  324,  327,  331,  334,
    337,  343,  350,  356,  362,  369,  375,  381,  387,  394,  400,  406,  412,  418,  424,  430,  436,  442,  448,
    454,  460,  466,  472,  478,  484,  490,  499,  507,  516,  525,  533,  542,  550,  559,  567,  576,  584,  592,
    601,  609,  617,  625,  634,  644,  655,  666,  676,  687,  698,  708,  718,  729,  739,  749,  759,  770,  782,
    795,  807,  819,  831,  844,  856,  868,  880,  891,  906,  920,  933,  947,  961,  975,  988,  1001, 1015, 1030,
    1045, 1061, 1076, 1090, 1105, 1120, 1137, 1153, 1170, 1186, 1202, 1218, 1236, 1253, 1271, 1288, 1306, 1323, 1342,
    1361, 1379, 1398, 1416, 1436, 1456, 1476, 1496, 1516, 1537, 1559, 1580, 1601, 1624, 1647, 1670, 1692, 1717, 1741,
    1766, 1791, 1817, 1844, 1871, 1900, 1929, 1958, 1990, 2021, 2054, 2088, 2123, 2159, 2197, 2236, 2276, 2319, 2363,
    2410, 2458, 2508, 2561, 2616, 2675, 2737, 2802, 2871, 2944, 3020, 3102, 3188, 3280, 3375, 3478, 3586, 3702, 3823,
    3953, 4089, 4236, 4394, 4559, 4737, 4929, 5130, 5347,
};

// inv_transforms.c:3446-3463, CONFIG=1 surface
static const int16_t dc_qlookup_12_QTX[256] = {
    4,     12,    18,    25,    33,    41,    50,    60,    70,    80,    91,    103,   115,   127,   140,   153,
    166,   180,   194,   208,   222,   237,   251,   266,   281,   296,   312,   327,   343,   358,   374,   390,
    405,   421,   437,   453,   469,   484,   500,   516,   532,   548,   564,   580,   596,   611,   627,   643,
    659,   674,   690,   706,   721,   737,   752,   768,   783,   798,   814,   829,   844,   859,   874,   889,
    904,   919,   934,   949,   964,   978,   993,   1008,  1022,  1037,  1051,  1065,  1080,  1094,  1108,  1122,
    1136,  1151,  1165,  1179,  1192,  1206,  1220,  1234,  1248,  1261,  1275,  1288,  1302,  1315,  1329,  1342,
    1368,  1393,  1419,  1444,  1469,  1494,  1519,  1544,  1569,  1594,  1618,  1643,  1668,  1692,  1717,  1741,
    1765,  1789,  1814,  1838,  1862,  1885,  1909,  1933,  1957,  1992,  2027,  2061,  2096,  2130,  2165,  2199,
    2233,  2267,  2300,  2334,  2367,  2400,  2434,  2467,  2499,  2532,  2575,  2618,  2661,  2704,  2746,  2788,
    2830,  2872,  2913,  2954,  2995,  3036,  3076,  3127,  3177,  3226,  3275,  3324,  3373,  3421,  3469,  3517,
    3565,  3621,  3677,  3733,  3788,  3843,  3897,  3951,  4005,  4058,  4119,  4181,  4241,  4301,  4361,  4420,
    4479,  4546,  4612,  4677,  4742,  4807,  4871,  4942,  5013,  5083,  5153,  5222,  5291,  5367,  5442,  5517,
    5591,  5665,  5745,  5825,  5905,  5984,  6063,  6149,  6234,  6319,  6404,  6495,  6587,  6678,  6769,  6867,
    6966,  7064,  7163,  7269,  7376,  7483,  7599,  7715,  7832,  7958,  8085,  8214,  8352,  8492,  8635,  8788,
    8945,  9104,  9275,  9450,  9639,  9832,  10031, 10245, 10465, 10702, 10946, 11210, 11482, 11776, 12081, 12409,
    12750, 13118, 13501, 13913, 14343, 14807, 15290, 15812, 16356, 16943, 17575, 18237, 18949, 19718, 20521, 21387,
};

// inv_transforms.c:3375-3390, CONFIG=1 surface
static const int16_t ac_qlookup_10_QTX[256] = {
    4,    9,    11,   13,   16,   18,   21,   24,   27,   30,   33,   37,   40,   44,   48,   51,   55,   59,   63,
    67,   71,   75,   79,   83,   88,   92,   96,   100,  105,  109,  114,  118,  122,  127,  131,  136,  140,  145,
    149,  154,  158,  163,  168,  172,  177,  181,  186,  190,  195,  199,  204,  208,  213,  217,  222,  226,  231,
    235,  240,  244,  249,  253,  258,  262,  267,  271,  275,  280,  284,  289,  293,  297,  302,  306,  311,  315,
    319,  324,  328,  332,  337,  341,  345,  349,  354,  358,  362,  367,  371,  375,  379,  384,  388,  392,  396,
    401,  409,  417,  425,  433,  441,  449,  458,  466,  474,  482,  490,  498,  506,  514,  523,  531,  539,  547,
    555,  563,  571,  579,  588,  596,  604,  616,  628,  640,  652,  664,  676,  688,  700,  713,  725,  737,  749,
    761,  773,  785,  797,  809,  825,  841,  857,  873,  889,  905,  922,  938,  954,  970,  986,  1002, 1018, 1038,
    1058, 1078, 1098, 1118, 1138, 1158, 1178, 1198, 1218, 1242, 1266, 1290, 1314, 1338, 1362, 1386, 1411, 1435, 1463,
    1491, 1519, 1547, 1575, 1603, 1631, 1663, 1695, 1727, 1759, 1791, 1823, 1859, 1895, 1931, 1967, 2003, 2039, 2079,
    2119, 2159, 2199, 2239, 2283, 2327, 2371, 2415, 2459, 2507, 2555, 2603, 2651, 2703, 2755, 2807, 2859, 2915, 2971,
    3027, 3083, 3143, 3203, 3263, 3327, 3391, 3455, 3523, 3591, 3659, 3731, 3803, 3876, 3952, 4028, 4104, 4184, 4264,
    4348, 4432, 4516, 4604, 4692, 4784, 4876, 4972, 5068, 5168, 5268, 5372, 5476, 5584, 5692, 5804, 5916, 6032, 6148,
    6268, 6388, 6512, 6640, 6768, 6900, 7036, 7172, 7312,
};

// inv_transforms.c:3392-3409, CONFIG=1 surface
static const int16_t ac_qlookup_12_QTX[256] = {
    4,     13,    19,    27,    35,    44,    54,    64,    75,    87,    99,    112,   126,   139,   154,   168,
    183,   199,   214,   230,   247,   263,   280,   297,   314,   331,   349,   366,   384,   402,   420,   438,
    456,   475,   493,   511,   530,   548,   567,   586,   604,   623,   642,   660,   679,   698,   716,   735,
    753,   772,   791,   809,   828,   846,   865,   884,   902,   920,   939,   957,   976,   994,   1012,  1030,
    1049,  1067,  1085,  1103,  1121,  1139,  1157,  1175,  1193,  1211,  1229,  1246,  1264,  1282,  1299,  1317,
    1335,  1352,  1370,  1387,  1405,  1422,  1440,  1457,  1474,  1491,  1509,  1526,  1543,  1560,  1577,  1595,
    1627,  1660,  1693,  1725,  1758,  1791,  1824,  1856,  1889,  1922,  1954,  1987,  2020,  2052,  2085,  2118,
    2150,  2183,  2216,  2248,  2281,  2313,  2346,  2378,  2411,  2459,  2508,  2556,  2605,  2653,  2701,  2750,
    2798,  2847,  2895,  2943,  2992,  3040,  3088,  3137,  3185,  3234,  3298,  3362,  3426,  3491,  3555,  3619,
    3684,  3748,  3812,  3876,  3941,  4005,  4069,  4149,  4230,  4310,  4390,  4470,  4550,  4631,  4711,  4791,
    4871,  4967,  5064,  5160,  5256,  5352,  5448,  5544,  5641,  5737,  5849,  5961,  6073,  6185,  6297,  6410,
    6522,  6650,  6778,  6906,  7034,  7162,  7290,  7435,  7579,  7723,  7867,  8011,  8155,  8315,  8475,  8635,
    8795,  8956,  9132,  9308,  9484,  9660,  9836,  10028, 10220, 10412, 10604, 10812, 11020, 11228, 11437, 11661,
    11885, 12109, 12333, 12573, 12813, 13053, 13309, 13565, 13821, 14093, 14365, 14637, 14925, 15213, 15502, 15806,
    16110, 16414, 16734, 17054, 17390, 17726, 18062, 18414, 18766, 19134, 19502, 19886, 20270, 20670, 21070, 21486,
    21902, 22334, 22766, 23214, 23662, 24126, 24590, 25070, 25551, 26047, 26559, 27071, 27599, 28143, 28687, 29247,
};

// svt_aom_dc_quant_qtx (inv_transforms.c:3467-3482): verbatim; P4-10 adds
// the CONFIG_ENABLE_HIGH_BIT_DEPTH=1 10/12-bit arms (tables above); the
// default stays -1 (assert removed under NDEBUG).
std::int16_t dcQuantQtx(int qindex, int delta, int bitDepth) {
    const int qClamped = clip3(qindex + delta, 0, kMaxQ);
    switch (bitDepth) {
    case kEbEightBit:
        return kDcQLookupQtx[qClamped];
    case kEbTenBit:
        return dc_qlookup_10_QTX[qClamped];
    case kEbTwelveBit:
        return dc_qlookup_12_QTX[qClamped];
    default:
        return -1;
    }
}

// svt_aom_ac_quant_qtx (inv_transforms.c:3484-3499): verbatim.
std::int16_t acQuantQtx(int qindex, int delta, int bitDepth) {
    const int qClamped = clip3(qindex + delta, 0, kMaxQ);
    switch (bitDepth) {
    case kEbEightBit:
        return kAcQLookupQtx[qClamped];
    case kEbTenBit:
        return ac_qlookup_10_QTX[qClamped];
    case kEbTwelveBit:
        return ac_qlookup_12_QTX[qClamped];
    default:
        return -1;
    }
}

// svt_av1_convert_qindex_to_q (rc_process.c:185-198): verbatim.
double convertQindexToQ(int qindex, int bitDepth) {
    switch (bitDepth) {
    case kEbEightBit:
        return acQuantQtx(qindex, 0, bitDepth) / 4.0;
    case kEbTenBit:
        return acQuantQtx(qindex, 0, bitDepth) / 16.0;
    case kEbTwelveBit:
        return acQuantQtx(qindex, 0, bitDepth) / 64.0;
    default:
        return -1.0;
    }
}

// svt_av1_compute_qdelta (rc_process.c:200-222): verbatim; the loop bound
// is i < MAXQ so an unsatisfiable target leaves the index at its last
// assignment 254 (measured semantics, pinned by the tests).
int computeQdelta(double qstart, double qtarget, int bitDepth) {
    int startIndex = kMaxQ;
    int targetIndex = kMaxQ;
    int i;
    for (i = kMinQ; i < kMaxQ; ++i) {
        startIndex = i;
        if (convertQindexToQ(i, bitDepth) >= qstart) {
            break;
        }
    }
    for (i = kMinQ; i < kMaxQ; ++i) {
        targetIndex = i;
        if (convertQindexToQ(i, bitDepth) >= qtarget) {
            break;
        }
    }
    return targetIndex - startIndex;
}

// svt_av1_rc_bits_per_mb (rc_process.c:254-267): verbatim.
int rcBitsPerMb(int frameType, int qindex, double correctionFactor, int bitDepth, int isScreenContent) {
    const double q = convertQindexToQ(qindex, bitDepth);
    int enumerator;
    if (isScreenContent) {
        enumerator = (frameType == kKeyFrame) ? 1000000 : 750000;
    } else {
        enumerator = (frameType == kKeyFrame) ? 1400000 : 1000000;
    }
    return (int)(enumerator * correctionFactor / q);
}

// find_qindex_by_rate (rc_process.c:269-287): static in the reference,
// exported for testability.
int findQindexByRate(int desiredBitsPerMb, int bitDepth, int frameType, int isScreenContent, int bestQindex,
                     int worstQindex) {
    int low = bestQindex;
    int high = worstQindex;
    while (low < high) {
        const int mid = (low + high) >> 1;
        const int midBitsPerMb = rcBitsPerMb(frameType, mid, 1.0, bitDepth, isScreenContent);
        if (midBitsPerMb > desiredBitsPerMb) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return low;
}

// svt_av1_compute_qdelta_by_rate (rc_process.c:289-300): verbatim; the
// RATE_CONTROL* consumes best/worst_quality only - threaded as the pair.
int computeQdeltaByRate(int bestQuality, int worstQuality, int frameType, int qindex, double rateTargetRatio,
                        int bitDepth, int isScreenContent) {
    const int baseBitsPerMb = rcBitsPerMb(frameType, qindex, 1.0, bitDepth, isScreenContent);
    const int targetBitsPerMb = (int)(rateTargetRatio * baseBitsPerMb);
    const int targetIndex =
        findQindexByRate(targetBitsPerMb, bitDepth, frameType, isScreenContent, bestQuality, worstQuality);
    return targetIndex - qindex;
}

// svt_av1_rate_factor_deltas (rc_process.c:302-309) and
// svt_av1_rate_factor_levels (:311-319) live in rc_tables.cpp as
// kRateFactorDeltas / kRateFactorLevelsMap.

// svt_av1_get_q_index_from_qstep_ratio (rc_process.c:321-341): verbatim.
int getQIndexFromQstepRatio(int leafQindex, double qstepRatio, int bitDepth) {
    const double leafQstep = dcQuantQtx(leafQindex, 0, bitDepth);
    const double targetQstep = leafQstep * qstepRatio;
    int qindex;
    if (qstepRatio < 1.0) {
        for (qindex = leafQindex; qindex > kMinQ; --qindex) {
            const double qstep = dcQuantQtx(qindex, 0, bitDepth);
            if (qstep <= targetQstep) {
                break;
            }
        }
    } else {
        for (qindex = leafQindex; qindex <= kMaxQ; ++qindex) {
            const double qstep = dcQuantQtx(qindex, 0, bitDepth);
            if (qstep >= targetQstep) {
                break;
            }
        }
    }
    return qindex;
}

// svt_av1_get_cqp_kf_boost_from_r0 (rc_process.c:229-243): verbatim; the
// R0_MIN_DIVISOR floor is part of the reference (:227).
int getCqpKfBoostFromR0(double r0, int framesToKey, int inputResolution) {
    double factor;
    r0 = std::max(r0, 1e-6);
    if (framesToKey == -1) {
        factor = (10.0 + 4.0) / 2;
    } else {
        factor = std::sqrt((double)framesToKey);
        factor = std::min(factor, 10.0);
        factor = std::max(factor, 4.0);
    }
    return inputResolution <= kInputSize720pRange
        ? (int)std::rint(3 * (75.0 + 17.0 * factor) / r0)
        : (int)std::rint(4 * (75.0 + 17.0 * factor) / r0);
}

// svt_av1_get_gfu_boost_from_r0_lap (rc_process.c:245-252): verbatim.
int getGfuBoostFromR0Lap(double minFactor, double maxFactor, double r0, int framesToKey) {
    r0 = std::max(r0, 1e-6);
    double factor = std::sqrt((double)framesToKey);
    factor = std::min(factor, maxFactor);
    factor = std::max(factor, minFactor);
    factor = 200.0 + 10.0 * factor;
    return (int)std::rint(factor / r0);
}

// svt_av1_calculate_boost_bits (rc_process.c:641-667): verbatim.
int calculateBoostBits(int frameCount, int boost, std::int64_t totalGroupBits) {
    int allocationChunks;
    if (!boost || (totalGroupBits <= 0)) {
        return 0;
    }
    if (frameCount <= 0) {
        return (int)std::min(totalGroupBits, (std::int64_t)INT_MAX);
    }
    allocationChunks = (frameCount * 100) + boost;
    if (boost > 1023) {
        const int divisor = boost >> 10;
        boost /= divisor;
        allocationChunks /= divisor;
    }
    return std::max((int)(((std::int64_t)boost * totalGroupBits) / allocationChunks), 0);
}

// ---- A9R: rc_process.c rd-multiplier family ----

// def_inter_rd_multiplier (rc_process.c:346-348): verbatim.
double defInterRdMultiplier(int qindex) {
    return 3.2 + 0.0015 * qindex;
}

// def_arf_rd_multiplier (rc_process.c:353-355): verbatim.
double defArfRdMultiplier(int qindex) {
    return 3.25 + 0.0015 * qindex;
}

// def_kf_rd_multiplier (rc_process.c:360-362): verbatim.
double defKfRdMultiplier(int qindex) {
    return 3.3 + 0.0015 * qindex;
}

// svt_aom_compute_rd_mult_based_on_qindex (rc_process.c:364-392): verbatim.
// The 10/12-bit table cases of the dc_quant callee are the
// CONFIG_ENABLE_HIGH_BIT_DEPTH=0 park (dcQuantQtx -> -1), so the rdmult is
// 3 there and the ROUND_POWER_OF_TWO shift drives it to 0 -> the "> 0"
// test fails -> 1. The default branch returns -1 (assert removed under
// NDEBUG).
int computeRdMultBasedOnQindex(int bitDepth, int updateType, int qindex) {
    const int q = dcQuantQtx(qindex, 0, bitDepth);
    std::int64_t rdmult;

    // Scale rdmult based on frame type
    if (updateType == kSvtAv1KfUpdate) {
        rdmult = (std::int64_t)(defKfRdMultiplier(q) * q * q);
    } else if (updateType == kSvtAv1GfUpdate || updateType == kSvtAv1ArfUpdate) {
        rdmult = (std::int64_t)(defArfRdMultiplier(q) * q * q);
    } else {
        rdmult = (std::int64_t)(defInterRdMultiplier(q) * q * q);
    }

    switch (bitDepth) {
    case kEbEightBit:
        break;
    case kEbTenBit:
        rdmult = roundPowerOfTwo(rdmult, 4);
        break;
    case kEbTwelveBit:
        rdmult = roundPowerOfTwo(rdmult, 8);
        break;
    default:
        return -1;
    }

    return rdmult > 0 ? (int)std::min(rdmult, (std::int64_t)INT_MAX) : 1;
}

// rd_frame_type_factor (rc_process.c:394-395): verbatim.
const int kRdFrameTypeFactor[2][7] = {{150, 180, 150, 150, 180, 180, 150},
                                      {128, 144, 128, 128, 144, 144, 128}};

// update_lambda (rc_process.c:398-441): verbatim; the pcs walls thread (the
// declaration comment names the consumed carriers).
std::uint32_t updateLambda(const PcsCarrier& pcs, std::uint8_t qIndex, std::uint8_t meQIndex, int bitDepth,
                           std::int64_t rdmult, bool rtc, bool statsBasedSbLambdaModulation) {
    const int frameType = pcs.frameType;
    const int temporalLayerIndex = pcs.temporalLayerIndex;
    const int maxTemporalLayer = pcs.hierarchicalLevels;

    // Update rdmult based on the frame's position in the miniGOP
    const int gfUpdateType = frameType == kKeyFrame ? kSvtAv1KfUpdate
        : temporalLayerIndex == 0                   ? kSvtAv1ArfUpdate
        : temporalLayerIndex < maxTemporalLayer     ? kSvtAv1IntnlArfUpdate
                                                    : kSvtAv1LfUpdate;
    rdmult = (rdmult * kRdFrameTypeFactor[bitDepth != kEbEightBit ? 1 : 0][gfUpdateType]) >> 7;
    if (rtc && frameType == kKeyFrame) {
        rdmult = (rdmult * kRtcKfLambdaBoost) >> 7;
    }
    if (statsBasedSbLambdaModulation) {
        int factor = 128;
        if (rtc) {
            const int qdiff = meQIndex - pcs.baseQIdx;
            if (qdiff < 0) {
                factor = (qdiff <= -4) ? 100 : 115;
            }
        } else if (pcs.deltaQPresent || pcs.r0DeltaQpMd) {
            const int qdiff = qIndex - pcs.baseQIdx;
            if (qdiff < 0) {
                factor = (qdiff <= -8) ? 90 : 115;
            } else if (qdiff > 0) {
                factor = (qdiff <= 8) ? 135 : 150;
            }
        } else {
            const int qdiff = meQIndex - pcs.baseQIdx;
            if (qdiff < 0) {
                factor = (qdiff <= -4) ? 100 : 115;
            } else if (qdiff > 0) {
                factor = (qdiff <= 4) ? 135 : 150;
            }
        }

        rdmult = (rdmult * factor) >> 7;
    }
    return (std::uint32_t)rdmult;
}

// svt_aom_compute_rd_mult (rc_process.c:446-451): verbatim.
std::uint32_t computeRdMult(const PcsCarrier& pcs, std::uint8_t qIndex, std::uint8_t meQIndex, int bitDepth,
                            bool rtc, bool statsBasedSbLambdaModulation) {
    // Always use q_index for the derivation of the initial rdmult (i.e. don't use me_q_index)
    const std::int64_t rdmult = computeRdMultBasedOnQindex(bitDepth, pcs.updateType, qIndex);
    return updateLambda(pcs, qIndex, meQIndex, bitDepth, rdmult, rtc, statsBasedSbLambdaModulation);
}

// svt_aom_compute_fast_lambda (rc_process.c:453-464): verbatim under
// CONFIG_ENABLE_HIGH_BIT_DEPTH=1. 8-bit uses the 8-bit SAD table; 10-bit and
// 12-bit both use the 10-bit SAD table (the reference's
// bit_depth == EB_EIGHT_BIT ? 8-bit : 10-bit selector).
std::uint32_t computeFastLambda(const PcsCarrier& pcs, std::uint8_t qIndex, std::uint8_t meQIndex, int bitDepth,
                                bool rtc, bool statsBasedSbLambdaModulation) {
    // Always use q_index for the derivation of the initial rdmult (i.e. don't use me_q_index)
    const std::int64_t rdmult = bitDepth == kEbEightBit ? kLambdaModeDecision8BitSad[qIndex]
                                                        : kLambdaModeDecision10BitSad[qIndex];
    return updateLambda(pcs, qIndex, meQIndex, bitDepth, rdmult, rtc, statsBasedSbLambdaModulation);
}

// svt_aom_lambda_assign (rc_process.c:466-496): verbatim under
// CONFIG_ENABLE_HIGH_BIT_DEPTH=1. 8-bit computes rd_mult and reads the 8-bit
// SAD table; 10-bit computes rd_mult and reads the 10-bit SAD table, and the
// multiply_lambda flag doubles the rd-mult unit x16 (full) and x4 (fast)
// before the scale shift; 12-bit computes rd_mult and reads the 12-bit SAD
// table with no multiply_lambda scaling.
void lambdaAssign(const PcsCarrier& pcs, std::uint32_t& fastLambda, std::uint32_t& fullLambda, int bitDepth,
                  std::uint8_t qpIndex, bool multiplyLambda, std::uint64_t lambdaScaleFactor, bool rtc,
                  bool statsBasedSbLambdaModulation) {
    if (bitDepth == kEbEightBit) {
        fullLambda = computeRdMult(pcs, qpIndex, qpIndex, bitDepth, rtc, statsBasedSbLambdaModulation);
        fastLambda = kLambdaModeDecision8BitSad[qpIndex];
    } else if (bitDepth == kEbTenBit) {
        fullLambda = computeRdMult(pcs, qpIndex, qpIndex, bitDepth, rtc, statsBasedSbLambdaModulation);
        fastLambda = kLambdaModeDecision10BitSad[qpIndex];
        if (multiplyLambda) {
            fullLambda *= 16;
            fastLambda *= 4;
        }
    } else if (bitDepth == kEbTwelveBit) {
        fullLambda = computeRdMult(pcs, qpIndex, qpIndex, bitDepth, rtc, statsBasedSbLambdaModulation);
        fastLambda = kLambdaModeDecision12BitSad[qpIndex];
    } else {
        // assert(0) in the reference - removed under NDEBUG (pre-existing
        // unmatched-bit-depth behaviour).
    }

    // NM: To be done: tune lambda based on the picture type and layer.
    fullLambda = (std::uint32_t)((fullLambda * lambdaScaleFactor) >> 7);
    fastLambda = (std::uint32_t)((fastLambda * lambdaScaleFactor) >> 7);
}

// ---- A9R: initial_rc_process.c ----

// svt_aom_get_tpl_group_level (initial_rc_process.c:190-202): verbatim.
std::uint8_t getTplGroupLevel(std::uint8_t tpl, std::int8_t encMode) {
    std::uint8_t tplGroupLevel;
    if (!tpl) {
        tplGroupLevel = 0;
    } else if (encMode <= kEncM5) {
        tplGroupLevel = 1;
    } else if (encMode <= kEncM8) {
        tplGroupLevel = 3;
    } else {
        tplGroupLevel = 4;
    }
    return tplGroupLevel;
}

// get_tpl_params_level (initial_rc_process.c:307-317): verbatim.
std::uint8_t getTplParamsLevel(std::int8_t encMode) {
    std::uint8_t tplParamsLevel;
    if (encMode <= kEncM2) {
        tplParamsLevel = 1;
    } else if (encMode <= kEncM7) {
        tplParamsLevel = 4;
    } else {
        tplParamsLevel = 5;
    }
    return tplParamsLevel;
}

// set_1pvbr_param (initial_rc_process.c:638-666): verbatim (the mutex
// block/release is the named park; the declaration comment names the
// threaded walls).
void set1pVbrParam(P1vbrCarrier& pcs) {
    pcs.statStruct = pcs.entry.statStruct;
    if (pcs.sliceType != kIslice) {
        std::uint64_t avgMeDist = 0;
        std::uint64_t avgVarianceMeDist = 0;
        for (int b64Idx = 0; b64Idx < pcs.b64TotalCount; ++b64Idx) {
            avgMeDist += pcs.rcMeDistortion[b64Idx];
            avgVarianceMeDist += pcs.me8x8CostVariance[b64Idx];
        }
        avgMeDist /= pcs.b64TotalCount;
        avgVarianceMeDist /= pcs.b64TotalCount;

        double weight = 1;
        if (avgVarianceMeDist > kHigh8x8DistVarTh) {
            weight = 1.5;
        }

        if (pcs.inputResolution <= kInputSize480pRange) {
            weight = 1.5 * weight;
        }
        pcs.statStruct.poc = pcs.pictureNumber;
        pcs.entry.statStruct.totalNumBits = std::max<std::uint64_t>(kMinAvgMeDist, avgMeDist);
        pcs.entry.codedError = (double)avgMeDist * pcs.b64TotalCount * weight / kVbrCodedErrorFactor;
        pcs.entry.statStruct.poc = pcs.pictureNumber;
    }
}

// ---- A9R: pass2_strategy.c (the two-pass stats arithmetic) ----

// calculate_modified_err (pass2_strategy.c:23-31): verbatim.
double calculateModifiedErr(bool hasTotalStats, std::uint64_t thisFrameTotalNumBits) {
    if (!hasTotalStats) {
        return 0;
    }
    return (double)thisFrameTotalNumBits;
}

// subtract_stats (pass2_strategy.c:47-53): verbatim.
void subtractStats(FirstpassStatsCarrier& section, const FirstpassStatsCarrier& frame) {
    section.frame -= frame.frame;
    section.codedError -= frame.codedError;
    section.count -= frame.count;
    section.duration -= frame.duration;
}

// fclamp (definitions.h): the double clamp macro.
static double fclamp(double x, double low, double hi) {
    return x < low ? low : (x > hi ? hi : x);
}

// q_pow_term (pass2_strategy.c:60): verbatim.
const double kQpowTerm[(kQindexRange >> 5) + 1] = {0.65, 0.70, 0.75, 0.80, 0.85, 0.90, 0.95, 0.95, 0.95};

// ERR_DIVISOR (pass2_strategy.c:61).
const double kErrDivisor = 96.0;

// calc_correction_factor (pass2_strategy.c:63-70): verbatim (the assert
// gate is the named NDEBUG park).
double calcCorrectionFactor(double errPerMb, int q) {
    const double errorTerm = errPerMb / kErrDivisor;
    const int index = q >> 5;
    // Adjustment to power term based on qindex
    const double powerTerm =
        kQpowTerm[index] + (((kQpowTerm[index + 1] - kQpowTerm[index]) * (q % 32)) / 32.0);
    return fclamp(std::pow(errorTerm, powerTerm), 0.05, 5.0);
}

// qbpm_enumerator (pass2_strategy.c:72-74): verbatim.
int qbpmEnumerator(int rateErrTol) {
    return 1250000 + ((300000 * std::min(75, std::max(rateErrTol - 25, 0))) / 75);
}

// find_qindex_by_rate_with_correction (pass2_strategy.c:78-99): verbatim
// (the assert gate is the named NDEBUG park).
int findQindexByRateWithCorrection(int desiredBitsPerMb, int bitDepth, double errorPerMb,
                                   double groupWeightFactor, int rateErrTol, int bestQindex,
                                   int worstQindex) {
    int low = bestQindex;
    int high = worstQindex;

    while (low < high) {
        const int mid = (low + high) >> 1;
        const double midFactor = calcCorrectionFactor(errorPerMb, mid);
        const double q = convertQindexToQ(mid, bitDepth);
        const int enumerator = qbpmEnumerator(rateErrTol);
        const int midBitsPerMb = (int)((enumerator * midFactor * groupWeightFactor) / q);

        if (midBitsPerMb > desiredBitsPerMb) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return low;
}

// ---- A9R: pass2_strategy.c (the GF-stats walk) ----

namespace {

// input_stats (pass2_strategy.c:37-45): verbatim; the EOF convention is
// the reference's (-1 / 1).
int inputStats(TwoPassCarrier& p, FirstpassStatsCarrier& fps) {
    if (p.statsInPos >= p.statsInCount) {
        return EOF;
    }

    fps = p.statsIn[p.statsInPos];
    ++p.statsInPos;
    return 1;
}

}  // namespace

// accumulate_this_frame_stats (pass2_strategy.c:168-171): verbatim.
void accumulateThisFrameStats(const FirstpassStatsCarrier& stats, double modFrameErr,
                              GfGroupStatsCarrier& gfStats) {
    gfStats.gfGroupErr += modFrameErr;
    gfStats.gfGroupRawError += stats.codedError;
}

// set_baseline_gf_interval (pass2_strategy.c:314-324): verbatim.
void setBaselineGfInterval(const PcsCarrier& pcs, int arfPosition, RcControl& rc) {
    if (frameIsIntraOnly(pcs.frameType) && pcs.idrFlag) {
        rc.baselineGfInterval = std::max(arfPosition - 1, 1);
    } else {
        rc.baselineGfInterval = pcs.gfInterval;
    }
}

// init_gf_stats (pass2_strategy.c:326-339): verbatim.
void initGfStats(GfGroupStatsCarrier& gfStats) {
    gfStats.gfGroupErr = 0.0;
    gfStats.gfStatStruct.poc = 0;
    gfStats.gfStatStruct.totalNumBits = 1;
    gfStats.gfStatStruct.qindex = 172;
    gfStats.gfStatStruct.worstQindex = 172;
    gfStats.gfGroupRawError = 0.0;
    gfStats.gfGroupSkipPct = 0.0;
    gfStats.gfGroupInactiveZoneRows = 0.0;
}

// calculate_gf_stats (pass2_strategy.c:341-390): verbatim; the walls thread
// (the declaration comment names the carriers).
void calculateGfStats(const PcsCarrier& ppcs, RcControl& rc, GfGroupStatsCarrier& gfStats,
                      FirstpassStatsCarrier& thisFrame, int& useAltRef, TwoPassCarrier& twopass) {
    // SequenceControlSet* scs = ppcs->scs; ... (walls threaded)
    FirstpassStatsCarrier nextFrame;
    const int startPos = twopass.statsInPos;

    initGfStats(gfStats);

    // Load stats for the current frame.
    double modFrameErr = calculateModifiedErr(twopass.hasTotalStats, thisFrame.statStruct.totalNumBits);

    // Note the error of the frame at the start of the group. This will be
    // the GF frame error if we code a normal gf.

    // If this is a key frame or the overlay from a previous arf then
    // the error score / cost of this frame has already been accounted for.
    // There is no overlay support for now
    if (frameIsIntraOnly(ppcs.frameType)) {
        gfStats.gfGroupErr -= modFrameErr;
        gfStats.gfGroupRawError -= thisFrame.codedError;
    }
    gfStats.gfStatStruct = thisFrame.statStruct;
    int i = 0;
    while (i < ppcs.gfInterval) {
        ++i;
        // Accumulate error score of frames in this gf group.
        modFrameErr = calculateModifiedErr(twopass.hasTotalStats, thisFrame.statStruct.totalNumBits);
        // accumulate stats for this frame
        accumulateThisFrameStats(thisFrame, modFrameErr, gfStats);

        // read in the next frame
        if (EOF == inputStats(twopass, nextFrame)) {
            break;
        }
        thisFrame = nextFrame;
    }

    // Was the group length constrained by the requirement for a new KF?
    rc.constrainedGfGroup = (i >= rc.framesToKey) ? 1 : 0;
    useAltRef = (i > 2);
    setBaselineGfInterval(ppcs, i, rc);
    // Reset the file position.
    twopass.statsInPos = startPos;
}

// ---- A9R: pass2_strategy.c (the active-worst-quality estimate) ----

namespace {

// clamp (definitions.h): the integer clamp macro.
static int clampInt(int value, int low, int hi) {
    return value < low ? low : (value > hi ? hi : value);
}

}  // namespace

// get_twopass_worst_quality (pass2_strategy.c:125-166): verbatim; the walls
// thread (the declaration comment names the carriers).
int getTwopassWorstQuality(bool firstPassDownsample, int maxInputLumaWidth, int maxInputLumaHeight,
                           double sectionErr, double inactiveZone, int sectionTargetBandwidth,
                           double groupWeightFactor, int encoderBitDepth, int underShootPct, int overShootPct,
                           int bestQuality, int worstQuality) {
    std::uint32_t mbCols;
    std::uint32_t mbRows;
    if (firstPassDownsample) {
        mbCols = 2 * (maxInputLumaWidth + 16 - 1) / 16;
        mbRows = 2 * (maxInputLumaHeight + 16 - 1) / 16;
    } else {
        mbCols = (maxInputLumaWidth + 16 - 1) / 16;
        mbRows = (maxInputLumaHeight + 16 - 1) / 16;
    }
    inactiveZone = fclamp(inactiveZone, 0.0, 1.0);

    if (sectionTargetBandwidth <= 0) {
        return worstQuality;  // Highest value allowed
    }

    const int numMbs = (int)(mbCols * mbRows);
    //(oxcf->resize_cfg.resize_mode != RESIZE_NONE)
    //    ? cpi->initial_mbs
    //    : cpi->common.mi_params.MBs;
    const int activeMbs = std::max(1, numMbs - (int)(numMbs * inactiveZone));
    const double avErrPerMb = sectionErr / activeMbs;
    const int targetNormBitsPerMb =
        (int)(((std::uint64_t)sectionTargetBandwidth << kBperMbNormbits) / activeMbs);

    const int rateErrTol = std::min(underShootPct, overShootPct);

    // Try and pick a max Q that will be high enough to encode the
    // content at the given rate.
    return findQindexByRateWithCorrection(targetNormBitsPerMb, encoderBitDepth, avErrPerMb, groupWeightFactor,
                                          rateErrTol, bestQuality, worstQuality);
}

// calculate_active_worst_quality (pass2_strategy.c:392-455): verbatim; the
// walls thread (the declaration comment names the carriers).
void calculateActiveWorstQuality(const PcsCarrier& ppcs, const GfGroupStatsCarrier& gfStats, RcControl& rc,
                                 std::int64_t targetBitRate, int mbRows, int encoderBitDepth,
                                 bool firstPassDownsample, int maxInputLumaWidth, int maxInputLumaHeight,
                                 int underShootPct, int overShootPct, bool gopConstraintRc, bool singlePass,
                                 bool twoPass) {
    (void)ppcs;

    // Calculate an estimate of the maxq needed for the group.
    // We are more agressive about correcting for sections
    // where there could be significant overshoot than for easier
    // sections where we do not wish to risk creating an overshoot
    // of the allocated bit budget.
    if (rc.baselineGfInterval > 1) {
        const int vbrGroupBitsPerFrame = (int)(rc.gfGroupBits / rc.baselineGfInterval);
        const double groupAvErr = gfStats.gfGroupRawError / rc.baselineGfInterval;
        const double groupAvSkipPct = gfStats.gfGroupSkipPct / rc.baselineGfInterval;
        const double groupAvInactiveZone =
            ((gfStats.gfGroupInactiveZoneRows * 2) / (rc.baselineGfInterval * (double)mbRows));

        int tmpQ;
        // rc factor is a weight factor that corrects for local rate control drift.
        double rcFactor = 1.0;
        const std::int64_t bits = targetBitRate;  // oxcf->target_bandwidth

        if (bits > 0) {
            int rateError;

            rateError = (int)((rc.vbrBitsOffTarget * 100) / bits);
            rateError = clampInt(rateError, -100, 100);
            if (rateError > 0) {
                const double rcFactorMin = gopConstraintRc ? kRcFactorMinGopConst
                    : singlePass                           ? kRcFactorMin1PVbr
                                                           : kRcFactorMin;
                rcFactor = std::max(rcFactorMin, (double)(100 - rateError) / 100.0);
            } else {
                rcFactor = std::min(kRcFactorMax, (double)(100 - rateError) / 100.0);
            }
        }
        tmpQ = getTwopassWorstQuality(firstPassDownsample, maxInputLumaWidth, maxInputLumaHeight, groupAvErr,
                                      (groupAvSkipPct + groupAvInactiveZone), vbrGroupBitsPerFrame, rcFactor,
                                      encoderBitDepth, underShootPct, overShootPct, rc.bestQuality,
                                      rc.worstQuality);
        if (twoPass) {
            const int refQindex = gfStats.gfStatStruct.worstQindex;
            const double refQ = convertQindexToQ(refQindex, encoderBitDepth);
            const std::int64_t refGfGroupBits = (std::int64_t)(gfStats.gfGroupErr);
            const std::int64_t targetGfGroupBits = rc.gfGroupBits;
            {
                int low = rc.bestQuality;
                int high = rc.worstQuality;

                while (low < high) {
                    const int mid = (low + high) >> 1;
                    const double q = convertQindexToQ(mid, encoderBitDepth);
                    const int midBits = (int)(refGfGroupBits * refQ * rcFactor / q);

                    if (midBits > targetGfGroupBits) {
                        low = mid + 1;
                    } else {
                        high = mid;
                    }
                }
                tmpQ = low;
            }
        }
        rc.activeWorstQuality = std::max(tmpQ, rc.activeWorstQuality >> 1);
    }
}

// get_section_target_bandwidth (pass2_strategy.c:746-759): verbatim.
int getSectionTargetBandwidth(const RcControl& rc, bool lapRc, double totalStatsCount, int pictureNumber,
                              std::int64_t bitsLeft) {
    int sectionTargetBandwidth;
    const int framesLeft = (int)(totalStatsCount - pictureNumber);
    if (lapRc) {
        sectionTargetBandwidth = (int)rc.avgFrameBandwidth;
    } else {
        sectionTargetBandwidth = (int)(bitsLeft / framesLeft);
    }
    return sectionTargetBandwidth;
}

// MAX_MB_RATE / MAXRATE_1080P (pass2_strategy.c:875-876): the constants
// ride the header (kMaxMbRate / kMaxRate1080P).

// av1_rc_update_framerate (pass2_strategy.c:880-898): verbatim.
void av1RcUpdateFramerate(RcControl& rc, double newFramerate, std::int64_t targetBitRate, int vbrmaxSection,
                          int numMbs) {
    const int MBs = numMbs;

    rc.avgFrameBandwidth = (int)(targetBitRate / newFramerate);
    // A maximum bitrate for a frame is defined.
    // The baseline for this aligns with HW implementations that
    // can support decode of 1080P content up to a bitrate of MAX_MB_RATE bits
    // per 16x16 MB (averaged over a frame). However this limit is extended if
    // a very high rate is given on the command line or the rate cannot
    // be achieved because of a user specified max q (e.g. when the user
    // specifies lossless encode.
    std::int64_t vbrMaxBits = ((std::int64_t)rc.avgFrameBandwidth * vbrmaxSection) / 100;
    vbrMaxBits = std::min(vbrMaxBits, (std::int64_t)INT_MAX);
    rc.maxFrameBandwidth = (int)std::max(std::max((std::int64_t)(MBs * kMaxMbRate), (std::int64_t)kMaxRate1080P),
                                         vbrMaxBits);
}

// svt_av1_new_framerate (pass2_strategy.c:901-904): verbatim (from aom
// encoder.c, the reference comment).
void av1NewFramerate(RcControl& rc, double& scsNewFramerate, double framerate, std::int64_t targetBitRate,
                     int vbrmaxSection, int numMbs) {
    scsNewFramerate = framerate < 0.1 ? 30 : framerate;
    av1RcUpdateFramerate(rc, scsNewFramerate, targetBitRate, vbrmaxSection, numMbs);
}

// frame_is_intra_only (entropy_coding.h:61-64): verbatim.
bool frameIsIntraOnly(int frameType) {
    return frameType == kKeyFrame || frameType == kIntraOnlyFrame;
}

// frame_is_leaf (enc_mode_config.h:113-116): verbatim (LF_UPDATE).
bool frameIsLeaf(int updateType) {
    return updateType == kSvtAv1LfUpdate;
}

// svt_aom_frame_is_kf_gf_arf (rc_process.c:55-59): verbatim.
bool frameIsKfGfArf(const PcsCarrier& pcs) {
    return frameIsIntraOnly(pcs.frameType) || pcs.updateType == kSvtAv1ArfUpdate ||
        pcs.updateType == kSvtAv1GfUpdate;
}

// clamp_qindex (rc_vbr_cbr.c:21-25): verbatim.
std::uint8_t clampQindex(const RcConfig& cfg, int qindex) {
    const int qmin = kQuantizerToQindex[cfg.minQpAllowed];
    const int qmax = kQuantizerToQindex[cfg.maxQpAllowed];
    return (std::uint8_t)clip3(qindex, qmin, qmax);
}

// clamp_qp (rc_crf_cqp.c:22-26): verbatim.
std::uint8_t clampQp(const RcConfig& cfg, int qp) {
    return (std::uint8_t)clip3(qp, cfg.minQpAllowed, cfg.maxQpAllowed);
}

// ---- RC2c Wave A: the AQ-series (rc_aq.c) ----

// svt_av1_convert_qindex_to_q_fp8 (rc_aq.c:24-37): verbatim.
std::int32_t convertQindexToQFp8(int qindex, int bitDepth) {
    switch (bitDepth) {
    case kEbEightBit:
        return acQuantQtx(qindex, 0, bitDepth) << 6;
    case kEbTenBit:
        return acQuantQtx(qindex, 0, bitDepth) << 4;
    case kEbTwelveBit:
        return acQuantQtx(qindex, 0, bitDepth) << 3;
    default:
        return -1;
    }
}

// svt_av1_compute_qdelta_fp (rc_aq.c:39-61): verbatim.
std::int32_t computeQdeltaFp(std::int32_t qstartFp8, std::int32_t qtargetFp8, int bitDepth) {
    std::int32_t startIndex = kMaxQ;
    std::int32_t targetIndex = kMaxQ;
    std::int32_t i;
    for (i = kMinQ; i < kMaxQ; ++i) {
        startIndex = i;
        if (convertQindexToQFp8(i, bitDepth) >= qstartFp8) {
            break;
        }
    }
    for (i = kMinQ; i < kMaxQ; ++i) {
        targetIndex = i;
        if (convertQindexToQFp8(i, bitDepth) >= qtargetFp8) {
            break;
        }
    }
    return targetIndex - startIndex;
}

// variance_comp_int (rc_aq.c:63-65): verbatim (non-static in the reference).
int varianceCompInt(const void* a, const void* b) {
    return (int)*(const std::uint16_t*)a - *(const std::uint16_t*)b;
}

// av1_get_deltaq_sb_variance_boost (rc_aq.c:76-178): verbatim.
int getDeltaqSbVarianceBoost(std::uint8_t baseQIdx, const std::uint16_t* variances, std::uint8_t strength,
                             int bitDepth, std::uint8_t octile, std::uint8_t curve) {
    std::uint16_t orderedVariances[64];
    std::memcpy(&orderedVariances, variances + kMeTierZeroPu8x8_0, sizeof(std::uint16_t) * 64);
    std::qsort(&orderedVariances, 64, sizeof(std::uint16_t), varianceCompInt);

    const int midIdx = octile * kSubblocksInOctile - 1;
    const int lowIdx = std::max(kSubblocksInOctile - 1, midIdx - kSubblocksInOctile);
    const int uppIdx = std::min(kSubblocksInSb - 1, midIdx + kSubblocksInOctile);
    int variance = (orderedVariances[lowIdx] + orderedVariances[midIdx] * 2 + orderedVariances[uppIdx] + 2) / 4;
    if (variance == 0) {
        variance = 1;
    }

    double qstepRatio = 0;
    static const double strengths[] = {0, 0.65, 1.1, 1.6, 2.5};
    switch (curve) {
    case 1:
        qstepRatio = 0.25 * strength * (-std::log2((double)variance) + 8) + 1;
        break;
    case 2:
        qstepRatio = 0.15 * strength * (-std::log2((double)variance) + 10) + 1;
        break;
    default:
        qstepRatio = std::pow(1.018, strengths[strength] * (-10 * std::log2((double)variance) + 80));
        break;
    }
    qstepRatio = clip3(qstepRatio, 1.0, (double)kVarBoostMaxQstepRatioBoost);

    const std::int32_t baseQ = convertQindexToQFp8(baseQIdx, bitDepth);
    const std::int32_t targetQ = (std::int32_t)(baseQ / qstepRatio);
    std::int32_t boost = 0;
    switch (curve) {
    case 2:
        boost = (std::int32_t)((baseQIdx + 544) * -computeQdeltaFp(baseQ, targetQ, bitDepth) / (255 + 1024));
        break;
    default:
        boost = (std::int32_t)((baseQIdx + 40) * -computeQdeltaFp(baseQ, targetQ, bitDepth) / (255 + 40));
        break;
    }
    boost = std::min(kVarBoostMaxDeltaqRange, boost);
    return boost;
}

// svt_av1_variance_adjust_qp (rc_aq.c:180-278): verbatim; the SB array is
// flat qindexes and the variance grid rides beside it.
void varianceAdjustQp(FrameHdrCarrier& hdr, std::uint8_t* sbQindex, const std::uint16_t* const* variance,
                      std::uint16_t scsSbTotalCount, std::uint16_t ppcsB64TotalCount, bool superresOrResize,
                      int varianceBoostStrength, int encoderBitDepth, std::uint8_t varianceOctile,
                      std::uint8_t varianceBoostCurve) {
    hdr.deltaQPresent = true;

    std::uint16_t sbCnt = scsSbTotalCount;
    if (superresOrResize) {
        sbCnt = ppcsB64TotalCount;
    }

    std::uint8_t minQindex = kMaxQ;
    std::uint8_t maxQindex = kMinQ;

    for (std::uint16_t sbAddr = 0; sbAddr < sbCnt; ++sbAddr) {
        const int boost = getDeltaqSbVarianceBoost((std::uint8_t)hdr.baseQIdx, variance[sbAddr],
            (std::uint8_t)varianceBoostStrength, encoderBitDepth, varianceOctile, varianceBoostCurve);
        // q_index 0 is lossless, and is currently not supported in SVT-AV1.
        sbQindex[sbAddr] = (std::uint8_t)clip3(sbQindex[sbAddr] - boost, 1, kMaxQ);
        minQindex = std::min(minQindex, sbQindex[sbAddr]);
        maxQindex = std::max(maxQindex, sbQindex[sbAddr]);
    }

    int range = maxQindex - minQindex;
    range = std::min(range, kVarBoostMaxDeltaqRange);
    const int normalizedBaseQIdx = (int)minQindex + (range >> 1);

    for (std::uint16_t sbAddr = 0; sbAddr < sbCnt; ++sbAddr) {
        int offset = (int)sbQindex[sbAddr] - normalizedBaseQIdx;
        offset = std::min(offset, kVarBoostMaxDeltaqRange >> 1);
        offset = std::max(offset, -(kVarBoostMaxDeltaqRange >> 1));
        const std::uint8_t normalizedQindex = (std::uint8_t)clip3(normalizedBaseQIdx + offset, 1, kMaxQ);
        sbQindex[sbAddr] = normalizedQindex;
    }
}

// is_in_cr_band (rc_aq.c:284-286): verbatim.
bool isInCrBand(std::uint32_t b64Idx, std::uint32_t sbStart, std::uint32_t sbEnd) {
    return (sbStart <= sbEnd) ? (b64Idx >= sbStart && b64Idx < sbEnd) : (b64Idx >= sbStart || b64Idx < sbEnd);
}

// svt_aom_cyclic_refresh_setup (rc_aq.c:295-342): verbatim; the
// is_cr_motion_static helper (:290-293) is inlined at its only call site.
void cyclicRefreshSetup(CrRefreshCarrier& cr, const MeStatCarrier& me) {
    cr.meDistortion[0] = 0;
    cr.meDistortion[1] = 0;
    cr.meDistortion[2] = 0;

    cr.actualNumSeg1Sbs = 0;
    cr.actualNumSeg2Sbs = 0;
    std::uint64_t seg2Dist = 0;
    const std::uint64_t avgMeDist = me.normMeDist;
    const std::uint64_t distRejectThresh = avgMeDist * 2 + 1;
    for (std::uint32_t b64Idx = 0; b64Idx < me.b64TotalCount; ++b64Idx) {
        const bool inCrRange = isInCrBand(b64Idx, cr.sbStart, cr.sbEnd);
        const bool motionStatic = me.me8x8Distortion[b64Idx] < distRejectThresh && std::abs(me.mvX[b64Idx]) <= 1 &&
            std::abs(me.mvY[b64Idx]) <= 1;
        if (inCrRange && motionStatic) {
            if (me.me8x8Distortion[b64Idx] < avgMeDist) {
                seg2Dist += me.me8x8Distortion[b64Idx];
                cr.meDistortion[2] += me.me64x64Distortion[b64Idx];
                cr.actualNumSeg2Sbs++;
            } else {
                cr.meDistortion[1] += me.me64x64Distortion[b64Idx];
                cr.actualNumSeg1Sbs++;
            }
        } else {
            cr.meDistortion[0] += me.me64x64Distortion[b64Idx];
        }
    }

    const int actualNumSeg0Sbs = me.b64TotalCount - cr.actualNumSeg1Sbs - cr.actualNumSeg2Sbs;
    cr.meDistortion[0] = actualNumSeg0Sbs ? cr.meDistortion[0] / actualNumSeg0Sbs : 0;
    cr.meDistortion[1] = cr.actualNumSeg1Sbs ? cr.meDistortion[1] / cr.actualNumSeg1Sbs : 0;
    cr.meDistortion[2] = cr.actualNumSeg2Sbs ? cr.meDistortion[2] / cr.actualNumSeg2Sbs : 0;

    // If motion gate rejected ALL SBs in the refresh range, disable CR for
    // this frame (rc_aq.c:330-333).
    if (cr.actualNumSeg1Sbs + cr.actualNumSeg2Sbs == 0) {
        cr.applyCyclicRefresh = 0;
        return;
    }
    int rateBoostFac = cr.rateBoostFac;
    if (cr.actualNumSeg2Sbs) {
        seg2Dist = seg2Dist / cr.actualNumSeg2Sbs;
        const std::uint64_t dev = (avgMeDist - seg2Dist) * 100 / avgMeDist;
        // Quadratic scaling; boost = BOOST_MAX * (dev/100)^2.
        rateBoostFac += (int)(10 * dev * dev / (100 * 100));
    }
    cr.rateRatioQdeltaSeg2 = 0.1 * rateBoostFac * cr.rateRatioQdelta;
}

// cyclic_sb_qp_assignment (rc_aq.c:350-375): verbatim.
void cyclicSbQpAssignment(FrameHdrCarrier& hdr, std::uint8_t* sbQindex, const CrRefreshCarrier& cr,
                          const MeStatCarrier& me) {
    hdr.deltaQPresent = true;

    const int baseQIdx = hdr.baseQIdx;
    const std::uint64_t distRejectThresh = me.normMeDist * 2 + 1;
    for (std::uint32_t b64Idx = 0; b64Idx < me.b64TotalCount; ++b64Idx) {
        int offset = 0;
        if (isInCrBand(b64Idx, cr.sbStart, cr.sbEnd)) {
            const bool motionStatic = me.me8x8Distortion[b64Idx] < distRejectThresh &&
                std::abs(me.mvX[b64Idx]) <= 1 && std::abs(me.mvY[b64Idx]) <= 1;
            if (!motionStatic) {
                offset = 0;
            } else if (me.me8x8Distortion[b64Idx] < me.normMeDist) {
                offset = cr.qindexDelta[2];
            } else {
                offset = cr.qindexDelta[1];
            }
        }
        sbQindex[b64Idx] = (std::uint8_t)clip3(baseQIdx + offset, 1, kMaxQ);
    }
}

// svt_av1_generate_b64_me_qindex_map (rc_aq.c:380-417): verbatim.
void generateB64MeQindexMap(const FrameHdrCarrier& hdr, const MeStatCarrier& me, std::uint8_t* b64MeQindex,
                            int sliceType, int temporalLayerIndex) {
    static const int minOffset[kMaxTemporalLayers] = {-8, -8, -8, -8, -8, -8};
    static const int maxOffset[kMaxTemporalLayers] = {8, 8, 8, 8, 8, 8};

    const int baseQIdx = hdr.baseQIdx;
    const int tlIndex = temporalLayerIndex;
    if (sliceType != kIslice && (minOffset[tlIndex] != 0 || maxOffset[tlIndex] != 0)) {
        std::int64_t avgDist = 0;
        std::int64_t minDist = INT64_MAX;
        std::int64_t maxDist = 0;
        for (std::uint32_t b64Idx = 0; b64Idx < me.b64TotalCount; ++b64Idx) {
            avgDist += me.me8x8CostVariance[b64Idx];
            minDist = std::min((std::int64_t)me.me8x8CostVariance[b64Idx], minDist);
            maxDist = std::max((std::int64_t)me.me8x8CostVariance[b64Idx], maxDist);
        }
        avgDist /= me.b64TotalCount;

        const int minQIdx = std::max(1, baseQIdx - 9 * 4 + 1);
        const int maxQIdx = std::min(kMaxQ, baseQIdx + 9 * 4 - 1);
        for (std::uint32_t b64Idx = 0; b64Idx < me.b64TotalCount; ++b64Idx) {
            const int diffDist = (int)(me.me8x8CostVariance[b64Idx] - avgDist);
            int offset = 0;
            if (diffDist < 0) {
                offset = (int)(minOffset[tlIndex] * diffDist / (minDist - avgDist));
            } else if (diffDist > 0) {
                offset = (int)(maxOffset[tlIndex] * diffDist / (maxDist - avgDist));
            }
            b64MeQindex[b64Idx] = (std::uint8_t)clip3(baseQIdx + offset, minQIdx, maxQIdx);
        }
    } else {
        for (std::uint32_t b64Idx = 0; b64Idx < me.b64TotalCount; ++b64Idx) {
            b64MeQindex[b64Idx] = (std::uint8_t)baseQIdx;
        }
    }
}

// svt_av1_get_deltaq_offset (rc_aq.c:419-451): verbatim.
int getDeltaqOffset(int bitDepth, int qindex, double beta, bool isIntra) {
    int q = dcQuantQtx(qindex, 0, bitDepth);
    int newq;
    if (!isIntra && beta > 1) {
        newq = (int)std::rint(q / std::sqrt(std::sqrt(beta)));
    } else {
        newq = (int)std::rint(q / std::sqrt(beta));
    }
    const int origQindex = qindex;
    if (newq == q) {
        return 0;
    }
    if (newq < q) {
        while (qindex > kMinQ) {
            qindex--;
            q = dcQuantQtx(qindex, 0, bitDepth);
            if (newq >= q) {
                break;
            }
        }
    } else {
        while (qindex < kMaxQ) {
            qindex++;
            q = dcQuantQtx(qindex, 0, bitDepth);
            if (newq <= q) {
                break;
            }
        }
    }
    return qindex - origQindex;
}

// svt_av1_normalize_sb_delta_q (rc_aq.c:554-592): verbatim.
void normalizeSbDeltaQ(FrameHdrCarrier& hdr, std::uint8_t* sbQindex, std::uint16_t scsSbTotalCount,
                       std::uint16_t ppcsB64TotalCount, bool superresOrResize) {
    const std::uint8_t deltaQRes = (std::uint8_t)hdr.deltaQRes;

    const std::uint8_t mask = (std::uint8_t)~(deltaQRes - 1);
    const std::uint8_t deltaQRemainder = (std::uint8_t)(hdr.baseQIdx & ~(int)mask);
    const std::int8_t deltaQAdjustment = (std::int8_t)((deltaQRes - deltaQRemainder) - (deltaQRes / 2));

    std::uint16_t sbCnt = scsSbTotalCount;
    if (superresOrResize) {
        sbCnt = ppcsB64TotalCount;
    }
    for (std::uint16_t sbAddr = 0; sbAddr < sbCnt; ++sbAddr) {
        const std::uint8_t adjustedQIndex = (std::uint8_t)clip3(sbQindex[sbAddr] + deltaQAdjustment, 1, kMaxQ);
        const std::uint8_t normalizedQIndex = (std::uint8_t)((adjustedQIndex & mask) + deltaQRemainder);
        sbQindex[sbAddr] = normalizedQIndex == 0 ? deltaQRes : normalizedQIndex;
    }
}

// svt_av1_rc_init_sb_qindex (rc_aq.c:595-628): verbatim; the TPL call site
// (rc_aq.c:624-626, CONFIG_ENABLE_TPL=0 under RTC_BUILD in the pinned
// reference build) is DCE'd upstream and PARKED here - aqMode/tplEnable/r0
// thread the gate shape so the park is named at the signature.
void rcInitSbQindex(int rcMode, CrRefreshCarrier& cr, FrameHdrCarrier& hdr, std::uint8_t* sbQindex,
                    const std::uint16_t* const* variance, std::uint16_t pcsSbTotalCount, const MeStatCarrier& me,
                    bool enableVarianceBoost, int varianceBoostStrength, int encoderBitDepth,
                    std::uint8_t varianceOctile, std::uint8_t varianceBoostCurve, int aqMode, bool tplEnable,
                    double r0) {
    (void)aqMode;
    (void)tplEnable;
    (void)r0;

    hdr.deltaQPresent = false;

    // cyclic refresh is mutually exclusive with other AQ modes and
    // overrides SB qindexes (rc_aq.c:601-603).
    if (rcMode == kRcCbr) {
        if (cr.applyCyclicRefresh) {
            cyclicSbQpAssignment(hdr, sbQindex, cr, me);
        } else {
            for (std::uint16_t sbAddr = 0; sbAddr < pcsSbTotalCount; ++sbAddr) {
                sbQindex[sbAddr] = (std::uint8_t)hdr.baseQIdx;
            }
        }
    } else {
        for (std::uint16_t sbAddr = 0; sbAddr < pcsSbTotalCount; ++sbAddr) {
            sbQindex[sbAddr] = (std::uint8_t)hdr.baseQIdx;
        }
        if (enableVarianceBoost) {
            // superres/resize selection is named-parked at this rung (no
            // carrier field threads frame_superres_enabled /
            // frame_resize_enabled yet): the non-superres branch is the
            // reference shape with sb_cnt = scs->sb_total_count.
            varianceAdjustQp(hdr, sbQindex, variance, pcsSbTotalCount, me.b64TotalCount, false,
                             varianceBoostStrength, encoderBitDepth, varianceOctile, varianceBoostCurve);
        }
    }
}

// ---- RC2c Wave B (V-series): the one-pass rate allocation + dynamic
// resize family (rc_vbr_cbr.c:107-:589) ----

// calc_active_worst_quality_no_stats_cbr (rc_vbr_cbr.c:107-163): verbatim;
// the frame_updated mutex walk (:129-131) threads the counter.
int calcActiveWorstQualityNoStatsCbr(const RcControl& rc, const PcsCarrier& ppcs, int frameUpdated) {
    // Buffer level below which we push active_worst to worst_quality.
    const std::int64_t criticalLevel = rc.optimalBufferLevel >> 3;
    std::int64_t buffLvlStep = 0;
    int adjustment = 0;
    int activeWorstQuality;
    if (ppcs.frameType == kKeyFrame) {
        return rc.worstQuality;
    }
    int ambientQp = (frameUpdated < 4)
        ? std::min(rc.avgFrameQindex[1], rc.avgFrameQindex[0])
        : rc.avgFrameQindex[1];
    ambientQp = std::min(rc.worstQuality, ambientQp);
    if (rc.bufferLevel > rc.optimalBufferLevel) {
        activeWorstQuality = std::min(rc.worstQuality, ambientQp * 5 / 4);
        // Adjust down.
        // Maximum limit for down adjustment, ~30%.
        const int maxAdjustmentDown = activeWorstQuality / 3;
        if (maxAdjustmentDown) {
            buffLvlStep = ((rc.maximumBufferSize - rc.optimalBufferLevel) / maxAdjustmentDown);
            if (buffLvlStep) {
                adjustment = (int)((rc.bufferLevel - rc.optimalBufferLevel) / buffLvlStep);
            }
            activeWorstQuality -= adjustment;
        }
    } else if (rc.bufferLevel > criticalLevel) {
        activeWorstQuality = std::min(rc.worstQuality, ambientQp);
        // Adjust up from ambient Q.
        if (criticalLevel) {
            buffLvlStep = (rc.optimalBufferLevel - criticalLevel);
            if (buffLvlStep) {
                adjustment = (int)((rc.worstQuality - ambientQp) * (rc.optimalBufferLevel - rc.bufferLevel) /
                                   buffLvlStep);
            }
            activeWorstQuality += adjustment;
        }
    } else {
        // Set to worst_quality if buffer is below critical level.
        activeWorstQuality = rc.worstQuality;
    }
    return activeWorstQuality;
}

// adjust_q_cbr (rc_vbr_cbr.c:168-205): verbatim.
int adjustQcbr(const RcControl& rc, const PcsCarrier& ppcs, int q) {
    const int maxDelta = kMaxDeltaPerLayer[ppcs.hierarchicalLevels][ppcs.temporalLayerIndex];
    const int maxDeltaDown = ppcs.scClass1
        ? std::min(maxDelta, std::max(1, rc.q1Frame / 2))
        : std::min(maxDelta, std::max(1, rc.q1Frame / 3));
    const bool changeAvgFrameBandwidth =
        std::abs(rc.avgFrameBandwidth - rc.prevAvgFrameBandwidth) > 0.1 * rc.avgFrameBandwidth;
    // If resolution changes or avg_frame_bandwidth significantly changed,
    // then set this flag to indicate change in target bits per macroblock.
    const bool changeTargetBitsMb = changeAvgFrameBandwidth;
    // Apply some control/clamp to QP under certain conditions.
    if (ppcs.frameType != kKeyFrame && rc.framesSinceKey > 1 && !changeTargetBitsMb) {
        // Adjust Q base on source content change.
        if (ppcs.temporalLayerIndex == 0 && rc.prevAvgBaseMeDist > 0 && rc.framesSinceKey > 5 &&
            rc.curAvgBaseMeDist > 0) {
            const double delta = (double)rc.curAvgBaseMeDist / (double)rc.prevAvgBaseMeDist - 1.0;
            // Push Q downwards if content change is decreasing and buffer
            // level is stable (at least 1/4-optimal level), so not
            // overshooting. Do so only for high Q to avoid excess
            // overshoot.
            if (delta < 0.0 && rc.bufferLevel > (rc.optimalBufferLevel >> 2) && q > (rc.worstQuality >> 1)) {
                const double qAdjFactor = 1.0 + 0.5 * std::tanh(4.0 * delta);
                const double qVal = convertQindexToQ(q, ppcs.encoderBitDepth);
                q += computeQdelta(qVal, qVal * qAdjFactor, ppcs.encoderBitDepth);
            }
        }
        // Make sure q is between oscillating Qs to prevent resonance.
        // Limit the decrease in Q from previous frame.
        if (rc.q1Frame - q > maxDeltaDown) {
            q = rc.q1Frame - maxDeltaDown;
        }
    }
    return std::max(std::min(q, rc.worstQuality), rc.bestQuality);
}

// get_bits_per_mb (rc_vbr_cbr.c:208-211): verbatim.
int getBitsPerMb(const PcsCarrier& ppcs, double correctionFactor, int q) {
    return rcBitsPerMb(ppcs.frameType, q, correctionFactor, ppcs.encoderBitDepth, ppcs.scClass1 ? 1 : 0);
}

// find_closest_qindex_by_rate (rc_vbr_cbr.c:217-254): verbatim.
int findClosestQindexByRate(int desiredBitsPerMb, const PcsCarrier& ppcs, double correctionFactor,
                            int bestQindex, int worstQindex) {
    // Find 'qindex' based on 'desired_bits_per_mb'.
    int low = bestQindex;
    int high = worstQindex;
    while (low < high) {
        const int mid = (low + high) >> 1;
        const int midBitsPerMb = getBitsPerMb(ppcs, correctionFactor, mid);
        if (midBitsPerMb > desiredBitsPerMb) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }

    // Calculate rate difference of this q index from the desired rate.
    const int currQ = low;
    const int currBitsPerMb = getBitsPerMb(ppcs, correctionFactor, currQ);
    const int currBitDiff = (currBitsPerMb <= desiredBitsPerMb) ? desiredBitsPerMb - currBitsPerMb : INT_MAX;

    // Calculate rate difference for previous q index too.
    const int prevQ = currQ - 1;
    int prevBitDiff;
    if (currBitDiff == INT_MAX || currQ == bestQindex) {
        prevBitDiff = INT_MAX;
    } else {
        const int prevBitsPerMb = getBitsPerMb(ppcs, correctionFactor, prevQ);
        prevBitDiff = prevBitsPerMb - desiredBitsPerMb;
    }

    // Pick one of the two q indices, depending on which one has rate
    // closer to the desired rate.
    return (currBitDiff <= prevBitDiff) ? currQ : prevQ;
}

// get_rate_correction_factor (rc_vbr_cbr.c:256-278): verbatim; the
// rc->rc_mutex block/release is dropped (named park).
double getRateCorrectionFactor(const RcControl& rc, const RcConfig& rcCfg, const PcsCarrier& ppcs, int width,
                               int height) {
    double rcf;
    if (rcCfg.mode == kRcVbr) {
        const int rfLvl = ppcs.frameType == kKeyFrame ? 0 : ppcs.temporalLayerIndex + 1;
        rcf = rc.rateCorrectionFactors[rfLvl];
    } else {
        if (ppcs.frameType == kKeyFrame) {
            rcf = rc.rateCorrectionFactors[kKfStd];
        } else if ((ppcs.updateType == kSvtAv1GfUpdate || ppcs.updateType == kSvtAv1ArfUpdate) &&
                   !ppcs.isOverlay && rcCfg.mode != kRcCbr) {
            rcf = rc.rateCorrectionFactors[kGfArfStd];
        } else {
            rcf = rc.rateCorrectionFactors[kInterNormal];
        }
    }
    rcf *= (double)(ppcs.frameWidth * ppcs.frameHeight) / (width * height);
    return clip3(rcf, kMinBpbFactor, kMaxBpbFactor);
}

// set_rate_correction_factor (rc_vbr_cbr.c:280-305): verbatim.
void setRateCorrectionFactor(RcControl& rc, const RcConfig& rcCfg, const PcsCarrier& ppcs, double factor,
                             int width, int height) {
    // Normalize RCF to account for the size-dependent scaling factor.
    factor /= (double)(ppcs.frameWidth * ppcs.frameHeight) / (width * height);

    factor = clip3(factor, kMinBpbFactor, kMaxBpbFactor);

    if (rcCfg.mode == kRcVbr) {
        const int rfLvl = ppcs.frameType == kKeyFrame ? 0 : ppcs.temporalLayerIndex + 1;
        rc.rateCorrectionFactors[rfLvl] = factor;
    } else {
        if (ppcs.frameType == kKeyFrame) {
            rc.rateCorrectionFactors[kKfStd] = factor;
        } else if ((ppcs.updateType == kSvtAv1GfUpdate || ppcs.updateType == kSvtAv1ArfUpdate) &&
                   !ppcs.isOverlay && rcCfg.mode != kRcCbr) {
            rc.rateCorrectionFactors[kGfArfStd] = factor;
        } else {
            rc.rateCorrectionFactors[kInterNormal] = factor;
        }
    }
}

// av1_rc_regulate_q (rc_vbr_cbr.c:307-322): verbatim.
int av1RcRegulateQ(const RcControl& rc, const RcConfig& rcCfg, const PcsCarrier& ppcs, int activeBestQuality,
                   int activeWorstQuality, int width, int height) {
    const int mbs = ((width + 15) / 16) * ((height + 15) / 16);
    const double correctionFactor = getRateCorrectionFactor(rc, rcCfg, ppcs, width, height);
    const int targetBitsPerMb = (int)(((std::uint64_t)ppcs.thisFrameTarget << kBperMbNormbits) / mbs);

    const int q = findClosestQindexByRate(
        targetBitsPerMb, ppcs, correctionFactor, activeBestQuality, activeWorstQuality);
    if (rcCfg.mode == kRcCbr) {
        return adjustQcbr(rc, ppcs, q);
    }

    return q;
}

// svt_av1_resize_reset_rc (rc_vbr_cbr.c:324-358): verbatim.
void resizeResetRc(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, int resizeWidth, int resizeHeight,
                   int prevWidth, int prevHeight, int frameUpdated) {
    const double totScaleChange = (double)(resizeWidth * resizeHeight) / (double)(prevWidth * prevHeight);
    // Reset buffer level to optimal, update target size.
    resetUpdateFrameTarget(rc, rcCfg, ppcs);
    if (totScaleChange > 4.0) {
        rc.avgFrameQindex[1] = rc.worstQuality;
    } else if (totScaleChange > 1.0) {
        rc.avgFrameQindex[1] = (rc.avgFrameQindex[1] + rc.worstQuality) >> 1;
    }
    const int activeWorstQuality = calcActiveWorstQualityNoStatsCbr(rc, ppcs, frameUpdated);
    const int qindex =
        av1RcRegulateQ(rc, rcCfg, ppcs, rc.bestQuality, activeWorstQuality, resizeWidth, resizeHeight);
    // If resize is down, check if projected q index is close to
    // worst_quality, and if so, reduce the rate correction factor (since
    // likely can afford lower q for resized frame).
    if (totScaleChange < 1.0 && qindex > 90 * rc.worstQuality / 100) {
        rc.rateCorrectionFactors[kInterNormal] *= 0.85;
    }
    // If resize is back up: check if projected q index is too much above
    // the previous index, and if so, reduce the rate correction factor
    // (since prefer to keep q for resized frame at least closet to previous
    // q). Also check if projected qindex is close to previous qindex, if so
    // increase correction factor (to push qindex higher and avoid
    // overshoot).
    if (totScaleChange >= 1.0) {
        if (totScaleChange < 4.0 && qindex > 130 * rc.lastQ[1] / 100) {
            rc.rateCorrectionFactors[kInterNormal] *= 0.8;
        }
        if (qindex <= 120 * rc.lastQ[1] / 100) {
            rc.rateCorrectionFactors[kInterNormal] *= 1.5;
        }
    }
}

// set_gf_interval_update_onepass_rt (rc_vbr_cbr.c:363-380): verbatim.
bool setGfIntervalUpdateOnepassRt(RcControl& rc, const PcsCarrier& pcs) {
    bool gfUpdate = false;
    // GF update based on frames_till_gf_update_due, also force update on
    // resize pending frame or for scene change.
    if (pcs.frameOffset % kMaxGfInterval == 0) {
        rc.baselineGfInterval = kMaxGfInterval;
        if (rc.baselineGfInterval > rc.framesToKey) {
            rc.baselineGfInterval = rc.framesToKey;
        }
        rc.gfuBoost = kDefaultGfBoostRt;
        rc.constrainedGfGroup = (rc.baselineGfInterval >= rc.framesToKey) ? 1 : 0;
        gfUpdate = true;
    }
    return gfUpdate;
}

// dynamic_resize_one_pass_cbr (rc_vbr_cbr.c:382-492): verbatim; the
// SVT_DEBUG prints are dropped (log macros); the scs walls
// (new_framerate, static_config.rtc, max_input_luma_*) thread as
// parameters.
void dynamicResizeOnePassCbr(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, bool oneHalfOnly,
                             double newFramerate, bool rtc, int maxInputLumaWidth, int maxInputLumaHeight,
                             int frameUpdated) {
    int resizeAction = kResizeNoResize;
    const int prevResizeState = rc.resizeState;  // resize state before any transition this frame
    const int avgQpThr1 = 70;
    const int avgQpThr2 = 50;
    // Don't allow for resized frame to go below 160x90, resize in steps of
    // 3/4.
    const int minWidth = (160 * 4) / 3;
    const int minHeight = (90 * 4) / 3;
    bool downSizeOn = true;

    // Step 1: check frame type
    // Don't resize on key frame; reset the counters on key frame.
    if (ppcs.frameType == kKeyFrame) {
        rc.resizeAvgQp = 0;
        rc.resizeCount = 0;
        rc.resizeBufferUnderflow = 0;
        return;
    }

    // Step 2: check frame size
    // No resizing down if frame size is below some limit.
    if (ppcs.frameWidth * ppcs.frameHeight < minWidth * minHeight) {
        downSizeOn = false;
    }

    // Step 3: calculate dynamic resize state
    // Resize based on average buffer underflow and QP over some window.
    // Ignore samples close to key frame and scene change, since QP is
    // usually high after key and scene change (scene_change_flag is SVT's
    // equivalent of libaom rc->high_source_sad).
    if (rc.framesSinceKey > newFramerate && !ppcs.sceneChangeFlag) {
        const int window = std::max(60, (int)(3 * newFramerate));
        rc.resizeAvgQp += rc.lastQ[1];
        // Detect buffer underflow. The RTC-CBR path (rc_rtc_cbr.c) models
        // the client buffer with an INVERTED leaky bucket: use the inverse
        // of libaom's test there so the same 30%-of-optimal margin applies
        // in both conventions (rc_vbr_cbr.c:422-425).
        const bool bufferUnderflow = rtc
            ? (rc.bufferLevel >
               rc.maximumBufferSize - 30 * (rc.maximumBufferSize - rc.optimalBufferLevel) / 100)
            : (rc.bufferLevel < 30 * rc.optimalBufferLevel / 100);
        if (bufferUnderflow) {
            ++rc.resizeBufferUnderflow;
        }
        ++rc.resizeCount;
        // Check for resize action every "window" frames.
        if (rc.resizeCount >= window) {
            const int avgQp = rc.resizeAvgQp / rc.resizeCount;
            // Resize down if buffer level has underflowed sufficient amount
            // in past window, and we are at original or 3/4 of original
            // resolution. Resize back up if average QP is low, and we are
            // currently in a resized down state, i.e. 1/2 or 3/4 of
            // original resolution. Currently, use a flag to turn 3/4
            // resizing feature on/off.
            if (rc.resizeBufferUnderflow > (rc.resizeCount >> 2) && downSizeOn) {
                if (rc.resizeState == kResizeThreeQuarter) {
                    resizeAction = kResizeDownOneHalf;
                    rc.resizeState = kResizeOneHalf;
                } else if (rc.resizeState == kResizeOrig) {
                    const int next = oneHalfOnly ? kResizeOneHalf : kResizeThreeQuarter;
                    resizeAction = oneHalfOnly ? kResizeDownOneHalf : kResizeDownThreeFour;
                    rc.resizeState = next;
                }
            } else if (rc.resizeState != kResizeOrig && avgQp < avgQpThr1 * rc.worstQuality / 100) {
                if (rc.resizeState == kResizeThreeQuarter || avgQp < avgQpThr2 * rc.worstQuality / 100 ||
                    oneHalfOnly) {
                    resizeAction = kResizeUpOrig;
                    rc.resizeState = kResizeOrig;
                } else if (rc.resizeState == kResizeOneHalf) {
                    resizeAction = kResizeUpThreeFour;
                    rc.resizeState = kResizeThreeQuarter;
                }
            }
            // Reset for next window measurement.
            rc.resizeAvgQp = 0;
            rc.resizeCount = 0;
            rc.resizeBufferUnderflow = 0;
        }
    }

    // Step 4: reset rate control configuration
    // If decision is to resize, reset some quantities, and check is we
    // should reduce rate correction factor,
    if (resizeAction != kResizeNoResize) {
        // Derive coded dimensions from the ORIGINAL configured size and
        // the resize state (libaom uses oxcf.frm_dim_cfg here, not the
        // current frame size), so the scale change handed to
        // svt_av1_resize_reset_rc is relative to the PREVIOUS resize state
        // rather than always relative to the original.
        const int origW = maxInputLumaWidth;
        const int origH = maxInputLumaHeight;
        int newW = origW, newH = origH, prevW = origW, prevH = origH;
        if (rc.resizeState == kResizeThreeQuarter) {
            newW = origW * 3 / 4, newH = origH * 3 / 4;
        } else if (rc.resizeState == kResizeOneHalf) {
            newW = origW / 2, newH = origH / 2;
        }
        if (prevResizeState == kResizeThreeQuarter) {
            prevW = origW * 3 / 4, prevH = origH * 3 / 4;
        } else if (prevResizeState == kResizeOneHalf) {
            prevW = origW / 2, prevH = origH / 2;
        }
        resizeResetRc(rc, rcCfg, ppcs, newW, newH, prevW, prevH, frameUpdated);
    }
}

// svt_aom_dynamic_resize_decision (rc_vbr_cbr.c:497-516): verbatim (the
// caller passes one_half_only = 1); the resize_pending_params wall threads
// as the output carrier.
void dynamicResizeDecision(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, double newFramerate, bool rtc,
                           int maxInputLumaWidth, int maxInputLumaHeight, int frameUpdated,
                           ResizePendingCarrier& pending) {
    // libaom's real-time caller always passes one_half_only=1 (ORIG <-> 1/2
    // only; the 3/4 ladder is unused by the RT path). Match that for
    // parity.
    dynamicResizeOnePassCbr(rc, rcCfg, ppcs, true, newFramerate, rtc, maxInputLumaWidth, maxInputLumaHeight,
                            frameUpdated);
    if (rc.resizeState != pending.resizeState) {
        if (rc.resizeState == kResizeOrig) {
            pending.resizeDenom = kScaleNumerator;
        } else if (rc.resizeState == kResizeThreeQuarter) {
            pending.resizeDenom = kScaleThreeQuater;
        } else if (rc.resizeState == kResizeOneHalf) {
            pending.resizeDenom = kScaleDenominatorMax;
        } else {
            // unknown resize denom (the reference asserts)
        }
        pending.resizeState = rc.resizeState;
    }
}

// svt_aom_one_pass_rt_rate_alloc (rc_vbr_cbr.c:553-589): verbatim; the
// scs->static_config gates (resize_mode == RESIZE_DYNAMIC, pass ==
// ENC_SINGLE_PASS, pred_structure == LOW_DELAY) thread as booleans.
void onePassRtRateAlloc(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& pcs, double newFramerate, bool rtc,
                        bool resizeDynamic, bool singlePass, bool lowDelay, bool rcResetFlag,
                        int intraPeriodLength, int maxInputLumaWidth, int maxInputLumaHeight,
                        int frameUpdated, ResizePendingCarrier& pending) {
    // Set frame type.
    if (frameIsIntraOnly(pcs.frameType)) {
        rc.kfBoost = kDefaultKfBoostRt;
        rc.thisKeyFrameForced = (pcs.pictureNumber != 0 && rc.framesToKey == 0) ? 1 : 0;
        rc.framesToKey = intraPeriodLength + 1;
    }

    /* resize dynamic mode makes its decision here and stores it in
     * resize_pending_params; the actual resizing happens on the next new
     * input picture in PD. Resize dynamic mode only works with 1-pass CBR
     * low delay mode (rc_vbr_cbr.c:565-573). */
    if (resizeDynamic && singlePass && lowDelay) {
        dynamicResizeDecision(rc, rcCfg, pcs, newFramerate, rtc, maxInputLumaWidth, maxInputLumaHeight,
                              frameUpdated, pending);
    } else if (rcResetFlag) {
        resizeResetRc(rc, rcCfg, pcs, pcs.renderWidth, pcs.renderHeight, maxInputLumaWidth, maxInputLumaHeight,
                      frameUpdated);
    }

    // Set the GF interval and update flag.
    setGfIntervalUpdateOnepassRt(rc, pcs);

    // Set target size.
    int target;
    if (pcs.frameType == kKeyFrame) {
        target = calcIframeTargetSizeOnePassCbr(rc, rcCfg, pcs, newFramerate);
    } else {
        target = calcPframeTargetSizeOnePassCbr(rc, rcCfg);
    }
    pcs.thisFrameTarget = target;
    pcs.baseFrameTarget = target;
}

// ---- RC2c Wave C1 (RTC-series): the rc_rtc_cbr.c primitives ----

// get_msb (definitions.h:596-605): the portable floor(log2) for n != 0
// (the reference's MSVC branch scans via _BitScanReverse; the assert on
// n != 0 is dropped - the loop form returns 0 for 0).
int getMsb(std::uint32_t n) {
    int r = 0;
    while (n >>= 1) {
        ++r;
    }
    return r;
}

// av1_estimate_bits_at_qindex (rc_rtc_cbr.c:42-58): verbatim.
double estimateBitsAtQindex(bool keyFrame, int minRefBaseQIdx, int qindex, double rcf, std::uint64_t meDist,
                            int bitDepth) {
    const double quantizer = convertQindexToQ(qindex, bitDepth);
    double refScale = 1.0;
    std::int64_t complexity = 5600;
    if (!keyFrame) {
        const double refQ = convertQindexToQ(minRefBaseQIdx, bitDepth);
        refScale = std::sqrt(refQ) / quantizer;
        complexity = std::max<std::int64_t>((std::int64_t)meDist, 64 * 64 / 4);
    }
    return rcf * complexity * refScale / quantizer;
}

// find_closest_arg (rc_rtc_cbr.c:73-97): verbatim; the eval context is a
// callable (the reference's arg_eval_fn + void* pair).
int findClosestArg(double target, int minArg, int maxArg, const std::function<double(int)>& eval) {
    int loArg = minArg;
    int hiArg = maxArg;
    while (loArg < hiArg) {
        const int midArg = (loArg + hiArg) >> 1;
        const double midVal = eval(midArg);
        if (midVal > target) {
            loArg = midArg + 1;
        } else {
            hiArg = midArg;
        }
    }

    int currArg = loArg;
    if (currArg > minArg) {
        const double prevVal = eval(loArg - 1);
        const double currVal = eval(loArg);
        if (std::fabs(prevVal - target) < std::fabs(currVal - target)) {
            currArg = loArg - 1;
        }
    }
    return currArg;
}

// rtc_compute_cr_deltaq (rc_rtc_cbr.c:103-121): verbatim; the rc/cfg
// walls thread (best/worst quality, min/max qp allowed).
int rtcComputeCrDeltaq(const CrRefreshCarrier& cr, const RcControl& rc, const RcConfig& rcCfg, bool keyFrame,
                       int qindex, double rcf, std::uint64_t meDist, double rateRatio, int bitDepth) {
    // Get current estimated bits for given qindex, then target.
    const double baseBits = estimateBitsAtQindex(keyFrame, rc.minRefBaseQIdx, qindex, rcf, meDist, bitDepth);
    const double targetBits = rateRatio * baseBits;

    const int minQindex = (rateRatio < 1.0) ? qindex : rc.bestQuality;
    const int maxQindex = (rateRatio < 1.0) ? rc.worstQuality : qindex;

    const auto evalBlockBits = [&](int q) {
        return estimateBitsAtQindex(keyFrame, rc.minRefBaseQIdx, q, rcf, meDist, bitDepth);
    };

    // Find closest qindex to generate this size.
    int targetIndex = findClosestArg(targetBits, minQindex, maxQindex, evalBlockBits);

    targetIndex = clampQindex(rcCfg, targetIndex);
    return std::max(targetIndex - qindex, -cr.maxQdeltaPerc * qindex / 100);
}

// rtc_cyclic_refresh_compute_cr_qdeltas (rc_rtc_cbr.c:123-136): verbatim.
void rtcCyclicRefreshComputeCrQdeltas(CrRefreshCarrier& cr, const RcControl& rc, const RcConfig& rcCfg,
                                      bool keyFrame, int qindex, double rcf, int bitDepth) {
    cr.qindexDelta[0] = 0;
    cr.qindexDelta[1] = 0;
    cr.qindexDelta[2] = 0;
    if (cr.actualNumSeg1Sbs) {
        const double qdelta = std::min(4.0, cr.rateRatioQdelta);
        cr.qindexDelta[1] = rtcComputeCrDeltaq(cr, rc, rcCfg, keyFrame, qindex, rcf, cr.meDistortion[1], qdelta,
                                               bitDepth);
    }
    if (cr.actualNumSeg2Sbs) {
        const double qdelta = std::min(8.0, cr.rateRatioQdeltaSeg2);
        cr.qindexDelta[2] = rtcComputeCrDeltaq(cr, rc, rcCfg, keyFrame, qindex, rcf, cr.meDistortion[2], qdelta,
                                               bitDepth);
    }
}

// av1_estimate_frame_size (rc_rtc_cbr.c:138-163): verbatim; the CR
// weighting consumes the carrier's segment state.
int estimateFrameSize(const RcControl& rc, const RcConfig& rcCfg, const CrRefreshCarrier& cr, bool keyFrame,
                       int qindex, double rcf, int frameWidth, int frameHeight, std::uint16_t b64TotalCount,
                       bool calcSbQindex, int bitDepth) {
    double estimatedSize;
    if (cr.applyCyclicRefresh) {
        if (calcSbQindex) {
            rtcCyclicRefreshComputeCrQdeltas(const_cast<CrRefreshCarrier&>(cr), rc, rcCfg, keyFrame, qindex, rcf,
                                             bitDepth);
        }

        // Weight for non-base segments.
        const double w1 = (double)cr.actualNumSeg1Sbs / b64TotalCount;
        const double w2 = (double)cr.actualNumSeg2Sbs / b64TotalCount;

        // Take segment weighted average for estimated bits.
        estimatedSize =
            (1.0 - w1 - w2) * estimateBitsAtQindex(keyFrame, rc.minRefBaseQIdx, qindex, rcf, cr.meDistortion[0], bitDepth) +
            w1 * estimateBitsAtQindex(keyFrame, rc.minRefBaseQIdx, qindex + cr.qindexDelta[1], rcf, cr.meDistortion[1], bitDepth) +
            w2 * estimateBitsAtQindex(keyFrame, rc.minRefBaseQIdx, qindex + cr.qindexDelta[2], rcf, cr.meDistortion[2], bitDepth);
    } else {
        estimatedSize = estimateBitsAtQindex(keyFrame, rc.minRefBaseQIdx, qindex, rcf, rc.curAvgBaseMeDist, bitDepth);
    }

    // scale to resolution
    return (int)std::max(estimatedSize * frameWidth * frameHeight / 512, 1.0);
}

// normalize_factors (rc_rtc_cbr.c:175-184): verbatim (the reference calls
// it in-place; the pointers may alias).
void normalizeFactors(double* dst, const double* src, int iStart, int iEnd) {
    double sum = 0.0;
    for (int k = iStart; k < iEnd; k++) {
        sum += src[k] * (1 << std::max(k - iStart - 1, 0));
    }
    const double avgFactor = sum / (1 << std::max(iEnd - iStart - 1, 0));
    for (int k = iStart; k < iEnd; k++) {
        dst[k] = src[k] / avgFactor;
    }
}

// index2tl (rc_rtc_cbr.c:186-188): verbatim.
int index2tl(int index, int levels) {
    return index ? levels - getMsb(index ^ (index - 1)) : 0;
}

// calc_pframe_target_size (rc_rtc_cbr.c:190-269): verbatim; the
// pred_structure gate threads as randomAccess (RANDOM_ACCESS -> 0.5).
int calcPframeTargetSizeRtc(RcControl& rc, const RcConfig& rcCfg, const PcsCarrier& ppcs, bool randomAccess) {
    if (rc.rcMiniGopPos == (rc.miniQopSize - 1)) {
        double weights[kMaxTemporalLayers + 1] = {0};
        double rcfTlx[kMaxTemporalLayers + 1] = {0};

        // prepare weighted RCFs - core components of layer weights
        const int numLayers = rc.rcNumLayers;
        for (int k = 1; k < rc.miniQopSize + 1; k++) {
            const int kTl = index2tl(k - 1, numLayers - 1);
            rcfTlx[kTl + 1] += rc.rcfValues[k] / (1 << std::max(kTl - 1, 0));
        }

        if (ppcs.hierarchicalLevels == 0) {
            for (int k = 1; k < numLayers + 1; k++) {
                weights[k] = rcfTlx[k];
            }
        } else {
            normalizeFactors(rcfTlx, rcfTlx, 1, numLayers + 1);

            // Adaptive rcf_last + avg_frame_qindex + avg_zeromv model:
            const double rcfLast = rcfTlx[1 + numLayers - 1];
            const double avgQindex = rc.avgFrameQindex[1];
            const double avgZeromv = rc.avgFrameLowMotion;

            // Base layer weight is derived from encoding properties:
            const double w0 = -9.32 * rcfLast + 0.023 * avgQindex + 0.034 * avgZeromv + 8.14;

            // Saturating intermediate weights; generalizes to N layers
            // (k=1 is base, k=num_layers is top).
            const double amplitude = 0.81;
            const double rate = 0.83;

            // adjustment for bidirectional prediction efficiency
            const double scale = randomAccess ? 0.5 : 1.0;

            weights[1] = w0;
            for (int k = 2; k < numLayers + 1; k++) {
                const double amp = amplitude * (numLayers - k) / (numLayers - 1);
                const double wK = 1.0 + amp * (1.0 - std::exp(-rate * (std::max(w0, 1.0) - 1.0)));
                weights[k] = wK * scale;
            }
        }

        // Enforce w0 >= w1 >= ... >= wN (monotonically non-increasing)
        for (int k = numLayers; k >= 2; k--) {
            weights[k - 1] = std::max(weights[k - 1], weights[k]);
        }

        normalizeFactors(rc.targetSizeFactors, weights, 1, numLayers + 1);
    }

    double frameTarget = rc.avgFrameBandwidth;
    double bufferDiff = (double)rc.bufferLevel - rc.optimalBufferLevel;
    const double onePctBits = 1.0 + rc.optimalBufferLevel / 100.0;

    // temporal dependency and mode decision modulation
    const int virtualTl = index2tl(rc.rcMiniGopPos + 1, rc.rcNumLayers - 1);
    frameTarget *= rc.targetSizeFactors[virtualTl + 1];

    // buffer adjustment, estimate buffer level after this frame
    bufferDiff += frameTarget - rc.avgFrameBandwidth;
    if (bufferDiff > 0) {
        // Lower the target for this frame.
        const double pct = std::min(bufferDiff / onePctBits, (double)rcCfg.overShootPct);
        frameTarget *= 1.0 - pct / 200;
    } else if (rc.bufferLevel < rc.avgFrameBandwidth / 4) {
        // Increase the target for this frame, less aggressively
        const double pct = std::min(-bufferDiff / onePctBits, (double)rcCfg.underShootPct);
        frameTarget *= 1.0 + pct / 400;
    }

    return (int)frameTarget;
}

// cr_select_sbs (rc_rtc_cbr.c:272-298): verbatim; enc_ctx->cr_sb_index
// threads by reference (the persistent cycling index).
void crSelectSbs(CrRefreshCarrier& cr, std::uint32_t& crSbIndex, std::uint16_t sbsInFrame) {
    const int sbs = sbsInFrame;
    const int sbTarget = cr.percentRefresh * sbs / 100;

    if (sbTarget <= 0) {
        cr.sbStart = 0;
        cr.sbEnd = 0;
        return;
    }

    if ((int)crSbIndex >= sbs) {
        crSbIndex = 0;
    }

    cr.sbStart = crSbIndex;
    int sbEnd = crSbIndex + sbTarget;
    if (sbEnd >= sbs) {
        sbEnd -= sbs;
    }
    cr.sbEnd = (std::uint32_t)sbEnd;

    crSbIndex = sbEnd;
}

// rtc_cyclic_refresh_init (rc_rtc_cbr.c:300-360): verbatim;
// super_block_size threads (the != 64 gate); frame_is_leaf consumes
// ppcs.updateType.
void rtcCyclicRefreshInit(RcControl& rc, CrRefreshCarrier& cr, const PcsCarrier& ppcs, int rcMode,
                          int superBlockSize, std::uint32_t& crSbIndex, std::uint16_t sbsInFrame,
                          int bitDepth) {
    const bool isInterBaseLayer =
        ppcs.sliceType != kIslice && ppcs.temporalLayerIndex == 0 && !frameIsLeaf(ppcs.updateType);
    // Technically it could be used in VBR too (rc_rtc_cbr.c:306-308).
    cr.applyCyclicRefresh = (rcMode == kRcCbr && isInterBaseLayer) ? 1 : 0;

    if (superBlockSize != 64) {
        cr.applyCyclicRefresh = 0;
    }

    const int qpMinThresh = std::max(16, rc.bestQuality + 4);
    const int qpMaxThresh = 118 * kMaxQ >> 7;

    if (rc.avgFrameQindex[1] > qpMaxThresh) {
        cr.applyCyclicRefresh = 0;
    }

    if (rc.avgFrameQindex[1] < qpMinThresh) {
        cr.applyCyclicRefresh = 0;
    }

    if (rc.avgFrameLowMotion < 50) {
        cr.applyCyclicRefresh = 0;
    }

    cr.percentRefresh = 20;

    if (cr.percentRefresh <= 0) {
        cr.applyCyclicRefresh = 0;
    }

    if (!cr.applyCyclicRefresh) {
        return;
    }

    // Select SBs for refresh by cycling through the frame
    crSelectSbs(cr, crSbIndex, sbsInFrame);
    if (cr.sbStart == 0 && cr.sbEnd == 0) {
        cr.applyCyclicRefresh = 0;
        return;
    }

    // Quantizer-based multiplicative adjustment
    const double avgQ = convertQindexToQ(rc.avgFrameQindex[1], bitDepth);

    // these values depend on the R-Q model in av1_estimate_bits_at_qindex
    // (rc_rtc_cbr.c:350-355)
    const double rateRatioQdeltaBase = 2.7;
    const double rateRatioQdeltaScale = 170.0;
    const int rateBoostFac = 18;

    cr.maxQdeltaPerc = 60;
    cr.rateRatioQdelta = rateRatioQdeltaBase + avgQ / rateRatioQdeltaScale;
    cr.rateBoostFac = rateBoostFac;
}

// get_rcf_index (rc_rtc_cbr.c:362-368): verbatim.
int getRcfIndex(bool keyFrame, int rcMiniGopPos, int miniQopSize) {
    if (keyFrame) {
        return 0;
    }
    return ((rcMiniGopPos + 1) % miniQopSize) + 1;
}

// rtc_get_rate_correction_factor (rc_rtc_cbr.c:370-381): verbatim (NO
// fclamp on get - unlike the vbr-path getter).
double rtcGetRateCorrectionFactor(const RcControl& rc, const PcsCarrier& ppcs, int width, int height) {
    const double rcf = rc.rcfValues[getRcfIndex(ppcs.frameType == kKeyFrame, rc.rcMiniGopPos, rc.miniQopSize)];

    // Normalize RCF to account for the size-dependent scaling factor.
    const double resScale = (double)(ppcs.frameWidth * ppcs.frameHeight) / (width * height);

    return rcf * resScale;
}

// rtc_set_rate_correction_factor (rc_rtc_cbr.c:383-400): verbatim (the
// pessimistic reset loop when frames_since_key < mini_qop_size).
void rtcSetRateCorrectionFactor(RcControl& rc, const PcsCarrier& ppcs, double rcf, int width, int height) {
    // Normalize RCF to account for the size-dependent scaling factor.
    const double resScale = (double)(ppcs.frameWidth * ppcs.frameHeight) / (width * height);

    rcf = clip3(rcf, kMinBpbFactor, kMaxBpbFactor) / resScale;

    const int idx = getRcfIndex(ppcs.frameType == kKeyFrame, rc.rcMiniGopPos, rc.miniQopSize);
    rc.rcfValues[idx] = rcf;
    if (rc.framesSinceKey < rc.miniQopSize) {
        // Reset all factors pessimistically at start as initial values
        // could be off
        for (int i = 1; i < rc.miniQopSize + 1; ++i) {
            rc.rcfValues[i] = std::max(rcf, rc.rcfValues[i]);
        }
    }
}

// calculate_qindex (rc_rtc_cbr.c:402-457): verbatim; the ref-object wall
// threads through PcsCarrier; the unconditional cyclic-refresh setup call
// (:447) is the landed AQ4 body.
int calculateQindexRtc(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, CrRefreshCarrier& cr,
                       const MeStatCarrier& me, std::uint32_t& crSbIndex, std::uint16_t sbsInFrame,
                       int superBlockSize, int intraPeriodLength, bool randomAccess) {
    int minQindex = rc.bestQuality;
    int maxQindex = rc.worstQuality;
    const int vbvBudget = (int)(rc.maximumBufferSize - rc.bufferLevel + rc.avgFrameBandwidth);
    int maxSize = std::min(rc.maxFrameBandwidth, vbvBudget);
    const int minSize = std::max(rc.avgFrameBandwidth >> 4, kFrameOverheadBits);

    const bool keyFrame = frameIsIntraOnly(ppcs.frameType);
    if (keyFrame) {
        rc.framesToKey = intraPeriodLength + 1;

        ppcs.baseFrameTarget = (int)(rc.avgFrameBandwidth * rc.targetSizeFactors[0]);

        if (rcCfg.maxIntraBitratePct && rcCfg.mode == kRcCbr) {
            const int maxi = rc.avgFrameBandwidth * rcCfg.maxIntraBitratePct / 100;
            maxSize = std::min(maxSize, maxi);
        }
    } else {
        rc.minRefBaseQIdx = ppcs.ref0BaseQIdx;
        if (ppcs.refList1CountTry > 0) {
            rc.minRefBaseQIdx = std::min(rc.minRefBaseQIdx, ppcs.ref1BaseQIdx);
        }

        if (ppcs.ref0SliceType == kIslice) {
            minQindex = std::max(minQindex, rc.minRefBaseQIdx - 1 * 4);
        } else {
            const bool isHigherLayer =
                ppcs.ref0TmpLayer < ppcs.temporalLayerIndex && (ppcs.hierarchicalLevels != 0);
            const int minLimit = isHigherLayer ? 0 : 4;
            const int maxLimit = isHigherLayer ? 32 : 16;
            minQindex = std::max(minQindex, rc.minRefBaseQIdx - minLimit * 4);
            maxQindex = std::min(maxQindex, rc.minRefBaseQIdx + maxLimit * 4);
        }
        ppcs.baseFrameTarget = calcPframeTargetSizeRtc(rc, rcCfg, ppcs, randomAccess);

        if (rcCfg.maxInterBitratePct && rcCfg.mode == kRcCbr) {
            const int maxp = rc.avgFrameBandwidth * rcCfg.maxInterBitratePct / 100;
            maxSize = std::min(maxSize, maxp);
        }
    }
    ppcs.baseFrameTarget = std::max(std::min(ppcs.baseFrameTarget, maxSize), minSize);
    ppcs.thisFrameTarget = ppcs.baseFrameTarget;

    rtcCyclicRefreshInit(rc, cr, ppcs, rcCfg.mode, superBlockSize, crSbIndex, sbsInFrame, ppcs.encoderBitDepth);
    cyclicRefreshSetup(cr, me);

    const int width = ppcs.frameWidth;
    const int height = ppcs.frameHeight;
    const double rcf = rtcGetRateCorrectionFactor(rc, ppcs, width, height);

    const auto evalFrameSize = [&](int q) {
        return estimateFrameSize(rc, rcCfg, cr, keyFrame, q, rcf, width, height, me.b64TotalCount, true,
                                 ppcs.encoderBitDepth);
    };

    const int qindex = findClosestArg(ppcs.thisFrameTarget, minQindex, maxQindex, evalFrameSize);
    return clampQindex(rcCfg, qindex);
}

// ---- RC2c Wave C2 (RTC-series): the driver family ----

// ROUND_POWER_OF_TWO (definitions.h:457): verbatim.
std::int64_t roundPowerOfTwo(std::int64_t value, int n) {
    return (value + (((std::int64_t)1 << n) >> 1)) >> n;
}

// av1_rc_update_framerate (pass2_strategy.c:880-898) folded into rcInit:
// MAX_MB_RATE 250, MAXRATE_1080P 2025000 (:877-878).
// svt_av1_rc_init (rc_process.c:498-536): verbatim; the scs walls thread
// (the new_framerate mirror is read by the update_framerate helper).
void rcInit(RcControl& rc, const RcConfig& rcCfg, double& newFramerate, int frameRateNumerator,
            int frameRateDenominator, int hierarchicalLevels, std::int64_t targetBitRate, int numMbs,
            int vbrmaxSection) {
    int i;
    if (rcCfg.mode == kRcCbr) {
        rc.avgFrameQindex[0] = rcCfg.worstAllowedQ;
        rc.avgFrameQindex[1] = rcCfg.worstAllowedQ;
        rc.lastQ[0] = rcCfg.worstAllowedQ;
        rc.lastQ[1] = rcCfg.worstAllowedQ;
    } else {
        rc.avgFrameQindex[0] = (rcCfg.worstAllowedQ + rcCfg.bestAllowedQ) / 2;
        rc.avgFrameQindex[1] = (rcCfg.worstAllowedQ + rcCfg.bestAllowedQ) / 2;
        rc.lastQ[0] = (rcCfg.worstAllowedQ + rcCfg.bestAllowedQ) / 2;
        rc.lastQ[1] = (rcCfg.worstAllowedQ + rcCfg.bestAllowedQ) / 2;
    }
    rc.bufferLevel = rc.startingBufferLevel;
    rc.bitsOffTarget = rc.startingBufferLevel;

    rc.rollingTargetBits = rc.avgFrameBandwidth;
    rc.rollingActualBits = rc.avgFrameBandwidth;
    rc.totalActualBits = 0;
    rc.totalTargetBits = 0;

    rc.framesSinceKey = 8;  // Sensible default for first frame.
    rc.framesSinceCdfUpdate = 0;
    rc.thisKeyFrameForced = 0;
    for (i = 0; i < kMaxTemporalLayers + 1; ++i) {
        rc.rateCorrectionFactors[i] = 0.7;
    }
    if (rcCfg.mode != kRcCbr) {
        rc.rateCorrectionFactors[kKfStd] = 1.0;
    }
    rc.baselineGfInterval = 1 << hierarchicalLevels;

    // Set absolute upper and lower quality limits
    rc.worstQuality = rcCfg.worstAllowedQ;
    rc.bestQuality = rcCfg.bestAllowedQ;
    if (rcCfg.mode != kRcQ) {
        const double frameRate = (double)frameRateNumerator / (double)frameRateDenominator;
        // svt_av1_new_framerate (pass2_strategy.c:901-904): verbatim.
        newFramerate = frameRate < 0.1 ? 30 : frameRate;
        // av1_rc_update_framerate (pass2_strategy.c:880-898): verbatim.
        rc.avgFrameBandwidth = (int)(targetBitRate / newFramerate);
        std::int64_t vbrMaxBits =
            (std::int64_t)rc.avgFrameBandwidth * vbrmaxSection / 100;
        vbrMaxBits = std::min(vbrMaxBits, (std::int64_t)INT_MAX);
        const int mbsFrames = numMbs * 250;  // MAX_MB_RATE
        rc.maxFrameBandwidth =
            (int)std::max(std::max((std::int64_t)mbsFrames, (std::int64_t)2025000), vbrMaxBits);  // MAXRATE_1080P
    }
    // current and previous average base layer ME distortion
    rc.curAvgBaseMeDist = 0;
    rc.prevAvgBaseMeDist = 0;
    rc.avgFrameLowMotion = 0;
}

// svt_av1_rc_calc_qindex_rtc_cbr (rc_rtc_cbr.c:459-549): verbatim; the
// resize gate and the pred-structure walls thread as booleans.
void calcQindexRtcCbr(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, CrRefreshCarrier& cr,
                      const MeStatCarrier& me, std::uint32_t& crSbIndex, std::uint16_t sbsInFrame,
                      bool resizeDynamic, bool singlePass, bool lowDelay, bool randomAccess,
                      ResizePendingCarrier& pending, double& newFramerate) {
    const bool fullUpdate = ppcs.pictureNumber == 0 || ppcs.seqParamChanged;
    const bool softUpdate = ppcs.bitrateChanged || ppcs.frameRateChanged;
    if (fullUpdate || softUpdate) {
        // Use per-PCS runtime rate values (rc_rtc_cbr.c:469-487): the
        // INVERSE leaky-bucket conversion to the classic bucket.
        const std::int64_t bandwidth = ppcs.targetBitRate;
        const std::int64_t starting = rcCfg.startingBufferLevelMs;
        const std::int64_t optimal = rcCfg.optimalBufferLevelMs;
        const std::int64_t maximum = rcCfg.maximumBufferSizeMs;

        rc.startingBufferLevel = starting * bandwidth / 1000;
        rc.optimalBufferLevel = (maximum - optimal) * bandwidth / 1000;
        rc.maximumBufferSize = maximum * bandwidth / 1000;

        if (fullUpdate) {
            // First frame: full initialization
            rcInit(rc, rcCfg, newFramerate, ppcs.frameRateNumerator, ppcs.frameRateDenominator,
                   ppcs.hierarchicalLevels, ppcs.targetBitRate, ppcs.numMbs, ppcs.vbrmaxSection);

            // d) invert current buffer level
            rc.bufferLevel = (maximum - starting) * bandwidth / 1000;

            // flat uses virtual 3-layer RC model for adaptive bit
            // distribution
            rc.rcNumLayers = ppcs.hierarchicalLevels == 0 ? 3 : ppcs.hierarchicalLevels + 1;
            rc.rcMiniGopPos = 0;
            const int numLayers = rc.rcNumLayers;
            for (int k = 0; k < numLayers + 1; k++) {
                rc.targetSizeFactors[k] = 1.0;  // flat at start
            }
            rc.miniQopSize = 1 << (numLayers - 1);
            for (int k = 0; k < rc.miniQopSize + 1; k++) {
                rc.rcfValues[k] = 0.7;
                rc.rcfKalmanP[k] = 1.0;  // high initial uncertainty
                rc.rcfKalmanR[k] = 0.08;
            }
            if (rcCfg.mode == kRcCbr) {
                // just to match existent CBR
                rc.targetSizeFactors[0] = rc.startingBufferLevel / (2.0 * rc.avgFrameBandwidth);
            } else {
                // TODO: VBR
                rc.targetSizeFactors[0] = 10;
            }
        } else {
            // Bitrate change: incremental update preserving learned RC
            // state. Recompute frame bandwidth from runtime rate values.
            double framerate = (double)ppcs.frameRateNumerator / (double)ppcs.frameRateDenominator;
            if (framerate < 0.1) {
                framerate = 30.0;
            }
            rc.avgFrameBandwidth = (int)(bandwidth / framerate);
            rc.maxFrameBandwidth = std::max(rc.avgFrameBandwidth, rc.maxFrameBandwidth);
        }
    }

    // Dynamic resolution resize (parity with the libaom RT path).
    if (resizeDynamic && singlePass && lowDelay) {
        dynamicResizeDecision(rc, rcCfg, ppcs, newFramerate, false, 0, 0, 0, pending);
    }

    const int qindex = calculateQindexRtc(rc, rcCfg, ppcs, cr, me, crSbIndex, sbsInFrame, 64,
                                          32 /*intra_period_length*/, randomAccess);

    if (cr.applyCyclicRefresh) {
        // compute CR qdeltas with final qindex
        const int width = ppcs.frameWidth;
        const int height = ppcs.frameHeight;
        const double rcf = rtcGetRateCorrectionFactor(rc, ppcs, width, height);
        rtcCyclicRefreshComputeCrQdeltas(cr, rc, rcCfg, ppcs.frameType == kKeyFrame, qindex, rcf,
                                         ppcs.encoderBitDepth);
    }

    ppcs.baseQIdx = qindex;
}

// rtc_update_rate_correction_factors (rc_rtc_cbr.c:551-609): verbatim;
// projected_frame_size threads (ppcs->projected_frame_size); the Kalman
// filter on the log-rcf state.
void rtcUpdateRateCorrectionFactors(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                                    const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int bitDepth) {
    const int width = ppcs.frameWidth;
    const int height = ppcs.frameHeight;
    const int baseQIdx = ppcs.baseQIdx;
    const double rcf = rtcGetRateCorrectionFactor(rc, ppcs, width, height);

    // Do not update the rate factors for arf overlay frames.
    if (ppcs.isOverlay) {
        return;
    }

    if (ppcs.frameType != kKeyFrame) {
        // Do not update the rate factors for repeated pictures
        if (rc.curAvgBaseMeDist == 0) {
            return;
        }
    }

    // Work out how big we would have expected the frame to be at this Q
    // given the current correction factor.
    const int estimatedSize = estimateFrameSize(rc, rcCfg, cr, ppcs.frameType == kKeyFrame, baseQIdx, rcf, width,
                                                height, b64TotalCount, false, bitDepth);

    // Work out a size correction factor.
    double correctionFactor = 1.0 * ppcs.projectedFrameSize / estimatedSize;

    // Clamp correction factor to prevent anything too extreme
    correctionFactor = std::max(correctionFactor, 0.25);
    correctionFactor = std::min(correctionFactor, 4.0);

    // Kalman filter update for RCF.
    constexpr double kQ = 0.04;
    constexpr double kRMin = 0.04;  // floor to prevent over-reaction

    const int k = getRcfIndex(ppcs.frameType == kKeyFrame, rc.rcMiniGopPos, rc.miniQopSize);

    // Innovation in log domain
    const double innovation = std::log(correctionFactor);

    // Adaptive R: track EMA of squared innovations as measurement noise
    rc.rcfKalmanR[k] += 0.05 * (innovation * innovation - rc.rcfKalmanR[k]);
    const double r = std::max(kRMin, rc.rcfKalmanR[k]);

    // Predict step: P increases by process noise
    const double p = rc.rcfKalmanP[k] + kQ;
    // Update step: Kalman gain
    const double gain = p / (p + r);
    // Update state: log(rcf) += K * innovation -> rcf *= exp(K * innovation)
    double newRcf = rcf * std::exp(gain * innovation);
    // Update estimation variance
    rc.rcfKalmanP[k] = (1.0 - gain) * p;

    rtcSetRateCorrectionFactor(rc, ppcs, newRcf, width, height);
}

// rtc_update_buffer_level (rc_rtc_cbr.c:615-626): verbatim (the INVERTED
// leaky bucket - no upper clip, floored at 0).
void rtcUpdateBufferLevel(RcControl& rc, const PcsCarrier& ppcs, int encodedFrameSize) {
    rc.bufferLevel += encodedFrameSize;
    if (ppcs.showableFrame) {
        rc.bufferLevel -= rc.avgFrameBandwidth;
    }
    rc.bufferLevel = std::max((std::int64_t)0, rc.bufferLevel);
}

// svt_av1_rc_recode_decision_rtc_cbr (rc_rtc_cbr.c:630-689): verbatim.
bool recodeDecisionRtcCbr(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, const CrRefreshCarrier& cr,
                          std::uint16_t b64TotalCount, int bitDepth) {
    // Prevent re-entry: only one recode pass
    if (ppcs.loopCount > 0) {
        return false;
    }

    // Can't reduce frame size if already on worst quality
    if (ppcs.baseQIdx >= rc.worstQuality) {
        return false;
    }

    int projectedFrameSize = (int)roundPowerOfTwo((std::int64_t)ppcs.pcsTotalRate, 9 /*AV1_PROB_COST_SHIFT*/);
    projectedFrameSize += (ppcs.frameType == kKeyFrame) ? 13 : 0;

    std::int64_t maxFrameSize = INT64_MAX;
    const int maxPct = frameIsIntraOnly(ppcs.frameType) ? rcCfg.maxIntraBitratePct : rcCfg.maxInterBitratePct;
    if (rcCfg.mode == kRcCbr && maxPct > 0) {
        maxFrameSize = (std::int64_t)rc.avgFrameBandwidth * maxPct / 100;
    }

    // Project VBV buffer after this frame
    const std::int64_t projectedBuffer = rc.bufferLevel + projectedFrameSize - rc.avgFrameBandwidth;
    if (projectedBuffer <= rc.maximumBufferSize && projectedFrameSize <= maxFrameSize) {
        return false;
    }

    int newQIdx = rc.worstQuality;

    // Frame would overflow the VBV and/or the frame cap. Compute target
    // size that fits.
    const std::int64_t targetSize =
        std::min(maxFrameSize, rc.maximumBufferSize - rc.bufferLevel + rc.avgFrameBandwidth);
    if (targetSize >= kFrameOverheadBits) {
        const int width = ppcs.frameWidth;
        const int height = ppcs.frameHeight;
        double rcf = rtcGetRateCorrectionFactor(rc, ppcs, width, height);

        // Correct RCF based on actual vs estimated size ratio
        const int baseQIdx = ppcs.baseQIdx;
        const int estimatedSize =
            estimateFrameSize(rc, rcCfg, cr, ppcs.frameType == kKeyFrame, baseQIdx, rcf, width, height,
                              b64TotalCount, false, bitDepth);
        const double correction = (double)projectedFrameSize / estimatedSize;
        rcf *= correction;

        const auto evalFrameSize = [&](int q) {
            return estimateFrameSize(rc, rcCfg, cr, ppcs.frameType == kKeyFrame, q, rcf, width, height,
                                     b64TotalCount, false, bitDepth);
        };
        newQIdx = findClosestArg(static_cast<double>(targetSize), rc.bestQuality, rc.worstQuality, evalFrameSize);

        // New QP must be strictly higher than original, otherwise recode
        // is pointless
        newQIdx = std::max(baseQIdx + 4, newQIdx);
        newQIdx = clampQindex(rcCfg, newQIdx);
    }

    // Store new qindex for recode
    ppcs.baseQIdx = newQIdx;

    return true;
}

// svt_av1_rc_postencode_update_rtc_cbr (rc_rtc_cbr.c:691-729): verbatim;
// the resize_mode == RESIZE_DYNAMIC gate threads as resizeDynamic.
void postencodeUpdateRtcCbr(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                            const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int bitDepth,
                            bool resizeDynamic) {
    // Update rate control heuristics
    ppcs.projectedFrameSize = (int)ppcs.totalNumBits;

    // Post encode loop adjustment of Q prediction.
    rtcUpdateRateCorrectionFactors(rc, rcCfg, ppcs, cr, b64TotalCount, bitDepth);

    rtcUpdateBufferLevel(rc, ppcs, ppcs.projectedFrameSize);

    const int qindex = ppcs.baseQIdx;

    if (ppcs.frameType == kKeyFrame) {
        rc.avgFrameQindex[0] = (int)roundPowerOfTwo(3 * rc.avgFrameQindex[0] + qindex, 2);

        rc.framesSinceKey = 0;
        rc.framesSinceCdfUpdate = 0;
        rc.rcMiniGopPos = 0;
    } else if (!ppcs.isOverlay) {
        rc.avgFrameQindex[1] = (int)roundPowerOfTwo(3 * rc.avgFrameQindex[1] + qindex, 2);
        // Maintain last_q for the dynamic-resize decision; the RTC path
        // otherwise leaves it stale (rc_rtc_cbr.c:713-719).
        if (resizeDynamic) {
            rc.lastQ[1] = qindex;
        }

        const int avgCntZeromv = ppcs.avgCntZeromv;
        if (rc.avgFrameLowMotion == 0) {
            rc.avgFrameLowMotion = avgCntZeromv;
        } else {
            rc.avgFrameLowMotion = (int)roundPowerOfTwo(3 * rc.avgFrameLowMotion + avgCntZeromv, 2);
        }
        rc.rcMiniGopPos = (rc.rcMiniGopPos + 1) % rc.miniQopSize;
    }
}

// ---- RC2 Wave D3 (the vbr updater + the postencode pair + the regulated
// pair): rc_vbr_cbr.c :1349-:1472 / :1495-:1629 / :1720-:1752 ----

// av1_estimate_bits_at_q (rc_vbr_cbr.c:1349-1353): verbatim.
int estimateBitsAtQ(int frameType, int q, int mbs, double correctionFactor, int bitDepth,
                    bool isScreenContent) {
    const int bpm = rcBitsPerMb(frameType, q, correctionFactor, bitDepth, isScreenContent ? 1 : 0);
    return std::max(kFrameOverheadBits,
                    (int)(((std::uint64_t)bpm * (std::uint64_t)mbs) >> kBperMbNormbits));
}

// av1_rc_update_rate_correction_factors (rc_vbr_cbr.c:1355-1472): verbatim.
void rcUpdateRateCorrectionFactors(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                                   const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int width,
                                   int height, int bitDepth) {
    const int frameType = ppcs.frameType;
    const int baseQIdx = ppcs.baseQIdx;
    int correctionFactor = 100;
    double rateCorrectionFactor = getRateCorrectionFactor(rc, rcCfg, ppcs, width, height);
    double adjustmentLimit = 0.75;
    const int MBs = ((width + 15) / 16) * ((height + 15) / 16);

    // Do not update the rate factors for arf overlay frames.
    if (ppcs.isOverlay) {
        return;
    }
    int projectedSizeBasedOnQ = 0;
    if (cr.applyCyclicRefresh) {
        // Weight for non-base segments.
        const double weightSegment1 = (double)cr.actualNumSeg1Sbs / b64TotalCount;
        const double weightSegment2 = (double)cr.actualNumSeg2Sbs / b64TotalCount;

        // Take segment weighted average for estimated bits.
        projectedSizeBasedOnQ = (int)std::round(
            (1.0 - weightSegment1 - weightSegment2) *
                    estimateBitsAtQ(frameType, baseQIdx, MBs, rateCorrectionFactor, bitDepth,
                                    ppcs.scClass1) +
                weightSegment1 * estimateBitsAtQ(frameType, baseQIdx + cr.qindexDelta[1], MBs,
                                                 rateCorrectionFactor, bitDepth, ppcs.scClass1) +
                weightSegment2 * estimateBitsAtQ(frameType, baseQIdx + cr.qindexDelta[2], MBs,
                                                 rateCorrectionFactor, bitDepth, ppcs.scClass1));
    } else {
        projectedSizeBasedOnQ =
            estimateBitsAtQ(frameType, baseQIdx, MBs, rateCorrectionFactor, bitDepth, ppcs.scClass1);
    }
    // Work out a size correction factor.
    if (projectedSizeBasedOnQ > kFrameOverheadBits) {
        correctionFactor = (int)(100 * (std::int64_t)ppcs.projectedFrameSize / projectedSizeBasedOnQ);
    }
    // Clamp correction factor to prevent anything too extreme
    correctionFactor = std::max(correctionFactor, 25);
    rc.q2Frame = rc.q1Frame;
    rc.q1Frame = baseQIdx;
    rc.rc2Frame = rc.rc1Frame;
    if (correctionFactor > 110) {
        rc.rc1Frame = -1;
    } else if (correctionFactor < 90) {
        rc.rc1Frame = 1;
    } else {
        rc.rc1Frame = 0;
    }
    // Decide how heavily to dampen the adjustment
    if (rcCfg.mode == kRcCbr) {
        if (correctionFactor > 0) {
            if (ppcs.scClass1) {
                adjustmentLimit =
                    0.25 + 0.5 * std::min(0.5, std::fabs(std::log10(0.01 * correctionFactor)));
            } else {
                adjustmentLimit =
                    0.25 + 0.75 * std::min(0.5, std::fabs(std::log10(0.01 * correctionFactor)));
            }
        } else {
            adjustmentLimit = 0.75;
        }
    } else {
        if (correctionFactor > 0) {
            adjustmentLimit = 0.25 + 0.5 * std::min(1.0, std::fabs(std::log10(0.01 * correctionFactor)));
        } else {
            adjustmentLimit = 0.75;
        }
    }
    // Adjustment to delta Q and number of blocks updated in cyclic refresh
    // based on over or under shoot of target in current frame.
    if (cr.applyCyclicRefresh) {
        if (correctionFactor > 125) {
            rc.percentRefreshAdjustment = std::max(rc.percentRefreshAdjustment - 1, -5);
            rc.rateRatioQdeltaAdjustment = std::max(rc.rateRatioQdeltaAdjustment - 0.05, -0.0);
        } else if (correctionFactor < 50) {
            rc.percentRefreshAdjustment = std::min(rc.percentRefreshAdjustment + 1, 5);
            rc.rateRatioQdeltaAdjustment = std::min(rc.rateRatioQdeltaAdjustment + 0.05, 0.25);
        }
    }
    if (correctionFactor > 101) {
        // We are not already at the worst allowable quality
        correctionFactor = (int)(100 + ((correctionFactor - 100) * adjustmentLimit));
        rateCorrectionFactor = rateCorrectionFactor * correctionFactor / 100;
        // Keep rate_correction_factor within limits
        if (rateCorrectionFactor > kMaxBpbFactor) {
            rateCorrectionFactor = kMaxBpbFactor;
        }
    } else if (correctionFactor < 99) {
        // We are not already at the best allowable quality
        double tmpCorrFac = 100 / (double)correctionFactor;
        tmpCorrFac = (1.0 + ((tmpCorrFac - 1.0) * adjustmentLimit));
        tmpCorrFac = 1.0 / tmpCorrFac;
        correctionFactor = (int)(100 * tmpCorrFac);
        rateCorrectionFactor = rateCorrectionFactor * correctionFactor / 100;

        // Keep rate_correction_factor within limits
        if (rateCorrectionFactor < kMinBpbFactor) {
            rateCorrectionFactor = kMinBpbFactor;
        }
    }

    setRateCorrectionFactor(rc, rcCfg, ppcs, rateCorrectionFactor, width, height);
}

// svt_av1_rc_postencode_update_gop_const (rc_vbr_cbr.c:1495-1561): verbatim;
// the rolling/total bits go to the interval-param carrier; no low-motion EMA.
void postencodeUpdateGopConst(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                              const CrRefreshCarrier& cr, RcIntervalParamCarrier& rcParam,
                              std::uint16_t b64TotalCount, int bitDepth, int& frameUpdated) {
    const int width = ppcs.frameWidth;
    const int height = ppcs.frameHeight;
    const bool isIntrnlArf = ppcs.updateType == kSvtAv1IntnlArfUpdate;

    // Update rate control heuristics
    ppcs.projectedFrameSize = (int)ppcs.totalNumBits;
    // Post encode loop adjustment of Q prediction.
    rcUpdateRateCorrectionFactors(rc, rcCfg, ppcs, cr, b64TotalCount, width, height, bitDepth);

    // Keep a record of last Q and ambient average Q.
    const int qindex = ppcs.baseQIdx;
    if (ppcs.frameType == kKeyFrame) {
        rc.avgFrameQindex[0] = (int)roundPowerOfTwo(3 * rc.avgFrameQindex[0] + qindex, 2);
        rc.lastQ[0] = (int)convertQindexToQ(qindex, bitDepth);
        frameUpdated = 0;
    } else {
        frameUpdated = frameUpdated + 1;
        if (!ppcs.isOverlay &&
            !(ppcs.updateType == kSvtAv1GfUpdate || ppcs.updateType == kSvtAv1ArfUpdate || isIntrnlArf)) {
            rc.avgFrameQindex[1] = (int)roundPowerOfTwo(3 * rc.avgFrameQindex[1] + qindex, 2);
            rc.lastQ[1] = (int)convertQindexToQ(qindex, bitDepth);
        }
    }

    // Keep record of last boosted (KF/GF/ARF) Q value.
    if (qindex < rc.lastBoostedQindex || ppcs.frameType == kKeyFrame ||
        (!rc.constrainedGfGroup &&
         (ppcs.updateType == kSvtAv1ArfUpdate || isIntrnlArf ||
          (ppcs.updateType == kSvtAv1GfUpdate && !ppcs.isOverlay)))) {
        rc.lastBoostedQindex = qindex;
    }
    updateBufferLevel(rc, ppcs, ppcs.projectedFrameSize);
    rc.prevAvgFrameBandwidth = rc.avgFrameBandwidth;

    // Rolling monitors of whether we are over or underspending used to help
    // regulate min and Max Q in two pass.
    if (ppcs.frameType != kKeyFrame) {
        rcParam.rollingTargetBits =
            (int)roundPowerOfTwo((std::int64_t)rcParam.rollingTargetBits * 3 + ppcs.thisFrameTarget, 2);
        rcParam.rollingActualBits = (int)roundPowerOfTwo(
            (std::int64_t)rcParam.rollingActualBits * 3 + ppcs.projectedFrameSize, 2);
    }

    // Actual bits spent
    rcParam.totalActualBits += ppcs.projectedFrameSize;
    rcParam.totalTargetBits += ppcs.showableFrame ? rc.avgFrameBandwidth : 0;

    if (ppcs.frameType == kKeyFrame) {
        rc.framesSinceKey = 0;
        rc.framesSinceCdfUpdate = 0;
    }
}

// svt_av1_rc_postencode_update (rc_vbr_cbr.c:1563-1629): verbatim; the
// low-motion EMA sits OUTSIDE the leaf exclusion (:1618-1620).
void postencodeUpdate(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, const CrRefreshCarrier& cr,
                      std::uint16_t b64TotalCount, int bitDepth, int& frameUpdated) {
    const int width = ppcs.frameWidth;
    const int height = ppcs.frameHeight;
    const bool isIntrnlArf = ppcs.updateType == kSvtAv1IntnlArfUpdate;

    // Update rate control heuristics
    ppcs.projectedFrameSize = (int)ppcs.totalNumBits;
    // Post encode loop adjustment of Q prediction.
    rcUpdateRateCorrectionFactors(rc, rcCfg, ppcs, cr, b64TotalCount, width, height, bitDepth);

    // Keep a record of last Q and ambient average Q.
    const int qindex = ppcs.baseQIdx;
    if (ppcs.frameType == kKeyFrame) {
        rc.avgFrameQindex[0] = (int)roundPowerOfTwo(3 * rc.avgFrameQindex[0] + qindex, 2);
        rc.lastQ[0] = (int)convertQindexToQ(qindex, bitDepth);
        frameUpdated = 0;
    } else {
        frameUpdated = frameUpdated + 1;
        if (!ppcs.isOverlay &&
            !(ppcs.updateType == kSvtAv1GfUpdate || ppcs.updateType == kSvtAv1ArfUpdate || isIntrnlArf)) {
            rc.avgFrameQindex[1] = (int)roundPowerOfTwo(3 * rc.avgFrameQindex[1] + qindex, 2);
            rc.lastQ[1] = (int)convertQindexToQ(qindex, bitDepth);
        }
    }

    // Keep record of last boosted (KF/GF/ARF) Q value.
    if (qindex < rc.lastBoostedQindex || ppcs.frameType == kKeyFrame ||
        (!rc.constrainedGfGroup &&
         (ppcs.updateType == kSvtAv1ArfUpdate || isIntrnlArf ||
          (ppcs.updateType == kSvtAv1GfUpdate && !ppcs.isOverlay)))) {
        rc.lastBoostedQindex = qindex;
    }
    updateBufferLevel(rc, ppcs, ppcs.projectedFrameSize);
    rc.prevAvgFrameBandwidth = rc.avgFrameBandwidth;

    // Rolling monitors of whether we are over or underspending used to help
    // regulate min and Max Q in two pass.
    if (ppcs.frameType != kKeyFrame) {
        rc.rollingTargetBits =
            (int)roundPowerOfTwo((std::int64_t)rc.rollingTargetBits * 3 + ppcs.thisFrameTarget, 2);
        rc.rollingActualBits = (int)roundPowerOfTwo(
            (std::int64_t)rc.rollingActualBits * 3 + ppcs.projectedFrameSize, 2);
    }
    rc.avgFrameLowMotion = (rc.avgFrameLowMotion == 0)
        ? ppcs.avgCntZeromv
        : (int)((3 * rc.avgFrameLowMotion + ppcs.avgCntZeromv) / 4);
    // Actual bits spent
    rc.totalActualBits += ppcs.projectedFrameSize;
    rc.totalTargetBits += ppcs.showableFrame ? rc.avgFrameBandwidth : 0;

    if (ppcs.frameType == kKeyFrame) {
        rc.framesSinceKey = 0;
        rc.framesSinceCdfUpdate = 0;
    }
}

// get_regulated_q_overshoot (rc_vbr_cbr.c:1720-1735): verbatim.
int getRegulatedQOvershoot(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                           const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int qLow, int qHigh,
                           int topIndex, int bottomIndex, int bitDepth) {
    const int width = ppcs.frameWidth;
    const int height = ppcs.frameHeight;

    rcUpdateRateCorrectionFactors(rc, rcCfg, ppcs, cr, b64TotalCount, width, height, bitDepth);

    int qRegulated = av1RcRegulateQ(rc, rcCfg, ppcs, bottomIndex, std::max(qHigh, topIndex), width, height);
    int retries = 0;
    while (qRegulated < qLow && retries < 10) {
        rcUpdateRateCorrectionFactors(rc, rcCfg, ppcs, cr, b64TotalCount, width, height, bitDepth);
        qRegulated = av1RcRegulateQ(rc, rcCfg, ppcs, bottomIndex, std::max(qHigh, topIndex), width, height);
        retries++;
    }
    return qRegulated;
}

// get_regulated_q_undershoot (rc_vbr_cbr.c:1738-1752): verbatim.
int getRegulatedQUndershoot(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                            const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int qHigh, int topIndex,
                            int bottomIndex, int bitDepth) {
    const int width = ppcs.frameWidth;
    const int height = ppcs.frameHeight;

    rcUpdateRateCorrectionFactors(rc, rcCfg, ppcs, cr, b64TotalCount, width, height, bitDepth);
    int qRegulated = av1RcRegulateQ(rc, rcCfg, ppcs, bottomIndex, topIndex, width, height);

    int retries = 0;
    while (qRegulated > qHigh && retries < 10) {
        rcUpdateRateCorrectionFactors(rc, rcCfg, ppcs, cr, b64TotalCount, width, height, bitDepth);
        qRegulated = av1RcRegulateQ(rc, rcCfg, ppcs, bottomIndex, topIndex, width, height);
        retries++;
    }
    return qRegulated;
}

// ---- RC2 Wave D4: the vbr cyclic-refresh trio (rc_vbr_cbr.c :895-:998) ----

// cyclic_refresh_init (rc_vbr_cbr.c:895-972): verbatim.
void cyclicRefreshInit(RcControl& rc, CrRefreshCarrier& cr, const PcsCarrier& ppcs, int superBlockSize,
                       std::uint16_t sbTotalCount, std::uint32_t& crSbEnd, int hierarchicalLevels) {
    // Cases to reset the cyclic refresh adjustment parameters.
    if (ppcs.sliceType == kIslice) {
        rc.percentRefreshAdjustment = 5;
        rc.rateRatioQdeltaAdjustment = 0.25;
    }

    cr.percentRefresh = 20 + rc.percentRefreshAdjustment;

    if (ppcs.scClass1) {
        cr.percentRefresh += 5;
    }

    cr.applyCyclicRefresh = (ppcs.sliceType != kIslice && ppcs.temporalLayerIndex == 0) ? 1 : 0;

    if (superBlockSize != 64) {
        cr.applyCyclicRefresh = 0;
    }

    const int qpThresh = std::max(16, rc.bestQuality + 4);
    const int qpMaxThresh = 118 * kMaxQ >> 7;

    if (rc.avgFrameQindex[1] > qpMaxThresh) {
        cr.applyCyclicRefresh = 0;
    }

    if (rc.avgFrameQindex[1] < qpThresh) {
        cr.applyCyclicRefresh = 0;
    }

    if (rc.avgFrameLowMotion && rc.avgFrameLowMotion < 50) {
        cr.applyCyclicRefresh = 0;
    }

    if (cr.percentRefresh <= 0) {
        cr.applyCyclicRefresh = 0;
    }

    if (!cr.applyCyclicRefresh) {
        return;
    }

    cr.sbStart = crSbEnd;
    cr.sbEnd = std::min(cr.sbStart + (std::uint32_t)sbTotalCount * cr.percentRefresh / 100,
                        (std::uint32_t)sbTotalCount);
    crSbEnd = cr.sbEnd >= sbTotalCount ? 0 : cr.sbEnd;

    // Use larger delta - qp(increase rate_ratio_qdelta) for first few(~4)
    // periods of the refresh cycle, after a key frame.
    cr.maxQdeltaPerc = 60;

    if (!ppcs.scClass1) {
        cr.rateRatioQdelta =
            (rc.framesSinceKey < 4 * (1 << hierarchicalLevels) * 100 / cr.percentRefresh) ? 1.50 : 1.15;
        cr.rateRatioQdelta += rc.rateRatioQdeltaAdjustment;
        cr.rateBoostFac = 15;
    } else {
        const double distanceFromScFactor =
            std::min(0.75, (double)(rc.framesSinceKey / 10) * 0.1);
        cr.rateRatioQdelta = 2.25 + rc.rateRatioQdeltaAdjustment - distanceFromScFactor;
        if (rc.rc1Frame < 0 || rc.rc2Frame < 0) {
            cr.rateRatioQdelta -= 0.25;
        }
        cr.rateBoostFac = 10;
    }
}

// compute_cr_deltaq (rc_vbr_cbr.c:978-985): verbatim.
int computeCrDeltaq(const RcControl& rc, const CrRefreshCarrier& cr, int q, double rateRatioQdelta,
                    int bitDepth, bool scClass1) {
    const int deltaq =
        computeQdeltaByRate(rc.bestQuality, rc.worstQuality, kInterFrame, q, rateRatioQdelta, bitDepth,
                            scClass1);
    return std::max(deltaq, -cr.maxQdeltaPerc * q / 100);
}

// cyclic_refresh_compute_cr_qdeltas (rc_vbr_cbr.c:989-998): verbatim.
void cyclicRefreshComputeCrQdeltas(const RcControl& rc, CrRefreshCarrier& cr, int baseQIdx, int bitDepth,
                                   bool scClass1) {
    const double rateRatioQdelta = cr.rateRatioQdelta;
    const double rateRatioQdeltaSeg2 = std::min(kCrMaxRateTargetRatio, cr.rateRatioQdeltaSeg2);

    cr.qindexDelta[0] = 0;
    cr.qindexDelta[1] = computeCrDeltaq(rc, cr, baseQIdx, rateRatioQdelta, bitDepth, scClass1);
    cr.qindexDelta[2] = computeCrDeltaq(rc, cr, baseQIdx, rateRatioQdeltaSeg2, bitDepth, scClass1);
}

// ---- RC2 Wave D2: the recode-loop driver (rc_vbr_cbr.c :1794-:1926) ----
// recode_loop_update_q (:1794-1926): verbatim; the capped_crf_reencode
// call (rc_crf_cqp.c) is the named park - q passes through unchanged.
void recodeLoopUpdateQ(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, const CrRefreshCarrier& cr,
                       std::uint16_t b64TotalCount, int recodeLoop, std::int64_t maxBitRate,
                       int recodeTolerance, int bitDepth, int topIndex, int bottomIndex, int loopCount,
                       bool& loop, int& q, int& qLow, int& qHigh, int& undershootSeen, int& overshootSeen,
                       int& lowCrSeen, const CodedFramesQueueCarrier* crfQueue, double frameRate,
                       int mbrOverShootPct, int qp, int maxQpAllowed, std::uint8_t scsPasses,
                       double totalStatsCount) {
    const bool doDummyPack =
        (recodeLoop >= kAllowRecodeKfMaxBw && !(rcCfg.mode == kRcQ && maxBitRate == 0)) || rcCfg.minCr > 0;
    if (doDummyPack) {
        ppcs.projectedFrameSize =
            (int)((ppcs.pcsTotalRate + (1 << (kAv1ProbCostShift - 1))) >> kAv1ProbCostShift) +
            (ppcs.frameType == kKeyFrame ? 13 : 0);
    } else {
        ppcs.projectedFrameSize = 0;
    }
    loop = false;
    if (recodeLoop == kAllowRecodeKfMaxBw && ppcs.frameType != kKeyFrame) {
        // skip re-encode for inter frame when setting -recode-loop 1
        return;
    }

    if (rcCfg.minCr > 0) {
        const double compressionRatio =
            getCompressionRatio(ppcs.superresUpscaledWidth, ppcs.frameHeight, ppcs.seqProfile,
                                (std::uint64_t)(ppcs.projectedFrameSize >> 3));
        const double targetCr = rcCfg.minCr / 100.0;
        if (compressionRatio < targetCr) {
            lowCrSeen = 1;
            if (q < rc.worstQuality) {
                const double crRatio = targetCr / compressionRatio;
                const int projectedQ = std::max(q + 1, (int)(q * crRatio * crRatio));
                q = std::min(std::min(projectedQ, q + 32), rc.worstQuality);
                qLow = std::max(q, qLow);
                qHigh = std::max(q, qHigh);
                loop = true;
            }
        }
        if (lowCrSeen) {
            return;
        }
    }
    // Used for capped CRF. Update the active worse quality.
    if (rcCfg.mode == kRcQ && maxBitRate) {
        if (ppcs.temporalLayerIndex > 0) {
            return;
        } else if (crfQueue != nullptr) {
            cappedCrfReencode(rc, ppcs, *crfQueue, &q, maxBitRate, frameRate, mbrOverShootPct, qp,
                              rcCfg.minQpAllowed, maxQpAllowed, scsPasses, totalStatsCount);
        }
        // (crfQueue == nullptr: the wall absent - the S18 wiring note.)
    }
    const int lastQ = q;
    int frameOverShootLimit = 0;
    int frameUnderShootLimit = 0;
    computeFrameSizeBounds(rcCfg.mode, recodeTolerance, ppcs.maxFrameSize, ppcs.loopCount,
                           ppcs.thisFrameTarget, rc.maxFrameBandwidth, frameUnderShootLimit,
                           frameOverShootLimit);
    if (frameOverShootLimit == 0) {
        frameOverShootLimit = 1;
    }

    if (recodeLoopTest(rc, ppcs, recodeLoop, frameOverShootLimit, frameUnderShootLimit, q,
                       std::max(qHigh, topIndex), bottomIndex)) {
        const int width = ppcs.frameWidth;
        const int height = ppcs.frameHeight;
        // Is the projected frame size out of range and are we allowed
        // to attempt to recode.

        // Frame size out of permitted range:
        // Update correction factor & compute new Q to try...
        // Frame is too large
        if (ppcs.projectedFrameSize > ppcs.thisFrameTarget) {
            // Special case if the projected size is > the max allowed.
            if (q == qHigh && ppcs.projectedFrameSize >= rc.maxFrameBandwidth) {
                const double qValHighCurrent = convertQindexToQ(qHigh, bitDepth);
                const double qValHighNew =
                    qValHighCurrent * ((double)ppcs.projectedFrameSize / rc.maxFrameBandwidth);
                qHigh = av1FindQindex(qValHighNew, bitDepth, rc.bestQuality, rc.worstQuality);
            }
            // Raise Qlow as to at least the current value
            qLow = std::min(q + 1, qHigh);

            if (undershootSeen || loopCount > 2 || (loopCount == 2 && !frameIsIntraOnly(ppcs.frameType))) {
                rcUpdateRateCorrectionFactors(rc, rcCfg, ppcs, cr, b64TotalCount, width, height, bitDepth);

                q = (qHigh + qLow + 1) / 2;
            } else if (loopCount == 2 && frameIsIntraOnly(ppcs.frameType)) {
                const int qMid = (qHigh + qLow + 1) / 2;
                const int qRegulated =
                    getRegulatedQOvershoot(rc, rcCfg, ppcs, cr, b64TotalCount, qLow, qHigh, topIndex,
                                           bottomIndex, bitDepth);
                // Get 'q' in-between 'q_mid' and 'q_regulated' for a smooth
                // transition between loop_count < 2 and loop_count > 2.
                q = (qMid + qRegulated + 1) / 2;
            } else {
                q = getRegulatedQOvershoot(rc, rcCfg, ppcs, cr, b64TotalCount, qLow, qHigh, topIndex,
                                           bottomIndex, bitDepth);
            }

            overshootSeen = 1;
        } else {
            // Frame is too small
            qHigh = std::max(q - 1, qLow);

            if (overshootSeen || loopCount > 2 || (loopCount == 2 && !frameIsIntraOnly(ppcs.frameType))) {
                rcUpdateRateCorrectionFactors(rc, rcCfg, ppcs, cr, b64TotalCount, width, height, bitDepth);
                q = (qHigh + qLow) / 2;
            } else if (loopCount == 2 && frameIsIntraOnly(ppcs.frameType)) {
                const int qMid = (qHigh + qLow) / 2;
                const int qRegulated =
                    getRegulatedQUndershoot(rc, rcCfg, ppcs, cr, b64TotalCount, qHigh, topIndex,
                                            bottomIndex, bitDepth);
                // Get 'q' in-between 'q_mid' and 'q_regulated' for a smooth
                // transition between loop_count < 2 and loop_count > 2.
                q = (qMid + qRegulated) / 2;
            } else {
                q = getRegulatedQUndershoot(rc, rcCfg, ppcs, cr, b64TotalCount, qHigh, topIndex,
                                            bottomIndex, bitDepth);
            }

            undershootSeen = 1;
        }

        // Clamp Q to upper and lower limits:
        q = clip3(q, qLow, qHigh);
    }

    q = clampQindex(rcCfg, q);
    loop = (q != lastQ);
    // Used for capped CRF. Update the active worse quality based on the final assigned qindex.
    if (rcCfg.mode == kRcQ && maxBitRate && loop == false && ppcs.loopCount > 0) {
        if (ppcs.sliceType == kIslice) {
            rc.activeWorstQuality = getKfQTpl(rc, q, bitDepth);
        } else {
            rc.activeWorstQuality = getGfuQTpl(rc, q, bitDepth);
        }

        rc.activeWorstQuality = clampQindex(rcCfg, rc.activeWorstQuality);
    }
}

// ---- RC2 Wave D (recode helpers): rc_vbr_cbr.c :1642-:1789 ----

// av1_find_qindex (rc_vbr_cbr.c:1773-1789): verbatim.
int av1FindQindex(double desiredQ, int bitDepth, int bestQindex, int worstQindex) {
    int low = bestQindex;
    int high = worstQindex;
    while (low < high) {
        const int mid = (low + high) >> 1;
        const double midQ = convertQindexToQ(mid, bitDepth);
        if (midQ < desiredQ) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return low;
}

// av1_get_compression_ratio (rc_vbr_cbr.c:1690-1699): verbatim.
double getCompressionRatio(int superresUpscaledWidth, int height, int profile,
                           std::uint64_t encodedFrameSize) {
    const int lumaPicSize = superresUpscaledWidth * height;
    const int picSizeProfileFactor =
        profile == kMainProfile ? 15 : (profile == kHighProfile ? 30 : 36);
    encodedFrameSize = (encodedFrameSize > 129 ? encodedFrameSize - 128 : 1);
    const std::uint64_t uncompressedFrameSize =
        (std::uint64_t)((lumaPicSize * picSizeProfileFactor) >> 3);
    return uncompressedFrameSize / (double)encodedFrameSize;
}

// av1_rc_compute_frame_size_bounds (rc_vbr_cbr.c:1701-1717): verbatim.
void computeFrameSizeBounds(int mode, int recodeTolerance, int maxFrameSize, int loopCount,
                            int frameTarget, int rcMaxFrameBandwidth, int& frameUnderShootLimit,
                            int& frameOverShootLimit) {
    if (mode == kRcQ) {
        const int tolerance =
            (int)std::max<std::int64_t>(100, (std::int64_t)recodeTolerance * maxFrameSize / 100);
        frameUnderShootLimit = loopCount ? std::max(maxFrameSize - tolerance, 0) : 0;
        frameOverShootLimit = (int)std::min<std::int64_t>((std::int64_t)maxFrameSize + tolerance,
                                                         (std::int64_t)INT_MAX);
    } else {
        const int tolerance =
            (int)std::max<std::int64_t>(100, (std::int64_t)recodeTolerance * frameTarget / 100);
        frameUnderShootLimit = std::max(frameTarget - tolerance, 0);
        frameOverShootLimit = std::min(frameTarget + tolerance, rcMaxFrameBandwidth);
    }
}

// recode_loop_test (rc_vbr_cbr.c:1756-1771): verbatim.
bool recodeLoopTest(const RcControl& rc, const PcsCarrier& pcs, int recodeLoop, int highLimit,
                    int lowLimit, int q, int maxq, int minq) {
    const bool frameIsKfgfarf = frameIsKfGfArf(pcs);
    bool forceRecode = false;
    if ((std::int64_t)pcs.projectedFrameSize >= rc.maxFrameBandwidth || recodeLoop == kAllowRecode ||
        (frameIsKfgfarf && recodeLoop >= kAllowRecodeKfMaxBw)) {
        if ((pcs.projectedFrameSize > highLimit && q < maxq) ||
            (pcs.projectedFrameSize < lowLimit && q > minq)) {
            forceRecode = true;
        }
    }
    return forceRecode;
}

// get_kf_q_tpl (rc_vbr_cbr.c:1642-1661): verbatim; the search's prev_dif is
// the INITIAL difference and is not refreshed inside the loop.
int getKfQTpl(const RcControl& rc, int targetActiveQuality, int bitDepth) {
    const std::int32_t* kfLowMotionMinqCqp = minqTable("kf_low_motion_minq_cqp", bitDepth);
    const std::int32_t* kfHighMotionMinq = minqTable("kf_high_motion_minq", bitDepth);
    int q = rc.activeWorstQuality;
    int activeQuality =
        getActiveQuality(q, rc.kfBoost, kBoostKfLow, kBoostKfHigh, kfLowMotionMinqCqp, kfHighMotionMinq);
    const int prevDif = std::abs(targetActiveQuality - activeQuality);
    while (std::abs(targetActiveQuality - activeQuality) > 4 &&
           std::abs(targetActiveQuality - activeQuality) <= prevDif) {
        if (activeQuality > targetActiveQuality) {
            q--;
        } else {
            q++;
        }
        activeQuality = getActiveQuality(q, rc.kfBoost, kBoostKfLow, kBoostKfHigh, kfLowMotionMinqCqp,
                                         kfHighMotionMinq);
    }
    return q;
}

// get_gfu_q_tpl (rc_vbr_cbr.c:1667-1688): verbatim; the same prev_dif quirk.
int getGfuQTpl(const RcControl& rc, int targetActiveQuality, int bitDepth) {
    const std::int32_t* arfgfLowMotionMinq = minqTable("arfgf_low_motion_minq", bitDepth);
    const std::int32_t* arfgfHighMotionMinq = minqTable("arfgf_high_motion_minq", bitDepth);
    int q = rc.activeWorstQuality;
    int activeQuality = getActiveQuality(q, rc.gfuBoost, kBoostGfLowTplLa, kBoostGfHighTplLa,
                                         arfgfLowMotionMinq, arfgfHighMotionMinq);
    const int prevDif = std::abs(targetActiveQuality - activeQuality);
    while (std::abs(targetActiveQuality - activeQuality) > 4 &&
           std::abs(targetActiveQuality - activeQuality) <= prevDif) {
        if (activeQuality > targetActiveQuality) {
            q--;
        } else {
            q++;
        }
        activeQuality = getActiveQuality(q, rc.gfuBoost, kBoostGfLowTplLa, kBoostGfHighTplLa,
                                         arfgfLowMotionMinq, arfgfHighMotionMinq);
    }
    return q;
}

// ---- A9D: rc_process.c (the interval-param resets and the rc counts) ----

// rc_param_reset (rc_process.c:555-566): verbatim.
void rcParamReset(RcIntervalParamCarrier& rcParam) {
    rcParam.size = -1;
    rcParam.processedFrameNumber = 0;
    rcParam.vbrBitsOffTarget = 0;
    rcParam.vbrBitsOffTargetFast = 0;
    rcParam.rateErrorEstimate = 0;
    rcParam.totalActualBits = 0;
    rcParam.totalTargetBits = 0;
    rcParam.extendMinq = 0;
    rcParam.extendMaxq = 0;
    rcParam.extendMinqFast = 0;
}

// svt_aom_update_rc_counts (rc_process.c:568-590): verbatim; the scs/enc_ctx
// walls thread (the rc carrier + the ppcs frm_hdr gates).
void updateRcCounts(RcControl& rc, const PcsCarrier& ppcs) {
    if (ppcs.showableFrame) {
        // If this is a show_existing_frame with a source other than altref,
        // or if it is not a displayed forward keyframe, the keyframe update
        // counters were incremented when it was originally encoded.
        rc.framesSinceKey++;
        rc.framesToKey--;
        // Reset whenever the CDF is updated for the current frame,
        // covering keyframes, warmup, scene changes, and periodic updates.
        if (!ppcs.disableCdfUpdate) {
            rc.framesSinceCdfUpdate = 0;
        } else {
            rc.framesSinceCdfUpdate++;
        }
    }
}

// reset_rc_param (rc_process.c:592-605): verbatim.
void resetRcParam(PcsCarrier& ppcs) {
    ppcs.loopCount = 0;
    ppcs.overshootSeen = 0;
    ppcs.undershootSeen = 0;
}

// MAX_RATE_AVG_PERIOD (rc_process.h:48-50):
// CODED_FRAMES_STAT_QUEUE_MAX_DEPTH (2000) >> 1.
constexpr std::uint64_t kMaxRateAvgPeriod = 1000;

// rc_init_frame_stats (rc_process.c:607-640): the parked call sites
// (svt_aom_generate_r0beta, the three get_ref_*_percentage walks) are named
// in the header; the bodies here are the two portable walks.
void rcInitFrameStats(RcControl& rc, int sliceType, std::uint16_t b64TotalCount,
                      const std::uint32_t* me64x64Distortion, bool twoPassWithMaxBitRate,
                      double totalStatsCount) {
    // Set rate averaging period
    if (twoPassWithMaxBitRate) {
        rc.rateAveragePeriod = (std::uint64_t)totalStatsCount;
    } else {
        rc.rateAveragePeriod = 60;
    }
    rc.rateAveragePeriod = rc.rateAveragePeriod < kMaxRateAvgPeriod ? rc.rateAveragePeriod : kMaxRateAvgPeriod;

    // Store the avg ME distortion
    if (sliceType != kIslice) {
        rc.prevAvgBaseMeDist = rc.curAvgBaseMeDist;
        std::uint64_t avgMeDist = 0;
        for (int b64Idx = 0; b64Idx < b64TotalCount; ++b64Idx) {
            avgMeDist += me64x64Distortion[b64Idx];
        }
        avgMeDist /= b64TotalCount;
        rc.curAvgBaseMeDist = (std::uint32_t)avgMeDist;
    }
}

// rc_handle_superres (rc_process.c:674-736): the two gates, the super_res_off
// derivation, the segment-counter reset and the release-decision walk; the
// parked call sites are named in the header. ENC_SINGLE_PASS = 0,
// SUPERRES_RANDOM = 2, RESIZE_NONE = 0 (EbSvtAv1Enc.h enums, counted from 0).
bool rcHandleSuperres(int pass, int superresMode, int resizeMode, std::uint16_t meSegmentsTotalCount,
                      SuperresPcsCarrier& ppcs, const SuperresPcsCarrier* tplGroup, std::uint32_t tplGroupSize,
                      int& meSegmentsCompletionCount, int& meProcessedB64Count, bool* release,
                      bool& releaseHead, const std::function<void(bool)>& setGmControls) {
    constexpr int kSuperresRandom = 2;
    constexpr int kResizeNone = 0;
    (void)meSegmentsTotalCount;  // the fifo-post park consumes it

    if (pass != kEncSinglePass) {
        return false;
    }

    if (superresMode <= kSuperresRandom) {
        return false;
    }

    // Determine denom and scale down picture by selected denom
    // (svt_aom_init_resize_picture - the named park).
    if (ppcs.frameSuperresEnabled || ppcs.frameResizeEnabled) {
        // Reset gm based on super-res on/off
        const bool superResOff = ppcs.frameSuperresEnabled == false && resizeMode == kResizeNone;
        setGmControls(superResOff);

        // Initialize Segments as picture decision process
        meSegmentsCompletionCount = 0;
        meProcessedB64Count = 0;

        // (the segment fifo posts + the rate-control-task release - the
        // named park.)

        return true;  // Signal early exit
    }

    // PA ref objs are no longer needed if super-res isn't performed on
    // current frame; the release CALLS are the named park - the decision
    // lands in the out flags.
    if (ppcs.tplEnable) {
        if (ppcs.temporalLayerIndex == 0) {
            for (std::uint32_t i = 0; i < tplGroupSize; i++) {
                if (tplGroup[i].incompMgFrame) {
                    if (tplGroup[i].extMgId == ppcs.extMgId + 1) {
                        if (release) release[i] = true;
                    }
                } else {
                    if (tplGroup[i].extMgId == ppcs.extMgId) {
                        if (release) release[i] = true;
                    }
                }
            }
        }
    } else {
        releaseHead = true;
    }

    return false;
}

// ---- A9D: pass2_strategy.c (the GF group-bit allocation) ----

// frame_max_bits (pass2_strategy.c:55-58): verbatim; CLIP3 (utility.h:101)
// inlined.
int frameMaxBits(const RcControl& rc, int vbrmaxSection) {
    const std::int64_t maxBits = (std::int64_t)rc.avgFrameBandwidth * vbrmaxSection / 100;
    return (int)(maxBits < 0 ? 0 : (maxBits > rc.maxFrameBandwidth ? rc.maxFrameBandwidth : maxBits));
}

// calculate_total_gf_group_bits (pass2_strategy.c:186-220): verbatim; the
// two_pass_cfg.vbrmax_section wall threads for the frame_max_bits call.
std::int64_t calculateTotalGfGroupBits(const RcControl& rc, int vbrmaxSection, TwoPassCarrier& twopass,
                                       bool lapRc, int ladMg, int hierarchicalLevels, int intraPeriodLength,
                                       int framesInSw, double gfGroupErr) {
    const int maxBits = frameMaxBits(rc, vbrmaxSection);
    std::int64_t totalGroupBits;
    // Calculate the bits to be allocated to the group as a whole.
    if ((twopass.kfGroupBits > 0) && (twopass.kfGroupErrorLeft > 0)) {
        std::int64_t kfGroupBits;
        if (lapRc && (ladMg + 1) * (1 << hierarchicalLevels) < intraPeriodLength) {
            kfGroupBits = (std::int64_t)twopass.kfGroupBits * (framesInSw < rc.framesToKey ? framesInSw : rc.framesToKey) /
                rc.framesToKey;
        } else {
            kfGroupBits = twopass.kfGroupBits;
        }
        totalGroupBits = (std::int64_t)(kfGroupBits * (gfGroupErr / twopass.kfGroupErrorLeft));
    } else {
        totalGroupBits = 0;
    }

    // Clamp odd edge cases.
    totalGroupBits = (totalGroupBits < 0) ? 0
        : (totalGroupBits > twopass.kfGroupBits) ? twopass.kfGroupBits
                                                 : totalGroupBits;

    // Clip based on user supplied data rate variability limit.
    if (totalGroupBits > (std::int64_t)maxBits * rc.baselineGfInterval) {
        totalGroupBits = (std::int64_t)maxBits * rc.baselineGfInterval;
    }
    twopass.kfGroupBits = twopass.kfGroupBits - totalGroupBits > 0 ? twopass.kfGroupBits - totalGroupBits : 0;
    return totalGroupBits;
}

// layer_fraction (pass2_strategy.c:238): verbatim.
const double kLayerFraction[kMaxArfLayers + 1] = {1.0, 0.80, 0.7, 0.60, 0.60, 1.0, 1.0};

// allocate_gf_group_bits (pass2_strategy.c:240-307): verbatim.
void allocateGfGroupBits(const PcsCarrier& pcs, RcControl& rc, GfGroupMemberView* gfGroup,
                         std::int64_t gfGroupBits, int gfArfBits, int gfInterval, bool keyFrame, bool useArf) {
    std::int64_t totalGroupBits = gfGroupBits;
    int baseFrameBits;
    int layerFrames[kMaxArfLayers + 1] = {0};

    // Subtract the extra bits set aside for ARF frames from the Group Total
    if (useArf || !keyFrame) {
        totalGroupBits -= gfArfBits;
    }

    if (rc.baselineGfInterval) {
        baseFrameBits = (int)(totalGroupBits / rc.baselineGfInterval);
    } else {
        baseFrameBits = 1;
    }

    // For key frames the frame target rate is already set
    const int frameIndex = keyFrame ? 1 : 0;

    // Check the number of frames in each layer in case we have a
    // non standard group length.
    const int maxArfLayer = pcs.hierarchicalLevels;
    for (int idx = frameIndex; idx < pcs.gfInterval; ++idx) {
        if ((gfGroup[idx].updateType == kSvtAv1ArfUpdate) || (gfGroup[idx].updateType == kSvtAv1IntnlArfUpdate)) {
            layerFrames[gfGroup[idx].layerDepth]++;
        }
    }
    if (rc.baselineGfInterval < (gfInterval >> 1)) {
        for (int idx = frameIndex; idx < pcs.gfInterval; ++idx) {
            if (gfGroup[idx].updateType == kSvtAv1ArfUpdate) {
                layerFrames[gfGroup[idx].layerDepth] += 1;
            }
            if (gfGroup[idx].updateType == kSvtAv1IntnlArfUpdate) {
                layerFrames[gfGroup[idx].layerDepth] += 2;
            }
        }
    }
    // Allocate extra bits to each ARF layer
    int layerExtraBits[kMaxArfLayers + 1] = {0};
    for (int i = 1; i <= maxArfLayer; ++i) {
        if (layerFrames[i]) {  // to make sure there is a picture with the depth
            const double fraction = (i == maxArfLayer) ? 1.0 : kLayerFraction[i];
            layerExtraBits[i] = (int)((gfArfBits * fraction) / (1 > layerFrames[i] ? 1 : layerFrames[i]));
            gfArfBits -= (int)(gfArfBits * fraction);
        }
    }

    // Now combine ARF layer and baseline bits to give total bits for each frame.
    int arfExtraBits;
    for (int idx = frameIndex; idx < pcs.gfInterval; ++idx) {
        switch (gfGroup[idx].updateType) {
        case kSvtAv1ArfUpdate:
        case kSvtAv1IntnlArfUpdate:
            arfExtraBits = layerExtraBits[gfGroup[idx].layerDepth];
            gfGroup[idx].baseFrameTarget = baseFrameBits + arfExtraBits;
            break;
        case kSvtAv1IntnlOverlayUpdate:
        case kSvtAv1OverlayUpdate:
            gfGroup[idx].baseFrameTarget = 0;
            break;
        default:
            gfGroup[idx].baseFrameTarget = baseFrameBits;
            break;
        }
    }
}

// av1_gop_bit_allocation (pass2_strategy.c:457-463): verbatim.
void av1GopBitAllocation(const PcsCarrier& pcs, RcControl& rc, GfGroupMemberView* gfGroup, int gfInterval,
                         bool isKeyFrame, bool useArf, std::int64_t gfGroupBits) {
    // Calculate the extra bits to be used for boosted frame(s)
    const int gfArfBits = calculateBoostBits(rc.baselineGfInterval, rc.gfuBoost, gfGroupBits);
    // Allocate bits to each of the frames in the GF group.
    allocateGfGroupBits(pcs, rc, gfGroup, gfGroupBits, gfArfBits, gfInterval, isKeyFrame, useArf);
}

// ---- A9E S4: rc_vbr_cbr.c process_tpl_stats_frame_kf_gfu_boost
// (:611-648) + the rc_process.c weight tables (:39-47) ----

// rc_process.c:39-47, verbatim.
const double kTplHlIsliceDivFactor[kMaxTemporalLayers] = {1, 2, 2, 1, 1, 0.7};
const double kTplHlBaseFrameDivFactor[kMaxTemporalLayers] = {1, 3, 3, 2, 1, 1};
const double kR0Weight[3] = {0.75 /* I_SLICE */, 0.9 /* BASE */, 1 /* NON-BASE */};
const double kQpScaleCompressWeight[4] = {1, 1.125, 1.25, 1.375};
const int kNonBaseQindexWeightRef[kMaxTemporalLayers] = {100, 100, 100, 100, 100, 100};
const int kNonBaseQindexWeightWq[kMaxTemporalLayers] = {100, 100, 300, 100, 100, 100};

// process_tpl_stats_frame_kf_gfu_boost (rc_vbr_cbr.c:611-648): verbatim.
void processTplStatsFrameKfGfuBoost(PcsCarrier& pcs, RcControl& rc, int inputResolution) {
    (void)inputResolution;  // consumed by getCqpKfBoostFromR0's resolution bands (landed callee)
    // The new tpl only looks at pictures in tpl group, which is fewer than
    // before, As a results, we defined a factor to adjust r0
    if (!frameIsIntraOnly(pcs.frameType)) {
        if (pcs.tplCtrls.r0AdjustFactor) {
            pcs.r0 /= pcs.tplCtrls.r0AdjustFactor;
            // Further scale r0 based on the GOP structure
            pcs.r0 /= kTplHlBaseFrameDivFactor[pcs.hierarchicalLevels];
        }
        rc.gfuBoost =
            getGfuBoostFromR0Lap(kMinBoostCombineFactor, kMaxGfuBoostFactor, pcs.r0, rc.framesToKey);
    }

    if (pcs.frameType == kKeyFrame) {
        if (pcs.tplCtrls.r0AdjustFactor) {
            pcs.r0 /= pcs.tplCtrls.r0AdjustFactor;
        }
        // Scale r0 based on the GOP structure
        pcs.r0 /= kTplHlIsliceDivFactor[pcs.hierarchicalLevels];

        // when frames_to_key not available, i.e. in 1 pass encoding
        rc.kfBoost = getCqpKfBoostFromR0(pcs.r0, rc.framesToKey, inputResolution);
        const int maxBoost = 10000;  // ppcs->used_tpl_frame_num * KB;
        rc.kfBoost = rc.kfBoost < maxBoost ? rc.kfBoost : maxBoost;

        rc.gfuBoost =
            getGfuBoostFromR0Lap(kMinBoostCombineFactor, kMaxGfuBoostFactor, pcs.r0, rc.framesToKey);
    }
}

// ---- A9E S5: rc_vbr_cbr.c vbr_rate_correction (:649-677) +
// av1_set_target_rate (:678-688) ----

// vbr_rate_correction (rc_vbr_cbr.c:649-677): verbatim. For VBR -
// adjustment to the frame target based on error from previous frames.
void vbrRateCorrection(RcControl& rc, const PcsCarrier& pcs, std::int64_t totalStatsCount,
                       int& thisFrameTarget) {
    const std::int64_t vbrBitsOffTarget = rc.vbrBitsOffTarget;
    const int statsCount = totalStatsCount != 0 ? (int)totalStatsCount : 0;
    const int frameWindow = std::min(16, statsCount - (int)pcs.pictureNumber);
    if (frameWindow > 0) {
        const std::int64_t maxDelta = std::min(std::abs((std::int64_t)(int)(vbrBitsOffTarget / frameWindow)),
                                               (std::int64_t)thisFrameTarget * kVbrPctAdjustmentLimit / 100);
        const int maxDeltaInt = (int)maxDelta;

        // vbr_bits_off_target > 0 means we have extra bits to spend
        // vbr_bits_off_target < 0 we are currently overshooting
        thisFrameTarget += (vbrBitsOffTarget >= 0) ? maxDeltaInt : -maxDeltaInt;
    }

    // Fast redistribution of bits arising from massive local undershoot.
    // Dont do it for kf,arf,gf or overlay frames.
    if (!frameIsKfGfArf(pcs) && !pcs.isOverlay && rc.vbrBitsOffTargetFast) {
        const int oneFrameBits = std::max(rc.avgFrameBandwidth, thisFrameTarget);
        int fastExtraBits = (int)std::min((std::int64_t)rc.vbrBitsOffTargetFast, (std::int64_t)oneFrameBits);
        fastExtraBits = (int)std::min((std::int64_t)fastExtraBits,
                                      std::max((std::int64_t)(oneFrameBits / 8),
                                               (std::int64_t)(rc.vbrBitsOffTargetFast / 8)));
        thisFrameTarget += fastExtraBits;
        rc.vbrBitsOffTargetFast -= fastExtraBits;
    }
}

// av1_set_target_rate (rc_vbr_cbr.c:678-688): verbatim.
void av1SetTargetRate(RcControl& rc, PcsCarrier& pcs, std::int64_t totalStatsCount) {
    int targetRate = pcs.baseFrameTarget;

    // Correction to rate target based on prior over or under shoot.
    vbrRateCorrection(rc, pcs, totalStatsCount, targetRate);
    pcs.thisFrameTarget = targetRate;
}

// ---- A9E S7: rc_vbr_cbr.c calc_active_best_quality_no_stats_cbr
// (:807-894) + find_min_ref_base_q_idx (:1263-1281) ----

// find_min_ref_base_q_idx (rc_vbr_cbr.c:1263-1281): verbatim.
int findMinRefBaseQIdx(const PcsCarrier& pcs, const CbrRefView* refObjs, const int* refSliceTypes,
                       const std::uint8_t* refBaseQIdx, int cnt) {
    int minRefBaseQIdx = INT_MAX;
    for (int i = 0; i < cnt; i++) {
        const bool picUsed = refObjs[i].tmpLayerIdx < (std::uint8_t)pcs.temporalLayerIndex;
        if (refSliceTypes[i] != kIslice && picUsed) {
            minRefBaseQIdx = std::min(minRefBaseQIdx, (int)refBaseQIdx[i]);
        }
    }
    return (minRefBaseQIdx < INT_MAX) ? minRefBaseQIdx : -1;
}

// calc_active_best_quality_no_stats_cbr (rc_vbr_cbr.c:807-894): verbatim.
int calcActiveBestQualityNoStatsCbr(const PcsCarrier& pcs, RcControl& rc, int activeWorstQuality, int width,
                                    int height, const CbrRefView* refList0, const std::uint8_t* ref0BaseQIdx,
                                    const CbrRefView* refList1, const std::uint8_t* ref1BaseQIdx, int bitDepth) {
    int activeBestQuality = rc.bestQuality;
    const std::int32_t* rtcMinq = minqTable("rtc_minq", bitDepth);

    if (frameIsIntraOnly(pcs.frameType)) {
        if (pcs.frameOffset > 0) {
            // not first frame of one pass and kf_boost is set
            double qAdjFactor = 1.0;
            double qVal;
            activeBestQuality = getKfActiveQualityTpl(rc, rc.avgFrameQindex[kKeyFrame], bitDepth);
            // Allow somewhat lower kf minq with small image formats.
            if (width * height <= 352 * 288) {
                qAdjFactor -= 0.25;
            }
            // Convert the adjustment factor to a qindex delta
            // on active_best_quality.
            qVal = convertQindexToQ(activeBestQuality, bitDepth);
            activeBestQuality += computeQdelta(qVal, qVal * qAdjFactor, bitDepth);
        }
    } else {
        // Inherit qp from reference qps. Derive the temporal layer of the
        // reference pictures
        std::uint8_t refBaseQIdx = ref0BaseQIdx[0];
        std::uint8_t maxTmpLayer = refList0[0].tmpLayerIdx;
        int dist = std::abs((int)pcs.pictureNumber - (int)refList0[0].refPoc);
        bool bestIsIslice = refList0[0].sliceType == kIslice;

        // Check remaining list0 refs
        for (int i = 1; i < pcs.refList0CountTry; i++) {
            if (refList0[i].sliceType != kIslice) {
                // If ref is from lower temporal layer(or the same but a
                // temporally closer ref), or the first ref was an I_SLICE,
                // update the QP info
                const int iDist = std::abs((int)pcs.pictureNumber - (int)refList0[i].refPoc);
                if (refList0[i].tmpLayerIdx < maxTmpLayer ||
                    (refList0[i].tmpLayerIdx == maxTmpLayer && iDist < dist) || bestIsIslice) {
                    refBaseQIdx = ref0BaseQIdx[i];
                    maxTmpLayer = refList0[i].tmpLayerIdx;
                    dist = iDist;
                    bestIsIslice = false;
                }
            }
        }

        // Check list1 refs
        for (int i = 0; i < pcs.refList1CountTry; i++) {
            if (refList1[i].sliceType != kIslice) {
                // If ref is from lower temporal layer(or the same but a
                // temporally closer ref), or the first ref was an I_SLICE,
                // update the QP info
                const int iDist = std::abs((int)pcs.pictureNumber - (int)refList1[i].refPoc);
                if (refList1[i].tmpLayerIdx < maxTmpLayer ||
                    (refList1[i].tmpLayerIdx == maxTmpLayer && iDist < dist) || bestIsIslice) {
                    refBaseQIdx = ref1BaseQIdx[i];
                    maxTmpLayer = refList1[i].tmpLayerIdx;
                    dist = iDist;
                    bestIsIslice = false;
                }
            }
        }
        const std::uint8_t refTmpLayer = maxTmpLayer;
        rc.arfQ = std::max(0, (int)refBaseQIdx - 30);
        activeBestQuality = rtcMinq[rc.arfQ];
        const int q = activeWorstQuality;
        // Adjust wors and boost QP based on the average sad of the current picture
        std::int8_t tmpLayerDelta = (std::int8_t)pcs.temporalLayerIndex - (std::int8_t)refTmpLayer;
        // active_best_quality is updated with the q index of the reference
        while (tmpLayerDelta > 0) {
            activeBestQuality = (activeBestQuality + q + 1) / 2;
            tmpLayerDelta--;
        }
    }
    return activeBestQuality;
}

// ---- A9E S8: rc_vbr_cbr.c rc_pick_q_and_bounds_no_stats_cbr
// (:1002-1065): verbatim; the composition walks the landed callees.

// rc_pick_q_and_bounds_no_stats_cbr (rc_vbr_cbr.c:1002-1065): verbatim.
int rcPickQAndBoundsNoStatsCbr(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                               const CbrRefView* refList0, const std::uint8_t* ref0BaseQIdx,
                               const CbrRefView* refList1, const std::uint8_t* ref1BaseQIdx,
                               int frameUpdated, int intraPeriodLength) {
    int q;
    const int bitDepth = ppcs.encoderBitDepth;
    const int width = ppcs.frameWidth;
    const int height = ppcs.frameHeight;
    int activeWorstQuality = calcActiveWorstQualityNoStatsCbr(rc, ppcs, frameUpdated);
    int activeBestQuality = calcActiveBestQualityNoStatsCbr(ppcs, rc, activeWorstQuality, width, height,
                                                            refList0, ref0BaseQIdx, refList1, ref1BaseQIdx,
                                                            bitDepth);

    // Clip the active best and worst quality values to limits
    activeBestQuality = std::min(std::max(activeBestQuality, rc.bestQuality), rc.worstQuality);
    activeWorstQuality = std::min(std::max(activeWorstQuality, activeBestQuality), rc.worstQuality);

    ppcs.topIndex = activeWorstQuality;
    ppcs.bottomIndex = activeBestQuality;

    // Limit Q range for the adaptive loop.
    if (ppcs.frameType == kKeyFrame && !rc.thisKeyFrameForced && ppcs.frameOffset != 0) {
        const int qdelta = computeQdeltaByRate(rc.bestQuality, rc.worstQuality, ppcs.frameType,
                                               activeWorstQuality, 2.0, bitDepth, ppcs.scClass1);
        ppcs.topIndex = activeWorstQuality + qdelta;
        ppcs.topIndex = std::max(ppcs.topIndex, ppcs.bottomIndex);
    }

    // Special case code to try and match quality with forced key frames
    if (ppcs.frameType == kKeyFrame && rc.thisKeyFrameForced) {
        q = rc.lastBoostedQindex;
    } else {
        q = av1RcRegulateQ(rc, rcCfg, ppcs, activeBestQuality, activeWorstQuality, width, height);
        if (q > ppcs.topIndex) {
            // Special case when we are targeting the max allowed rate
            if (ppcs.thisFrameTarget >= rc.maxFrameBandwidth) {
                ppcs.topIndex = q;
            } else {
                q = ppcs.topIndex;
            }
        }
    }
    if (ppcs.updateType == kSvtAv1ArfUpdate) {
        rc.arfQ = q;
    }
    const int ip = intraPeriodLength;
    // if short intra refresh
    if (ip > -1 && ip < 256) {
        if (ppcs.sliceType == kIslice) {
            const int q1 = ppcs.pictureNumber == 0 ? q + 20 : rc.q1Frame;
            q = (q + q1) / 2;
        } else if (ppcs.temporalLayerIndex == 0) {
            const int qdelta = computeQdeltaByRate(rc.bestQuality, rc.worstQuality, ppcs.frameType,
                                                   activeWorstQuality, kQfactor, bitDepth, ppcs.scClass1);
            q = q + qdelta;
        }
    }
    return q;
}

// ---- A9E S9: rc_vbr_cbr.c av1_frame_type_qdelta_org (:1066-1080) +
// get_active_best_quality (:1081-1126) ----

// av1_frame_type_qdelta_org (rc_vbr_cbr.c:1066-1080): verbatim.
int av1FrameTypeQdeltaOrg(const PcsCarrier& ppcs, const RcControl& rc, int q, int bitDepth) {
    const int rfLvl = kRateFactorLevelsMap[ppcs.updateType];
    const int frameType = (rfLvl == 5 /* KF_STD */) ? kKeyFrame : kInterFrame;
    double rateFactor = kRateFactorDeltas[rfLvl];

    if (rfLvl == 3 /* GF_ARF_LOW */) {
        rateFactor -= (ppcs.layerDepth - 2) * 0.1;
        rateFactor = std::max(rateFactor, 1.0);
    }
    return computeQdeltaByRate(rc.bestQuality, rc.worstQuality, frameType, q, rateFactor, bitDepth,
                               ppcs.scClass1);
}

// get_active_best_quality (rc_vbr_cbr.c:1081-1126): verbatim.
int getActiveBestQuality(const PcsCarrier& pcs, const RcControl& rc, int activeWorstQuality, double ref0R0,
                         double r0, int bitDepth) {
    const int isIntrlArfBoost = pcs.updateType == kSvtAv1IntnlArfUpdate;
    const std::int32_t* interMinq = minqTable("inter_minq", bitDepth);
    int activeBestQuality = 0;
    const bool isLeafFrame = !(pcs.updateType == kSvtAv1GfUpdate || pcs.updateType == kSvtAv1ArfUpdate ||
                               isIntrlArfBoost);
    const bool isOverlayFrame = pcs.isOverlay;

    if (isLeafFrame || isOverlayFrame) {
        return interMinq[activeWorstQuality];
    }
    // Determine active_best_quality for frames that are not leaf or
    // overlay.
    int q = activeWorstQuality;
    // Use the lower of active_worst_quality and recent average Q as basis
    // for GF/ARF best Q limit unless last frame was a key frame.
    if (rc.framesSinceKey > 1 && rc.avgFrameQindex[kInterFrame] < activeWorstQuality) {
        q = rc.avgFrameQindex[kInterFrame];
    }
    activeBestQuality = getGfActiveQualityTplLa(rc, q, bitDepth);
    const int minBoost = getGfHighMotionQuality(q, bitDepth);
    const int boost = minBoost - activeBestQuality;

    const double arfBoostFactor =
        (pcs.ref0SliceType == kIslice && ref0R0 - r0 >= 0.08) ? 1.3 : 1.0;
    activeBestQuality = minBoost - (int)(boost * arfBoostFactor);
    if (!isIntrlArfBoost) {
        return activeBestQuality;
    }

    int thisHeight = pcs.layerDepth;
    while (thisHeight > 1) {
        activeBestQuality = (activeBestQuality + activeWorstQuality + 1) / 2;
        --thisHeight;
    }
    return activeBestQuality;
}

// ---- A9E S10: rc_vbr_cbr.c adjust_active_best_and_worst_quality_org
// (:1127-1157) + get_q (:1158-1186) ----

// adjust_active_best_and_worst_quality_org (rc_vbr_cbr.c:1127-1157): the
// composition.
void adjustActiveBestAndWorstQualityOrg(const PcsCarrier& pcs, RcControl& rc, const TwoPassCarrier& twopass,
                                        int* activeWorst, int* activeBest, int bitDepth, bool gopConstraintRc,
                                        bool isShortClip) {
    int activeBestQuality = *activeBest;
    int activeWorstQuality = *activeWorst;
    // Extension to max or min Q if undershoot or overshoot is outside
    // the permitted range.
    if (pcs.transitionPresent != 1) {
        if (frameIsIntraOnly(pcs.frameType) || (gopConstraintRc && pcs.isRef) ||
            (pcs.temporalLayerIndex < 2 && isShortClip) || (pcs.isRef && !isShortClip)) {
            activeBestQuality -= twopass.extendMinq + twopass.extendMinqFast;
            activeWorstQuality += twopass.extendMaxq / 2;
        } else {
            activeBestQuality -= (twopass.extendMinq + twopass.extendMinqFast) / 2;
            activeWorstQuality += twopass.extendMaxq;
        }
    }
    // Static forced key frames Q restrictions dealt with elsewhere.
    const int qdelta = av1FrameTypeQdeltaOrg(pcs, rc, activeWorstQuality, bitDepth);

    activeWorstQuality = std::max(activeWorstQuality + qdelta, activeBestQuality);
    activeBestQuality = std::min(std::max(activeBestQuality, rc.bestQuality), rc.worstQuality);
    activeWorstQuality = std::min(std::max(activeWorstQuality, activeBestQuality), rc.worstQuality);

    *activeBest = activeBestQuality;
    *activeWorst = activeWorstQuality;
}

// get_q (rc_vbr_cbr.c:1158-1186): verbatim.
int getQ(const PcsCarrier& pcs, const RcControl& rc, const TwoPassCarrier& twopass, const RcConfig& rcCfg,
         int activeWorstQuality, int activeBestQuality) {
    int q;
    if (frameIsIntraOnly(pcs.frameType) && twopass.kfZeroMotionPct >= kStaticKfGroupThresh &&
        rc.framesToKey > 1) {
        q = activeBestQuality;
    } else {
        const int width = pcs.frameWidth;
        const int height = pcs.frameHeight;
        q = av1RcRegulateQ(rc, rcCfg, pcs, activeBestQuality, activeWorstQuality, width, height);
        if (q > activeWorstQuality) {
            // Special case when we are targeting the max allowed rate.
            if (pcs.thisFrameTarget < rc.maxFrameBandwidth) {
                q = activeWorstQuality;
            }
        }
        q = std::max(q, activeBestQuality);
    }
    return q;
}

// ---- A9E S11: rc_vbr_cbr.c rc_pick_q_and_bounds (:1187-1262): the
// composition walks the landed S9/S10 pieces.

// rc_pick_q_and_bounds (rc_vbr_cbr.c:1187-1262): verbatim.
int rcPickQAndBounds(RcControl& rc, PcsCarrier& ppcs, const RcConfig& rcCfg, const TwoPassCarrier& twopass,
                     double ref0R0, int qpScaleCompressStrength, std::uint8_t scsPasses) {
    int q;
    int activeBestQuality = 0;
    int activeWorstQuality = rc.activeWorstQuality;
    const int isIntrlArfBoost = ppcs.updateType == kSvtAv1IntnlArfUpdate;
    const int hierarchicalLevels = ppcs.hierarchicalLevels;

    // Calculated qindex based on r0 using qstep calculation
    if (ppcs.temporalLayerIndex == 0) {
        const unsigned int r0WeightIdx = !frameIsIntraOnly(ppcs.frameType);
        const double weight = kR0Weight[r0WeightIdx];
        double qstepRatio = std::sqrt(ppcs.r0) * weight * kQpScaleCompressWeight[qpScaleCompressStrength];
        if (qpScaleCompressStrength) {
            // clamp qstep_ratio so it doesn't get past the weight value
            qstepRatio = std::min(weight, qstepRatio);
        }
        int qindexFromQstepRatio =
            getQIndexFromQstepRatio(rc.activeWorstQuality, qstepRatio, ppcs.encoderBitDepth);
        if (ppcs.scClass1 && scsPasses == 1 && frameIsIntraOnly(ppcs.frameType)) {
            qindexFromQstepRatio /= 2;
        }
        if (!frameIsIntraOnly(ppcs.frameType)) {
            rc.arfQ = qindexFromQstepRatio;
        }
        activeBestQuality = std::min(std::max(qindexFromQstepRatio, rc.bestQuality), rc.activeWorstQuality);
        activeWorstQuality = (activeBestQuality + (3 * activeWorstQuality) + 2) / 4;
    } else {
        const int pyramidLevel = ppcs.layerDepth;
        if (pyramidLevel <= 1 || pyramidLevel > kMaxArfLayers) {
            activeBestQuality = getActiveBestQuality(ppcs, rc, activeWorstQuality, ref0R0, ppcs.r0,
                                                     ppcs.encoderBitDepth);
        } else {
            activeBestQuality = rc.activeBestQuality[pyramidLevel - 1] + 1;
            const int w1 = kNonBaseQindexWeightRef[hierarchicalLevels];
            const int w2 = kNonBaseQindexWeightWq[hierarchicalLevels];
            activeBestQuality =
                (w1 * activeBestQuality + (w2 * activeWorstQuality) + ((w1 + w2) / 2)) / (w1 + w2);
        }
        // For alt_ref and GF frames (including internal arf frames) adjust
        // the worst allowed quality as well. This insures that even on
        // hard sections we don't clamp the Q at the same value for arf
        // frames and leaf (non arf) frames. This is important to the TPL
        // model which assumes Q drops with each arf level.
        if (!ppcs.isOverlay &&
            (ppcs.updateType == kSvtAv1GfUpdate || ppcs.updateType == kSvtAv1ArfUpdate || isIntrlArfBoost)) {
            activeWorstQuality = (activeBestQuality + (3 * activeWorstQuality) + 2) / 4;
        }
    }
    adjustActiveBestAndWorstQualityOrg(ppcs, rc, twopass, &activeWorstQuality, &activeBestQuality,
                                       ppcs.encoderBitDepth, false /* gop_constraint_rc */, false /* short clip */);

    q = getQ(ppcs, rc, twopass, rcCfg, activeWorstQuality, activeBestQuality);

    // Special case when we are targeting the max allowed rate.
    if (ppcs.thisFrameTarget >= rc.maxFrameBandwidth && q > activeWorstQuality) {
        activeWorstQuality = q;
    }
    ppcs.topIndex = activeWorstQuality;
    ppcs.bottomIndex = activeBestQuality;

    if (ppcs.updateType == kSvtAv1ArfUpdate) {
        rc.arfQ = q;
    }

    return q;
}

// ---- A9E S12: rc_vbr_cbr.c svt_av1_rc_calc_qindex_rate_control
// (:1282-1348): verbatim; the composition walks the landed S8/S11
// pickers, the S7 find_min_ref_base_q_idx and the CR trio.

// svt_av1_rc_calc_qindex_rate_control (rc_vbr_cbr.c:1282-1348): verbatim.
int rcCalcQindexRateControl(RcControl& rc, RcConfig& rcCfg, PcsCarrier& pcs, const TwoPassCarrier& twopass,
                            CrRefreshCarrier& cr, const CbrRefView* refList0, const int* ref0SliceTypes,
                            const std::uint8_t* ref0BaseQIdx, const CbrRefView* refList1,
                            const int* ref1SliceTypes, const std::uint8_t* ref1BaseQIdx,
                            const std::uint64_t* ref0SbMeDist, const std::uint32_t* me64x64Distortion,
                            std::uint16_t b64TotalCount, double ref0R0, int intraPeriodLength,
                            int scsHierarchicalLevels, std::uint16_t sbTotalCount, std::uint32_t superBlockSize,
                            bool gopConstraintRc) {
    std::uint32_t crSbEnd = 0;  // the persistent cycling index (the caller's crSbEnd wall)
    int newQindex;
    if (rcCfg.mode == kRcCbr) {
        newQindex = rcPickQAndBoundsNoStatsCbr(rc, rcCfg, pcs, refList0, ref0BaseQIdx, refList1, ref1BaseQIdx,
                                               0, intraPeriodLength);
    } else {
        newQindex = rcPickQAndBounds(rc, pcs, rcCfg, twopass, ref0R0, 0, 1);
    }
    newQindex = clampQindex(rcCfg, newQindex);

    // Limit the qindex based on the qindex of the reference frames
    if (pcs.temporalLayerIndex != 0) {
        const int list0RefBaseQIdx =
            findMinRefBaseQIdx(pcs, refList0, ref0SliceTypes, ref0BaseQIdx, pcs.refList0CountTry);
        const int list1RefBaseQIdx =
            findMinRefBaseQIdx(pcs, refList1, ref1SliceTypes, ref1BaseQIdx, pcs.refList1CountTry);
        const int refBaseQIdx = std::max(list0RefBaseQIdx, list1RefBaseQIdx);
        const int limit = gopConstraintRc ? 2 : 0;

        newQindex = std::max(newQindex, refBaseQIdx - limit * 4);
    } else if (rcCfg.mode == kRcCbr) {
        const int list0RefBaseQIdx =
            findMinRefBaseQIdx(pcs, refList0, ref0SliceTypes, ref0BaseQIdx, pcs.refList0CountTry);
        const int list1RefBaseQIdx =
            findMinRefBaseQIdx(pcs, refList1, ref1SliceTypes, ref1BaseQIdx, pcs.refList1CountTry);
        const int refBaseQIdx = std::max(list0RefBaseQIdx, list1RefBaseQIdx);
        const int limit = 4;

        newQindex = std::max(newQindex, refBaseQIdx - limit * 4);
    } else if (pcs.transitionPresent != 1 && pcs.sliceType != kIslice) {
        if (!gopConstraintRc) {
            std::uint64_t curDist = 0;
            std::uint64_t refDist = 0;
            for (std::uint32_t sbIndex = 0; sbIndex < b64TotalCount; ++sbIndex) {
                refDist += ref0SbMeDist[sbIndex];
                curDist += me64x64Distortion[sbIndex];
            }

            int limit = 25;
            if (curDist > 3 * refDist || (pcs.r0 - ref0R0 > 0)) {
                limit = 6;
            }
            int refBaseQIdx = 0;
            if (ref0SliceTypes[0] != kIslice) {
                refBaseQIdx = ref0BaseQIdx[0];
            }
            if (pcs.sliceType == kBslice && pcs.refList1CountTry && ref1SliceTypes[0] != kIslice) {
                refBaseQIdx = std::max(refBaseQIdx, (int)ref1BaseQIdx[0]);
            }
            newQindex = std::max(newQindex, refBaseQIdx - limit * 4);
        }
    }

    newQindex = clampQindex(rcCfg, newQindex);

    if (rcCfg.mode == kRcCbr) {
        // CR is not used in qindex derivation, so compute it all here
        cyclicRefreshInit(rc, cr, pcs, (int)superBlockSize, sbTotalCount, crSbEnd, scsHierarchicalLevels);
        if (cr.applyCyclicRefresh) {
            MeStatCarrier me{};
            me.me64x64Distortion = me64x64Distortion;
            me.b64TotalCount = b64TotalCount;
            cyclicRefreshSetup(cr, me);
            cyclicRefreshComputeCrQdeltas(rc, cr, newQindex, pcs.encoderBitDepth, pcs.scClass1);
        }
    }

    pcs.baseQIdx = (std::uint8_t)newQindex;
    return newQindex;
}

// ---- A9E S13: rc_crf_cqp.c svt_aom_crf_assign_max_rate (:44-156) ----

// svt_aom_crf_assign_max_rate (rc_crf_cqp.c:44-156): verbatim.
int crfAssignMaxRate(RcControl& rc, PcsCarrier& pcs, const CodedFramesQueueCarrier& queue, std::int64_t maxBitRate,
                     double frameRate, int mbrOverShootPct, int intraPeriodLength, int qp, int maxQpAllowed,
                     std::uint8_t scsPasses, double totalStatsCount) {
    int framesInSw = (int)rc.rateAveragePeriod;
    std::int64_t spentBitsSw = 0;
    std::int64_t availableBitSw;
    int codedFramesNumSw = 0;
    // Find the start and the end of the sliding window
    const int startIndex =
        (int)(((std::uint64_t)pcs.pictureNumber / (std::uint64_t)framesInSw) * (std::uint64_t)framesInSw) %
        kCodedFramesStatQueueMaxDepth;
    int endIndex = startIndex + framesInSw;
    framesInSw = (scsPasses > 1)
        ? std::min(endIndex, (int)totalStatsCount) - startIndex
        : framesInSw;
    std::int64_t maxBitsSw = (std::int64_t)(maxBitRate * ((double)framesInSw / frameRate));
    maxBitsSw += (maxBitsSw * mbrOverShootPct / 100);

    // Loop over the sliding window and calculated the spent bits
    for (int index = startIndex; index < endIndex; index++) {
        const int queueEntryIndex =
            (index > kCodedFramesStatQueueMaxDepth - 1) ? index - kCodedFramesStatQueueMaxDepth : index;
        const std::int64_t frameTotalBitActual = queue.frameTotalBitActual[queueEntryIndex];
        spentBitsSw += (frameTotalBitActual > 0) ? frameTotalBitActual : 0;
        codedFramesNumSw += (frameTotalBitActual > 0) ? 1 : 0;
    }
    availableBitSw = std::max(maxBitsSw - spentBitsSw, (std::int64_t)0);
    std::int64_t maxFrameSize = 0;
    // Based on the kf boost, calculate the frame size for I frames
    if (pcs.sliceType == kIslice) {
        const int kfInterval =
            intraPeriodLength > 0 ? std::min(framesInSw, intraPeriodLength + 1) : framesInSw;
        maxFrameSize = calculateBoostBits(kfInterval, rc.kfBoost, availableBitSw);
        const int kfLowThr = kBoostKfLow + (kBoostKfHigh - kBoostKfLow) / 3;
        if (rc.kfBoost > kfLowThr) {
            maxFrameSize = maxFrameSize * 14 / 10;
        }
    }
    // Based on the gfu boost, calculate the frame size for I frames
    else if (pcs.temporalLayerIndex == 0) {
        const std::int64_t gfGroupBits = availableBitSw * (std::int64_t)(1i64 << pcs.hierarchicalLevels) /
            (framesInSw - codedFramesNumSw);
        maxFrameSize = calculateBoostBits((1 << pcs.hierarchicalLevels), rc.gfuBoost, gfGroupBits);
        const int gfuLowThr = kBoostGfLowTplLa + (kBoostGfHighTplLa - kBoostGfLowTplLa) / 3;
        if (rc.gfuBoost > gfuLowThr) {
            maxFrameSize = maxFrameSize * 12 / 10;
        }
    }
    // Increase the qindex based on the status of the spent bits in the window
    const int remainingFrames = framesInSw - codedFramesNumSw;
    const int availableBitRatio = (int)(100 * availableBitSw / maxBitsSw);
    const int availableFramesRatio = 100 * remainingFrames / framesInSw;
    const int buffLvlStep = (kOptimalBufferLevel - kCriticalBufferLevel);
    int adjustment = 0;
    if (availableBitRatio <= kOptimalBufferLevel) {
        if (availableBitRatio > kCriticalBufferLevel) {
            const int maxAdjustment =
                (availableBitRatio + 20 < availableFramesRatio) ? rc.activeWorstQuality
                                                                : rc.activeWorstQuality / 2;
            // Adjust up from assigned QP.
            if (availableBitRatio < availableFramesRatio + 10) {
                adjustment = (int)(maxAdjustment * (kOptimalBufferLevel - availableBitRatio) / buffLvlStep);
            }
        } else {
            // Set to worst_quality if buffer is below critical level.
            adjustment = rc.activeWorstQuality;
        }
    }
    // Increase the active_worse_quality based on the adjustment
    if (pcs.temporalLayerIndex == 0) {
        rc.activeWorstQuality += (adjustment / 2);
    }
    // Decrease the active_worse_quality where undershoot happens and
    // active_worst_quality is greater than the input QP
    if (availableBitRatio > availableFramesRatio + 20 && availableFramesRatio < 10 &&
        rc.activeWorstQuality > kQuantizerToQindex[qp]) {
        rc.activeWorstQuality -= rc.activeWorstQuality / 10;
    }
    rc.activeWorstQuality = clip3(rc.activeWorstQuality, (int)kQuantizerToQindex[qp],
                                  (int)kQuantizerToQindex[maxQpAllowed]);

    // clip the max frame size to 32 bits
    pcs.maxFrameSize =
        (int)clip3((std::int64_t)maxFrameSize, (std::int64_t)1, (std::int64_t)(0xFFFFFFFFull >> 1));
    // The target is set to 80% of the max.
    pcs.thisFrameTarget = pcs.maxFrameSize * 8 / 10;

    return adjustment;
}

// ---- A9E S14: rc_crf_cqp.c svt_av1_frame_type_qdelta (:157-167) +
// adjust_active_best_and_worst_quality (:168-192) ----

// svt_av1_frame_type_qdelta (rc_crf_cqp.c:157-167): verbatim.
int crfFrameTypeQdelta(const RcControl& rc, int rfLvl, int q, int bitDepth, int scContent) {
    const int frameType = (rfLvl == 5 /* KF_STD */) ? kKeyFrame : kInterFrame;
    double rateFactor = kRateFactorDeltas[rfLvl];
    if (rfLvl == 3 /* GF_ARF_LOW */) {
        rateFactor -= (0 - 2) * 0.1;
        rateFactor = std::max(rateFactor, 1.0);
    }
    return computeQdeltaByRate(rc.bestQuality, rc.worstQuality, frameType, q, rateFactor, bitDepth, scContent);
}

// adjust_active_best_and_worst_quality (rc_crf_cqp.c:168-192): verbatim.
void crfAdjustActiveBestAndWorstQuality(const PcsCarrier& ppcs, RcControl& rc, int rfLevel, int* activeWorst,
                                        int* activeBest, int bitDepth) {
    int activeBestQuality = *activeBest;
    int activeWorstQuality = *activeWorst;

    // Static forced key frames Q restrictions dealt with elsewhere.
    if (!frameIsIntraOnly(ppcs.frameType)) {
        const int qdelta = crfFrameTypeQdelta(rc, rfLevel, activeWorstQuality, bitDepth, ppcs.scClass1);
        activeWorstQuality = std::max(activeWorstQuality + qdelta, activeBestQuality);
    }

    activeBestQuality = std::min(std::max(activeBestQuality, rc.bestQuality), rc.worstQuality);
    activeWorstQuality = std::min(std::max(activeWorstQuality, activeBestQuality), rc.worstQuality);

    *activeBest = activeBestQuality;
    *activeWorst = activeWorstQuality;
}

// ---- A9E S15: rc_crf_cqp.c crf_qindex_calc (:193-370) ----

// crf_qindex_calc (rc_crf_cqp.c:193-370): verbatim.
int crfQindexCalc(RcControl& rc, PcsCarrier& pcs, int qindex, int bitDepth, bool r0Qps, int tplGroupSize,
                  std::uint32_t usedTplFrameNum, int inputResolution, bool ladMg, int refIntraPercentage,
                  int ref0BaseQIdx, int ref1BaseQIdx, int ref0TmpLayer, int ref1TmpLayer,
                  int qpScaleCompressStrength) {
    const int cqLevel = qindex;
    int activeBestQuality = 0;
    int activeWorstQuality = qindex;

    const std::uint8_t temporalLayer = (std::uint8_t)pcs.temporalLayerIndex;
    const std::uint8_t hierarchicalLevels = (std::uint8_t)pcs.hierarchicalLevels;
    const int leafFrame = pcs.isHighestLayer;
    const int isIntrlArfBoost = (temporalLayer > 0 && !leafFrame);

    const int rfLevel = (frameIsIntraOnly(pcs.frameType)) ? 5 /* KF_STD */
        : (temporalLayer == 0)                            ? 4 /* GF_ARF_STD */
        : !leafFrame                                      ? 3 /* GF_ARF_LOW */
                                                          : 0 /* INTER_NORMAL */;

    // Set qindex calc method; r0-based using qstep or ref-frame based
    const bool useQstepBasedQCalc = r0Qps;
    // Since many frames can be processed at the same time, storing/using
    // arf_q in rc param is not sufficient and will create a run to run.
    // So, for each frame, arf_q is updated based on the qp of its
    // references.
    rc.arfQ = ref0BaseQIdx;
    if (pcs.sliceType == kBslice && pcs.refList1CountTry) {
        rc.arfQ = std::max(rc.arfQ, ref1BaseQIdx);
    }
    // r0 scaling
    if (frameIsIntraOnly(pcs.frameType)) {
        if (pcs.tplCtrls.r0AdjustFactor) {
            pcs.r0 /= pcs.tplCtrls.r0AdjustFactor;
        }
        // Scale r0 based on the GOP structure
        pcs.r0 /= kTplHlIsliceDivFactor[hierarchicalLevels];

        // when frames_to_key not available, i.e. in 1 pass encoding
        rc.kfBoost = getCqpKfBoostFromR0(pcs.r0, -1, inputResolution);
        const int maxBoost = (int)usedTplFrameNum * kCrfKb;
        rc.kfBoost = rc.kfBoost < maxBoost ? rc.kfBoost : maxBoost;
    } else {
        if (useQstepBasedQCalc) {
            if (pcs.tplCtrls.r0AdjustFactor) {
                pcs.r0 /= pcs.tplCtrls.r0AdjustFactor;
                // Scale r0 based on the GOP structure
                pcs.r0 /= kTplHlBaseFrameDivFactor[hierarchicalLevels];
            }
        }
        const int numStatsRequiredForGfuBoost = tplGroupSize + (1 << hierarchicalLevels);
        double minBoostFactor = 1 << (hierarchicalLevels >> 1);
        if (hierarchicalLevels & 1) {
            minBoostFactor *= 1.4142135623730950488016887242097 /* CONST_SQRT2, utility.h:166 */;
        }
        rc.gfuBoost = getGfuBoostFromR0Lap(minBoostFactor, kMaxGfuBoostFactor, pcs.r0,
                                           numStatsRequiredForGfuBoost);
    }

    if (useQstepBasedQCalc) {
        const unsigned int r0WeightIdx = !frameIsIntraOnly(pcs.frameType) + !!temporalLayer;
        double weight = kR0Weight[r0WeightIdx];
        // adjust the weight for base layer frames with shorter minigops
        if (ladMg && !frameIsIntraOnly(pcs.frameType) &&
            ((std::uint32_t)tplGroupSize < (std::uint32_t)(2 << hierarchicalLevels))) {
            weight = std::min(weight + 0.1, 1.0);
        }

        double qstepRatio = std::sqrt(pcs.r0) * weight * kQpScaleCompressWeight[qpScaleCompressStrength];
        if (qpScaleCompressStrength) {
            // clamp qstep_ratio so it doesn't get past the weight value
            qstepRatio = std::min(weight, qstepRatio);
        }

        const int qindexFromQstepRatio = getQIndexFromQstepRatio(qindex, qstepRatio, bitDepth);
        if (!frameIsIntraOnly(pcs.frameType)) {
            rc.arfQ = qindexFromQstepRatio;
        }
        activeBestQuality = std::min(std::max(qindexFromQstepRatio, rc.bestQuality), qindex);
        activeWorstQuality = (activeBestQuality + (3 * activeWorstQuality) + 2) / 4;
    } else {
        activeBestQuality = cqLevel;

        if (isIntrlArfBoost && !frameIsIntraOnly(pcs.frameType) && !leafFrame) {
            std::uint8_t refTmpLayer = (std::uint8_t)ref0TmpLayer;
            if (pcs.sliceType == kBslice && pcs.refList1CountTry) {
                refTmpLayer = std::max(refTmpLayer, (std::uint8_t)ref1TmpLayer);
            }
            activeBestQuality = rc.arfQ;
            std::int8_t tmpLayerDelta = (std::int8_t)temporalLayer - (std::int8_t)refTmpLayer;
            if (rfLevel == 3 /* GF_ARF_LOW */) {
                int w1 = kNonBaseQindexWeightRef[hierarchicalLevels];
                int w2 = kNonBaseQindexWeightWq[hierarchicalLevels];

                if (temporalLayer > 0 && hierarchicalLevels == 5) {
                    w1 += refIntraPercentage;
                }

                while (tmpLayerDelta--) {
                    activeBestQuality =
                        (w1 * activeBestQuality + (w2 * cqLevel) + ((w1 + w2) / 2)) / (w1 + w2);
                }
            }
        }
    }

    if (temporalLayer) {
        activeBestQuality = std::max(activeBestQuality, rc.arfQ);
    }
    crfAdjustActiveBestAndWorstQuality(pcs, rc, rfLevel, &activeWorstQuality, &activeBestQuality, bitDepth);
    pcs.topIndex = activeWorstQuality;
    pcs.bottomIndex = activeBestQuality;
    return activeBestQuality;
}

// ---- A9E S16: rc_crf_cqp.c non_base_boost (:371-391) +
// cqp_qindex_calc (:392-462) ----

// non_base_boost (rc_crf_cqp.c:371-391): verbatim.
std::int8_t nonBaseBoost(int ref0SliceType, const std::uint8_t* sbIntra, std::uint32_t sbTotalCount) {
    std::int8_t qBoost = 0;
    std::uint32_t l0WasIntra = 0;
    if (ref0SliceType != kIslice) {
        for (std::uint32_t sbIndex = 0; sbIndex < sbTotalCount; sbIndex++) {
            l0WasIntra += sbIntra[sbIndex];
        }
    }
    if (l0WasIntra) {
        const std::int8_t intraPercentage = (std::int8_t)((l0WasIntra * 100) / sbTotalCount);
        qBoost = (std::int8_t)(intraPercentage >> 2);
    }
    return qBoost;
}

// cqp_qindex_calc (rc_crf_cqp.c:392-462): verbatim (the
// TUNE_CQP_CHROMA_SSIM = 0 branch - the #if arm is the named park).
int cqpQindexCalc(const PcsCarrier& pcs, int qindex, int bitDepth, bool allIntra, int predStructure,
                  const std::uint8_t* sbIntra, std::uint32_t sbTotalCount) {
    if (allIntra) {
        return qindex;
    }
    if (pcs.hierarchicalLevels == 0 && pcs.sliceType != kIslice) {
        return qindex;
    }
    int q;
    const double qVal = convertQindexToQ(qindex, bitDepth);

    int offsetIdx = -1;
    if (!pcs.isRef) {
        offsetIdx = -1;
    } else if (pcs.idrFlag) {
        offsetIdx = 0;
    } else {
        offsetIdx = std::min(pcs.temporalLayerIndex + 1, 6 - 1 /* FIXED_QP_OFFSET_COUNT - 1 */);
    }

    double qValTarget = (offsetIdx == -1)
        ? qVal
        : std::max(qVal - (qVal * kPercents[pcs.hierarchicalLevels <= 4][offsetIdx] / 100.0), 0.0);

    if (predStructure == 1 /* LOW_DELAY */) {
        if (pcs.temporalLayerIndex) {
            const std::int8_t boost = nonBaseBoost(pcs.ref0SliceType, sbIntra, sbTotalCount);
            if (boost) {
                qValTarget = std::max(0.0, qValTarget - (boost * qValTarget) / 100);
            }
        }
    }
    q = qindex + computeQdelta(qVal, qValTarget, bitDepth);

    return q;
}

// ---- A9E S17: rc_crf_cqp.c svt_av1_rc_calc_qindex_crf_cqp (:463-581) ----
// MAX_QP_VALUE (definitions.h:1646) is the landed kMaxQpValue; MAXQ is
// the landed kMaxQ (both header constants).

// svt_av1_rc_calc_qindex_crf_cqp (rc_crf_cqp.c:463-581): verbatim.
int rcCalcQindexCrfCqp(RcControl& rc, PcsCarrier& pcs, CrfCqpPcsCarrier& ppcs, const CrfCqpCfgCarrier& cfg,
                       const CodedFramesQueueCarrier& queue, bool qpScaling, bool tpl, bool twoPassMaxBitRate,
                       int inputResolution, bool ladMg, int minQpAllowed, int bitDepth, int maxQpAllowed,
                       const std::function<void()>& reinitRc) {
    RcConfig localCfg{};
    localCfg.minQpAllowed = minQpAllowed;
    localCfg.maxQpAllowed = maxQpAllowed;
    const std::uint8_t scsQp = ppcs.isStartupGop ? clampQp(localCfg, cfg.qp + cfg.startupQpOffset)
                                                 : (std::uint8_t)cfg.qp;
    const int scsQindex =
        clampQindex(localCfg, kQuantizerToQindex[scsQp] + cfg.extendedCrfQindexOffset);

    // if RC mode is 0, fixed QP is used
    // QP scaling based on POC number for Flat IPPP structure
    if (ppcs.seqParamChanged) {
        rc.activeWorstQuality = scsQindex;
    }

    int newQindex = scsQindex;
    if (ppcs.qpOnTheFly) {
        newQindex = kQuantizerToQindex[ppcs.pictureQp];
    } else {
        if (qpScaling) {
            // if CRF
            if (tpl) {
                if (pcs.pictureNumber == 0) {
                    rc.activeWorstQuality = scsQindex;
                    reinitRc();  // svt_av1_rc_init(scs)
                }
                newQindex = crfQindexCalc(rc, pcs, rc.activeWorstQuality, bitDepth, pcs.r0Qps, pcs.tplGroupSize,
                                          pcs.usedTplFrameNum, inputResolution, ladMg, pcs.refIntraPercentage,
                                          pcs.ref0BaseQIdx, pcs.ref1BaseQIdx, pcs.ref0TmpLayer, 0, 0);
            } else {  // if CQP
                newQindex = cqpQindexCalc(pcs, scsQindex, bitDepth, false, 2 /* RANDOM_ACCESS */);
            }
            newQindex = clampQindex(localCfg, newQindex);
        }

        if (cfg.useFixedQindexOffsets) {
            if (cfg.useFixedQindexOffsets == 1) {
                newQindex = scsQindex;
            }
            if (!frameIsIntraOnly(pcs.frameType)) {
                newQindex += cfg.qindexOffsets[pcs.temporalLayerIndex];
            } else {
                newQindex += cfg.keyFrameQindexOffset;
            }
            newQindex = clampQindex(localCfg, newQindex);
        }

        // Extended CRF range (63.25 - 70), add offset to compress QP scaling
        if (cfg.qp == kMaxQpValue && cfg.extendedCrfQindexOffset) {
            newQindex += (kMaxQ - newQindex) * cfg.extendedCrfQindexOffset / 56;
            newQindex = clampQindex(localCfg, newQindex);
        }

        // Luminance QP bias: gives more bitrate to darker scenes
        if (cfg.luminanceQpBias) {
            newQindex += (int32_t)std::rint(
                -std::pow((255.0 - (double)ppcs.avgLuma) /
                              (1024.0 / ((double)pcs.temporalLayerIndex * 4 *
                                         (0.01 * (double)cfg.luminanceQpBias))),
                          0.5) *
                ((double)newQindex / 8.0));
            newQindex = clampQindex(localCfg, newQindex);
        }

        // S-frame QP offset
        if (ppcs.sframeQpOffset) {
            const int newQp = clampQp(localCfg, ((newQindex + 2) >> 2) + ppcs.sframeQpOffset);
            newQindex = clampQindex(localCfg, kQuantizerToQindex[newQp]);
        }

        if (qpScaling) {
            // max bit rate is only active for 1 pass CRF
            if (twoPassMaxBitRate) {
                newQindex += crfAssignMaxRate(rc, pcs, queue, cfg.maxBitRate, 30.0, 0, 51, cfg.qp, maxQpAllowed,
                                              1, 0.0);
                newQindex = clampQindex(localCfg, newQindex);
            }
        }
    }

    // Calculate chroma qindex
    int chromaQindex = newQindex;
    if (frameIsIntraOnly(pcs.frameType)) {
        chromaQindex += cfg.keyFrameChromaQindexOffset;
    } else {
        chromaQindex += cfg.chromaQindexOffsets[pcs.temporalLayerIndex];
    }

    if (cfg.tune == 3 /* TUNE_IQ */) {
        // Constant chroma boost with gradual ramp-down for very high
        // qindex levels
        chromaQindex -= std::min(16, std::max(0, newQindex / 2 - 14));
    }
    chromaQindex = clampQindex(localCfg, chromaQindex);

    // Calculate chroma delta q for Cb and Cr
    ppcs.deltaQDc[1] = ppcs.deltaQAc[1] = std::min(63, std::max(-64, chromaQindex - newQindex));
    ppcs.deltaQDc[2] = ppcs.deltaQAc[2] = std::min(63, std::max(-64, chromaQindex - newQindex));
    if (cfg.tune == 5 /* TUNE_VMAF */) {
        const int cfgOffset = frameIsIntraOnly(pcs.frameType)
            ? cfg.keyFrameChromaQindexOffset
            : cfg.chromaQindexOffsets[pcs.temporalLayerIndex];
        const int baseChromaOffset = cfgOffset;
        const float norm = (float)ppcs.vmafSharpeningAmount / 32768.0f;
        float qpScale = (float)newQindex / 128.0f;
        if (qpScale < 0.5f) {
            qpScale = 0.5f;
        }
        if (qpScale > 2.0f) {
            qpScale = 2.0f;
        }
        const int d = baseChromaOffset - (int)(70.0f * qpScale * norm + 0.5f);
        ppcs.deltaQDc[1] = (std::int8_t)std::min(63, std::max(-64, d));
        ppcs.deltaQAc[1] = (std::int8_t)std::min(63, std::max(-64, d));
        ppcs.deltaQDc[2] = (std::int8_t)std::min(63, std::max(-64, d));
        ppcs.deltaQAc[2] = (std::int8_t)std::min(63, std::max(-64, d));
    }
    ppcs.baseQIdx = newQindex;
    return newQindex;
}

// ---- A9E S18: rc_crf_cqp.c capped_crf_reencode (:582-671) +
// svt_av1_coded_frames_stat_calc (:672-781) ----

// ---- A9E S19: rc_aq.c sb_setup_lambda (:453-504) +
// svt_aom_sb_qp_derivation_tpl_la (:511-548) ----

namespace {

// mi_size_wide / mi_size_high (common_utils.c:292-293, verbatim).
const std::uint8_t kMiSizeWide[22] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 1, 4, 2, 8, 4, 16};
const std::uint8_t kMiSizeHigh[22] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 1, 4, 2, 8, 4, 16};

// coded_to_superres_mi (resize.h:71): verbatim; SCALE_NUMERATOR = 8
// (resize.h:23).
int codedToSuperresMi(int mi, int denom) {
    return (mi * denom + 8 / 2) / 8;
}

// SVT_EFFECTIVE_HBD_MD (rc_aq.c:478): the effective bit-depth gate.
bool svtEffectiveHbdMd(bool hbdMd) {
    return hbdMd;
}

}  // namespace

// sb_setup_lambda (rc_aq.c:453-504): verbatim.
void sbSetupLambda(PcsCarrier& ppcs, const SbLambdaView& sb, std::uint8_t meQIndex,
                   const double* tplRdmultScalingFactors, double* tplSbRdmultScalingFactors, int superresDenom,
                   int enhancedUnscaledWidth, int miRows, int synthBlkSize, int seqSbSize, bool hbdMd) {
    const int miCol = sb.orgX / 4;
    const int miRow = sb.orgY / 4;

    const int miColSr = codedToSuperresMi(miCol, superresDenom);
    // ALIGN_POWER_OF_TWO(pixels, 3) >> 2 ??
    const int miColsSr = ((enhancedUnscaledWidth + 15) / 16) << 2;
    const int sbMiWidthSr = codedToSuperresMi(kMiSizeWide[seqSbSize], superresDenom);
    const int bsizeBase = synthBlkSize == 32 ? 9 /* BLOCK_32X32 */ : 6 /* BLOCK_16X16 */;
    const int numMiW = kMiSizeWide[bsizeBase];
    const int numMiH = kMiSizeHigh[bsizeBase];
    const int numCols = (miColsSr + numMiW - 1) / numMiW;
    const int numRows = (miRows + numMiH - 1) / numMiH;
    const int numBcols = (sbMiWidthSr + numMiW - 1) / numMiW;
    const int numBrows = (kMiSizeHigh[seqSbSize] + numMiH - 1) / numMiH;

    std::int32_t baseBlockCount = 0;
    double logSum = 0.0;

    for (int row = miRow / numMiW; row < numRows && row < miRow / numMiW + numBrows; ++row) {
        for (int col = miColSr / numMiH; col < numCols && col < miColSr / numMiH + numBcols; ++col) {
            const int index = row * numCols + col;
            logSum += std::log(tplRdmultScalingFactors[index]);
            ++baseBlockCount;
        }
    }

    const int bitDepth = svtEffectiveHbdMd(hbdMd) ? 10 : 8;
    const double origRdmult = (double)computeRdMult(ppcs, (std::uint8_t)ppcs.baseQIdx, (std::uint8_t)ppcs.baseQIdx,
                                                    bitDepth, false, false);
    const double newRdmult = (double)computeRdMult(ppcs, (std::uint8_t)sb.qindex, meQIndex, bitDepth, false, false);
    const double scalingFactor = newRdmult / origRdmult;
    //double scale_adj = exp(log(scaling_factor) - log_sum / base_block_count);
    const double scaleAdj = scalingFactor / std::exp(logSum / (double)baseBlockCount);

    for (int row = miRow / numMiW; row < numRows && row < miRow / numMiW + numBrows; ++row) {
        for (int col = miColSr / numMiH; col < numCols && col < miColSr / numMiH + numBcols; ++col) {
            const int index = row * numCols + col;
            tplSbRdmultScalingFactors[index] =
                scaleAdj * tplRdmultScalingFactors[index];
        }
    }
    ppcs.blkLambdaTuning = true;
}

// svt_aom_sb_qp_derivation_tpl_la (rc_aq.c:511-548): verbatim.
void sbQpDerivationTplLa(PcsCarrier& ppcs, int bitDepth, std::uint16_t sbCntScs, std::uint16_t sbCntPcs,
                         bool frameSuperresEnabled, bool frameResizeEnabled, bool r0DeltaQpQuant,
                         bool r0DeltaQpMd, bool tplIsValid, const double* tplBeta, SbLambdaView* sbs,
                         const std::uint8_t* b64MeQindex, const double* tplRdmultScalingFactors,
                         double* tplSbRdmultScalingFactors, int superresDenom, int enhancedUnscaledWidth,
                         int miRows, int synthBlkSize, int seqSbSize, bool hbdMd) {
    if (r0DeltaQpQuant) {
        ppcs.deltaQPresent = true;
    }

    // super res pictures scaled with different sb count, should use
    // sb_total_count for each picture
    std::uint16_t sbCnt = sbCntScs;
    if (frameSuperresEnabled || frameResizeEnabled) {
        sbCnt = sbCntPcs;
    }
    if (r0DeltaQpMd && tplIsValid == true) {
        for (std::uint32_t sbAddr = 0; sbAddr < sbCnt; ++sbAddr) {
            const double beta = tplBeta[sbAddr];
            int offset = getDeltaqOffset(bitDepth, sbs[sbAddr].qindex, beta, ppcs.sliceType == kIslice);
            offset = std::min(offset, 9 * 4 - 1);
            offset = std::max(offset, -9 * 4 + 1);

            // read back SB qindex value, and add TPL boost on top
            // q_index 0 is lossless, and is currently not supported in
            // SVT-AV1
            sbs[sbAddr].qindex =
                (std::int16_t)clip3((int)((std::int16_t)sbs[sbAddr].qindex + (std::int16_t)offset), 1, kMaxQ);

            sbSetupLambda(ppcs, sbs[sbAddr], b64MeQindex[sbs[sbAddr].index], tplRdmultScalingFactors,
                          tplSbRdmultScalingFactors, superresDenom, enhancedUnscaledWidth, miRows, synthBlkSize,
                          seqSbSize, hbdMd);
        }
    }
}

// ---- A9E S20: rc_vbr_cbr.c svt_av1_rc_process_rate_allocation
// (:779-806): verbatim; the composition walks the landed callees.

// svt_av1_rc_process_rate_allocation (rc_vbr_cbr.c:779-806): verbatim.
void rcProcessRateAllocation(RcControl& rc, RcConfig& rcCfg, PcsCarrier& pcs, TwoPassCarrier& twopass,
                             RcIntervalParamCarrier& rcParam, FirstpassStatsCarrier* totalStats,
                             FirstpassStatsCarrier* totalLeftStats, const FirstpassStatsCarrier* statsInStart,
                             bool resetGate, std::int64_t bandwidth, std::int64_t targetBitRate,
                             double newFramerate, int frameRateNumerator, int frameRateDenominator,
                             int hierarchicalLevels, int vbrmaxSection, int vbrminSection, int intraPeriodLength,
                             int mbRows, int ladMg, int framesInSw, bool gopConstraintRc, int encoderBitDepth,
                             bool firstPassDownsample, int maxInputLumaWidth, int maxInputLumaHeight,
                             int inputResolution, GfGroupMemberView* gfGroup, GfGroupPocView* gfGroupPoc,
                             bool headIncompMgFrame, std::int64_t& lastFrameAccumulated, double totalStatsCount,
                             bool rtc, bool resizeDynamic, bool singlePass, bool lowDelay,
                             const std::function<void()>& reinitRc) {
    if (resetGate) {
        setRcBufferSizes(rc, rcCfg, bandwidth);
        reinitRc();  // svt_av1_rc_init(scs) - the seam closure consumes
                     // the frame-rate pair + the rcInit walls caller-side
    }
    (void)frameRateNumerator;    // the reinitRc seam's walls
    (void)frameRateDenominator;  // the reinitRc seam's walls

    const int updateType = pcs.updateType;
    if (pcs.tplCtrls.enable && pcs.r0 != 0 &&
        (updateType == kSvtAv1KfUpdate || updateType == kSvtAv1GfUpdate || updateType == kSvtAv1ArfUpdate)) {
        processTplStatsFrameKfGfuBoost(pcs, rc, inputResolution);
    }

    if (rcCfg.mode == kRcCbr) {
        ResizePendingCarrier pending{};
        onePassRtRateAlloc(rc, rcCfg, pcs, newFramerate, rtc, resizeDynamic, singlePass, lowDelay,
                           false /* rcResetFlag */, intraPeriodLength, maxInputLumaWidth, maxInputLumaHeight,
                           0 /* frameUpdated */, pending);
    } else {
        // (the stat_file_mutex block/release pair :792/:802 - the named
        // park)

        restoreParam(pcs, rc, twopass, statsInStart, totalStats, lastFrameAccumulated, rcParam,
                     false /* enableDecOrder */, false /* lapRc */, gopConstraintRc, hierarchicalLevels,
                     intraPeriodLength, ladMg);
        processRcStat(pcs, rc, rcCfg, twopass, totalStats, totalLeftStats, statsInStart, gfGroup, gfGroupPoc,
                      headIncompMgFrame, false /* lapRc */, 1 /* passes */, encoderBitDepth, rcCfg.underShootPct,
                      rcCfg.overShootPct, firstPassDownsample, maxInputLumaWidth, maxInputLumaHeight,
                      intraPeriodLength, rcParam, targetBitRate, newFramerate, vbrmaxSection, vbrminSection,
                      mbRows, ladMg, framesInSw, false /* encSecondPass */, gopConstraintRc);
        av1SetTargetRate(rc, pcs, (std::int64_t)totalStatsCount);
        storeParam(twopass, rcParam);
    }
}

namespace {

// the shared sliding-window walk (crfAssignMaxRate's :60-:74 shape):
// the start/end derivation, the two-pass clamp, the max-bits bump and
// the spent/coded loop.
struct CrfWindow {
    int framesInSw;
    std::int64_t maxBitsSw;
    std::int64_t spentBitsSw;
    int codedFramesNumSw;
};

CrfWindow crfWindowScan(const CodedFramesQueueCarrier& queue, std::uint64_t pictureNumber, int framesInSwIn,
                        std::uint8_t scsPasses, double totalStatsCount, std::int64_t maxBitRate, double frameRate,
                        int mbrOverShootPct) {
    CrfWindow w{};
    w.framesInSw = framesInSwIn;
    std::int64_t spentBitsSw = 0;
    int codedFramesNumSw = 0;
    const int startIndex =
        (int)(((std::uint64_t)pictureNumber / (std::uint64_t)framesInSwIn) * (std::uint64_t)framesInSwIn) %
        kCodedFramesStatQueueMaxDepth;
    int endIndex = startIndex + framesInSwIn;
    w.framesInSw = (scsPasses > 1) ? std::min(endIndex, (int)totalStatsCount) - startIndex : framesInSwIn;
    std::int64_t maxBitsSw = (std::int64_t)(maxBitRate * ((double)w.framesInSw / frameRate));
    maxBitsSw += maxBitsSw * mbrOverShootPct / 100;
    for (int index = startIndex; index < endIndex; index++) {
        const int queueEntryIndex =
            (index > kCodedFramesStatQueueMaxDepth - 1) ? index - kCodedFramesStatQueueMaxDepth : index;
        const std::int64_t bits = queue.frameTotalBitActual[queueEntryIndex];
        spentBitsSw += (bits > 0) ? bits : 0;
        codedFramesNumSw += (bits > 0) ? 1 : 0;
    }
    w.maxBitsSw = maxBitsSw;
    w.spentBitsSw = spentBitsSw;
    w.codedFramesNumSw = codedFramesNumSw;
    return w;
}

}  // namespace

// capped_crf_reencode (rc_crf_cqp.c:582-671): verbatim.
void cappedCrfReencode(RcControl& rc, PcsCarrier& pcs, const CodedFramesQueueCarrier& queue, int* q,
                       std::int64_t maxBitRate, double frameRate, int mbrOverShootPct, int qp, int minQpAllowed,
                       int maxQpAllowed, std::uint8_t scsPasses, double totalStatsCount) {
    const CrfWindow w =
        crfWindowScan(queue, pcs.pictureNumber, (int)rc.rateAveragePeriod, scsPasses, totalStatsCount, maxBitRate,
                      frameRate, mbrOverShootPct);
    const std::int64_t availableBitSw = std::max(w.maxBitsSw - w.spentBitsSw, (std::int64_t)0);

    const int remainingFrames = w.framesInSw - w.codedFramesNumSw;
    const int availableBitRatio = (int)(100 * availableBitSw / w.maxBitsSw);
    const int availableFramesRatio = 100 * remainingFrames / w.framesInSw;

    const int worstQuality = kQuantizerToQindex[maxQpAllowed];
    if (*q < worstQuality && pcs.projectedFrameSize > pcs.maxFrameSize && pcs.temporalLayerIndex == 0) {
        const int refQindex = rc.activeWorstQuality;
        const double refQ = convertQindexToQ(refQindex, pcs.encoderBitDepth);
        const std::int64_t refBits = (std::int64_t)pcs.projectedFrameSize;
        const std::int64_t targetBits = pcs.maxFrameSize;
        int low = rc.bestQuality;
        int high = rc.worstQuality;

        while (low < high) {
            const int mid = (low + high) >> 1;
            const double qTmp1 = convertQindexToQ(mid, pcs.encoderBitDepth);
            const int midBits = (int)(refBits * refQ / qTmp1);

            if (midBits > targetBits) {
                low = mid + 1;
            } else {
                high = mid;
            }
        }
        const int tmpQ = low;

        RcConfig localCfg{};
        localCfg.minQpAllowed = minQpAllowed;
        localCfg.maxQpAllowed = maxQpAllowed;
        rc.activeWorstQuality = clampQindex(localCfg, tmpQ);
        pcs.topIndex = rc.activeWorstQuality;
        pcs.qHigh = rc.activeWorstQuality;
    }
    // Decrease the active worse quality based on the projected frame
    // size and max frame size
    else if (pcs.projectedFrameSize < pcs.maxFrameSize && pcs.temporalLayerIndex == 0 &&
             pcs.loopCount == 0 && rc.activeWorstQuality > kQuantizerToQindex[qp] &&
             (availableBitRatio > availableFramesRatio)) {
        if (pcs.projectedFrameSize < pcs.maxFrameSize / 3) {
            rc.activeWorstQuality -= rc.activeWorstQuality / 5;
        } else if (pcs.projectedFrameSize < pcs.maxFrameSize / 2) {
            rc.activeWorstQuality -= rc.activeWorstQuality / 8;
        } else if (pcs.projectedFrameSize < 2 * pcs.maxFrameSize / 3) {
            rc.activeWorstQuality -= rc.activeWorstQuality / 12;
        }

        rc.activeWorstQuality =
            clip3(rc.activeWorstQuality, (int)kQuantizerToQindex[qp], (int)kQuantizerToQindex[maxQpAllowed]);
    }
    (void)q;
}

// svt_av1_coded_frames_stat_calc (rc_crf_cqp.c:672-781): verbatim.
void codedFramesStatCalc(RcControl& rc, PcsCarrier& pcs, CodedFramesQueueCarrier& queue,
                         std::uint32_t& queueHeadIndex, double frameRate, double maxBitRate,
                         bool endOfSequenceFlag) {
    (void)frameRate;
    (void)maxBitRate;
    bool moveSlideWindowFlag = true;
    // Determine offset from the Head Ptr
    int queueEntryIndex =
        (int)(pcs.pictureNumber - (std::uint64_t)queue.entries[queueHeadIndex].pictureNumber);
    queueEntryIndex += (int)queueHeadIndex;
    queueEntryIndex = (queueEntryIndex > kCodedFramesStatQueueMaxDepth - 1)
        ? queueEntryIndex - kCodedFramesStatQueueMaxDepth
        : queueEntryIndex;

    CodedFramesStatsEntryView* queueEntryPtr = &queue.entries[queueEntryIndex];
    queueEntryPtr->frameTotalBitActual = (std::int64_t)pcs.totalNumBits;
    queueEntryPtr->pictureNumber = pcs.pictureNumber;
    queueEntryPtr->endOfSequenceFlag = endOfSequenceFlag;

    moveSlideWindowFlag = true;
    while (moveSlideWindowFlag) {
        {
            bool eosFlag = true;
            // Check if the sliding window condition is valid
            std::uint32_t queueEntryIndexTemp = queueHeadIndex;
            if (queue.entries[queueEntryIndexTemp].frameTotalBitActual != -1) {
                eosFlag = queue.entries[queueEntryIndexTemp].endOfSequenceFlag;
            } else {
                eosFlag = false;
            }
            while (moveSlideWindowFlag && !eosFlag &&
                   queueEntryIndexTemp < queueHeadIndex + (std::uint32_t)rc.rateAveragePeriod) {
                const std::uint32_t queueEntryIndexTemp2 =
                    (queueEntryIndexTemp > kCodedFramesStatQueueMaxDepth - 1)
                        ? queueEntryIndexTemp - kCodedFramesStatQueueMaxDepth
                        : queueEntryIndexTemp;

                moveSlideWindowFlag = moveSlideWindowFlag &&
                    (queue.entries[queueEntryIndexTemp2].frameTotalBitActual != -1);

                if (queue.entries[queueEntryIndexTemp2].frameTotalBitActual != -1) {
                    // check if it is the last frame. If we have reached
                    // the last frame, we would output the buffered
                    // frames in the Queue.
                    eosFlag = queue.entries[queueEntryIndexTemp2].endOfSequenceFlag;
                } else {
                    eosFlag = false;
                }
                queueEntryIndexTemp++;
            }
        }
        if (moveSlideWindowFlag) {
            // get a new entry spot
            queueEntryPtr = &queue.entries[queueHeadIndex];
            // (the max/min_bit_actual_per_gop block is the reference's
            // own #if DEBUG_RC_CAP_LOG - dead in the reference build;
            // named park)

            // Reset the Queue Entry
            queueEntryPtr->pictureNumber += kCodedFramesStatQueueMaxDepth;
            queueEntryPtr->frameTotalBitActual = -1;

            // Increment the Queue head Ptr
            queueHeadIndex = (queueHeadIndex == kCodedFramesStatQueueMaxDepth - 1)
                ? 0
                : queueHeadIndex + 1;
        }
    }
}

// store_param (rc_vbr_cbr.c:766-778): verbatim.
void storeParam(const TwoPassCarrier& twopass, RcIntervalParamCarrier& rcParam) {
    rcParam.kfGroupBits = twopass.kfGroupBits;
    rcParam.kfGroupErrorLeft = twopass.kfGroupErrorLeft;
}

// restore_two_pass_param (rc_vbr_cbr.c:689-724): verbatim.
void restoreTwoPassParam(PcsCarrier& pcs, RcControl& rc, TwoPassCarrier& twopass,
                         const FirstpassStatsCarrier* statsInStart, FirstpassStatsCarrier* totalStats,
                         std::int64_t& lastFrameAccumulated, RcIntervalParamCarrier& rcParam,
                         bool enableDecOrder, bool lapRc, bool gopConstraintRc) {
    (void)rc;
    if (enableDecOrder == 1 && lapRc && pcs.temporalLayerIndex == 0) {
        for (std::uint64_t numFrames = pcs.statsInOffset; numFrames < pcs.statsInEndOffset; ++numFrames) {
            const FirstpassStatsCarrier* curFrame = statsInStart + numFrames;
            if ((std::int64_t)curFrame->frame > lastFrameAccumulated) {
                accumulateStats(totalStats, curFrame);
                lastFrameAccumulated = (std::int64_t)curFrame->frame;
            }
        }
    }

    // The walk rewire: stats_in = start + offset; stats_in_end = start +
    // end_offset - the base-relative window (count = end - offset, pos 0).
    twopass.statsIn = statsInStart + pcs.statsInOffset;
    twopass.statsInCount = (int)pcs.statsInEndOffset - (int)pcs.statsInOffset;
    twopass.statsInPos = 0;
    twopass.kfGroupBits = rcParam.kfGroupBits;
    twopass.kfGroupErrorLeft = rcParam.kfGroupErrorLeft;
    if (gopConstraintRc) {
        twopass.extendMinq = rcParam.extendMinq;
        twopass.extendMaxq = rcParam.extendMaxq;
        twopass.extendMinqFast = rcParam.extendMinqFast;
        rc.vbrBitsOffTarget = rcParam.vbrBitsOffTarget;
        rc.vbrBitsOffTargetFast = rcParam.vbrBitsOffTargetFast;
        rc.rollingTargetBits = rcParam.rollingTargetBits;
        rc.rollingActualBits = rcParam.rollingActualBits;
        rc.rateErrorEstimate = rcParam.rateErrorEstimate;
        rc.totalActualBits = rcParam.totalActualBits;
        rc.totalTargetBits = rcParam.totalTargetBits;
    }
}

// restore_param (rc_vbr_cbr.c:725-765): the composition.
void restoreParam(PcsCarrier& pcs, RcControl& rc, TwoPassCarrier& twopass,
                  const FirstpassStatsCarrier* statsInStart, FirstpassStatsCarrier* totalStats,
                  std::int64_t& lastFrameAccumulated, RcIntervalParamCarrier& rcParam,
                  bool enableDecOrder, bool lapRc, bool gopConstraintRc, int scsHierarchicalLevels,
                  int intraPeriodLength, int ladMg) {
    if (gopConstraintRc && rcParam.firstPoc == (std::uint64_t)pcs.pictureNumber) {
        rcParam.rollingTargetBits = rc.avgFrameBandwidth;
        rcParam.rollingActualBits = rc.avgFrameBandwidth;
    }

    restoreTwoPassParam(pcs, rc, twopass, statsInStart, totalStats, lastFrameAccumulated, rcParam,
                        enableDecOrder, lapRc, gopConstraintRc);

    int keyMax = intraPeriodLength + 1;
    const std::int64_t lastFrameDiff =
        (int)(twopass.statsIn[twopass.statsInCount - 1].frame - pcs.lastIdrPicture + 1);
    if (lapRc) {
        if (scsHierarchicalLevels != pcs.hierarchicalLevels || pcs.endOfSequenceRegion) {
            keyMax = (int)std::min((std::int64_t)keyMax, lastFrameDiff);
        }
    } else {
        keyMax = (int)std::min((std::int64_t)keyMax, lastFrameDiff);
    }

    // For the last minigop of the sequence, when look ahead is not long
    // enough to find the GOP size, the GOP size is set to kf_cfg->
    // key_freq_max and the kf_group_bits is calculated based on that.
    // However, when we get closer to the end, the end of sequence will be
    // in the look ahead and frames_to_key is updated. In this case,
    // kf_group_bits is calculated based on the new GOP size
    rc.framesSinceKey = (int)(pcs.decodeOrder - (std::uint64_t)pcs.lastIdrPicture);
    rc.framesToKey = keyMax - rc.framesSinceKey;
    if (lapRc && ((intraPeriodLength + 1) != rc.framesSinceKey) &&
        (ladMg + 1) * (1 << scsHierarchicalLevels) < intraPeriodLength &&
        (scsHierarchicalLevels != pcs.hierarchicalLevels || pcs.endOfSequenceRegion) &&
        !rcParam.endOfSeqSeen) {
        twopass.kfGroupBits = (std::int64_t)rc.framesToKey * twopass.kfGroupBits /
            (intraPeriodLength + 1 - rc.framesSinceKey);
        rcParam.endOfSeqSeen = 1;
    }
}

// ---- A9E S3: rc_process.c get_ref_intra/skip/hp_percentage (:65-142) ----

// get_ref_intra_percentage (rc_process.c:65-94): verbatim; the uint8 +=
// storage quirk preserved (int promotion, uint8 truncation).
void getRefIntraPercentage(int sliceType, bool refList1CountTry, const RefStatsView& refL0,
                           const RefStatsView& refL1, std::uint8_t& intraPerc) {
    if (sliceType == kIslice) {
        intraPerc = 100;
        return;
    }

    std::uint8_t iperc = 0;
    std::uint8_t refCnt = 0;
    if (refL0.sliceType != kIslice) {
        iperc = refL0.intraCodedArea;
        refCnt++;
    }
    if (sliceType == kBslice && refList1CountTry) {
        if (refL1.sliceType != kIslice) {
            iperc += refL1.intraCodedArea;
            refCnt++;
        }
    }

    if (refCnt) {
        intraPerc = (std::uint8_t)(iperc / refCnt);
    } else {
        intraPerc = 0;
    }
}

// get_ref_skip_percentage (rc_process.c:95-116): verbatim.
void getRefSkipPercentage(int sliceType, bool refList1CountTry, const RefStatsView& refL0,
                          const RefStatsView& refL1, std::uint8_t& skipArea) {
    if (sliceType == kIslice) {
        skipArea = 0;
        return;
    }

    std::uint8_t skipPerc = 0;

    skipPerc += (refL0.sliceType == kIslice) ? 0 : refL0.skipCodedArea;
    if (sliceType == kBslice && refList1CountTry) {
        skipPerc += (refL1.sliceType == kIslice) ? 0 : refL1.skipCodedArea;

        // if have two frames, divide the skip_perc by 2 to get the avg
        // skip area
        skipPerc >>= 1;
    }
    skipArea = skipPerc;
}

// get_ref_hp_percentage (rc_process.c:117-142): verbatim.
void getRefHpPercentage(int sliceType, bool refList1CountTry, const RefStatsView& refL0,
                        const RefStatsView& refL1, std::int16_t& hpArea) {
    if (sliceType == kIslice) {
        hpArea = -1;
        return;
    }

    const std::int8_t hpPercL0 = refL0.sliceType == kIslice ? (std::int8_t)-1 : refL0.hpCodedArea;

    std::int8_t hpPercL1 = -1;
    if (sliceType == kBslice && refList1CountTry) {
        hpPercL1 = refL1.sliceType == kIslice ? (std::int8_t)-1 : refL1.hpCodedArea;
    }
    if (hpPercL0 == -1 && hpPercL1 == -1) {
        hpArea = -1;
    } else if (hpPercL1 == -1) {
        hpArea = hpPercL0;
    } else if (hpPercL0 == -1) {
        hpArea = hpPercL1;
    } else {
        hpArea = (std::int16_t)((hpPercL0 + hpPercL1) >> 1);
    }
}

// av1_gop_bit_allocation_same_pred (pass2_strategy.c:226-237): verbatim.
// The C arithmetic: int64 * uint64 -> uint64 (the product wraps mod 2^64
// exactly like the reference), / double -> the uint64 converts to double
// for the division, then the (int) cast truncates.
void av1GopBitAllocationSamePred(const PcsCarrier& pcs, GfGroupMemberView* gfGroup, std::int64_t gfGroupBits,
                                 double gfGroupErr) {
    // For key frames the frame target rate is already set
    const int frameIndex = (pcs.sliceType == kIslice) ? 1 : 0;
    for (int idx = frameIndex; idx < pcs.gfInterval; ++idx) {
        gfGroup[idx].baseFrameTarget =
            (int)((std::uint64_t)gfGroupBits * gfGroup[idx].totalNumBits / gfGroupErr);
    }
}

// gf_group_rate_assingment (pass2_strategy.c:475-510): the composition.
void gfGroupRateAssignment(PcsCarrier& pcs, RcControl& rc, TwoPassCarrier& twopass,
                           FirstpassStatsCarrier thisFrame, GfGroupMemberView* gfGroup,
                           GfGroupStatsCarrier& gfStats, int& useAltRef, std::uint8_t passes,
                           bool encSecondPass, bool lapRc, int vbrmaxSection, int hierarchicalLevels,
                           int intraPeriodLength, int framesInSw, int ladMg, std::int64_t targetBitRate,
                           int mbRows, int encoderBitDepth, bool firstPassDownsample, int maxInputLumaWidth,
                           int maxInputLumaHeight, int underShootPct, int overShootPct, bool gopConstraintRc) {
    const int startPos = twopass.statsInPos;  // reset_fpf_position's arg
    calculateGfStats(pcs, rc, gfStats, thisFrame, useAltRef, twopass);

    // Calculate the bits to be allocated to the gf/arf group as a whole
    rc.gfGroupBits = calculateTotalGfGroupBits(rc, vbrmaxSection, twopass, lapRc, ladMg, hierarchicalLevels,
                                               intraPeriodLength, framesInSw, gfStats.gfGroupErr);
    // Calculate an estimate of the maxq needed for the group.
    calculateActiveWorstQuality(pcs, gfStats, rc, targetBitRate, mbRows, encoderBitDepth, firstPassDownsample,
                                maxInputLumaWidth, maxInputLumaHeight, underShootPct, overShootPct,
                                gopConstraintRc, passes == kEncSinglePass, passes == 2);

    // Adjust KF group bits and error remaining.
    twopass.kfGroupErrorLeft -= (std::int64_t)gfStats.gfGroupErr;

    // Reset the file position.
    twopass.statsInPos = startPos;
    if (passes == 2 && encSecondPass) {
        av1GopBitAllocationSamePred(pcs, gfGroup, rc.gfGroupBits, gfStats.gfGroupErr);
    } else {
        av1GopBitAllocation(pcs, rc, gfGroup, (1 << hierarchicalLevels), pcs.frameType == kKeyFrame, useAltRef,
                            rc.gfGroupBits);
    }
}

// svt_aom_process_rc_stat (pass2_strategy.c:847-879): the pass2 driver.
void processRcStat(PcsCarrier& pcs, RcControl& rc, const RcConfig& rcCfg, TwoPassCarrier& twopass,
                   FirstpassStatsCarrier* totalStats, FirstpassStatsCarrier* totalLeftStats,
                   const FirstpassStatsCarrier* statsInStart, GfGroupMemberView* gfGroup,
                   GfGroupPocView* gfGroupPoc, bool headIncompMgFrame, bool lapRc, std::uint8_t passes,
                   int encoderBitDepth, int underShootPct, int overShootPct, bool firstPassDownsample,
                   int maxInputLumaWidth, int maxInputLumaHeight, int intraPeriodLength,
                   RcIntervalParamCarrier& rcParam, std::int64_t targetBitRate, double newFramerate,
                   int vbrmaxSection, int vbrminSection, int mbRows, int ladMg, int framesInSw,
                   bool encSecondPass, bool gopConstraintRc) {
    FirstpassStatsCarrier thisFrame{};

    processFirstPassStats(pcs, rc, rcCfg, twopass, thisFrame, totalStats, totalLeftStats, statsInStart, lapRc,
                          passes, encoderBitDepth, underShootPct, overShootPct, firstPassDownsample,
                          maxInputLumaWidth, maxInputLumaHeight);

    // Keyframe and section processing.
    if (frameIsIntraOnly(pcs.frameType) && pcs.idrFlag) {
        if (lapRc) {
            lapRcInit(twopass, thisFrame, vbrminSection, vbrmaxSection, targetBitRate, newFramerate);
        }
        // Rate assignment for the next kf group
        kfGroupRateAssignment(pcs, rc, twopass, thisFrame, rcParam, lapRc, intraPeriodLength, targetBitRate,
                              newFramerate, vbrmaxSection, passes);
    }
    // Define a new GF/ARF group. (Should always enter here for key frames).
    isNewGfGroup(pcs, gfGroupPoc, headIncompMgFrame);
    if (pcs.isNewGfGroup) {
        // For 1 pass VBR, as the look ahead moves, the kf_group_error_left
        // changes. It is because in modified_error calculation, av_weight
        // and av_err depend on total_stats, which gets updated. So, we
        // recalculate kf_group_error_left for each mini gop except the
        // first one after KF
        if (!(frameIsIntraOnly(pcs.frameType) && pcs.idrFlag) && lapRc) {
            twopass.kfGroupErrorLeft = (int)lapRcGroupErrorCalc(twopass, thisFrame, rc.framesToKey);
        }

        GfGroupStatsCarrier gfStats{};
        int useAltRef = 0;
        gfGroupRateAssignment(pcs, rc, twopass, thisFrame, gfGroup, gfStats, useAltRef, passes, encSecondPass,
                              lapRc, vbrmaxSection, pcs.hierarchicalLevels, intraPeriodLength, framesInSw,
                              ladMg, targetBitRate, mbRows, encoderBitDepth, firstPassDownsample,
                              maxInputLumaWidth, maxInputLumaHeight, underShootPct, overShootPct,
                              gopConstraintRc);
    }
}

// lap_rc_init (pass2_strategy.c:512-555): verbatim; DOUBLE_DIVIDE_CHECK
// (firstpass.h:23) inlined.
void lapRcInit(TwoPassCarrier& twopass, FirstpassStatsCarrier thisFrame, std::int64_t vbrminSection,
               std::int64_t vbrmaxSection, std::int64_t targetBitRate, double newFramerate) {
    int numStats = 0;
    double modifiedErrorTotal = 0.0;
    double codedErrorTotal = 0.0;
    const int startPosition = twopass.statsInPos;
    const FirstpassStatsCarrier thisFrameRef = thisFrame;

    // loop over the look ahead and calculate the coded error
    while (twopass.statsInPos <= twopass.statsInCount) {
        // Accumulate total number of stats available till end of the look ahead
        numStats++;
        // Accumulate error.
        codedErrorTotal += thisFrame.codedError;
        // Load the next frame's stats.
        if (EOF == inputStats(twopass, thisFrame)) {
            break;
        }
    }
    // Calculate modified_error_min and modified_error_max which is needed in
    // modified_error_total calculation
    const double avgError = codedErrorTotal / (numStats < 0 ? numStats - 0.000001 : numStats + 0.000001);

    twopass.modifiedErrorMin = (avgError * (double)vbrminSection) / 100;
    twopass.modifiedErrorMax = (avgError * (double)vbrmaxSection) / 100;
    twopass.statsInPos = startPosition;
    thisFrame = thisFrameRef;

    // loop over the look ahead and calculate the modified_error_total
    while (twopass.statsInPos <= twopass.statsInCount) {
        // Accumulate error.
        modifiedErrorTotal += calculateModifiedErr(twopass.hasTotalStats, thisFrame.statStruct.totalNumBits);
        // Load the next frame's stats.
        if (EOF == inputStats(twopass, thisFrame)) {
            break;
        }
    }

    twopass.modifiedErrorLeft = modifiedErrorTotal;
    twopass.bitsLeft += (std::int64_t)(numStats * ((double)targetBitRate / newFramerate));
    twopass.statsInPos = startPosition;
}

// lap_rc_group_error_calc (pass2_strategy.c:562-581): verbatim.
double lapRcGroupErrorCalc(TwoPassCarrier& twopass, FirstpassStatsCarrier thisFrame, int framesToKey) {
    int numStats = 0;
    double modifiedErrorTotal = 0.0;
    const int startPosition = twopass.statsInPos;

    // loop over the look ahead and calculate the modified_error_total
    while (twopass.statsInPos <= twopass.statsInCount && numStats < framesToKey) {
        numStats++;
        // Accumulate error.
        modifiedErrorTotal += calculateModifiedErr(twopass.hasTotalStats, thisFrame.statStruct.totalNumBits);
        // Load the next frame's stats.
        if (EOF == inputStats(twopass, thisFrame)) {
            break;
        }
    }
    twopass.statsInPos = startPosition;
    return modifiedErrorTotal;
}

// set_kf_interval_variables (pass2_strategy.c:594-627): verbatim.
void setKfIntervalVariables(TwoPassCarrier& twopass, FirstpassStatsCarrier& thisFrame, double* kfGroupErr,
                            int numFramesToDetectScenecut, bool lapRc, bool endOfSequenceRegion,
                            int intraPeriodLength, RcControl& rc, RcIntervalParamCarrier& rcParam) {
    int framesToKey = 0;
    if (numFramesToDetectScenecut == 0) {
        return;
    }

    while (twopass.statsInPos <= twopass.statsInCount && framesToKey < numFramesToDetectScenecut) {
        // Accumulate kf group error.
        if (kfGroupErr != NULL) {
            *kfGroupErr += calculateModifiedErr(twopass.hasTotalStats, thisFrame.statStruct.totalNumBits);
        }

        ++framesToKey;
        if (EOF == inputStats(twopass, thisFrame)) {
            break;
        }
    }
    if (lapRc && endOfSequenceRegion) {
        rcParam.endOfSeqSeen = 1;
    }
    if (lapRc && !endOfSequenceRegion) {
        rc.framesToKey = intraPeriodLength + 1;
    } else {
        rc.framesToKey = (intraPeriodLength + 1) < framesToKey ? (intraPeriodLength + 1) : framesToKey;
    }
}

// get_kf_group_bits (pass2_strategy.c:629-642): verbatim.
std::int64_t getKfGroupBits(bool lapRc, int framesInSw, int intraPeriodLength, bool endOfSequenceRegion,
                            const RcControl& rc, const TwoPassCarrier& twopass, double kfGroupErr) {
    std::int64_t kfGroupBits;
    if (lapRc && framesInSw < intraPeriodLength && !endOfSequenceRegion) {
        kfGroupBits = (std::int64_t)rc.framesToKey * rc.avgFrameBandwidth;
    } else {
        kfGroupBits = (std::int64_t)(twopass.bitsLeft * (kfGroupErr / twopass.modifiedErrorLeft));
    }

    return kfGroupBits;
}

// kf_group_rate_assingment (pass2_strategy.c:651-742): verbatim.
void kfGroupRateAssignment(PcsCarrier& pcs, RcControl& rc, TwoPassCarrier& twopass,
                           FirstpassStatsCarrier thisFrame, RcIntervalParamCarrier& rcParam, bool lapRc,
                           int intraPeriodLength, std::int64_t targetBitRate, double newFramerate,
                           int vbrmaxSection, std::uint8_t passes) {
    int kfBits = 0;
    double kfModErr;
    double kfGroupErr = 0.0;
    int framesToKeyClipped = INT_MAX;
    std::int64_t kfGroupBitsClipped = INT64_MAX;

    rc.framesSinceKey = 0;
    rc.framesSinceCdfUpdate = 0;
    const int startPosition = twopass.statsInPos;

    twopass.kfGroupBits = 0;        // Total bits available to kf group
    twopass.kfGroupErrorLeft = 0;   // Group modified error score.
    kfModErr = calculateModifiedErr(twopass.hasTotalStats, thisFrame.statStruct.totalNumBits);
    setKfIntervalVariables(twopass, thisFrame, &kfGroupErr, intraPeriodLength + 1, lapRc,
                           pcs.endOfSequenceRegion, intraPeriodLength, rc, rcParam);

    // Calculate the number of bits that should be assigned to the kf group.
    if ((twopass.bitsLeft > 0 && twopass.modifiedErrorLeft > 0.0) || lapRc) {
        // Maximum number of bits for a single normal frame (not key frame).
        const int maxBits = frameMaxBits(rc, vbrmaxSection);

        // Maximum number of bits allocated to the key frame group.
        std::int64_t maxGrpBits;

        // Default allocation based on bits left and relative
        // complexity of the section.
        twopass.kfGroupBits = getKfGroupBits(lapRc, pcs.framesInSw, intraPeriodLength, pcs.endOfSequenceRegion, rc,
                                             twopass, kfGroupErr);
        // Clip based on maximum per frame rate defined by the user.
        maxGrpBits = (std::int64_t)maxBits * (std::int64_t)rc.framesToKey;
        if (twopass.kfGroupBits > maxGrpBits) {
            twopass.kfGroupBits = maxGrpBits;
        }
    } else {
        twopass.kfGroupBits = 0;
    }
    twopass.kfGroupBits = twopass.kfGroupBits > 0 ? twopass.kfGroupBits : 0;
    if (lapRc) {
        // For 1 PASS VBR, as the lookahead is moving, the bits left is
        // recalculated for the next KF. The second term is added again as it
        // is part of look ahead of the next KF
        twopass.bitsLeft -= (twopass.kfGroupBits +
                             (std::int64_t)(((std::int64_t)pcs.framesInSw - (std::int64_t)rc.framesToKey) *
                                            ((double)targetBitRate / newFramerate)));
    } else {
        twopass.bitsLeft = twopass.bitsLeft - twopass.kfGroupBits > 0 ? twopass.bitsLeft - twopass.kfGroupBits : 0;
    }
    if (lapRc) {
        // In the case of single pass based on LAP, frames to key may have an
        // inaccurate value, and hence should be clipped to an appropriate
        // interval.
        framesToKeyClipped = (int)(kMaxKfBitsIntervalSinglePass * newFramerate);
        // This variable calculates the bits allocated to kf_group with a
        // clipped frames_to_key.
        if (rc.framesToKey > framesToKeyClipped) {
            kfGroupBitsClipped = (std::int64_t)((double)twopass.kfGroupBits * framesToKeyClipped /
                                                rc.framesToKey);
        }
    }
    // Reset the first pass file position.
    twopass.statsInPos = startPosition;

    // Store the zero motion percentage
    twopass.kfZeroMotionPct = 0;
    // Work out how many bits to allocate for the key frame itself.
    // In case of LAP enabled for VBR, if the frames_to_key value is
    // very high, we calculate the bits based on a clipped value of
    // frames_to_key.
    if (passes == 2) {
        kfBits = (int)(twopass.kfGroupBits * twopass.statsIn[twopass.statsInPos - 1].statStruct.totalNumBits /
                       kfGroupErr);
    } else {
        const int ftkMin = rc.framesToKey < framesToKeyClipped ? rc.framesToKey : framesToKeyClipped;
        const std::int64_t bitsMin = twopass.kfGroupBits < kfGroupBitsClipped ? twopass.kfGroupBits
                                                                              : kfGroupBitsClipped;
        kfBits = calculateBoostBits(ftkMin - 1, rc.kfBoost, bitsMin);
    }

    twopass.kfGroupBits -= kfBits;

    // Save the bits to spend on the key frame.
    pcs.baseFrameTarget = kfBits;

    // Note the total error score of the kf group minus the key frame itself.
    twopass.kfGroupErrorLeft = (std::int64_t)(kfGroupErr - kfModErr);

    // Adjust the count of total modified error left.
    // The count of bits left is adjusted elsewhere based on real coded frame
    // sizes.
    twopass.modifiedErrorLeft -= kfGroupErr;
}

// process_first_pass_stats (pass2_strategy.c:761-819): verbatim.
void processFirstPassStats(const PcsCarrier& pcs, RcControl& rc, const RcConfig& rcCfg, TwoPassCarrier& twopass,
                           FirstpassStatsCarrier& thisFrame, FirstpassStatsCarrier* totalStats,
                           FirstpassStatsCarrier* totalLeftStats, const FirstpassStatsCarrier* statsInStart,
                           bool lapRc, std::uint8_t passes, int encoderBitDepth, int underShootPct,
                           int overShootPct, bool firstPassDownsample, int maxInputLumaWidth,
                           int maxInputLumaHeight) {
    if (pcs.pictureNumber == 0 && totalStats != nullptr && totalLeftStats != nullptr) {
        if (lapRc) {
            /*
             * Accumulate total_stats using available limited number of stats,
             * and assign it to total_left_stats.
             */
            *totalLeftStats = *totalStats;
        }
        // Special case code for first frame.
        const int sectionTargetBandwidth =
            getSectionTargetBandwidth(rc, lapRc, totalStats->count, (int)pcs.pictureNumber, twopass.bitsLeft);
        const double sectionLength = totalLeftStats->count;
        const double sectionError = totalLeftStats->codedError / sectionLength;
        int tmpQ;
        if (passes == 2) {
            const int refQindex = statsInStart->statStruct.worstQindex;
            const double refQ = convertQindexToQ(refQindex, encoderBitDepth);
            const std::int64_t refGfGroupBits = (std::int64_t)(totalStats->statStruct.totalNumBits);
            const std::int64_t targetGfGroupBits = twopass.bitsLeft;
            {
                int low = rc.bestQuality;
                int high = rc.worstQuality;

                while (low < high) {
                    const int mid = (low + high) >> 1;
                    const double q = convertQindexToQ(mid, encoderBitDepth);
                    const int midBits = (int)(refGfGroupBits * refQ / q);

                    if (midBits > targetGfGroupBits) {
                        low = mid + 1;
                    } else {
                        high = mid;
                    }
                }
                tmpQ = low;
            }
        } else {
            tmpQ = getTwopassWorstQuality(firstPassDownsample, maxInputLumaWidth, maxInputLumaHeight, sectionError, 0,
                                          sectionTargetBandwidth, kDefaultGrpWeight, encoderBitDepth, underShootPct,
                                          overShootPct, rc.bestQuality, rc.worstQuality);
        }

        rc.activeWorstQuality = tmpQ;
        rc.avgFrameQindex[kInterFrame] = tmpQ;
        rc.avgFrameQindex[kKeyFrame] = (tmpQ + rcCfg.bestAllowedQ) / 2;
    }

    if (EOF == inputStats(twopass, thisFrame)) {
        return;
    }

    // Update the total stats remaining structure.
    if (totalLeftStats != nullptr) {
        subtractStats(*totalLeftStats, thisFrame);
    }
}

// is_new_gf_group (pass2_strategy.c:823-845): verbatim.
void isNewGfGroup(PcsCarrier& pcs, GfGroupPocView* gfGroup, bool incompMgFrame) {
    pcs.isNewGfGroup = 0;
    if (!incompMgFrame) {
        pcs.isNewGfGroup = pcs.gfUpdateDue ? 1 : 0;
    } else {
        for (int picI = 0; picI < pcs.gfInterval; ++picI) {
            // For P-pictures, since the pictures might get released and
            // replaced by other pictures, we check the POC difference
            const std::int64_t pocDelta =
                (std::int64_t)gfGroup[picI].pictureNumber - (std::int64_t)pcs.pictureNumber;
            if (gfGroup[picI].hasPcs && (int)(pocDelta < 0 ? -pocDelta : pocDelta) <= pcs.gfInterval &&
                gfGroup[picI].incompMgFrame && gfGroup[picI].gfUpdateDue) {
                pcs.isNewGfGroup = 1;
            }
        }
        if (pcs.isNewGfGroup) {
            for (int picI = 0; picI < pcs.gfInterval; ++picI) {
                if (gfGroup[picI].hasPcs) {
                    gfGroup[picI].gfUpdateDue = 0;
                }
            }
        }
    }
}

// ---- A9D: pass2_strategy.c (the rc-param derivation and the pass inits) ----

// svt_av1_twopass_zero_stats (firstpass.c:133-139): the duplicated l9 twin.
void twopassZeroStats(FirstpassStatsCarrier* section) {
    section->frame = 0.0;
    section->codedError = 0.0;
    section->count = 0.0;
    section->duration = 1.0;
    section->statStruct = StatStructCarrier{};
}

// svt_av1_accumulate_stats (firstpass.c:141-146): the duplicated l9 twin.
void accumulateStats(FirstpassStatsCarrier* section, const FirstpassStatsCarrier* frame) {
    section->frame += frame->frame;
    section->codedError += frame->codedError;
    section->count += frame->count;
    section->duration += frame->duration;
}

// svt_aom_set_rc_param (pass2_strategy.c:906-949): verbatim.
void setRcParam(bool firstPassDownsample, int maxInputLumaWidth, int maxInputLumaHeight, int encoderBitDepth,
                int vbrMinSectionPct, int vbrMaxSectionPct, int rateControlMode, int minQpAllowed,
                int maxQpAllowed, bool gopConstraintRc, int staticOverShootPct, int staticUnderShootPct,
                int staticMaximumBufferMs, int staticStartingBufferMs, int staticOptimalBufferMs,
                int staticMaxIntraBitratePct, int staticMaxInterBitratePct, FrameInfoCarrier& frameInfo,
                RcConfig& rcCfg, int& vbrminSection, int& vbrmaxSection, int& sframeDist, int& sframeMode) {
    if (firstPassDownsample) {
        frameInfo.frameWidth = maxInputLumaWidth << 1;
        frameInfo.frameHeight = maxInputLumaHeight << 1;
        frameInfo.mbCols = ((maxInputLumaWidth + 16 - 1) / 16) << 1;
        frameInfo.mbRows = ((maxInputLumaHeight + 16 - 1) / 16) << 1;
    } else {
        frameInfo.frameWidth = maxInputLumaWidth;
        frameInfo.frameHeight = maxInputLumaHeight;
        frameInfo.mbCols = (maxInputLumaWidth + 16 - 1) / 16;
        frameInfo.mbRows = (maxInputLumaHeight + 16 - 1) / 16;
    }
    frameInfo.numMbs = frameInfo.mbCols * frameInfo.mbRows;
    frameInfo.bitDepth = encoderBitDepth;
    // input config from options
    vbrminSection = vbrMinSectionPct;
    vbrmaxSection = vbrMaxSectionPct;
    rcCfg.mode = rateControlMode == kSvtAv1RcModeVbr ? kRcVbr
        : (rateControlMode == kSvtAv1RcModeCbr ? kRcCbr : kRcQ);
    rcCfg.bestAllowedQ = kQuantizerToQindex[minQpAllowed];
    rcCfg.worstAllowedQ = kQuantizerToQindex[maxQpAllowed];

    if (gopConstraintRc) {
        rcCfg.overShootPct = 0;
        rcCfg.underShootPct = 0;
    } else {
        rcCfg.overShootPct = staticOverShootPct;
        rcCfg.underShootPct = staticUnderShootPct;
    }
    const bool isVbr = rcCfg.mode == kRcVbr;
    rcCfg.maximumBufferSizeMs = isVbr ? 240000 : staticMaximumBufferMs;
    rcCfg.startingBufferLevelMs = isVbr ? 60000 : staticStartingBufferMs;
    rcCfg.optimalBufferLevelMs = isVbr ? 60000 : staticOptimalBufferMs;

    rcCfg.maxIntraBitratePct = staticMaxIntraBitratePct;
    rcCfg.maxInterBitratePct = staticMaxInterBitratePct;

    sframeDist = 0;  // sf_cfg.sframe_dist (the static_config echo)
    sframeMode = 0;  // sf_cfg.sframe_mode
}

// svt_av1_init_single_pass_lap (pass2_strategy.c:971-995): verbatim.
void initSinglePassLap(TwoPassCarrier& twopass, RcControl& rc, bool firstPassDownsample, int maxInputLumaWidth,
                       int maxInputLumaHeight, int encoderBitDepth, int vbrMinSectionPct, int vbrMaxSectionPct,
                       int rateControlMode, int minQpAllowed, int maxQpAllowed, bool gopConstraintRc,
                       int staticOverShootPct, int staticUnderShootPct, int staticMaximumBufferMs,
                       int staticStartingBufferMs, int staticOptimalBufferMs, int staticMaxIntraBitratePct,
                       int staticMaxInterBitratePct, FrameInfoCarrier& frameInfo, RcConfig& rcCfg,
                       int& vbrminSection, int& vbrmaxSection, int& sframeDist, int& sframeMode) {
    if (twopass.statsInCount == 0) {
        return;
    }

    setRcParam(firstPassDownsample, maxInputLumaWidth, maxInputLumaHeight, encoderBitDepth, vbrMinSectionPct,
               vbrMaxSectionPct, rateControlMode, minQpAllowed, maxQpAllowed, gopConstraintRc,
               staticOverShootPct, staticUnderShootPct, staticMaximumBufferMs, staticStartingBufferMs,
               staticOptimalBufferMs, staticMaxIntraBitratePct, staticMaxInterBitratePct, frameInfo, rcCfg,
               vbrminSection, vbrmaxSection, sframeDist, sframeMode);

    // This variable monitors how far behind the second ref update is lagging.

    twopass.bitsLeft = 0;
    twopass.modifiedErrorMin = 0.0;
    twopass.modifiedErrorMax = 0.0;
    twopass.modifiedErrorLeft = 0.0;

    // Reset the vbr bits off target counters
    rc.vbrBitsOffTarget = 0;
    rc.vbrBitsOffTargetFast = 0;

    rc.rateErrorEstimate = 0;

    // Static sequence monitor variables.
    twopass.kfZeroMotionPct = 100;
}

// read_stat_from_file (pass2_strategy.c:955-969): verbatim (the body walks
// the in-memory buffer; see the header note on the const cast).
void readStatFromFile(TwoPassCarrier& twopass, FirstpassStatsCarrier* statsBuf,
                      FirstpassStatsCarrier* totalStats) {
    std::uint64_t totalNumBits = 0;
    std::uint64_t previousNumBits[kMaxTemporalLayers] = {0};
    for (int i = 0; i < twopass.statsInCount; ++i) {
        if (statsBuf[i].statStruct.totalNumBits == 0) {
            statsBuf[i].statStruct.totalNumBits =
                previousNumBits[statsBuf[i].statStruct.temporalLayerIndex];
        }
        previousNumBits[statsBuf[i].statStruct.temporalLayerIndex] = statsBuf[i].statStruct.totalNumBits;
        totalNumBits += statsBuf[i].statStruct.totalNumBits;
    }
    totalStats->statStruct.totalNumBits = totalNumBits;
}

// svt_av1_init_second_pass (pass2_strategy.c:997-1058): verbatim.
void initSecondPass(TwoPassCarrier& twopass, FirstpassStatsCarrier* statsBuf, FirstpassStatsCarrier* statsInEnd,
                    FirstpassStatsCarrier* totalStats, FirstpassStatsCarrier* totalLeftStats, RcControl& rc,
                    double& scsNewFramerate, std::int64_t targetBitRate, int numMbs, bool firstPassDownsample,
                    int maxInputLumaWidth, int maxInputLumaHeight, int encoderBitDepth, int vbrMinSectionPct,
                    int vbrMaxSectionPct, int rateControlMode, int minQpAllowed, int maxQpAllowed,
                    bool gopConstraintRc, int staticOverShootPct, int staticUnderShootPct,
                    int staticMaximumBufferMs, int staticStartingBufferMs, int staticOptimalBufferMs,
                    int staticMaxIntraBitratePct, int staticMaxInterBitratePct, FrameInfoCarrier& frameInfo,
                    RcConfig& rcCfg, int& vbrminSection, int& vbrmaxSection, int& sframeDist, int& sframeMode) {
    if (statsInEnd == nullptr) {
        return;
    }
    {
        twopassZeroStats(statsInEnd);
        std::uint64_t totalNumBits = 0;

        for (int i = 0; i < twopass.statsInCount; ++i) {
            accumulateStats(statsInEnd, &statsBuf[i]);
            totalNumBits += statsBuf[i].statStruct.totalNumBits;
        }
        statsInEnd->statStruct.totalNumBits = totalNumBits;
    }
    setRcParam(firstPassDownsample, maxInputLumaWidth, maxInputLumaHeight, encoderBitDepth, vbrMinSectionPct,
               vbrMaxSectionPct, rateControlMode, minQpAllowed, maxQpAllowed, gopConstraintRc,
               staticOverShootPct, staticUnderShootPct, staticMaximumBufferMs, staticStartingBufferMs,
               staticOptimalBufferMs, staticMaxIntraBitratePct, staticMaxInterBitratePct, frameInfo, rcCfg,
               vbrminSection, vbrmaxSection, sframeDist, sframeMode);
    *totalStats = *statsInEnd;
    *totalLeftStats = *totalStats;

    const double frameRate = 10000000.0 * totalStats->count / totalStats->duration;
    // Each frame can have a different duration, as the frame rate in the
    // source isn't guaranteed to be constant. The frame rate prior to the
    // first frame encoded in the second pass is a guess. However, the sum
    // duration is not. It is calculated based on the actual durations of all
    // frames from the first pass.
    av1NewFramerate(rc, scsNewFramerate, frameRate, targetBitRate, vbrmaxSection, numMbs);
    twopass.bitsLeft = (std::int64_t)(totalStats->duration * (std::int64_t)targetBitRate / 10000000.0);
    readStatFromFile(twopass, statsBuf, totalStats);

    // Scan the first pass file and calculate a modified total error based
    // upon the bias/power function used to allocate bits.
    {
        const double avgError = totalStats->codedError / (totalStats->count < 0 ? totalStats->count - 0.000001
                                                                               : totalStats->count + 0.000001);
        double modifiedErrorTotal = 0.0;
        twopass.modifiedErrorMin = (avgError * (double)vbrminSection) / 100;
        twopass.modifiedErrorMax = (avgError * (double)vbrmaxSection) / 100;
        for (int i = 0; i < twopass.statsInCount; ++i) {
            modifiedErrorTotal += calculateModifiedErr(twopass.hasTotalStats, statsBuf[i].statStruct.totalNumBits);
        }
        twopass.modifiedErrorLeft = modifiedErrorTotal;
    }

    // Reset the vbr bits off target counters
    rc.vbrBitsOffTarget = 0;
    rc.vbrBitsOffTargetFast = 0;
    rc.rateErrorEstimate = 0;

    // Static sequence monitor variables.
    twopass.kfZeroMotionPct = 100;
}

// ---- A9D: pass2_strategy.c (the twopass postencode pair) ----

// svt_av1_twopass_postencode_update_gop_const (pass2_strategy.c:1063-1174):
// verbatim.
void twopassPostencodeUpdateGopConst(RcControl& rc, const RcConfig& rcCfg, RcIntervalParamCarrier& rcParam,
                                     const PcsCarrier& ppcs, bool isShortClip, int layerDepth) {
    // VBR correction is done through rc->vbr_bits_off_target. Based on the
    // sign of this value, a limited % adjustment is made to the target rate
    // of subsequent frames, to try and push it back towards 0. This method
    // is designed to prevent extreme behaviour at the end of a clip
    // or group of frames.
    rcParam.vbrBitsOffTarget += ppcs.baseFrameTarget - ppcs.projectedFrameSize;
    // Target vs actual bits for this arf group.
    int rateErrorEstimateTarget = 0;
    // Calculate the pct rc error.
    if (rcParam.totalActualBits) {
        if (rcParam.totalTargetBits) {
            rateErrorEstimateTarget = (int)((rcParam.vbrBitsOffTarget * 100) / rcParam.totalTargetBits);
        }
        rcParam.rateErrorEstimate = (int)((rcParam.vbrBitsOffTarget * 100) / rcParam.totalActualBits);
        rcParam.rateErrorEstimate = clampInt(rcParam.rateErrorEstimate, -100, 100);
    } else {
        rcParam.rateErrorEstimate = 0;
    }

    // Update the active best quality pyramid.
    if (!ppcs.isOverlay) {
        for (int i = layerDepth; i <= kMaxArfLayers; ++i) {
            rc.activeBestQuality[i] = ppcs.baseQIdx;
        }
    }

    // If the rate control is drifting consider adjustment to min or maxq.
    if (!ppcs.isOverlay) {
        const int maxqAdjLimit = rc.worstQuality - rc.activeWorstQuality;
        const int minqAdjLimit = kMinqAdjLimit;

        // Undershoot.
        if (rcParam.rateErrorEstimate > rcCfg.underShootPct) {
            --rcParam.extendMaxq;
            if (rcParam.rollingTargetBits >= rcParam.rollingActualBits) {
                ++rcParam.extendMinq;
            }
            // Overshoot.
        } else if (rcParam.rateErrorEstimate < -rcCfg.overShootPct) {
            --rcParam.extendMinq;
            if (rcParam.rollingTargetBits < rcParam.rollingActualBits) {
                rcParam.extendMaxq += (isShortClip) ? (rateErrorEstimateTarget < -100 ? 10 : 2) : 1;
            }
        } else {
            // Adjustment for extreme local overshoot.
            if (ppcs.projectedFrameSize > (2 * ppcs.baseFrameTarget) &&
                ppcs.projectedFrameSize > (2 * rc.avgFrameBandwidth)) {
                ++rcParam.extendMaxq;
            }

            // Unwind undershoot or overshoot adjustment.
            if (rcParam.rollingTargetBits < rcParam.rollingActualBits) {
                --rcParam.extendMinq;
            } else if (rcParam.rollingTargetBits > rcParam.rollingActualBits) {
                --rcParam.extendMaxq;
            }
            if (isShortClip) {
                if (rcParam.extendMinq > minqAdjLimit / 3) {
                    rcParam.extendMinq -= 5;
                }
                if (rcParam.extendMaxq < -maxqAdjLimit / 3) {
                    rcParam.extendMaxq += 5;
                }
            }
        }
        if (isShortClip) {
            rcParam.extendMinq = clampInt(rcParam.extendMinq, -minqAdjLimit / 4, minqAdjLimit);
        } else {
            rcParam.extendMinq = clampInt(rcParam.extendMinq, 0, minqAdjLimit);
        }
        if (!isShortClip) {
            rcParam.extendMaxq = clampInt(rcParam.extendMaxq, 0, maxqAdjLimit);
        }

        // If there is a big and undexpected undershoot then feed the extra
        // bits back in quickly. One situation where this may happen is if a
        // frame is unexpectedly almost perfectly predicted by the ARF or GF
        // but not very well predcited by the previous frame.
        if (!frameIsKfGfArf(ppcs) && !ppcs.isOverlay) {
            const int fastExtraThresh = ppcs.baseFrameTarget / kHighUndershootRatio;
            if (ppcs.projectedFrameSize < fastExtraThresh && rcParam.rateErrorEstimate > 0) {
                rcParam.vbrBitsOffTargetFast += fastExtraThresh - ppcs.projectedFrameSize;
                rcParam.vbrBitsOffTargetFast =
                    rcParam.vbrBitsOffTargetFast < (4 * rc.avgFrameBandwidth)
                        ? rcParam.vbrBitsOffTargetFast
                        : (4 * rc.avgFrameBandwidth);

                // Fast adaptation of minQ if necessary to use up the extra bits.
                if (rc.avgFrameBandwidth) {
                    rcParam.extendMinqFast = (int)(rcParam.vbrBitsOffTargetFast * 8 / rc.avgFrameBandwidth);
                }
                rcParam.extendMinqFast = rcParam.extendMinqFast < (minqAdjLimit - rcParam.extendMinq)
                                             ? rcParam.extendMinqFast
                                             : (minqAdjLimit - rcParam.extendMinq);
            } else if (rcParam.vbrBitsOffTargetFast) {
                rcParam.extendMinqFast = rcParam.extendMinqFast < (minqAdjLimit - rcParam.extendMinq)
                                             ? rcParam.extendMinqFast
                                             : (minqAdjLimit - rcParam.extendMinq);
            } else {
                rcParam.extendMinqFast = 0;
            }
        }
    }
}

// svt_av1_twopass_postencode_update (pass2_strategy.c:1176-1269): verbatim.
void twopassPostencodeUpdate(RcControl& rc, const RcConfig& rcCfg, TwoPassCarrier& twopass,
                             const PcsCarrier& ppcs, bool isShortClip, int layerDepth) {
    // VBR correction is done through rc->vbr_bits_off_target. Based on the
    // sign of this value, a limited % adjustment is made to the target rate
    // of subsequent frames, to try and push it back towards 0. This method
    // is designed to prevent extreme behaviour at the end of a clip
    // or group of frames.
    rc.vbrBitsOffTarget += ppcs.baseFrameTarget - ppcs.projectedFrameSize;
    // Target vs actual bits for this arf group.
    int rateErrorEstimateTarget = 0;
    // Calculate the pct rc error.
    if (rc.totalActualBits) {
        if (rc.totalTargetBits) {
            rateErrorEstimateTarget = (int)((rc.vbrBitsOffTarget * 100) / rc.totalTargetBits);
        }
        rc.rateErrorEstimate = (int)((rc.vbrBitsOffTarget * 100) / rc.totalActualBits);
        rc.rateErrorEstimate = clampInt(rc.rateErrorEstimate, -100, 100);
    } else {
        rc.rateErrorEstimate = 0;
    }

    // Update the active best quality pyramid.
    if (!ppcs.isOverlay) {
        for (int i = layerDepth; i <= kMaxArfLayers; ++i) {
            rc.activeBestQuality[i] = ppcs.baseQIdx;
        }
    }

    // If the rate control is drifting consider adjustment to min or maxq.
    if (!ppcs.isOverlay) {
        const int maxqAdjLimit = rc.worstQuality - rc.activeWorstQuality;
        const int minqAdjLimit = kMinqAdjLimit;

        // Undershoot.
        if (rc.rateErrorEstimate > rcCfg.underShootPct) {
            --twopass.extendMaxq;
            if (rc.rollingTargetBits >= rc.rollingActualBits) {
                ++twopass.extendMinq;
            }
            // Overshoot.
        } else if (rc.rateErrorEstimate < -rcCfg.overShootPct) {
            --twopass.extendMinq;
            if (rc.rollingTargetBits < rc.rollingActualBits) {
                twopass.extendMaxq += (isShortClip) ? (rateErrorEstimateTarget < -100 ? 10 : 2) : 1;
            }
        } else {
            // Adjustment for extreme local overshoot.
            if (ppcs.projectedFrameSize > (2 * ppcs.baseFrameTarget) &&
                ppcs.projectedFrameSize > (2 * rc.avgFrameBandwidth)) {
                ++twopass.extendMaxq;
            }

            // Unwind undershoot or overshoot adjustment.
            if (rc.rollingTargetBits < rc.rollingActualBits) {
                --twopass.extendMinq;
            } else if (rc.rollingTargetBits > rc.rollingActualBits) {
                --twopass.extendMaxq;
            }
        }

        twopass.extendMinq = clampInt(twopass.extendMinq, 0, minqAdjLimit);
        if (!isShortClip) {
            twopass.extendMaxq = clampInt(twopass.extendMaxq, 0, maxqAdjLimit);
        }

        // If there is a big and undexpected undershoot then feed the extra
        // bits back in quickly. One situation where this may happen is if a
        // frame is unexpectedly almost perfectly predicted by the ARF or GF
        // but not very well predcited by the previous frame.
        if (!frameIsKfGfArf(ppcs) && !ppcs.isOverlay) {
            const int fastExtraThresh = ppcs.baseFrameTarget / kHighUndershootRatio;
            if (ppcs.projectedFrameSize < fastExtraThresh && rc.rateErrorEstimate > 0) {
                rc.vbrBitsOffTargetFast += fastExtraThresh - ppcs.projectedFrameSize;
                rc.vbrBitsOffTargetFast = rc.vbrBitsOffTargetFast < (4 * rc.avgFrameBandwidth)
                                              ? rc.vbrBitsOffTargetFast
                                              : (4 * rc.avgFrameBandwidth);

                // Fast adaptation of minQ if necessary to use up the extra bits.
                if (rc.avgFrameBandwidth) {
                    twopass.extendMinqFast = (int)(rc.vbrBitsOffTargetFast * 8 / rc.avgFrameBandwidth);
                }
                twopass.extendMinqFast = twopass.extendMinqFast < (minqAdjLimit - twopass.extendMinq)
                                             ? twopass.extendMinqFast
                                             : (minqAdjLimit - twopass.extendMinq);
            } else if (rc.vbrBitsOffTargetFast) {
                twopass.extendMinqFast = twopass.extendMinqFast < (minqAdjLimit - twopass.extendMinq)
                                             ? twopass.extendMinqFast
                                             : (minqAdjLimit - twopass.extendMinq);
            } else {
                twopass.extendMinqFast = 0;
            }
        }
    }
}

// ---- A9D: initial_rc_process.c (the tpl-group pieces) ----

// (isFrameAlreadyExists / validatePicForTpl are header templates - see the
// declaration comments for the spans and the template note.)

// set_tpl_params (initial_rc_process.c:319-401): verbatim.
void setTplParams(TplControlsCarrier& tplCtrls, int tplLevel, int inputResolution) {
    switch (tplLevel) {
    case 0:
        tplCtrls.computeRate = 0;
        tplCtrls.enableTplQps = 0;
        tplCtrls.disableIntraPredNref = 0;
        tplCtrls.intraModeEnd = 0;  // DC_PRED
        tplCtrls.pfShape = 0;       // DEFAULT_SHAPE
        tplCtrls.useSadInSrcSearch = 0;
        tplCtrls.dispenserSearchLevel = 0;
        tplCtrls.subsampleTx = 0;
        tplCtrls.subpelDepth = 3;  // FULL_PEL
        tplCtrls.subpelDiagRefinement = 0;
        break;
    case 1:
        tplCtrls.computeRate = 1;
        tplCtrls.enableTplQps = 1;
        tplCtrls.disableIntraPredNref = 0;
        tplCtrls.intraModeEnd = 12;  // PAETH_PRED
        tplCtrls.pfShape = 0;
        tplCtrls.useSadInSrcSearch = 0;
        tplCtrls.dispenserSearchLevel = 0;
        tplCtrls.subsampleTx = 0;
        tplCtrls.subpelDepth = 1;  // QUARTER_PEL
        tplCtrls.subpelDiagRefinement = 0;
        break;
    case 2:
        tplCtrls.computeRate = 0;
        tplCtrls.enableTplQps = 0;
        tplCtrls.disableIntraPredNref = 1;
        tplCtrls.intraModeEnd = 12;  // PAETH_PRED
        tplCtrls.pfShape = inputResolution <= kInputSize480pRange ? 1 : 2;  // N2_SHAPE : N4_SHAPE
        tplCtrls.useSadInSrcSearch = 1;
        tplCtrls.dispenserSearchLevel = 0;
        tplCtrls.subsampleTx = 0;
        tplCtrls.subpelDepth = 1;
        tplCtrls.subpelDiagRefinement = 0;
        break;
    case 3:
        tplCtrls.computeRate = 0;
        tplCtrls.enableTplQps = 0;
        tplCtrls.disableIntraPredNref = 1;
        tplCtrls.intraModeEnd = 0;  // DC_PRED
        tplCtrls.pfShape = inputResolution <= kInputSize480pRange ? 1 : 2;
        tplCtrls.useSadInSrcSearch = 1;
        tplCtrls.dispenserSearchLevel = 0;
        tplCtrls.subsampleTx = 0;
        tplCtrls.subpelDepth = 1;
        tplCtrls.subpelDiagRefinement = 4;
        break;
    case 4:
        tplCtrls.computeRate = 0;
        tplCtrls.enableTplQps = 0;
        tplCtrls.disableIntraPredNref = 1;
        tplCtrls.intraModeEnd = 0;  // DC_PRED
        tplCtrls.pfShape = inputResolution <= kInputSize480pRange ? 1 : 2;
        tplCtrls.useSadInSrcSearch = 1;
        tplCtrls.dispenserSearchLevel = 0;
        tplCtrls.subsampleTx = 0;
        tplCtrls.subpelDepth = 3;  // FULL_PEL
        tplCtrls.subpelDiagRefinement = 4;
        break;
    case 5:
        tplCtrls.computeRate = 0;
        tplCtrls.enableTplQps = 0;
        tplCtrls.disableIntraPredNref = 1;
        tplCtrls.intraModeEnd = 0;  // DC_PRED
        tplCtrls.pfShape = inputResolution <= kInputSize480pRange ? 1 : 2;
        tplCtrls.useSadInSrcSearch = 1;
        tplCtrls.dispenserSearchLevel = 1;
        tplCtrls.subsampleTx = 2;
        tplCtrls.subpelDepth = 3;
        tplCtrls.subpelDiagRefinement = 4;
        break;
    default:
        break;
    }
}

// svt_aom_set_tpl_group (initial_rc_process.c:204-305): verbatim.
int setTplGroup(TplControlsCarrier& tplCtrls, bool hasPcs, int sliceType, int hierarchicalLevels,
                int inputResolution, int tplGroupLevel, int sourceWidth, int sourceHeight, bool tplLadMg,
                int rateControlMode) {
    tplCtrls = TplControlsCarrier{};  // the reference's local TplControls = {0}

    switch (tplGroupLevel) {
    case 0:
        tplCtrls.enable = 0;
        break;
    case 1:
        tplCtrls.enable = 1;
        tplCtrls.reducedTplGroup = -1;
        tplCtrls.synthBlkSize = 16;
        break;
    case 2:
        tplCtrls.enable = 1;
        tplCtrls.reducedTplGroup = !hasPcs ? -1
            : sliceType                    ? -1
                                           : (hierarchicalLevels == 5 ? 4 : 3);
        tplCtrls.synthBlkSize = 16;
        break;
    case 3:
        tplCtrls.enable = 1;
        tplCtrls.reducedTplGroup = !hasPcs ? -1 : hierarchicalLevels == 5 ? 4 : 3;
        tplCtrls.synthBlkSize = 16;
        break;
    case 4:
        tplCtrls.enable = 1;
        tplCtrls.reducedTplGroup = !hasPcs ? -1
            : hierarchicalLevels == 5
            ? sliceType ? 2 : (inputResolution <= kInputSize480pRange ? 3 : 1)
            : hierarchicalLevels == 4
            ? sliceType ? 2 : (inputResolution <= kInputSize480pRange ? 2 : 1)
            : sliceType ? 3
                        : (inputResolution <= kInputSize480pRange ? 2 : 0);
        tplCtrls.synthBlkSize = (sourceWidth < sourceHeight ? sourceWidth : sourceHeight) >= 720 ? 32 : 16;
        break;
    default:
        break;
    }

    if (!hasPcs) {
        return tplCtrls.synthBlkSize;
    }

    if (hierarchicalLevels <= tplCtrls.reducedTplGroup) {
        tplCtrls.reducedTplGroup = -1;
    }

    // TPL may only look at a subset of available pictures in tpl group,
    // which may affect the r0 calcuation. As a result, we defined a factor
    // to adjust r0 (to compensate for TPL not using all available frames).
    if (tplCtrls.reducedTplGroup >= 0) {
        switch (hierarchicalLevels - tplCtrls.reducedTplGroup) {
        case 0:
        default:
            tplCtrls.r0AdjustFactor = 0;
            break;
        case 1:
            tplCtrls.r0AdjustFactor = hierarchicalLevels <= 2 ? 0.4
                : hierarchicalLevels <= 3                     ? 0.8
                                                              : 1.6;
            break;
        case 2:
            tplCtrls.r0AdjustFactor = hierarchicalLevels <= 2 ? 0.6
                : hierarchicalLevels <= 3                     ? 1.2
                                                              : 2.4;
            break;
        case 3:
            tplCtrls.r0AdjustFactor = hierarchicalLevels <= 3 ? 1.4 : 2.8;
            break;
        case 4:
            tplCtrls.r0AdjustFactor = 4.0;
            break;
        case 5:
            tplCtrls.r0AdjustFactor = 6.0;
            break;
        }

        // Adjust r0 scaling factor based on GOP structure and lookahead
        if (!tplLadMg) {
            tplCtrls.r0AdjustFactor *= 1.25;
        }
    } else {
        // No r0 adjustment when all frames are used
        tplCtrls.r0AdjustFactor = 0;

        // If no lookahead, apply r0 scaling
        if (!tplLadMg) {
            tplCtrls.r0AdjustFactor = sliceType ? 0 : hierarchicalLevels <= 2 ? 0.4
                                                      : hierarchicalLevels <= 3 ? 0.8
                                                                                : 1.6;
        }
    }
    if (rateControlMode == kSvtAv1RcModeVbr) {
        tplCtrls.r0AdjustFactor *= 1.25;
        tplCtrls.r0AdjustFactor = tplCtrls.r0AdjustFactor < 3 ? tplCtrls.r0AdjustFactor : 3;
    }
    return tplCtrls.synthBlkSize;
}

// ---- A9D: initial_rc_process.c (the LAD queue) ----

// OUT_Q_ADVANCE (definitions.h:63): verbatim.
std::uint32_t outQAdvance(std::uint32_t h, std::uint32_t size) {
    return h == size - 1 ? 0 : h + 1;
}

// store_extended_group (initial_rc_process.c:406-520): verbatim.
void storeExtendedGroup(LadPcsView& head, const LadQueueCarrier& queue, std::uint32_t startIdx,
                        std::int64_t endMg, int headEncMode, int headInputResolution, int tplLadMg,
                        int scsHierarchicalLevels, int startupMgSize, std::uint64_t lastIdrPicture,
                        LadGroupOutputs& out) {
    std::uint32_t picI = 0;
    std::uint32_t qIdx = startIdx;
    LadPcsView* entry = queue.cirBuf[qIdx];

    while (entry != NULL) {
        if (entry->extMgId <= endMg) {
            out.extGroup[picI++] = queue.cirBuf[qIdx];
        }

        // Increment the queue_index Iterator
        qIdx = outQAdvance(qIdx, queue.cirBufSize);
        // get the next entry
        entry = queue.cirBuf[qIdx];
    }

    out.extGroupSize = picI;
    // new tpl group needs to stop at the second I
    out.tplGroupSize = 0;
    // MAX_TPL_EXT_GROUP_SIZE (definitions.h:60-62) = MAX_TPL_GROUP_SIZE =
    // 512: the reference memsets the FULL array.
    for (std::uint32_t i = 0; i < 512; ++i) out.tplValidPic[i] = 0;
    out.tplValidPic[0] = 1;
    out.usedTplFrameNum = 0;
    std::uint8_t isGopEnd = 0;
    std::int64_t lastIntraMgId = 0;
    const std::uint32_t mgSize = 1u << head.hierarchicalLevels;
    std::uint32_t limitedTplGroupSize = head.sliceType == kIslice
        ? ((1 + (tplLadMg + 1) * mgSize) < out.extGroupSize ? (1 + (tplLadMg + 1) * mgSize) : out.extGroupSize)
        : (((tplLadMg + 1) * mgSize) < out.extGroupSize ? ((tplLadMg + 1) * mgSize) : out.extGroupSize);
    if (startupMgSize > 0) {
        if (head.sliceType == kIslice) {
            const std::uint32_t cand =
                1 + tplLadMg * (1u << scsHierarchicalLevels) + mgSize;
            limitedTplGroupSize = cand < out.extGroupSize ? cand : out.extGroupSize;
        } else {
            const std::uint32_t startupMg = 1u << startupMgSize;
            if (lastIdrPicture + startupMg == head.pictureNumber) {
                const std::uint32_t cand = tplLadMg * (1u << scsHierarchicalLevels) + mgSize;
                limitedTplGroupSize = cand < out.extGroupSize ? cand : out.extGroupSize;
            }
        }
    }
    for (std::uint32_t i = 0; i < limitedTplGroupSize; i++) {
        LadPcsView* curPcs = out.extGroup[i];
        if (curPcs->sliceType == kIslice) {
            if (curPcs->delayedIntra) {
                if (i == 0) {
                    out.tplGroup[out.tplGroupSize++] = curPcs;
                    validatePicForTpl(head.tplCtrls, out.tplGroup, out.tplValidPic, out.usedTplFrameNum, (int)i);
                } else {
                    break;
                }
            } else {
                if (i == 0) {
                    out.tplGroup[out.tplGroupSize++] = curPcs;
                    validatePicForTpl(head.tplCtrls, out.tplGroup, out.tplValidPic, out.usedTplFrameNum, (int)i);
                } else {
                    out.tplGroup[out.tplGroupSize++] = curPcs;
                    validatePicForTpl(head.tplCtrls, out.tplGroup, out.tplValidPic, out.usedTplFrameNum, (int)i);
                    lastIntraMgId = curPcs->extMgId;
                    isGopEnd = 1;
                }
            }
        } else {
            if (isGopEnd == 0) {
                out.tplGroup[out.tplGroupSize++] = curPcs;
                validatePicForTpl(head.tplCtrls, out.tplGroup, out.tplValidPic, out.usedTplFrameNum, (int)i);
            } else if (curPcs->extMgId == lastIntraMgId) {
                out.tplGroup[out.tplGroupSize++] = curPcs;
                validatePicForTpl(head.tplCtrls, out.tplGroup, out.tplValidPic, out.usedTplFrameNum, (int)i);
            } else {
                break;
            }
        }
    }

    for (std::uint32_t picIndex = 0; picIndex < out.tplGroupSize; picIndex++) {
        if (!out.tplGroup[picIndex]->tplParamsReady) {
            setTplParams(out.tplGroup[picIndex]->tplCtrls, getTplParamsLevel((std::int8_t)headEncMode),
                         headInputResolution);
            out.tplGroup[picIndex]->tplParamsReady = 1;
        }
    }
}

// ---- A9E: initial_rc_process.c (the LAD queue tails) ----

// get_lad_q_size (initial_rc_process.c:103-116): verbatim; the ++idx walk
// has no OUT_Q_ADVANCE wrap (the reference's own shape, pinned).
std::uint32_t getLadQSize(const LadQueueCarrier& queue, std::uint32_t head) {
    std::uint32_t size = 0;
    std::uint32_t idx = head;
    const LadPcsView* queueEntry = queue.cirBuf[idx];
    while (queueEntry != NULL) {
        queueEntry = queue.cirBuf[++idx];
        size++;
    }
    return size;
}

// push_to_lad_queue (initial_rc_process.c:137-149): verbatim minus the
// NDEBUG-dropped assert and the SVT_ERROR print (the reference's own else
// arm stores nothing either).
void pushToLadQueue(LadPcsView* pcs, const LadQueueCarrier& queue) {
    const std::uint32_t entryIdx = pcs->decodeOrder % queue.cirBufSize;
    if (queue.cirBuf[entryIdx] == NULL) {
        queue.cirBuf[entryIdx] = pcs;
    }
}

// process_lad_queue (initial_rc_process.c:527-636): verbatim; the parked
// call sites are named in the header.
void processLadQueue(LadQueueCarrier& queue, std::uint32_t& queueHead, bool passThru, int headLadMg,
                     int headEncMode, int headInputResolution, int tplLadMg, int scsHierarchicalLevels,
                     int startupMgSize, std::uint64_t lastIdrPicture, LadGroupOutputs& out) {
    LadPcsView* headEntry = queue.cirBuf[queueHead];

    while (headEntry != NULL) {
        LadPcsView* headPcs = headEntry;

        bool sendOut;
        if (!passThru) {
            if (headPcs->temporalLayerIndex == 0) {
                // delayed Intra can use the whole window relative to the next Base
                int targetMgs = headPcs->delayedIntra ? headLadMg + 1 : headLadMg;
                targetMgs++;  // add one for the MG including the head
                {
                    int numMgs = 0;  // number of MGs accumulated so far in the queue
                    std::int64_t curMg = headPcs->extMgId;

                    std::uint32_t tmpIdx = queueHead;
                    LadPcsView* tmpEntry = queue.cirBuf[tmpIdx];
                    std::uint32_t totAccFramesInCurMg = 0;
                    sendOut = false;
                    while (tmpEntry != NULL) {
                        LadPcsView* tmpPcs = tmpEntry;

                        // adjust the lad if we hit an EOS
                        if (tmpPcs->endOfSequenceFlag) {
                            const std::int64_t span = tmpPcs->extMgId - headPcs->extMgId + 1;
                            const int clamp = span < 255 ? (int)span : 255;
                            targetMgs = targetMgs < clamp ? targetMgs : clamp;

                            headPcs->endOfSequenceRegion = true;
                        }
                        if (tmpPcs->extMgId >= curMg) {
                            totAccFramesInCurMg++;

                            if (totAccFramesInCurMg == tmpPcs->extMgSize) {
                                numMgs++;
                                curMg = tmpPcs->extMgId;
                                totAccFramesInCurMg = 0;
                            }

                            if (numMgs == targetMgs) {
                                storeExtendedGroup(*headPcs, queue, queueHead, tmpPcs->extMgId, headEncMode,
                                                   headInputResolution, tplLadMg, scsHierarchicalLevels,
                                                   startupMgSize, lastIdrPicture, out);
                                sendOut = true;
                                break;
                            }
                        }

                        tmpIdx = outQAdvance(tmpIdx, queue.cirBufSize);
                        tmpEntry = queue.cirBuf[tmpIdx];
                    }
                }

            } else {
                sendOut = true;
            }
        } else {
            sendOut = true;
        }

        if (sendOut) {
            // (the stats-in write block + irc_send_picture_out - the named
            // parks.)
            // take the picture out from iRc process; advance the head
            // (head_entry->pcs = NULL - the slot empties).
            queue.cirBuf[queueHead] = nullptr;
            queueHead = outQAdvance(queueHead, queue.cirBufSize);
            headEntry = queue.cirBuf[queueHead];
        } else {
            break;
        }
    }
}

// ---- A9D: rc_process.c (the sb-qindex composition + the packetization
// feedback routing) ----

// generate_sb_qindex (rc_process.c:738-753): verbatim composition.
void generateSbQindex(int rcMode, CrRefreshCarrier& cr, FrameHdrCarrier& hdr, std::uint8_t* sbQindex,
                      const std::uint16_t* const* variance, std::uint16_t pcsSbTotalCount,
                      const MeStatCarrier& me, bool enableVarianceBoost, int varianceBoostStrength,
                      int encoderBitDepth, std::uint8_t varianceOctile, std::uint8_t varianceBoostCurve,
                      int aqMode, bool tplEnable, double r0, std::uint16_t scsSbTotalCount,
                      std::uint16_t ppcsB64TotalCount, bool superresOrResize,
                      bool statsBasedSbLambdaModulation, int sliceType, int temporalLayerIndex,
                      std::uint8_t* b64MeQindex) {
    rcInitSbQindex(rcMode, cr, hdr, sbQindex, variance, pcsSbTotalCount, me, enableVarianceBoost,
                   varianceBoostStrength, encoderBitDepth, varianceOctile, varianceBoostCurve, aqMode, tplEnable,
                   r0);

    if (hdr.deltaQPresent && hdr.deltaQRes != 1) {
        // adjust delta q res and normalize superblock delta q values to
        // reduce signaling overhead
        normalizeSbDeltaQ(hdr, sbQindex, scsSbTotalCount, ppcsB64TotalCount, superresOrResize);
    }

    // Derive a QP per 64x64 using ME distortions (to be used for lambda
    // modulation only; not at Q/Q-1)
    if (statsBasedSbLambdaModulation) {
        generateB64MeQindexMap(hdr, me, b64MeQindex, sliceType, temporalLayerIndex);
    }
}

// rc_process_packetization_feedback (rc_process.c:756-811): verbatim
// routing; the parked call sites are named in the header.
void rcProcessPacketizationFeedback(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                                    const CrRefreshCarrier& cr, RcIntervalParamCarrier& rcParam,
                                    TwoPassCarrier& twopass, std::uint16_t b64TotalCount, int bitDepth,
                                    int& frameUpdated, bool useRtcCbrPath, bool gopConstraintRc,
                                    bool maxBitRate, bool isShortClip, bool resizeDynamic) {
    // Prevent double counting frames with overlay
    // (the rc_param_queue_mutex pair - the named park.)
    if (!ppcs.isOverlay) {
        rcParam.processedFrameNumber++;

        // check if all the frames in the interval have arrived
        if (rcParam.size == rcParam.processedFrameNumber) {
            rcParamReset(rcParam);
        }
    }

    if (rcCfg.mode == kRcQ) {
        // (the AOM_Q + max_bit_rate svt_av1_coded_frames_stat_calc call
        // site - the named park; nothing else happens on this path.)
        (void)maxBitRate;
    } else {
        if (useRtcCbrPath) {
            postencodeUpdateRtcCbr(rc, rcCfg, ppcs, cr, b64TotalCount, bitDepth, resizeDynamic);
        } else {
            if (gopConstraintRc) {
                postencodeUpdateGopConst(rc, rcCfg, ppcs, cr, rcParam, b64TotalCount, bitDepth, frameUpdated);
                // Qindex calculating
                if (rcCfg.mode == kRcVbr) {
                    twopassPostencodeUpdateGopConst(rc, rcCfg, rcParam, ppcs, isShortClip, ppcs.layerDepth);
                }
            } else {
                postencodeUpdate(rc, rcCfg, ppcs, cr, b64TotalCount, bitDepth, frameUpdated);
                // Qindex calculating
                if (rcCfg.mode == kRcVbr) {
                    twopassPostencodeUpdate(rc, rcCfg, twopass, ppcs, isShortClip, ppcs.layerDepth);
                }
            }
        }
        updateRcCounts(rc, ppcs);
    }

    // (the object releases - the named park.)
}

} // namespace l15_rc
