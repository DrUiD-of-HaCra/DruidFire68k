#include <SDL/SDL.h>
#include <SDL/SDL_opengl.h>
#include <SDL/SDL_syswm.h>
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
    { "Vectorball torus", "Demo Scene Effects", "fps",
      "192 shaded sphere sprites in a torus, sorted by depth and rotating around X, Y and Z.",
      "Vectorball reference: Vector Ball by Whirlwind / No Limits (1989)." },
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
    { "GL depth buffer", "OpenGL", "fps", "Four coloured tetrahedron faces with Z and no culling." },
    { "GL Boing texture", "OpenGL", "fps", "Same tetrahedron with a 256x256 nearest-filtered checker.",
      "Boing ball visual reference: Dale Luck and R. J. Mical (1984)." },
    { "GL immediate torus", "OpenGL", "fps", "1024 textured triangles submitted with glBegin and glEnd." },
    { "GL indexed torus", "OpenGL", "fps", "Same mesh and texture, submitted with glDrawElements." },
    { "GL texture stream", "OpenGL", "fps", "Indexed torus with a 64x64 RGBA upload every frame." },
    { "GL alpha layers", "OpenGL", "fps", "Eight overlapping textured rings with alpha blending and no Z writes." },
    { "GL SDL overlay", "OpenGL", "fps", "Indexed torus plus an animated 192x32 SDL_OPENGLBLIT panel." },
    { "GL canyon flight", "OpenGL", "fps", "Banking camera over a river and sandstone cliffs. 4930 textured triangles per frame." },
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
static constexpr int standardTestCount = whetSingle + 1;
enum {
    glDepth = standardTestCount,
    glBoing,
    glImmediate,
    glIndexed,
    glStream,
    glLayers,
    glOverlay,
    glCanyon
};
static_assert( testCount == glCanyon + 1, "Benchmark catalogue and test IDs must agree" );

// Keep optional on-screen MiniGL workloads separate from the software suite.
static bool glTest( int id )
{
    return id >= glDepth && id <= glCanyon;
}

// Identify tests that need a graphics target.
static bool graphicsTest( int id )
{
    return (id>=15&&id<graphicsEnd) || glTest( id );
}

// Display order is independent of the IDs used by the rendering and timing code.
static int testAtRow( int row )
{
    if ( glTest( row ) )
        return row;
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
static constexpr int rtgSizes = 7;
static constexpr int screenModes = rtgSizes * 3 * 2;
static Hardware hw;
static SDL_Surface *display = 0;
static Canvas frame;
static UISurface ui;
static int uiDepth = 0, desktopDepth = 0;
static int uiWidth = 280, uiHeight = 180;
static bool uiMaximized = true;
static bool onlineEnabled = true;
static bool iconified, iconifyPending;
static Presenter framePresenter;
static Scrollbar scrollbar;
static int tabScroll[TabCount] = {};
static bool quit = false, cancel = false;
static int tab = TabAbout, scroll = 0, selected = 0, resolution = 1, depthIndex = 2, resultSelection = -1;
static bool fullscreen = false, editingLabel = false;
static bool agaUI = false, useAGA = false;
static std::vector<SDL_Rect> agaModes;
static int agaResolution = 0;

// Keep the RTG settings while the selected AGA mode is active.
static void selectOutput( bool aga )
{
    static int rtgResolution, rtgDepth;
    static bool rtgFull;
    if ( aga == useAGA || agaModes.empty( ) || (!aga&&agaUI) )
    {
        return;
    }
    if ( aga )
    {
        rtgResolution = resolution;
        rtgDepth = depthIndex;
        rtgFull = fullscreen;
        resolution = agaResolution;
        depthIndex = 0;
        fullscreen = true;
    }
    else
    {
        agaResolution = resolution;
        resolution = rtgResolution;
        depthIndex = rtgDepth;
        fullscreen = rtgFull;
    }
    useAGA = aga;
}

// Return the current width in the selected driver's mode list.
static int modeWidth( )
{
    return useAGA ? agaModes[resolution].w : sizes[resolution][0];
}

// Return the current height in the selected driver's mode list.
static int modeHeight( )
{
    return useAGA ? agaModes[resolution].h : sizes[resolution][1];
}

// Count the screen configurations used by a suite.
static int modeCount( )
{
    return useAGA ? int( agaModes.size( ) ) : screenModes;
}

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
    if ( glTest( i ) || i == demo::firstTest + demo::ReliefTorus )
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
    if ( glTest( i ) )
        return "MiniGL";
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
    if ( r[7].find( "; renderer=MiniGL-v1" ) != std::string::npos )
        return "MiniGL";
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
static char sessionPath[48];

// Keep interactive measurements on the RAM disk until the user saves a set.
static void startSession( )
{
    for ( unsigned n = 0; ; ++n )
    {
        snprintf( sessionPath, sizeof( sessionPath ), "RAM:df-%08lx-%u.csv", (unsigned long)&history, n );
        CsvFile existing( sessionPath );
        if ( !existing.f )
        {
            csvPath = sessionPath;
            return;
        }
    }
}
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

// Separate indexed AGA screens from equally sized RTG screens.
static int screenKey( )
{
    return useAGA ? screenModes + resolution : resolution * 6 + depthIndex * 2 + int( fullscreen );
}

// Encode the current graphics settings as a mode ID.
static int selectedMode( )
{
    int settings = int( integerRenderer ) + 2 * int( visibility == Visibility::Faces ) +
                   4 * int( backfaceCulling );
    return screenKey( ) * 8 + settings;
}

// Older on-screen software measurements always used RTG.
static bool agaResult( const Record &r )
{
    return r[7].find( "; output=AGA" ) != std::string::npos;
}

// Update the most recent result for a test and mode.
static void updateLatest( long row, const Record &r )
{
    for ( int i = 0; i < testCount; i++ )
        if ( testNameMatches( i, r[2] ) && r[19] == tests[i].unit )
        {
            if ( graphicsTest( i ) && (agaResult( r )!=useAGA||
                                         atoi( r[10].c_str( ) )!=modeWidth( )||
                                         atoi( r[11].c_str( ) )!=modeHeight( )||
                                         atoi( r[12].c_str( ) )!=depths[depthIndex]||
                                         atoi( r[16].c_str( ) )!=int( fullscreen )) )
                continue;
            if ( graphicsTest( i ) && strcmp( resultRenderer( r ), rendererName( i ) ) )
                continue;
            if ( i >= glImmediate && i <= glOverlay && r[7].find( "; torus=normals-v2" ) == std::string::npos )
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
static int runningTest = -1, groupIndex = 0, groupTotal = 0;
static double runningElapsed = 0, nextProgress = 0;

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

// Recognize the Workbench minimize gadget on a forwarded native event.
static bool iconifyClick( const SDL_Event &event )
{
    return event.type == SDL_SYSWMEVENT && event.syswm.msg && window_iconify_clicked( event.syswm.msg->data );
}

// Poll input for a request to stop the benchmark.
static bool pollCancel( )
{
    if ( consoleOnly )
    {
        if ( console_break_requested( ) )
            cancel = true;
        if ( !glTest( runningTest ) )
            return cancel;
    }
    SDL_Event e;
    while ( SDL_PollEvent( &e ) )
    {
        if ( iconifyClick( e ) )
        {
            iconifyPending = true;
        }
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

// Check the active SDL driver independently of the selected benchmark output.
static bool videoDriver( const char *name )
{
    char driver[32];
    return SDL_VideoDriverName( driver, sizeof( driver ) ) && !strcmp( driver, name );
}

// Copy the native PAL or NTSC modes before SDL frees the driver's mode list.
static bool detectOutputs( )
{
    agaUI = videoDriver( "AGA" );
    if ( !agaUI && !aga_available( ) )
    {
        return true;
    }
    if ( agaUI || SDL_VideoInit( "AGA", 0 ) == 0 )
    {
        SDL_Rect **modes = SDL_ListModes( nullptr, SDL_FULLSCREEN | SDL_HWPALETTE );
        if ( modes && modes != (SDL_Rect **)-1 )
        {
            for ( int i = 0; modes[i]; ++i )
            {
                agaModes.push_back( *modes[i] );
            }
            std::reverse( agaModes.begin( ), agaModes.end( ) );
        }
        for ( int i = 0; i < int( agaModes.size( ) ); ++i )
        {
            if ( agaModes[i].w == 320 && agaModes[i].h == 256 )
            {
                agaResolution = i;
            }
        }
    }
    if ( !agaUI )
    {
        return SDL_VideoInit( "CGX", 0 ) == 0;
    }
    if ( agaModes.empty( ) )
    {
        SDL_SetError( "No native AGA screen modes" );
        return false;
    }
    selectOutput( true );
    uiWidth = modeWidth( );
    uiHeight = modeHeight( );
    uiDepth = 8;
    return true;
}

// Recreate the video subsystem only when crossing between RTG and AGA.
static bool activateVideo( bool aga )
{
    const char *name = aga ? "AGA" : "CGX";
    if ( videoDriver( name ) )
    {
        return true;
    }
    if ( display && (display->flags&SDL_RESIZABLE) )
    {
        uiMaximized = window_remember_size( );
    }
    framePresenter.invalidate( );
    ui.release( );
    display = nullptr;
    if ( SDL_VideoInit( name, 0 ) < 0 )
    {
        return false;
    }
    SDL_EnableUNICODE( 1 );
    SDL_EnableKeyRepeat( SDL_DEFAULT_REPEAT_DELAY, SDL_DEFAULT_REPEAT_INTERVAL );
    if ( !aga )
    {
        window_load_icon( );
        SDL_EventState( SDL_SYSWMEVENT, SDL_ENABLE );
    }
    return true;
}

// Switch the SDL display to the requested mode.
static SDL_Surface *setmode( int w, int h, int b, bool full, bool resizable = false )
{
    if ( display && !(display->flags&SDL_OPENGL) && display->w == w && display->h == h &&
         display->format->BitsPerPixel == b &&
         bool( display->flags & SDL_FULLSCREEN ) == full &&
         bool( display->flags & SDL_RESIZABLE ) == resizable )
        return display;
    if ( display && (display->flags&SDL_RESIZABLE) && !resizable )
        uiMaximized = window_remember_size( );
    framePresenter.invalidate( );
    ui.release( );
    Uint32 flags = SDL_SWSURFACE | (full ? SDL_FULLSCREEN : 0) | (resizable ? SDL_RESIZABLE : 0);
    if ( full && b == 8 && videoDriver( "AGA" ) )
    {
        flags |= SDL_HWPALETTE;
    }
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
    window_add_iconify( );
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
    if ( !activateVideo( agaUI ) )
    {
        return false;
    }
    if ( agaUI )
    {
        if ( !setmode( uiWidth, uiHeight, 8, true ) )
        {
            return false;
        }
        ui.attach( display );
        drawUI( );
        return true;
    }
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
    SDL_WM_SetCaption( "DruidFire " DRUIDFIRE_VERSION, "DruidFire" );
    window_add_iconify( );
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
    logline( "Retrying UI after video/allocation failure" );
    ui.release( );
    display = nullptr;
    SDL_QuitSubSystem( SDL_INIT_VIDEO );
    if ( SDL_InitSubSystem( SDL_INIT_VIDEO ) < 0 )
        return false;
    SDL_EnableUNICODE( 1 );
    SDL_EnableKeyRepeat( SDL_DEFAULT_REPEAT_DELAY, SDL_DEFAULT_REPEAT_INTERVAL );
    if ( !agaUI )
    {
        window_load_icon( );
        SDL_EventState( SDL_SYSWMEVENT, SDL_ENABLE );
        uiMaximized = false;
        uiWidth = 280;
        uiHeight = 180;
    }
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
#include "result-browser.h"
#include "opengl.h"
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
        "; GCC " __VERSION__ "; O2; hard-float; no LTO; SDL12-RTG 1.2.15 r13";
    if ( !glTest( i ) )
        r.target += "; native32; static-pixel-layout";
    r.target += "; DruidFire " DRUIDFIRE_VERSION " build " AB_STRING( DRUIDFIRE_BUILD ) " (" DRUIDFIRE_REVISION ")";
    r.target += "; " + std::string( hw.system ) + "; Chip RAM " + number( hw.chip_kib ) +
                " KiB; Fast RAM " + number( hw.fast_kib ) + " KiB";
    if ( hw.vram_kib && !(useAGA&&graphicsTest( i )) )
    {
        r.target += "; VRAM " + number( hw.vram_kib ) + " KiB";
    }
    if ( graphicsTest( i ) )
    {
        if ( consoleOnly && !glTest( i ) )
        {
            r.test += " (offscreen)";
            r.target += "; output=offscreen";
        }
        else if ( !glTest( i ) )
        {
            r.target += useAGA ? "; output=AGA" : "; output=RTG";
            if ( useAGA )
            {
                r.graphics = "AGA";
            }
        }
        if ( !glTest( i ) )
            r.target += "; texture-layout=native-v1";
        r.rw = modeWidth( );
        r.rh = modeHeight( );
        r.rb = depths[depthIndex];
        r.fullscreen = fullscreen;
        if ( consoleOnly && i == firstVisual + vis::Geiss )
            r.rb = 8;
        r.target += std::string( "; renderer=" ) + rendererName( i ) +
                    "-v1; visibility=" + visibilityName( i ) + "-v1; cull=" + cullingName( i ) + "-v1";
        if ( glTest( i ) )
        {
            r.target += i == glOverlay ? "; output=SDL_OPENGLBLIT" : "; output=SDL_OPENGL";
            if ( i >= glImmediate && i <= glOverlay )
                r.target += "; torus=normals-v2";
            return r;
        }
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
        message = sessionPath[0] ? "Cannot store measurement. Check free RAM." :
                  "ERROR: could not append results CSV (disk full, read-only or incompatible header).";
        logline( message.c_str( ) );
        return false;
    }
    char summary[256];
    if ( r.status == "SKIPPED" || r.status == "ERROR" )
        snprintf( summary, sizeof( summary ), "%s: %s | %s", r.status.c_str( ), r.test.c_str( ), r.detail.c_str( ) );
    else
        snprintf( summary, sizeof( summary ), "%s: %s %.5g %s / %.3f s / %dx%dx%d", r.status.c_str( ),
                   r.test.c_str( ), r.value, r.unit.c_str( ), r.seconds, r.aw, r.ah, r.ab );
    if ( !sessionPath[0] )
    {
        logline( summary );
    }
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
    vis::Scene scene( r.rw, r.rh, vis::Effect( id - firstVisual ), consoleOnly ? nullptr : display->format );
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
    r.checksum = scene.checksum( );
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
    if ( glTest( i ) )
    {
        runOpenGL( i, r );
        return r;
    }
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
            if ( !activateVideo( useAGA ) || !setmode( r.rw, r.rh, r.rb, fullscreen ) )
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
        DemoWindow565 upload;
        DemoSurface32 surface( frame );
        if ( !consoleOnly && isDemo && demo::rendererVersion >= 2 )
        {
            surface.attach( display );
            upload.prepare( display );
        }
        const bool packedRoto = isDemo && effect == demo::Rotozoomer && !consoleOnly && !upload.active( ) &&
                     display && display->pixels && !SDL_MUSTLOCK( display ) &&
                     !(display->flags & (SDL_HWSURFACE | SDL_OPENGL | SDL_DOUBLEBUF)) &&
                     frame.w == display->w && frame.h == display->h &&
                     frame.outputBytes == display->format->BytesPerPixel &&
                     (frame.outputBytes == 1 || (frame.outputBytes == 2 && !(display->pitch & 1)));
        float lastRotoTime = 0;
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
        start = bench_now( );
        double fpsStart = start;
        unsigned fpsFrames = 0;
        do
        {
            double a = bench_now( );
            float animationSeconds = n ? static_cast<float>( a - start ) : 0.0f;
            if ( packedRoto )
            {
                lastRotoTime = animationSeconds;
                effects.drawPackedRoto( animationSeconds, display->pixels, display->pitch, frame.outputBytes );
            }
            else if ( isDemo )
                effects.drawTimed( effect, animationSeconds );
            else
                renderGraphics( frame, integer, i, n, animationSeconds );
            double b = bench_now( );
            if ( packedRoto )
            {
                SDL_UpdateRect( display, 0, 0, 0, 0 );
            }
            else if ( !presentFrame( ) )
            {
                r.status = "ERROR";
                r.detail = SDL_GetError( );
                break;
            }
            double c = bench_now( );
            renderTime += b - a;
            if ( !consoleOnly )
                presentTime += c - b;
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
                         bench_now( ) - start < duration );
        elapsed = bench_now( ) - start;
        iterations = n;
        r.value = n / elapsed;
        r.render = n ? 1000 * renderTime / n : 0;
        r.present = n ? 1000 * presentTime / n : 0;
        // Keep the final canvas and its checksum available to existing callers.
        if ( packedRoto )
        {
            effects.drawTimed( effect, lastRotoTime );
        }
        r.checksum = frame.checksum( );
        if ( r.status == "OK" )
        {
            r.detail = std::string( "Renderer " ) + rendererName( i ) + "; visibility " +
                       visibilityName( i ) + "; cull " + cullingName( i );
            if ( consoleOnly )
                r.detail += "; offscreen CPU raster";
            else
            {
                r.detail += (surface.active( ) || packedRoto) ? "; CPU raster directly on SDL software surface"
                                                             : "; CPU raster in target pixel format + surface copy";
                r.detail += useAGA ? " + AGA" : " + RTG";
            }
            if ( !consoleOnly )
                r.detail += "; fps includes polling; render/present separate";
            if ( isDemo && demo::dotTest( effect ) )
                r.detail += "; 8192 moving points";
        }
        if ( packedRoto )
        {
            r.target += "; upload=SDL-direct-packed-roto";
        }
        if ( surface.active( ) )
            r.target += "; upload=SDL-direct32-v1";
        if ( upload.active( ) )
            r.target += "; upload=RGB565-CGX-v1";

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
        while ( bench_now( ) - start < std::max( duration, 2.0 ) );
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
    if ( glTest( i ) )
        return type == 8 || (type==-2&&i==selected);
    return type == -1 || (type==-2&&i==selected) || (type==0&&(i<4||i==whetSingle)) ||
           (type==1&&i>=4&&i<=10) || (type==2&&i>=11&&i<=14) ||
           (type==3&&i>=15&&i<=22) || (type==4&&i>=23&&i<demo::firstTest) ||
           (type==5&&graphicsTest( i )) || (type==6&&i>=demo::firstTest&&i<firstVisual) ||
           (type==7&&i>=firstVisual&&i<graphicsEnd);
}

// Only graphics measurements depend on the display mode.
static int testPasses( int type, int id, bool sweep )
{
    if ( !chosenTest( type, id ) )
    {
        return 0;
    }
    return sweep && graphicsTest( id ) ? modeCount( ) : 1;
}

// Run the tests in the selected group.
static void runGroup( int type, bool sweep = false, bool interactive = false )
{
    const std::string started = interactive ? timestamp( ) : "";
    if ( interactive )
    {
        tabScroll[TabBenchmarks] = scroll;
    }
    const size_t firstOffset = sessionRows.sessionOffsets.size( );
    cancel = false;
    int oldres = resolution, olddepth = depthIndex;
    bool oldfull = fullscreen;
    bool ok = true;
    int skipped = 0, completed = 0;
    groupIndex = groupTotal = 0;
    for ( int i = 0; i < testCount; ++i )
    {
        groupTotal += testPasses( type, i, sweep );
    }
    for ( int pass = 0; pass < (sweep ? modeCount( ) : 1) && !cancel && !quit && ok; ++pass )
    {
        if ( sweep && useAGA )
        {
            resolution = pass;
        }
        else if ( sweep )
        {
            resolution = pass / 6;
            depthIndex = pass % 3;
            fullscreen = (pass/3) % 2;
        }
        for ( int row = 0; row < testCount && !cancel && !quit && ok; row++ )
        {
            int i = testAtRow( row );
            if ( pass < testPasses( type, i, sweep ) )
            {
                ++groupIndex;
                Result r = runTest( i, true );
                if ( r.status == "SKIPPED" )
                    ++skipped;
                ok = record( r );
                if ( ok && r.status == "OK" )
                {
                    ++completed;
                }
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
    if ( ok && skipped && completed )
        message = number( skipped ) + " skipped. See requirements or result details.";
    if ( cancel )
        message = "Stopped. Completed measurements are available in Results.";
    if ( interactive && completed > 0 && !quit )
    {
        viewRun( firstOffset, started );
        if ( ok )
        {
            message = std::string( cancel ? "Stopped. " : "" ) + number( completed ) + " done, " +
                      number( skipped ) + " skipped. Save before exit.";
        }
    }
    drawUI( );
}

// Handle an interface action.
static void action( int id )
{
    if ( id >= 1000 )
    {
        int row = id - 1000;
        if ( browsingServer( ) )
        {
            if ( row < (int)serverPage.size( ) )
            {
                openServerSet( serverPage[row] );
            }
            return;
        }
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
            if ( row < int( localPage.size( ) ) && searchText == submittedSearch )
            {
                bool comparing = picker == SetPicker::Compare;
                chooseSet( localPage[row].index );
                if ( !comparing && picker == SetPicker::Closed )
                {
                    openedOnline = false;
                    referenceFile.clear( );
                    referenceSet = {};
                    clearFilters( );
                }
            }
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
        editingOnlineName = false;
        namingSet = false;
        picker = SetPicker::Closed;
        filterMenu = -1;
        if ( tab == TabResults )
        {
            searchText.clear( );
            if ( !historyLoaded )
            {
                reloadHistory( );
            }
            listLocal( false );
        }
        return;
    }
    if ( id == 200 )
    {
        rejected.clear( );
        hardware_read( &hw );
        message = "Hardware information refreshed.";
    }
    if ( id == 247 )
    {
        selectOnlineName = !editingOnlineName;
        editingOnlineName = true;
        message = "Edit the name, then click Send.";
        return;
    }
    if ( id == 254 && !agaUI && !agaModes.empty( ) )
    {
        selectOutput( !useAGA );
        message = useAGA ? "AGA: 8-bit fullscreen. OpenGL requires RTG." : "RTG settings restored.";
    }
    if ( id == 201 )
    {
        resolution = (resolution+1) % (useAGA ? modeCount( ) : rtgSizes);
    }
    if ( id == 202 && !useAGA )
    {
        depthIndex = (depthIndex+1) % 3;
    }
    if ( id == 203 && !useAGA )
    {
        fullscreen = !fullscreen;
    }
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
            runGroup( -2, false, true );
        else
            message = reason;
    }
    if ( id == 206 )
        runGroup( -1, false, true );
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
        runGroup( id - 210, false, true );
    if ( id == 215 )
    {
        runGroup( -1, true, true );
    }
    if ( id == 218 )
        runGroup( 6, false, true );
    if ( id == 219 )
        runGroup( 7, false, true );
    if ( id == 220 )
        runGroup( 8, false, true );
    if ( id == 221 || id == 222 )
    {
        bool compare = id == 222 || picker == SetPicker::OnlineCompare || picker == SetPicker::Compare;
        if ( id == 222 )
        {
            searchText.clear( );
        }
        listLocal( compare );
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
    if ( id == 252 )
    {
        referenceFile.clear( );
        referenceSet = {};
        resetResultView( );
        return;
    }
    if ( id == 253 )
    {
        message = open_results_viewer( ) ? "Opened " RESULT_VIEWER_URL : "Open manually " RESULT_VIEWER_URL;
        return;
    }
    if ( id == 249 && onlineEnabled && !openedOnline )
    {
        showUpload( );
        return;
    }
    if ( id == 250 )
    {
        editingOnlineName = false;
        if ( picker == SetPicker::Load || picker == SetPicker::OnlineLoad )
        {
            tab = TabBenchmarks;
        }
        namingSet = false;
        resetResultView( );
        if ( tab == TabBenchmarks )
        {
            scroll = tabScroll[tab];
        }
        message.clear( );
        return;
    }
    if ( id == 242 && !browsingServer( ) )
    {
        listLocal( picker == SetPicker::Compare );
        return;
    }
    if ( id == 241 || id == 242 )
    {
        if ( id == 241 )
        {
            editingOnlineName = false;
            picker = picker == SetPicker::Compare || picker == SetPicker::OnlineCompare
                         ? SetPicker::OnlineCompare : SetPicker::OnlineLoad;
            namingSet = false;
            filterMenu = -1;
            serverPage.clear( );
            pageCursors.clear( );
            serverHasNext = false;
            scroll = 0;
        }
        if ( fetchServerPage( searchText, "" ) )
        {
            pageCursors.assign( 1, "" );
        }
        return;
    }
    if ( id == 243 || id == 244 )
    {
        if ( id == 243 && pageCursors.size( ) > 1 &&
             fetchServerPage( submittedSearch, pageCursors[pageCursors.size( ) - 2] ) )
        {
            pageCursors.pop_back( );
        }
        if ( id == 244 && serverHasNext && !serverPage.empty( ) )
        {
            std::string after = serverPage.back( ).id;
            if ( fetchServerPage( submittedSearch, after ) )
            {
                pageCursors.push_back( after );
            }
        }
        return;
    }
    if ( id == 240 && picker == SetPicker::Upload && onlineEnabled && !openedOnline )
    {
        auto first = draftOnlineName.find_first_not_of( ' ' );
        if ( first == std::string::npos )
        {
            message = "Enter a name to send this result.";
            return;
        }
        std::string onlineName = draftOnlineName.substr( first, draftOnlineName.find_last_not_of( ' ' ) - first + 1 );
        const CsvRows &rows = primaryRows( );
        if ( rows.empty( ) )
        {
            message = "No measurements to send.";
            return;
        }
        ResultServer server;
        if ( !server.read( ) )
        {
            return;
        }
        message = std::string( "Sending to " ) + server.host + "...";
        drawUI( );
        bool prepare = rows.session || (!onlineName.empty( ) && onlineName != rows.name);
        CsvFile csv( prepare ? tmpfile( ) : fopen( rows.path.c_str( ), "rb" ) );
        if ( prepare && !write_upload_csv( csv.f, rows, onlineName ) )
        {
            message = "Cannot prepare selected measurements for upload.";
            return;
        }
        const char *error = upload_result_file( csv.f, server.host, server.port, server.path );
        if ( error )
        {
            message = error;
            return;
        }
        action( 250 );
        message = "Sent: " + onlineName;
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
    if ( iconified )
    {
        if ( e.type == SDL_ACTIVEEVENT && e.active.gain && (e.active.state & SDL_APPACTIVE) )
        {
            iconified = false;
            window_size_limits( );
            window_add_iconify( );
            return true;
        }
        return false;
    }
    if ( iconifyClick( e ) )
    {
        iconifyPending = true;
        return false;
    }
    if ( e.type == SDL_VIDEORESIZE )
    {
        hoveredHelp = nullptr;
        hoveredTest = -1;
        if ( !resizeUI( e.resize.w, e.resize.h ) )
        {
            quit = true;
            logline( "FAIL: UI resize" );
            return false;
        }
        scrollbar.dragging = false;
        return true;
    }
    if ( e.type == SDL_ACTIVEEVENT && !e.active.gain && (hoveredTest>=0||hoveredHelp) )
    {
        hoveredTest = -1;
        hoveredHelp = nullptr;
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
            hoveredHelp = nullptr;
            scroll = scrollbar.value;
            return true;
        }
        int next = -1;
        const char *help = nullptr;
        if ( !scrollbar.dragging )
        {
            for ( const auto &b : buttons )
            {
                if ( e.motion.x >= b.x && e.motion.x < b.x + b.w &&
                     e.motion.y >= b.y && e.motion.y < b.y + b.h )
                {
                    help = b.help;
                    if ( tab == TabBenchmarks && b.id >= 300 && b.id < 300 + testCount )
                    {
                        next = b.id - 300;
                    }
                    break;
                }
            }
        }
        if ( hoveredTest != next || hoveredHelp != help )
        {
            hoveredTest = next;
            hoveredHelp = help;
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
        bool hadHint = hoveredTest >= 0 || hoveredHelp;
        hoveredHelp = nullptr;
        hoveredTest = -1;
        if ( e.button.button == 4 || e.button.button == 5 )
        {
            int old = scroll;
            scroll += e.button.button == 4 ? -3 : 3;
            clampScroll( );
            return hadHint || old != scroll;
        }
        if ( e.button.button == 1 )
        {
            if ( picker != SetPicker::Upload && scrollbar.press( e.button.x, e.button.y ) )
            {
                scroll = scrollbar.value;
                return true;
            }
            auto copy = buttons;
            for ( auto &b : copy )
                if ( e.button.x >= b.x && e.button.x < b.x + b.w && e.button.y >= b.y &&
                     e.button.y < b.y + b.h )
                {
                    action( b.id );
                    return true;
                }
        }
        return hadHint;
    }
    if ( e.type == SDL_KEYDOWN )
    {
        hoveredTest = -1;
        hoveredHelp = nullptr;
        SDLKey k = e.key.keysym.sym;
        if ( editingOnlineName )
        {
            if ( k == SDLK_RETURN || k == SDLK_KP_ENTER )
            {
                editingOnlineName = false;
            }
            else if ( k == SDLK_ESCAPE )
            {
                action( 250 );
            }
            else if ( k == SDLK_BACKSPACE && !draftOnlineName.empty( ) )
            {
                if ( selectOnlineName )
                {
                    draftOnlineName.clear( );
                }
                else
                {
                    draftOnlineName.pop_back( );
                }
                selectOnlineName = false;
            }
            else if ( e.key.keysym.unicode >= 32 && e.key.keysym.unicode < 127 && (selectOnlineName||draftOnlineName.size( )<48) )
            {
                if ( selectOnlineName )
                {
                    draftOnlineName.clear( );
                    selectOnlineName = false;
                }
                draftOnlineName += char( e.key.keysym.unicode );
            }
            return true;
        }
        if ( tab == TabResults && inCatalogue( ) )
        {
            if ( k == SDLK_RETURN || k == SDLK_KP_ENTER )
            {
                action( 242 );
                return true;
            }
            if ( k == SDLK_BACKSPACE )
            {
                if ( !searchText.empty( ) )
                {
                    searchText.pop_back( );
                }
                return true;
            }
            if ( e.key.keysym.unicode >= 32 && e.key.keysym.unicode < 127 )
            {
                if ( searchText.size( ) < 96 )
                {
                    searchText += char( e.key.keysym.unicode );
                }
                return true;
            }
        }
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
            action( 250 );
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

struct AppResources {

    // Release application resources at shutdown.
    ~AppResources( )
    {
        if ( sessionPath[0] )
        {
            remove( sessionPath );
        }
        framePresenter.invalidate( );
        frame.release( );
        ui.release( );
        SDL_Quit( );
        if ( logfile )
        {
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
    bool updateCheck = true;
    bool baseline = false;
    bool benchmarkFill = false;
    bool explicitResults = false;
    for ( int i = 1; i < argc; i++ )
    {
        if ( !strcmp( argv[i], "--offline" ) )
        {
            onlineEnabled = false;
        }
        else if ( !strcmp( argv[i], "--no-update-check" ) )
        {
            updateCheck = false;
        }
        else if ( !strcmp( argv[i], "--ui-8bit" ) )
            uiDepth = 8;
        else if ( !strcmp( argv[i], "--compact" ) )
            uiMaximized = false;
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
        else if ( !strcmp( argv[i], "--benchmark-fill" ) )
            benchmarkFill = true;
        else if ( !strcmp( argv[i], "--benchmark-all" ) )
            baseline = true;
        else if ( !strcmp( argv[i], "--results" ) && i + 1 < argc )
        {
            csvPath = argv[++i];
            explicitResults = true;
        }
        else if ( !strcmp( argv[i], "--label" ) && i + 1 < argc )
            label = argv[++i];
    }
    if ( !explicitResults )
    {
        startSession( );
    }
    AppResources resources;
    logfile = fopen( "last-run.log", "w" );
    if ( logfile )
        setvbuf( logfile, 0, _IONBF, 0 );
    if ( SDL_Init( SDL_INIT_VIDEO | SDL_INIT_TIMER ) < 0 || !detectOutputs( ) )
    {
        logline( SDL_GetError( ) );
        return 20;
    }
    if ( onlineEnabled )
    {
        CsvFile config( "PROGDIR:server.txt" );
        onlineEnabled = config.f != nullptr;
    }
    if ( !agaUI )
    {
        window_load_icon( );
        SDL_EventState( SDL_SYSWMEVENT, SDL_ENABLE );
    }
    desktopDepth = SDL_GetVideoInfo( )->vfmt->BitsPerPixel;
    if ( !uiDepth )
        uiDepth = desktopDepth;
    if ( !restore( ) )
    {
        logline( "FAIL UI allocation/video" );
        return 20;
    }
    SDL_EnableUNICODE( 1 );
    SDL_EnableKeyRepeat( SDL_DEFAULT_REPEAT_DELAY, SDL_DEFAULT_REPEAT_INTERVAL );
    hardware_read( &hw );
    FILE *info = fopen( "hardware.txt", "w" );
    if ( info )
    {
        for ( int t = 0; t < INFO_SECTIONS; t++ )
            for ( int i = 0; i < hw.count[t]; i++ )
                fprintf( info, "%s\n", hw.lines[t][i] );
        fclose( info );
    }
    tab = TabBenchmarks;
    if ( onlineEnabled && updateCheck )
    {
        drawUI( );
        startupUpdateCheck( );
    }
    if ( benchmarkFill )
    {
        selected = 15;
        scroll = 10;
        runGroup( -2, false, true );
    }
    if ( baseline )
    {
        tab = TabBenchmarks;
        runGroup( -1, false, true );
    }
    drawUI( );
    while ( !quit )
    {
        if ( iconifyPending )
        {
            iconifyPending = false;
            window_prepare_zoom( window_remember_size( ) );
            iconified = SDL_WM_IconifyWindow( ) != 0;
            if ( !iconified )
            {
                message = std::string( "Could not iconify: " ) + SDL_GetError( );
                drawUI( );
            }
        }
        SDL_Event e;
        if ( !iconified && tab == TabBenchmarks )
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
        if ( dirty && !quit && !iconified )
            drawUI( );
    }
    return 0;
}
#endif
