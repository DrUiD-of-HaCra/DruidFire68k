// The preview owns a fresh frame after the timed group returns to the UI.
static bool demoDisplayTest( )
{
    const int count = demo::effectCount;
    for ( int bits = 0; bits < 3; bits++ )
    {
        depthIndex = bits;
        fullscreen = false;
        size_t before = history.size( );
        runGroup( 6 );
        if ( quit || cancel || history.size( ) != before + count )
            return false;
        auto recorded = testRows( history );
        if ( recorded.size( ) != before + count )
            return false;
        for ( int id = 0; id < count; id++ )
        {
            const auto &row = recorded[before + id];
            if ( row[2] != tests[testAtRow( rowForTest( demo::firstTest ) + id )].name ||
                 row[3] != "Demo Scene Effects" || row[17] != "OK" ||
                 atoi( row[15].c_str( ) ) != depths[bits] )
                return false;
        }
    }
    if ( !setmode( 320, 256, 32, false ) || !frame.resize( 320, 256 ) )
        return false;
    ab::Canvas sheet;
    constexpr int cols = 3, cellHeight = 276;
    if ( !sheet.resize( cols * frame.w, (count+cols-1) / cols * cellHeight, false ) )
        return false;
    sheet.clear( 0x151825 );
    for ( int i = 0; i < count; i++ )
    {
        auto effect = demo::Effect( i );
        demo::Effects effects( frame );
        if ( !effects.prepare( effect ) )
            return false;
        unsigned pose = effect == demo::VectorballDancer ? 60 : effect == demo::SineScroller ? 40 : 80;
        unsigned first = effect == demo::PrestigeTornado ? 0 : pose;
        for ( unsigned n = first; n <= pose; n++ )
            effects.draw( effect, n, 2048 );
        if ( !show( frame ) )
            return false;
        int left = i % cols * frame.w, top = i / cols * cellHeight;
        for ( int y = 0; y < frame.h; y++ )
            for ( int x = 0; x < frame.w; x++ )
                sheet.p[(top+y) * sheet.w + left + x] = frame.decode( frame.p[y * frame.w + x] );
        sheet.text( left + 6, top + frame.h + 4, tests[demo::firstTest + i].name, 0xffffff );
        unsigned check = frame.checksum( );
        // Sample a separated pose: adjacent integer sprite positions can coincide
        // at the turning point of the dancer's stride.
        effects.draw( effect, pose + 17, 2048 );
        if ( frame.checksum( ) == check )
        {
            logline( tests[demo::firstTest + i].name );
            return false;
        }
    }
    SDL_Surface *surface = SDL_CreateRGBSurfaceFrom( sheet.p, sheet.w, sheet.h, 32, sheet.w * 4, sheet.rmask,
                                                      sheet.gmask, sheet.bmask, 0 );
    if ( !surface )
        return false;
    bool saved = SDL_SaveBMP( surface, "build/demo-effects-preview.bmp" ) == 0;
    SDL_FreeSurface( surface );
    return saved && restore( );
}

// Verify graphics animation behavior.
static bool graphicsAnimationTest( )
{
    ab::Canvas c;
    if ( !c.resize( 192, 144 ) )
        return false;
    fast::Renderer integer( c );
    bool savedRenderer = integerRenderer, ok = true;
    auto savedVisibility = visibility;
    for ( bool useInt : { false, true } )
        for ( auto mode : { Visibility::Faces, Visibility::ZBuffer } )
        {
            integerRenderer = useInt;
            visibility = mode;
            for ( int id = 19; id < demo::firstTest; id++ )
            {
                if ( id == 22 )
                    continue; // static gradient
                renderGraphics( c, integer, id, 7, .34f );
                unsigned first = c.checksum( );
                renderGraphics( c, integer, id, 93, .34f );
                if ( first != c.checksum( ) )
                    ok = false;
                renderGraphics( c, integer, id, 93, id == 20 || id == 29 ? .35f : .84f );
                if ( first == c.checksum( ) )
                    ok = false;
                if ( !ok )
                {
                    logline( tests[id].name );
                    break;
                }
            }
        }
    integerRenderer = savedRenderer;
    visibility = savedVisibility;
    return ok;
}
