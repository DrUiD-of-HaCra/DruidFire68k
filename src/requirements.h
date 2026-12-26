// Peak simultaneous working allocations, in addition to the resident program,
// its stack and OS structures. Optional upload optimizations are not required.
struct MemoryBudget {
    unsigned total = 0, largest = 0, count = 0, planes[MEMORY_BLOCK_COUNT] = {};

    // Account for an allocation in the workload memory budget.
    void add( unsigned bytes )
    {
        if ( !bytes )
            return;
        total += bytes;
        largest = std::max( largest, bytes );
        if ( count < MEMORY_BLOCK_COUNT )
            planes[count++] = bytes;
    }

    // Necessary capacity at each allocation size. Multiple small physical
    // chunks cannot be combined into either of memcpy's two 4 MiB arrays.
    unsigned missingBlock( const unsigned *chunks, unsigned &required ) const
    {
        for ( unsigned i = 0; i < count; ++i )
        {
            unsigned need = 0, slots = 0, bytes = planes[i];
            for ( unsigned j = 0; j < count; ++j )
                need += planes[j] >= bytes;
            for ( unsigned j = 0; j < MEMORY_BLOCK_COUNT && slots < need; ++j )
                slots += chunks[j] / bytes;
            if ( slots < need )
            {
                required = need;
                return bytes;
            }
        }
        return 0;
    }
};

// Estimate the allocations needed for a benchmark configuration.
static MemoryBudget workloadBudget( int id, int w, int h )
{
    MemoryBudget b;
    if ( id >= 4 && id <= 10 )
    {
        const unsigned sizes[] = { 1024, 4096, 16384, 65536, 262144, 4194304, 4194304 };
        b.add( sizes[id - 4] );
        b.add( sizes[id - 4] );
    }
    if ( id == 14 )
        b.add( 4096 );
    if ( !graphicsTest( id ) )
        return b;
    if ( glTest( id ) )
    {
        if ( id == glBoing )
            b.add( 256 * 256 * 4 );
        if ( id == glCanyon )
        {
            b.add( sizeof( glbench::Canyon ) );
            b.add( glbench::Canyon::texels * sizeof( Uint32 ) );
        }
        else if ( id >= glImmediate )
        {
            b.add( sizeof( glbench::Torus ) );
            b.add( id == glStream ? 2 * 64 * 64 * 4 : 64 * 64 * 4 );
        }
        if ( id == glOverlay )
            b.add( w * h * 4 );
        return b;
    }
    if ( id >= firstVisual )
    {
        vis::Layout( w, h, vis::Effect( id - firstVisual ) ).budget( b );
        return b;
    }
    unsigned pixels = w * h;
    b.add( 4 * pixels );
    if ( id < demo::firstTest )
    {
        if ( id >= 22 && (id<=23||visibility==Visibility::ZBuffer) )
            b.add( 4 * pixels );
        if ( (id>=19&&id<=21) || (id>=25&&!integerRenderer) )
        {
            b.add( 256 * 1024 );
            b.add( 512 * 1024 );
        }
        if ( id == 30 )
            b.add( sizeof( CubeMap ) );
        return b;
    }
    auto effect = demo::Effect( id - demo::firstTest );
    using namespace demo;
    switch ( effect )
    {
    case DotVectors:
    case DotTrails:
        b.add( 8192 * sizeof( fast::Vec ) );
        break;
    case VectorballTorus:
        b.add( 192 * sizeof( fast::Vec ) );
        [[fallthrough]];
    case VectorballDancer: {
        unsigned texels = 0, rows = 0;
        for ( int n = 0; n < 8; n++ )
        {
            int side = 2 * std::max( 1, std::min( w, h ) * (5+3*n) / 256 ) + 1;
            texels += side * side;
            rows += side;
        }
        b.add( texels * 4 );
        b.add( rows * 2 );
        break;
    }
    case Plasma:
        b.add( 4 * w );
        b.add( 16384 );
        b.add( 2 * w * (h/2+1) );
        break;
    case Rotozoomer:
        b.add( 65536 );
        break;
    case TextureTunnel:
        b.add( 131072 );
        b.add( 2 * pixels );
        break;
    case PrestigeTornado: {
        int longest = std::max( w, h ), scale = std::min( 320, longest );
        int fw = w * scale / longest, fh = h * scale / longest;
        b.add( 65536 );
        b.add( 8 * fw * fh );
        b.add( (fw+1) * (fh+1) );
        b.add( (fw+1) * (fh+1) );
        break;
    }
    case CarpetZoom:
        b.add( 2 * w );
        b.add( 2 * h );
        break;
    case BumpLogo:
        b.add( 2 * pixels );
        b.add( 4 * w );
        b.add( h );
        break;
    case ReliefTorus:
        b.add( 4 * pixels );
        b.add( 512 * sizeof( fast::Vec ) );
        b.add( sizeof( fast::Renderer ) );
        [[fallthrough]];
    case LitRotozoomer:
        b.add( 65536 );
        b.add( 16384 );
        break;
    default:
        break;
    }
    return b;
}

struct SetupResources {
    unsigned free = 0, block = 0, reclaim = 0, chunks[MEMORY_BLOCK_COUNT] = {};
    int w = modeWidth( ), h = modeHeight( ), bits = depths[depthIndex], native = 0;
    int desktopW = 0, desktopH = 0;
    bool alreadyOpen = false;

    // Capture the resources available for the selected setup.
    SetupResources( )
    {
        public_memory_blocks( &free, chunks );
        block = chunks[0];
        if ( consoleOnly )
            return;
        alreadyOpen = display && !(display->flags&(SDL_RESIZABLE|SDL_OPENGL)) && display->w == w && display->h == h &&
                      display->format->BitsPerPixel == bits &&
                      bool( display->flags & SDL_FULLSCREEN ) == fullscreen;
        // The Workbench interface remains on CGX while the user selects AGA modes.
        native = useAGA ? 8 : SDL_VideoModeOK( w, h, bits, SDL_SWSURFACE | (fullscreen ? SDL_FULLSCREEN : 0) );
        if ( display && !alreadyOpen && display->pixels && !(display->flags&SDL_HWSURFACE) )
            reclaim = unsigned( display->pitch ) * display->h;
        if ( !fullscreen )
            public_screen_size( &desktopW, &desktopH );
    }

    // Account for display buffer allocations.
    void addScreen( MemoryBudget &b ) const
    {
        b.add( w * h * ((bits+7)/8) );
        if ( native && native != bits )
            b.add( w * h * ((native+7)/8) );
    }
};

struct RejectedSetup {
    int test, mode;
    std::string reason;
    unsigned free, block;
    bool memory;
};
static std::vector<RejectedSetup> rejected;
constexpr int screenFailure = -1, clientFailure = -2;

// Group configurations that share the same setup failure.
static int rejectionKey( int test )
{
    if ( test == 14 )
        return 0;
    return test < 0 || glTest( test ) ? screenKey( ) : selectedMode( );
}

// Cache a failed setup and its reason.
static void rememberFailure( int test, const std::string &reason )
{
    SetupResources setup;
    bool memory =
        reason.find( "allocat" ) != std::string::npos || reason.find( "memory" ) != std::string::npos;
    RejectedSetup failure = { test, rejectionKey( test ), reason, setup.free, setup.block, memory };
    for ( auto &entry : rejected )
        if ( entry.test == test && entry.mode == failure.mode )
        {
            entry = failure;
            return;
        }
    rejected.push_back( failure );
}

// Express a memory size in KiB.
static std::string kib( unsigned bytes )
{
    return number( (bytes+1023) / 1024 ) + " KiB";
}

// Determine why a benchmark configuration cannot run.
static std::string unavailable( int id, const SetupResources &s )
{
    if ( id == 14 && !strcmp( hw.audio, "AHI unavailable" ) )
        return "AHI device unavailable";
    if ( glTest( id ) && (useAGA || (consoleOnly&&videoDriver( "AGA" ))) )
    {
        return "OpenGL requires RTG";
    }
    if ( glTest( id ) && s.bits == 8 )
        return "OpenGL needs 16 or 32 bits";
    if ( glTest( id ) && !fullscreen && desktopDepth && s.bits != desktopDepth )
        return "OpenGL window needs Workbench depth (" + number( desktopDepth ) + " bits) or fullscreen";
    for ( const auto &entry : rejected )
    {
        if ( entry.memory && (s.free/1024>entry.free/1024||s.block/1024>entry.block/1024) )
            continue;
        bool software = graphicsTest( id ) && !glTest( id );
        if ( (entry.test==id||(entry.test==screenFailure&&software)||
               (entry.test==clientFailure&&software&&id>=demo::firstTest)) &&
             entry.mode == rejectionKey( entry.test ) )
            return entry.reason + " (F5 to recheck)";
    }
    MemoryBudget b = workloadBudget( id, s.w, s.h );
    unsigned reclaim = 0;
    if ( graphicsTest( id ) && !consoleOnly )
    {
        if ( !glTest( id ) && !s.native && !s.alreadyOpen )
            return "SDL cannot open this display mode";
        if ( id >= demo::firstTest && !fullscreen && s.desktopW && (s.w>s.desktopW||s.h>s.desktopH) )
            return "Frame exceeds Workbench client limit " + number( s.desktopW ) + "x" +
                   number( s.desktopH );
        if ( !s.alreadyOpen && !glTest( id ) )
        {
            s.addScreen( b );
            reclaim = s.reclaim;
        }
    }
    if ( b.total > s.free + reclaim )
        return "Too little RAM: need " + kib( b.total ) + ", available " + kib( s.free + reclaim );
    if ( b.largest > s.block + reclaim )
        return "Fragmented RAM: need block " + kib( b.largest ) + ", available " + kib( s.block + reclaim );
    // Switching modes can coalesce old SDL allocations. Check individual
    // holes again after SDL has released them and opened the requested mode.
    unsigned required = 0;
    if ( !reclaim )
        if ( unsigned bytes = b.missingBlock( s.chunks, required ) )
            return "Fragmented RAM: need " + number( required ) + " blocks of at least " + kib( bytes );
    return {};
}

// Describe the resources needed by the selected workload.
static std::string requirementText( int id, const SetupResources &s )
{
    MemoryBudget b = workloadBudget( id, s.w, s.h );
    if ( graphicsTest( id ) && !glTest( id ) )
        s.addScreen( b );
    std::string text = b.total ? "Extra RAM >= " + kib( b.total ) + "; block >= " + kib( b.largest )
                               : "Resident RAM/stack; small working set";
    if ( id >= 4 && id <= 10 )
        text += " (2 blocks)";
    text += " | " BENCH_TARGET "+FPU";
    if ( graphicsTest( id ) )
    {
        text += useAGA ? " | SDL/AGA " : " | SDL/RTG ";
        text += number( s.w ) + "x" + number( s.h ) + "x" + number( s.bits ) + (fullscreen ? " full" : " window");
    }
    if ( graphicsTest( id ) && id >= demo::firstTest && !fullscreen )
        text += "; full client";
    if ( id == 14 )
        text += " | AHI stereo S16, 22050 Hz";
    if ( glTest( id ) )
        text += " | MiniGL + 3D driver, driver memory extra";
    if ( id >= firstVisual && id < graphicsEnd )
        text += " | synthetic audio";
    return text;
}
