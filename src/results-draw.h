#pragma once

// Format a result's screen and renderer settings.
static std::string resultMode( const Record &r )
{
    if ( r[10] == "0" )
        return r[3];
    const std::string mode = filterValue( r, ScreenMode );
    return r[10] + "x" + r[11] + "x" + r[12] +
           (mode == "Offscreen" ? " RAM "
             : mode == "Full"    ? " F "
                                 : " W ") +
           resultRenderer( r ) + "/" + resultVisibility( r ) +
           (strcmp( resultCulling( r ), "BACK" ) == 0 ? " B+" : "");
}

// Format a recorded value or its availability status.
static std::string reading( const Record *r )
{
    if ( !r )
        return "--";
    if ( (*r)[17] != "OK" )
        return (*r)[17] == "UNSUPPORTED" ? "N/A" : (*r)[17];
    char s[32];
    snprintf( s, sizeof( s ), "%.5g", atof( (*r)[18].c_str( ) ) );
    return s;
}

// Draw the results table and comparison controls.
static void drawResults( const UILayout &l )
{
    bool compact = ui.w < 580, compare = !referenceFile.empty( );
    std::string a =
        openedFile.empty( ) ? (sessionOnly ? "Session" : "Local") : setCaption( openedSet, openedFile );
    std::string b = compare ? setCaption( referenceSet, referenceFile ) : "None";
    int saveWidth = namingSet ? std::min( ui.w / 2, 240 ) : l.small ? 48 : 64;
    int half = (ui.w-20-saveWidth) / 2;
    int loadH = l.small ? l.controlH : 21;
    button( 8, l.contentY, half - 3, loadH, ((compact ? "A: " : "Load A: ")+a).c_str( ), 221,
             picker == SetPicker::Load );
    button( 8 + half, l.contentY, half - 3, loadH, ((compact ? "B: " : "Compare B: ")+b).c_str( ), 222,
             picker == SetPicker::Compare );
    button( 8 + 2 * half, l.contentY, ui.w - 16 - 2 * half, loadH,
             namingSet ? (saveName+"_").c_str( ) : "Save as", 223, namingSet );
    int headY = l.small || l.lowTop ? 0 : 2;
    button( ui.w - (l.small ? 106 : 170), headY, l.small ? 65 : 96, l.small ? 13 : 20, "Bench test", 238 );
    button( ui.w - (l.small ? 39 : 70), headY, l.small ? 36 : 62, l.small ? 13 : 20, "Reset", 239 );
    const char *emptyLabels[] = { "Group", "Size", "Bits", "Window/full", "Test", "Render", "Vis", "BFC" };
    const int widths[][5] = { { 0, 20, 53, 70, 100 }, { 0, 38, 61, 79, 100 } };
    for ( int f = 0; f < FieldCount; f++ )
    {
        int row = f / 4, col = f % 4, space = ui.w - 16;
        int left = 8 + space * widths[row][col] / 100, right = 8 + space * widths[row][col + 1] / 100;
        std::string label = filters[f].empty( ) ? emptyLabels[f] : filters[f];
        if ( f == Bits && !filters[f].empty( ) )
            label += "-bit";
        if ( f == Group && label == "Memory" && compact )
            label = "RAM";
        if ( f == ScreenMode && label == "Window/full" && compact )
            label = "Win/Full";
        button( left, l.contentY + l.resultControlStep * (row+1), right - left - 3,
                 l.resultControlStep - 3, label.c_str( ), 224 + f, filterMenu == f || !filters[f].empty( ) );
    }
    ui.rect( 8, l.tableY, l.listW, l.tableH, 0xd7dfeb );
    if ( filterMenu >= 0 )
    {
        fitted( 12, l.tableY + 4, l.listW - 8, std::string( "Filter by " ) + fieldNames[filterMenu] );
        for ( int n = 0; n < l.rows && scroll + n < (int)filterOptions.size( ); n++ )
        {
            int i = scroll + n, y = l.listY + n * l.rowH;
            bool active = filters[filterMenu] == filterOptions[i];
            ui.rect( 8, y, l.listW, l.rowH, active ? 0x315c92 : n % 2 ? 0xe8edf4 : 0xffffff );
            fitted( 12, y + 3, l.listW - 8, i ? filterOptions[i] : "All", active ? 0xffffff : 0x28364c );
            buttons.push_back( { 8, y, l.listW, l.rowH, 1000 + i } );
        }
        return;
    }
    if ( picker != SetPicker::Closed )
    {
        fitted( 12, l.tableY + 4, l.listW - 8,
                 picker == SetPicker::Load ? "Load set A from Results/"
                                           : "Compare with set B from Results/" );
        int offset = pickerFileOffset( );
        for ( int n = 0; n < l.rows && scroll + n < (int)setFiles.size( ) + offset; n++ )
        {
            int i = scroll + n, y = l.listY + n * l.rowH;
            ui.rect( 8, y, l.listW, l.rowH, n % 2 ? 0xe8edf4 : 0xffffff );
            fitted( 12, y + 3, l.listW - 8,
                     i >= offset                 ? setFiles[i - offset]
                     : i == 1                    ? "This session"
                     : picker == SetPicker::Load ? "Local history (all runs)"
                                                 : "None" );
            buttons.push_back( { 8, y, l.listW, l.rowH, 1000 + i } );
        }
        if ( l.detailH )
            fitted( 8, l.detailY + 4, ui.w - 16,
                     "Copy another DruidFire CSV into Results/ to add it here." );
        return;
    }
    int end = l.left + l.listW, modeX = compact ? 0 : 8 + l.listW * 30 / 100;
    int namePercent = l.small && !compare ? 64 : compact ? 43 : 58;
    int ax = 8 + l.listW * namePercent / 100, bx = ax + l.listW * (compact ? 18 : 13) / 100;
    int gx = compare ? bx + l.listW * (compact ? 18 : 13) / 100 : bx;
    fitted( 12, l.tableY + 4, (compact ? ax : modeX) - 16, "TEST" );
    if ( !compact )
        fitted( modeX, l.tableY + 4, ax - modeX - 4, "MODE" );
    fitted( ax, l.tableY + 4, bx - ax - 2, compact ? "A" : "SCORE A" );
    if ( compare )
        fitted( bx, l.tableY + 4, gx - bx - 2, compact ? "B" : "SCORE B" );
    fitted( gx, l.tableY + 4, end - gx, compare ? "A vs B" : "vs best" );
    CsvFile fileA( primaryRows( ).path ), fileB( referenceSet.rows.path );
    for ( int n = 0; n < l.rows && n + scroll < (int)comparisons.size( ); n++ )
    {
        int i = n + scroll, y = l.listY + n * l.rowH;
        auto &pair = comparisons[i];
        Record rowA = primaryRows( ).readAt( fileA.f, pair.a ),
               rowB = referenceSet.rows.readAt( fileB.f, pair.b );
        const Record *ra = rowA.empty( ) ? nullptr : &rowA, *rb = rowB.empty( ) ? nullptr : &rowB;
        if ( !ra && !rb )
        {
            fitted( 12, y + 2, l.listW - 8, "Result file changed or unavailable" );
            continue;
        }
        const Record &r = ra ? *ra : *rb;
        bool active = i == resultSelection;
        unsigned ink = active ? 0xffffff : 0x28364c;
        ui.rect( 8, y, l.listW, l.rowH, active ? 0x315c92 : n % 2 ? 0xe8edf4 : 0xffffff );
        fitted( 12, y + 2, (compact ? ax : modeX) - 16, canonicalTest( r ), ink );
        if ( compact )
            fitted( 12, y + (l.small ? 12 : 16), gx - 16, resultMode( r ), ink );
        if ( !compact )
            fitted( modeX, y + 2, ax - modeX - 4, resultMode( r ), ink );
        fitted( ax, y + 2, bx - ax - 2, reading( ra ), ink );
        if ( compare )
            fitted( bx, y + 2, gx - bx - 2, reading( rb ), ink );
        double pa = ra ? performance( *ra ) : 0,
               pb = compare ? (rb ? performance( *rb ) : 0) : bestPerformance[metricKey( r )];
        if ( pa > 0 && pb > 0 )
        {
            char score[36];
            double ratio = pa / pb;
            snprintf( score, sizeof( score ), compare ? "%+.0f%%" : "%.0f%%",
                       compare ? (ratio-1) * 100 : ratio * 100 );
            fitted( gx, y, end - gx, score, ink );
            int w = end - gx - 3, barY = y + l.rowH - 4;
            ui.rect( gx, barY, w, 3, 0xbcc7d6 );
            if ( compare )
            {
                int half = w / 2,
                    span = int( half * (1-std::min( pa, pb )/std::max( pa, pb )) + 0.5 );
                ui.rect( gx + half - (pa < pb ? span : 0), barY, span, 3, pa < pb ? 0xbf582e : 0x27825a );
                ui.rect( gx + half, barY - 1, 1, 5, 0x354865 );
            }
            else
                ui.rect( gx, barY, int( w * std::min( 1.0, ratio ) + 0.5 ), 3, 0x3576af );
        }
        else
            fitted( gx, y + 2, end - gx, "--", ink );
        buttons.push_back( { 8, y, l.listW, l.rowH, 1000 + i } );
    }
    if ( comparisons.empty( ) )
        fitted( 12, l.listY + 3, l.listW - 8, "No results. Reset filters or load a set." );
    if ( !l.detailH )
        return;
    if ( resultSelection < 0 || resultSelection >= (int)comparisons.size( ) )
    {
        fitted( 8, l.detailY + 3, ui.w - 16,
                 compare ? "A vs B: positive = A faster, negative = A slower."
                         : "Bars show speed relative to the fastest mode of the same test." );
        if ( !l.small )
            fitted( 8, l.detailY + 19, ui.w - 16,
                     number( (int)comparisons.size( ) ) +
                         " combinations | Select a row for mode, unit and machine." );
        if ( l.detailH >= 64 )
        {
            fitted( 8, l.detailY + 35, ui.w - 16,
                     "A: " + a + " | " +
                         (openedFile.empty( ) ? number( (int)primaryRows( ).size( ) ) + " records"
                                               : openedSet.saved) );
            if ( compare )
                fitted( 8, l.detailY + 51, ui.w - 16, "B: " + b + " | " + referenceSet.saved );
        }
    }
    else
    {
        auto &pair = comparisons[resultSelection];
        Record rowA = primaryRows( ).readAt( fileA.f, pair.a ),
               rowB = referenceSet.rows.readAt( fileB.f, pair.b );
        const Record *ra = rowA.empty( ) ? nullptr : &rowA, *rb = rowB.empty( ) ? nullptr : &rowB;
        if ( !ra && !rb )
            return;
        const Record &r = ra ? *ra : *rb;
        fitted( 8, l.detailY + 3, ui.w - 16,
                 canonicalTest( r ) + " | " + resultMode( r ) + " | " + r[19] );
        auto describe = []( const Record *v )
        {
            if ( v && (*v)[17] == "SKIPPED" )
                return reading( v ) + " | " + (*v)[25];
            return v ? reading( v ) + " " + (*v)[19] + " | " + (*v)[1] + " | " + (*v)[5] + " | " +
                           (*v)[4]
                     : "No matching measurement";
        };
        if ( !l.small )
            fitted( 8, l.detailY + 19, ui.w - 16, "A: " + describe( ra ) );
        if ( l.detailH >= 64 )
        {
            fitted( 8, l.detailY + 35, ui.w - 16, compare ? "B: " + describe( rb ) : r[8] + " | " + r[9] );
            auto system = r[7].find( "; Workbench " );
            fitted( 8, l.detailY + 51, ui.w - 16,
                     system == std::string::npos ? r[7] : r[7].substr( system + 2 ) );
        }
    }
}
