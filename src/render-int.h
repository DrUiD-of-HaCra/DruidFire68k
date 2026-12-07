#pragma once
#include <stdint.h>
#include <algorithm>
#include <type_traits>
#include "render.h"
#include "animation-time.h"

// GCC otherwise embeds scan conversion and edge setup in many 68k callers.
#if defined( __GNUC__ ) && defined( __m68k__ )
#define DRUIDFIRE_RASTER_NOINLINE __attribute__( ( noinline ) )
#else
#define DRUIDFIRE_RASTER_NOINLINE
#endif

// Integer variants of the bounded DruidFire scenes (no general near clipper).
// World/rotation Q14; screen Q4; reciprocal Z Q20; light Q16.
// No 64-bit arithmetic in pixel loops; wide intermediates only in setup.
namespace fast {
struct Vec {
    int32_t x, y, z;
};
}
#include "render-int-tables.h"
namespace fast {

// Multiply two fixed-point values.
inline int mul( int a, int b )
{
    return (a*b) >> 14;
}

// Look up the fixed-point sine of the angle.
inline int sn( uint32_t a )
{
    return sine[a >> 20];
}

// Look up the fixed-point cosine of the angle.
inline int cs( uint32_t a )
{
    return sn( a + 0x40000000U );
}
struct Rotation {
    int s, c, s2, c2;

    // Cache the coefficients for rotating vertices.
    Rotation( uint32_t a, uint32_t b ) : s( sn( a ) ), c( cs( a ) ), s2( sn( b ) ), c2( cs( b ) )
    {
    }

    // Apply the cached transform to a vector.
    Vec apply( Vec v ) const
    {
        Vec t = { mul( v.x, c ) + mul( v.z, s ), v.y, -mul( v.x, s ) + mul( v.z, c ) };
        return { t.x, mul( t.y, c2 ) - mul( t.z, s2 ), mul( t.y, s2 ) + mul( t.z, c2 ) };
    }
};
struct Vertex {
    int x, y, z, u, v, l, cameraZ;
};
struct ColorVertex : Vertex {
    int r, g, b;
};
template <int Style> using RasterVertex = typename std::conditional<Style == 5, ColorVertex, Vertex>::type;
template <int Style> struct RasterFace {
    RasterVertex<Style> a, b, c;
    int z;
    bool alpha;
};
struct FaceOrder {
    int z, index;
};

// Sort compact camera-Z keys far to near. Match the m68k library's pivot
// and small-run ordering because equal-Z translucent faces can overlap.
inline void sortFacesByZ( FaceOrder *order, int count )
{
    while ( count > 16 )
    {
        FaceOrder *far = &order[1], *near = &order[count / 2], *last = &order[count - 1];
        if ( far->z <= near->z )
            std::swap( far, near );
        FaceOrder *median = last;
        if ( near->z > last->z )
            median = near;
        else if ( far->z <= last->z )
            median = far;
        std::swap( order[0], *median );
        const int pivot = order[0].z;
        int left = 1, right = count - 1;
        for ( ;; )
        {
            while ( order[left].z > pivot )
                ++left;
            while ( order[right].z < pivot )
                --right;
            if ( left >= right )
                break;
            std::swap( order[left++], order[right--] );
        }
        // Recurse on the smaller partition to bound stack use.
        if ( left < count - left )
        {
            sortFacesByZ( order, left );
            order += left;
            count -= left;
        }
        else
        {
            sortFacesByZ( order + left, count - left );
            count = left;
        }
    }
    for ( int i = 1; i < count; ++i )
    {
        FaceOrder face = order[i];
        int j = i;
        while ( j > 0 && order[j - 1].z < face.z )
        {
            order[j] = order[j - 1];
            --j;
        }
        order[j] = face;
    }
}

// Round an integer quotient towards positive infinity.
inline int ceilDiv( int n, int d )
{
    int q = n / d;
    return q + (n%d>0);
}

// Exact floor(2^34 / cameraZ) for the positive Q14 depths of the meshes.
// The remainder is below cameraZ (under 2^17), so three more bits fit.
inline int reciprocalDepth( unsigned cameraZ )
{
    constexpr unsigned numerator = 1u << 31;
    unsigned q = numerator / cameraZ, r = numerator % cameraZ;
    return int( q * 8 + (r*8) / cameraZ );
}

struct Renderer {
    ab::Canvas &canvas;
    ab::DepthPixel *depth;
    bool cullBackfaces;
    uint32_t shades[2][256], materialRGB[2];

    // Bind the renderer to the target canvas.
    explicit Renderer( ab::Canvas &c, bool needDepth = true, bool cull = true )
        : canvas( c ), depth( needDepth ? c.depth : nullptr ), cullBackfaces( cull )
    {
        for ( int t = 0; t < 2; t++ )
            materialRGB[t] = c.decode( c.encode( t ? 0xed343b : 0xf5f1e8 ) );
        for ( int i = 0; i < 256; i++ )
            for ( int t = 0; t < 2; t++ )
            {
                uint32_t color = materialRGB[t];
                shades[t][i] = c.pack( ((color>>16)&255) * i / 255,
                                        ((color>>8)&255) * i / 255, (color&255) * i / 255 );
            }
    }

    // Canvas owns the shared Z storage; this view must not outlive a resize.
    Renderer( const Renderer & ) = delete;

    // Prevent copying resources owned by this instance.
    Renderer &operator= ( const Renderer & ) = delete;

    // Project a vertex into screen coordinates.
    template <int Style = 6>
    RasterVertex<Style> project( Vec p, Vec normal, const Rotation &rot, Vec offset, int size )
    {
        Vec q = rot.apply( p ), n = rot.apply( normal );
        q = { mul( q.x, size ) + offset.x, mul( q.y, size ) + offset.y, mul( q.z, size ) + offset.z };
        // Pre-normalized (-.4,.6,-1); rotating a unit normal preserves its length.
        int intensity = 255;
        if constexpr ( Style >= 6 )
        {
            int light = std::max( 0, mul( n.x, -5316 ) + mul( n.y, 7973 ) - mul( n.z, 13289 ) );
            intensity = std::min( 255, 56 + ((199*light)>>14) );
        }
        int f = std::min( canvas.w, canvas.h ) * 144 / 10; // .9 * 16 subpixels
        RasterVertex<Style> v = {};
        // Rotated mesh radius plus translation is below 42000 in X/Y; f <= 31104.
        static_cast<Vertex &>( v ) = { canvas.w * 8 + q.x * f / q.z,
                                        canvas.h * 8 - q.y * f / q.z,
                                        reciprocalDepth( q.z ),
                                        0,
                                        0,
                                        intensity * 65536,
                                        q.z };
        if constexpr ( Style == 5 )
        {
            v.r = 100 * 65536 + 310 * (n.x+16384);
            v.g = 100 * 65536 + 310 * (n.y+16384);
            v.b = 100 * 65536 + 310 * (n.z+16384);
        }
        return v;
    }
    struct Plane {
        int dx, dy, origin;

        // Set up interpolation increments for a triangle attribute.
        Plane( ) : dx( 0 ), dy( 0 ), origin( 0 )
        {
        }

        // Set up interpolation increments for a triangle attribute.
        DRUIDFIRE_RASTER_NOINLINE Plane( int a, int b, int c, const Vertex &va, const Vertex &vb,
                                          const Vertex &vc, int area, int x, int y )
        {
            dx = int( (int64_t( b - a )*(vc.y-va.y)-int64_t( c - a )*(vb.y-va.y)) * 16 /
                       area );
            dy = int( (int64_t( vb.x - va.x )*(c-a)-int64_t( vc.x - va.x )*(b-a)) * 16 /
                       area );
            origin =
                a +
                int( (int64_t( dx )*(x*16+8-va.x)+int64_t( dy )*(y*16+8-va.y)) /
                      16 );
        }
    };
    struct Edge {
        uint32_t x, step;

        // Set up the scanline increments for a triangle edge.
        DRUIDFIRE_RASTER_NOINLINE Edge( const Vertex &a, const Vertex &b, int y )
        {
            // Edges run top to bottom. The projected width is under 38900 Q4 units,
            // so even a one-subpixel rise has a slope magnitude that fits uint32_t.
            int dx = b.x - a.x;
            uint32_t slope = (uint32_t( abs( dx ) )<<16) / uint32_t( b.y - a.y );
            uint32_t rows = y * 16 + 8 - a.y;
            // Split before multiplying to keep the exact truncated offset, including
            // when the first sampled row is far below the clipped top vertex.
            uint32_t offset = (slope>>4) * rows + ((slope&15)*rows>>4);
            step = dx < 0 ? 0u - slope : slope;
            x = uint32_t( a.x ) * 4096u + (dx < 0 ? 0u - offset : offset);
        }

        // Return the pixel position for the current edge.
        int pixel( ) const
        {
            return int32_t( x + 32767u ) >> 16;
        }
    };

    // One divide shared by U,V at each span endpoint. Products fit in 32 bits
    // for this scene (0 <= UV <= 255; reciprocal Z stays strictly positive).
    static void uv( int u, int v, int z, int &tx, int &ty )
    {
        int reciprocal = (1<<30) / z;
        tx = int( (uint32_t( std::max( 0, u ) >> 8 )*uint32_t( reciprocal )) >> 14 );
        ty = int( (uint32_t( std::max( 0, v ) >> 8 )*uint32_t( reciprocal )) >> 14 );
    }

    // Select the checkerboard cell for the texture coordinate.
    static bool checkerBit( int u, int z )
    {
        // The fixed Boing texture changes only at 64/128/192. Compare homogeneous
        // coordinates against those boundaries instead of dividing per pixel.
        // This is exact relative to int-exact, including rare extrapolated UVs.
        if ( u < 0 || u >= z * 256 )
            return ((u/z)>>6) & 1;
        int boundary = z * 64;
        return u >= boundary * 2 ? u >= boundary * 3 : u >= boundary;
    }

    // Apply lighting to a color component.
    static unsigned modulate( unsigned channel, int value )
    {
        unsigned bounded = unsigned( std::max( 0, std::min( 255 * 65536, value ) ) );
        return ((channel*bounded)/255) >> 16; // 255*255*65536 fits unsigned 32-bit
    }

    // Rasterize the triangle into the canvas.
    template <int R, int G, int B, bool Alpha, int Span, int Style = 6, bool ZTest = (Style>=2),
              class PixelShader = std::nullptr_t>
    DRUIDFIRE_RASTER_NOINLINE void
    triangle( const RasterVertex<Style> &first, const RasterVertex<Style> &second,
               const RasterVertex<Style> &third, PixelShader shader = nullptr )
    {
        // Flat shading belongs to the original face, before sorting screen vertices.
        uint32_t flat = 0;
        if constexpr ( Style < 3 )
            flat = canvas.encodeLayout<R, G, B>( uint32_t( first.l ) );
        auto top = &first, middle = &second, bottom = &third;
        if ( top->y > middle->y )
            std::swap( top, middle );
        if ( middle->y > bottom->y )
            std::swap( middle, bottom );
        if ( top->y > middle->y )
            std::swap( top, middle );
        const auto &a = *top, &b = *middle, &c = *bottom;
        // Twice the triangle area is at most its bounding rectangle's area.
        // All supported meshes project inside a rectangle under 38900 x 38900 Q4.
        int area = (b.x-a.x) * (c.y-a.y) - (b.y-a.y) * (c.x-a.x);
        if ( !area )
            return;
        int y0 = std::max( 0, ceilDiv( a.y - 8, 16 ) ), ym = std::max( 0, ceilDiv( b.y - 8, 16 ) ),
            y1 = std::min( canvas.h, ceilDiv( c.y - 8, 16 ) );
        if ( y0 >= y1 )
            return;
        int xbase = std::max( 0, std::min( a.x, std::min( b.x, c.x ) ) / 16 );
        Plane zp, up, vp, lp, rp, gp, bp;
        if constexpr ( ZTest || Style >= 3 )
            zp = Plane( a.z, b.z, c.z, a, b, c, area, xbase, y0 );
        if constexpr ( Style >= 3 )
        {
            up = Plane( a.u, b.u, c.u, a, b, c, area, xbase, y0 );
            vp = Plane( a.v, b.v, c.v, a, b, c, area, xbase, y0 );
        }
        if constexpr ( Style >= 6 )
            lp = Plane( a.l, b.l, c.l, a, b, c, area, xbase, y0 );
        if constexpr ( Style == 5 )
        {
            rp = Plane( a.r, b.r, c.r, a, b, c, area, xbase, y0 );
            gp = Plane( a.g, b.g, c.g, a, b, c, area, xbase, y0 );
            bp = Plane( a.b, b.b, c.b, a, b, c, area, xbase, y0 );
        }
        Edge longEdge( a, c, y0 );
        for ( int half = 0; half < 2; half++ )
        {
            int begin = half ? std::max( y0, ym ) : y0, end = half ? y1 : std::min( ym, y1 );
            if ( begin >= end )
                continue;
            Edge shortEdge( half ? b : a, half ? c : b, begin );
            for ( int y = begin; y < end; y++, longEdge.x += longEdge.step, shortEdge.x += shortEdge.step )
            {
                int xl = longEdge.pixel( ), xr = shortEdge.pixel( );
                if ( xl > xr )
                    std::swap( xl, xr );
                xl = std::max( 0, xl );
                xr = std::min( canvas.w, xr );
                int dx = xl - xbase, dy = y - y0;
                int z = zp.origin + zp.dx * dx + zp.dy * dy, u = up.origin + up.dx * dx + up.dy * dy,
                    v = vp.origin + vp.dx * dx + vp.dy * dy, l = lp.origin + lp.dx * dx + lp.dy * dy;
                int red = rp.origin + rp.dx * dx + rp.dy * dy, green = gp.origin + gp.dx * dx + gp.dy * dy,
                    blue = bp.origin + bp.dx * dx + bp.dy * dy;
                uint32_t *dst = canvas.p + y * canvas.w + xl;
                ab::DepthPixel *zb = nullptr;
                if constexpr ( ZTest )
                    zb = depth + y * canvas.w + xl;
                for ( int x = xl; x < xr; )
                {
                    int count = Span == 0 ? 1 : std::min( Span, xr - x ), tx = 0, ty = 0, du = 0, dv = 0;
                    if constexpr ( Span > 1 && Style >= 3 )
                    {
                        int ex, ey;
                        uv( u, v, z, tx, ty );
                        uv( u + up.dx * count, v + vp.dx * count, z + zp.dx * count, ex, ey );
                        // Constant full-span division becomes a shift; final short span is rare.
                        if ( count == Span )
                        {
                            du = (ex-tx) / Span;
                            dv = (ey-ty) / Span;
                        }
                        else
                        {
                            du = (ex-tx) / count;
                            dv = (ey-ty) / count;
                        }
                    }
                    for ( int j = 0; j < count; j++, x++, dst++, z += zp.dx, u += up.dx, v += vp.dx,
                              l += lp.dx, tx += du, ty += dv, red += rp.dx, green += gp.dx, blue += bp.dx )
                    {
                        ab::DepthPixel *pixelZ = nullptr;
                        if constexpr ( ZTest )
                        {
                            pixelZ = zb++;
                            if ( z <= pixelZ->i )
                                continue;
                        }
                        unsigned checker = 0;
                        uint32_t color = flat;
                        if constexpr ( !std::is_same<PixelShader, std::nullptr_t>::value )
                        {
                            if constexpr ( std::is_invocable_v<PixelShader &, int, int, int> )
                                color = shader( u, v, z );
                            else
                                color = shader( u / z, v / z );
                        }
                        else if constexpr ( Style >= 3 )
                        {
                            if constexpr ( Span == 0 )
                                checker = checkerBit( u, z ) ^ checkerBit( v, z );
                            else
                            {
                                int ix, iy;
                                if constexpr ( Span == 1 )
                                {
                                    ix = u / z;
                                    iy = v / z;
                                }
                                else
                                {
                                    ix = tx >> 8;
                                    iy = ty >> 8;
                                }
                                // Preserve the reference renderer's wrapping at the UV seam.
                                checker = ((ix>>6)+(iy>>6)) & 1;
                            }
                            if constexpr ( Style == 5 )
                            {
                                uint32_t t = materialRGB[checker];
                                color = canvas.packLayout<R, G, B>( modulate( (t>>16) & 255, red ),
                                                                     modulate( (t>>8) & 255, green ),
                                                                     modulate( t & 255, blue ) );
                            }
                            else if constexpr ( Style >= 6 )
                            {
                                unsigned shade = unsigned( std::max( 0, std::min( 255, l >> 16 ) ) );
                                color = shades[checker][shade];
                            }
                            else
                                color = shades[checker][255];
                        }
                        if constexpr ( Alpha )
                            *dst = canvas.blendLayout<R, G, B>( color, *dst, checker ? 220 : 96 );
                        else
                        {
                            *dst = color;
                            if constexpr ( ZTest )
                                pixelZ->i = z;
                        }
                    }
                }
            }
        }
    }

    // Collect the projected faces of a mesh.
    template <int Style>
    int collectMesh( int kind, uint32_t angle, uint32_t angle2, Vec offset, int size, bool alpha,
                      RasterFace<Style> *faces, int count )
    {
        Rotation rotation( angle, angle2 );
        using V = RasterVertex<Style>;
        using Face = RasterFace<Style>;
        V vertices[81];
        static const Vec cube[8] = { { -16384, -16384, -16384 }, { 16384, -16384, -16384 },
                                     { 16384, 16384, -16384 },   { -16384, 16384, -16384 },
                                     { -16384, -16384, 16384 },  { 16384, -16384, 16384 },
                                     { 16384, 16384, 16384 },    { -16384, 16384, 16384 } };
        static const Vec tetra[4] = { { 16384, 16384, 16384 },
                                      { -16384, -16384, 16384 },
                                      { -16384, 16384, -16384 },
                                      { 16384, -16384, -16384 } };
        const Vec *points = kind == 0 ? tetra : kind == 1 ? cube : sphere;
        int total = kind == 0 ? 4 : kind == 1 ? 8 : 81;
        for ( int i = 0; i < total; i++ )
        {
            Vec p = points[i],
                n = kind == 2 ? p : Vec{ mul( p.x, 9459 ), mul( p.y, 9459 ), mul( p.z, 9459 ) };
            vertices[i] = project<Style>( p, n, rotation, offset, size );
        }
        auto add = [&]( int a, int b, int c, int au, int av, int bu, int bv, int cu, int cv,
                         int color = 0 )
        {
            V va = vertices[a], vb = vertices[b], vc = vertices[c];
            if ( cullBackfaces && !alpha )
            {
                int area = (vb.x-va.x) * (vc.y-va.y) - (vb.y-va.y) * (vc.x-va.x);
                // Legacy tetra/cube indices wind inward; sphere indices wind outward.
                // Screen Y points down. Test before UV setup, sorting and rasterization.
                if ( kind == 2 ? area <= 0 : area >= 0 )
                    return;
            }
            if constexpr ( Style >= 3 )
            {
                // UVs are in eighths of a texel (0..2040); mesh reciprocal Z < 540000.
                va.u = au * va.z / 8;
                va.v = av * va.z / 8;
                vb.u = bu * vb.z / 8;
                vb.v = bv * vb.z / 8;
                vc.u = cu * vc.z / 8;
                vc.v = cv * vc.z / 8;
            }
            if constexpr ( Style == 1 || Style == 2 )
            {
                va.l = vb.l = vc.l = ab::rgb( color % 3 == 0 ? 240 : 70, color % 3 == 1 ? 220 : 85,
                                               color % 3 == 2 ? 235 : 110 );
            }
            faces[count++] = { va, vb, vc, va.cameraZ + vb.cameraZ + vc.cameraZ, alpha };
        };
        if ( kind == 0 )
        {
            static const int ids[4][3] = { { 0, 1, 2 }, { 0, 3, 1 }, { 0, 2, 3 }, { 1, 3, 2 } };
            int color = 0;
            for ( auto &f : ids )
                add( f[0], f[1], f[2], 0, 0, 2040, 0, 1020, 2040, color++ );
        }
        if ( kind == 1 )
        {
            static const int ids[6][4] = { { 0, 1, 2, 3 }, { 4, 7, 6, 5 }, { 0, 4, 5, 1 },
                                           { 3, 2, 6, 7 }, { 1, 5, 6, 2 }, { 0, 3, 7, 4 } };
            for ( auto &f : ids )
            {
                add( f[0], f[1], f[2], 0, 0, 2040, 0, 2040, 2040 );
                add( f[0], f[2], f[3], 0, 0, 2040, 2040, 0, 2040 );
            }
        }
        if ( kind == 2 )
            for ( int y = 0; y < 8; y++ )
                for ( int x = 0; x < 8; x++ )
                {
                    int a = y * 9 + x, b = a + 1, c = a + 10, d = a + 9, u = x * 255, v = y * 255,
                        u1 = u + 255, v1 = v + 255;
                    add( a, b, c, u, v, u1, v, u1, v1 );
                    add( a, c, d, u, v, u1, v1, u, v1 );
                }
        return count;
    }

    // Draw the collected faces with the selected visibility mode.
    template <int R, int G, int B, int Span, int Style, bool ZTest, size_t N>
    void drawFaces( const RasterFace<Style> ( &faces )[N], int count, bool sorted, bool mayBlend = true )
    {
        FaceOrder order[N];
        if ( sorted )
        {
            for ( int i = 0; i < count; ++i )
                order[i] = { faces[i].z, i };
            sortFacesByZ( order, count );
        }
        for ( int i = 0; i < count; ++i )
        {
            const auto &f = faces[sorted ? order[i].index : i];
            if ( mayBlend && f.alpha )
                triangle<R, G, B, true, Span, Style, ZTest>( f.a, f.b, f.c );
            else
                triangle<R, G, B, false, Span, Style, ZTest>( f.a, f.b, f.c );
        }
    }

    // Project and render the mesh.
    template <int R, int G, int B, int Span, int Style = 6>
    void mesh( int kind, uint32_t angle, uint32_t angle2, Vec offset, int size, bool alpha )
    {
        RasterFace<Style> faces[128];
        int count = collectMesh<Style>( kind, angle, angle2, offset, size, alpha, faces, 0 );
        drawFaces<R, G, B, Span, Style, (Style>=2)>( faces, count, alpha, alpha );
    }

    // Draw the single-mesh scene using face ordering.
    template <int R, int G, int B, int Span, int Style>
    void singleFaceScene( ab::AnimationPose pose, bool alpha = (Style==4) )
    {
        RasterFace<Style> faces[4];
        int count = collectMesh<Style>( 0, pose.phase( 27342611U ), pose.phase( 19960106U ),
                                         { 0, 0, 73728 }, 14746, alpha, faces, 0 );
        drawFaces<R, G, B, Span, Style, false>( faces, count, true, alpha );
    }

    // Select the face-sorted scene for this pixel layout.
    template <int R, int G, int B, int Span> void faceSceneLayout( int stage, ab::AnimationPose pose )
    {
        switch ( stage )
        {
        case 2:
            singleFaceScene<R, G, B, Span, 2>( pose );
            return;
        case 3:
            singleFaceScene<R, G, B, Span, 3>( pose );
            return;
        case 4:
            singleFaceScene<R, G, B, Span, 3>( pose, true );
            return;
        case 5:
            singleFaceScene<R, G, B, Span, 5>( pose );
            return;
        case 6:
            singleFaceScene<R, G, B, Span, 6>( pose );
            return;
        }
        RasterFace<6> faces[144];
        uint32_t t = pose.phase( 27342611U );
        int count =
            collectMesh<6>( 1, pose.phase( 21874089U ), pose.phase( 15968085U ),
                             { -10650 + mul( 4915, sn( t ) ), 2458, 75366 }, 10650, false, faces, 0 );
        count = collectMesh<6>( 0, 0U - t, 0U - pose.phase( 19960106U ),
                                 { 9011, mul( 4096, cs( t ) ), 70451 + mul( 6554, sn( t ) ) }, 10650,
                                 false, faces, count );
        count = collectMesh<6>( 2, pose.phase( 35545394U ), pose.phase( 25948138U ),
                                 { mul( 4096, sn( t ) ), -7373, 63898 + mul( 5734, cs( t ) ) }, 14746,
                                 true, faces, count );
        drawFaces<R, G, B, Span, 6, false>( faces, count, true );
    }

    // Render the combined scene in the target pixel layout.
    template <int R, int G, int B, int Span> void sceneLayout( ab::AnimationPose pose )
    {
        // Phase rates preserve the original .04 radians per PAL tick.
        uint32_t t = pose.phase( 27342611U );
        mesh<R, G, B, Span>( 1, pose.phase( 21874089U ), pose.phase( 15968085U ),
                              { -10650 + mul( 4915, sn( t ) ), 2458, 75366 }, 10650, false );
        mesh<R, G, B, Span>( 0, 0U - t, 0U - pose.phase( 19960106U ),
                              { 9011, mul( 4096, cs( t ) ), 70451 + mul( 6554, sn( t ) ) }, 10650,
                              false );
        mesh<R, G, B, Span>( 2, pose.phase( 35545394U ), pose.phase( 25948138U ),
                              { mul( 4096, sn( t ) ), -7373, 63898 + mul( 5734, cs( t ) ) }, 14746,
                              true );
    }

    // Dispatch the scene stage for the target pixel layout.
    template <int R, int G, int B, int Span> void stageLayout( int stage, ab::AnimationPose pose )
    {
        uint32_t angle = pose.phase( 27342611U ), angle2 = pose.phase( 19960106U );
        switch ( stage )
        {
        case 1:
            mesh<R, G, B, Span, 1>( 0, angle, angle2, { 0, 0, 73728 }, 14746, false );
            break;
        case 2:
            mesh<R, G, B, Span, 2>( 0, angle, angle2, { 0, 0, 73728 }, 14746, false );
            break;
        case 3:
            mesh<R, G, B, Span, 3>( 0, angle, angle2, { 0, 0, 73728 }, 14746, false );
            break;
        case 4:
            mesh<R, G, B, Span, 3>( 0, angle, angle2, { 0, 0, 73728 }, 14746, true );
            break;
        case 5:
            mesh<R, G, B, Span, 5>( 0, angle, angle2, { 0, 0, 73728 }, 14746, false );
            break;
        case 6:
            mesh<R, G, B, Span, 6>( 0, angle, angle2, { 0, 0, 73728 }, 14746, false );
            break;
        case 7:
            sceneLayout<R, G, B, Span>( pose );
            break;
        }
    }

    // Render the requested benchmark scene.
    template <int Span>
    void scene( int stage, ab::AnimationPose pose, ab::Visibility visibility = ab::Visibility::ZBuffer )
    {
        if ( stage == 8 )
        {
            canvas.cubemapFixed( sn( pose.phase( 5468522U ) ), cs( pose.phase( 5468522U ) ) );
            if ( visibility == ab::Visibility::Faces )
            {
                if ( canvas.rshift == 24 && canvas.gshift == 16 && canvas.bshift == 8 )
                    faceSceneLayout<24, 16, 8, Span>( 7, pose );
                else if ( canvas.rshift == 16 && canvas.gshift == 8 && canvas.bshift == 0 )
                    faceSceneLayout<16, 8, 0, Span>( 7, pose );
                else
                    faceSceneLayout<-1, -1, -1, Span>( 7, pose );
            }
            else
            {
                for ( int i = 0; i < canvas.w * canvas.h; i++ )
                    depth[i].i = 0;
                if ( canvas.rshift == 24 && canvas.gshift == 16 && canvas.bshift == 8 )
                    sceneLayout<24, 16, 8, Span>( pose );
                else if ( canvas.rshift == 16 && canvas.gshift == 8 && canvas.bshift == 0 )
                    sceneLayout<16, 8, 0, Span>( pose );
                else
                    sceneLayout<-1, -1, -1, Span>( pose );
            }
            return;
        }
        if ( stage >= 2 && visibility == ab::Visibility::Faces )
        {
            canvas.gradient( );
            if ( canvas.rshift == 24 && canvas.gshift == 16 && canvas.bshift == 8 )
                faceSceneLayout<24, 16, 8, Span>( stage, pose );
            else if ( canvas.rshift == 16 && canvas.gshift == 8 && canvas.bshift == 0 )
                faceSceneLayout<16, 8, 0, Span>( stage, pose );
            else
                faceSceneLayout<-1, -1, -1, Span>( stage, pose );
            return;
        }
        if ( stage == 7 )
        {
            scene<Span>( pose );
            return;
        }
        canvas.gradient( );
        for ( int i = 0; i < canvas.w * canvas.h; i++ )
            depth[i].i = 0;
        if ( stage == 0 )
            return;
        if ( canvas.rshift == 24 && canvas.gshift == 16 && canvas.bshift == 8 )
            stageLayout<24, 16, 8, Span>( stage, pose );
        else if ( canvas.rshift == 16 && canvas.gshift == 8 && canvas.bshift == 0 )
            stageLayout<16, 8, 0, Span>( stage, pose );
        else
            stageLayout<-1, -1, -1, Span>( stage, pose );
    }

    // Keep the combined-scene path and its compact vertex layout unchanged.
    template <int Span> void scene( ab::AnimationPose pose )
    {
        canvas.gradient( );
        for ( int i = 0; i < canvas.w * canvas.h; i++ )
            depth[i].i = 0;
        if ( canvas.rshift == 24 && canvas.gshift == 16 && canvas.bshift == 8 )
            sceneLayout<24, 16, 8, Span>( pose );
        else if ( canvas.rshift == 16 && canvas.gshift == 8 && canvas.bshift == 0 )
            sceneLayout<16, 8, 0, Span>( pose );
        else
            sceneLayout<-1, -1, -1, Span>( pose );
    }

    // Draw the 2D benchmark workload.
    void draw2d( int kind, ab::AnimationPose pose )
    {
        canvas.gradient( );
        int cx = canvas.w / 2 + sn( pose.phase( 47849569U ) ) * canvas.w * 3 / (16384*20);
        int scale = kind == 6 ? 14746 + sn( pose.phase( 34178264U ) ) / 2 : 11469;
        sprite( cx, canvas.h / 2, kind == 5 ? pose.phase( 27342611U ) : 0, scale, kind == 4 );
    }

    // Exact rounded /255 for two independent 16-bit lanes plus the middle
    // channel. No divide or variable channel shifts in common-layout blending.
    static uint32_t blendSpriteRGB( uint32_t src, uint32_t dst, unsigned a )
    {
        unsigned ia = 255 - a;
        uint32_t rb = (src&0x00ff00ff) * a + (dst&0x00ff00ff) * ia + 0x00800080;
        uint32_t g = (src&0x0000ff00) * a + (dst&0x0000ff00) * ia + 0x00008000;
        rb = (rb+((rb>>8)&0x00ff00ff)) >> 8;
        g = (g+((g>>8)&0x0000ff00)) >> 8;
        return (rb&0x00ff00ff) | (g&0x0000ff00);
    }

    // Blend a sprite pixel in the target pixel layout.
    template <int R, int G, int B> uint32_t blendSprite( uint32_t src, uint32_t dst, unsigned a ) const
    {
        if constexpr ( (R==16&&G==8&&B==0) || (R==0&&G==8&&B==16) )
            return blendSpriteRGB( src, dst, a );
        else if constexpr ( (R==24&&G==16&&B==8) || (R==8&&G==16&&B==24) )
            return blendSpriteRGB( src >> 8, dst >> 8, a ) << 8;
        else
            return canvas.blendLayout<R, G, B>( src, dst, a );
    }

    // scale is Q14, angle a full turn. Dispatch layout/alpha once per sprite.
    void sprite( int cx, int cy, uint32_t angle, int scale, bool alpha )
    {
        if ( !canvas.prepareTexture( ) )
            return;
        if ( scale < 4096 || scale > 32768 )
            return;
        int co = cs( angle ) * 65536 / scale, si = sn( angle ) * 65536 / scale;
        int radius = 182 * scale / 16384 + 1;
        if ( canvas.rshift == 16 && canvas.gshift == 8 && canvas.bshift == 0 )
            return spriteMode<16, 8, 0>( cx, cy, co, si, radius, alpha );
        if ( canvas.rshift == 24 && canvas.gshift == 16 && canvas.bshift == 8 )
            return spriteMode<24, 16, 8>( cx, cy, co, si, radius, alpha );
        if ( canvas.rshift == 0 && canvas.gshift == 8 && canvas.bshift == 16 )
            return spriteMode<0, 8, 16>( cx, cy, co, si, radius, alpha );
        if ( canvas.rshift == 8 && canvas.gshift == 16 && canvas.bshift == 24 )
            return spriteMode<8, 16, 24>( cx, cy, co, si, radius, alpha );
        spriteMode<-1, -1, -1>( cx, cy, co, si, radius, alpha );
    }

    // Select the sprite path for the requested alpha mode.
    template <int R, int G, int B>
    void spriteMode( int cx, int cy, int co, int si, int radius, bool alpha )
    {
        if ( alpha )
            spriteLayout<R, G, B, true>( cx, cy, co, si, radius );
        else
            spriteLayout<R, G, B, false>( cx, cy, co, si, radius );
    }

    // Draw the sprite in the target pixel layout.
    template <int R, int G, int B, bool Alpha>
    void spriteLayout( int cx, int cy, int co, int si, int radius )
    {
        if ( si == 0 && co > 0 )
        {
            // Exact inverse-map bounds: 0 <= (x-cx)*co + 128<<16 < 256<<16.
            // Keeps the original floor sampling at clipped edges, without testing
            // empty corners or the Y texture coordinate for every pixel.
            int lo = ceilDiv( -128 * 65536, co ), hi = ceilDiv( 128 * 65536, co );
            int x0 = std::max( 0, cx + lo ), x1 = std::min( canvas.w, cx + hi );
            int y0 = std::max( 0, cy + lo ), y1 = std::min( canvas.h, cy + hi );
            if ( x0 >= x1 || y0 >= y1 )
                return;
            int v = (y0-cy) * co + 128 * 65536, previous = -1;
            for ( int y = y0; y < y1; y++, v += co )
            {
                int iy = v >> 16;
                uint32_t *p = canvas.p + y * canvas.w + x0;
                if constexpr ( !Alpha )
                {
                    // Upscaling repeats source rows. Copy already encoded output pixels.
                    if ( iy == previous )
                    {
                        memcpy( p, p - canvas.w, (x1-x0) * sizeof( *p ) );
                        continue;
                    }
                }
                previous = iy;
                const uint32_t *row = canvas.nativeTexture + iy * 256;
                int u = (x0-cx) * co + 128 * 65536;
                for ( int x = x0; x < x1; x++, p++, u += co )
                {
                    uint32_t color = row[u >> 16];
                    if constexpr ( Alpha )
                        *p = blendSprite<R, G, B>( color, *p, canvas.texture[iy * 256 + (u>>16)] >> 24 );
                    else
                        *p = color;
                }
            }
            return;
        }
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
                uint32_t color = canvas.nativeTexture[iy * 256 + ix];
                if constexpr ( Alpha )
                    *p = blendSprite<R, G, B>( color, *p, canvas.texture[iy * 256 + ix] >> 24 );
                else
                    *p = color;
            }
        }
    }
};
}
#undef DRUIDFIRE_RASTER_NOINLINE
