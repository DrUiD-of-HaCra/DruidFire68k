#include <SDL/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <iterator>
#include <vector>
#include "platform.h"
#include "render.h"
#include "render-int.h"
#include "demo-effects.h"
#include "results.h"
#include "visualizers.h"
#include "present.h"
#include "ui-surface.h"
#include "demo-surface.h"
#include "scrollbar.h"
#include "ui-layout.h"
#include "version.h"
#include "build-info.h"
extern "C" {
unsigned long __stack = 262144;

// Run dependent or independent integer updates for the benchmark.
uint32_t integer_chain( unsigned, int );

// Follow the indexed pointer chain and return the final position.
uint32_t pointer_walk( const uint32_t *, unsigned, uint32_t );

// Copy a benchmark block and keep the write visible to the compiler.
void copy_block( void *, const void *, unsigned );

// Initialize the waveform and starting phase of each voice.
void mixer_init( void );

// Mix the voices into interleaved stereo frames.
unsigned mix_block( int16_t *, unsigned, int );
}
using namespace ab;
#ifdef DRUIDFIRE_CLI
static constexpr bool consoleOnly = true;
#else
static constexpr bool consoleOnly = false;
#endif
struct Test {
    const char *name, *category, *unit, *description;
    const char *credit = nullptr;
};
static constexpr char visualCategory[] = "Visualizers";
static Test tests[] = {
    { "Dhrystone 2.1", "CPU", "DMIPS", "Original workload, checked state; DMIPS = iterations/s / 1757.",
      "Original workload by Reinhold P. Weicker." },
    { "Whetstone double", "CPU", "MWIPS", "Original eight sections; double precision, hardware FPU build.",
      "C/C++ source: Roy Longbottom. Original benchmark: H. Curnow and B. Wichmann." },
    { "Integer dependency chain", "CPU", "M updates/s",
      "Four dependent multiply/add updates; includes loop overhead." },
    { "Integer independent chains", "CPU", "M updates/s",
      "Four independent multiply/add chains; compare with dependency test." },
    { "Pointer chase 1 KiB", "Memory", "ns/access",
      "Random single-cycle permutation; dependent reads, elapsed ns/access." },
    { "Pointer chase 4 KiB", "Memory", "ns/access",
      "Working-set sweep is a measurement, not automatic cache detection." },
    { "Pointer chase 16 KiB", "Memory", "ns/access", "Random single-cycle permutation; dependent reads." },
    { "Pointer chase 64 KiB", "Memory", "ns/access", "Random single-cycle permutation; dependent reads." },
    { "Pointer chase 256 KiB", "Memory", "ns/access", "Random single-cycle permutation; dependent reads." },
    { "Pointer chase 4 MiB", "Memory", "ns/access", "Random single-cycle permutation; dependent reads." },
    { "Memcpy 4 MiB", "Memory", "MiB/s",
      "libc memcpy, logical bytes copied; reads+writes use twice the traffic." },
    { "Mix 1 voice stereo", "Audio", "kframes/s",
      "CPU-only 16-bit stereo mixer; integer panning and phase accumulators." },
    { "Mix 8 voices stereo", "Audio", "kframes/s",
      "CPU-only mixer; input waveform table prepared outside timing." },
    { "Mix 32 voices stereo", "Audio", "kframes/s",
      "CPU-only mixer; output checksum prevents dead-code elimination." },
    { "AHI playback callbacks", "Audio", "frames/s",
      "Quiet tone; callback throughput and CPU time, not physical latency." },
    { "2D fill screen", "2D", "fps", "CPU native-format fill + SDL copy/presentation, measured separately." },
    { "2D scroll screen", "2D", "fps", "Overlapping memmove by one row, with a new bottom scanline." },
    { "2D text", "2D", "fps", "Bitmap glyphs and gradient; software text rendering." },
    { "2D copy rectangle", "2D", "fps", "Overlapping row copies, up to 128x128 pixels." },
    { "2D alpha blit", "2D advanced", "fps", "Boing 256x256 texture, per-pixel alpha blending on the CPU.",
      "Boing ball visual reference: Dale Luck and R. J. Mical (1984)." },
    { "2D rotate", "2D advanced", "fps", "Inverse-mapped nearest-neighbour sprite rotation." },
    { "2D scale", "2D advanced", "fps", "Animated nearest-neighbour sprite scaling." },
    { "2D gradient", "2D", "fps", "Gradient background and Z clear; reference frame cost." },
    { "3D coloured tetrahedron", "3D software", "fps",
      "Rotating regular tetrahedron with flat face colours; no Z." },
    { "3D depth buffer", "3D software", "fps",
      "Inverse-Z depth test resolves front/back faces regardless of order." },
    { "3D Boing texture", "3D software", "fps", "4x4 checker in a 256x256 texture; perspective-correct UVs.",
      "Boing ball visual reference: Dale Luck and R. J. Mical (1984)." },
    { "3D texture alpha", "3D software", "fps",
      "Alpha texture; back-to-front triangles, depth test, no alpha Z writes." },
    { "3D Gouraud shading", "3D software", "fps",
      "Interpolated vertex colours modulate the perspective texture.",
      "Smooth shading: Henri Gouraud (1971)." },
    { "3D one light", "3D software", "fps",
      "One directional Lambert light + ambient, evaluated per vertex." },
    { "3D combined scene", "3D software", "fps",
      "Overlapping box, tetrahedron, alpha sphere (8x8 segments), Z and light." },
    { "3D cubemap scene", "3D software", "fps",
      "Combined scene over a rotating six-face 128x128 cubemap; nearest sampling." },
    { "Copper bars", "Demo Scene Effects", "fps",
      "Three crossing raster bars, additive RGB where bars overlap.",
      "Movement reference: Photon / Scoopex, Amiga Hardware Programming 33." },
    { "Sine scroller", "Demo Scene Effects", "fps",
      "Scrolling bitmap text on a sine wave with varying amplitude, speed and wavelength.",
      "Early Amiga example: The Sin Intro by PHR Crew (1987)." },
    { "Copper water", "Demo Scene Effects", "fps",
      "Moving logo reflected from the current frame with a ripple per scanline.",
      "Hardware reference: Commodore, Amiga Hardware Reference Manual." },
    { "Dot vectors", "Demo Scene Effects", "fps", "8192 moving points projected onto the screen per frame.",
      "DruidFire implementation of the demoscene dot-vector effect." },
    { "Dot trails", "Demo Scene Effects", "fps",
      "The same 8192 moving points, with four trail samples per point.",
      "DruidFire dot vectors with four timed trail samples." },
    { "Vectorball dancer", "Demo Scene Effects", "fps",
      "Animated jointed figure, sorted masked sprites from a shaded sphere atlas.",
      "Visual references: The Juggler by Eric Graham; Vector Ball by Whirlwind / No Limits." },
    { "Dot tunnel", "Demo Scene Effects", "fps", "Fly through 48 curved rings of 64 points each.",
      "Visual reference: Desert Dream by Kefrens (1993)." },
    { "Plasma", "Demo Scene Effects", "fps", "Three phase-shifted waves colour every pixel.",
      "DruidFire implementation of sine-wave plasma." },
    { "Rotozoomer", "Demo Scene Effects", "fps", "Full-screen rotating and zooming periodic material.",
      "Frans Bouma credits Chaos / Sanity with the first Amiga rotozoomer." },
    { "Texture tunnel", "Demo Scene Effects", "fps", "Animated angle and inverse-radius texture lookup.",
      "Algorithm reference: Tunnel Effect by Lode Vandevenne." },
    { "Prestige blitter tornado", "Demo Scene Effects", "fps",
      "Zoom and twist a sepia feedback field with fractal contours at 25 Hz.",
      "Inspired by Mortal Kombat II (Prestige, 1994), code and design by Stelios/Scoopex." },
    { "Sierpinski carpet zoom", "Demo Scene Effects", "fps",
      "Seamless threefold zoom into a recursively drawn carpet.",
      "Fractal: W. Sierpinski. Amiga zoom reference: Kheper by dODgE / Moods Plateau." },
    { "Bump logo", "Demo Scene Effects", "fps",
      "A moving highlight reveals the relief of a metal DRUIDFIRE plate.",
      "Bump mapping: Jim Blinn, Simulation of Wrinkled Surfaces (1978)." },
    { "Lit rotozoomer", "Demo Scene Effects", "fps",
      "Same camera and tile as Rotozoomer, with per-pixel normal-map lighting.",
      "Bump mapping: Jim Blinn. Amiga rotozoom: Chaos / Sanity, credited by Frans Bouma." },
    { "Relief torus", "Demo Scene Effects", "fps",
      "Rotating textured torus, perspective UVs, Z test and per-pixel highlights.",
      "Bump mapping: Jim Blinn (1978). Torus renderer implemented in DruidFire." },
#ifndef DEMO_BASELINE
    { "Vectorball torus", "Demo Scene Effects", "fps",
      "192 shaded sphere sprites in a torus, sorted by depth and rotating around X, Y and Z.",
      "Vectorball reference: Vector Ball by Whirlwind / No Limits (1989)." },
#endif
    { "Geiss feedback warp", visualCategory, "fps",
      "Indexed four-tap warp of the previous image and synthetic waveform.",
      "Adapted from Ryan Geiss: Geiss, proc_map.cpp." },
    { "AVS normal blur", visualCategory, "fps", "RGB feedback blur with an overlaid synthetic waveform.",
      "Adapted from Nullsoft AVS, r_blur.cpp." },
    { "MilkDrop orbit echo", visualCategory, "fps",
      "Two PCM rings, rotating feedback and mirrored video echo.",
      "Adapted from Ryan Geiss / Nullsoft: MilkDrop 1.04b, milkdropfs.cpp." },
    { "MilkDrop solar ribbons", visualCategory, "fps",
      "PCM ribbons, rippling feedback and a solarize composite.",
      "Based on Ryan Geiss / Nullsoft: MilkDrop 2.25c composite shader, plugin.cpp." },
    { "Whetstone single", "CPU", "MWIPS", "Original eight sections; single precision, hardware FPU build.",
      "C/C++ source: Roy Longbottom. Original benchmark: H. Curnow and B. Wichmann." },
};

// Keep the old gradient name readable in existing result files.
static bool testNameMatches( int i, const std::string &name )
{
    return name == tests[i].name || (i==22&&name=="3D gradient");
}
static const int testCount = sizeof( tests ) / sizeof( tests[0] );
static constexpr int firstVisual = demo::firstTest + demo::effectCount;
static constexpr int graphicsEnd = firstVisual + vis::Count;
static constexpr int whetDouble = 1, whetSingle = graphicsEnd;
static_assert( testCount == whetSingle + 1, "Benchmark catalogue and test IDs must agree" );

// Identify tests that need a graphics target.
static bool graphicsTest( int id )
{
    return id >= 15 && id < graphicsEnd;
}

// Display order is independent of the IDs used by the rendering and timing code.
static int testAtRow( int row )
{
    if ( row == 1 )
        return whetSingle;
    if ( row > 1 )
        --row;
    static constexpr int order[] = { 22, 19, 20, 21 };
    return row >= 19 && row <= 22 ? order[row - 19] : row;
}

// Find the visible row for a test ID.
static int rowForTest( int id )
{
    for ( int row = 0; row < testCount; ++row )
        if ( testAtRow( row ) == id )
            return row;
    return -1;
}
static const int sizes[][2] = { { 320, 256 },
                                { 640, 480 },
                                { 800, 600 },
                                { 1024, 768 },
                                { 1280, 800 },
                                { 1280, 960 },
                                { 1920, 1080 }
#ifdef DRUIDFIRE_CLI
                                ,
                                { 320, 200 },
                                { 320, 240 }
#endif
};
static const int depths[] = { 8, 16, 32 };
static Hardware hw;
static SDL_Surface *display = 0;
static Canvas frame;
static UISurface ui;
static int uiDepth = 0;
static int uiWidth = 280, uiHeight = 180;
static bool uiMaximized = true;
static Presenter framePresenter;
static Scrollbar scrollbar;
static int tabScroll[TabCount] = {};
static unsigned uiDraws = 0;
static double lastUIDrawMs = 0;
static bool setupProbe = false;
static bool quit = false, cancel = false, testing = false;
static int tab = TabAbout, scroll = 0, selected = 0, resolution = 1, depthIndex = 2, resultSelection = -1;
static bool fullscreen = false, editingLabel = false;
static bool integerRenderer = true;
static Visibility visibility = Visibility::ZBuffer;
static bool backfaceCulling = true;

// Determine whether the selected test supports face culling.
static bool cullingSelectable( int i )
{
    return i >= 23 && i < demo::firstTest && i != 26;
}

// Return the display label for a culling mode.
static const char *cullingName( int i )
{
    return backfaceCulling && cullingSelectable( i ) ? "BACK" : "NONE";
}

// Read the culling mode recorded for a result.
static const char *resultCulling( const std::vector<std::string> &r )
{
    return r[7].find( "; cull=BACK-v1" ) != std::string::npos ? "BACK" : "NONE";
}

// Return the display label for a visibility mode.
static const char *visibilityName( int i )
{
    if ( i == demo::firstTest + demo::ReliefTorus )
        return "Z";
    return i < 22 || i >= demo::firstTest    ? "NONE"
           : i == 22                         ? "CLEAR"
           : i == 23                         ? "RAW"
           : visibility == Visibility::Faces ? "FACE"
                                             : "Z";
}

// Read the visibility mode recorded for a result.
static const char *resultVisibility( const std::vector<std::string> &r )
{
    for ( const char *name : { "FACE", "Z", "RAW", "CLEAR", "NONE" } )
        if ( r[7].find( std::string( "; visibility=" ) + name + "-v1" ) != std::string::npos )
            return name;
    if ( r[2] == "Mode validation" )
        return "Z";
    for ( int i = 0; i < testCount; i++ )
        if ( testNameMatches( i, r[2] ) )
            return i < 22 || i >= demo::firstTest ? "NONE" : i == 22 ? "CLEAR" : i == 23 ? "RAW" : "Z";
    return "NONE";
}

// The 2D gradient, 3D stages and advanced 2D sprites have both backends.
static bool rendererSelectable( int i )
{
    return i >= 19 && i < demo::firstTest;
}

// Return the renderer label.
static const char *rendererName( int i )
{
    if ( !graphicsTest( i ) )
        return "N/A";
    if ( rendererSelectable( i ) )
        return integerRenderer ? "INT" : "FPU";
    return "INT";
}

// Read the renderer used for a recorded result.
static const char *resultRenderer( const std::vector<std::string> &r )
{
    if ( r[10] == "0" )
        return "N/A";
    if ( r[7].find( "; renderer=INT-v1" ) != std::string::npos )
        return "INT";
    if ( r[7].find( "; renderer=FPU-v1" ) != std::string::npos )
        return "FPU";
    // Schema-2 history written before this switch used FPU for all sprites/meshes.
    for ( int i = 15; i < graphicsEnd; i++ )
        if ( testNameMatches( i, r[2] ) )
            return i <= 18 || i == 22 || i >= demo::firstTest ? "INT" : "FPU";
    return "FPU";
}

// Render a frame of the selected graphics workload.
static void renderGraphics( Canvas &c, fast::Renderer &integer, int i, unsigned n, float elapsed )
{
    integer.cullBackfaces = backfaceCulling;
    if ( integerRenderer && rendererSelectable( i ) )
    {
        auto pose = AnimationPose::atSeconds( elapsed );
        if ( i >= 22 )
            integer.scene<1>( i - 22, pose, visibility );
        else
            integer.draw2d( i - 15, pose );
    }
    else if ( i < 19 )
        draw2d( c, i - 15, n );
    else if ( i < 22 )
        drawSpriteAt( c, i - 15, elapsed * animationHz );
    else
        scene( c, i - 22, elapsed * animationHz * .04f, visibility, backfaceCulling );
}
static double duration = 5;
static std::string label = "Unspecified hardware / edit run label",
                   message = "Ready. Select a benchmark; ESC cancels a running test.";
static const char *csvPath = "results.csv";
static CsvRows history;
static bool historyLoaded = false;
static int latestRow[testCount];
static std::string latestScore[testCount];
static int latestSize = -1, latestMode = -1;

// Reload saved benchmark results.
static void reloadHistory( )
{
    history = read_results( csvPath );
    historyLoaded = true;
    latestSize = -1;
}

// Encode the current graphics settings as a mode ID.
static int selectedMode( )
{
    return resolution * 6 + depthIndex * 2 + int( fullscreen ) + int( integerRenderer ) * 42 +
           int( visibility == Visibility::Faces ) * 84 + int( backfaceCulling ) * 168;
}

// Update the most recent result for a test and mode.
static void updateLatest( long row, const Record &r )
{
    for ( int i = 0; i < testCount; i++ )
        if ( testNameMatches( i, r[2] ) && r[19] == tests[i].unit )
        {
            if ( graphicsTest( i ) && (atoi( r[10].c_str( ) )!=sizes[resolution][0]||
                                         atoi( r[11].c_str( ) )!=sizes[resolution][1]||
                                         atoi( r[12].c_str( ) )!=depths[depthIndex]||
                                         atoi( r[16].c_str( ) )!=int( fullscreen )) )
                continue;
            if ( graphicsTest( i ) && strcmp( resultRenderer( r ), rendererName( i ) ) )
                continue;
            if ( graphicsTest( i ) && i >= 22 && strcmp( resultVisibility( r ), visibilityName( i ) ) )
                continue;
            if ( graphicsTest( i ) && i >= 23 && strcmp( resultCulling( r ), cullingName( i ) ) )
                continue;
            latestRow[i] = row;
            if ( r[17] == "OK" )
            {
                char b[32];
                snprintf( b, sizeof( b ), "%.5g", atof( r[18].c_str( ) ) );
                latestScore[i] = b;
            }
            else
                latestScore[i] = r[17];
        }
}

// Rebuild the index of the most recent results.
static void refreshLatest( )
{
    int mode = selectedMode( );
    if ( latestSize == (int)history.size( ) && latestMode == mode )
        return;
    for ( int i = 0; i < testCount; i++ )
    {
        latestRow[i] = -1;
        latestScore[i] = "--";
    }
    if ( history.scan( updateLatest ) )
    {
        latestSize = history.size( );
        latestMode = mode;
    }
    else
    {
        latestSize = -1;
        message = "Cannot read history. Press F5 to reload.";
    }
}
static FILE *logfile = 0;
static volatile uint32_t sink = 0;
static unsigned modeChanges = 0;
static int runningTest = -1, groupIndex = 0, groupTotal = 0;
static double runningElapsed = 0, nextProgress = 0;
static unsigned progressDraws = 0;

// Draw the benchmark interface for the current state.
static void drawUI( );

// Check whether the pointer is over the stop control.
static bool stopHit( int x, int y );

// Resize the interface to the current client area.
static bool resizeUI( int w, int h );

// Write a line to the benchmark log.
static void logline( const char *s )
{
    if ( logfile )
    {
        fprintf( logfile, "%s\n", s );
        fflush( logfile );
    }
}

// Check whether the event requires the window to be redrawn.
static bool needsRepaint( const SDL_Event &e )
{
    return e.type == SDL_VIDEOEXPOSE ||
           (e.type==SDL_ACTIVEEVENT&&e.active.gain&&
             (e.active.state&(SDL_APPACTIVE|SDL_APPINPUTFOCUS|SDL_APPMOUSEFOCUS)));
}

// Poll input for a request to stop the benchmark.
static bool pollCancel( )
{
    if ( consoleOnly )
    {
        if ( console_break_requested( ) )
            cancel = true;
        return cancel;
    }
    SDL_Event e;
    while ( SDL_PollEvent( &e ) )
    {
        if ( e.type == SDL_QUIT )
        {
            cancel = true;
            if ( !graphicsTest( runningTest ) )
                quit = true;
        }
        if ( e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE )
            cancel = true;
        if ( runningTest >= 0 && !graphicsTest( runningTest ) )
        {
            if ( e.type == SDL_VIDEORESIZE )
            {
                if ( resizeUI( e.resize.w, e.resize.h ) )
                    drawUI( );
                else
                    quit = cancel = true;
            }
            if ( e.type == SDL_MOUSEBUTTONDOWN && e.button.button == 1 && stopHit( e.button.x, e.button.y ) )
                cancel = true;
            if ( needsRepaint( e ) && !quit )
                drawUI( );
        }
    }
    return cancel;
}

// Switch the SDL display to the requested mode.
static SDL_Surface *setmode( int w, int h, int b, bool full, bool resizable = false )
{
    if ( display && display->w == w && display->h == h && display->format->BitsPerPixel == b &&
         bool( display->flags & SDL_FULLSCREEN ) == full &&
         bool( display->flags & SDL_RESIZABLE ) == resizable )
        return display;
    if ( display && (display->flags&SDL_RESIZABLE) && !resizable )
        uiMaximized = window_remember_size( );
    ++modeChanges;
    framePresenter.invalidate( );
    ui.release( );
    Uint32 flags = SDL_SWSURFACE | (full ? SDL_FULLSCREEN : 0) | (resizable ? SDL_RESIZABLE : 0);
    SDL_Surface *s = SDL_SetVideoMode( w, h, b, flags );
    if ( s && !full && !resizable )
    {
        int clientW, clientH;
        window_client_size( &clientW, &clientH );
        // Intuition can retain the outer dimensions of a just-closed maximized UI.
        // Reapply the mode through the backend's resize path before presentation.
        if ( clientW >= w && clientH >= h && (clientW>w||clientH>h) )
            s = SDL_SetVideoMode( w, h, b, flags );
    }
    display = s;
    if ( s )
    {
        if ( s->format->BytesPerPixel == 4 && s->format->Rloss == 0 && s->format->Gloss == 0 &&
             s->format->Bloss == 0 )
        {
            frame.setFormat( s->format->Rmask, s->format->Gmask, s->format->Bmask );
        }
        else if ( s->format->BytesPerPixel == 2 )
        {
            frame.setFormat( s->format->Rmask, s->format->Gmask, s->format->Bmask, 2 );
        }
        else if ( s->format->BitsPerPixel == 8 )
        {
            frame.setFormat( 0xe0, 0x1c, 0x03, 1 ); // Matches the RGB332 palette below.
        }
        else
        {
            frame.setFormat( );
        }
    }
    if ( s && s->format->BitsPerPixel == 8 )
    {
        SDL_Color pal[256];
        for ( int i = 0; i < 256; i++ )
        {
            pal[i].r = ((i>>5)&7) * 255 / 7;
            pal[i].g = ((i>>2)&7) * 255 / 7;
            pal[i].b = (i&3) * 255 / 3;
            pal[i].unused = 0;
        }
        SDL_SetColors( s, pal, 0, 256 );
    }
    if ( resizable && s )
    {
        // CGX copies LUT8 indices to the Workbench bitmap. The public screen
        // owns the pen numbers, which may differ from the requested RGB332 indices.
        unsigned colors[256];
        bool workbenchPens = s->format->palette && window_read_palette( colors );
        if ( workbenchPens )
        {
            for ( int i = 0; i < 256; i++ )
            {
                auto &c = s->format->palette->colors[i];
                c.r = colors[i] >> 16;
                c.g = colors[i] >> 8;
                c.b = colors[i];
            }
        }
        ui.attach( s );
    }
    return s;
}

// Resize the interface to the current client area.
static bool resizeUI( int w, int h )
{
    if ( !setmode( w, h, uiDepth, false, true ) )
        return false;
    window_size_limits( );
    uiWidth = w;
    uiHeight = h;
    uiMaximized = window_remember_size( );
    return true;
}

// Present the current frame.
static bool show( Canvas &c )
{
    return framePresenter.present( c, display );
}

// Open the benchmark interface.
static bool openUI( )
{
    bool opening = !display || !(display->flags&SDL_RESIZABLE);
    if ( opening )
        window_prepare_zoom( uiMaximized );
    if ( !setmode( uiWidth, uiHeight, uiDepth, false, true ) )
        return false;
    if ( opening )
    {
        window_size_limits( );
        if ( uiMaximized && !window_maximize( ) )
            return false;
        int w, h;
        window_client_size( &w, &h );
        if ( !resizeUI( w, h ) )
            return false;
    }
    SDL_WM_SetCaption( "DruidFire " DRUIDFIRE_VERSION " - Amiga 68k Benchmark Suite", 0 );
    // A newly created/restored window has no valid UI pixels yet. Do not wait
    // for a mouse action or for a backend-dependent expose notification.
    drawUI( );
    return true;
}

// Restore the previous display configuration.
static bool restore( )
{
    framePresenter.invalidate( );
    frame.release( );
    if ( openUI( ) )
        return true;
    // A failed mode switch can leave the driver holding a partially opened screen.
    // Start again with the minimum client, including when restoring a maximized UI.
    logline( "Retrying UI at 280x180 after video/allocation failure" );
    ui.release( );
    display = nullptr;
    SDL_QuitSubSystem( SDL_INIT_VIDEO );
    if ( SDL_InitSubSystem( SDL_INIT_VIDEO ) < 0 )
        return false;
    SDL_EnableUNICODE( 1 );
    SDL_EnableKeyRepeat( SDL_DEFAULT_REPEAT_DELAY, SDL_DEFAULT_REPEAT_INTERVAL );
    uiMaximized = false;
    uiWidth = 280;
    uiHeight = 180;
    return openUI( );
}
struct DisplayScope {
    bool restoreOnExit;

    // Restore the previous display when the scope ends.
    ~DisplayScope( )
    {
        if ( restoreOnExit && !restore( ) )
        {
            logline( "ERROR: unable to restore UI video mode" );
            quit = true;
        }
    }
};
struct BenchmarkFrameScope {

    // Release the benchmark frame at the end of the run.
    ~BenchmarkFrameScope( )
    {
        framePresenter.invalidate( );
        frame.release( );
    }
};
#include "result-library.h"
#include "requirements.h"
#include "ui-draw.h"

// Initialize a result with the current test and system settings.
static Result baseResult( int i )
{
    Result r;
    r.stamp = timestamp( );
    r.test = tests[i].name;
    r.category = tests[i].category;
    r.unit = tests[i].unit;
    r.label = label;
    r.cpu = hw.cpu;
    r.flags = hw.cpu_flags;
    r.cache_flags = hw.cache_flags;
    r.graphics = hw.graphics;
    r.audio = hw.audio;
    r.target = BENCH_TARGET
        "; GCC " __VERSION__ "; O2; hard-float; no LTO; SDL12-RTG; native32; static-pixel-layout"
        "; DruidFire " DRUIDFIRE_VERSION " build " AB_STRING( DRUIDFIRE_BUILD ) " (" DRUIDFIRE_REVISION ")";
    r.target += "; " + std::string( hw.system ) + "; Chip RAM " + number( hw.chip_kib ) +
                " KiB; Fast RAM " + number( hw.fast_kib ) + " KiB";
    if ( graphicsTest( i ) )
    {
        if ( consoleOnly )
        {
            r.test += " (offscreen)";
            r.target += "; output=offscreen";
        }
        r.target += "; texture-layout=native-v1";
        r.rw = sizes[resolution][0];
        r.rh = sizes[resolution][1];
        r.rb = depths[depthIndex];
        r.fullscreen = fullscreen;
        if ( consoleOnly && i == firstVisual + vis::Geiss )
            r.rb = 8;
        r.target += std::string( "; renderer=" ) + rendererName( i ) +
                    "-v1; visibility=" + visibilityName( i ) + "-v1; cull=" + cullingName( i ) + "-v1";
        if ( i == 30 )
        {
            r.target += "; background=cubemap128-v1";
            if ( integerRenderer )
                r.target += "; cubemap=INT-v2";
        }
        if ( integerRenderer && i >= 19 && i <= 21 )
            r.target += "; sprite=INT-v2";
        if ( i >= firstVisual )
            r.target += i >= firstVisual + vis::Milk1 ? "; visualizer=CPU-v2" : "; visualizer=CPU-v1";
        if ( i >= demo::firstTest && i < firstVisual && demo::rendererVersion > 1 )
            r.target += "; demo=INT-v" + number( demo::rendererVersion );
    }
    return r;
}

// Store the completed benchmark result.
static bool record( Result &r )
{
    if ( !historyLoaded )
        reloadHistory( );
    if ( cancel && r.status == "OK" )
        r.status = "CANCELLED";
    long offset, end;
    if ( !append_result( csvPath, r, &offset, &end ) )
    {
        message = "ERROR: could not append results CSV (disk full, read-only or incompatible header).";
        logline( message.c_str( ) );
        return false;
    }
    char summary[256];
    snprintf( summary, sizeof( summary ), "%s: %s %.5g %s / %.3f s / %dx%dx%d", r.status.c_str( ),
               r.test.c_str( ), r.value, r.unit.c_str( ), r.seconds, r.aw, r.ah, r.ab );
    logline( summary );
    message = summary;
    // Another writer may have appended since our last scan, including between groups.
    if ( history.path != csvPath ||
         offset != (history.end ? history.end : long( strlen( result_header( ) ) )) )
        reloadHistory( );
    else
    {
        if ( latestSize == (int)history.size( ) && latestMode == selectedMode( ) )
        {
            updateLatest( offset, fields( r ) );
            ++latestSize;
        }
        ++history.count;
        history.end = end;
    }
    sessionRows.path = csvPath;
    sessionRows.session = true;
    sessionRows.sessionOffsets.push_back( offset );
    ++sessionRows.count;
    comparisonDirty = true;
    return true;
}

// Report the current benchmark progress.
static void progress( int i )
{
    message = std::string( "Running: " ) + tests[i].name + ". ESC to cancel.";
    drawUI( );
    nextProgress = bench_now( ) + .25;
}

// Update the progress display for the active workload.
static void updateProgress( double elapsed )
{
    runningElapsed = elapsed;
    if ( bench_now( ) >= nextProgress )
    {
        drawUI( );
        nextProgress = bench_now( ) + .25;
    }
}
struct RunningScope {

    // Clear the active benchmark state.
    ~RunningScope( )
    {
        runningTest = -1;
    }
};
static volatile unsigned audioCalls = 0, audioFrames = 0, audioLate = 0;
static unsigned audioPhase = 0;
static double audioMax = 0, audioLast = 0, audioPeriod = 0;

// Supply the next block of benchmark audio.
static void callback( void *, Uint8 *stream, int len )
{
    double start = bench_now( );
    Sint16 *p = (Sint16 *)stream;
    for ( int i = 0; i < len / 4; i++ )
    {
        Sint16 v = (audioPhase++%100<50) ? 650 : -650;
        p[i * 2] = v;
        p[i * 2 + 1] = v;
    }
    audioCalls++;
    audioFrames += len / 4;
    double spent = bench_now( ) - start;
    if ( spent > audioMax )
        audioMax = spent;
    if ( audioLast > 0 && start - audioLast > audioPeriod * 1.5 )
        audioLate++;
    audioLast = start;
}

// Measure the selected visualizer workload.
static void runVisualizer( int id, Result &r )
{
    vis::Scene scene( r.rw, r.rh, vis::Effect( id - firstVisual ) );
    if ( !scene.prepare( ) )
    {
        r.status = "SKIPPED";
        r.detail = "Visualizer working buffers could not be allocated";
        return;
    }
    std::unique_ptr<SDL_Surface, decltype( &SDL_FreeSurface )> src(
        consoleOnly ? nullptr : vis::sourceSurface( scene ), SDL_FreeSurface );
    if ( !consoleOnly && !src )
    {
        r.status = "SKIPPED";
        r.detail = SDL_GetError( );
        return;
    }
    if ( !consoleOnly )
        SDL_WM_SetCaption( tests[id].name, nullptr );
    auto present = [&]( )
    {
        if ( consoleOnly )
            return true;
        src->pixels = scene.pixels( );
        if ( SDL_BlitSurface( src.get( ), nullptr, display, nullptr ) < 0 )
            return false;
        SDL_UpdateRect( display, 0, 0, 0, 0 );
        return true;
    };
    unsigned frameNumber = 0;
    for ( ; frameNumber < 8; ++frameNumber )
    {
        scene.render( frameNumber );
        if ( !present( ) )
        {
            r.status = "SKIPPED";
            r.detail = SDL_GetError( );
            return;
        }
        if ( pollCancel( ) )
        {
            r.status = "CANCELLED";
            return;
        }
    }
    double start = bench_now( ), end = start, raster = 0, upload = 0;
    do
    {
        double a = bench_now( );
        scene.render( frameNumber++ );
        double b = bench_now( );
        if ( !present( ) )
        {
            r.status = "ERROR";
            r.detail = SDL_GetError( );
            return;
        }
        raster += b - a;
        if ( !consoleOnly )
            upload += bench_now( ) - b;
        pollCancel( );
        end = bench_now( );
    }
    while ( !cancel && end - start < duration );
    r.iterations = frameNumber - 8;
    r.seconds = end - start;
    r.value = r.seconds > 0 ? r.iterations / r.seconds : 0;
    r.render = 1000 * raster / r.iterations;
    r.present = 1000 * upload / r.iterations;
    unsigned hash = 2166136261u;
    const auto *pixels = static_cast<const Uint8 *>( scene.pixels( ) );
    int byteCount = r.rw * r.rh * (scene.effect == vis::Geiss ? 1 : 4);
    for ( int i = 0; i < byteCount; i++ )
        hash = (hash^pixels[i]) * 16777619u;
    r.checksum = hash;
    r.detail = tests[id].description;
    if ( cancel )
        r.status = "CANCELLED";
}

// Execute the selected workload and collect its measurements.
static Result executeTest( int i, bool keepDisplay )
{
    RunningScope runningScope;
    runningTest = i;
    runningElapsed = 0;
    DisplayScope displayScope = { graphicsTest( i ) && !keepDisplay };
    Result r = baseResult( i );
    if ( !consoleOnly && !graphicsTest( i ) )
        progress( i );
    double elapsed = 0, iterations = 0;
    uint32_t check = 0;
    if ( graphicsTest( i ) )
    {
        BenchmarkFrameScope frameScope;
        if ( consoleOnly )
        {
            frame.setFormat( );
            r.aw = r.rw;
            r.ah = r.rh;
            r.ab = r.rb;
        }
        else
        {
            if ( !setmode( r.rw, r.rh, r.rb, fullscreen ) )
            {
                r.status = "SKIPPED";
                r.detail = SDL_GetError( );
                rememberFailure( screenFailure, r.detail );
                return r;
            }
            r.aw = display->w;
            r.ah = display->h;
            r.ab = display->format->BitsPerPixel;
            if ( r.aw != r.rw || r.ah != r.rh || r.ab != r.rb ||
                 bool( display->flags & SDL_FULLSCREEN ) != fullscreen )
            {
                r.status = "SKIPPED";
                r.detail = "Driver substituted requested dimensions/depth/fullscreen";
                rememberFailure( screenFailure, r.detail );
                return r;
            }
        }
        bool isDemo = i >= demo::firstTest && i < firstVisual;
        if ( i == demo::firstTest + demo::SineScroller && demo::rendererVersion >= 4 )
            r.target += "; scroller=INT-v2";
        if ( i >= 19 && !isDemo )
            r.target += "; animation=PAL50-v1";
        if ( !consoleOnly && (isDemo||i>=firstVisual) )
        {
            int clientW, clientH;
            window_client_size( &clientW, &clientH );
            if ( clientW != r.rw || clientH != r.rh )
            {
                r.aw = clientW;
                r.ah = clientH;
                r.status = "SKIPPED";
                r.detail = "Native client " + number( clientW ) + "x" + number( clientH ) +
                           " cannot show the requested frame";
                rememberFailure( clientFailure, r.detail );
                return r;
            }
        }
        std::string reason = unavailable( i, SetupResources( ) );
        if ( !reason.empty( ) )
        {
            r.status = "SKIPPED";
            r.detail = reason;
            return r;
        }
        if ( i >= firstVisual )
        {
            runVisualizer( i, r );
            return r;
        }
        demo::Effect effect = isDemo ? demo::Effect( i - demo::firstTest ) : demo::CopperBars;
        // Both renderers clear depth in the gradient and raw tetrahedron workloads.
        bool needDepth =
            isDemo ? effect == demo::ReliefTorus : i >= 22 && (i<24||visibility==Visibility::ZBuffer);
        if ( !frame.resize( r.rw, r.rh, needDepth ) )
        {
            r.status = "SKIPPED";
            r.detail = "Framebuffer allocation failed";
            return r;
        }
        demo::Effects effects( frame );
        if ( isDemo && !effects.prepare( effect ) )
        {
            r.status = "SKIPPED";
            r.detail = "Demo effect allocation failed";
            return r;
        }
#ifdef DEMO_BASELINE
        demo::ArchivedDotSweep sweep( isDemo && demo::dotTest( effect ) );
#endif
        DemoWindow565 upload;
        DemoSurface32 surface( frame );
        if ( !consoleOnly && isDemo && demo::rendererVersion >= 2 )
        {
            surface.attach( display );
            upload.prepare( display );
        }
        auto presentFrame = [&]( )
        {
            return consoleOnly || surface.present( ) || upload.present( frame, display ) || show( frame );
        };
        fast::Renderer integer( frame, needDepth );
        char caption[160];
        if ( isDemo )
            snprintf( caption, sizeof( caption ), "%s [Demo Scene Effects]", tests[i].name );
        else
            snprintf( caption, sizeof( caption ), "%s [%s / %s / BFC %s | FPS: --]", tests[i].name,
                       rendererName( i ), visibilityName( i ),
                       backfaceCulling && cullingSelectable( i ) ? "ON" : "OFF" );
        if ( !consoleOnly )
            SDL_WM_SetCaption( caption, 0 );
        if ( !isDemo && ((i>=19&&i<=21)||(!integerRenderer&&i>=25)) &&
             !frame.prepareTexture( ) )
        {
            r.status = "SKIPPED";
            r.detail = "Native texture allocation failed";
            return r;
        }
        if ( i == 30 && !frame.prepareCube( ) )
        {
            r.status = "SKIPPED";
            r.detail = "Cubemap allocation failed";
            return r;
        }
        frame.gradient( );
        double start = bench_now( ), renderTime = 0, presentTime = 0;
        unsigned n = 0;
        // Warm up conversion tables and cache before starting the timed sample.
        if ( !presentFrame( ) )
        {
            r.status = "ERROR";
            r.detail = SDL_GetError( );
            return r;
        }
        if ( setupProbe )
        {
            MemorySnapshot m;
            memory_snapshot( &m );
            fprintf( logfile, "LIVE %dx%dx%d full=%d free_fast=%u largest_fast=%u free_chip=%u\n", r.rw,
                      r.rh, r.rb, r.fullscreen, m.fast, m.fast_largest, m.chip );
        }
        start = bench_now( );
        double fpsStart = start;
        unsigned fpsFrames = 0;
        do
        {
            double a = bench_now( );
            float animationSeconds = n ? static_cast<float>( a - start ) : 0.0f;
            if ( isDemo )
                effects.drawTimed( effect, animationSeconds );
            else
                renderGraphics( frame, integer, i, n, animationSeconds );
            double b = bench_now( );
            if ( !presentFrame( ) )
            {
                r.status = "ERROR";
                r.detail = SDL_GetError( );
                break;
            }
            double c = bench_now( );
            renderTime += b - a;
            if ( !consoleOnly )
                presentTime += c - b;
#ifdef DEMO_BASELINE
            sweep.sample( n, c - a );
#endif
            n++;
            if ( pollCancel( ) )
                break;
            double now = bench_now( );
            if ( !consoleOnly && now - fpsStart >= 1.0 )
            {
                // Completed frames over the latest interval, including presentation and polling.
                double fps = (n-fpsFrames) / (now-fpsStart);
                if ( isDemo )
                    snprintf( caption, sizeof( caption ), "%s [Demo Scene Effects | FPS: %.0f]",
                               tests[i].name, fps );
                else
                    snprintf( caption, sizeof( caption ), "%s [%s / %s / BFC %s | FPS: %.0f]",
                               tests[i].name, rendererName( i ), visibilityName( i ),
                               backfaceCulling && cullingSelectable( i ) ? "ON" : "OFF", fps );
                SDL_WM_SetCaption( caption, 0 );
                fpsStart = now;
                fpsFrames = n;
            }
        }
        while (
#ifdef DEMO_BASELINE
            sweep.active ? n < demo::rotationFrames * demo::dotLevels :
#endif
                         bench_now( ) - start < duration );
        elapsed = bench_now( ) - start;
        iterations = n;
        r.value = n / elapsed;
        r.render = n ? 1000 * renderTime / n : 0;
        r.present = n ? 1000 * presentTime / n : 0;
        r.checksum = frame.checksum( );
        if ( r.status == "OK" )
        {
            r.detail = std::string( "Renderer " ) + rendererName( i ) + "; visibility " +
                       visibilityName( i ) + "; cull " + cullingName( i );
            if ( consoleOnly )
                r.detail += "; offscreen CPU raster";
            else
                r.detail += surface.active( ) ? "; CPU raster directly on SDL software surface + RTG"
                                              : "; CPU raster in target pixel format + surface copy + CGX";
            if ( !consoleOnly )
                r.detail += "; fps includes polling; render/present separate";
            if ( isDemo && demo::dotTest( effect ) )
                r.detail += "; 8192 moving points";
#ifdef DEMO_BASELINE
            if ( sweep.active )
                sweep.score( r, n );
#endif
        }
        if ( surface.active( ) )
            r.target += "; upload=SDL-direct32-v1";
        if ( upload.active( ) )
            r.target += "; upload=RGB565-CGX-v1";
        if ( testing && i == 29 && r.rb == 32 )
        {
            SDL_Surface *s = SDL_CreateRGBSurfaceFrom( frame.p, frame.w, frame.h, 32, frame.w * 4,
                                                        frame.rmask, frame.gmask, frame.bmask, 0 );
            if ( s )
            {
                SDL_SaveBMP( s, "scene-preview.bmp" );
                SDL_FreeSurface( s );
            }
        }
    }
    else if ( i == 14 )
    {
        struct AudioScope {

            // Stop playback and close the audio device.
            ~AudioScope( )
            {
                SDL_CloseAudio( );
            }
        } audioScope;
        SDL_AudioSpec wanted = {}, actual = {};
        wanted.freq = 22050;
        wanted.format = AUDIO_S16SYS;
        wanted.channels = 2;
        wanted.samples = 1024;
        wanted.callback = callback;
        if ( SDL_OpenAudio( &wanted, &actual ) < 0 )
        {
            r.status = "SKIPPED";
            r.detail = SDL_GetError( );
            return r;
        }
        if ( actual.format != AUDIO_S16SYS || actual.channels != 2 )
        {
            r.status = "SKIPPED";
            r.detail = "AHI/SDL did not provide native 16-bit stereo";
            return r;
        }
        audioCalls = audioFrames = audioLate = audioPhase = 0;
        audioMax = audioLast = 0;
        audioPeriod = double( actual.samples ) / actual.freq;
        double start = bench_now( );
        SDL_PauseAudio( 0 );
        do
        {
            SDL_Delay( 10 );
            if ( pollCancel( ) )
                break;
        }
        while ( bench_now( ) - start < std::max( duration, testing ? .6 : 2.0 ) );
        SDL_PauseAudio( 1 );
        elapsed = bench_now( ) - start;
        SDL_LockAudio( );
        iterations = audioFrames;
        unsigned calls = audioCalls, late = audioLate;
        double maxms = audioMax * 1000;
        SDL_UnlockAudio( );
        r.value = iterations / elapsed;
        char s[250];
        snprintf(
            s, sizeof( s ),
            "%d Hz; stereo S16; %u frames/buffer; %u callbacks; max CPU %.4f ms; %u late gaps (>1.5 periods), not dropout count",
            actual.freq, actual.samples, calls, maxms, late );
        r.detail = s;
        if ( !calls )
        {
            r.status = "ERROR";
            r.detail = "Audio opened but no callbacks arrived";
        }
    }
    else
    {
        bool whetstone = i == whetSingle || i == whetDouble;
        uint32_t *mem = 0, *dest = 0;
        unsigned words = 0, pos = 0;
        int16_t mix[2048];
        int runs = 500;
        if ( i >= 4 && i <= 9 )
        {
            unsigned bytes[] = { 1024, 4096, 16384, 65536, 262144, 4194304 };
            words = bytes[i - 4] / 4;
            mem = (uint32_t *)allocateRenderMemory( words * 4 );
            dest = (uint32_t *)allocateRenderMemory( words * 4 );
            if ( mem && dest )
            {
                for ( unsigned j = 0; j < words; j++ )
                    dest[j] = j;
                uint32_t seed = 12345;
                for ( unsigned j = words - 1; j > 0; j-- )
                {
                    seed = seed * 1664525U + 1013904223U;
                    std::swap( dest[j], dest[seed % (j+1)] );
                }
                for ( unsigned j = 0; j < words; j++ )
                    mem[dest[j]] = dest[(j+1) % words];
                pos = pointer_walk( mem, words, 0 );
            }
        }
        if ( i == 10 )
        {
            words = 1048576;
            mem = (uint32_t *)allocateRenderMemory( words * 4 );
            dest = (uint32_t *)allocateRenderMemory( words * 4 );
            if ( mem && dest )
                for ( unsigned j = 0; j < words; j++ )
                    mem[j] = j * 17U + 3;
        }
        if ( i >= 4 && i <= 10 && (!mem||!dest) )
        {
            freeRenderMemory( mem );
            freeRenderMemory( dest );
            r.status = "SKIPPED";
            r.detail = "Working-set allocation failed";
            return r;
        }
        if ( i >= 4 && i <= 9 )
        {
            freeRenderMemory( dest );
            dest = nullptr;
        }
        if ( i >= 11 && i <= 13 )
            mixer_init( );
        do
        {
            double start = bench_now( ), seconds = 0;
            bool ok = true;
            double count = 0;
            if ( i == 0 )
            {
                ok = dhry_run( runs, &seconds );
                count = runs;
                if ( seconds < .025 && runs < 2000000 )
                    runs *= 2;
            }
            else if ( whetstone )
            {
                double checksum = 0;
                ok = (i == whetSingle ? whet_run_single : whet_run)( 1, &seconds, &checksum );
                count = 1;
                check ^= (uint32_t)(fabs( checksum )*10000);
            }
            else if ( i == 2 || i == 3 )
            {
                check ^= integer_chain( 4096, i == 3 );
                count = 4096 * 4;
            }
            else if ( i >= 4 && i <= 9 )
            {
                pos = pointer_walk( mem, 65536, pos );
                check = pos;
                count = 65536;
            }
            else if ( i == 10 )
            {
                copy_block( dest, mem, words * 4 );
                count = words * 4;
            }
            else
            {
                check ^= mix_block( mix, 1024, i == 11 ? 1 : i == 12 ? 8 : 32 );
                count = 1024;
            }
            if ( i != 0 && !whetstone )
                seconds = bench_now( ) - start;
            elapsed += seconds;
            iterations += count;
            if ( !ok || seconds < 0 )
            {
                r.status = "ERROR";
                r.detail = "Benchmark validation failed";
                break;
            }
            // UI work stays outside the timed workload batches.
            sink = check;
            if ( pollCancel( ) )
                break;
            if ( !consoleOnly )
                updateProgress( elapsed );
        }
        while ( elapsed < duration );
        if ( i == 10 )
        {
            if ( memcmp( mem, dest, words * 4 ) != 0 )
            {
                r.status = "ERROR";
                r.detail = "Memcpy verification failed";
            }
            check = dest[words - 1];
        }
        freeRenderMemory( mem );
        freeRenderMemory( dest );
        r.checksum = check;
        if ( elapsed > 0 )
        {
            if ( i == 0 )
                r.value = iterations / elapsed / 1757;
            else if ( whetstone )
                r.value = iterations * 10 / elapsed;
            else if ( i <= 3 )
                r.value = iterations / elapsed / 1e6;
            else if ( i <= 9 )
                r.value = elapsed * 1e9 / iterations;
            else if ( i == 10 )
                r.value = iterations / elapsed / 1048576;
            else
                r.value = iterations / elapsed / 1000;
        }
        if ( r.detail.empty( ) )
        {
            if ( whetstone )
            {
                r.detail = i == whetSingle ? "Longbottom SP" : "Longbottom DP";
                r.detail +=
                    "; x100=100; N1/10 weighted time; O2 no-inline no-IPA no-loop-opt no-DCE no-builtin";
            }
            else
                r.detail = tests[i].description;
        }
    }
    r.seconds = elapsed;
    r.iterations = iterations;
    if ( cancel && r.status == "OK" )
        r.status = "CANCELLED";
    return r;
}

// Run one benchmark with the current settings.
static Result runTest( int id, bool keepDisplay = false )
{
    std::string reason = unavailable( id, SetupResources( ) );
    if ( !reason.empty( ) )
    {
        Result r = baseResult( id );
        r.status = "SKIPPED";
        r.detail = reason;
        return r;
    }
    Result r = executeTest( id, keepDisplay );
    if ( r.status == "SKIPPED" && unavailable( id, SetupResources( ) ).empty( ) )
        rememberFailure( id, r.detail );
    return r;
}

// Return the test selected in the interface.
static bool chosenTest( int type, int i )
{
    return type == -1 || (type==-2&&i==selected) || (type==0&&(i<4||i==whetSingle)) ||
           (type==1&&i>=4&&i<=10) || (type==2&&i>=11&&i<=14) ||
           (type==3&&i>=15&&i<=22) || (type==4&&i>=23&&i<demo::firstTest) ||
           (type==5&&graphicsTest( i )) || (type==6&&i>=demo::firstTest&&i<firstVisual) ||
           (type==7&&i>=firstVisual&&i<graphicsEnd);
}

// Run the tests in the selected group.
static void runGroup( int type, bool sweep = false )
{
    cancel = false;
    int oldres = resolution, olddepth = depthIndex;
    bool oldfull = fullscreen;
    bool ok = true;
    int skipped = 0;
    groupIndex = groupTotal = 0;
    for ( int i = 0; i < testCount; i++ )
        if ( chosenTest( type, i ) )
            ++groupTotal;
    groupTotal *= sweep ? 42 : 1;
    for ( int pass = 0; pass < (sweep ? 42 : 1) && !cancel && !quit && ok; pass++ )
    {
        if ( sweep )
        {
            resolution = pass / 6;
            depthIndex = pass % 3;
            fullscreen = (pass/3) % 2;
        }
        for ( int row = 0; row < testCount && !cancel && !quit && ok; row++ )
        {
            int i = testAtRow( row );
            if ( chosenTest( type, i ) )
            {
                ++groupIndex;
                Result r = runTest( i, true );
                if ( r.status == "SKIPPED" )
                    ++skipped;
                ok = record( r );
            }
        }
    }
    groupIndex = groupTotal = 0;
    resolution = oldres;
    depthIndex = olddepth;
    fullscreen = oldfull;
    if ( !restore( ) )
    {
        quit = true;
        logline( "ERROR: unable to restore UI video mode" );
        return;
    }
    comparisonDirty = true;
    if ( ok && skipped )
        message = number( skipped ) + " skipped. See requirements or result details.";
    if ( cancel )
        message = "Stopped. Completed records retained; interrupted test marked CANCELLED.";
    drawUI( );
}
#include "../tests/csv-fixture.h"
#include "../tests/demo-display.h"

// Exercise the display modes and check the resulting output.
static bool displayTest( )
{
    duration = .12;
    resolution = 0;
    depthIndex = 2;
    tab = TabBenchmarks;
    for ( int full = 0; full < 2; full++ )
    {
        fullscreen = full;
        unsigned changes = modeChanges;
        size_t before = read_results( csvPath ).size( );
        runGroup( 5 );
        auto rows = testRows( read_results( csvPath ) );
        if ( quit || cancel || modeChanges - changes != 2 || rows.size( ) != before + graphicsEnd - 15 )
        {
            logline( "FAIL: series recreated its screen between tests" );
            return false;
        }
        for ( size_t i = before; i < rows.size( ); i++ )
            if ( rows[i][17] != "OK" || rows[i][13] != "320" || rows[i][14] != "256" ||
                 rows[i][15] != "32" )
            {
                logline( "FAIL: grouped graphics result" );
                return false;
            }
        char summary[128];
        snprintf( summary, sizeof( summary ), "PASS: %s %d tests, one benchmark screen/window + one return",
                   full ? "fullscreen" : "windowed", graphicsEnd - 15 );
        logline( summary );
    }
    if ( !demoDisplayTest( ) )
    {
        logline( "FAIL: demo group, pixel formats or animation" );
        return false;
    }
    logline( "PASS: Demo group, all animated effects at 8/16/32-bit and preview sheet" );
    fullscreen = false;
    unsigned changes = modeChanges;
    SDL_Event escape = {};
    escape.type = SDL_KEYDOWN;
    escape.key.keysym.sym = SDLK_ESCAPE;
    SDL_PushEvent( &escape );
    runGroup( 5 );
    auto rows = testRows( read_results( csvPath ) );
    if ( !cancel || rows.back( )[17] != "CANCELLED" || modeChanges - changes != 2 || !display ||
         display->w != uiWidth || display->h != uiHeight )
    {
        logline( "FAIL: grouped cancellation" );
        return false;
    }
    cancel = false;
    logline( "PASS: grouped cancellation returns to UI once" );
    return true;
}

// Handle an interface action.
static void action( int id )
{
    if ( id >= 1000 )
    {
        int row = id - 1000;
        if ( filterMenu >= 0 )
        {
            if ( row >= (int)filterOptions.size( ) )
                return;
            if ( filterMenu == Group && filters[Group] != filterOptions[row] )
                filters[TestName].clear( );
            filters[filterMenu] = filterOptions[row];
            resetResultView( );
            message = "Results filtered.";
            return;
        }
        if ( picker != SetPicker::Closed )
        {
            if ( row < (int)setFiles.size( ) + pickerFileOffset( ) )
                chooseSet( row );
            return;
        }
        if ( row >= (int)comparisons.size( ) )
            return;
        resultSelection = row;
        const auto &pair = comparisons[row];
        const auto &r = pair.a >= 0 ? primaryRows( ).readAt( pair.a ) : referenceSet.rows.readAt( pair.b );
        if ( r.empty( ) )
        {
            message = "Result file changed or unavailable. Reload it.";
            return;
        }
        message = r[17] == "SKIPPED" ? r[2] + " | " + r[25]
                                     : r[2] + " | " + resultMode( r ) + " | " + r[19] + " | " + r[1];
        return;
    }
    if ( id >= 300 && id < 300 + testCount )
    {
        selected = id - 300;
        SetupResources setup;
        message = unavailable( selected, setup );
        scroll = std::max( scroll, rowForTest( selected ) - visibleRows( ) + 1 );
        if ( message.empty( ) )
            message = requirementText( selected, setup );
        return;
    }
    if ( id >= tabButtonBase && id < tabButtonBase + TabCount )
    {
        if ( tab == TabResults && id != tabButtonBase + TabResults )
        {
            std::vector<ComparisonRow>( ).swap( comparisons );
            bestPerformance.clear( );
            comparisonDirty = true;
        }
        tabScroll[tab] = (filterMenu>=0||picker!=SetPicker::Closed) ? 0 : scroll;
        tab = id - tabButtonBase;
        scroll = tabScroll[tab];
        scrollbar.dragging = false;
        editingLabel = false;
        namingSet = false;
        picker = SetPicker::Closed;
        filterMenu = -1;
        return;
    }
    if ( id == 200 )
    {
        rejected.clear( );
        hardware_read( &hw );
        message = "Hardware information refreshed.";
    }
    if ( id == 201 )
        resolution = (resolution+1) % 7;
    if ( id == 202 )
        depthIndex = (depthIndex+1) % 3;
    if ( id == 203 )
        fullscreen = !fullscreen;
    if ( id == 204 )
    {
        static constexpr int seconds[] = { 1, 3, 5, 10, 15, 30, 60 };
        auto next = std::upper_bound( std::begin( seconds ), std::end( seconds ), duration );
        duration = next == std::end( seconds ) ? seconds[0] : *next;
    }
    if ( id == 205 )
    {
        auto reason = unavailable( selected, SetupResources( ) );
        if ( reason.empty( ) )
            runGroup( -2 );
        else
            message = reason;
    }
    if ( id == 206 )
        runGroup( -1 );
    if ( id == 207 )
    {
        editingLabel = !editingLabel;
        if ( editingLabel )
            label.clear( );
    }
    if ( id == 217 )
    {
        backfaceCulling = !backfaceCulling;
        message = backfaceCulling ? "BFC ON: opaque back faces skipped; alpha remains two-sided."
                                  : "BFC OFF: all faces retained.";
    }
    if ( id == 209 )
    {
        visibility = visibility == Visibility::ZBuffer ? Visibility::Faces : Visibility::ZBuffer;
        message = visibility == Visibility::Faces
                      ? "FACE: global far-to-near sort; approximate at intersections."
                      : "Z: per-pixel depth; alpha sorted, no alpha Z writes.";
    }
    if ( id == 208 )
    {
        integerRenderer = !integerRenderer;
        message = std::string( "Renderer " ) + (integerRenderer ? "INT" : "FPU") +
                  ": 3D + 2D gradient/alpha/rotate/scale.";
    }
    if ( id >= 210 && id <= 214 )
        runGroup( id - 210 );
    if ( id == 215 )
    {
        if ( !graphicsTest( selected ) )
            message = "Select a graphics test for the mode sweep.";
        else
            runGroup( -2, true );
    }
    if ( id == 218 )
        runGroup( 6 );
    if ( id == 219 )
        runGroup( 7 );
    if ( id == 221 || id == 222 )
    {
        auto next = id == 221 ? SetPicker::Load : SetPicker::Compare;
        namingSet = false;
        filterMenu = -1;
        if ( picker == next )
        {
            picker = SetPicker::Closed;
            scroll = 0;
            return;
        }
        if ( !scanSets( ) )
        {
            message = "Cannot open Results drawer.";
            return;
        }
        picker = next;
        scroll = 0;
        message = "Choose a CSV from the Results drawer.";
        return;
    }
    if ( id == 223 )
    {
        picker = SetPicker::Closed;
        filterMenu = -1;
        if ( namingSet )
        {
            saveSet( );
            return;
        }
        if ( primaryRows( ).empty( ) )
        {
            message = "No measurements to save.";
            return;
        }
        namingSet = true;
        saveName.clear( );
        message = "Type a set name and press Enter.";
        return;
    }
    if ( id >= 224 && id < 224 + FieldCount )
    {
        openFilter( id - 224 );
        return;
    }
    if ( id == 238 || id == 239 )
    {
        clearFilters( );
        namingSet = false;
        if ( id == 238 )
        {
            auto row = fields( baseResult( selected ) );
            for ( int f = 0; f < FieldCount; f++ )
                filters[f] = filterValue( row, f );
            message = "Showing the selected benchmark and its configuration.";
        }
        else
            message = "Showing all configurations.";
    }
}

// Dispatch an SDL event to the interface.
static bool uiEvent( const SDL_Event &e )
{
    if ( e.type == SDL_QUIT )
    {
        quit = true;
        return false;
    }
    if ( e.type == SDL_VIDEORESIZE )
    {
        if ( !resizeUI( e.resize.w, e.resize.h ) )
        {
            quit = true;
            logline( "FAIL: UI resize" );
            return false;
        }
        scrollbar.dragging = false;
        return true;
    }
    if ( e.type == SDL_ACTIVEEVENT && !e.active.gain && hoveredTest >= 0 )
    {
        hoveredTest = -1;
        return true;
    }
    if ( needsRepaint( e ) )
        return true;
    if ( e.type == SDL_MOUSEMOTION )
    {
        if ( scrollbar.dragging && !(e.motion.state&SDL_BUTTON( 1 )) )
        {
            scrollbar.dragging = false;
            return true;
        }
        if ( scrollbar.move( e.motion.y ) )
        {
            hoveredTest = -1;
            scroll = scrollbar.value;
            return true;
        }
        int next = -1;
        if ( tab == TabBenchmarks && !scrollbar.dragging )
            for ( const auto &b : buttons )
                if ( b.id >= 300 && b.id < 300 + testCount && e.motion.x >= b.x && e.motion.x < b.x + b.w &&
                     e.motion.y >= b.y && e.motion.y < b.y + b.h )
                {
                    next = b.id - 300;
                    break;
                }
        if ( hoveredTest != next )
        {
            hoveredTest = next;
            return true;
        }
        return false;
    }
    if ( e.type == SDL_MOUSEBUTTONUP && e.button.button == 1 )
    {
        bool was = scrollbar.dragging;
        scrollbar.dragging = false;
        return was;
    }
    if ( e.type == SDL_MOUSEBUTTONDOWN )
    {
        if ( e.button.button == 4 || e.button.button == 5 )
        {
            hoveredTest = -1;
            int old = scroll;
            scroll += e.button.button == 4 ? -3 : 3;
            clampScroll( );
            return old != scroll;
        }
        if ( e.button.button == 1 )
        {
            if ( scrollbar.press( e.button.x, e.button.y ) )
            {
                scroll = scrollbar.value;
                return true;
            }
            hoveredTest = -1;
            auto copy = buttons;
            for ( auto &b : copy )
                if ( e.button.x >= b.x && e.button.x < b.x + b.w && e.button.y >= b.y &&
                     e.button.y < b.y + b.h )
                {
                    action( b.id );
                    return true;
                }
        }
        return false;
    }
    if ( e.type == SDL_KEYDOWN )
    {
        hoveredTest = -1;
        SDLKey k = e.key.keysym.sym;
        if ( tab == TabResults && namingSet )
        {
            if ( k == SDLK_ESCAPE )
            {
                namingSet = false;
                message = "Save cancelled.";
            }
            else if ( k == SDLK_RETURN || k == SDLK_KP_ENTER )
                saveSet( );
            else if ( k == SDLK_BACKSPACE )
            {
                if ( !saveName.empty( ) )
                    saveName.pop_back( );
            }
            else if ( e.key.keysym.unicode >= 32 && e.key.keysym.unicode < 127 && saveName.size( ) < 26 )
                saveName += (char)e.key.keysym.unicode;
            else
                return false;
            return true;
        }
        if ( tab == TabResults && picker != SetPicker::Closed && k == SDLK_ESCAPE )
        {
            picker = SetPicker::Closed;
            scroll = 0;
            return true;
        }
        if ( tab == TabResults && filterMenu >= 0 && k == SDLK_ESCAPE )
        {
            filterMenu = -1;
            scroll = 0;
            return true;
        }
        if ( editingLabel )
        {
            if ( k == SDLK_RETURN || k == SDLK_ESCAPE )
                editingLabel = false;
            else if ( k == SDLK_BACKSPACE && !label.empty( ) )
                label.pop_back( );
            else if ( e.key.keysym.unicode >= 32 && e.key.keysym.unicode < 127 && label.size( ) < 85 )
                label += (char)e.key.keysym.unicode;
            else
                return false;
            return true;
        }
        if ( k == SDLK_ESCAPE )
        {
            quit = true;
            return false;
        }
        int old = scroll;
        if ( k == SDLK_UP )
            scroll--;
        else if ( k == SDLK_DOWN )
            scroll++;
        else if ( k == SDLK_PAGEUP )
            scroll -= visibleRows( );
        else if ( k == SDLK_PAGEDOWN )
            scroll += visibleRows( );
        else if ( k == SDLK_HOME )
            scroll = 0;
        else if ( k == SDLK_END )
            scroll = totalRows( );
        else if ( k == SDLK_F5 )
        {
            rejected.clear( );
            hardware_read( &hw );
            reloadHistory( );
            comparisonDirty = true;
            return true;
        }
        else
            return false;
        clampScroll( );
        return old != scroll;
    }
    return false;
}

// Compare interface pixels against the expected output.
static bool uiPixelsMatch( )
{
    if ( !display || ui.surface != display || !ui.begin( ) )
        return false;
    // The upper-left pixel is part of the title strip on every tab and size.
    bool ok = ui.pixel( 0, 0 ) == ui.map( 0x253c61 );
    if ( SDL_MUSTLOCK( display ) )
        SDL_UnlockSurface( display );
    return ok;
}

// Verify the interface at several window sizes.
static bool responsiveUITest( )
{
    int savedW = uiWidth, savedH = uiHeight, savedTab = tab;
    const int dimensions[][2] = { { 780, 540 }, { 620, 420 }, { 416, 180 }, { 320, 256 },      { 312, 214 },
                                  { 320, 216 }, { 296, 196 }, { 280, 180 }, { savedW, savedH } };
    for ( auto &size : dimensions )
    {
        SDL_Event event = {};
        event.type = SDL_VIDEORESIZE;
        event.resize.w = std::min( size[0], savedW );
        event.resize.h = std::min( size[1], savedH );
        if ( !uiEvent( event ) || quit )
            return false;
        drawUI( );
        for ( int section = 0; section < TabCount; section++ )
        {
            UILayout before( ui.w, ui.h, tab );
            event.type = SDL_MOUSEBUTTONDOWN;
            event.button.button = 1;
            event.button.x = before.cellX( section, TabCount ) + 4;
            event.button.y = before.tabY + before.tabH / 2;
            if ( !uiEvent( event ) || tab != section )
            {
                logline( "FAIL: tab click" );
                return false;
            }
            scroll = 0;
            drawUI( );
            UILayout l( ui.w, ui.h, tab, selectedCredits( ).size( ) );
            if ( section == TabBenchmarks && &size == dimensions )
            {
                double previous = duration;
                duration = 5;
                event.button.x = l.cellX( 3, 4 ) + l.cellW( 4 ) / 2;
                event.button.y = l.contentY + l.controlH / 2;
                for ( int expected : { 10, 15, 30, 60, 1, 3, 5 } )
                {
                    if ( !uiEvent( event ) || duration != expected )
                    {
                        logline( "FAIL: benchmark duration selector" );
                        return false;
                    }
                }
                duration = previous;
                logline( "PASS: benchmark duration selector cycled through all seven presets" );
            }
            if ( l.listY < 0 || l.listY + l.listH > l.footerY || scrollbar.x + scrollbar.w > ui.w ||
                 l.rows < 1 )
            {
                fprintf( logfile, "FAIL layout %dx%d tab %d list %d+%d footer %d\n", ui.w, ui.h, tab,
                          l.listY, l.listH, l.footerY );
                return false;
            }
            if ( l.small &&
                 (uiCharWidth( )!=6||infoColumns( )<40||(section==TabBenchmarks&&l.rows<5)||
                   (section==TabResults&&l.rows<2)) )
            {
                logline( "FAIL: low-resolution text or list capacity" );
                return false;
            }
            for ( auto &b : buttons )
                if ( b.x < 0 || b.y < 0 || b.x + b.w > ui.w || b.y + b.h > ui.h )
                {
                    logline( "FAIL: responsive button outside client area" );
                    return false;
                }
            if ( !uiPixelsMatch( ) )
            {
                logline( "FAIL: responsive surface pixels" );
                return false;
            }
            // Verify actual Intuition/CGX output, not just the SDL backing surface.
            std::vector<unsigned> pixels( ui.w * ui.h );
            SDL_Delay( 20 );
            if ( !window_readback( pixels.data( ), ui.w, ui.h ) )
            {
                int nw, nh;
                window_client_size( &nw, &nh );
                fprintf( logfile,
                          "FAIL: native window/client geometry: native %dx%d SDL %dx%d UI %dx%d tab %d\n", nw,
                          nh, display->w, display->h, ui.w, ui.h, tab );
                return false;
            }
            if ( !ui.begin( ) )
                return false;
            bool same = true;
            for ( int y = 0; y < ui.h && same; ++y )
                for ( int x = 0; x < ui.w; ++x )
                {
                    Uint8 r, g, b;
                    SDL_GetRGB( ui.pixel( x, y ), display->format, &r, &g, &b );
                    if ( (pixels[y * ui.w + x]&0xffffff) !=
                         ( ( unsigned( r ) << 16 ) | (g<<8) | b ) )
                    {
                        fprintf( logfile, "FAIL: native UI pixel %d,%d tab %d: %08x vs %02x%02x%02x\n", x, y,
                                  tab, pixels[y * ui.w + x], r, g, b );
                        same = false;
                        break;
                    }
                }
            if ( SDL_MUSTLOCK( display ) )
                SDL_UnlockSurface( display );
            if ( !same )
                return false;
            if ( tab >= TabBenchmarks )
            {
                char file[80];
                snprintf( file, sizeof( file ), "responsive-%dx%d-%s.bmp", ui.w, ui.h,
                           tab == TabBenchmarks ? "benchmarks" : "results" );
                SDL_SaveBMP( display, file );
            }
        }
        // The actual selected-test footer must fit even with the longest credit
        // and a two-line setup/status message on the compact Workbench screen.
        tab = TabBenchmarks;
        for ( int id = 0; id < testCount; ++id )
            if ( tests[id].credit )
            {
                selected = id;
                auto lines = selectedCredits( );
                UILayout creditLayout( ui.w, ui.h, tab, lines.size( ) );
                if ( lines.empty( ) || creditLayout.listY + creditLayout.listH > creditLayout.detailY ||
                     creditLayout.creditY + (int)lines.size( ) * creditLayout.creditPitch( ) >
                         creditLayout.footerY )
                {
                    fprintf( logfile, "FAIL: credit layout for %s at %dx%d\n", tests[id].name, ui.w, ui.h );
                    return false;
                }
                int creditGlyph = UILayout::compactCredits( ui.w, ui.h ) ? 6 : 8;
                for ( auto &line : lines )
                    if ( (int)line.size( ) * creditGlyph > ui.w - 16 )
                        return false;
            }
#ifndef DEMO_BASELINE
        selected = demo::firstTest + demo::PrestigeTornado;
        scroll = rowForTest( selected ) - visibleRows( ) + 1;
        drawUI( );
        if ( ui.w == 320 && ui.h == 256 )
            SDL_SaveBMP( display, "prestige-footer-320x256.bmp" );
#endif
        selected = 0;
        // The same cell rectangle must drive drawing and selection on every size.
        tab = TabBenchmarks;
        scroll = 0;
        drawUI( );
        UILayout l( ui.w, ui.h, tab, selectedCredits( ).size( ) );
        selected = -1;
        event.type = SDL_MOUSEBUTTONDOWN;
        event.button.button = 1;
        event.button.x = 12;
        event.button.y = l.listY + 4;
        if ( !uiEvent( event ) || selected != 0 )
            return false;
        scroll = rowForTest( 22 );
        drawUI( );
        if ( !uiEvent( event ) || strcmp( tests[selected].name, "2D gradient" ) ||
             !chosenTest( 3, selected ) )
        {
            logline( "FAIL: 2D gradient list selection" );
            return false;
        }
        if ( l.small )
        {
            runningTest = 0;
            drawUI( );
            auto stop = std::find_if( buttons.begin( ), buttons.end( ), []( const Button &b )
                                      {
                return b.id == 216;
            } );
            bool hit = stop != buttons.end( ) && stopHit( stop->x + stop->w / 2, stop->y + stop->h / 2 );
            runningTest = -1;
            if ( !hit )
            {
                logline( "FAIL: compact progress button" );
                return false;
            }
        }
        fprintf( logfile,
                  "PASS: responsive %dx%d, eight tabs, in-bounds controls, actual CGX pixels and row hit\n",
                  ui.w, ui.h );
    }
    tab = savedTab;
    scroll = 0;
    if ( !resizeUI( savedW, savedH ) )
        return false;
    drawUI( );
    return true;
}

// Verify renderer switching and the resulting frames.
static bool rendererSwitchTest( )
{
    bool savedInteger = integerRenderer;
    auto savedHistory = history;
    Visibility savedVisibility = visibility;
    visibility = Visibility::ZBuffer;
    bool savedCull = backfaceCulling;
    backfaceCulling = false;
    int savedRes = resolution, savedDepth = depthIndex, savedTab = tab, savedSelected = selected,
        savedScroll = scroll;
    bool savedFull = fullscreen;
    double savedDuration = duration;
    resolution = 0;
    depthIndex = 2;
    fullscreen = false;
    duration = .06;
    tab = TabBenchmarks;
    selected = 29;
    scroll = 22;
    integerRenderer = true;
    Result a = baseResult( 29 );
    a.value = 111;
    integerRenderer = false;
    Result b = baseResult( 29 );
    b.value = 222;
    integerRenderer = true;
    TestCsv sample;
    Rows sampleRows = { fields( a ), fields( b ) };
    history = sample.write( sampleRows );
    latestSize = -1;
    refreshLatest( );
    if ( latestScore[29] != "111" )
        return false;
    for ( int click = 0; click < 2; click++ )
    {
        drawUI( );
        Button toggle = {};
        for ( auto &button : buttons )
            if ( button.id == 208 )
                toggle = button;
        if ( toggle.w < 1 )
            return false;
        SDL_Event e = {};
        e.type = SDL_MOUSEBUTTONDOWN;
        e.button.button = 1;
        e.button.x = toggle.x + toggle.w / 2;
        e.button.y = toggle.y + toggle.h / 2;
        if ( !uiEvent( e ) || integerRenderer != (click==1) )
            return false;
        refreshLatest( );
        if ( latestScore[29] != (integerRenderer ? "111" : "222") )
            return false;
        for ( int i = 22; i < demo::firstTest; i++ )
            if ( strcmp( rendererName( i ), integerRenderer ? "INT" : "FPU" ) )
                return false;
        for ( int i = demo::firstTest; i < graphicsEnd; i++ )
            if ( strcmp( rendererName( i ), "INT" ) ||
                 strcmp( visibilityName( i ), i == demo::firstTest + demo::ReliefTorus ? "Z" : "NONE" ) ||
                 cullingSelectable( i ) )
                return false;
        if ( strcmp( rendererName( 15 ), "INT" ) )
            return false;
        drawUI( );
        if ( !uiPixelsMatch( ) )
            return false;
        SDL_SaveBMP( display, integerRenderer ? "renderer-INT-ui.bmp" : "renderer-FPU-ui.bmp" );
    }
    // Old schema-2 rows without a marker must remain FPU results, never INT.
    sampleRows[1][7] = "legacy hard-float";
    history = sample.write( sampleRows );
    integerRenderer = false;
    latestSize = -1;
    refreshLatest( );
    if ( latestScore[29] != "222" )
        return false;
    integerRenderer = true;
    refreshLatest( );
    if ( latestScore[29] != "111" )
        return false;
    logline( "PASS: INT/FPU button, actual row filtering, fixed backends and legacy FPU history" );
    // All four combinations must select their own history row. Legacy = Z.
    visibility = Visibility::Faces;
    Result fa = baseResult( 29 );
    fa.value = 333;
    integerRenderer = false;
    Result fb = baseResult( 29 );
    fb.value = 444;
    sampleRows.push_back( fields( fa ) );
    sampleRows.push_back( fields( fb ) );
    history = sample.write( sampleRows );
    latestSize = -1;
    for ( bool backend : { true, false } )
    {
        integerRenderer = backend;
        visibility = Visibility::ZBuffer;
        for ( int click = 0; click < 2; click++ )
        {
            drawUI( );
            Button toggle = {};
            for ( auto &b : buttons )
                if ( b.id == 209 )
                    toggle = b;
            if ( toggle.w < 1 )
                return false;
            SDL_Event e = {};
            e.type = SDL_MOUSEBUTTONDOWN;
            e.button.button = 1;
            e.button.x = toggle.x + toggle.w / 2;
            e.button.y = toggle.y + toggle.h / 2;
            if ( !uiEvent( e ) || visibility != (click == 0 ? Visibility::Faces : Visibility::ZBuffer) )
                return false;
            refreshLatest( );
            if ( latestScore[29] !=
                 (click == 0 ? (backend ? "333" : "444") : (backend ? "111" : "222")) )
                return false;
            if ( strcmp( visibilityName( 22 ), "CLEAR" ) || strcmp( visibilityName( 23 ), "RAW" ) )
                return false;
        }
    }
    logline( "PASS: Z/FACE button, four backend/visibility histories, legacy Z and fixed baseline stages" );
    // Culling is a separate history dimension; rows without a marker mean OFF.
    for ( bool backend : { true, false } )
        for ( auto vis : { Visibility::ZBuffer, Visibility::Faces } )
        {
            integerRenderer = backend;
            visibility = vis;
            backfaceCulling = false;
            Result off = baseResult( 29 );
            off.value = 555;
            Result on = off;
            on.value = 666;
            backfaceCulling = true;
            on = baseResult( 29 );
            on.value = 666;
            auto old = fields( off );
            auto pos = old[7].find( "; cull=" );
            old[7].erase( pos );
            history = sample.write( { old, fields( on ) } );
            latestSize = -1;
            for ( int click = 0; click < 2; click++ )
            {
                drawUI( );
                Button toggle = {};
                for ( auto &b : buttons )
                    if ( b.id == 217 )
                        toggle = b;
                if ( toggle.w < 1 )
                    return false;
                SDL_Event e = {};
                e.type = SDL_MOUSEBUTTONDOWN;
                e.button.button = 1;
                e.button.x = toggle.x + toggle.w / 2;
                e.button.y = toggle.y + toggle.h / 2;
                if ( !uiEvent( e ) || backfaceCulling != (click==1) )
                    return false;
                refreshLatest( );
                if ( latestScore[29] != (backfaceCulling ? "666" : "555") )
                    return false;
                if ( strcmp( cullingName( 26 ), "NONE" ) || strcmp( cullingName( 22 ), "NONE" ) )
                    return false;
            }
        }
    logline( "PASS: BFC toggle, INT/FPU x Z/FACE history, legacy OFF and two-sided alpha" );
    backfaceCulling = true;
    visibility = Visibility::ZBuffer;
    history = savedHistory;
    latestSize = -1;
    for ( bool useInteger : { true, false } )
    {
        integerRenderer = useInteger;
        for ( int bits = 0; bits < 3; bits++ )
            for ( int stage = 0; stage < 9; stage++ )
            {
                depthIndex = bits;
                Result r = runTest( 22 + stage );
                if ( r.status != "OK" ||
                     strcmp( resultRenderer( fields( r ) ), rendererName( 22 + stage ) ) ||
                     !record( r ) )
                    return false;
                if ( !setmode( 320, 256, depths[bits], false ) || !frame.resize( 320, 256 ) )
                    return false;
                fast::Renderer integer( frame, useInteger );
                if ( useInteger && !integer.depth )
                    return false;
                renderGraphics( frame, integer, 22 + stage, 17, 17.0f / animationHz );
                if ( !show( frame ) )
                    return false;
                char name[64];
                snprintf( name, sizeof( name ), "renderer-%s-stage%d-%d.bmp", rendererName( 22 + stage ),
                           stage, depths[bits] );
                if ( SDL_SaveBMP( display, name ) < 0 )
                    return false;
                if ( stage == 7 )
                {
                    snprintf( name, sizeof( name ), "renderer-%s-%d.bmp", rendererName( 29 ),
                               depths[bits] );
                    if ( SDL_SaveBMP( display, name ) < 0 )
                        return false;
                }
                if ( !restore( ) )
                    return false;
            }
        for ( int bits = 0; bits < 3; bits++ )
            for ( int i = 19; i <= 21; i++ )
            {
                depthIndex = bits;
                Result r = runTest( i );
                if ( r.status != "OK" || strcmp( resultRenderer( fields( r ) ), rendererName( i ) ) ||
                     !record( r ) )
                    return false;
                if ( !setmode( 320, 256, depths[bits], false ) || !frame.resize( 320, 256, false ) )
                    return false;
                fast::Renderer integer( frame, false );
                renderGraphics( frame, integer, i, 17, 17.0f / animationHz );
                if ( !show( frame ) )
                    return false;
                char name[80];
                snprintf( name, sizeof( name ), "sprite-%s-kind%d-%d.bmp", rendererName( i ), i - 15,
                           depths[bits] );
                if ( SDL_SaveBMP( display, name ) < 0 )
                    return false;
                if ( !restore( ) )
                    return false;
            }
        visibility = Visibility::Faces;
        for ( int bits = 0; bits < 3; bits++ )
            for ( int stage = 2; stage < 9; stage++ )
            {
                depthIndex = bits;
                Result r = runTest( 22 + stage );
                if ( r.status != "OK" || strcmp( resultVisibility( fields( r ) ), "FACE" ) ||
                     !record( r ) )
                    return false;
                if ( !setmode( 320, 256, depths[bits], false ) || !frame.resize( 320, 256, false ) )
                    return false;
                fast::Renderer integer( frame, false );
                renderGraphics( frame, integer, 22 + stage, 17, 17.0f / animationHz );
                if ( !show( frame ) )
                    return false;
                char name[80];
                snprintf( name, sizeof( name ), "visibility-%s-FACE-stage%d-%d.bmp",
                           rendererName( 22 + stage ), stage, depths[bits] );
                if ( SDL_SaveBMP( display, name ) < 0 )
                    return false;
                if ( !restore( ) )
                    return false;
            }
        visibility = Visibility::ZBuffer;
        // Exercise OFF through the real benchmark path as well as the UI toggle.
        backfaceCulling = false;
        depthIndex = 2;
        for ( auto vis : { Visibility::ZBuffer, Visibility::Faces } )
        {
            visibility = vis;
            Result r = runTest( 29 );
            if ( r.status != "OK" || strcmp( resultCulling( fields( r ) ), "NONE" ) || !record( r ) )
                return false;
            if ( !setmode( 320, 256, 32, false ) || !frame.resize( 320, 256 ) )
                return false;
            fast::Renderer integer( frame, useInteger );
            renderGraphics( frame, integer, 29, 17, 17.0f / animationHz );
            if ( !show( frame ) )
                return false;
            char name[80];
            snprintf( name, sizeof( name ), "culling-%s-%s-OFF.bmp", rendererName( 29 ),
                       visibilityName( 29 ) );
            if ( SDL_SaveBMP( display, name ) < 0 )
                return false;
            if ( !restore( ) )
                return false;
        }
        backfaceCulling = true;
        visibility = Visibility::ZBuffer;
        SDL_Event escape = {};
        escape.type = SDL_KEYDOWN;
        escape.key.keysym.sym = SDLK_ESCAPE;
        SDL_PushEvent( &escape );
        Result r = runTest( 29 );
        if ( r.status != "CANCELLED" || !fields( r )[18].empty( ) || !record( r ) || !uiPixelsMatch( ) )
            return false;
        cancel = false;
    }
    backfaceCulling = savedCull;
    visibility = savedVisibility;
    integerRenderer = savedInteger;
    resolution = savedRes;
    depthIndex = savedDepth;
    tab = savedTab;
    selected = savedSelected;
    scroll = savedScroll;
    fullscreen = savedFull;
    duration = savedDuration;
    history = read_results( csvPath );
    comparisonDirty = true;
    latestSize = -1;
    if ( !restore( ) )
        return false;
    logline(
        "PASS: 2D gradient and eight INT/FPU 3D stages at 8/16/32-bit, three sprite tests, CSV markers and cancellation" );
    return true;
}
#include "../tests/result-library-test.h"

// Exercise the benchmark interface.
static bool uiTest( )
{
    if ( !window_is_maximized( ) )
    {
        logline( "FAIL: startup window does not fill the work area" );
        return false;
    }
    for ( int click = 0; click < 4; click++ )
    {
        // Graphics benchmarks temporarily replace the UI's native window.
        if ( click == 1 || click == 2 )
        {
            if ( !setmode( 320, 256, 32, false ) || !restore( ) )
            {
                logline( "FAIL: restore before zoom" );
                return false;
            }
        }
        window_toggle_zoom( );
        Uint32 start = SDL_GetTicks( );
        bool resized = false;
        while ( !resized && SDL_GetTicks( ) - start < 2000 )
        {
            SDL_Event e;
            while ( SDL_PollEvent( &e ) )
                if ( e.type == SDL_VIDEORESIZE )
                {
                    resized = uiEvent( e );
                    drawUI( );
                }
            SDL_Delay( 10 );
        }
        int w, h;
        window_client_size( &w, &h );
        fprintf( logfile, "Native zoom %d: client %dx%d, UI %dx%d\n", click + 1, w, h, ui.w, ui.h );
        if ( !resized || window_is_maximized( ) != (click%2==1) || w != ui.w || h != ui.h ||
             !uiPixelsMatch( ) )
        {
            logline( "FAIL: native window zoom" );
            return false;
        }
    }
    logline( "PASS: maximized startup and native zoom round trip" );
    if ( !resultLibraryTest( ) )
    {
        logline( "FAIL: result library integration" );
        return false;
    }
    if ( !resultFilterTest( ) )
    {
        logline( "FAIL: result filters and ordering" );
        return false;
    }
    if ( !rendererSwitchTest( ) )
    {
        logline( "FAIL: renderer switch integration" );
        return false;
    }
    if ( !render_tests( logfile ) || !render_format_tests( logfile ) )
    {
        logline( "FAIL: native renderer correctness" );
        return false;
    }
    // Compare native rendering against an independently stored canonical RGB frame.
    Canvas canonical;
    if ( !canonical.resize( 640, 480 ) )
        return false;
    scene( canonical, 7, .7f, Visibility::ZBuffer, false );
    resolution = 1;
    fullscreen = false;
    depthIndex = 2;
    duration = 1;
    if ( !frame.resize( 640, 480 ) )
        return false;
    for ( int bits : { 32, 8, 16 } )
    {
        if ( !setmode( 640, 480, bits, false ) )
            return false;
        scene( frame, 7, .7f, Visibility::ZBuffer, false );
        if ( bits == 32 && (frame.rmask!=display->format->Rmask||frame.gmask!=display->format->Gmask||
                             frame.bmask!=display->format->Bmask) )
        {
            logline( "FAIL: renderer did not select native display masks" );
            return false;
        }
        if ( bits < 32 )
        {
            // Reference the target-depth scene through a separate SDL RGB blit.
            // Blended fragments now round to the target depth at each write.
            for ( int pos = 0; pos < frame.w * frame.h; pos++ )
                canonical.p[pos] = frame.decode( frame.p[pos] );
        }
        else
            scene( canonical, 7, .7f, Visibility::ZBuffer, false );
        if ( !freshSurfacePresent( canonical, display ) )
            return false;
        unsigned bytes = display->pitch * display->h;
        Uint8 *reference = (Uint8 *)malloc( bytes );
        if ( !reference )
            return false;
        memcpy( reference, display->pixels, bytes );
        if ( !framePresenter.present( frame, display ) )
        {
            free( reference );
            return false;
        }
        bool same = true;
        if ( bits == 32 )
        {
            Uint32 mask = display->format->Rmask | display->format->Gmask | display->format->Bmask;
            for ( unsigned i = 0; i < bytes / 4; i++ )
                if ( (((Uint32 *)reference)[i]^((Uint32 *)display->pixels)[i]) & mask )
                {
                    same = false;
                    break;
                }
        }
        else
            same = memcmp( reference, display->pixels, bytes ) == 0;
        free( reference );
        if ( !same )
        {
            logline( "FAIL: presentation pixel comparison" );
            return false;
        }
        fprintf( logfile, "PASS: %d-bit native rendering matches canonical SDL conversion\n", bits );
        char imageName[48];
        snprintf( imageName, sizeof( imageName ), "native-mode-%d.bmp", bits );
        SDL_SaveBMP( display, imageName );
        if ( bits == 32 )
        {
            fprintf( logfile, "Display masks R=%08lx G=%08lx B=%08lx pitch=%u flags=%08lx\n",
                      (unsigned long)display->format->Rmask, (unsigned long)display->format->Gmask,
                      (unsigned long)display->format->Bmask, display->pitch, (unsigned long)display->flags );
            for ( int path = 0; path < 2; path++ )
            {
                PresentTiming sum;
                for ( int i = 0; i < 12; i++ )
                {
                    PresentTiming t;
                    bool ok = path ? framePresenter.present( frame, display, &t )
                                   : freshSurfacePresent( canonical, display, &t );
                    if ( !ok )
                        return false;
                    sum.setup += t.setup;
                    sum.convert += t.convert;
                    sum.upload += t.upload;
                }
                fprintf( logfile,
                          "PROFILE %s: setup %.3f ms, convert/copy %.3f ms, RTG %.3f ms, total %.3f ms\n",
                          path ? "native32" : "canonical RGB", sum.setup * 1000 / 12, sum.convert * 1000 / 12,
                          sum.upload * 1000 / 12, (sum.setup+sum.convert+sum.upload) * 1000 / 12 );
            }
        }
    }
    if ( !restore( ) )
        return false;
    history = read_results( "results.csv" );
    auto realHistory = history;
    TestCsv sample;
    Result fixture = baseResult( 15 );
    fixture.value = 123.45;
    auto first = fields( fixture );
    fixture.rw = 800;
    fixture.rh = 600;
    fixture.value = 678.9;
    history = sample.write( { first, fields( fixture ) } );
    latestSize = -1;
    refreshLatest( );
    if ( latestScore[15] != "123.45" )
        return false;
    resolution = 2;
    refreshLatest( );
    if ( latestScore[15] != "678.9" )
        return false;
    resolution = 1;
    history = realHistory;
    latestSize = -1;
    logline( "PASS: latest RESULT matches selected graphics mode" );
    // Exercise the actual category action and its cancellation paths.
    history = read_results( csvPath );
    comparisonDirty = true;
    latestSize = -1;
    tab = TabBenchmarks;
    duration = .35;
    size_t cpuRows = history.size( );
    unsigned progressBefore = progressDraws;
    action( 210 );
    if ( cancel || quit || runningTest != -1 || history.size( ) != cpuRows + 5 ||
         progressDraws < progressBefore + 8 )
    {
        logline( "FAIL: CPU category progress/return" );
        return false;
    }
    for ( int i = 0; i < 5; i++ )
        if ( testRows( history )[cpuRows + i][2] != tests[testAtRow( i )].name ||
             testRows( history )[cpuRows + i][17] != "OK" )
        {
            logline( "FAIL: CPU category results" );
            return false;
        }
    logline( "PASS: Run CPU completes five tests with live progress and returns to UI" );
    runningTest = 0;
    groupIndex = 1;
    groupTotal = 5;
    runningElapsed = .15;
    drawUI( );
    SDL_SaveBMP( display, "cpu-progress-ui.bmp" );
    runningTest = -1;
    groupIndex = groupTotal = 0;
    for ( int stop = 0; stop < 2; stop++ )
    {
        SDL_Event event = {};
        event.type = SDL_VIDEOEXPOSE;
        SDL_PushEvent( &event );
        if ( stop == 0 )
        {
            auto stopButton = std::find_if( buttons.begin( ), buttons.end( ), []( const Button &b )
                                            {
                return b.id == 216;
            } );
            if ( stopButton == buttons.end( ) )
                return false;
            event.type = SDL_MOUSEBUTTONDOWN;
            event.button.button = 1;
            event.button.x = stopButton->x + stopButton->w / 2;
            event.button.y = stopButton->y + stopButton->h / 2;
        }
        else
        {
            event.type = SDL_KEYDOWN;
            event.key.keysym.sym = SDLK_ESCAPE;
        }
        SDL_PushEvent( &event );
        size_t before = history.size( );
        action( 210 );
        if ( !cancel || quit || runningTest != -1 || history.size( ) != before + 1 ||
             testRows( history ).back( )[17] != "CANCELLED" || !testRows( history ).back( )[18].empty( ) )
        {
            logline( "FAIL: CPU category cancellation" );
            return false;
        }
        cancel = false;
    }
    logline( "PASS: Stop click and ESC each cancel CPU series; expose redraws safely" );
    duration = 1;
    reloadHistory( );
    Result fill = runTest( 15 );
    if ( fill.status != "OK" || !record( fill ) )
        return false;
    if ( !uiPixelsMatch( ) )
    {
        logline( "FAIL: single test return left UI unpainted" );
        return false;
    }
    // Closing the temporary graphics window cancels only that test/series.
    selected = 15;
    duration = .12;
    for ( int grouped = 0; grouped < 2; grouped++ )
    {
        SDL_Event close = {};
        close.type = SDL_QUIT;
        SDL_PushEvent( &close );
        unsigned changes = modeChanges;
        if ( grouped )
        {
            size_t rows = read_results( csvPath ).size( );
            runGroup( 3 );
            if ( history.size( ) != rows + 1 || testRows( history ).back( )[17] != "CANCELLED" )
            {
                logline( "FAIL: closing graphics series must append exactly one cancelled result" );
                return false;
            }
        }
        else
        {
            Result stopped = runTest( 15 );
            if ( stopped.status != "CANCELLED" )
                return false;
        }
        if ( quit || !cancel || runningTest != -1 || modeChanges - changes != 2 || !uiPixelsMatch( ) )
        {
            logline( "FAIL: close test window must return to a painted, live UI" );
            return false;
        }
        cancel = false;
    }
    logline( "PASS: single/group graphics window close cancels and restores painted UI" );
    SDL_Event repaint = {};
    repaint.type = SDL_ACTIVEEVENT;
    repaint.active.gain = 1;
    for ( int state : { SDL_APPACTIVE, SDL_APPINPUTFOCUS, SDL_APPMOUSEFOCUS } )
    {
        repaint.active.state = state;
        SDL_FillRect( display, 0, 0 );
        if ( !uiEvent( repaint ) )
            return false;
        drawUI( );
        if ( !uiPixelsMatch( ) )
            return false;
    }
    repaint.active.gain = 0;
    if ( uiEvent( repaint ) )
        return false;
    repaint.type = SDL_VIDEOEXPOSE;
    SDL_FillRect( display, 0, 0 );
    if ( !uiEvent( repaint ) )
        return false;
    drawUI( );
    if ( !uiPixelsMatch( ) )
        return false;
    repaint.type = SDL_QUIT;
    uiEvent( repaint );
    if ( !quit )
        return false;
    quit = false;
    logline( "PASS: activation/expose repairs UI pixels; main-window close still exits" );
    duration = 1;
    tab = TabBenchmarks;
    scroll = 10;
    selected = 15;
    drawUI( );
    SDL_SaveBMP( display, "benchmarks-ui.bmp" );
    SDL_Event e = {};
    e.type = SDL_MOUSEMOTION;
    unsigned before = uiDraws;
    for ( int i = 0; i < 1000; i++ )
    {
        e.motion.x = i % 200;
        e.motion.y = 0;
        if ( uiEvent( e ) )
        {
            logline( "FAIL: idle mouse motion invalidates UI" );
            return false;
        }
    }
    if ( uiDraws != before )
        return false;
    logline( "PASS: 1000 idle mouse motions cause zero redraws" );
    e.motion.x = 12;
    e.motion.y = UILayout( ui.w, ui.h, tab ).listY + 4;
    if ( !uiEvent( e ) || hoveredTest != testAtRow( scroll ) || uiEvent( e ) )
        return false;
    drawUI( );
    e.motion.y = 0;
    if ( !uiEvent( e ) || hoveredTest != -1 )
        return false;
    action( tabButtonBase + TabResults );
    drawUI( );
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = 1;
    e.button.x = scrollbar.x + 8;
    e.button.y = scrollbar.thumbY( ) + 2;
    uiEvent( e );
    e.type = SDL_MOUSEMOTION;
    e.motion.state = SDL_BUTTON( 1 );
    e.motion.y = scrollbar.y + scrollbar.h;
    uiEvent( e );
    if ( scroll != scrollbar.maximum( ) )
    {
        logline( "FAIL: scrollbar drag to end" );
        return false;
    }
    e.type = SDL_MOUSEBUTTONUP;
    e.button.button = 1;
    uiEvent( e );
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = SDLK_HOME;
    uiEvent( e );
    if ( scroll != 0 )
        return false;
    drawUI( );
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = 1;
    e.button.x = scrollbar.x + 8;
    e.button.y = scrollbar.y + scrollbar.h - 8;
    uiEvent( e );
    if ( scroll != 1 )
        return false;
    e.button.y = scrollbar.thumbY( ) + scrollbar.thumbHeight( ) + 1;
    uiEvent( e );
    if ( scroll < 2 )
    {
        logline( "FAIL: scrollbar page click" );
        return false;
    }
    logline( "PASS: scrollbar drag, arrows, page click and Home" );
    for ( int dest : { TabBenchmarks, TabResults } )
    {
        double sum = 0;
        for ( int j = 0; j < 4; j++ )
        {
            action( tabButtonBase + dest );
            drawUI( );
            sum += lastUIDrawMs;
        }
        fprintf( logfile, "PROFILE %s draw %.3f ms (mean of 4)\n",
                  dest == TabBenchmarks ? "Benchmarks" : "Results", sum / 4 );
    }
    scroll = 0;
    drawUI( );
    SDL_SaveBMP( display, "results-ui.bmp" );
    return responsiveUITest( );
}

// Run the built-in checks.
static bool selftest( )
{
    const unsigned initialRows = history.size( );
    if ( !graphicsAnimationTest( ) )
    {
        logline( "FAIL graphics animation timing" );
        return false;
    }
    logline( "PASS: elapsed-time animation for INT/FPU sprites and 3D scenes, FACE and Z" );
    logline( "CHECK starting renderer tests" );
    if ( !render_tests( logfile ) )
    {
        logline( "FAIL renderer: alpha / Z / texture / scene checks" );
        return false;
    }
    logline( "PASS renderer: alpha endpoints, Z occlusion, texture and all stages" );
    auto q = csvparse( (csvquote( "one, \"two\"" )+","+csvquote( "three" )).c_str( ) );
    if ( q.size( ) != 2 || q[0] != "one, \"two\"" || q[1] != "three" )
    {
        logline( "FAIL CSV quoting" );
        return false;
    }
    logline( "PASS CSV quoting" );
    duration = .08;
    resolution = 0;
    depthIndex = 2;
    bool ok = true;
    for ( int row = 0; row < testCount && !quit; row++ )
    {
        Result r = runTest( testAtRow( row ) );
        if ( r.status != "OK" || !record( r ) )
            ok = false;
    }
    // Exercise each requested resolution, depth and surface/screen mode. Unsupported
    // modes are explicit records, not benchmark scores. Render one combined frame.
    for ( int pass = 0; pass < 42 && !quit; pass++ )
    {
        resolution = pass / 6;
        depthIndex = (pass/2) % 3;
        fullscreen = pass % 2;
        Result r = baseResult( 29 );
        r.test = "Mode validation";
        r.unit = "";
        unsigned freeBytes, largest;
        memory_available( &freeBytes, &largest );
        if ( logfile )
            fprintf( logfile, "CHECK mode %dx%dx%d full=%d memory free=%u largest=%u\n", r.rw, r.rh, r.rb,
                      int( fullscreen ), freeBytes, largest );
        if ( !setmode( r.rw, r.rh, r.rb, fullscreen ) )
        {
            r.status = "UNSUPPORTED";
            r.detail = SDL_GetError( );
        }
        else if ( !frame.resize( r.rw, r.rh ) )
        {
            r.status = "ERROR";
            r.detail = "allocation failed";
            ok = false;
        }
        else
        {
            r.aw = display->w;
            r.ah = display->h;
            r.ab = display->format->BitsPerPixel;
            if ( r.aw != r.rw || r.ah != r.rh || r.ab != r.rb ||
                 bool( display->flags & SDL_FULLSCREEN ) != fullscreen )
            {
                r.status = "UNSUPPORTED";
                r.detail = "Mode substitution";
            }
            else
            {
                fast::Renderer integer( frame, integerRenderer );
                if ( integerRenderer && !integer.depth )
                {
                    r.status = "ERROR";
                    r.detail = "Integer Z allocation failed";
                    ok = false;
                }
                else
                {
                    renderGraphics( frame, integer, 29, 17, 17.0f / animationHz );
                    if ( !show( frame ) )
                    {
                        r.status = "ERROR";
                        r.detail = SDL_GetError( );
                        ok = false;
                    }
                    else
                    {
                        r.checksum = frame.checksum( );
                        r.detail =
                            std::string( "Renderer " ) + rendererName( 29 ) +
                            "; exact requested surface mode; one combined frame rendered and presented";
                        if ( resolution == 1 && fullscreen )
                        {
                            char name[40];
                            snprintf( name, sizeof( name ), "mode-%d.bmp", r.rb );
                            SDL_SaveBMP( display, name );
                        }
                    }
                }
            }
        }
        // Match runTest: restore the UI before appending history. On libnix,
        // tiny history allocations while its large video buffer is free can pin
        // that block and fragment the heap on every repeated mode transition.
        bool restored = restore( );
        if ( !record( r ) )
            ok = false;
        if ( !restored )
        {
            ok = false;
            break;
        }
    }
    resolution = 0;
    depthIndex = 2;
    fullscreen = false;
    SDL_Event escape = {};
    escape.type = SDL_KEYDOWN;
    escape.key.keysym.sym = SDLK_ESCAPE;
    SDL_PushEvent( &escape );
    Result stopped = runTest( 29 );
    if ( stopped.status != "CANCELLED" || !record( stopped ) )
    {
        logline( "FAIL cancellation" );
        ok = false;
    }
    else
        logline( "PASS cancellation and video restoration" );
    cancel = false;
    if ( append_result( "nonexistent-results-directory/results.csv", stopped ) )
    {
        logline( "FAIL unwritable results path" );
        ok = false;
    }
    else
        logline( "PASS save failure detection" );
    auto rows = testRows( read_results( csvPath ) );
    if ( rows.size( ) != initialRows + testCount + 43 || rows.back( )[17] != "CANCELLED" ||
         !rows.back( )[18].empty( ) )
    {
        logline( "FAIL CSV append/reload record count/status" );
        ok = false;
    }
    else
        logline( "PASS CSV append/reload" );
    resolution = 1;
    depthIndex = 2;
    fullscreen = false;
    tab = TabResults;
    reloadHistory( );
    scroll = 0;
    drawUI( );
    if ( display )
        SDL_SaveBMP( display, "ui-preview.bmp" );
    return ok;
}
#include "../tests/memory-footprint.h"
struct AppResources {

    // Release application resources at shutdown.
    ~AppResources( )
    {
        framePresenter.invalidate( );
        frame.release( );
        ui.release( );
        SDL_Quit( );
        if ( logfile )
        {
            if ( stack_probe_capacity( ) )
                fprintf( logfile, "STACK main marked peak=%u capacity=%u bytes\n", stack_probe_used( ),
                          stack_probe_capacity( ) );
            fclose( logfile );
        }
    }
};
#ifdef DRUIDFIRE_CLI
#include "cli.h"
#else

// Initialize the application and run its main loop.
int main( int argc, char **argv )
{
    bool baseline = false, checkDisplay = false, checkUI = false, checkLayout = false, benchmarkFill = false,
         checkMemory = false;
    for ( int i = 1; i < argc; i++ )
    {
        if ( !strcmp( argv[i], "--setup-test" ) )
            setupProbe = true;
        else if ( !strcmp( argv[i], "--ui-8bit" ) )
            uiDepth = 8;
        else if ( !strcmp( argv[i], "--compact" ) )
            uiMaximized = false;
        else if ( !strcmp( argv[i], "--memory-test" ) )
            checkMemory = true;
        else if ( !strcmp( argv[i], "--layout-test" ) )
            checkLayout = true;
        else if ( !strcmp( argv[i], "--renderer" ) )
        {
            if ( i + 1 >= argc || (strcmp( argv[i + 1], "int" )&&strcmp( argv[i + 1], "fpu" )) )
            {
                fputs( "--renderer expects int or fpu\n", stderr );
                return 20;
            }
            integerRenderer = !strcmp( argv[++i], "int" );
        }
        else if ( !strcmp( argv[i], "--cull" ) )
        {
            if ( i + 1 >= argc || (strcmp( argv[i + 1], "on" )&&strcmp( argv[i + 1], "off" )) )
            {
                fputs( "--cull expects on or off\n", stderr );
                return 20;
            }
            backfaceCulling = !strcmp( argv[++i], "on" );
        }
        else if ( !strcmp( argv[i], "--visibility" ) )
        {
            if ( i + 1 >= argc || (strcmp( argv[i + 1], "z" )&&strcmp( argv[i + 1], "faces" )) )
            {
                fputs( "--visibility expects z or faces\n", stderr );
                return 20;
            }
            visibility = !strcmp( argv[++i], "faces" ) ? Visibility::Faces : Visibility::ZBuffer;
        }
        else if ( !strcmp( argv[i], "--selftest" ) )
            testing = true;
        else if ( !strcmp( argv[i], "--display-test" ) )
            checkDisplay = true;
        else if ( !strcmp( argv[i], "--ui-test" ) )
            checkUI = true;
        else if ( !strcmp( argv[i], "--benchmark-fill" ) )
            benchmarkFill = true;
        else if ( !strcmp( argv[i], "--benchmark-all" ) )
            baseline = true;
        else if ( !strcmp( argv[i], "--results" ) && i + 1 < argc )
            csvPath = argv[++i];
        else if ( !strcmp( argv[i], "--label" ) && i + 1 < argc )
            label = argv[++i];
    }
    if ( testing )
        csvPath = "test-results.csv";
    if ( checkDisplay )
        csvPath = "display-test-results.csv";
    if ( checkUI )
        csvPath = "ui-test-results.csv";
    AppResources resources;
    logfile = fopen( setupProbe     ? "setup-test.log"
                      : checkMemory  ? "memory-test.log"
                      : checkLayout  ? "layout-test.log"
                      : checkUI      ? "ui-test.log"
                      : checkDisplay ? "display-test.log"
                      : testing      ? "test.log"
                                     : "last-run.log",
                      "w" );
    if ( logfile )
        setvbuf( logfile, 0, _IONBF, 0 );
    if ( (setupProbe||testing||checkMemory||checkUI) && !stack_probe_start( ) )
        logline( "STACK bounds unavailable" );
    if ( checkMemory )
    {
        if ( !logfile )
            return 20;
        memoryCheckpoint( "entry" );
    }
    if ( SDL_Init( SDL_INIT_VIDEO | SDL_INIT_TIMER ) < 0 )
    {
        logline( SDL_GetError( ) );
        return 20;
    }
    if ( !uiDepth )
        uiDepth = SDL_GetVideoInfo( )->vfmt->BitsPerPixel;
    if ( checkMemory )
        memoryCheckpoint( "SDL" );
    if ( !restore( ) )
    {
        logline( "FAIL UI allocation/video" );
        return 20;
    }
    if ( checkMemory )
        memoryCheckpoint( "UI" );
    SDL_EnableUNICODE( 1 );
    SDL_EnableKeyRepeat( SDL_DEFAULT_REPEAT_DELAY, SDL_DEFAULT_REPEAT_INTERVAL );
    hardware_read( &hw );
    if ( checkMemory || testing || checkUI || checkDisplay || checkLayout )
        reloadHistory( );
    FILE *info = fopen( "hardware.txt", "w" );
    if ( info )
    {
        for ( int t = 0; t < INFO_SECTIONS; t++ )
            for ( int i = 0; i < hw.count[t]; i++ )
                fprintf( info, "%s\n", hw.lines[t][i] );
        fclose( info );
    }
    if ( setupProbe )
        return logfile && setupFootprintTest( ) ? 0 : 20;
    if ( checkMemory )
        return memoryFootprintTest( ) ? 0 : 20;
    if ( checkLayout )
    {
        bool ok = responsiveUITest( );
        logline( ok ? "PASS: layout test completed" : "FAIL: layout test" );
        return ok ? 0 : 20;
    }
    if ( testing )
    {
        bool ok = selftest( );
        logline( ok ? "PASS: DruidFire selftest completed" : "FAIL: DruidFire selftest" );
        return ok ? 0 : 20;
    }
    if ( checkDisplay )
    {
        bool ok = displayTest( );
        logline( ok ? "PASS: display grouping test completed" : "FAIL: display grouping test" );
        return ok ? 0 : 20;
    }
    if ( checkUI )
    {
        bool ok = uiTest( );
        logline( ok ? "PASS: UI and presentation test completed" : "FAIL: UI and presentation test" );
        return ok ? 0 : 20;
    }
    if ( benchmarkFill )
    {
        tab = TabBenchmarks;
        selected = 15;
        scroll = 10;
        runGroup( -2 );
    }
    if ( baseline )
    {
        tab = TabBenchmarks;
        runGroup( -1 );
        tab = TabResults;
        scroll = 0;
    }
    drawUI( );
    while ( !quit )
    {
        SDL_Event e;
        if ( tab == TabBenchmarks )
        {
            if ( !SDL_PollEvent( &e ) )
            {
                Uint32 now = SDL_GetTicks( );
                if ( now - lastAvailabilityCheck >= 1000 )
                {
                    lastAvailabilityCheck = now;
                    if ( availabilityChanged( ) )
                        drawUI( );
                }
                SDL_Delay( 30 );
                continue;
            }
        }
        else if ( !SDL_WaitEvent( &e ) )
            continue;
        bool dirty = false;
        do
        {
            dirty = uiEvent( e ) || dirty;
            if ( quit )
                break;
        }
        while ( SDL_PollEvent( &e ) );
        if ( dirty && !quit )
            drawUI( );
    }
    return 0;
}
#endif
