#include <stdio.h>
#include "texel_reuse.h"
#include "../build/texel-reuse/renderer.h"
#ifndef HOST_TEST
#include <SDL/SDL.h>
#include "../src/platform.h"
extern "C" {
unsigned long __stack = 1048576;
}
#endif
static ab::Canvas canvases[5];
static const char *names[] = { "cubemap",           "textured tetrahedron",
                               "alpha tetrahedron", "Gouraud tetrahedron",
                               "lit tetrahedron",   "combined scene" };
static const char *cubeVariants[] = { "current INT-v2", "last texel cache", "certified texel runs" };
static const char *triVariants[] = { "current INT", "last source color", "texel runs", "uniform 64x64 runs",
                                     "existing checker boundaries" };
struct Draw {
    fast::Renderer original, checker;
    trial::Renderer<0> control;
    trial::Renderer<1> cached;
    trial::Renderer<2> texels;
    trial::Renderer<3> tiles;

    // Bind the diagnostic renderers to their comparison canvases.
    Draw( )
        : original( canvases[0] ), checker( canvases[4] ), control( canvases[4] ), cached( canvases[1] ),
          texels( canvases[2] ), tiles( canvases[3] )
    {
    }

    // Render one frame with the selected diagnostic path.
    void operator( )( int path, int work, unsigned frame,
                      ab::Visibility visibility = ab::Visibility::ZBuffer )
    {
        if ( work == 0 )
        {
            if ( path == 0 )
                canvases[0].cubemapFixed( fast::sn( frame * 5468522U ), fast::cs( frame * 5468522U ) );
            else if ( path == 1 )
                reuse::cubemap<1>( canvases[1], frame );
            else
                reuse::cubemap<2>( canvases[2], frame );
            return;
        }
        int stage = work + 2;
        switch ( path )
        {
        case 0:
            original.scene<1>( stage, frame, visibility );
            break;
        case 1:
            cached.scene<1>( stage, frame, visibility );
            break;
        case 2:
            texels.scene<1>( stage, frame, visibility );
            break;
        case 3:
            tiles.scene<1>( stage, frame, visibility );
            break;
        case 4:
            checker.scene<0>( stage, frame, visibility );
            break;
        }
    }
};

// Resize the canvases used by the comparison paths.
static bool size( int w, int h )
{
    for ( auto &c : canvases )
    {
        if ( !c.resize( w, h ) )
            return false;
        c.setFormat( 0xff000000, 0xff0000, 0xff00 );
    }
    return true;
}

// Check the diagnostic output against its reference.
static bool verify( Draw &draw, int work, unsigned frame, ab::Visibility vis, FILE *log )
{
    draw( 0, work, frame, vis );
    int paths = work == 0 ? 3 : 5;
    for ( int p = 1; p < paths; p++ )
    {
        draw( p, work, frame, vis );
        if ( memcmp( canvases[0].p, canvases[p].p, canvases[0].w * canvases[0].h * 4 ) )
        {
            for ( int i = 0; i < canvases[0].w * canvases[0].h; i++ )
                if ( canvases[0].p[i] != canvases[p].p[i] )
                {
                    fprintf( log, "FAIL %s path %d frame %u size %dx%d pixel %d,%d: %08x vs %08x\n",
                              names[work], p, frame, canvases[0].w, canvases[0].h, i % canvases[0].w,
                              i / canvases[0].w, canvases[0].p[i], canvases[p].p[i] );
                    break;
                }
            return false;
        }
        if ( work && vis == ab::Visibility::ZBuffer &&
             memcmp( canvases[0].depth, canvases[p].depth, canvases[0].w * canvases[0].h * 4 ) )
            return false;
    }
    if ( work )
    {
        draw.control.scene<1>( work + 2, frame, vis );
        if ( memcmp( canvases[0].p, canvases[4].p, canvases[0].w * canvases[0].h * 4 ) )
            return false;
    }
    return true;
}
#ifndef HOST_TEST

// Compare the pixel results of the visibility modes.
static bool compareVisibility( )
{
    FILE *log = fopen( "build/texel-reuse/visibility.log", "w" );
    if ( !log )
        return false;
    setvbuf( log, 0, _IONBF, 0 );
    FILE *csv = fopen( "build/texel-reuse/visibility.csv", "w" );
    if ( !csv )
        return false;
    fprintf( csv, "workload,width,height,round,visibility,variant,frames,ms,baseline_ms\n" );
    if ( SDL_Init( SDL_INIT_TIMER ) < 0 )
        return false;
    for ( auto dimensions : { std::pair<int, int>{ 320, 256 }, { 640, 480 }, { 1280, 800 } } )
    {
        if ( !size( dimensions.first, dimensions.second ) )
            return false;
        Draw draw;
        for ( int work = 1; work <= 5; work++ )
        {
            const auto modes = { ab::Visibility::ZBuffer, ab::Visibility::Faces };
            for ( auto mode : modes )
                for ( unsigned frame : { 0U, 17U, 93U, 196U, 393U, 589U, 785U } )
                    if ( !verify( draw, work, frame, mode, log ) )
                        return false;
            for ( int round = 0; round < 3; round++ )
            {
                double elapsed[2][4] = {};
                const int frames = dimensions.first == 320 ? 48 : dimensions.first == 640 ? 24 : 12;
                for ( int n = 0; n < frames; n++ )
                {
                    unsigned frame = ((n*800/frames)+round*67) % 800;
                    for ( int order = 0; order < 4; order++ )
                    {
                        int path = (order+n+round) % 4;
                        for ( int pass = 0; pass < 2; pass++ )
                        {
                            int mode = (pass+n+round+order) % 2;
                            double start = bench_now( );
                            draw( path, work, frame,
                                   mode ? ab::Visibility::Faces : ab::Visibility::ZBuffer );
                            elapsed[mode][path] += bench_now( ) - start;
                        }
                    }
                }
                for ( int mode = 0; mode < 2; mode++ )
                    for ( int path = 0; path < 4; path++ )
                        fprintf( csv, "%s,%d,%d,%d,%s,%s,%d,%.6f,%.6f\n", names[work], dimensions.first,
                                  dimensions.second, round + 1, mode ? "FACE" : "Z", triVariants[path],
                                  frames, 1000 * elapsed[mode][path] / frames,
                                  1000 * elapsed[mode][0] / frames );
                fflush( csv );
            }
            fprintf( log, "PASS %s %dx%d in Z and FACE\n", names[work], dimensions.first,
                      dimensions.second );
        }
    }
    fclose( csv );
    SDL_Quit( );
    fprintf( log, "PASS: texel reuse performance diagnostic completed\n" );
    fclose( log );
    return true;
}
#endif

// Run the texel reuse checks.
int main( int argc, char **argv )
{
#ifdef HOST_TEST
    FILE *log = stdout;
    for ( auto dimensions : { std::pair<int, int>{ 1, 1 },
                              { 65, 49 },
                              { 320, 256 },
                              { 640, 480 },
                              { 1280, 800 },
                              { 4096, 8 } } )
    {
        if ( !size( dimensions.first, dimensions.second ) )
            return 20;
        Draw draw;
        for ( unsigned frame : { 0U, 1U, 17U, 93U, 196U, 393U, 589U, 785U } )
        {
            if ( !verify( draw, 0, frame, ab::Visibility::ZBuffer, log ) )
                return 20;
            if ( dimensions.first > 1 && dimensions.first < 4096 )
                for ( int work = 1; work < 6; work++ )
                    for ( auto vis : { ab::Visibility::ZBuffer, ab::Visibility::Faces } )
                        if ( !verify( draw, work, frame, vis, log ) )
                            return 20;
        }
        unsigned total = unsigned( dimensions.first * dimensions.second ),
                 runs = reuse::cubemap<2, true>( canvases[2], 93 );
        fprintf( log, "PASS %dx%d: all variants exact; certified mean run %.3f pixels\n", dimensions.first,
                  dimensions.second, double( total ) / runs );
    }
    if ( !size( 97, 73 ) )
        return 20;
    Draw random;
    for ( unsigned frame = 0; frame < 1000; frame += 3 )
        if ( !verify( random, 0, frame, ab::Visibility::ZBuffer, log ) )
            return 20;
    puts( "PASS: texel reuse host validation" );
    return 0;
#else
    if ( argc == 2 && !strcmp( argv[1], "--visibility-pair" ) )
        return compareVisibility( ) ? 0 : 20;
    FILE *log = fopen( "build/texel-reuse/results.log", "w" );
    if ( !log )
        return 20;
    setvbuf( log, 0, _IONBF, 0 );
    FILE *csv = fopen( "build/texel-reuse/results.csv", "w" );
    if ( !csv )
        return 20;
    fprintf( csv, "workload,width,height,round,variant,ms,baseline_ms,speedup,frames\n" );
    if ( SDL_Init( SDL_INIT_TIMER ) < 0 )
        return 20;
    (void)ab::cubeMap( );
    for ( auto dimensions : { std::pair<int, int>{ 320, 256 }, { 640, 480 }, { 1280, 800 } } )
    {
        if ( !size( dimensions.first, dimensions.second ) )
            return 20;
        Draw draw;
        for ( int work = 0; work < 6; work++ )
        {
            int paths = work == 0 ? 3 : 5;
            for ( unsigned frame : { 0U, 17U, 93U, 196U, 393U, 589U, 785U } )
                if ( !verify( draw, work, frame, ab::Visibility::ZBuffer, log ) )
                    return 20;
            fprintf( log, "PASS %s %dx%d: native pixels and Z identical\n", names[work], dimensions.first,
                      dimensions.second );
            for ( int round = 0; round < 3; round++ )
            {
                double elapsed[5] = {};
                int n = 0;
                do
                {
                    unsigned frame = (n*97) % 800;
                    for ( int order = 0; order < paths; order++ )
                    {
                        int path = (order+n+round) % paths;
                        double t = bench_now( );
                        draw( path, work, frame );
                        elapsed[path] += bench_now( ) - t;
                    }
                    ++n;
                }
                while ( n < 8 || *std::min_element( elapsed, elapsed + paths ) < .15 );
                for ( int path = 0; path < paths; path++ )
                {
                    const char *variant = work == 0 ? cubeVariants[path] : triVariants[path];
                    double ms = elapsed[path] * 1000 / n, base = elapsed[0] * 1000 / n;
                    fprintf( csv, "%s,%d,%d,%d,%s,%.6f,%.6f,%.6f,%d\n", names[work], dimensions.first,
                              dimensions.second, round + 1, variant, ms, base, base / ms, n );
                    fprintf( log, "PROFILE %s %dx%d round %d %s: %.3f -> %.3f ms (%.3fx)\n", names[work],
                              dimensions.first, dimensions.second, round + 1, variant, base, ms, base / ms );
                }
                fflush( csv );
            }
        }
    }
    fclose( csv );
    SDL_Quit( );
    fprintf( log, "PASS: texel reuse performance diagnostic completed\n" );
    fclose( log );
    return 0;
#endif
}
