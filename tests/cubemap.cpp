#include "../src/render-int.h"
#include "cubemap_reference.h"
#include <assert.h>
#include <stdio.h>
#include <vector>

// Run the cubemap checks.
int main( )
{
    const ab::CubeMap &map = ab::cubeMap( );
    for ( unsigned d = 1; d <= ab::CubeMap::inverseLimit; d++ )
        for ( unsigned q = 0; q <= 128; q++ )
        {
            unsigned boundary = q * d;
            for ( unsigned n :
                  { boundary, boundary ? boundary - 1 : 0, boundary < 128 * d ? boundary + 1 : boundary } )
                assert( ab::CubeMap::divideUV( n, d, map.inverse[d] ) == n / d );
        }
    unsigned state = 12345;
    for ( int i = 0; i < 200000; i++ )
    {
        int ray[3];
        for ( int &v : ray )
        {
            state = 1664525U * state + 1013904223U;
            v = int( state % 80001 ) - 40000;
        }
        assert( map.sampleFixed( ray[0], ray[1], ray[2] ) == map.sample( ray[0], ray[1], ray[2] ) );
    }
    const int axes[6][3] = { { 1, 0, 0 },  { -1, 0, 0 }, { 0, 1, 0 },
                             { 0, -1, 0 }, { 0, 0, 1 },  { 0, 0, -1 } };
    for ( int face = 0; face < 6; face++ )
    {
        auto &a = axes[face];
        uint32_t expected = map.pixels[face][64 * 128 + 64];
        assert( map.sample( a[0], a[1], a[2] ) == expected );
        assert( map.sample( float( a[0] ), float( a[1] ), float( a[2] ) ) == expected );
    }
    // Explicit off-axis addresses check all face orientations, not just colors.
    const int rays[6][3] = { { 128, 32, -64 }, { -128, 32, 64 }, { 64, 128, -32 },
                             { 64, -128, 32 }, { 64, 32, 128 },  { -64, 32, -128 } };
    for ( auto &a : rays )
        assert( map.sample( a[0], a[1], a[2] ) == map.pixels[&a - rays][48 * 128 + 96] );
    assert( map.sample( 0, 0, 0 ) == 0 );
    for ( int x : { -1, 1 } )
        for ( int y : { -1, 1 } )
            for ( int z : { -1, 1 } )
                assert( map.sample( x, y, z ) == map.sample( float( x ), float( y ), float( z ) ) );
    ab::Canvas a, b;
    double worst = 0;
    for ( auto size : { std::pair<int, int>{ 65, 49 }, { 320, 256 }, { 80, 160 } } )
    {
        assert( a.resize( size.first, size.second ) && b.resize( size.first, size.second ) );
        for ( unsigned frame : { 0U, 17U, 196U, 393U, 589U, 785U } )
        {
            for ( int i = 0; i < a.w * a.h; i++ )
                a.depth[i].i = b.depth[i].i = 123456;
            a.cubemap( frame * .04f );
            b.cubemapFixed( fast::sn( frame * 5468522U ), fast::cs( frame * 5468522U ) );
            unsigned checksum = b.checksum( );
            double error = 0;
            for ( int i = 0; i < a.w * a.h; i++ )
            {
                assert( a.depth[i].i == 123456 && b.depth[i].i == 123456 );
                for ( int shift : { 0, 8, 16 } )
                    error += abs( int( (a.p[i]>>shift) & 255 ) - int( (b.p[i]>>shift) & 255 ) );
            }
            error /= a.w * a.h * 3;
            worst = std::max( worst, error );
            assert( error < 1.5 );
            b.cubemapFixed( fast::sn( frame * 5468522U ), fast::cs( frame * 5468522U ) );
            assert( checksum == b.checksum( ) );
        }
    }
    assert( a.resize( 320, 256 ) && b.resize( 320, 256 ) );
    for ( auto dimensions :
          { std::pair<int, int>{ 1, 1 }, { 65, 49 }, { 320, 256 }, { 640, 480 }, { 1920, 1080 } } )
    {
        assert( a.resize( dimensions.first, dimensions.second ) &&
                 b.resize( dimensions.first, dimensions.second ) );
        for ( auto masks : { std::vector<uint32_t>{ 0xff0000, 0xff00, 0xff },
                             { 0xff000000, 0xff0000, 0xff00 },
                             { 0xff, 0xff00, 0xff0000 },
                             { 0xff00, 0xff0000, 0xff000000 },
                             { 0xff00, 0xff, 0xff0000 } } )
        {
            a.setFormat( masks[0], masks[1], masks[2] );
            b.setFormat( masks[0], masks[1], masks[2] );
            for ( unsigned frame : { 0U, 17U, 196U, 393U, 589U, 785U } )
            {
                int sy = fast::sn( frame * 5468522U ), cy = fast::cs( frame * 5468522U );
                referenceCubemapFixed( a, sy, cy );
                b.cubemapFixed( sy, cy );
                assert( memcmp( a.p, b.p, a.w * a.h * 4 ) == 0 );
            }
        }
    }
    a.setFormat( );
    b.setFormat( );
    assert( a.resize( 320, 256 ) && b.resize( 320, 256 ) );
    puts(
        "PASS: reciprocal boundaries, 200000 rays, exact old/new pixels in five sizes/layouts and six orientations" );
    for ( bool integer : { false, true } )
    {
        fast::Renderer old( a ), current( b );
        if ( integer )
        {
            old.scene<1>( 7, 17 );
            current.scene<1>( 8, 17 );
        }
        else
        {
            ab::scene( a, 7, .68f );
            ab::scene( b, 8, .68f );
        }
        assert( a.checksum( ) != b.checksum( ) );
        assert( memcmp( a.depth, b.depth, a.w * a.h * sizeof( ab::DepthPixel ) ) == 0 );
    }
    // Native channel layouts retain the same decoded cubemap image.
    a.cubemap( .68f );
    for ( auto masks :
          { std::vector<uint32_t>{ 0xff000000, 0xff0000, 0xff00 }, { 0xff, 0xff00, 0xff0000 } } )
    {
        b.setFormat( masks[0], masks[1], masks[2] );
        b.cubemap( .68f );
        for ( int i = 0; i < a.w * a.h; i++ )
            assert( a.p[i] == b.decode( b.p[i] ) );
    }
    b.setFormat( );
    fast::Renderer preview( b );
    preview.scene<1>( 8, 100 );
    FILE *file = fopen( "build/cubemap-preview.ppm", "wb" );
    assert( file );
    fprintf( file, "P6\n%d %d\n255\n", b.w, b.h );
    for ( int i = 0; i < b.w * b.h; i++ )
    {
        uint32_t c = b.decode( b.p[i] );
        unsigned char rgb[3] = { uint8_t( c >> 16 ), uint8_t( c >> 8 ), uint8_t( c ) };
        fwrite( rgb, 1, 3, file );
    }
    fclose( file );
    printf(
        "PASS: six faces and UV orientation; ties; INT/FPU rays (worst mean %.4f/255); depth unchanged; repeatability; native masks; combined geometry retained.\n",
        worst );
}
