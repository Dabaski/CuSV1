// Compiled-SVT oracle for mode-config md_subpel_me_controls (levels 0..10).
// Includes the pinned vendor enc_mode_config.c directly; prints every field of
// MdSubPelSearchCtrls consumed by the port's inter-decision path.
#include <stdio.h>
#include <string.h>
#include "../../third_party/SVT-AV1/Source/Lib/Codec/enc_mode_config.c"

int main(void) {
    puts("subpel_controls_vendor_v1");
    for (int level = 0; level <= 10; ++level) {
        ModeDecisionContext ctx;
        memset(&ctx, 0, sizeof(ctx));
        md_subpel_me_controls(&ctx, (uint8_t)level);
        MdSubPelSearchCtrls* c = &ctx.md_subpel_me_ctrls;
        printf("%d %d %d %d %d %d %d %d %d %d %d %d %d %d\n",
               level, c->enabled, c->subpel_search_type, c->max_precision,
               c->subpel_search_method, c->subpel_iters_per_step, c->pred_variance_th,
               c->abs_th_mult, c->round_dev_th, c->skip_diag_refinement, c->min_blk_sz,
               c->mvp_th, c->hp_mv_th, c->bias_fp);
    }
    return 0;
}
