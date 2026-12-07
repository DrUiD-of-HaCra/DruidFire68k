#pragma once
// Preserved pre-optimization sprite loops; independent pixel/performance oracle.
// Uses the same Canvas and sine table; no optimized sprite code is called.
#include "../src/render-int.h"
namespace sprite_before {
using fast::sn;
using fast::cs;
struct Renderer {
    ab::Canvas &canvas;

    // Bind the renderer to the target canvas.
    explicit Renderer( ab::Canvas &c ) : canvas( c )
    {
    }

    // Draw the 2D benchmark workload.
    void draw2d( int kind, unsigned frame )
    {
        canvas.gradient( );
        int cx = canvas.w / 2 + sn( frame * 47849569U ) * canvas.w * 3 / (16384*20);
        int scale = kind == 6 ? 14746 + sn( frame * 34178264U ) / 2 : 11469;
        sprite( cx, canvas.h / 2, kind == 5 ? frame * 27342611U : 0, scale, kind == 4 );
    }

    // Integer inverse mapping for the existing 256x256 sprite; one multiply
    // per row, then only additions per pixel. scale is Q14, angle a full turn.
    void sprite( int cx, int cy, uint32_t angle, int scale, bool alpha )
    {
        if ( scale < 4096 || scale > 32768 )
            return;
        int co = int( int64_t( cs( angle ) ) * 65536 / scale ),
            si = int( int64_t( sn( angle ) ) * 65536 / scale );
        int radius = 182 * scale / 16384 + 1;
        int x0 = std::max( 0, cx - radius ), x1 = std::min( canvas.w, cx + radius );
        for ( int y = std::max( 0, cy - radius ); y < std::min( canvas.h, cy + radius ); y++ )
        {
            int u = (x0-cx) * co + (y-cy) * si + 128 * 65536,
                v = -(x0-cx) * si + (y-cy) * co + 128 * 65536;
            uint32_t *p = canvas.p + y * canvas.w + x0;
            for ( int x = x0; x < x1; x++, p++, u += co, v -= si )
            {
                int ix = u >> 16, iy = v >> 16;
                if ( unsigned( ix ) >= 256 || unsigned( iy ) >= 256 )
                    continue;
                uint32_t t = canvas.texture[iy * 256 + ix], color = canvas.encode( t );
                *p = alpha ? canvas.blendPixel( color, *p, t >> 24 ) : color;
            }
        }
    }
};
}
