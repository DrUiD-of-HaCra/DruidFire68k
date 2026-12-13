#pragma once
#include <memory>
#include <new>
#include "render-int.h"

namespace demo {
enum Effect {
    CopperBars,
    SineScroller,
    CopperWater,
    DotVectors,
    DotTrails,
    VectorballDancer,
    DotTunnel,
    Plasma,
    Rotozoomer,
    TextureTunnel,
    PrestigeTornado,
    CarpetZoom,
    BumpLogo,
    LitRotozoomer,
    ReliefTorus,
    VectorballTorus,
    EffectCount
};
constexpr int firstTest = 31, rotationFrames = 200, pointsPerTorus = 8192;
constexpr int effectCount = EffectCount;
using Pose = ab::AnimationPose;

// Object to camera, applied in Y, X, Z order. Store the Q14 matrix once
// per pose. Its transpose transforms camera-space lights back to the object.
struct TorusRotation {
    fast::Vec rows[3];

    // Cache the coefficients for a torus rotation.
    TorusRotation( unsigned yaw, unsigned pitch, unsigned roll )
    {
        int sy = fast::sn( yaw ), cy = fast::cs( yaw ), sx = fast::sn( pitch ), cx = fast::cs( pitch );
        int sz = fast::sn( roll ), cz = fast::cs( roll );
        int ss = fast::mul( sz, sx ), cs = fast::mul( cz, sx );
        rows[0] = { fast::mul( cz, cy ) - fast::mul( ss, sy ), -fast::mul( sz, cx ),
                    fast::mul( cz, sy ) + fast::mul( ss, cy ) };
        rows[1] = { fast::mul( sz, cy ) + fast::mul( cs, sy ), fast::mul( cz, cx ),
                    fast::mul( sz, sy ) - fast::mul( cs, cy ) };
        rows[2] = { -fast::mul( cx, sy ), sx, fast::mul( cx, cy ) };
    }

    // Apply the cached transform to a vector.
    fast::Vec apply( fast::Vec v ) const
    {
        auto dot = [&]( fast::Vec r )
        {
            return (r.x*v.x+r.y*v.y+r.z*v.z) >> 14;
        };
        return { dot( rows[0] ), dot( rows[1] ), dot( rows[2] ) };
    }

    // Transform the vector into object coordinates.
    fast::Vec toObject( fast::Vec v ) const
    {
        return { (rows[0].x*v.x+rows[1].x*v.y+rows[2].x*v.z) >> 14,
                 (rows[0].y*v.x+rows[1].y*v.y+rows[2].y*v.z) >> 14,
                 (rows[0].z*v.x+rows[1].z*v.y+rows[2].z*v.z) >> 14 };
    }

    // Pack a solid color for the destination.
    static TorusRotation solid( Pose p )
    {
        return { 0x10000000u + p.phase( 21000000u ), 0x20000000u - p.phase( 33000000u ),
                 0x30000000u + p.phase( 14000000u ) };
    }
};

// Select the dot workload for the requested test.
inline bool dotTest( Effect e )
{
    return e == DotVectors || e == DotTrails;
}

// Sample the periodic waveform at the given phase.
inline int wave( int phase )
{
    return fast::sine[unsigned( phase ) & 4095];
}

// Fill the span with a native pixel value.
inline void fillNative( uint32_t *dst, int count, uint32_t color )
{
    // Seed a short span, then expand it with aligned, non-overlapping bulk copies.
    int filled = std::min( count, 256 );
    std::fill_n( dst, filled, color );
    while ( filled < count )
    {
        int next = std::min( filled, count - filled );
        memcpy( dst + filled, dst, next * sizeof( *dst ) );
        filled += next;
    }
}

// Fill the canvas with the scene background color.
inline void clearScene( ab::Canvas &c, unsigned rgb )
{
    fillNative( c.p, c.w * c.h, c.encode( rgb ) );
}
class ImageEffects {
    ab::Canvas &c;
    struct Texel {
        int8_t x, y, z;
        uint8_t ink;
    };
    ab::RenderArray<Texel> texture;
    ab::RenderArray<fast::Vec> torusPoints;
    ab::RenderArray<uint32_t> colours, unlitTile;
    ab::RenderArray<uint16_t> coordinates, carpetX, carpetY;
    ab::RenderArray<int> columnTerm;
    ab::RenderArray<int16_t> periodicSine;
    ab::RenderArray<uint8_t> sameBumpRow;
    struct FeedbackSample {
        unsigned source;
        uint8_t fx, fy, feed, noiseX;
    };
    ab::RenderArray<FeedbackSample> feedbackMap;
    ab::RenderArray<uint8_t> history, nextHistory, cloud;
    int fieldW = 0, fieldH = 0;
    unsigned nextFeedbackTick = 0;
    std::unique_ptr<fast::Renderer> meshRaster;
    uint32_t palette[256] = {};
    uint8_t diffusePart[512] = {}, specularPart[512] = {};
    int zoom[128] = {};
    static constexpr int tile = 128;
    static constexpr int rings = 32, sides = 16;

    // Convert texture coordinates to a lookup index.
    static int texIndex( int u, int v )
    {
        return ((v&127)<<7) + (u&127);
    }

    // Sample the height field.
    static int height( int u, int v )
    {
        return (wave( 160 * u + wave( 32 * v ) / 16 )+wave( 96 * v + 32 * u )) / 1024;
    }

    // Calculate the surface normal.
    static Texel normal( int x, int y, int z, int ink )
    {
        double scale = 127.0 / sqrt( double( x * x + y * y + z * z ) );
        return { int8_t( x * scale ), int8_t( y * scale ), int8_t( z * scale ), uint8_t( ink ) };
    }

    // Calculate the material color for the given lighting.
    static int materialInk( int u, int v )
    {
        return std::clamp( ((u^v)&16) + ((height( u, v )+32)>>2), 0, 31 );
    }

    // Build the unlit texture lookup.
    bool prepareUnlit( bool tunnel )
    {
        int stride = tunnel ? 256 : tile;
        unlitTile = ab::renderArray<uint32_t>( stride * tile );
        if ( !unlitTile )
            return false;
        for ( int v = 0; v < tile; v++ )
            for ( int u = 0; u < tile; u++ )
            {
                int ink = materialInk( u, v );
                unlitTile[v * stride + u] = c.pack( 82 + 5 * ink, 90 + 3 * ink, 180 - 3 * ink );
            }
        return true;
    }

    // Prepare texture data for rendering.
    bool prepareTexture( bool torus )
    {
        texture = ab::renderArray<Texel>( tile * tile );
        colours = ab::renderArray<uint32_t>( 32 * 128 );
        if ( !texture || !colours )
            return false;
        for ( int ink = 0; ink < 32; ink++ )
            for ( int l = 0; l < 128; l++ )
                colours[ink * 128 + l] = c.pack( (82+5*ink) * l / 127, (90+3*ink) * l / 127,
                                                  (180-3*ink) * l / 127 );
        for ( int v = 0; v < tile; v++ )
            for ( int u = 0; u < tile; u++ )
            {
                int ink = materialInk( u, v );
                int dx = height( u - 1, v ) - height( u + 1, v ),
                    dy = height( u, v - 1 ) - height( u, v + 1 );
                Texel t = normal( dx, dy, 18, ink );
                if ( torus )
                {
                    // Convert the tangent-space normal to the torus' object coordinates.
                    int cu = wave( u * 32 + 1024 ), su = wave( u * 32 ), cv = wave( v * 32 + 1024 ),
                        sv = wave( v * 32 );
                    int radial = fast::mul( t.z, cv ) - fast::mul( t.y, sv );
                    t = normal( fast::mul( radial, cu ) - fast::mul( t.x, su ),
                                 fast::mul( t.z, sv ) + fast::mul( t.y, cv ),
                                 fast::mul( radial, su ) + fast::mul( t.x, cu ), t.ink );
                }
                texture[texIndex( u, v )] = t;
            }
        return true;
    }

    // Draw the tunnel of projected dots.
    void dotTunnel( Pose pose )
    {
        clearScene( c, 0x060817 );
        int focal = std::min( c.w, c.h );
        int travel = pose.phase( 640 ) % (12*256); // Q8 depth, 2.5 units per PAL tick
        int driftX = pose.phase( 34 ), driftY = pose.phase( 26 );
        for ( int ring = 0; ring < 48; ring++ )
        {
            int z = (32+(47-ring)*12) * 256 - travel;
            int radius = focal * 48 * 256 / z;
            int cx = c.w / 2 + fast::mul( focal / 6, wave( (z*5>>8) + driftX ) ),
                cy = c.h / 2 + fast::mul( focal / 7, wave( (z*7>>8) + driftY ) );
            int intensity = 64 + ring * 4;
            uint32_t color = c.pack( intensity / 2, intensity, 220 );
            for ( int a = 0; a < 64; a++ )
            {
                int x = cx + fast::mul( radius, wave( a * 64 + 1024 ) ),
                    y = cy + fast::mul( radius, wave( a * 64 ) );
                if ( unsigned( x ) < unsigned( c.w ) && unsigned( y ) < unsigned( c.h ) )
                    c.p[y * c.w + x] = color;
            }
        }
    }

    // Draw the animated plasma field.
    void plasma( Pose pose )
    {
        const int width = c.w, height = c.h;
        int phaseX = pose.phase( 19 ), phaseY = pose.phase( 27 );
        for ( int x = 0; x < width; x++ )
            columnTerm[x] = wave( x * 13 + phaseX );
        const auto *radial = periodicSine.get( ) + (pose.phase( 31 )&4095);
        const int center = height / 2;
        for ( int y = 0; y <= center; y++ )
        {
            const auto *r = coordinates.get( ) + y * width;
            auto *dst = c.p + y * width;
            int other = 2 * center - y, rowWave = 49152 + wave( y * 15 + phaseY );
            if ( other == y || other >= height )
            {
                for ( int x = 0; x < width; x++ )
                    dst[x] = palette[((columnTerm[x]+radial[r[x]]+rowWave)>>8) & 255];
            }
            else
            {
                auto *mirror = c.p + other * width;
                int mirrorWave = 49152 + wave( other * 15 + phaseY );
                for ( int x = 0; x < width; x++ )
                {
                    int shared = columnTerm[x] + radial[r[x]];
                    dst[x] = palette[((shared+rowWave)>>8) & 255];
                    mirror[x] = palette[((shared+mirrorWave)>>8) & 255];
                }
            }
        }
    }

    // Rotate and scale the texture into the canvas.
    template <bool Lit, typename Pixel> void rotozoom( Pose pose, Pixel *dst, int stride )
    {
        const int width = c.w, height = c.h;
        int scale = 200 + fast::mul( 160, wave( pose.phase( 16 ) ) ), angle = pose.phase( 17 );
        int du = fast::mul( scale, wave( angle + 1024 ) ), dv = fast::mul( scale, wave( angle ) );
        // The moving directional light is expressed in the rotating tile's frame.
        int16_t lightX[256], lightY[256];
        if constexpr ( Lit )
        {
            int lightAngle = -int( pose.phase( 6 ) & 4095 );
            int lx = fast::mul( 85, wave( lightAngle + 1024 ) ), ly = fast::mul( 85, wave( lightAngle ) );
            for ( int i = -128; i < 128; i++ )
            {
                lightX[uint8_t( i )] = i * lx;
                lightY[uint8_t( i )] = i * ly;
            }
        }
        for ( int y = 0; y < height; y++, dst += stride )
        {
            int u = -(width/2) * du - (y-height/2) * dv,
                v = -(width/2) * dv + (y-height/2) * du;
            for ( int x = 0; x < width; x++, u += du, v += dv )
            {
                int uv = texIndex( u >> 8, v >> 8 );
                if constexpr ( Lit )
                {
                    const auto &t = texture[uv];
                    int shade = std::clamp(
                        23 + ((lightX[uint8_t( t.x )]+lightY[uint8_t( t.y )]+t.z*85)>>7), 20,
                        127 );
                    dst[x] = colours[t.ink * 128 + shade];
                }
                else
                    dst[x] = unlitTile[uv];
            }
        }
    }

    // Draw the texture-mapped tunnel.
    void tunnel( Pose pose )
    {
        unsigned delta = ((pose.phase( 2 )&127)<<8) + (pose.tick&127);
        for ( int i = 0; i < c.w * c.h; i++ )
        {
            // The spare bit in each lane absorbs carry before independent 7-bit wrap.
            c.p[i] = unlitTile[(coordinates[i]+delta) & 0x7f7f];
        }
    }

    // A periodic height field supplies fresh detail as the feedback zooms outward.
    static int noiseCorner( unsigned x, unsigned y )
    {
        unsigned v = (x&255) * 0x9e3779b9u + (y&255) * 0x85ebca6bu + 0x9e371245u;
        v ^= v >> 16;
        v *= 0x7feb352du;
        v ^= v >> 15;
        return v >> 24;
    }

    // Interpolate one octave of cloud noise.
    static int cloudOctave( int x, int y, int cell )
    {
        x &= 255;
        y &= 255;
        int u = x & -cell, v = y & -cell;
        auto weight = [cell]( int t )
        {
            int f = t * 256 / cell;
            return f * f * (768-2*f) >> 16;
        };
        int fx = weight( x - u ), fy = weight( y - v );
        auto mix = []( int a, int b, int f )
        {
            return a + ((b-a)*f>>8);
        };
        return mix( mix( noiseCorner( u, v ), noiseCorner( u + cell, v ), fx ),
                     mix( noiseCorner( u, v + cell ), noiseCorner( u + cell, v + cell ), fx ), fy ) -
               128;
    }

    // Allocate and initialize the feedback buffers.
    bool prepareTornado( )
    {
        int longest = std::max( c.w, c.h ), limit = std::min( 320, longest );
        fieldW = std::max( 1, c.w * limit / longest );
        fieldH = std::max( 1, c.h * limit / longest );
        int stride = fieldW + 1, unit = std::min( fieldW, fieldH );
        cloud = ab::renderArray<uint8_t>( 256 * 256 );
        history = ab::renderArray<uint8_t>( stride * (fieldH+1) );
        nextHistory = ab::renderArray<uint8_t>( stride * (fieldH+1) );
        feedbackMap = ab::renderArray<FeedbackSample>( fieldW * fieldH );
        if ( !cloud || !history || !nextHistory || !feedbackMap )
            return false;
        std::fill_n( history.get( ), stride * (fieldH+1), 0 );
        std::fill_n( nextHistory.get( ), stride * (fieldH+1), 0 );
        for ( int y = 0; y < 256; y++ )
            for ( int x = 0; x < 256; x++ )
            {
                int u = x + cloudOctave( x + 31, y, 32 ) / 8, v = y + cloudOctave( x, y + 47, 32 ) / 8;
                int value = 128 + (15*cloudOctave( u, v, 64 )+8*cloudOctave( u + 17, v, 32 )+
                                    5*cloudOctave( u, v + 29, 16 )+3*cloudOctave( u, v, 8 )+
                                    2*cloudOctave( u, v, 4 )+cloudOctave( u, v, 2 )) /
                                      23;
                cloud[y * 256 + x] = std::clamp( value, 0, 255 );
            }
        // Sample a single rotating, contracting image. Adjacent pixels across
        // a scanline share the same transform, including at the former tile seams.
        for ( int y = 0; y < fieldH; y++ )
            for ( int x = 0; x < fieldW; x++ )
            {
                int dx = x - fieldW / 2, dy = y - fieldH / 2;
                int nx = x * 224 / unit, ny = y * 224 / unit;
                // A stationary multiscale flow folds each passing contour into finer
                // branches. Coordinates are normalized so the folds keep their scale.
                int foldX = 5 * cloudOctave( nx, ny, 32 ) + 3 * cloudOctave( nx + 11, ny, 8 ) +
                            2 * cloudOctave( nx, ny, 4 );
                int foldY = 5 * cloudOctave( nx + 73, ny + 97, 32 ) + 3 * cloudOctave( nx, ny + 51, 8 ) +
                            2 * cloudOctave( nx + 29, ny, 4 );
                int u =
                    std::clamp( 256 * x - 7 * dx + 5 * dy + foldX * unit / 256, 0, 256 * (fieldW-1) );
                int v =
                    std::clamp( 256 * y - 7 * dy - 5 * dx + foldY * unit / 256, 0, 256 * (fieldH-1) );
                int feed = 1 + std::max( 0, 10 - (dx*dx+dy*dy) * 160 / (unit*unit) );
                feedbackMap[y * fieldW + x] = { unsigned( (v>>8) * stride + (u>>8) ),
                                                uint8_t( (u>>4) & 15 ), uint8_t( (v>>4) & 15 ),
                                                uint8_t( feed ), uint8_t( nx ) };
                history[y * stride + x] = cloud[(ny&255) * 256 + (nx&255)];
            }
        nextFeedbackTick = 0;
        return true;
    }

    // Advance the tornado feedback image by one step.
    void feedbackStep( unsigned n )
    {
        int stride = fieldW + 1, unit = std::min( fieldW, fieldH );
        unsigned driftX = n + wave( n * 19 ) / 256, driftY = n / 2 + wave( n * 29 ) / 384;
        for ( int y = 0; y < fieldH; y++ )
        {
            auto *seed = cloud.get( ) + ((y*224/unit+driftY)&255) * 256;
            for ( int x = 0; x < fieldW; x++ )
            {
                auto m = feedbackMap[y * fieldW + x];
                const auto *p = history.get( ) + m.source;
                int a = 16 * p[0] + (p[1]-p[0]) * m.fx;
                int b = 16 * p[stride] + (p[stride + 1]-p[stride]) * m.fx;
                int smooth = (16*a+(b-a)*m.fy+128) >> 8;
                int nearest = p[(m.fy >= 8 ? stride : 0) + (m.fx>=8)];
                int old = (smooth+3*nearest+2) >> 2;
                int fresh = seed[(m.noiseX+driftX) & 255];
                nextHistory[y * stride + x] = old + (((fresh-old)*m.feed+16)>>5);
            }
        }
        history.swap( nextHistory );
    }

    // Scale the feedback image into the canvas.
    void presentFeedback( )
    {
        const unsigned step = ( unsigned( fieldW ) << 16 ) / c.w;
        for ( int y = 0; y < c.h; y++ )
        {
            auto *dst = c.p + y * c.w;
            int row = y * fieldH / c.h;
            if ( y && row == (y-1) * fieldH / c.h )
            {
                std::copy_n( dst - c.w, c.w, dst );
                continue;
            }
            const auto *src = history.get( ) + row * (fieldW+1);
            unsigned u = step / 2;
            for ( int x = 0; x < c.w; x++, u += step )
                dst[x] = palette[src[u >> 16]];
        }
    }

    // Draw the animated feedback tornado.
    void tornado( unsigned tick )
    {
        feedbackStep( tick );
        presentFeedback( );
    }

    // Evaluate the carpet pattern at the given coordinate.
    static void carpetDigits( uint16_t *mask, int length, int left, int side, unsigned bit )
    {
        if ( side < 3 * 256 || left >= length * 256 || left + side <= 0 )
            return;
        int child = side / 3;
        int begin = std::clamp( (left+child+128) >> 8, 0, length );
        int end = std::clamp( (left+2*child+128) >> 8, 0, length );
        for ( int i = begin; i < end; i++ )
            mask[i] |= bit;
        if ( child >= 3 * 256 )
            for ( int k = 0; k < 3; k++ )
                carpetDigits( mask, length, left + k * child, child, bit << 1 );
    }

    // Draw the zooming carpet pattern.
    void carpet( Pose pose )
    {
        int i = pose.tick % 128, base = std::max( c.w, c.h );
        int next = i == 127 ? 3 * 256 : zoom[i + 1];
        int side = base * zoom[i] + int( ( unsigned( base * ( next - zoom[i] ) ) * pose.fraction ) >> 16 );
        std::fill_n( carpetX.get( ), c.w, 0 );
        std::fill_n( carpetY.get( ), c.h, 0 );
        carpetDigits( carpetX.get( ), c.w, (c.w*256-side) / 2, side, 1 );
        carpetDigits( carpetY.get( ), c.h, (c.h-base) * 128, side, 1 );
        // A hole occurs wherever both axes are in the middle third at one level.
        // The maximum Canvas width (4096) at 3x zoom spans eight subdivisions.
        const uint32_t *rows[256] = {};
        uint32_t hole = c.encode( 0x27365b ), solid = c.encode( 0xffbf60 );
        for ( int y = 0; y < c.h; y++ )
        {
            unsigned mask = carpetY[y];
            uint32_t *dst = c.p + y * c.w;
            if ( rows[mask] )
                memcpy( dst, rows[mask], c.w * sizeof( *dst ) );
            else
            {
                for ( int x = 0; x < c.w; x++ )
                    dst[x] = (carpetX[x]&mask) ? hole : solid;
                rows[mask] = dst;
            }
        }
    }

    // Shade the bump-mapped logo.
    void bump( Pose pose )
    {
        int lx = c.w / 2 + fast::mul( c.w / 3, wave( pose.phase( 19 ) ) ),
            ly = c.h / 2 + fast::mul( c.h / 3, wave( pose.phase( 31 ) ) );
        int step = std::max( 1, std::min( c.w, c.h ) / 112 );
        // Illumination is zero past radius 90, even with +/-26 relief offsets.
        int reach = 117 * step, x0 = std::max( 0, lx - reach ), x1 = std::min( c.w, lx + reach + 1 );
        for ( int x = x0; x < x1; x++ )
            columnTerm[x] = (x-lx) / step;
        int prevY = 0;
        for ( int y = 0; y < c.h; y++ )
        {
            int by = (y-ly) / step;
            uint32_t *dst = c.p + y * c.w;
            if ( abs( by ) > 116 )
                std::fill_n( dst, c.w, palette[0] );
            else if ( sameBumpRow[y] && by == prevY )
                memcpy( dst, dst - c.w, c.w * sizeof( *dst ) );
            else
            {
                std::fill_n( dst, x0, palette[0] );
                std::fill( dst + x1, dst + c.w, palette[0] );
                for ( int x = x0; x < x1; x++ )
                {
                    int grads = coordinates[y * c.w + x];
                    int dx = columnTerm[x] + (grads>>8) - 128, dy = by + (grads&255) - 128;
                    dst[x] = palette[std::max( 0, 255 - ((dx*dx+dy*dy)>>5) )];
                }
            }
            prevY = by;
        }
    }

    // Draw the relief-mapped torus.
    void torus( Pose pose )
    {
        clearScene( c, 0x090d20 );
        for ( int i = 0; i < c.w * c.h; i++ )
            c.depth[i].i = 0;
        auto &raster = *meshRaster;
        auto rotation = TorusRotation::solid( pose );
        int lightAngle = pose.phase( 27 );
        fast::Vec light = rotation.toObject(
            { fast::mul( 90, wave( lightAngle ) ), fast::mul( 90, wave( lightAngle + 1024 ) ), -90 } );
        fast::Vec halfway = rotation.toObject(
            { fast::mul( 49, wave( lightAngle ) ), fast::mul( 49, wave( lightAngle + 1024 ) ), -117 } );
        int lastU = 0, lastV = 0;
        auto coordinate = []( int n, int z, int &last )
        {
            // The previous quotient is exact while last*z <= n < (last+1)*z.
            // Keep the cached coordinate inside this tile and the product in range.
            if ( n < 0 || z > 0x7fffffff / (tile+1) )
                return n / z;
            if ( unsigned( n ) - unsigned( last ) * unsigned( z ) < unsigned( z ) )
                return last;
            int q = n / z;
            if ( q <= tile )
                last = q;
            return q;
        };
        auto shade = [&]( int uz, int vz, int z )
        {
            Texel t = texture[texIndex( coordinate( uz, z, lastU ), coordinate( vz, z, lastV ) )];
            int diffuse = (t.x*light.x+t.y*light.y+t.z*light.z) >> 7;
            int spec = (t.x*halfway.x+t.y*halfway.y+t.z*halfway.z) >> 7;
            int level = 19 + diffusePart[256 + diffuse] + specularPart[256 + spec];
            return colours[t.ink * 128 + std::min( 127, level )];
        };
        fast::Vertex grid[rings + 1][sides + 1];
        int focal = std::min( c.w, c.h ) * 144 / 10;
        for ( int i = 0; i <= rings; i++ )
            for ( int j = 0; j <= sides; j++ )
            {
                auto &vert = grid[i][j];
                if ( i == rings || j == sides )
                    vert = grid[i % rings][j % sides];
                else
                {
                    auto p = rotation.apply( torusPoints[i * sides + j] );
                    int z = p.z + 52000;
                    // Radius < 20000, focal <= 31104 for all Canvas sizes.
                    vert = { c.w * 8 + p.x * focal / z,
                             c.h * 8 - p.y * focal / z,
                             fast::reciprocalDepth( z ),
                             0,
                             0,
                             255 * 65536,
                             z };
                }
                vert.u = i * (tile/rings) * vert.z;
                vert.v = j * (tile/sides) * vert.z;
            }
        for ( int i = 0; i < rings; i++ )
            for ( int j = 0; j < sides; j++ )
            {
                auto &a = grid[i][j], &b = grid[i + 1][j], &d = grid[i][j + 1], &e = grid[i + 1][j + 1];
                raster.triangle<-1, -1, -1, false, 1, 3, true>( a, b, e, shade );
                raster.triangle<-1, -1, -1, false, 1, 3, true>( a, e, d, shade );
            }
    }

  public:

    // Draw the rotozoomer into native pixel rows with the surface stride.
    template <typename Pixel> void drawPackedRoto( Pose pose, Pixel *pixels, int stride )
    {
        rotozoom<false>( pose, pixels, stride );
    }

    // Bind the effect renderer to its canvas.
    explicit ImageEffects( ab::Canvas &canvas ) : c( canvas )
    {
    }

    // Prepare the resources required by the selected workload.
    bool prepare( Effect e )
    {
        if ( e == Rotozoomer || e == TextureTunnel )
            if ( !prepareUnlit( e == TextureTunnel ) )
                return false;
        if ( e == LitRotozoomer || e == ReliefTorus )
            if ( !prepareTexture( e == ReliefTorus ) )
                return false;
        if ( e == Plasma || e == BumpLogo )
        {
            columnTerm = ab::renderArray<int>( c.w );
            if ( !columnTerm )
                return false;
        }
        if ( e == Plasma )
        {
            periodicSine = ab::renderArray<int16_t>( 8192 );
            if ( !periodicSine )
                return false;
            std::copy_n( fast::sine, 4096, periodicSine.get( ) );
            std::copy_n( fast::sine, 4096, periodicSine.get( ) + 4096 );
        }
        if ( e == Plasma || e == BumpLogo || e == TextureTunnel )
        {
            coordinates = ab::renderArray<uint16_t>( c.w * (e == Plasma ? c.h / 2 + 1 : c.h) );
            if ( !coordinates )
                return false;
        }
        if ( e == CarpetZoom )
        {
            carpetX = ab::renderArray<uint16_t>( c.w );
            carpetY = ab::renderArray<uint16_t>( c.h );
            if ( !carpetX || !carpetY )
                return false;
            for ( int i = 0; i < 128; i++ )
                zoom[i] = int( 256 * pow( 3.0, i / 128.0 ) + 0.5 );
        }
        if ( e == ReliefTorus )
        {
            meshRaster.reset( new ( std::nothrow ) fast::Renderer( c ) );
            torusPoints = ab::renderArray<fast::Vec>( rings * sides );
            if ( !meshRaster || !torusPoints )
                return false;
            for ( int i = 0; i < rings; i++ )
                for ( int j = 0; j < sides; j++ )
                {
                    int u = i * 4096 / rings, v = j * 4096 / sides,
                        radius = 14000 + fast::mul( 5700, wave( v + 1024 ) );
                    torusPoints[i * sides + j] = { fast::mul( radius, wave( u + 1024 ) ),
                                                   fast::mul( 5700, wave( v ) ),
                                                   fast::mul( radius, wave( u ) ) };
                }
            for ( int i = 0; i < 512; i++ )
            {
                diffusePart[i] = std::max( 0, i - 256 ) * 2 / 3;
                int s = std::clamp( i - 256, 0, 127 );
                for ( int power = 0; power < 3; power++ )
                    s = s * s / 127;
                specularPart[i] = s / 2;
            }
        }
        for ( int i = 0; i < 256; i++ )
        {
            if ( e == PrestigeTornado )
            {
                static constexpr unsigned sepia[] = { 0x695151, 0xa28b8b, 0x887070,
                                                      0x503839, 0x351e19, 0x887070 };
                palette[i] = c.encode(
                    sepia[(i>=88) + (i>=107) + (i>=125) + (i>=143) + (i>=163)] );
            }
            if ( e == BumpLogo )
                palette[i] = c.pack( 28 + i * 8 / 9, 35 + i * 4 / 5, 52 + i * 3 / 4 );
            if ( e == Plasma )
                palette[i] = c.pack( 128 + wave( i * 16 ) / 130, 128 + wave( i * 16 + 1365 ) / 130,
                                      128 + wave( i * 16 + 2730 ) / 130 );
        }
        if ( e == PrestigeTornado && !prepareTornado( ) )
            return false;
        if ( e == BumpLogo )
        {
            sameBumpRow = ab::renderArray<uint8_t>( c.h );
            if ( !sameBumpRow )
                return false;
            c.clear( 0 );
            int scale = std::max( 1, std::min( c.w / 78, c.h / 18 ) );
            c.text( (c.w-72*scale) / 2, (c.h-12*scale) / 2, "DRUIDFIRE", 0xffffff, scale );
            int step = std::max( 1, scale / 2 );
            for ( int y = 0; y < c.h; y++ )
                for ( int x = 0; x < c.w; x++ )
                {
                    auto h = [&]( int dx, int dy )
                    {
                        return c.p[std::clamp( y + dy, 0, c.h - 1 ) * c.w +
                                   std::clamp( x + dx, 0, c.w - 1 )]
                                   ? 26
                                   : 0;
                    };
                    coordinates[y * c.w + x] = ((128+h( step, 0 )-h( -step, 0 ))<<8) +
                                               (128+h( 0, step )-h( 0, -step ));
                }
            sameBumpRow[0] = 0;
            for ( int y = 1; y < c.h; y++ )
                sameBumpRow[y] = !memcmp( coordinates.get( ) + y * c.w, coordinates.get( ) + (y-1) * c.w,
                                           c.w * sizeof( uint16_t ) );
        }
        if ( e == TextureTunnel || e == Plasma )
        {
            int rows = e == Plasma ? c.h / 2 + 1 : c.h;
            for ( int y = 0; y < rows; y++ )
                for ( int x = 0; x < c.w; x++ )
                {
                    int dx = x - c.w / 2, dy = y - c.h / 2;
                    double radius = sqrt( double( dx * dx + dy * dy ) );
                    if ( e == Plasma )
                        coordinates[y * c.w + x] = unsigned( radius * 18 ) & 4095;
                    else
                    {
                        int angle =
                            radius > 0
                                ? int( 128 * atan2( double( dy ), double( dx ) ) / 6.283185307179586 )
                                : 0;
                        int dist = radius > 0 ? int( std::min( c.w, c.h ) * 20 / radius ) : 0;
                        coordinates[y * c.w + x] = ((dist&127)<<8) + (angle&127);
                    }
                }
        }
        return true;
    }

    // Only completed simulation steps change the history. Every presentation
    // expands the scalar field to the full native-format output surface.
    void tornadoAt( unsigned tick )
    {
        while ( nextFeedbackTick <= tick )
            feedbackStep( nextFeedbackTick++ );
        presentFeedback( );
    }

    // Draw the selected workload into the target canvas.
    void draw( Effect e, Pose n )
    {
        switch ( e )
        {
        case DotTunnel:
            dotTunnel( n );
            break;
        case Plasma:
            plasma( n );
            break;
        case Rotozoomer:
            rotozoom<false>( n, c.p, c.w );
            break;
        case TextureTunnel:
            tunnel( n );
            break;
        case PrestigeTornado:
            tornado( n.tick );
            break;
        case CarpetZoom:
            carpet( n );
            break;
        case BumpLogo:
            bump( n );
            break;
        case LitRotozoomer:
            rotozoom<true>( n, c.p, c.w );
            break;
        case ReliefTorus:
            torus( n );
            break;
        default:
            break;
        }
    }
};
}
