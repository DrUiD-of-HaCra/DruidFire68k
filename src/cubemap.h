#pragma once
#include <stdint.h>
#include <algorithm>

namespace ab {
// Six actual textures, +X -X +Y -Y +Z -Z, sampled by dominant ray axis.
// Generated once before timing. RGB data is independent of the SDL format.
struct CubeMap {
    static constexpr int size = 128;
    static constexpr int inverseLimit = 32768;
    using Faces = uint32_t[6][size * size];
    Faces pixels;
    uint32_t inverse[inverseLimit + 1];

    // Initialize the six cube faces.
    CubeMap( )
    {
        inverse[0] = 0;
        for ( unsigned i = 1; i <= inverseLimit; i++ )
            inverse[i] = (1U<<24) / i;
        for ( int face = 0; face < 6; face++ )
            for ( int v = 0; v < size; v++ )
                for ( int u = 0; u < size; u++ )
                {
                    int a = 2 * u + 1 - size, b = 2 * v + 1 - size, x = 0, y = 0, z = 0;
                    switch ( face )
                    {
                    case 0:
                        x = size;
                        y = -b;
                        z = -a;
                        break;
                    case 1:
                        x = -size;
                        y = -b;
                        z = a;
                        break;
                    case 2:
                        x = a;
                        y = size;
                        z = b;
                        break;
                    case 3:
                        x = a;
                        y = -size;
                        z = -b;
                        break;
                    case 4:
                        x = a;
                        y = -b;
                        z = size;
                        break;
                    case 5:
                        x = -a;
                        y = -b;
                        z = -size;
                        break;
                    }
                    int r, g, blue;
                    if ( y >= 0 )
                    {
                        r = 135 - 95 * y / size;
                        g = 180 - 95 * y / size;
                        blue = 220 - 65 * y / size;
                    }
                    else
                    {
                        int q = -y;
                        r = 100 - 45 * q / size;
                        g = 130 - 55 * q / size;
                        blue = 95 - 45 * q / size;
                    }
                    // Directional tint and face-local grid expose texture orientation/seams.
                    r += x / 16;
                    blue += z / 16;
                    if ( u % 16 == 0 || v % 16 == 0 )
                    {
                        r = r * 4 / 5;
                        g = g * 4 / 5;
                        blue = blue * 4 / 5;
                    }
                    pixels[face][v * size + u] =
                        (uint32_t( r )<<16) | (uint32_t( g )<<8) | uint32_t( blue );
                }
    }

    // Exact floor(n/d) for 0 <= n <= 128*d, 1 <= d <= 32768.
    // A floor reciprocal underestimates by less than one; repair the remainder.
    static unsigned divideUV( unsigned n, unsigned d, unsigned reciprocal )
    {
        unsigned q = (n*reciprocal) >> 24;
        return q + unsigned( n - q * d >= d );
    }

    // Look up the cube face and texel for a fixed-point direction.
    uint32_t sampleFixed( int x, int y, int z ) const
    {
        return sampleFixed( x, y, z, pixels );
    }

    // Look up the cube face and texel for a fixed-point direction.
    uint32_t sampleFixed( int x, int y, int z, const Faces &colors ) const
    {
        int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, az = z < 0 ? -z : z, major, s, t;
        int face;
        if ( ax >= ay && ax >= az )
        {
            major = ax;
            face = x >= 0 ? 0 : 1;
            s = x >= 0 ? -z : z;
            t = -y;
        }
        else if ( ay >= az )
        {
            major = ay;
            face = y >= 0 ? 2 : 3;
            s = x;
            t = y >= 0 ? z : -z;
        }
        else
        {
            major = az;
            face = z >= 0 ? 4 : 5;
            s = z >= 0 ? x : -x;
            t = -y;
        }
        if ( major == 0 )
            return 0;
        if ( major > inverseLimit )
            return sample( x, y, z, colors );
        unsigned r = inverse[major];
        unsigned u = divideUV( unsigned( s + major ) << 6, major, r );
        unsigned v = divideUV( unsigned( t + major ) << 6, major, r );
        return colors[face][std::min( 127U, v ) * size + std::min( 127U, u )];
    }

    // Select a cube face and look up its texel.
    template <class T> uint32_t sample( T x, T y, T z ) const
    {
        return sample( x, y, z, pixels );
    }

    // Select a cube face and look up its texel.
    template <class T> uint32_t sample( T x, T y, T z, const Faces &colors ) const
    {
        T ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, az = z < 0 ? -z : z, major, s, t;
        int face;
        if ( ax >= ay && ax >= az )
        {
            major = ax;
            face = x >= 0 ? 0 : 1;
            s = x >= 0 ? -z : z;
            t = -y;
        }
        else if ( ay >= az )
        {
            major = ay;
            face = y >= 0 ? 2 : 3;
            s = x;
            t = y >= 0 ? z : -z;
        }
        else
        {
            major = az;
            face = z >= 0 ? 4 : 5;
            s = z >= 0 ? x : -x;
            t = -y;
        }
        if ( major == 0 )
            return 0;
        int u = std::max( 0, std::min( size - 1, int( (s+major) * size / (major*2) ) ) );
        int v = std::max( 0, std::min( size - 1, int( (t+major) * size / (major*2) ) ) );
        return colors[face][v * size + u];
    }
};

// Return the shared cube texture.
inline const CubeMap &cubeMap( )
{
    static const CubeMap texture;
    return texture;
}
}
