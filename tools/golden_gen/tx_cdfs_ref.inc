// mechanical extract for the golden_p3rd oracle (P3-7): the reference default
// tx CDF tables, copied verbatim from cabac_context_model.c lines
// 587-592 (txfm_partition) and 666-671 (tx_size),
// pinned vendored SVT-AV1. The generator hashes these reference bytes; the
// replay test hashes the l7 InterFc tables and the bridge-derived fac bits.
static const AomCdfProb default_txfm_partition_cdf[TXFM_PARTITION_CONTEXTS][CDF_SIZE(2)] = {
    {AOM_CDF2(28581)}, {AOM_CDF2(23846)}, {AOM_CDF2(20847)}, {AOM_CDF2(24315)}, {AOM_CDF2(18196)}, {AOM_CDF2(12133)},
    {AOM_CDF2(18791)}, {AOM_CDF2(10887)}, {AOM_CDF2(11005)}, {AOM_CDF2(27179)}, {AOM_CDF2(20004)}, {AOM_CDF2(11281)},
    {AOM_CDF2(26549)}, {AOM_CDF2(19308)}, {AOM_CDF2(14224)}, {AOM_CDF2(28015)}, {AOM_CDF2(21546)}, {AOM_CDF2(14400)},
    {AOM_CDF2(28165)}, {AOM_CDF2(22401)}, {AOM_CDF2(16088)}
};

static const AomCdfProb default_tx_size_cdf[MAX_TX_CATS][TX_SIZE_CONTEXTS][CDF_SIZE(MAX_TX_DEPTH + 1)] = {
    {{AOM_CDF2(19968)}, {AOM_CDF2(19968)}, {AOM_CDF2(24320)}},
    {{AOM_CDF3(12272, 30172)}, {AOM_CDF3(12272, 30172)}, {AOM_CDF3(18677, 30848)}},
    {{AOM_CDF3(12986, 15180)}, {AOM_CDF3(12986, 15180)}, {AOM_CDF3(24302, 25602)}},
    {{AOM_CDF3( 5782, 11475)}, {AOM_CDF3( 5782, 11475)}, {AOM_CDF3(16803, 22759)}}
};
