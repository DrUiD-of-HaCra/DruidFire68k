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

// Draw a text field for the editable publication name.
static void onlineNameField( int x, int y, int width, int height, const std::string &fallback )
{
    const std::string &value = draftOnlineName;
    size_t chars = std::max( 1, (width-12) / uiCharWidth( ) - 1 );
    std::string text = editingOnlineName ? value.substr( value.size( ) > chars ? value.size( ) - chars : 0 ) + "_" : value;
    ui.rect( x, y, width, height, editingOnlineName ? 0x315c92 : 0x98a0b6 );
    bool selected = editingOnlineName && selectOnlineName;
    ui.rect( x + 1, y + 1, width - 2, height - 2, selected ? 0x315c92 : 0xffffff );
    fitted( x + 4, y + (height-(uiCharWidth( )==6 ? 8 : 12)) / 2, width - 8,
            text.empty( ) ? fallback : text, selected ? 0xffffff : text.empty( ) ? 0x556278 : 0x263147 );
    buttons.push_back( { x, y, width, height, 247 } );
}

// Draw the results table and comparison controls.
static void drawResults( const UILayout &l )
{
    bool compact = ui.w < 580, compare = !referenceFile.empty( );
    std::string a =
        openedFile.empty( ) ? (sessionOnly ? "Session" : "Local") : setCaption( openedSet, openedFile );
    std::string b = compare ? setCaption( referenceSet, referenceFile ) : "None";
    int loadH = l.small ? l.controlH : std::min( 21, l.resultControlStep - 3 );
    if ( picker == SetPicker::Upload )
    {
        int y = l.contentY;
        int line = l.small ? 12 : 17;
        int width = std::min( ui.w - 24, 580 );
        fitted( 12, y, width, uploadSummary );
        fitted( 12, y + line, width, uploadHardware, 0x556278 );
        y += 2 * line + 4;
        fitted( 12, y, width, "Online name" );
        y += line;
        onlineNameField( 12, y, width, loadH, "Enter a name" );
        y += loadH + 5;
        int w = l.small ? 80 : 105;
        button( 12, y, w, loadH, "Cancel", 250 );
        button( 18 + w, y, w, loadH, "Send", 240 );
        return;
    }
    if ( inCatalogue( ) )
    {
        bool remote = browsingServer( );
        bool comparing = picker == SetPicker::Compare || picker == SetPicker::OnlineCompare;
        int w = l.small ? 67 : 92;
        button( 8, l.contentY, w, loadH, "Local", 221, !remote );
        button( 12 + w, l.contentY, w, loadH, "Online", 241, remote, onlineEnabled );
        if ( comparing )
        {
            button( ui.w - 8 - w, l.contentY, w, loadH, "Cancel", 250 );
        }
        int y = l.contentY + l.resultControlStep;
        int inputWidth = ui.w - 80;
        ui.rect( 8, y, inputWidth, loadH, 0xffffff );
        size_t chars = std::max( 1, (inputWidth-12) / uiCharWidth( ) - 1 );
        std::string input = searchText.empty( ) ? "Name or hardware..." :
                            searchText.substr( searchText.size( ) > chars ? searchText.size( ) - chars : 0 ) + "_";
        fitted( 12, y + 2, inputWidth - 8, input );
        button( ui.w - 68, y, 60, loadH, "Search", 242 );
        y += l.resultControlStep;
        if ( searchText != submittedSearch )
        {
            fitted( 12, l.listY + 2, l.listW - 8, "Press Enter or click Search." );
            return;
        }
        ui.rect( 8, l.tableY, l.listW, l.tableH, 0xd7dfeb );
        fitted( 12, y + 2, ui.w - 146, comparing ? "Compare with..." : "Name / hardware" );
        if ( remote && pageCursors.size( ) > 1 )
        {
            button( ui.w - 124, y, 55, loadH, "Prev", 243 );
        }
        if ( remote && serverHasNext )
        {
            button( ui.w - 64, y, 56, loadH, "Next", 244 );
        }

        int count = remote ? int( serverPage.size( ) ) : int( localPage.size( ) );
        if ( count == 0 )
        {
            fitted( 12, l.listY + 2, l.listW - 8, "No sets to display." );
        }
        for ( int n = 0; n < l.rows && scroll + n < count; ++n )
        {
            int i = scroll + n;
            int top = l.listY + n * l.rowH;
            std::string name = remote ? serverPage[i].name : localPage[i].name;
            std::string hardware = remote ? serverPage[i].hardware : localPage[i].hardware;
            if ( remote )
            {
                auto split = name.rfind( " - " );
                if ( split != std::string::npos )
                {
                    hardware = name.substr( split + 3 );
                    name.resize( split );
                }
            }
            std::string date = remote ? serverPage[i].date : localPage[i].date.substr( 0, 10 );
            std::string countText = remote ? serverPage[i].count : number( localPage[i].count );
            std::string meta = name.find( date ) == std::string::npos ? date : "";
            if ( !countText.empty( ) )
            {
                meta += (meta.empty( ) ? "" : "  ") + countText + (countText == "1" ? " test" : " tests");
            }
            int full = l.listW - 8;
            int right = meta.empty( ) ? 0 : std::min( full / 2, int( meta.size( ) + 1 ) * uiCharWidth( ) );
            ui.rect( 8, top, l.listW, l.rowH, n % 2 ? 0xe8edf4 : 0xffffff );
            int title = compact ? full - right : (full-right) / 2;
            fitted( 12, top + 1, title, name );
            fitted( 12 + full - right, top + 1, right, meta, 0x556278 );
            fitted( compact ? 12 : 12 + title, compact ? top + (l.small ? 11 : 15) : top + 1,
                    compact ? full : full - right - title, hardware, 0x354865 );
            buttons.push_back( { 8, top, l.listW, l.rowH, 1000 + i } );
        }
        return;
    }
    if ( namingSet )
    {
        int w = l.small ? 46 : 68;
        int inputW = ui.w - 24 - 2 * w;
        int chars = (inputW-8) / uiCharWidth( ) - 1;
        std::string input = saveName.empty( ) ? "Set name" : saveName.substr( std::max( 0, int( saveName.size( ) ) - chars ) );
        ui.rect( 8, l.contentY, inputW, loadH, 0x315c92 );
        ui.rect( 9, l.contentY + 1, inputW - 2, loadH - 2, 0xffffff );
        fitted( 12, l.contentY + (loadH-(l.small ? 8 : 12)) / 2, inputW - 8, input + "_" );
        button( ui.w - 12 - 2 * w, l.contentY, w, loadH, "Save", 223, true );
        button( ui.w - 8 - w, l.contentY, w, loadH, "Cancel", 250 );
    }
    else
    {
        int navW = std::min( l.cellW( 4 ), l.small ? 56 : 112 );
        int x = 8 + 2 * (navW+4);
        int actionW = openedOnline ? ui.w - x - 8 : (ui.w-x-12) / 2;
        button( 8, l.contentY, navW, loadH, "Back", openedOnline ? 241 : 221, false, true, ButtonStyle::Navigation );
        button( 12 + navW, l.contentY, navW, loadH, compare ? (compact ? "End A/B" : "End compare") : "Compare",
                compare ? 252 : 222, false, true, ButtonStyle::Navigation );
        button( x, l.contentY, actionW, loadH, captionFor( actionW, "Save results on disk", "Save to disk", "Save" ),
                223, false, !primaryRows( ).empty( ), ButtonStyle::Result,
                "Name and save this set as a CSV file in the Results drawer." );
        if ( !openedOnline )
        {
            button( x + actionW + 4, l.contentY, actionW, loadH,
                    captionFor( actionW, "Send results to server", "Send to server", "Send" ),
                    249, false, onlineEnabled && !primaryRows( ).empty( ), ButtonStyle::Result,
                    onlineEnabled ? "Name and publish this set with its hardware details on the server."
                                  : "Sending is disabled. Start online with server.txt installed." );
        }
    }
    const int filterActionW = l.small ? 64 : 96;
    const int filterActionX = ui.w - 8 - filterActionW;
    const int filterY = l.contentY + l.resultControlStep;
    const int filterH = l.resultControlStep - 3;
    button( filterActionX, filterY, filterActionW, filterH, "Bench test", 238, false, true, ButtonStyle::Normal,
            "Filter results by the selected benchmark and its configuration." );
    button( filterActionX, filterY + l.resultControlStep, filterActionW, filterH, "Reset", 239, false, true,
            ButtonStyle::Normal, "Clear all results filters." );
    const char *emptyLabels[] = { "Group", "Size", "Bits", "Window/full", "Test", "Render", "Vis", "BFC" };
    const int widths[][5] = { { 0, 20, 53, 70, 100 }, { 0, 38, 61, 79, 100 } };
    for ( int f = 0; f < FieldCount; f++ )
    {
        int row = f / 4, col = f % 4, space = filterActionX - 8;
        int left = 8 + space * widths[row][col] / 100, right = 8 + space * widths[row][col + 1] / 100;
        std::string label = filters[f].empty( ) ? emptyLabels[f] : filters[f];
        if ( f == Bits && !filters[f].empty( ) )
            label += "-bit";
        if ( f == Group && label == "Memory" && compact )
            label = "RAM";
        if ( f == ScreenMode && label == "Window/full" && compact )
            label = "Win/Full";
        button( left, filterY + row * l.resultControlStep, right - left - 3, filterH,
                label.c_str( ), 224 + f, filterMenu == f || !filters[f].empty( ) );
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
    int end = l.left + l.listW, modeX = compact ? 0 : 8 + l.listW * 30 / 100;
    int namePercent = l.small && !compare ? 64 : compact ? 43 : 58;
    int ax = 8 + l.listW * namePercent / 100, bx = ax + l.listW * (compact ? 18 : 13) / 100;
    int gx = compare ? bx + l.listW * (compact ? 18 : 13) / 100 : bx;
    fitted( 12, l.tableY + 4, (compact ? ax : modeX) - 16, "TEST" );
    if ( !compact )
        fitted( modeX, l.tableY + 4, ax - modeX - 4, "MODE" );
    fitted( ax, l.tableY + 4, bx - ax - 2, compare ? (compact ? "A" : "SCORE A") : "SCORE" );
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
                     (compare ? "A: " : "") + a + " | " +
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
            if ( v && ((*v)[17]=="SKIPPED"||(*v)[17]=="ERROR") )
                return reading( v ) + " | " + (*v)[25];
            return v ? reading( v ) + " " + (*v)[19] + " | " + (*v)[1] + " | " + (*v)[5] + " | " +
                           (*v)[4]
                     : "No matching measurement";
        };
        if ( !l.small )
            fitted( 8, l.detailY + 19, ui.w - 16, "A: " + describe( ra ) );
        if ( l.detailH >= 64 )
        {
            fitted( 8, l.detailY + 35, ui.w - 16, compare ? "B: " + describe( rb )
                                                 : r[3] == "OpenGL" ? r[25] : r[8] + " | " + r[9] );
            auto system = r[7].find( "; Workbench " );
            fitted( 8, l.detailY + 51, ui.w - 16,
                     system == std::string::npos ? r[7] : r[7].substr( system + 2 ) );
        }
    }
}
