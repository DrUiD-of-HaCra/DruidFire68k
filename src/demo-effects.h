#pragma once
#include "demo-textures.h"
namespace demo {
constexpr int rendererVersion = 6;

// A prepared instance retains the current effect's geometry and frame history.
class Effects {
    ab::Canvas &c;
    ImageEffects images;
    ab::RenderArray<fast::Vec> points;
    struct Ball {
        int x, y, z, size;
    };
    static constexpr int ballRings = 24, ballsPerRing = 8;

    // Calculate a point on the vectorball torus.
    static fast::Vec torusPoint( int u, int v )
    {
        int radius = 740 + fast::mul( 290, wave( v + 1024 ) );
        return { fast::mul( radius, wave( u + 1024 ) ), fast::mul( 290, wave( v ) ),
                 fast::mul( radius, wave( u ) ) };
    }
    struct Sprite {
        int radius, offset, firstRow;
    };
    Sprite sprites[8] = {};
    ab::RenderArray<uint32_t> atlas;
    ab::RenderArray<uint16_t> rowRadius;

    // Draw the moving raster bars.
    void bars( Pose pose )
    {
        int center[3];
        int radius = std::max( 1, c.h / 11 );
        for ( int i = 0; i < 3; i++ )
            center[i] = c.h / 2 + fast::mul( c.h / 3, wave( pose.phase( 19 + 2 * i ) + 1365 * i ) );
        int start = 0;
        uint32_t previous = 0;
        for ( int y = 0; y < c.h; y++ )
        {
            unsigned r = 0, g = 0, b = 0;
            for ( int i = 0; i < 3; i++ )
            {
                int distance = abs( y - center[i] );
                if ( distance >= radius )
                    continue;
                int light = 52 + 203 * (radius-distance) / radius;
                if ( i == 0 )
                {
                    r += light;
                    g += light / 3;
                    b += light / 2;
                }
                else if ( i == 1 )
                {
                    r += light / 4;
                    g += light;
                    b += light;
                }
                else
                {
                    r += light;
                    g += light * 3 / 4;
                    b += light / 5;
                }
            }
            uint32_t color = r ? c.pack( std::min( r, 255u ), std::min( g, 255u ), std::min( b, 255u ) )
                               : c.pack( 9, 12, 30 );
            if ( y == 0 )
                previous = color;
            else if ( color != previous )
            {
                fillNative( c.p + start * c.w, (y-start) * c.w, previous );
                start = y;
                previous = color;
            }
        }
        fillNative( c.p + start * c.w, (c.h-start) * c.w, previous );
    }

    // Draw the sinusoidal text scroll.
    void scroller( Pose pose )
    {
        static const char message[] = "   DRUIDFIRE   *   GREETINGS TO THE AMIGA SCENE   *   ";
        int scale = std::max( 1, std::min( c.w / 80, c.h / 32 ) );
        unsigned period = (sizeof( message )-1) * 8 * scale;
        unsigned pos = pose.phase( std::max( 1, scale / 2 ) ) % period;
        int amplitude = c.h / 8 + fast::mul( c.h / 16, wave( pose.phase( 31 ) ) );
        // A sinusoidal phase offset speeds up and slows down the wave continuously.
        unsigned centerPhase = pose.phase( 112 ) + fast::mul( 700, wave( pose.phase( 27 ) ) );
        int span =
            5632 + fast::mul( 1536, wave( pose.phase( 19 ) + 1024 ) ); // 1 to 1.75 waves across the screen
        unsigned phaseStep = ( unsigned( span ) << 16 ) / c.w;
        unsigned phase = (centerPhase<<16) - (c.w/2) * phaseStep;
        uint32_t ink[12];
        for ( int y = 0; y < 12; y++ )
            ink[y] = c.pack( 255, 235 - 12 * y, 65 + 8 * y );
        clearScene( c, 0x101028 );
        for ( int x = 0; x < c.w; x++, phase += phaseStep )
        {
            unsigned column = pos / scale;
            const auto &glyph = font[message[column / 8] - 32];
            int top = (c.h-12*scale) / 2 + fast::mul( amplitude, wave( phase >> 16 ) );
            for ( int y = 0; y < 12; y++ )
                if ( glyph[y] & (128>>(column%8)) )
                {
                    for ( int py = top + y * scale; py < top + (y+1) * scale; py++ )
                        if ( unsigned( py ) < unsigned( c.h ) )
                            c.p[py * c.w + x] = ink[y];
                }
            if ( ++pos == period )
                pos = 0;
        }
    }

    // Draw the animated water surface.
    void water( Pose pose )
    {
        int horizon = std::max( 1, c.h * 3 / 4 ), scale = std::max( 1, std::min( c.w / 72, c.h / 64 ) );
        for ( int y = 0; y < horizon; y++ )
        {
            int light = 128 * y / std::max( 1, horizon );
            fillNative( c.p + y * c.w, c.w, c.pack( 22 + light, 18 + light / 2, 75 + light / 2 ) );
        }
        int left = (c.w-9*8*scale) / 2 + fast::mul( c.w / 16, wave( pose.phase( 29 ) ) );
        int ripple = pose.phase( 55 ) & 4095, crossWave = pose.phase( 31 ) & 4095;
        int top = horizon - 12 * scale;
        c.text( left, top, "DRUIDFIRE", 0xffde80, scale );
        int waterDepth = std::max( 1, c.h - horizon - 1 );
        int reflectedRows = std::min( { waterDepth, horizon - 1, 12 * scale - 1 } );
        for ( int y = horizon; y < c.h; y++ )
        {
            int depth = (y-horizon) * 1024 / waterDepth;
            int strength = depth * (depth+1024) >> 11;
            int amplitude = (c.w/12) * strength >> 10;
            int phase = ripple + depth * 7;
            int shift = fast::mul( amplitude, (3*wave( phase )+wave( depth * 4 - crossWave )) / 4 );
            int offset = shift < 0 ? shift + c.w : shift;
            // Stretch the reflected letters through the foreground and bend the
            // source scanline as well, so waves are visible even on the gradient.
            int heave = fast::mul( (reflectedRows/10) * strength >> 10, wave( phase + 1024 ) );
            int row = std::clamp( horizon - 1 - (reflectedRows*depth>>10) + heave, 0, horizon - 1 );
            const uint32_t *src = c.p + row * c.w;
            uint32_t *dst = c.p + y * c.w;
            std::copy_n( src + offset, c.w - offset, dst );
            std::copy_n( src, offset, dst + c.w - offset );
        }
    }

    // Project the point cloud onto the canvas.
    void dots( Pose pose, int count, bool trails )
    {
        clearScene( c, 0x060b18 );
        static const unsigned inks[] = { 0xffedac, 0xe29b54, 0xad5463, 0x694376 };
        int focal = std::min( c.w, c.h );
        constexpr unsigned step = 0x80000000u / (rotationFrames/2);
        for ( int age = trails ? 3 : 0; age >= 0; age-- )
        {
            Pose sample( pose.tick - unsigned( age ), pose.fraction );
            unsigned heading = sample.phase( step );
            // Y completes one turn per load. X and Z drift through independent
            // phases; every trail sample follows exactly the same trajectory.
            unsigned yaw = 0x10000000u + heading + 18000u * fast::sn( heading );
            unsigned pitch =
                0x20000000u - sample.phase( 13570000u ) + 23000u * fast::sn( sample.phase( 11700000u ) );
            unsigned roll =
                0x30000000u + sample.phase( 9300000u ) + 15000u * fast::sn( sample.phase( 17300000u ) );
            TorusRotation rot( yaw, pitch, roll );
            uint32_t color = c.encode( inks[age] );
            for ( int i = 0; i < count; i++ )
            {
                auto v = rot.apply( points[i] );
                int z = 3000 + v.z;
                int x = c.w / 2 + v.x * focal / z, y = c.h / 2 + v.y * focal / z;
                if ( unsigned( x ) < unsigned( c.w ) && unsigned( y ) < unsigned( c.h ) )
                    c.p[y * c.w + x] = color;
            }
        }
    }

    // Build the vectorball sprites and their row extents.
    bool prepareAtlas( )
    {
        int total = 0, rows = 0, unit = std::max( 1, std::min( c.w, c.h ) );
        for ( int i = 0; i < 8; i++ )
        {
            int r = std::max( 1, unit * (5+3*i) / 256 );
            sprites[i] = { r, total, rows };
            total += (2*r+1) * (2*r+1);
            rows += 2 * r + 1;
        }
        atlas = ab::renderArray<uint32_t>( total );
        rowRadius = ab::renderArray<uint16_t>( rows );
        if ( !atlas || !rowRadius )
            return false;
        for ( auto s : sprites )
        {
            auto *out = atlas.get( ) + s.offset;
            for ( int y = -s.radius; y <= s.radius; y++ )
                for ( int x = -s.radius; x <= s.radius; x++ )
                {
                    int z2 = s.radius * s.radius - x * x - y * y;
                    if ( z2 < 0 )
                    {
                        *out++ = 0;
                        continue;
                    }
                    if ( x >= 0 )
                        rowRadius[s.firstRow + y + s.radius] = x;
                    int z = int( sqrt( double( z2 ) ) );
                    int light = std::clamp( 38 + (-64*x-96*y+128*z) / s.radius, 30, 255 );
                    *out++ = c.pack( light, 34 + light * 4 / 5, 72 + light * 2 / 3 );
                }
        }
        return true;
    }

    // Animate the vectorball dancer.
    void dancer( Pose pose )
    {
        Ball balls[40];
        int count = 0;
        int step = pose.phase( 50 ), turn = 530 + fast::mul( 220, wave( pose.phase( 15 ) ) );
        int lift = abs( wave( step ) ) * 5 / 16384;
        auto place = [&]( int x, int y, int z, int size )
        {
            int depth = fast::mul( z, wave( turn + 1024 ) ) - fast::mul( x, wave( turn ) );
            int side = fast::mul( x, wave( turn + 1024 ) ) + fast::mul( z, wave( turn ) );
            int focal = std::min( c.w, c.h );
            balls[count++] = { c.w / 2 + side * focal / (270+depth),
                               c.h / 2 + (y-lift) * focal / (270+depth), depth,
                               std::clamp( size - depth / 22, 0, 7 ) };
        };
        place( 0, -75, 0, 7 );
        place( 0, -48, 0, 3 );
        place( 0, -28, 0, 6 );
        place( 0, -9, 0, 5 );
        place( 0, 8, 0, 4 );
        for ( int side : { -1, 1 } )
        {
            int swing = side * wave( step ) / 512;
            int knee = std::max( 0, swing );
            for ( int j = 0; j <= 4; j++ )
            {
                place( side * (19+j*2), -38 + 10 * j, -swing * j / 4, 1 );
                place( side * 12, 18 + 9 * j - knee * j / 12, swing * j / 4, 2 );
            }
            for ( int j = 1; j <= 3; j++ )
            {
                place( side * 27, 2 + j * 4, -swing - j * 8, 1 );
                place( side * 12, 54 - knee / 3 + 9 * j, swing + j * (6+knee/4), 1 );
            }
        }
        for ( int i = 1; i < count; i++ )
        {
            Ball next = balls[i];
            int j = i;
            while ( j > 0 && balls[j - 1].z < next.z )
            {
                balls[j] = balls[j - 1];
                --j;
            }
            balls[j] = next;
        }
        drawBalls( balls, count );
    }

    // Animate the vectorballs on the torus.
    void vectorballTorus( Pose pose )
    {
        auto rotation = TorusRotation::solid( pose );
        Ball balls[ballRings * ballsPerRing];
        int focal = std::min( c.w, c.h );
        for ( int i = 0; i < ballRings * ballsPerRing; i++ )
        {
            auto p = rotation.apply( points[i] );
            int z = 3000 + p.z;
            balls[i] = { c.w / 2 + p.x * focal / z, c.h / 2 - p.y * focal / z, z,
                         std::clamp( (4200-z) / 600, 0, 3 ) };
        }
        std::sort( balls, balls + ballRings * ballsPerRing, []( const Ball &a, const Ball &b )
                   {
            if ( a.z != b.z )
                return a.z > b.z;
            return a.x < b.x;
        } );
        drawBalls( balls, ballRings * ballsPerRing );
    }

    // Project the balls and draw their sprites.
    void drawBalls( const Ball *balls, int count )
    {
        clearScene( c, 0x10152d );
        for ( int i = 0; i < count; i++ )
        {
            const Ball &b = balls[i];
            Sprite s = sprites[b.size];
            int width = 2 * s.radius + 1;
            int left = b.x - s.radius, top = b.y - s.radius;
            for ( int y = std::max( 0, top ); y < std::min( c.h, top + width ); y++ )
            {
                int half = rowRadius[s.firstRow + y - top];
                int x0 = std::max( 0, b.x - half ), x1 = std::min( c.w, b.x + half + 1 );
                if ( x0 < x1 )
                    std::copy_n( atlas.get( ) + s.offset + (y-top) * width + x0 - left, x1 - x0,
                                  c.p + y * c.w + x0 );
            }
        }
    }

  public:

    // Bind the effect renderers to a common canvas.
    explicit Effects( ab::Canvas &canvas ) : c( canvas ), images( canvas )
    {
    }

    // Prevent copying resources owned by this instance.
    Effects( const Effects & ) = delete;

    // Prepare the resources required by the selected workload.
    bool prepare( Effect effect )
    {
        if ( effect == VectorballTorus )
        {
            points = ab::renderArray<fast::Vec>( ballRings * ballsPerRing );
            if ( !points || !prepareAtlas( ) )
                return false;
            for ( int i = 0; i < ballRings; i++ )
                for ( int j = 0; j < ballsPerRing; j++ )
                    points[i * ballsPerRing + j] =
                        torusPoint( i * 4096 / ballRings, j * 4096 / ballsPerRing );
            return true;
        }
        if ( effect >= DotTunnel )
            return images.prepare( effect );
        if ( effect == VectorballDancer )
            return prepareAtlas( );
        if ( !dotTest( effect ) )
            return true;
        points = ab::renderArray<fast::Vec>( pointsPerTorus );
        if ( !points )
            return false;
        // Every prefix of 512 * 2^k samples covers the entire torus.
        for ( int i = 0; i < pointsPerTorus; i++ )
        {
            int layer = i / 512;
            int u = (i%32) * 128 + (layer%4) * 32;
            int v = ((i/32)%16) * 256 + (layer/4) * 64 + u;
            points[i] = torusPoint( u, v );
        }
        return true;
    }

  private:

    // Dispatch the effect for the supplied animation pose.
    void drawPose( Effect effect, Pose frame, int count )
    {
        switch ( effect )
        {
        case CopperBars:
            bars( frame );
            break;
        case SineScroller:
            scroller( frame );
            break;
        case CopperWater:
            water( frame );
            break;
        case DotVectors:
        case DotTrails:
            dots( frame, count, effect == DotTrails );
            break;
        case VectorballDancer:
            dancer( frame );
            break;
        case VectorballTorus:
            vectorballTorus( frame );
            break;
        default:
            images.draw( effect, frame );
            break;
        }
    }

  public:

    // Draw the selected workload into the target canvas.
    void draw( Effect effect, unsigned frame, int count = pointsPerTorus )
    {
        drawPose( effect, { frame, 0 }, count );
    }

    // Render one rotozoomer frame directly into the packed display surface.
    void drawPackedRoto( float elapsed, void *pixels, int pitch, int bytes )
    {
        const Pose pose = Pose::atSeconds( elapsed );
        if ( bytes == 1 )
        {
            images.drawPackedRoto( pose, static_cast<uint8_t *>( pixels ), pitch );
        }
        else
        {
            images.drawPackedRoto( pose, static_cast<uint16_t *>( pixels ), pitch / 2 );
        }
    }

    // Draw the effect at the supplied animation time.
    void drawTimed( Effect effect, float elapsed, int count = pointsPerTorus )
    {
        Pose pose = Pose::atSeconds( elapsed );
        if ( effect == PrestigeTornado )
            images.tornadoAt( pose.tick / 2 );
        else
            drawPose( effect, pose, count );
    }
};
}
