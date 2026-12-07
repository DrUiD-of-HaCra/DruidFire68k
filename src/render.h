#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <algorithm>
#include <memory>
#include <new>
#include <type_traits>
#ifdef __amigaos3__
#include <exec/memory.h>
#include <proto/exec.h>
#endif
#include "font.h"
#include "cubemap.h"

namespace ab {

// Large video planes must return to Exec even while tiny CSV records live.
inline void *allocateRenderMemory( size_t bytes )
{
#ifdef __amigaos3__
    return AllocVec( bytes, MEMF_PUBLIC );
#else
    return malloc( bytes );
#endif
}

// Release storage allocated by the renderer.
inline void freeRenderMemory( void *plane )
{
#ifdef __amigaos3__
    if ( plane )
        FreeVec( plane );
#else
    free( plane );
#endif
}
struct RenderMemoryDeleter {

    // Release the array through the renderer memory allocator.
    template <class T> void operator( )( T *data ) const
    {
        static_assert( std::is_trivially_destructible<T>::value );
        freeRenderMemory( data );
    }
};
template <class T> using RenderArray = std::unique_ptr<T[], RenderMemoryDeleter>;

// Allocate a typed array for renderer data.
template <class T> RenderArray<T> renderArray( size_t count )
{
    if ( count > SIZE_MAX / sizeof( T ) )
        return {};
    void *data = allocateRenderMemory( count * sizeof( T ) );
    return RenderArray<T>( data ? ::new ( data ) T[count] : nullptr );
}

// The installed libnix's floorf/ceilf wrappers recurse into themselves.
// Small finite projected coordinates need only these explicit integer bounds.
inline int lower_bound( float v )
{
    int n = int( v );
    return n > v ? n - 1 : n;
}

// Round a projected coordinate up to the next integer boundary.
inline int upper_bound( float v )
{
    int n = int( v );
    return n < v ? n + 1 : n;
}

// Combine three color components into an RGB value.
inline uint32_t rgb( int r, int g, int b )
{
    return (uint32_t( r )<<16) | (uint32_t( g )<<8) | uint32_t( b );
}

// Blend the source and destination colors.
inline uint32_t blend( uint32_t src, uint32_t dst, unsigned a )
{
    unsigned ia = 255 - a;
    return rgb( (((src>>16)&255)*a+((dst>>16)&255)*ia+127) / 255,
                 (((src>>8)&255)*a+((dst>>8)&255)*ia+127) / 255,
                 ((src&255)*a+(dst&255)*ia+127) / 255 );
}
struct V3 {
    float x, y, z;

    // Add the corresponding vector components.
    V3 operator+ ( V3 o ) const
    {
        return { x + o.x, y + o.y, z + o.z };
    }

    // Scale the vector components.
    V3 operator* ( float f ) const
    {
        return { x * f, y * f, z * f };
    }
};

// Calculate the surface normal.
inline V3 normal( V3 n )
{
    float q = sqrtf( n.x * n.x + n.y * n.y + n.z * n.z );
    return q > 0 ? n * (1/q) : V3{ 0, 0, 1 };
}

// Calculate the dot product of two vectors.
inline float dot( V3 a, V3 b )
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
struct Vertex {
    float x, y, z, u, v, r, g, b;
};
// One Z allocation shared by exclusive backends. Access the active member
// explicitly, avoiding float*/int32_t* aliasing when switching renderers.
union DepthPixel {
    float f;
    int32_t i;
};
static_assert( sizeof( DepthPixel ) == 4, "32-bit depth storage required" );
struct Canvas {
    int w = 0, h = 0;
    uint32_t *p = 0;
    DepthPixel *depth = 0;
    RenderArray<uint32_t> texture;
    std::unique_ptr<CubeMap, RenderMemoryDeleter> sky;
    uint32_t rmask = 0xff0000, gmask = 0xff00, bmask = 0xff;
    unsigned rshift = 16, gshift = 8, bshift = 0, rloss = 0, gloss = 0, bloss = 0;
    int outputBytes = 4;
    uint32_t *nativeTexture = nullptr;
    uint32_t *lightMaterial = nullptr;
    uint8_t expanded[3][256] = {};
    bool textureReady = false;

    // Initialize the source texture used by the renderer.
    bool prepareTextureSource( )
    {
        if ( texture )
            return true;
        texture = renderArray<uint32_t>( 256 * 256 );
        if ( !texture )
            return false;
        for ( int y = 0; y < 256; y++ )
            for ( int x = 0; x < 256; x++ )
                texture[y * 256 + x] = ((x/64+y/64)&1) ? 0xDCED343B : 0x60F5F1E8;
        return true;
    }

    // Prepare the native pixel and its lighting components once per format.
    // A separate color plane supplies ready-to-write opaque and sprite colors.
    bool prepareTexture( )
    {
        if ( textureReady )
            return true;
        if ( !prepareTextureSource( ) )
            return false;
        if ( !nativeTexture )
            nativeTexture = (uint32_t *)allocateRenderMemory( 2 * 256 * 256 * sizeof( uint32_t ) );
        if ( !nativeTexture )
            return false;
        lightMaterial = nativeTexture + 256 * 256;
        for ( unsigned i = 0; i < 256 * 256; i++ )
        {
            nativeTexture[i] = encode( texture[i] );
            lightMaterial[i] = (texture[i]&0xff000000) | decode( nativeTexture[i] );
        }
        textureReady = true;
        return true;
    }

    // Prepare the cube map for rendering.
    bool prepareCube( )
    {
        if ( sky )
            return true;
        void *memory = allocateRenderMemory( sizeof( CubeMap ) );
        if ( !memory )
            return false;
        sky.reset( ::new ( memory ) CubeMap );
        if ( rmask != 0xff0000 || gmask != 0xff00 || bmask != 0xff )
            for ( auto &face : sky->pixels )
                for ( auto &pixel : face )
                    pixel = encode( pixel );
        return true;
    }

    // RGB arguments and texture assets retain their logical 0xRRGGBB/ARGB form.
    // Framebuffer storage uses these masks, selected before rendering a frame.
    // Changing the layout invalidates the old pixels; callers must redraw them.
    void setFormat( uint32_t r = 0xff0000, uint32_t g = 0xff00, uint32_t b = 0xff, int bytes = 4 )
    {
        unsigned rs = 0, gs = 0, bs = 0;
        if ( !r || !g || !b || (r&g) || (r&b) || (g&b) )
        {
            r = 0xff0000;
            g = 0xff00;
            b = 0xff;
        }
        while ( !(r&(1U<<rs)) )
            ++rs;
        while ( !(g&(1U<<gs)) )
            ++gs;
        while ( !(b&(1U<<bs)) )
            ++bs;
        if ( bytes == 4 && ((r>>rs)!=255||(g>>gs)!=255||(b>>bs)!=255) )
        {
            r = 0xff0000;
            g = 0xff00;
            b = 0xff;
            rs = 16;
            gs = 8;
            bs = 0;
        }
        if ( rmask != r || gmask != g || bmask != b )
        {
            textureReady = false;
            sky.reset( );
        }
        outputBytes = bytes;
        auto loss = []( unsigned field )
        {
            unsigned bits = 0;
            while ( field )
            {
                ++bits;
                field >>= 1;
            }
            return 8 - bits;
        };
        rloss = loss( r >> rs );
        gloss = loss( g >> gs );
        bloss = loss( b >> bs );
        if ( bytes < 4 )
        {
            unsigned maxima[] = { r >> rs, g >> gs, b >> bs };
            for ( unsigned k = 0; k < 3; k++ )
                for ( unsigned v = 0; v <= maxima[k]; v++ )
                    expanded[k][v] = uint8_t( v * 255 / maxima[k] );
        }
        rmask = r;
        gmask = g;
        bmask = b;
        rshift = rs;
        gshift = gs;
        bshift = bs;
    }

    // Pack color components into a native pixel.
    uint32_t pack( unsigned r, unsigned g, unsigned b ) const
    {
        return ((r>>rloss)<<rshift) | ((g>>gloss)<<gshift) | ((b>>bloss)<<bshift);
    }

    // Convert an RGB value into the canvas format.
    uint32_t encode( uint32_t c ) const
    {
        return pack( (c>>16) & 255, (c>>8) & 255, c & 255 );
    }

    // Extract RGB from a native canvas pixel.
    uint32_t decode( uint32_t c ) const
    {
        if ( outputBytes == 4 )
            return rgb( (c>>rshift) & 255, (c>>gshift) & 255, (c>>bshift) & 255 );
        return rgb( expanded[0][(c&rmask) >> rshift], expanded[1][(c&gmask) >> gshift],
                     expanded[2][(c&bmask) >> bshift] );
    }

    // Blend the source color into a canvas pixel.
    uint32_t blendPixel( uint32_t src, uint32_t dst, unsigned a ) const
    {
        if ( outputBytes < 4 )
            return encode( blend( decode( src ), decode( dst ), a ) );
        unsigned ia = 255 - a;
        return pack( (((src>>rshift)&255)*a+((dst>>rshift)&255)*ia+127) / 255,
                      (((src>>gshift)&255)*a+((dst>>gshift)&255)*ia+127) / 255,
                      (((src>>bshift)&255)*a+((dst>>bshift)&255)*ia+127) / 255 );
    }

    // Select common byte layouts once per primitive, not once per pixel.
    // Constant shifts also avoid loading three shift counts in the 68k hot loop.
    template <int R, int G, int B> uint32_t packLayout( unsigned r, unsigned g, unsigned b ) const
    {
        if constexpr ( R < 0 )
            return pack( r, g, b );
        else
            return (r<<R) | (g<<G) | (b<<B);
    }

    // Convert RGB to the compile-time channel layout.
    template <int R, int G, int B> uint32_t encodeLayout( uint32_t c ) const
    {
        return packLayout<R, G, B>( (c>>16) & 255, (c>>8) & 255, c & 255 );
    }

    // Blend colors in the compile-time channel layout.
    template <int R, int G, int B> uint32_t blendLayout( uint32_t src, uint32_t dst, unsigned a ) const
    {
        if constexpr ( R < 0 )
            return blendPixel( src, dst, a );
        else
        {
            unsigned ia = 255 - a;
            return packLayout<R, G, B>(
                (((src>>R)&255)*a+((dst>>R)&255)*ia+127) / 255,
                (((src>>G)&255)*a+((dst>>G)&255)*ia+127) / 255,
                (((src>>B)&255)*a+((dst>>B)&255)*ia+127) / 255 );
        }
    }

    // Release the canvas buffers.
    ~Canvas( )
    {
        release( );
    }

    // Release the canvas pixel buffer.
    void releasePixels( )
    {
        freeRenderMemory( p );
        freeRenderMemory( depth );
        p = nullptr;
        depth = nullptr;
        w = h = 0;
    }

    // Release the resources held by the drawing target.
    void release( )
    {
        releasePixels( );
        freeRenderMemory( nativeTexture );
        nativeTexture = lightMaterial = nullptr;
        texture.reset( );
        sky.reset( );
        textureReady = false;
    }

    // Resize the drawing buffers.
    bool resize( int width, int height, bool needDepth = true )
    {
        releasePixels( );
        if ( width < 1 || height < 1 || width > 4096 || height > 2160 )
            return false;
        w = width;
        h = height;
        p = (uint32_t *)allocateRenderMemory( w * h * sizeof( *p ) );
        if ( p && needDepth )
            depth = (DepthPixel *)allocateRenderMemory( w * h * sizeof( *depth ) );
        if ( !p || (needDepth&&!depth) )
        {
            release( );
            return false;
        }
        return true;
    }

    // Fill the drawing target with the background value.
    void clear( uint32_t c )
    {
        std::fill( p, p + w * h, encode( c ) );
    }

    // Reset the depth buffer.
    void clearZ( )
    {
        for ( int i = 0; i < w * h; i++ )
            depth[i].f = 0.0f;
    }

    // Fill the specified rectangle.
    void rect( int x, int y, int width, int height, uint32_t c )
    {
        int x0 = std::max( 0, x ), y0 = std::max( 0, y ), x1 = std::min( w, x + width ),
            y1 = std::min( h, y + height );
        if ( x0 >= x1 || y0 >= y1 )
            return;
        c = encode( c );
        for ( int j = y0; j < y1; j++ )
            std::fill( p + j * w + x0, p + j * w + x1, c );
    }

    // Draw the supplied text at the given position.
    void text( int x, int y, const char *s, uint32_t c, int scale = 1 )
    {
        for ( ; *s; s++, x += 8 * scale )
        {
            unsigned ch = (unsigned char)*s;
            if ( ch < 32 || ch > 126 )
                continue;
            for ( int j = 0; j < 12; j++ )
                for ( int i = 0; i < 8; i++ )
                    if ( font[ch - 32][j] & (128>>i) )
                        rect( x + i * scale, y + j * scale, scale, scale, c );
        }
    }

    // Fill the canvas with a color gradient.
    void gradient( )
    {
        for ( int y = 0; y < h; y++ )
            std::fill( p + y * w, p + (y+1) * w,
                        pack( 15 + 35 * y / h, 27 + 40 * y / h, 48 + 70 * y / h ) );
    }

    // View rays use the same focal length (.9 * min dimension) as the meshes.
    // Background writes color only; alpha meshes blend over it, Z stays far.
    void cubemap( float time )
    {
        if ( !prepareCube( ) )
            return;
        const CubeMap &map = *sky;
        const auto &colors = map.pixels;
        float sy = sinf( time * .2f ), cy = cosf( time * .2f ), sp = sinf( .15f ), cp = cosf( .15f );
        float z = 9.f * std::min( w, h );
        for ( int y = 0; y < h; y++ )
            for ( int x = 0; x < w; x++ )
            {
                float rx = 5.f * (2*x+1-w), ry = 5.f * (h-2*y-1);
                float py = ry * cp + z * sp, pz = z * cp - ry * sp;
                p[y * w + x] = map.sample( rx * cy + pz * sy, py, pz * cy - rx * sy, colors );
            }
    }

    // Render the cube map with fixed-point coordinates.
    void cubemapFixed( int sy, int cy )
    {
        if ( rshift == 24 && gshift == 16 && bshift == 8 )
            return cubemapFixedLayout<24, 16, 8>( sy, cy );
        if ( rshift == 16 && gshift == 8 && bshift == 0 )
            return cubemapFixedLayout<16, 8, 0>( sy, cy );
        if ( rshift == 0 && gshift == 8 && bshift == 16 )
            return cubemapFixedLayout<0, 8, 16>( sy, cy );
        if ( rshift == 8 && gshift == 16 && bshift == 24 )
            return cubemapFixedLayout<8, 16, 24>( sy, cy );
        return cubemapFixedLayout<-1, -1, -1>( sy, cy );
    }

    // Render fixed-point cube samples in the target pixel layout.
    template <int R, int G, int B> void cubemapFixedLayout( int sy, int cy )
    {
        if ( !prepareCube( ) )
            return;
        const CubeMap &map = *sky;
        const auto &colors = map.pixels;
        const int sp = 2448, cp = 16200; // .15 rad, Q14
        int z = 9 * std::min( w, h );
        int rx = 5 * (1-w), stepX = 10 * cy, stepZ = -10 * sy;
        for ( int y = 0; y < h; y++ )
        {
            int ry = 5 * (h-2*y-1), py = (ry*cp+z*sp) / 16384,
                pz = (z*cp-ry*sp) / 16384;
            int rayX = rx * cy + pz * sy, rayZ = pz * cy - rx * sy;
            uint32_t *out = p + y * w;
            for ( int x = 0; x < w; x++ )
            {
                out[x] = map.sampleFixed( rayX / 16384, py, rayZ / 16384, colors );
                rayX += stepX;
                rayZ += stepZ;
            }
        }
    }

    // Logical RGB checksum stays comparable across different storage layouts.
    unsigned checksum( ) const
    {
        unsigned s = 2166136261U;
        for ( int i = 0; i < w * h; i++ )
            s = (s^decode( p[i] )) * 16777619U;
        return s;
    }

    // Draw a transformed sprite onto the canvas.
    void sprite( int cx, int cy, float angle, float scale, bool alpha )
    {
        if ( rshift == 16 && gshift == 8 && bshift == 0 )
            return spriteLayout<16, 8, 0>( cx, cy, angle, scale, alpha );
        if ( rshift == 24 && gshift == 16 && bshift == 8 )
            return spriteLayout<24, 16, 8>( cx, cy, angle, scale, alpha );
        if ( rshift == 0 && gshift == 8 && bshift == 16 )
            return spriteLayout<0, 8, 16>( cx, cy, angle, scale, alpha );
        if ( rshift == 8 && gshift == 16 && bshift == 24 )
            return spriteLayout<8, 16, 24>( cx, cy, angle, scale, alpha );
        return spriteLayout<-1, -1, -1>( cx, cy, angle, scale, alpha );
    }

    // Draw the sprite in the target pixel layout.
    template <int R, int G, int B>
    void spriteLayout( int cx, int cy, float angle, float scale, bool alpha )
    {
        if ( !prepareTexture( ) )
            return;
        float co = cosf( angle ) / scale, si = sinf( angle ) / scale;
        int radius = int( 182 * scale ) + 1;
        for ( int y = std::max( 0, cy - radius ); y < std::min( h, cy + radius ); y++ )
            for ( int x = std::max( 0, cx - radius ); x < std::min( w, cx + radius ); x++ )
            {
                int u = int( (x-cx) * co + (y-cy) * si + 128 ),
                    v = int( -(x-cx) * si + (y-cy) * co + 128 );
                if ( (unsigned)u < 256 && (unsigned)v < 256 )
                {
                    int pos = v * 256 + u;
                    uint32_t pixel = nativeTexture[pos];
                    p[y * w + x] =
                        alpha ? blendLayout<R, G, B>( pixel, p[y * w + x], texture[pos] >> 24 ) : pixel;
                }
            }
    }

    // Rasterize the triangle into the canvas.
    void triangle( Vertex a, Vertex b, Vertex c, bool ztest, bool tex, bool alpha, bool gouraud )
    {
        if ( rshift == 16 && gshift == 8 && bshift == 0 )
            return triangleLayout<16, 8, 0>( a, b, c, ztest, tex, alpha, gouraud );
        if ( rshift == 24 && gshift == 16 && bshift == 8 )
            return triangleLayout<24, 16, 8>( a, b, c, ztest, tex, alpha, gouraud );
        if ( rshift == 0 && gshift == 8 && bshift == 16 )
            return triangleLayout<0, 8, 16>( a, b, c, ztest, tex, alpha, gouraud );
        if ( rshift == 8 && gshift == 16 && bshift == 24 )
            return triangleLayout<8, 16, 24>( a, b, c, ztest, tex, alpha, gouraud );
        return triangleLayout<-1, -1, -1>( a, b, c, ztest, tex, alpha, gouraud );
    }

    // Rasterize a triangle in the target pixel layout.
    template <int R, int G, int B>
    void triangleLayout( Vertex a, Vertex b, Vertex c, bool ztest, bool tex, bool alpha, bool gouraud )
    {
        if ( tex && !prepareTexture( ) )
            return;
        float area = (b.x-a.x) * (c.y-a.y) - (b.y-a.y) * (c.x-a.x);
        if ( fabsf( area ) < 0.001f )
            return;
        if ( area < 0 )
        {
            std::swap( b, c );
            area = -area;
        }
        int x0 = std::max( 0, lower_bound( std::min( a.x, std::min( b.x, c.x ) ) ) ),
            x1 = std::min( w - 1, upper_bound( std::max( a.x, std::max( b.x, c.x ) ) ) );
        int y0 = std::max( 0, lower_bound( std::min( a.y, std::min( b.y, c.y ) ) ) ),
            y1 = std::min( h - 1, upper_bound( std::max( a.y, std::max( b.y, c.y ) ) ) );
        float inv = 1 / area, za = 1 / a.z, zb = 1 / b.z, zc = 1 / c.z;
        // Top-left convention: shared edges belong to exactly one triangle.
        auto top = []( Vertex q, Vertex r )
        {
            return r.y < q.y || (r.y==q.y&&r.x>q.x);
        };
        bool t0 = top( b, c ), t1 = top( c, a ), t2 = top( a, b );
        for ( int y = y0; y <= y1; y++ )
            for ( int x = x0; x <= x1; x++ )
            {
                float px = x + .5f, py = y + .5f;
                float e0 = (c.x-b.x) * (py-b.y) - (c.y-b.y) * (px-b.x);
                float e1 = (a.x-c.x) * (py-c.y) - (a.y-c.y) * (px-c.x);
                float e2 = (b.x-a.x) * (py-a.y) - (b.y-a.y) * (px-a.x);
                if ( e0 < 0 || e1 < 0 || e2 < 0 || (e0==0&&!t0) || (e1==0&&!t1) ||
                     (e2==0&&!t2) )
                    continue;
                float u = e0 * inv, v = e1 * inv, q = e2 * inv, z = u * za + v * zb + q * zc;
                int pos = y * w + x;
                if ( ztest && z <= depth[pos].f )
                    continue;
                uint32_t color;
                unsigned opacity = 255;
                float r = gouraud ? u * a.r + v * b.r + q * c.r : a.r,
                      g = gouraud ? u * a.g + v * b.g + q * c.g : a.g,
                      bl = gouraud ? u * a.b + v * b.b + q * c.b : a.b;
                if ( tex )
                {
                    int tx = int( (u*a.u*za+v*b.u*zb+q*c.u*zc) / z * 255 ) & 255;
                    int ty = int( (u*a.v*za+v*b.v*zb+q*c.v*zc) / z * 255 ) & 255;
                    int index = ty * 256 + tx;
                    uint32_t material = lightMaterial[index];
                    if ( alpha )
                        opacity = material >> 24;
                    if ( !gouraud && r == 255 && g == 255 && bl == 255 )
                        color = nativeTexture[index];
                    else
                        color = packLayout<R, G, B>( int( ((material>>16)&255) * r / 255 ),
                                                      int( ((material>>8)&255) * g / 255 ),
                                                      int( (material&255) * bl / 255 ) );
                }
                else
                    color = packLayout<R, G, B>( int( r ), int( g ), int( bl ) );
                p[pos] = alpha ? blendLayout<R, G, B>( color, p[pos], opacity ) : color;
                if ( ztest && !alpha )
                    depth[pos].f = z;
            }
    }
};
enum class Visibility {
    ZBuffer,
    Faces
};
struct Face {
    Vertex a, b, c;
    float z;
    bool alpha;
};

// Rotate the vector by the supplied angles.
inline V3 rotate( V3 a, float angle )
{
    float s = sinf( angle ), c = cosf( angle ), s2 = sinf( angle * .73f ), c2 = cosf( angle * .73f );
    V3 t = { a.x * c + a.z * s, a.y, -a.x * s + a.z * c };
    return { t.x, t.y * c2 - t.z * s2, t.y * s2 + t.z * c2 };
}

// Project a vertex into screen coordinates.
inline Vertex project( V3 pos, V3 norm, float u, float v, float angle, V3 offset, float size, Canvas &c,
                        int style, int index )
{
    V3 q = rotate( pos, angle ) * size + offset;
    V3 n = normal( rotate( norm, angle ) );
    float f = std::min( c.w, c.h ) * .9f;
    float light = style >= 6 ? .22f + .78f * std::max( 0.0f, dot( n, normal( V3{ -.4f, .6f, -1 } ) ) ) : 1;
    float r = 255, g = 255, b = 255;
    if ( style == 1 || style == 2 )
    {
        r = (index % 3 == 0 ? 240 : 70);
        g = (index % 3 == 1 ? 220 : 85);
        b = (index % 3 == 2 ? 235 : 110);
    }
    if ( style == 5 )
    {
        r = 100 + 155 * (n.x+1) / 2;
        g = 100 + 155 * (n.y+1) / 2;
        b = 100 + 155 * (n.z+1) / 2;
    }
    return {
        c.w * .5f + q.x * f / q.z, c.h * .5f - q.y * f / q.z, q.z, u, v, r * light, g * light, b * light };
}

// Append projected faces so a painter pass can sort the entire scene,
// including faces from different objects and transparent surfaces.
inline int collect_mesh( Canvas &c, int kind, float angle, V3 offset, float size, int style,
                          bool transparent, Face *faces, int count, bool cull = true )
{
    auto add = [&]( V3 a, V3 b, V3 d, int color, float au = 0, float av = 0, float bu = 1, float bv = 0,
                     float du = .5f, float dv = 1 )
    {
        Vertex va = project( a, normal( a ), au, av, angle, offset, size, c, style, color ),
               vb = project( b, normal( b ), bu, bv, angle, offset, size, c, style, color ),
               vc = project( d, normal( d ), du, dv, angle, offset, size, c, style, color );
        if ( cull && !transparent && style != 4 )
        {
            float area = (vb.x-va.x) * (vc.y-va.y) - (vb.y-va.y) * (vc.x-va.x);
            // Existing tetra/cube indices are inward, sphere indices outward; Y down.
            if ( kind == 2 ? area <= 0 : area >= 0 )
                return;
        }
        faces[count++] = { va, vb, vc, (va.z+vb.z+vc.z) / 3, transparent || style == 4 };
    };
    if ( kind == 0 )
    {
        V3 a[4] = { { 1, 1, 1 }, { -1, -1, 1 }, { -1, 1, -1 }, { 1, -1, -1 } };
        int ids[4][3] = { { 0, 1, 2 }, { 0, 3, 1 }, { 0, 2, 3 }, { 1, 3, 2 } };
        for ( int i = 0; i < 4; i++ )
            add( a[ids[i][0]], a[ids[i][1]], a[ids[i][2]], i );
    }
    if ( kind == 1 )
    {
        V3 a[8] = { { -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 },
                    { -1, -1, 1 },  { 1, -1, 1 },  { 1, 1, 1 },  { -1, 1, 1 } };
        int f[6][4] = { { 0, 1, 2, 3 }, { 4, 7, 6, 5 }, { 0, 4, 5, 1 },
                        { 3, 2, 6, 7 }, { 1, 5, 6, 2 }, { 0, 3, 7, 4 } };
        for ( int i = 0; i < 6; i++ )
        {
            add( a[f[i][0]], a[f[i][1]], a[f[i][2]], i, 0, 0, 1, 0, 1, 1 );
            add( a[f[i][0]], a[f[i][2]], a[f[i][3]], i, 0, 0, 1, 1, 0, 1 );
        }
    }
    if ( kind == 2 )
    {
        auto sphere = []( int x, int y )
        {
            float a = x * 6.2831853f / 8, b = y * 3.14159265f / 8;
            return V3{ cosf( a ) * sinf( b ), cosf( b ), sinf( a ) * sinf( b ) };
        };
        for ( int y = 0; y < 8; y++ )
            for ( int x = 0; x < 8; x++ )
            {
                float u = x / 8.f, v = y / 8.f, u1 = (x+1) / 8.f, v1 = (y+1) / 8.f;
                add( sphere( x, y ), sphere( x + 1, y ), sphere( x + 1, y + 1 ), x, u, v, u1, v, u1, v1 );
                add( sphere( x, y ), sphere( x + 1, y + 1 ), sphere( x, y + 1 ), x, u, v, u1, v1, u, v1 );
            }
    }
    return count;
}

// Render the projected faces.
inline void draw_faces( Canvas &c, Face *faces, int count, int style, bool ztest, bool sorted )
{
    if ( sorted )
        std::sort( faces, faces + count, []( const Face &a, const Face &b )
                   {
            return a.z > b.z;
        } );
    for ( int i = 0; i < count; i++ )
        c.triangle( faces[i].a, faces[i].b, faces[i].c, ztest, style >= 3, faces[i].alpha, style >= 5 );
}

// Project and render the mesh.
inline void mesh( Canvas &c, int kind, float angle, V3 offset, float size, int style,
                   bool transparent = false, bool cull = true )
{
    Face faces[256];
    int count = collect_mesh( c, kind, angle, offset, size, style, transparent, faces, 0, cull );
    draw_faces( c, faces, count, style, style >= 2, transparent || style == 4 );
}

// Render a scene using face ordering.
inline void scene_faces( Canvas &c, int stage, float time, bool cull = true )
{
    if ( stage == 8 )
        c.cubemap( time );
    else
        c.gradient( ); // No Z clear/test/write.
    Face faces[256];
    int count = 0;
    if ( stage < 7 )
        count = collect_mesh( c, 0, time, { 0, 0, 4.5f }, .9f, stage, false, faces, 0, cull );
    else
    {
        count = collect_mesh( c, 1, time * .8f, { -.65f + .3f * sinf( time ), .15f, 4.6f }, .65f, 6, false,
                               faces, count, cull );
        count = collect_mesh( c, 0, -time, { .55f, .25f * cosf( time ), 4.3f + .4f * sinf( time ) }, .65f,
                               6, false, faces, count, cull );
        count =
            collect_mesh( c, 2, time * 1.3f, { .25f * sinf( time ), -.45f, 3.9f + .35f * cosf( time ) },
                           .9f, 6, true, faces, count, cull );
    }
    draw_faces( c, faces, count, stage < 7 ? stage : 6, false, true );
}

// Render the requested benchmark scene.
inline void scene( Canvas &c, int stage, float time, Visibility visibility = Visibility::ZBuffer,
                    bool cull = true )
{
    if ( stage >= 2 && visibility == Visibility::Faces )
    {
        scene_faces( c, stage, time, cull );
        return;
    }
    if ( stage == 8 )
        c.cubemap( time );
    else
        c.gradient( );
    c.clearZ( );
    if ( stage == 0 )
        return;
    if ( stage < 7 )
        mesh( c, 0, time, { 0, 0, 4.5f }, .9f, stage, false, cull );
    else
    {
        mesh( c, 1, time * .8f, { -.65f + .3f * sinf( time ), .15f, 4.6f }, .65f, 6, false, cull );
        mesh( c, 0, -time, { .55f, .25f * cosf( time ), 4.3f + .4f * sinf( time ) }, .65f, 6, false,
               cull );
        mesh( c, 2, time * 1.3f, { .25f * sinf( time ), -.45f, 3.9f + .35f * cosf( time ) }, .9f, 6, true,
               cull );
    }
}

// Draw the sprite at the given position.
inline void drawSpriteAt( Canvas &c, int kind, float ticks )
{
    c.gradient( );
    c.sprite( c.w / 2 + int( sinf( ticks * .07f ) * c.w * .15f ), c.h / 2, kind == 5 ? ticks * .04f : 0,
               kind == 6 ? .4f + .5f * (1+sinf( ticks * .05f )) : 0.7f, kind == 4 );
}

// Draw the 2D benchmark workload.
inline void draw2d( Canvas &c, int kind, unsigned frame )
{
    int dx = int( frame * 3 % (unsigned)std::max( 1, c.w ) ),
        dy = int( frame * 2 % (unsigned)std::max( 1, c.h ) );
    if ( kind == 0 )
    {
        c.clear( rgb( frame & 255, (frame*3) & 255, (frame*7) & 255 ) );
        return;
    }
    if ( kind == 1 )
    {
        memmove( c.p, c.p + c.w, (c.h-1) * c.w * 4 );
        c.rect( 0, c.h - 1, c.w, 1, rgb( frame & 255, 90, 160 ) );
        return;
    }
    if ( kind == 2 )
    {
        c.gradient( );
        for ( int y = 0; y < c.h; y += 16 )
            c.text( (frame+y) % 16, y, "DruidFire RTG: The quick brown fox 0123456789", 0xffffff );
        return;
    }
    if ( kind == 3 )
    {
        int width = std::min( 128, c.w / 2 ), height = std::min( 128, c.h / 2 ),
            x = dx % std::max( 1, c.w - width ), y = dy % std::max( 1, c.h - height );
        for ( int j = height - 1; j >= 0; j-- )
            memmove( c.p + (y+j) * c.w + x, c.p + j * c.w, width * 4 );
        return;
    }
    drawSpriteAt( c, kind, float( frame ) );
}

// Verify pixel conversion and rendering across formats.
inline bool render_format_tests( FILE *log = 0 )
{
    Canvas reference, native;
    if ( !reference.resize( 65, 49 ) || !native.resize( 65, 49 ) )
        return false;
    const uint32_t masks[4][3] = { { 0xff0000, 0xff00, 0xff },
                                   { 0xff000000, 0xff0000, 0xff00 },
                                   { 0xff, 0xff00, 0xff0000 },
                                   { 0xff00, 0xff0000, 0xff000000 } };
    unsigned cases = 0;
    auto equal = [&]( )
    {
        for ( int i = 0; i < 65 * 49; i++ )
            if ( reference.p[i] != native.decode( native.p[i] ) )
                return false;
        return reference.checksum( ) == native.checksum( );
    };
    for ( auto &m : masks )
    {
        native.setFormat( m[0], m[1], m[2] );
        for ( unsigned a : { 0U, 1U, 127U, 128U, 254U, 255U } )
        {
            uint32_t expected = blend( 0xed343b, 0x1579c3, a );
            if ( native.decode( native.blendPixel( native.encode( 0xed343b ), native.encode( 0x1579c3 ),
                                                     a ) ) != expected )
                return false;
            ++cases;
        }
        for ( int kind = 0; kind < 7; kind++ )
        {
            reference.gradient( );
            native.gradient( );
            for ( unsigned f : { 0U, 17U, 93U } )
            {
                draw2d( reference, kind, f );
                draw2d( native, kind, f );
                if ( !equal( ) )
                    return false;
                ++cases;
            }
        }
        for ( int stage = 0; stage < 9; stage++ )
            for ( float t : { 0.f, .7f, 2.1f } )
            {
                scene( reference, stage, t );
                scene( native, stage, t );
                if ( !equal( ) )
                    return false;
                ++cases;
            }
        reference.clear( 0x17395b );
        native.clear( 0x17395b );
        reference.rect( -3, -2, 13, 11, 0xa8d24f );
        native.rect( -3, -2, 13, 11, 0xa8d24f );
        reference.text( 4, 7, "RGB", 0x369cf2 );
        native.text( 4, 7, "RGB", 0x369cf2 );
        if ( !equal( ) )
            return false;
        ++cases;
    }
    if ( log )
        fprintf( log,
                  "PASS: %u native layout cases match canonical RGB (2D, 3D, alpha, clipping, checksums)\n",
                  cases );
    return true;
}

// Run the renderer correctness checks.
inline bool render_tests( FILE *log = 0 )
{
    Canvas c;
    if ( !c.resize( 64, 64 ) )
        return false;
    if ( log )
    {
        fputs( "CHECK renderer allocation\n", log );
        fflush( log );
    }
    c.clear( 0 );
    c.rect( 100, 2, 8, 8, 0xffffff );
    c.rect( -100, 2, 8, 8, 0xffffff );
    if ( c.p[0] != 0 )
        return false;
    if ( blend( 0xff0000, 0x0000ff, 255 ) != 0xff0000 || blend( 0xff0000, 0x0000ff, 0 ) != 0x0000ff ||
         blend( 0xffffff, 0, 128 ) != 0x808080 )
        return false;
    if ( log )
    {
        fputs( "CHECK alpha blend\n", log );
        fflush( log );
    }
    c.clear( 0 );
    c.clearZ( );
    Vertex a = { 3, 3, 2, 0, 0, 255, 0, 0 }, b = { 60, 3, 2, 1, 0, 255, 0, 0 },
           d = { 3, 60, 2, 0, 1, 255, 0, 0 };
    c.triangle( a, b, d, true, false, false, false );
    unsigned first = c.checksum( );
    a.z = b.z = d.z = 4;
    a.r = b.r = d.r = 0;
    a.g = b.g = d.g = 255;
    c.triangle( a, b, d, true, false, false, false );
    if ( c.checksum( ) != first )
        return false;
    a.z = b.z = d.z = 1;
    c.triangle( a, b, d, true, false, false, false );
    if ( c.p[10 * 64 + 10] != 0x00ff00 )
        return false;
    if ( !c.prepareTextureSource( ) || c.texture[0] != c.texture[128] || c.texture[0] == c.texture[64] )
        return false;
    if ( log )
    {
        fputs( "CHECK Z buffer\n", log );
        fflush( log );
    }
    scene( c, 0, .7f );
    unsigned background = c.checksum( );
    for ( int i = 0; i < 9; i++ )
    {
        if ( log )
        {
            fprintf( log, "CHECK scene %d\n", i );
            fflush( log );
        }
        scene( c, i, .7f );
        unsigned hash = c.checksum( );
        if ( i > 0 && hash == background )
            return false;
        scene( c, i, .7f );
        if ( c.checksum( ) != hash )
            return false;
    }
    return true;
}
}
