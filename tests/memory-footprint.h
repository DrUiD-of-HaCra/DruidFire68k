// Real benchmark entry points, without growing the results history between samples.
static void memoryCheckpoint( const char *phase, int round = 0, int test = -1 )
{
    MemorySnapshot m;
    memory_snapshot( &m );
    fprintf(
        logfile,
        "MEM %s round=%d test=%d chip=%u chip_largest=%u fast=%u fast_largest=%u ui=%dx%d frame=%dx%d\n",
        phase, round, test, m.chip, m.chip_largest, m.fast, m.fast_largest, ui.w, ui.h, frame.w, frame.h );
}

// Verify memory footprint behavior.
static bool memoryFootprintTest( )
{
    fprintf( logfile, "rows=%u canvas=%u string=%u pitch=%u\n", unsigned( history.size( ) ),
              unsigned( sizeof( Canvas ) ), unsigned( sizeof( std::string ) ),
              unsigned( display->pitch ) );
    fprintf( logfile, "UI depth=%u logical_plane=%lu bytes\n", display->format->BitsPerPixel,
              (unsigned long)display->pitch * display->h );
    memoryCheckpoint( "history" );
    resolution = 0;
    depthIndex = 2;
    fullscreen = false;
    duration = .04;
    for ( int round = 1; round <= 3; round++ )
    {
        for ( int row = 0; row < testCount; row++ )
        {
            int id = testAtRow( row );
            Result r = runTest( id, true );
            memoryCheckpoint( "released", round, id );
            if ( round == 1 )
                fprintf( logfile, "STACK after %d main=%u bytes\n", id, stack_probe_used( ) );
            if ( r.status != "OK" || frame.p || frame.depth || frame.texture || frame.nativeTexture ||
                 frame.sky || (graphicsTest( id )&&ui.surface) || SDL_WasInit( SDL_INIT_AUDIO ) ||
                 quit || cancel )
            {
                fprintf( logfile, "FAIL %s: %s %s\n", tests[id].name, r.status.c_str( ), r.detail.c_str( ) );
                return false;
            }
        }
        if ( !restore( ) )
            return false;
        memoryCheckpoint( "restored", round );
    }
    SDL_Event esc = {};
    esc.type = SDL_KEYDOWN;
    esc.key.keysym.sym = SDLK_ESCAPE;
    SDL_PushEvent( &esc );
    Result stopped = runTest( 30 );
    if ( stopped.status != "CANCELLED" || frame.p || frame.sky || !ui.surface || !uiPixelsMatch( ) )
        return false;
    memoryCheckpoint( "cancelled" );
    logline( "PASS: per-test resource lifetime" );
    return true;
}

// Capacity probe: errors are reported per setup. A smaller subsequent test
// must still work when a large mode was rejected.
static bool visualRequirementsTest( )
{
    resolution = 0;
    depthIndex = 2;
    fullscreen = false;
    duration = .02;
    SetupResources limited;
    limited.free = 12 * 1024 * 1024;
    limited.block = 3 * 1024 * 1024;
    if ( unavailable( 10, limited ).find( "Fragmented" ) == std::string::npos )
        return false;
    limited.free = 6 * 1024 * 1024;
    limited.block = limited.free;
    if ( unavailable( 10, limited ).find( "Too little" ) == std::string::npos )
        return false;
    if ( !unavailable( 4, limited ).empty( ) )
        return false;
    // Same 128th synthetic frame as VisBench; hashes cover every source pixel.
    const unsigned hashes[] = { 0x53146f07, 0x15877f22, 0x7f0e01c4, 0x689f8cde };
    for ( int fx = 0; fx < vis::Count; ++fx )
    {
        vis::Scene scene( 320, 256, vis::Effect( fx ) );
        if ( !scene.prepare( ) )
            return false;
        if ( fx == vis::Geiss )
        {
            unsigned pcm = 2166136261u;
            for ( unsigned i = 0; i < scene.layout.wave; ++i )
                pcm = (pcm^Uint8( scene.waves[i] )) * 16777619u;
            if ( pcm != 0x37a9d4a7u )
            {
                fprintf( logfile, "FAIL visualizer PCM checksum %08x\n", pcm );
                return false;
            }
        }
        for ( int n = 0; n < 128; ++n )
            scene.render( n );
        const auto *pixels = static_cast<const unsigned char *>( scene.pixels( ) );
        unsigned hash = 2166136261u;
        for ( int j = 0; j < 320 * 256 * (fx == vis::Geiss ? 1 : 4); ++j )
            hash = (hash^pixels[j]) * 16777619u;
        if ( hash != hashes[fx] )
        {
            fprintf( logfile, "FAIL visual %d checksum %08x expected %08x\n", fx, hash, hashes[fx] );
            return false;
        }
    }
    // A constrained machine rejects the large Geiss map before a video switch.
    resolution = 6;
    fullscreen = true;
    SetupResources setup;
    std::string reason = unavailable( firstVisual, setup );
    if ( !reason.empty( ) )
    {
        unsigned switches = modeChanges;
        Result heavy = runTest( firstVisual );
        if ( heavy.status != "SKIPPED" || heavy.detail != reason || modeChanges != switches ||
             !fields( heavy )[18].empty( ) )
            return false;
        fprintf( logfile, "PASS: %s skipped before opening display: %s\n", tests[firstVisual].name,
                  reason.c_str( ) );
    }
    // Exercise the same list, hover and category controls used interactively.
    tab = TabBenchmarks;
    if ( !reason.empty( ) )
    {
        selected = firstVisual;
        scroll = rowForTest( firstVisual );
        drawUI( );
        for ( const auto &b : buttons )
            if ( b.id == 205 )
                return false;
        auto row = std::find_if( buttons.begin( ), buttons.end( ), []( const Button &b )
                                 {
            return b.id == 300 + firstVisual;
        } );
        if ( row == buttons.end( ) )
            return false;
        SDL_Event motion = {};
        motion.type = SDL_MOUSEMOTION;
        motion.motion.x = row->x + 4;
        motion.motion.y = row->y + 3;
        if ( !uiEvent( motion ) || hoveredTest != firstVisual )
            return false;
        drawUI( );
        SDL_SaveBMP( display, "requirements-tooltip.bmp" );
        hoveredTest = -1;
    }
    resolution = 0;
    fullscreen = false;
    drawUI( );
    if ( std::none_of( buttons.begin( ), buttons.end( ), []( const Button &b )
                       {
             return b.id == 219;
         } ) )
    {
        logline( "FAIL: Visualizers button missing at 320x256" );
        return false;
    }
    for ( depthIndex = 0; depthIndex < 3; ++depthIndex )
    {
        for ( int id = firstVisual; id < graphicsEnd; ++id )
        {
            Result r = runTest( id, true );
            if ( r.status != "OK" || r.ab != depths[depthIndex] || r.iterations < 1 || frame.p )
            {
                fprintf( logfile, "FAIL visual %d depth %d: %s %s\n", id, depths[depthIndex],
                          r.status.c_str( ), r.detail.c_str( ) );
                return false;
            }
        }
        if ( !restore( ) )
            return false;
    }
    depthIndex = 2;
    logline( "PASS: visualizer requirements, reference pixels and all three display depths" );
    return true;
}

// Verify setup footprint behavior.
static bool setupFootprintTest( )
{
    if ( !visualRequirementsTest( ) )
        return false;
    duration = .01;
    integerRenderer = false;
    visibility = Visibility::ZBuffer;
    for ( int id : { 9, 10 } )
    {
        auto r = runTest( id );
        fprintf( logfile, "RAM %d %s %s\n", id, r.status.c_str( ), r.detail.c_str( ) );
    }
    for ( resolution = 0; resolution < 7 && !quit; ++resolution )
        for ( depthIndex = 0; depthIndex < 3 && !quit; ++depthIndex )
        {
            for ( int full = 0; full <= 1 && !quit; ++full )
            {
                fullscreen = full;
                memoryCheckpoint( "before-mode" );
                auto r = runTest( 30, true );
                int w = 0, h = 0;
                if ( !fullscreen && display )
                    window_client_size( &w, &h );
                fprintf( logfile, "MODE %dx%dx%d full=%d %s client=%dx%d %s\n", r.rw, r.rh, r.rb, full,
                          r.status.c_str( ), w, h, r.detail.c_str( ) );
                if ( !restore( ) )
                    return false;
            }
        }
    resolution = 0;
    depthIndex = 2;
    fullscreen = false;
    auto recovered = runTest( 15 );
    bool ok = !quit && recovered.status == "OK" && uiPixelsMatch( );
    logline( ok ? "PASS: setup sweep returned to UI" : "FAIL: setup sweep recovery" );
    return ok;
}
