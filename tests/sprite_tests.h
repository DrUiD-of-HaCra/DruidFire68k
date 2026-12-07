#pragma once
#include <assert.h>
#include "sprite_reference.h"

// Verify sprite behavior.
static void spriteTests( )
{
    // Exhaust every channel/alpha triple, including carries between packed lanes.
    for ( unsigned a = 0; a < 256; a++ )
        for ( unsigned s = 0; s < 256; s++ )
            for ( unsigned d = 0; d < 256; d++ )
            {
                uint32_t src = s * 0x010101, dst = d * 0x010101;
                assert( fast::Renderer::blendSpriteRGB( src, dst, a ) == ab::blend( src, dst, a ) );
            }
    uint32_t random = 1;
    auto next = [&]( )
    {
        random = random * 1664525U + 1013904223U;
        return random;
    };
    for ( int i = 0; i < 100000; i++ )
    {
        uint32_t src = next( ), dst = next( );
        unsigned a = next( ) >> 24;
        assert( fast::Renderer::blendSpriteRGB( src, dst, a ) == ab::blend( src, dst, a ) );
    }
    ab::Canvas before, after;
    assert( before.resize( 320, 256 ) && after.resize( 320, 256 ) );
    sprite_before::Renderer old( before );
    fast::Renderer current( after, false );
    // Arbitrary texels/alpha: optimization must not assume the Boing checker.
    assert( before.prepareTextureSource( ) && after.prepareTextureSource( ) );
    for ( int i = 0; i < 65536; i++ )
        before.texture[i] = after.texture[i] = next( );
    const uint32_t masks[][3] = { { 0xff0000, 0xff00, 0xff },
                                  { 0xff000000, 0xff0000, 0xff00 },
                                  { 0xff, 0xff00, 0xff0000 },
                                  { 0xff00, 0xff0000, 0xff000000 },
                                  { 0xff00, 0xff, 0xff0000 } };
    int cases = 0;
    for ( auto &m : masks )
    {
        before.setFormat( m[0], m[1], m[2] );
        after.setFormat( m[0], m[1], m[2] );
        for ( bool alpha : { false, true } )
            for ( int scale : { 4096, 6554, 11469, 16384, 21299, 32768 } )
                for ( uint32_t angle : { 0U, 17U * 27342611U, 0x40000000U, 0x80000000U } )
                    for ( int edge : { 0, 1, 2 } )
                    {
                        int cx = edge == 0   ? 160
                                 : edge == 1 ? -17
                                             : 330,
                            cy = edge == 0   ? 128
                                 : edge == 1 ? 7
                                             : 250;
                        before.gradient( );
                        after.gradient( );
                        old.sprite( cx, cy, angle, scale, alpha );
                        current.sprite( cx, cy, angle, scale, alpha );
                        assert( memcmp( before.p, after.p, before.w * before.h * 4 ) == 0 );
                        ++cases;
                    }
    }
    // Fully clipped sprites and maximum-size targets must preserve exact pixels.
    for ( auto size : { std::pair<int, int>{ 65, 49 }, { 1920, 1080 } } )
    {
        assert( before.resize( size.first, size.second ) && after.resize( size.first, size.second ) );
        for ( bool alpha : { false, true } )
            for ( int cx : { -1000, 0, size.first / 2, size.first + 1000 } )
            {
                before.gradient( );
                after.gradient( );
                old.sprite( cx, 0, 0, 32768, alpha );
                current.sprite( cx, 0, 0, 32768, alpha );
                assert( memcmp( before.p, after.p, before.w * before.h * 4 ) == 0 );
                ++cases;
            }
    }
    printf(
        "PASS: sprite exact pre-change pixels in %d layout/alpha/scale/rotation/clipping cases; exhaustive rounded blend\n",
        cases );
}
