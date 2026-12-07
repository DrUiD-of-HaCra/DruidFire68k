// Runs inside --ui-test using a private RAM drawer and synthetic records.
static bool resultLibraryTest( )
{
    if ( !scanSets( ) )
        return false; // Verify PROGDIR: access through both DOS and libnix.
    const char *realDirectory = setDirectory;
    std::string ram = "RAM:DruidFireSets" + number( (unsigned)((unsigned long)&history&0xffffffu) );
    setDirectory = ram.c_str( );
    auto savedHistory = std::move( history );
    Result memory = baseResult( 4 );
    memory.value = 100;
    memory.label = "Other, \"machine\"";
    Result fill = baseResult( 15 );
    fill.value = 40;
    fill.aw = fill.rw;
    fill.ah = fill.rh;
    fill.ab = fill.rb;
    TestCsv sample;
    Rows fixture = { fields( memory ), fields( fill ) };
    memory.value = 50;
    fixture.push_back( fields( memory ) );
    history = sample.write( fixture );
    action( tabButtonBase + TabResults );
    action( 223 );
    saveName = "Comparison test";
    SDL_Event enter = {};
    enter.type = SDL_KEYDOWN;
    enter.key.keysym.sym = SDLK_RETURN;
    uiEvent( enter );
    bool ok = !namingSet;
    ResultSet disk;
    std::string path = setPath( saveName + ".csv" );
    ok = ok && loadSet( path.c_str( ), disk ) && disk.name == saveName && !disk.saved.empty( ) &&
         testRows( disk.rows ) == fixture && fixture.back( )[7].find( hw.system ) != std::string::npos;
    if ( ok )
    {
        action( 223 );
        saveName = "Comparison test";
        ok = !saveSet( );
        namingSet = false;
    }
    if ( ok )
    {
        action( 222 );
        ok = setFiles.size( ) == 1;
        if ( ok )
            action( 1001 );
        memory.value = 25;
        fixture.push_back( fields( memory ) );
        fill.rb = 8;
        fill.ab = 8;
        fixture.push_back( fields( fill ) );
        history = sample.write( fixture );
        auto offsets = testOffsets( history ), ref = testOffsets( referenceSet.rows );
        comparisonDirty = true;
        rebuildComparisons( );
        ok = ok && comparisons.size( ) == 3 && comparisons[1].a == offsets.at( 4 ) && comparisons[1].b == -1;
        if ( ok )
        {
            const auto &p = comparisons[0];
            ok = p.a == offsets[3] && p.b == ref[2] &&
                 performance( history.readAt( p.a ) ) / performance( referenceSet.rows.readAt( p.b ) ) ==
                     2;
        }
        drawUI( );
        if ( ok )
            ok = uiPixelsMatch( );
        if ( ok )
        {
            action( 221 );
            action( 1002 );
            ok = testRows( primaryRows( ) ) == testRows( disk.rows ) && history.size( ) == 5;
        }
        if ( ok )
        {
            action( 221 );
            action( 1001 );
            ok = sessionOnly && primaryRows( ).empty( ) && history.size( ) == 5;
        }
    }
    if ( !ok )
        logline( message.c_str( ) );
    remove( path.c_str( ) );
    remove( ram.c_str( ) );
    setDirectory = realDirectory;
    openedFile.clear( );
    referenceFile.clear( );
    referenceSet = {};
    openedSet = {};
    picker = SetPicker::Closed;
    namingSet = false;
    sessionOnly = false;
    history = std::move( savedHistory );
    comparisonDirty = true;
    latestSize = -1;
    resultSelection = -1;
    tab = TabAbout;
    scroll = 0;
    if ( ok )
        logline(
            "PASS: named CSV round-trip, duplicate protection, A/B selection, all modes and latency chart" );
    return ok;
}

// Verify result filter behavior.
static bool resultFilterTest( )
{
    auto previous = std::move( history );
    TestCsv sample, reference;
    auto fixture = []( int test, int w, int h, int bits, bool full )
    {
        Result r = baseResult( test );
        r.rw = r.aw = w;
        r.rh = r.ah = h;
        r.rb = r.ab = bits;
        r.fullscreen = full;
        r.value = bits;
        return fields( r );
    };
    // Input order differs from both numeric display order and benchmark order.
    Rows records = { fixture( 18, 1280, 960, 16, false ), fixture( 22, 640, 480, 32, false ),
                     fixture( 18, 640, 480, 8, true ),    fixture( 15, 640, 480, 8, true ),
                     fixture( 15, 1280, 800, 32, true ),  fixture( 15, 640, 480, 32, false ) };
    records[1][2] = "3D gradient";
    records[1][3] = "3D software";
    history = sample.write( records );
    referenceSet.rows = reference.write( { records[3], fixture( 22, 640, 480, 8, true ), records[1] } );
    auto offsets = testOffsets( history ), ref = testOffsets( referenceSet.rows );
    referenceFile = "reference.csv";
    clearFilters( );
    action( tabButtonBase + TabResults );
    drawUI( );
    bool ok = comparisons.size( ) == 7;
    const int expected[] = { 3, 2, -1, 5, 1, 4, 0 };
    for ( int i = 0; ok && i < 7; i++ )
        ok = comparisons[i].a == (expected[i] < 0 ? -1 : offsets[expected[i]]);
    auto selectFilter = []( int field, const char *choice )
    {
        drawUI( );
        Button hit = {};
        for ( auto &b : buttons )
            if ( b.id == 224 + field )
                hit = b;
        if ( !hit.w )
            return false;
        SDL_Event click = {};
        click.type = SDL_MOUSEBUTTONDOWN;
        click.button.button = 1;
        click.button.x = hit.x + 4;
        click.button.y = hit.y + 4;
        if ( !uiEvent( click ) || filterMenu != field )
            return false;
        auto option = std::find( filterOptions.begin( ), filterOptions.end( ), choice );
        if ( option == filterOptions.end( ) )
            return false;
        action( 1000 + (option-filterOptions.begin( )) );
        drawUI( );
        return true;
    };
    ok = ok && selectFilter( Group, "2D" ) && selectFilter( Size, "640x480" ) &&
         selectFilter( Bits, "8" ) && selectFilter( ScreenMode, "Full" );
    ok = ok && comparisons.size( ) == 3 && comparisons[0].b == ref[0] && comparisons[2].a == -1;
    ok = ok && selectFilter( TestName, "2D gradient" ) && comparisons.size( ) == 1 &&
         comparisons[0].b == ref[1];
    ok = ok && selectFilter( Renderer, "INT" ) && selectFilter( Vis, "CLEAR" ) &&
         selectFilter( Cull, "BFC off" ) && comparisons.size( ) == 1;
    action( 239 );
    referenceSet = {};
    referenceFile.clear( );
    comparisonDirty = true;
    ok = ok && selectFilter( Bits, "8" ) && bestPerformance[metricKey( records[3] )] == 8;
    int previousTest = selected;
    selected = 22;
    action( 238 );
    drawUI( );
    ok = ok && filters[TestName] == "2D gradient" && filters[Bits] == number( depths[depthIndex] );
    selected = previousTest;
    action( 239 );
    history = std::move( previous );
    tab = TabAbout;
    scroll = 0;
    latestSize = -1;
    if ( ok )
        logline(
            "PASS: Results filters on A and B, filtered chart, numeric mode/depth and benchmark order" );
    return ok;
}
