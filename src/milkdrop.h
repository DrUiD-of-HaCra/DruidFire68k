#pragma once
#include "render.h"

namespace vis {
// Fixed CPU presets. Positions have eight fractional bits. The warp reads
// the previous raw image; screen-space echo and solarization stay outside it.
namespace milk {
using Color = uint32_t;

// Sample the sine waveform for the given phase.
inline int sine( int phase )
{
    static constexpr uint8_t quarter[] = { 0,   6,   13,  19,  25,  31,  37,  44,  50,  56,  62,  68,  74,
                                           80,  86,  92,  98,  103, 109, 115, 120, 126, 131, 137, 142, 147,
                                           152, 157, 162, 167, 171, 176, 180, 185, 189, 193, 197, 201, 205,
                                           208, 212, 215, 219, 222, 225, 228, 231, 233, 236, 238, 240, 242,
                                           244, 246, 247, 249, 250, 251, 252, 253, 254, 254, 255, 255, 255 };
    int i = phase & 63;
    int value = quarter[(phase&64) ? 64 - i : i];
    return (phase&128) ? -value : value;
}

// Interpolate between the supplied values.
inline Color mix( Color a, Color b, unsigned t )
{
    // Five-bit interpolation, with red and blue in parallel.
    constexpr Color rb = 0xff00ff, g = 0xff00;
    Color redBlue = (a&rb) * (32-t) + (b&rb) * t;
    Color green = (a&g) * (32-t) + (b&g) * t;
    return ((redBlue>>5)&rb) | ((green>>5)&g);
}

// Sample the current input for this workload.
inline Color sample( const Color *upper, const Color *lower, int u, unsigned fy )
{
    int x = u >> 8;
    unsigned fx = (u>>3) & 31;
    return mix( mix( upper[x], upper[x + 1], fx ), mix( lower[x], lower[x + 1], fx ), fy );
}

// Warp the previous frame into the output buffer.
inline void warp( const Color *last, Color *next, int w, int h, int frame, int level, bool rings )
{
    int scale = 246 - level / 8;
    int spin = rings ? 9 + sine( frame ) / 28 : sine( frame ) / 20;
    for ( int y = 0; y < h; ++y )
    {
        int dy = y - h / 2;
        int bend = sine( y * 256 / h + frame * 2 ) * (rings ? 2 : 5);
        int u = w / 2 * 256 - w / 2 * scale + dy * spin + bend;
        int v = h / 2 * 256 + dy * scale + w / 2 * spin;
        for ( int x = 0; x < w; ++x, u += scale, v -= spin )
        {
            int sx = std::clamp( u, 0, (w-1) * 256 - 1 );
            int ripple = sine( x * 3 + frame ) * (rings ? 1 : 3);
            int sy = std::clamp( v + ripple, 0, (h-1) * 256 - 1 );
            const Color *row = last + (sy>>8) * w;
            Color p = sample( row, row + w, sx, (sy>>3) & 31 );
            next[y * w + x] = mix( 0, p, rings ? 31 : 30 );
        }
    }
}

// Draw the segment between the two endpoints.
inline void line( Color *dst, int w, int x, int y, int endX, int endY, Color color )
{
    // Both paths fit inside the feedback plane with a one-pixel AA margin.
    bool steep = abs( endY - y ) > abs( endX - x );
    if ( steep )
    {
        std::swap( x, y );
        std::swap( endX, endY );
    }
    if ( x > endX )
    {
        std::swap( x, endX );
        std::swap( y, endY );
    }
    int step = x == endX ? 0 : (endY-y) * 256 / (endX-x);
    for ( int v = y * 256; x <= endX; ++x, v += step )
    {
        int row = v >> 8;
        int offset = steep ? x * w + row : row * w + x;
        int fraction = (v>>3) & 31;
        dst[offset] = mix( dst[offset], color, 32 - fraction );
        if ( fraction )
        {
            int other = offset + (steep ? 1 : w);
            dst[other] = mix( dst[other], color, fraction );
        }
    }
}

// Draw the audio waveform over the visualization.
inline void drawWave( Color *dst, int w, int h, const int8_t *wave, int frame, bool rings, bool blueFirst = false )
{
    int size = std::min( w, h ), cx = w / 2 + sine( frame ) * w / 4096,
        cy = h / 2 + sine( frame + 64 ) * h / 4096;
    for ( int strand = 0; strand < 2; ++strand )
    {
        int lastX = 0, lastY = 0;
        for ( int i = 0; i <= 256; ++i )
        {
            int phase = i + frame + strand * 128;
            int k = i * 2 + strand * 85;
            int pcm = (wave[(k-2) & 511]+2*wave[k & 511]+wave[(k+2) & 511]) / 4;
            int x, y;
            if ( rings )
            {
                int radius = size * (49+strand*14+pcm/5+sine( 3 * i + frame * 2 )/13) / 256;
                x = cx + radius * sine( phase + 64 ) / 256;
                y = cy + radius * sine( phase ) / 256;
            }
            else
            {
                x = cx + size * (sine( phase + 64 )+pcm/2) / 720;
                y = cy + size * (sine( 2 * i + frame * 3 + strand * 50 )+pcm/2) / 900;
            }
            int hue = frame * 2 + i + strand * 84;
            auto channel = []( int phase )
            {
                return std::clamp( 50 + sine( phase ), 0, 255 );
            };
            int red = channel( hue );
            int blue = channel( hue + 170 );
            Color color = blueFirst ? ab::rgb( blue, channel( hue + 85 ), red )
                                    : ab::rgb( red, channel( hue + 85 ), blue );
            if ( i )
                line( dst, w, lastX, lastY, x, y, color );
            lastX = x;
            lastY = y;
        }
    }
}
}
}
