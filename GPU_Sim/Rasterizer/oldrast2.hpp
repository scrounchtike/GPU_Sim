
/*
void RasterizeBlocksSubGrid(Canvas& canvas, std::vector<VertData>& tri_vertices, int pvar_num, int offset, int width, int height)
{
    std::vector<VertData> vertex_a(tri_vertices.begin() + offset*0, tri_vertices.begin() + offset*1);
    std::vector<VertData> vertex_b(tri_vertices.begin() + offset*1, tri_vertices.begin() + offset*2);
    std::vector<VertData> vertex_c(tri_vertices.begin() + offset*2, tri_vertices.begin() + offset*3);
    Vec2i ptsx[3] =
    {
        Vec2i(vertex_a[0].i, vertex_a[1].i),
        Vec2i(vertex_b[0].i, vertex_b[1].i),
        Vec2i(vertex_c[0].i, vertex_c[1].i)
    };
    
    // Format is 24.8
    // Max values are [-8192.0, +8191.99609375] given the guard-band of 8192
    // Bits required: 14bits + 8bits = 22bits
    Vec2i v0 = ptsx[0]; // 22-bits precision
    Vec2i v1 = ptsx[1];
    Vec2i v2 = ptsx[2];
    
    // Compute triangle equations
    e0ax = v1.y - v2.y; // 23-bits precision
    e0bx = v2.x - v1.x; // 23-bits precision
    int64_t e0cx_a = FXPMUL_27PREC_SGN<8>(e0ax, (v1.x + v2.x)); // 37-bits
    int64_t e0cx_b = FXPMUL_27PREC_SGN<8>(e0bx, (v1.y + v2.y)); // 37-bits
    e0cx = (int32_t)(-(e0cx_a + e0cx_b) >> 1); // 36-bits
    e0tie = e0ax != 0 ? e0ax > 0 : e0bx > 0;
    
    e1ax = v2.y - v0.y; // 23-bits precision
    e1bx = v0.x - v2.x; // 23-bits precision
    int64_t e1cx_a = FXPMUL_27PREC_SGN<8>(e1ax, (v2.x + v0.x)); // 37-bits
    int64_t e1cx_b = FXPMUL_27PREC_SGN<8>(e1bx, (v2.y + v0.y)); // 37-bits
    e1cx = (int32_t)(-(e1cx_a + e1cx_b) >> 1); // 36-bits
    e1tie = e1ax != 0 ? e1ax > 0 : e1bx > 0;
    
    e2ax = v0.y - v1.y; // 23-bits precision
    e2bx = v1.x - v0.x; // 23-bits precision
    int64_t e2cx_a = FXPMUL_27PREC_SGN<8>(e2ax, (v0.x + v1.x)); // 37-bits
    int64_t e2cx_b = FXPMUL_27PREC_SGN<8>(e2bx, (v0.y + v1.y)); // 37-bits
    e2cx = (int32_t)(-(e2cx_a + e2cx_b) >> 1); // 36-bits
    e2tie = e2ax != 0 ? e2ax > 0 : e2bx > 0;
    
    
    // Z is in FXP format 1.24
    uint32_t v0zx = (1 << 24) - (vertex_a[2].i); // 25-bits unsigned
    uint32_t v1zx = (1 << 24) - (vertex_b[2].i); // 25-bits unsigned
    uint32_t v2zx = (1 << 24) - (vertex_c[2].i); // 25-bits unsigned
    
    // W needs to be start in 24.8 format because large z values (like z-far = 10000)
    assert(vertex_a[3].f <= pow(2,23)-1);
    assert(vertex_b[3].f <= pow(2,23)-1);
    assert(vertex_c[3].f <= pow(2,23)-1);
    int32_t v0wx = (vertex_a[3].f * (float)(1 << 8)); // 24.8 FXP
    int32_t v1wx = (vertex_b[3].f * (float)(1 << 8));
    int32_t v2wx = (vertex_c[3].f * (float)(1 << 8));
    // But the reciprocal can be 8.24
    // Property of the reciprocal:
    // 1/w = 1/mant * 2^(-exp) = (1/mant) * 2^(24-exp) * 2^(-24)
    // W of [1.0, 10000.0], 1/w fits nicely in [0;1.0]
    // W of [0.1, 10000.0], 1/w fits nicely in the format 8.24
    invw0x = (int32_t)(RECIP::ComputeRecip8_44((uint64_t)v0wx) >> 20); // Now in 8.24
    invw1x = (int32_t)(RECIP::ComputeRecip8_44((uint64_t)v1wx) >> 20); // Now in 8.24
    invw2x = (int32_t)(RECIP::ComputeRecip8_44((uint64_t)v2wx) >> 20); // Now in 8.24
    
    // 8.24 * 24.8  => 32.32
    // Then when computing z?x, make sure to shift >> 8 bits less (16 versus 24)
    int32_t za_pre = (int32_t)(FXPMUL_27PREC_SGN<16>(v0zx, (int32_t)e0ax) + FXPMUL_27PREC_SGN<16>(v1zx, (int32_t)e1ax) + FXPMUL_27PREC_SGN<16>(v2zx, (int32_t)e2ax));
    int32_t zb_pre = (int32_t)(FXPMUL_27PREC_SGN<16>(v0zx, (int32_t)e0bx) + FXPMUL_27PREC_SGN<16>(v1zx, (int32_t)e1bx) + FXPMUL_27PREC_SGN<16>(v2zx, (int32_t)e2bx));
    
    int64_t zc_pre = (FXPMUL_44PREC_SGN<16>(v0zx, (int64_t)e0cx) + FXPMUL_44PREC_SGN<16>(v1zx, (int64_t)e1cx) + FXPMUL_44PREC_SGN<16>(v2zx, (int64_t)e2cx));
    
    
    int64_t area2x = e0cx + e1cx + e2cx; // 37-bits
    // At this point, no triangle should have negative area since back-face culling has been done
    // 1. Make sure aera is positive and not zero
    if (area2x <= 0)
        return;
    // Sub-pixel triangles are culled
    // (256 because the area is doubled, meaning the 9th bit (256) indicates actual 0.5px area)
    if (area2x <= 256)
        return;
    
    // Since norm_area2x is in [2^23, 2^24 - 1], factorx is guaranteed to be in [256, 512]
    //uint32_t factorx = RECIP::ComputeRecip8_24(norm_area2x); // Returns 8.24 format
    //uint32_t factorx = RECIP::ComputeRecip8_24(area2x);
    //uint64_t factorx_test = RECIP::ComputeRecip8_44(area2x);
    //uint32_t test = (uint32_t)(factorx_test >> 20);
    //assert(factorx == test);
    uint64_t factorx_44 = RECIP::ComputeRecip8_44(area2x); // 8.44 format
    uint32_t factorx_32 = static_cast<uint32_t>(factorx_44 >> 12); // 0.32 format
   
    // 8.24 x 16.16 => 24.24, then shift >> 8 to get 8.24
    // Apply the adjustment shift to the result since factorx was computed with a shifted area2x to fit in 24.8 format
    //zax = FXPMUL_27PREC_SGN<16>(factorx, za_pre);
    //zbx = FXPMUL_27PREC_SGN<16>(factorx, zb_pre);
    //zcx = FXPMUL_64PREC<16>(factorx, zc_pre);
    
    // 8.32 x 16.16 => 24.48, then shift >> 24 to get 8.24
    // Multiplier needs 35 bits of precision, but result fits in 8.24 (int32_t)
    zax = (int32_t)FXPMUL_35PREC_SGN<24>(factorx_32, za_pre);
    zbx = (int32_t)FXPMUL_35PREC_SGN<24>(factorx_32, zb_pre);
    zcx = (int32_t)FXPMUL_44PREC_SGN<24>(factorx_32, zc_pre);
    
    // Q8.24 * Q24.8  => Q32.32 Only need shifting result by 8, but we shift by 16 to fit in 8.24 format !
    // Then when using invw..x_e..x variables, we make sure to shift the result >> one less time to account for this
    // (See for instance invwax = ... only shifting with radix=16 even though format is Q8.24)
    int32_t invw0x_e0ax = (int32_t)FXPMUL_35PREC_SGN<16>(invw0x, e0ax);
    int32_t invw1x_e1ax = (int32_t)FXPMUL_35PREC_SGN<16>(invw1x, e1ax);
    int32_t invw2x_e2ax = (int32_t)FXPMUL_35PREC_SGN<16>(invw2x, e2ax);
    int32_t invw0x_e0bx = (int32_t)FXPMUL_35PREC_SGN<16>(invw0x, e0bx);
    int32_t invw1x_e1bx = (int32_t)FXPMUL_35PREC_SGN<16>(invw1x, e1bx);
    int32_t invw2x_e2bx = (int32_t)FXPMUL_35PREC_SGN<16>(invw2x, e2bx);
    int32_t invw0x_e0cx = (int32_t)FXPMUL_44PREC_SGN<16>(invw0x, e0cx);
    int32_t invw1x_e1cx = (int32_t)FXPMUL_44PREC_SGN<16>(invw1x, e1cx);
    int32_t invw2x_e2cx = (int32_t)FXPMUL_44PREC_SGN<16>(invw2x, e2cx);
    
    int32_t invwa_pre = (invw0x_e0ax + invw1x_e1ax + invw2x_e2ax);
    int32_t invwb_pre = (invw0x_e0bx + invw1x_e1bx + invw2x_e2bx);
    int64_t invwc_pre = (invw0x_e0cx + invw1x_e1cx + invw2x_e2cx);
    invwax = (int32_t)FXPMUL_35PREC_SGN<24>((int64_t)factorx_32, invwa_pre);
    invwbx = (int32_t)FXPMUL_35PREC_SGN<24>((int64_t)factorx_32, invwb_pre);
    invwcx = (int64_t)FXPMUL_44PREC_SGN<24>((int64_t)factorx_32, invwc_pre);
        
    
    for (int pv = 0; pv < pvar_num*4; ++pv)
    {
        FloatParts pvar_va_fp = ExtractFloat(vertex_a[4+pv].f);
        FloatParts pvar_vb_fp = ExtractFloat(vertex_b[4+pv].f);
        FloatParts pvar_vc_fp = ExtractFloat(vertex_c[4+pv].f);
        
        // Convert only mantissa into 8.24 FXP format
        int32_t pvara_mantx = (int32_t)pvar_va_fp.mantissa;
        int32_t pvarb_mantx = (int32_t)pvar_vb_fp.mantissa;
        int32_t pvarc_mantx = (int32_t)pvar_vc_fp.mantissa;
        // 23-bit mantissa to 24-bit mantissa (8.24 format)
        pvara_mantx <<= 1;
        pvarb_mantx <<= 1;
        pvarc_mantx <<= 1;
        // Add the implicit 1 to the mantissa
        if (pvar_va_fp.exponent != 0)
            pvara_mantx |= 0x1000000;
        if (pvar_vb_fp.exponent != 0)
            pvarb_mantx |= 0x1000000;
        if (pvar_vc_fp.exponent != 0)
            pvarc_mantx |= 0x1000000;
        // Format is signed, therefore apply 2s complement if sign is set
        pvara_mantx *= ((int32_t)pvar_va_fp.sign == 1 ? -1 : 1);
        pvarb_mantx *= ((int32_t)pvar_vb_fp.sign == 1 ? -1 : 1);
        pvarc_mantx *= ((int32_t)pvar_vc_fp.sign == 1 ? -1 : 1);
        // Save the exponent for later reconstitution
        int32_t max_exponent = std::max(pvar_va_fp.exponent, std::max(pvar_vb_fp.exponent, pvar_vc_fp.exponent));
        int32_t exp_diffa = pvar_va_fp.exponent - max_exponent;
        int32_t exp_diffb = pvar_vb_fp.exponent - max_exponent;
        int32_t exp_diffc = pvar_vc_fp.exponent - max_exponent;
        pvar_exp[pv] = max_exponent;
        
        // Adjust the mantissas to align with the largest exponent range (so that additions and subtractions work)
        assert(exp_diffa <= 0);
        assert(exp_diffb <= 0);
        assert(exp_diffc <= 0);
        assert(exp_diffa <= 32); // Because otherwise that is apparently undefined behaviour... How hard would it be to mask the number to just 0 in that case ?! Thanks for nothing x86
        // gipitee is saying something like the shift amount is %32 on some hardware.. so we get weird results when the exponent is 0 and therefore when the gap between exponents is too large.
        assert(exp_diffb <= 32);
        assert(exp_diffc <= 32);
        if (exp_diffa < 0)
            pvara_mantx >>= (-exp_diffa);
        if (exp_diffb < 0)
            pvarb_mantx >>= (-exp_diffb);
        if (exp_diffc < 0)
            pvarc_mantx >>= (-exp_diffc);
        
//        assert(invw0x_e0ax < (int64_t)std::numeric_limits<int32_t>::max());
//        assert(invw1x_e1ax < (int64_t)std::numeric_limits<int32_t>::max());
//        assert(invw2x_e2ax < (int64_t)std::numeric_limits<int32_t>::max());
//        assert(invw0x_e0bx < (int64_t)std::numeric_limits<int32_t>::max());
//        assert(invw1x_e1bx < (int64_t)std::numeric_limits<int32_t>::max());
//        assert(invw2x_e2bx < (int64_t)std::numeric_limits<int32_t>::max());
//        assert(invw0x_e0cx < (int64_t)std::numeric_limits<int32_t>::max());
//        assert(invw1x_e1cx < (int64_t)std::numeric_limits<int32_t>::max());
//        assert(invw2x_e2cx < (int64_t)std::numeric_limits<int32_t>::max());
//        int32_t pvara_pre = FXPMUL_64PREC<24>(pvara_mantx, (int32_t)invw0x_e0ax) + FXPMUL_64PREC<24>(pvarb_mantx, (int32_t)invw1x_e1ax) + FXPMUL_64PREC<24>(pvarc_mantx, (int32_t)invw2x_e2ax);
//        int32_t pvarb_pre = FXPMUL_64PREC<24>(pvara_mantx, (int32_t)invw0x_e0bx) + FXPMUL_64PREC<24>(pvarb_mantx, (int32_t)invw1x_e1bx) + FXPMUL_64PREC<24>(pvarc_mantx, (int32_t)invw2x_e2bx);
//        int32_t pvarc_pre = FXPMUL_64PREC<24>(pvara_mantx, (int32_t)invw0x_e0cx) + FXPMUL_64PREC<24>(pvarb_mantx, (int32_t)invw1x_e1cx) + FXPMUL_64PREC<24>(pvarc_mantx, (int32_t)invw2x_e2cx);
        
        int64_t pvara_pre = FXPMUL_128PREC<24>(pvara_mantx, (int64_t)invw0x_e0ax) + FXPMUL_128PREC<24>(pvarb_mantx, (int64_t)invw1x_e1ax) + FXPMUL_128PREC<24>(pvarc_mantx, (int64_t)invw2x_e2ax);
        int64_t pvarb_pre = FXPMUL_128PREC<24>(pvara_mantx, (int64_t)invw0x_e0bx) + FXPMUL_128PREC<24>(pvarb_mantx, (int64_t)invw1x_e1bx) + FXPMUL_128PREC<24>(pvarc_mantx, (int64_t)invw2x_e2bx);
        int64_t pvarc_pre = FXPMUL_128PREC<24>(pvara_mantx, (int64_t)invw0x_e0cx) + FXPMUL_128PREC<24>(pvarb_mantx, (int64_t)invw1x_e1cx) + FXPMUL_128PREC<24>(pvarc_mantx, (int64_t)invw2x_e2cx);
        
        pvar_ax[pv] = (int32_t)FXPMUL_128PREC<24>((int64_t)factorx_32, pvara_pre);
        pvar_bx[pv] = (int32_t)FXPMUL_128PREC<24>((int64_t)factorx_32, pvarb_pre);
        pvar_cx[pv] = (int32_t)FXPMUL_128PREC<24>((int64_t)factorx_32, pvarc_pre);
    }
    
    const int scissor_x = GPU::viewport_scissor.scissor_x;
    const int scissor_y = GPU::viewport_scissor.scissor_y;
    const int scissor_maxx = scissor_x + GPU::viewport_scissor.scissor_width;
    const int scissor_maxy = scissor_y + GPU::viewport_scissor.scissor_height;
    
    
    Vec2i bboxmin(width << 8, height << 8);
    Vec2i bboxmax(0, 0);
    Vec2i clamp(width << 8, height << 8);
    
    for (int i = 0; i < 3; i++)
    {
        bboxmin.x = std::max(0, std::min(bboxmin.x, (int)ptsx[i].x));
        bboxmin.y = std::max(0, std::min(bboxmin.y, (int)ptsx[i].y));
        bboxmax.x = std::min(clamp.x, std::max(bboxmax.x, (int)ptsx[i].x));
        bboxmax.y = std::min(clamp.y, std::max(bboxmax.y, (int)ptsx[i].y));
    }
    
    // Round to block grid.
    bboxmin = fxp_to_int(bboxmin.x, bboxmin.y);
    bboxmax = fxp_to_int(bboxmax.x, bboxmax.y);
    
    // Scissor Test
    bboxmin.x = std::max(scissor_x, std::min(bboxmin.x, scissor_maxx));
    bboxmin.y = std::max(scissor_y, std::min(bboxmin.y, scissor_maxy));
    bboxmax.x = std::max(scissor_x, std::min(bboxmax.x, scissor_maxx));
    bboxmax.y = std::max(scissor_y, std::min(bboxmax.y, scissor_maxy));
    
    uint32_t minX = bboxmin.x & ~(BLOCK_SIZE - 1);
    uint32_t maxX = bboxmax.x & ~(BLOCK_SIZE - 1);
    uint32_t minY = bboxmin.y & ~(BLOCK_SIZE - 1);
    uint32_t maxY = bboxmax.y & ~(BLOCK_SIZE - 1);
    
    // Because the grid size is a power of 2, this means that when we align with the tilegrid, we also align with the quadgrid
    // 2x2 pixels -> meaning no pixel pos X or Y can be odd
    // Unless subgrid size is 1, this is not possible -> to be sure, we still snap the grid to atleast the quad grid
    minX = minX & 0xFFFFFFFE;
    maxX = maxX & 0xFFFFFFFE;
    minY = minY & 0xFFFFFFFE;
    maxY = maxY & 0xFFFFFFFE;
    assert((minX & 0x1) == 0);
    assert((minY & 0x1) == 0);
    assert((maxX & 0x1) == 0);
    assert((maxY & 0x1) == 0);
    
    
    uint32_t tile_startX = minX >> SHFT_BLOCK_SIZE; // (minX / BLOCK_SIZE)
    uint32_t tileX = tile_startX;
    uint32_t tileY = minY >> SHFT_BLOCK_SIZE; // (minY / BLOCK_SIZE)
    
    // xfx and yfx are eval points at middle of the pixel
    int32_t xfx = (minX << 8) | (1 << 7);
    int32_t yfx = (minY << 8) | (1 << 7);
    
    // Amount to move each attribute by a full tile (_s)
    int32_t e0ax_s = (e0ax << SHFT_BLOCK_SIZE); // (e0ax * (BLOCK_SIZE << 8))
    int32_t e1ax_s = (e1ax << SHFT_BLOCK_SIZE);
    int32_t e2ax_s = (e2ax << SHFT_BLOCK_SIZE);
    int32_t e0bx_s = (e0bx << SHFT_BLOCK_SIZE);
    int32_t e1bx_s = (e1bx << SHFT_BLOCK_SIZE);
    int32_t e2bx_s = (e2bx << SHFT_BLOCK_SIZE);
    int32_t zax_s  = (zax << SHFT_BLOCK_SIZE);
    int32_t zbx_s  = (zbx << SHFT_BLOCK_SIZE);
    //int64_t zcx_s = ((int64_t)zcx << SHFT_BLOCK_SIZE);
    int32_t invwax_s = (invwax << SHFT_BLOCK_SIZE);
    int32_t invwbx_s = (invwbx << SHFT_BLOCK_SIZE);
    int64_t pvarax_s[MAX_PVARS];
    int64_t pvarbx_s[MAX_PVARS];
    for (int pv = 0; pv < MAX_PVARS; ++pv)
    {
        pvarax_s[pv] = ((int64_t)pvar_ax[pv] << SHFT_BLOCK_SIZE);
        pvarbx_s[pv] = ((int64_t)pvar_bx[pv] << SHFT_BLOCK_SIZE);
    }
    
    // Amount to move every attribute by full tile - 1 (_s_m1)
    int32_t e0ax_s_m1 = e0ax_s - e0ax;
    int32_t e1ax_s_m1 = e1ax_s - e1ax;
    int32_t e2ax_s_m1 = e2ax_s - e2ax;
    int32_t e0bx_s_m1 = e0bx_s - e0bx;
    int32_t e1bx_s_m1 = e1bx_s - e1bx;
    int32_t e2bx_s_m1 = e2bx_s - e2bx;
    int32_t zax_s_m1  = zax_s  - zax;
    int32_t zbx_s_m1  = zbx_s  - zbx;
    
    // Starting values for all attributes
    int32_t e00v0x  = (int32_t)(((int64_t)e0ax * xfx >> 8) + ((int64_t)e0bx * yfx >> 8)) + e0cx;
    int32_t e00v1x  = (int32_t)(((int64_t)e1ax * xfx >> 8) + ((int64_t)e1bx * yfx >> 8)) + e1cx;
    int32_t e00v2x  = (int32_t)(((int64_t)e2ax * xfx >> 8) + ((int64_t)e2bx * yfx >> 8)) + e2cx;
    int32_t z00x    = (int32_t)(((int64_t)zax * (int64_t)xfx >> 8) + ((int64_t)zbx * (int64_t)yfx >> 8)) + zcx;
    int32_t invw00x = (int32_t)(((int64_t)invwax * (int64_t)xfx >> 8) + (int32_t)((int64_t)invwbx * (int64_t)yfx >> 8)) + (int32_t)invwcx;
    
    int64_t pvar00x[MAX_PVARS];
    for (int pv = 0; pv < MAX_PVARS; ++pv)
    {
        int64_t pvar_fullprec = (int64_t)(((int64_t)pvar_ax[pv] * (int64_t)xfx >> 8) + ((int64_t)pvar_bx[pv] * (int64_t)yfx >> 8)) + pvar_cx[pv];
//        if (pvar_fullprec > (int64_t)std::numeric_limits<int32_t>::max())
//        {
//            float val = ConvertToFloat(pvar_fullprec, pvar_exp[pv]);
//            std::cout << "";
//        }
        pvar00x[pv] = pvar_fullprec;
    }
    
    int32_t e01v0x = e00v0x + e0bx_s_m1;
    int32_t e01v1x = e00v1x + e1bx_s_m1;
    int32_t e01v2x = e00v2x + e2bx_s_m1;
    int32_t z01x   = z00x   + zbx_s_m1;

    int32_t e10v0x = e00v0x + e0ax_s_m1;
    int32_t e10v1x = e00v1x + e1ax_s_m1;
    int32_t e10v2x = e00v2x + e2ax_s_m1;
    int32_t z10x   = z00x   + zax_s_m1;
    
    int32_t e11v0x = e10v0x + e0bx_s_m1;
    int32_t e11v1x = e10v1x + e1bx_s_m1;
    int32_t e11v2x = e10v2x + e2bx_s_m1;
    int32_t z11x   = z10x   + zbx_s_m1;
    
    uint32_t stepsX = ((maxX - minX) >> SHFT_BLOCK_SIZE) + 1; // ((maxX - minX) / BLOCK_SIZE + 1)
    uint32_t stepsY = ((maxY - minY) >> SHFT_BLOCK_SIZE) + 1; // ((maxY - minY) / BLOCK_SIZE + 1)
    
    for (uint32_t by = 0; by < stepsY; ++by)
    {
        int32_t e00v0xy = e00v0x;
        int32_t e00v1xy = e00v1x;
        int32_t e00v2xy = e00v2x;
        int32_t z00xy = z00x;
        int32_t invw00xy = invw00x;
        int64_t pvar00xy[MAX_PVARS];
        std::memcpy(pvar00xy, pvar00x, sizeof(pvar00x[0])*MAX_PVARS);
        int64_t pvar00xy_adj[MAX_PVARS];
        std::memcpy(pvar00xy_adj, pvar00x, sizeof(pvar00x[0])*MAX_PVARS);
        
        int32_t e01v0xy = e01v0x;
        int32_t e01v1xy = e01v1x;
        int32_t e01v2xy = e01v2x;
        int32_t z01xy = z01x;

        int32_t e10v0xy = e10v0x;
        int32_t e10v1xy = e10v1x;
        int32_t e10v2xy = e10v2x;
        int32_t z10xy = z10x;

        int32_t e11v0xy = e11v0x;
        int32_t e11v1xy = e11v1x;
        int32_t e11v2xy = e11v2x;
        int32_t z11xy = z11x;
        
        int y = minY + (by << SHFT_BLOCK_SIZE); // P.X, P.Y format 8.24
        uint32_t tile_starty = std::max<uint32_t>(y, bboxmin.y);
        int64_t yx = (int64_t)((int64_t)tile_starty << 24) + 0x800000;
        int64_t yx_adj = (yx-0x800000) - (int64_t)((int64_t)y << 24);
        
        int64_t tile_ymaxx = (int64_t)((int64_t)std::min<int64_t>((y+BLOCK_SIZE-1), bboxmax.y) << 24) + 0x800000;
        int64_t tile_ymaxx_adj = (tile_ymaxx-0x800000) - ((int64_t)(y+BLOCK_SIZE-1) << 24);
        
        uint32_t block_starty_adj = tile_starty & 0x1; // Need to go back 1 pixel in y
        int32_t block_starty = tile_starty & ~0x1;
        assert((block_starty & 0x1) == 0); // Should always be aligned with the quad grid
        
        int yxi_adj = (int)(yx_adj >> 24);
        assert(yxi_adj >= 0 && yxi_adj <= 7);
        int tile_ymaxi_adj = -(int)(tile_ymaxx_adj >> 24);
        assert(tile_ymaxi_adj >= 0 && tile_ymaxi_adj <= 7);
        
        int32_t invw_b_adj = (-(int32_t)((yxi_adj >> 0) & 1) & (invwbx << 0)) +
                             (-(int32_t)((yxi_adj >> 1) & 1) & (invwbx << 1)) +
                             (-(int32_t)((yxi_adj >> 2) & 1) & (invwbx << 2));
        int64_t pvar_b_adj[MAX_PVARS];
        for (int pv = 0; pv < MAX_PVARS; ++pv)
        {
            pvar_b_adj[pv] = (-(int64_t)((yxi_adj >> 0) & 1) & (pvar_bx[pv] << 0)) +
                             (-(int64_t)((yxi_adj >> 1) & 1) & (pvar_bx[pv] << 1)) +
                             (-(int64_t)((yxi_adj >> 2) & 1) & (pvar_bx[pv] << 2));
        }
        int32_t zbmin_adjust = (-(int32_t)((yxi_adj >> 0) & 1) & (zbx << 0)) +
                               (-(int32_t)((yxi_adj >> 1) & 1) & (zbx << 1)) +
                               (-(int32_t)((yxi_adj >> 2) & 1) & (zbx << 2));
        int32_t zbmax_adjust = (-(int32_t)((tile_ymaxi_adj >> 0) & 1) & (zbx << 0)) +
                               (-(int32_t)((tile_ymaxi_adj >> 1) & 1) & (zbx << 1)) +
                               (-(int32_t)((tile_ymaxi_adj >> 2) & 1) & (zbx << 2));
        
        for(uint32_t bx = 0; bx < stepsX; ++bx)
        {
            int x = minX + (bx << SHFT_BLOCK_SIZE); // (minX + (bx * BLOCK_SIZE))
            uint32_t tile_startx = std::max<uint32_t>(x, bboxmin.x); // Not aligned with the quad grid ! // This actual pixel value of start of triangle
            int64_t xx = (int64_t)((int64_t)tile_startx << 24) + 0x800000;
            int64_t xx_adj = (xx-0x800000) - (int64_t)((int64_t)x << 24);
            
            // Format 8.24 fixed point
            int64_t tile_xmaxx = (int64_t)((int64_t)std::min<int64_t>((x+BLOCK_SIZE-1), bboxmax.x) << 24) + 0x800000;
            int64_t tile_xmaxx_adj = (tile_xmaxx-0x800000) - ((int64_t)(x+BLOCK_SIZE-1) << 24);
            
            uint32_t block_startx_adj = tile_startx & 0x1; // Need to go back 1 pixel in x
            uint32_t block_startx = tile_startx & ~0x1;
            assert((block_startx & 0x1) == 0); // Should always be aligned with the quad grid
            
            int xxi_adj = (int)(xx_adj >> 24);
            assert(xxi_adj >= 0 && xxi_adj <= 7);
            int tile_xmaxi_adj = -(int)(tile_xmaxx_adj >> 24);
            assert(tile_xmaxi_adj >= 0 && tile_xmaxi_adj <= 7);
            
            // Adjust attributes according to the clipping done to the tile (clipped by bbox)
            
            int32_t invw_adj = (-(int32_t)((xxi_adj >> 0) & 1) & (invwax << 0)) +
                               (-(int32_t)((xxi_adj >> 1) & 1) & (invwax << 1)) +
                               (-(int32_t)((xxi_adj >> 2) & 1) & (invwax << 2));
            invw_adj += invw_b_adj;
            int32_t invw00xy_adj = invw00xy + invw_adj;
            
            for (int pv = 0; pv < MAX_PVARS; ++pv)
            {
                int64_t pvar_adj = (-(int64_t)((xxi_adj >> 0) & 1) & (pvar_ax[pv] << 0)) +
                                   (-(int64_t)((xxi_adj >> 1) & 1) & (pvar_ax[pv] << 1)) +
                                   (-(int64_t)((xxi_adj >> 2) & 1) & (pvar_ax[pv] << 2));
                pvar_adj += pvar_b_adj[pv];
                pvar00xy_adj[pv] = pvar00xy[pv] + pvar_adj;
            }
            
            
            //int64_t zamin_adjust = FXPMUL_128PREC<24>(zax, xx_adj);
            int32_t zamin_adjust = (-(int32_t)((xxi_adj >> 0) & 1) & (zax << 0)) +
                                   (-(int32_t)((xxi_adj >> 1) & 1) & (zax << 1)) +
                                   (-(int32_t)((xxi_adj >> 2) & 1) & (zax << 2));
            
            //int64_t zamax_adjust = FXPMUL_128PREC<24>(zax, tile_xmaxx_adj);
            int32_t zamax_adjust = (-(int32_t)((tile_xmaxi_adj >> 0) & 1) & (zax << 0)) +
                                   (-(int32_t)((tile_xmaxi_adj >> 1) & 1) & (zax << 1)) +
                                   (-(int32_t)((tile_xmaxi_adj >> 2) & 1) & (zax << 2));
            
            // Z00
            int32_t z00xy_adj = z00xy + zamin_adjust + zbmin_adjust; // Adjust according to minx/miny clipping
            // Z10 - Across y - right upper corner
            int32_t z10xy_adj = z10xy + zamax_adjust; // Adjust according to tilemax clipping
            z10xy_adj = z10xy_adj + zbmin_adjust; // Adjust according to minx/miny clipping
            // Z01 - Across x -  left-bottom corner
            int32_t z01xy_adj = z01xy + zbmax_adjust; // Adjust according to tilemax clipping
            z01xy_adj = z01xy_adj + zamin_adjust; // Adjust according to minx/miny clipping
            // Z11
            int32_t z11xy_adj = z11xy + zamax_adjust + zbmax_adjust; // Adjust according to tilemax clipping
            
            // Test hierarchical Z - Compare against 4 corners of the tile (For convex geometry this is enough)
            // Fixed-point hierarchical Z values
            
            // Max depth is closest point in tile
            uint32_t max_depth_of_tilex = (uint32_t)std::max(std::max(z00xy_adj, z10xy_adj), std::max(z01xy_adj, z11xy_adj));
            uint32_t prev_min_depthx = hierarchical_zx[tileY * num_tiles_x + tileX];
            
            if (max_depth_of_tilex >= prev_min_depthx)
            {
                bool e00_0 = e00v0xy > 0 || (e00v0xy == 0 && e0tie);
                bool e00_1 = e00v1xy > 0 || (e00v1xy == 0 && e1tie);
                bool e00_2 = e00v2xy > 0 || (e00v2xy == 0 && e2tie);
                bool e00_all = e00_0 && e00_1 && e00_2;
                bool e01_0 = e01v0xy > 0 || (e01v0xy == 0 && e0tie);
                bool e01_1 = e01v1xy > 0 || (e01v1xy == 0 && e1tie);
                bool e01_2 = e01v2xy > 0 || (e01v2xy == 0 && e2tie);
                bool e01_all = e01_0 && e01_1 && e01_2;
                bool e10_0 = e10v0xy > 0 || (e10v0xy == 0 && e0tie);
                bool e10_1 = e10v1xy > 0 || (e10v1xy == 0 && e1tie);
                bool e10_2 = e10v2xy > 0 || (e10v2xy == 0 && e2tie);
                bool e10_all = e10_0 && e10_1 && e10_2;
                bool e11_0 = e11v0xy > 0 || (e11v0xy == 0 && e0tie);
                bool e11_1 = e11v1xy > 0 || (e11v1xy == 0 && e1tie);
                bool e11_2 = e11v2xy > 0 || (e11v2xy == 0 && e2tie);
                bool e11_all = e11_0 && e11_1 && e11_2;
                
                int result = e00_all + e01_all + e10_all + e11_all;
                
                uint32_t tile_min_depthx = 0; // z-far
                
                if (block_startx_adj)
                {
                    z00xy_adj -= zax;
                    invw00xy_adj -= invwax;
                    for (int pv = 0; pv < MAX_PVARS; ++pv)
                        pvar00xy_adj[pv] -= pvar_ax[pv];
                }
                if (block_starty_adj)
                {
                    z00xy_adj -= zbx;
                    invw00xy_adj -= invwbx;
                    for (int pv = 0; pv < MAX_PVARS; ++pv)
                        pvar00xy_adj[pv] -= pvar_bx[pv];
                }
                
                if (result == 0)
                {
                    // Potentially Outside
                    bool e00Same = e00_0 == e00_1 == e00_2;
                    bool e01Same = e01_0 == e01_1 == e01_2;
                    bool e10Same = e10_0 == e10_1 == e10_2;
                    bool e11Same = e11_0 == e11_1 == e11_2;
                    
                    if (!e00Same || !e01Same || !e10Same || !e11Same)
                    {
                        RasterizeBlockSubGridQuads<true>(canvas, pvar_num, offset, Vec2i(block_startx,block_starty), Vec2i(bboxmax.x, bboxmax.y), z00xy_adj, invw00xy_adj, pvar00xy_adj, tile_min_depthx);
                    }
                }
                else if (result == 4)
                {
                    // Fully covered
                    RasterizeBlockSubGridQuads<false>(canvas, pvar_num, offset, Vec2i(block_startx,block_starty), Vec2i(bboxmax.x, bboxmax.y), z00xy_adj, invw00xy_adj, pvar00xy_adj, tile_min_depthx);
                }
                else
                {
                    RasterizeBlockSubGridQuads<true>(canvas, pvar_num, offset, Vec2i(block_startx,block_starty), Vec2i(bboxmax.x, bboxmax.y), z00xy_adj, invw00xy_adj, pvar00xy_adj, tile_min_depthx);
                }
                
                // Check if new tile_min_depth is lower (closer) than what is in the hierarchical Z buffer
                // Also, if triangle was not fully rasterized on the tile, we cannot use
                // the tile_min_depth computed during rasterization
                if (result == 4 && tile_min_depthx > prev_min_depthx)
                {
                    hierarchical_zx[tileY * num_tiles_x + tileX] = tile_min_depthx;
                }
            }
            
            e00v0xy = e00v0xy + e0ax_s;
            e00v1xy = e00v1xy + e1ax_s;
            e00v2xy = e00v2xy + e2ax_s;
            z00xy += zax_s;
            invw00xy += invwax_s;
            for (int pv = 0; pv < MAX_PVARS; ++pv)
                pvar00xy[pv] += pvarax_s[pv];

            e01v0xy = e01v0xy + e0ax_s;
            e01v1xy = e01v1xy + e1ax_s;
            e01v2xy = e01v2xy + e2ax_s;
            z01xy += zax_s;

            e10v0xy = e10v0xy + e0ax_s;
            e10v1xy = e10v1xy + e1ax_s;
            e10v2xy = e10v2xy + e2ax_s;
            z10xy += zax_s;

            e11v0xy = e11v0xy + e0ax_s;
            e11v1xy = e11v1xy + e1ax_s;
            e11v2xy = e11v2xy + e2ax_s;
            z11xy += zax_s;
            
            tileX += 1;
        }
        
        e00v0x = e00v0x + e0bx_s;
        e00v1x = e00v1x + e1bx_s;
        e00v2x = e00v2x + e2bx_s;
        z00x += zbx_s;
        invw00x += invwbx_s;
        for (int pv = 0; pv < MAX_PVARS; ++pv)
            pvar00x[pv] += pvarbx_s[pv];

        e01v0x = e01v0x + e0bx_s;
        e01v1x = e01v1x + e1bx_s;
        e01v2x = e01v2x + e2bx_s;
        z01x += zbx_s;

        e10v0x = e10v0x + e0bx_s;
        e10v1x = e10v1x + e1bx_s;
        e10v2x = e10v2x + e2bx_s;
        z10x += zbx_s;

        e11v0x = e11v0x + e0bx_s;
        e11v1x = e11v1x + e1bx_s;
        e11v2x = e11v2x + e2bx_s;
        z11x += zbx_s;
        
        tileX = tile_startX;
        tileY += 1;
    }
}


template <bool test_edges>
void RasterizeBlockSubGridQuads(Canvas& canvas, int pvar_num, int offset, Vec2i blockmin, Vec2i bboxmax,
                                int64_t zstart, int64_t invwstart, int64_t pvarstart[MAX_PVARS],
                                uint32_t& tile_min_depth_out)
{
    // Every call to rasterize subgrid is snap aligned with the quad grid
    assert((blockmin.x & 0x1) == 0);
    assert((blockmin.y & 0x1) == 0);
    
    uint32_t tile_min_depthx = (2 << 24); // 2.0f
    
    int32_t xfx = (blockmin.x << 8) | (1 << 7);
    int32_t yfx = (blockmin.y << 8) | (1 << 7);
    
    int32_t ev0x;
    int32_t ev1x;
    int32_t ev2x;
    if (test_edges)
    {
        ev0x = (int32_t)(((int64_t)e0ax * xfx >> 8) + ((int64_t)e0bx * yfx >> 8)) + e0cx;
        ev1x = (int32_t)(((int64_t)e1ax * xfx >> 8) + ((int64_t)e1bx * yfx >> 8)) + e1cx;
        ev2x = (int32_t)(((int64_t)e2ax * xfx >> 8) + ((int64_t)e2bx * yfx >> 8)) + e2cx;
    }
    
    // Start parameter data of the block (coming from coarse rasterizer)
    int32_t zint_linex = (int32_t)zstart;
    int32_t invwint_linex = (int32_t)invwstart;
    int64_t pvar_inv_linex[MAX_PVARS];
    std::memcpy(pvar_inv_linex, pvarstart, sizeof(pvarstart[0])*MAX_PVARS);
    
    uint32_t x_max = std::min(blockmin.x + BLOCK_SIZE, bboxmax.x+1);
    uint32_t y_max = std::min(blockmin.y + BLOCK_SIZE, bboxmax.y+1);
    // Make sure that we consider even the last quad if bboxmax ends in it
    if (x_max & 0x1) x_max++;
    if (y_max & 0x1) y_max++;
    
    Vec2i p = { blockmin.x, blockmin.y };
    
    for (p.y = blockmin.y; p.y < y_max; p.y += 2)
    {
        // Copy all the data for a new line
        int64_t pvar_invyx[MAX_PVARS];
        int32_t ev0xy = ev0x; int32_t ev1xy = ev1x; int32_t ev2xy = ev2x;
        uint32_t zintyx = (uint32_t)zint_linex;
        int32_t invwintyx = invwint_linex;
        std::memcpy(pvar_invyx, pvar_inv_linex, sizeof(pvar_inv_linex[0])*MAX_PVARS);
        
        for (p.x = blockmin.x; p.x < x_max; p.x += 2)
        {
            // ||-------------------------------------------------
            // QUAD RASTERIZATION
            // ||-------------------------------------------------
            
            // Output of quad rasterization
            uint32_t depthsx[4];
            std::memset(depthsx, 0, sizeof(uint32_t)*4);
            int32_t quad_invwintsx[4];
            std::memset(quad_invwintsx, 0, sizeof(int32_t)*4);
            int64_t quad_inv_pvarsx[4][MAX_PVARS];
            std::memset(quad_inv_pvarsx, 0, sizeof(int64_t)*(MAX_PVARS*4));
            
            // Quad line data
            int64_t pvar_inv_quad_linex[MAX_PVARS];
            int32_t ev0x_quad_line = ev0xy; int32_t ev1x_quad_line = ev1xy; int32_t ev2x_quad_line = ev2xy;
            uint32_t zint_quad_linex = zintyx;
            int32_t invwint_quad_linex = invwintyx;
            std::memcpy(pvar_inv_quad_linex, pvar_invyx, sizeof(pvar_invyx[0])*MAX_PVARS);
            
            // p.x and p.y are position of a quad
            uint8_t coverage_mask = 0;
            for (int qy = 0; qy < 2; ++qy)
            {
                // Quad pixel data
                int64_t pvar_inv_quad_xx[MAX_PVARS];
                int32_t ev0x_quad_x = ev0x_quad_line; int32_t ev1x_quad_x = ev1x_quad_line; int32_t ev2x_quad_x = ev2x_quad_line;
                uint32_t zint_quad_xx = zint_quad_linex;
                int32_t invwint_quad_xx = invwint_quad_linex;
                std::memcpy(pvar_inv_quad_xx, pvar_inv_quad_linex, sizeof(pvar_inv_quad_linex[0])*MAX_PVARS);
                
                for (int qx = 0; qx < 2; ++qx)
                {
                    // Do coverage test
                    if (!test_edges ||
                        ((ev0x_quad_x > 0 || (ev0x_quad_x == 0 && e0tie)) &&
                         (ev1x_quad_x > 0 || (ev1x_quad_x == 0 && e1tie)) &&
                         (ev2x_quad_x > 0 || (ev2x_quad_x == 0 && e2tie))))
                    {
                        Vec2i frag_pos = p + Vec2i(qx,qy);
                        uint32_t fpzx = zint_quad_xx;
                        
                        
                        // Z-clamp
                        if (fpzx <= 0) continue;
                        if (fpzx >= 0x1000000) continue;
                        
                        uint32_t cur_depthx = canvas.depth_bufferx[frag_pos.y][frag_pos.x];
                        if (cur_depthx < fpzx)
                        {
                            // Fragment is inside edge equations + valid depth
                            coverage_mask |= 1 << (qx + (qy << 1));
                            // Update the depth
                            // Kindof a hack, this should not be updated here - even if the coverage did pass !
                            //canvas.depth_buffer[frag_pos.y][frag_pos.x] = fpz;
                            canvas.depth_bufferx[frag_pos.y][frag_pos.x] = fpzx;
                            
                            uint8_t index = qx | (qy << 1);
                            depthsx[index] = fpzx;
                            
                            quad_invwintsx[index] = invwint_quad_xx;
                            std::memcpy(quad_inv_pvarsx[index], pvar_inv_quad_xx, sizeof(pvar_inv_quad_xx[0])*MAX_PVARS);
                            
                            tile_min_depthx = std::min<uint32_t>(tile_min_depthx, fpzx);
                        }
                    }
                    
                    zint_quad_xx += zax;
                    invwint_quad_xx += invwax;
                    for (int pv = 0; pv < pvar_num*4; ++pv)
                    {
                        pvar_inv_quad_xx[pv] = pvar_inv_quad_xx[pv] + pvar_ax[pv];
                    }
                    if (test_edges)
                    {
                        ev0x_quad_x += e0ax;
                        ev1x_quad_x += e1ax;
                        ev2x_quad_x += e2ax;
                    }
                }
                
                zint_quad_linex += zbx;
                invwint_quad_linex += invwbx;
                for (int pv = 0; pv < pvar_num*4; ++pv)
                {
                    pvar_inv_quad_linex[pv] = pvar_inv_quad_linex[pv] + pvar_bx[pv];
                }
                if (test_edges)
                {
                    ev0x_quad_line += e0bx;
                    ev1x_quad_line += e1bx;
                    ev2x_quad_line += e2bx;
                }
            }
            
            
            // If any pixel in the quad passed coverage test, then shade all of the quad !
            if (coverage_mask)
            {
                // Convert pvar fxp data into proper floats to send to shader stage
                float quad_inv_pvars[4][MAX_PVARS];
                for (int pv = 0; pv < pvar_num*4; ++pv)
                {
                    float temp_quad_inv1 = ConvertToFloat(quad_inv_pvarsx[0][pv], pvar_exp[pv]);
                    float temp_quad_inv2 = ConvertToFloat(quad_inv_pvarsx[1][pv], pvar_exp[pv]);
                    float temp_quad_inv3 = ConvertToFloat(quad_inv_pvarsx[2][pv], pvar_exp[pv]);
                    float temp_quad_inv4 = ConvertToFloat(quad_inv_pvarsx[3][pv], pvar_exp[pv]);
                    
                    quad_inv_pvars[0][pv] = temp_quad_inv1;
                    quad_inv_pvars[1][pv] = temp_quad_inv2;
                    quad_inv_pvars[2][pv] = temp_quad_inv3;
                    quad_inv_pvars[3][pv] = temp_quad_inv4;
                }
                ShadeTexture(canvas, p, coverage_mask, depthsx, quad_invwintsx, quad_inv_pvars);
            }
            // ||-------------------------------------------------
            // QUAD RASTERIZATION
            // ||-------------------------------------------------
            
            
            zintyx += (zax << 1);
            invwintyx += (invwax << 1);
            for (int pv = 0; pv < pvar_num*4; ++pv)
            {
                pvar_invyx[pv] = pvar_invyx[pv] + (pvar_ax[pv] << 1);
            }
            if (test_edges)
            {
                ev0xy += e0ax << 1;
                ev1xy += e1ax << 1;
                ev2xy += e2ax << 1;
            }
        }
        
        zint_linex += (zbx << 1);
        invwint_linex += (invwbx << 1);
        for (int pv = 0; pv < pvar_num*4; ++pv)
        {
            pvar_inv_linex[pv] = pvar_inv_linex[pv] + (pvar_bx[pv] << 1);
        }
        if (test_edges)
        {
            ev0x += e0bx << 1;
            ev1x += e1bx << 1;
            ev2x += e2bx << 1;
        }
    }
    
    if (tile_min_depthx == (2 << 24))
        tile_min_depth_out = 0; // means z-far was our minimum depth
    else
        tile_min_depth_out = tile_min_depthx;
}
*/
