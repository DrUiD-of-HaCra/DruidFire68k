#pragma once
#include "../src/render-int.h"
namespace reuse {
struct Coord {
    int value, step;
};
struct Cell {
    int face, u, v;
    Coord major, s, t;
};

// Select a cube face and locate the starting texel on it.
inline Cell locate( int x, int y, int z, int dx, int dz )
{
    int ax = abs( x ), ay = abs( y ), az = abs( z );
    Cell c;
    if ( ax >= ay && ax >= az )
    {
        c.face = x >= 0 ? 0 : 1;
        c.major = { ax, x >= 0 ? dx : -dx };
        c.s = { x >= 0 ? -z : z, x >= 0 ? -dz : dz };
        c.t = { -y, 0 };
    }
    else if ( ay >= az )
    {
        c.face = y >= 0 ? 2 : 3;
        c.major = { ay, 0 };
        c.s = { x, dx };
        c.t = { y >= 0 ? z : -z, y >= 0 ? dz : -dz };
    }
    else
    {
        c.face = z >= 0 ? 4 : 5;
        c.major = { az, z >= 0 ? dz : -dz };
        c.s = { z >= 0 ? x : -x, z >= 0 ? dx : -dx };
        c.t = { -y, 0 };
    }
    const auto &map = ab::cubeMap( );
    unsigned m = c.major.value;
    c.u = std::min( 127U,
                     ab::CubeMap::divideUV( unsigned( c.s.value + int( m ) ) << 6, m, map.inverse[m] ) );
    c.v = std::min( 127U,
                     ab::CubeMap::divideUV( unsigned( c.t.value + int( m ) ) << 6, m, map.inverse[m] ) );
    return c;
}

// Certify an affine inequality for every pixel, including truncation of Q14
// rays toward zero. A coordinate's error relative to its starting value is
// strictly less than two. Conservative bounds may shorten a run, never
// skip a texel boundary. Only setup uses division; the run is a color fill.
inline void bound( int &last, Coord a, int ka, Coord b, int kb, int threshold )
{
    int margin = 2 * (abs( ka )*(a.step!=0)+abs( kb )*(b.step!=0));
    int value = ka * a.value + kb * b.value - threshold - margin;
    if ( value < 0 )
    {
        last = 0;
        return;
    }
    int slope = ka * a.step + kb * b.step;
    int floorSlope = slope / 16384 - (slope<0&&slope%16384!=0);
    if ( floorSlope < 0 )
        last = std::min( last, value / -floorSlope );
}

// Find the span that stays in the same cube texel.
inline int runLength( const Cell &c, int x, int y, int z, int dx, int dz, int remaining )
{
    int last = remaining - 1;
    Coord zero = { 0, 0 };
    bound( last, c.major, 1, zero, 0, 1 );
    // X wins ties, then Y, then Z, matching the original sampler exactly.
    Coord axes[3] = { { x, dx }, { y, 0 }, { z, dz } };
    int majorAxis = c.face / 2;
    for ( int axis = 0; axis < 3; axis++ )
        if ( axis != majorAxis )
        {
            int strict = axis < majorAxis ? 1 : 0;
            bound( last, c.major, 1, axes[axis], -1, strict );
            bound( last, c.major, 1, axes[axis], 1, strict );
        }
    bound( last, c.s, 64, c.major, 64 - c.u, 0 );
    if ( c.u < 127 )
        bound( last, c.major, c.u + 1 - 64, c.s, -64, 1 );
    bound( last, c.t, 64, c.major, 64 - c.v, 0 );
    if ( c.v < 127 )
        bound( last, c.major, c.v + 1 - 64, c.t, -64, 1 );
    return last + 1;
}

// Mode 1: last-texel cache after UV work. Mode 2: certified constant-texel runs.
template <int Mode, bool Count = false> unsigned cubemap( ab::Canvas &c, unsigned frame )
{
    const auto &map = ab::cubeMap( );
    int sy = fast::sn( frame * 5468522U ), cy = fast::cs( frame * 5468522U );
    int z = 9 * std::min( c.w, c.h ), rx = 5 * (1-c.w), dx = 10 * cy, dz = -10 * sy;
    unsigned runs = 0;
    for ( int row = 0; row < c.h; row++ )
    {
        int ry = 5 * (c.h-2*row-1), py = (ry*16200+z*2448) / 16384,
            pz = (z*16200-ry*2448) / 16384;
        int rayX = rx * cy + pz * sy, rayZ = pz * cy - rx * sy, lastAddress = -1;
        uint32_t color = 0;
        uint32_t *out = c.p + row * c.w;
        for ( int x = 0; x < c.w; )
        {
            int vx = rayX / 16384, vz = rayZ / 16384;
            Cell cell = locate( vx, py, vz, dx, dz );
            int address = (cell.face*128+cell.v) * 128 + cell.u;
            if constexpr ( Mode == 1 )
            {
                if ( address != lastAddress )
                {
                    color = c.encodeLayout<24, 16, 8>( map.pixels[cell.face][cell.v * 128 + cell.u] );
                    lastAddress = address;
                    if constexpr ( Count )
                        ++runs;
                }
                out[x++] = color;
                rayX += dx;
                rayZ += dz;
            }
            else
            {
                int count = runLength( cell, vx, py, vz, dx, dz, c.w - x );
                color = c.encodeLayout<24, 16, 8>( map.pixels[cell.face][cell.v * 128 + cell.u] );
                std::fill( out + x, out + x + count, color );
                x += count;
                rayX += dx * count;
                rayZ += dz * count;
                if constexpr ( Count )
                    ++runs;
            }
        }
    }
    return runs;
}

// Limit a run to the span that satisfies the linear constraint.
inline void linearLimit( int &last, int value, int delta, int minimum )
{
    if ( value < minimum )
    {
        last = 0;
        return;
    }
    if ( delta < 0 )
        last = std::min( last, (value-minimum) / -delta );
}
}
