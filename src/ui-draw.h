// Responsive client-area drawing and hit testing share the same rectangles.
#include "small-font.h"
struct Button {
    int x, y, w, h, id;
    const char *help = nullptr;
};
static std::vector<Button> buttons;
static int hoveredTest = -1;
static const char *hoveredHelp = nullptr;
static bool testReady[testCount];
static Uint32 lastAvailabilityCheck = 0;

// Refresh workload availability after a settings change.
static bool availabilityChanged( )
{
    SetupResources setup;
    for ( int i = 0; i < testCount; ++i )
        if ( testReady[i] != unavailable( i, setup ).empty( ) )
            return true;
    return false;
}

// Return the test selected in the interface.
static bool chosenTest( int type, int id );

// Return the character width used by the interface.
static int uiCharWidth( )
{
    return UILayout::usesSmallFont( ui.w ) ? 6 : 8;
}

// Draw text using the current interface font.
static void uiText( int x, int y, const char *s, uint32_t color,
                     bool small = UILayout::usesSmallFont( ui.w ) )
{
    if ( !small )
    {
        ui.text( x, y, s, color );
        return;
    }
    for ( ; *s; s++, x += 6 )
    {
        unsigned ch = (unsigned char)*s;
        if ( ch < 32 || ch > 126 )
            continue;
        for ( int row = 0; row < 8; row++ )
            for ( int col = 0; col < 5; col++ )
                if ( smallFont[ch - 32][row] & (16>>col) )
                    ui.rect( x + col, y + row, 1, 1, color );
    }
}

// Fit the label to the available display width.
static void fitted( int x, int y, int width, const std::string &text, uint32_t color = 0x263147 )
{
    int count = std::max( 0, width / uiCharWidth( ) );
    if ( !count )
        return;
    std::string out = text;
    if ( (int)out.size( ) > count )
    {
        out = out.substr( 0, count );
        if ( count >= 3 )
            out.replace( count - 3, 3, "..." );
    }
    uiText( x, y, out.c_str( ), color );
}

enum class ButtonStyle { Normal, Run, Category, Navigation, Result };

// Draw and register an interface button.
static void button( int x, int y, int w, int h, const char *name, int id, bool active = false,
                     bool enabled = true, ButtonStyle style = ButtonStyle::Normal, const char *help = nullptr )
{
    active = active && enabled;
    Uint32 border = active ? 0x284c83 : 0xbfc5cf;
    Uint32 fill = active ? 0x3b6396 : 0xe9ecf0;
    if ( enabled && style == ButtonStyle::Navigation )
    {
        border = 0x608370;
        fill = 0xb9d3c2;
    }
    else if ( enabled && style == ButtonStyle::Category )
    {
        border = 0x23744d;
        fill = 0x8ddbb0;
    }
    else if ( enabled && style == ButtonStyle::Result )
    {
        border = 0x38689b;
        fill = 0xc3defa;
    }
    else if ( enabled && style == ButtonStyle::Run )
    {
        border = 0x93531b;
        fill = 0xffb84d;
    }
    ui.rect( x, y, w, h, border );
    ui.rect( x + 1, y + 1, w - 2, h - 2, fill );
    bool small = UILayout::usesSmallFont( ui.w );
    int pad = small || w < 32 ? 2 : 4;
    if ( style != ButtonStyle::Normal )
    {
        pad = std::max( pad, (w-int( strlen( name ) )*uiCharWidth( )) / 2 );
    }
    fitted( x + pad, y + (h-(small ? 8 : 12)) / 2, w - 2 * pad, name,
             active    ? 0xffffff
             : enabled ? 0x263147
                       : 0x767d85 );
    buttons.push_back( { x, y, w, h, enabled ? id : -1, help } );
}

// Pick the longest caption that fits with the button padding.
static const char *captionFor( int width, const char *full, const char *medium, const char *shortest )
{
    int capacity = (width-(uiCharWidth( )==6 ? 4 : 8)) / uiCharWidth( );
    if ( int( strlen( full ) ) <= capacity )
    {
        return full;
    }
    return int( strlen( medium ) ) <= capacity ? medium : shortest;
}

// Check whether the pointer is over the stop control.
static bool stopHit( int x, int y )
{
    for ( auto &b : buttons )
        if ( b.id == 216 && x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h )
            return true;
    return false;
}

// Calculate how many information columns fit.
static int infoColumns( )
{
    return std::max( 1, (UILayout( ui.w, ui.h, tab ).listW-8) / uiCharWidth( ) );
}

// Calculate the lines needed for wrapped text.
static std::vector<std::string> wrappedLines( const std::string &text, int chars )
{
    std::vector<std::string> lines;
    for ( size_t start = 0; start < text.size( ); )
    {
        size_t end = std::min( text.size( ), start + chars );
        if ( end < text.size( ) )
        {
            size_t space = text.rfind( ' ', end );
            if ( space != std::string::npos && space > start )
                end = space;
        }
        lines.push_back( text.substr( start, end - start ) );
        start = end;
        while ( start < text.size( ) && text[start] == ' ' )
            ++start;
    }
    return lines;
}

// Select the credits for the current view.
static std::vector<std::string> selectedCredits( )
{
    if ( tab != TabBenchmarks || selected < 0 || selected >= testCount || !tests[selected].credit )
        return {};
    int glyph = UILayout::compactCredits( ui.w, ui.h ) ? 6 : 8;
    return wrappedLines( tests[selected].credit, std::max( 1, (ui.w-16) / glyph ) );
}

// Calculate how many list rows fit in the viewport.
static int visibleRows( )
{
    return UILayout( ui.w, ui.h, tab, selectedCredits( ).size( ), inCatalogue( ) ).rows;
}
static const char *const aboutLines[] = {
    "DruidFire " DRUIDFIRE_VERSION " - Amiga 68k Benchmark Suite",
    "Author: Daniel 'DrUiD' Betke",
    "Build: " AB_STRING( DRUIDFIRE_BUILD ),
    "Build date: " DRUIDFIRE_DATE,
    "Source revision: " DRUIDFIRE_REVISION,
    "Compiler: GCC " __VERSION__,
    "Target: Motorola " BENCH_TARGET " + hardware FPU / AmigaOS",
    "Build options: -O2 / hard-float / no LTO / nix20",
    "Graphics: SDL12-RTG r13 / RTG and AGA / optional MiniGL on RTG",
    "Timing: timer.device EClock; wall time includes scheduling.",
    "Hardware/emulator and JIT settings: record in the run label.",
    "",
    "Third-party licenses and credits",
    "SDL 1.2.15 (Sam Lantinga and contributors) - LGPL 2.1 or later",
    "Geiss (Ryan Geiss) - BSD 3-Clause",
    "AVS and MilkDrop 2.25c (Nullsoft) - BSD 3-Clause",
    "MilkDrop 1.04b (Nullsoft) - zlib license",
    "Dhrystone 2.1 by Reinhold P. Weicker",
    "Whetstone by H. Curnow and B. Wichmann, C version by Roy Longbottom",
    "See THIRD-PARTY.txt for notices and source references." };

// Count the lines in the selected information section.
static int infoLineCount( )
{
    return tab == TabAbout ? int( sizeof( aboutLines ) / sizeof( *aboutLines ) )
                           : hw.count[tab - TabSystem];
}

// Return a line from the selected information section.
static const char *infoLine( int i )
{
    return tab == TabAbout ? aboutLines[i] : hw.lines[tab - TabSystem][i];
}

// Count the rows in the current view.
static int totalRows( )
{
    if ( picker == SetPicker::Upload )
    {
        return 0;
    }
    if ( tab == TabBenchmarks )
        return testCount;
    if ( tab == TabResults )
    {
        if ( browsingServer( ) )
        {
            return searchText == submittedSearch ? serverPage.size( ) : 0;
        }
        if ( filterMenu >= 0 )
            return filterOptions.size( );
        if ( picker != SetPicker::Closed )
            return searchText == submittedSearch ? localPage.size( ) : 0;
        rebuildComparisons( );
        return comparisons.size( );
    }
    int count = 0;
    for ( int i = 0; i < infoLineCount( ); i++ )
        count += std::max( 1, (int( strlen( infoLine( i ) ) )+infoColumns( )-1) / infoColumns( ) );
    return count;
}

// Keep the list offset inside the visible range.
static void clampScroll( )
{
    scroll = std::max( 0, std::min( std::max( 0, totalRows( ) - visibleRows( ) ), scroll ) );
}

// Draw the scrollbar for the current view.
static void drawScrollbar( const UILayout &l )
{
    scrollbar.x = l.barX;
    scrollbar.w = l.barW;
    scrollbar.configure( l.listY, l.listH, totalRows( ), l.rows, scroll );
    int a = scrollbar.arrowSize( );
    ui.rect( scrollbar.x, scrollbar.y, l.barW, scrollbar.h, 0xd9dfe7 );
    ui.rect( scrollbar.x + 1, scrollbar.y + 1, l.barW - 2, a - 1, 0xbfc9d8 );
    ui.rect( scrollbar.x + 1, scrollbar.y + scrollbar.h - a, l.barW - 2, a - 1, 0xbfc9d8 );
    if ( a >= (l.small ? 8 : 12) )
    {
        int x = scrollbar.x + (l.barW-uiCharWidth( )) / 2;
        uiText( x, scrollbar.y + 1, "^", 0x364b67 );
        uiText( x, scrollbar.y + scrollbar.h - a, "v", 0x364b67 );
    }
    ui.rect( scrollbar.x + 2, scrollbar.thumbY( ), l.barW - 4, scrollbar.thumbHeight( ),
              scrollbar.maximum( ) ? 0x637fa5 : 0xc6cfdb );
}
#include "results-draw.h"

// Position a wrapped tooltip below its control, moving it above only if necessary.
static void drawTooltip( const UILayout &l, int top, int bottom, const std::string &text )
{
    int pitch = l.small ? 10 : 14, chars = std::max( 10, (ui.w-28) / uiCharWidth( ) );
    auto lines = wrappedLines( text, chars );
    int height = 6 + pitch * lines.size( );
    int y = bottom + height <= ui.h ? bottom : std::max( 0, top - height );
    ui.rect( 8, y, ui.w - 16, height, 0x354865 );
    ui.rect( 9, y + 1, ui.w - 18, height - 2, 0xfff6d5 );
    for ( size_t i = 0; i < lines.size( ); ++i )
    {
        fitted( 13, y + 3 + i * pitch, ui.w - 26, lines[i], 0x29354a );
    }
}

// Draw the benchmark interface for the current state.
static void drawUI( )
{
    if ( (tab==TabBenchmarks||tab==TabResults) && !historyLoaded )
        reloadHistory( );
    if ( !ui.begin( ) )
    {
        logline( "Cannot lock UI surface" );
        return;
    }
    clampScroll( );
    if ( tab == TabBenchmarks )
        refreshLatest( );
    auto credits = selectedCredits( );
    UILayout l( ui.w, ui.h, tab, credits.size( ), inCatalogue( ) );
    std::string hint;
    buttons.clear( );
    ui.clear( 0xf4f5f7 );
    const char *names[] = { "About",    "System", "CPU",        "Memory",
                            "Graphics", "Audio",  "Benchmarks", "Results" };
    const char *shortNames[] = { "About", "Sys", "CPU", "RAM", "Gfx", "Audio", "Tests", "Log" };
    const char *tinyNames[] = { "Abt", "Sys", "CPU", "RAM", "Gfx", "Aud", "Tst", "Log" };
    int width = l.cellW( TabCount );
    int tabY = l.tabY, tabH = l.tabH;
    ui.rect( 0, tabY - 1, ui.w, tabH + 2, 0x536580 );
    for ( int i = 0; i < TabCount; i++ )
    {
        int x = l.cellX( i, TabCount );
        const char *name = width >= 88 ? names[i] : width >= 48 ? shortNames[i] : tinyNames[i];
        if ( l.small )
            name = int( strlen( shortNames[i] ) ) * 6 + 4 <= width ? shortNames[i] : tinyNames[i];
        bool active = i == tab;
        ui.rect( x, tabY, width, tabH, active ? 0x253c61 : 0x98a0b6 );
        if ( active )
            ui.rect( x, tabY + tabH - 2, width, 2, 0xb9d0ef );
        int pad = l.small ? 2 : 4;
        fitted( x + pad, tabY + (tabH-(l.small ? 8 : 12)) / 2, width - 2 * pad, name,
                 active ? 0xffffff : 0x263147 );
        buttons.push_back( { x, tabY, width, tabH, tabButtonBase + i } );
    }
    if ( tab < TabBenchmarks )
    {
        int row = 0, index = 0, cols = infoColumns( );
        for ( int i = 0; i < infoLineCount( ) && row < l.rows; i++ )
        {
            std::string text = infoLine( i );
            int chunks = std::max( 1, (int( text.size( ) )+cols-1) / cols );
            for ( int part = 0; part < chunks && row < l.rows; part++, index++ )
                if ( index >= scroll )
                {
                    int y = l.listY + row * l.rowH;
                    if ( row % 2 == 0 )
                        ui.rect( 8, y, l.listW, l.rowH, 0xe9edf3 );
                    fitted( 12, y + 3, l.listW - 8, text.substr( part * cols, cols ) );
                    row++;
                }
        }
        if ( tab != TabAbout )
        {
            int refreshW = l.small ? 52 : 96;
            fitted( 8, l.detailY + (l.small ? 4 : 7), ui.w - refreshW - 24, "Unknown fields stay unknown.",
                     0x556278 );
            button( ui.w - refreshW - 8, l.detailY + 2, refreshW, l.small ? 13 : 24, "Refresh", 200 );
        }
    }
    else if ( tab == TabBenchmarks )
    {
        SetupResources setup;
        for ( int i = 0; i < testCount; ++i )
            testReady[i] = unavailable( i, setup ).empty( );
        lastAvailabilityCheck = SDL_GetTicks( );
        char tmp[160];
        int y = l.contentY;
        int columns = agaModes.empty( ) ? 4 : 5;
        int cell = l.cellW( columns );
        int extra = std::max( 0, 9 * uiCharWidth( ) + (l.small ? 4 : 8) - cell );
        if ( columns == 5 )
        {
            button( l.cellX( 0, columns ), y, cell - extra, l.controlH, useAGA ? "AGA" : "RTG",
                    254, useAGA, !agaUI, ButtonStyle::Normal,
                    agaUI ? "AGA fullscreen. Press Esc to quit." : "Choose RTG or native AGA for graphics tests." );
        }
        snprintf( tmp, sizeof( tmp ), "%dx%d", modeWidth( ), modeHeight( ) );
        button( l.cellX( columns - 4, columns ) - extra, y, cell + extra, l.controlH, tmp, 201 );
        snprintf( tmp, sizeof( tmp ), "%d-bit", depths[depthIndex] );
        button( l.cellX( columns - 3, columns ), y, cell, l.controlH, tmp, 202, false, !useAGA );
        button( l.cellX( columns - 2, columns ), y, cell, l.controlH, fullscreen ? "Full" : "Window",
                203, false, !useAGA );
        snprintf( tmp, sizeof( tmp ), "%.0f s", duration );
        button( l.cellX( columns - 1, columns ), y, cell, l.controlH, tmp, 204 );
        y += l.controlStep;
        snprintf( tmp, sizeof( tmp ), ui.w < 720 ? "%s" : "Render: %s", integerRenderer ? "INT" : "FPU" );
        button( l.cellX( 0, 4 ), y, l.cellW( 4 ), l.controlH, tmp, 208, integerRenderer );
        snprintf( tmp, sizeof( tmp ), ui.w < 720 ? "%s" : "Vis: %s",
                   visibility == Visibility::Faces ? "FACE" : "Z" );
        button( l.cellX( 1, 4 ), y, l.cellW( 4 ), l.controlH, tmp, 209, visibility == Visibility::Faces );
        button( l.cellX( 2, 4 ), y, l.cellW( 4 ), l.controlH,
                 ui.w < 600 ? (backfaceCulling ? "BFC+" : "BFC-")
                            : (backfaceCulling ? "BFC ON" : "BFC OFF"),
                 217, backfaceCulling );
        button( l.cellX( 3, 4 ), y, l.cellW( 4 ), l.controlH,
                 editingLabel ? label.c_str( )
                 : ui.w < 600 ? "Tag"
                              : "Edit label",
                 207, editingLabel );
        y += l.controlStep;
        int runW = l.cellW( 3 );
        button( l.cellX( 0, 3 ), y, runW, l.controlH,
                captionFor( runW, "Run selected - current mode", "Run selected", "Selected" ),
                205, false, testReady[selected], ButtonStyle::Run,
                "Run the selected test once. Graphics use the current screen mode." );
        button( l.cellX( 1, 3 ), y, runW, l.controlH,
                captionFor( runW, "Standard - current mode", "Standard suite", "Standard" ),
                206, false, true, ButtonStyle::Run,
                "Run the 52 standard tests in the current mode. OpenGL runs separately." );
        char suite[48], modes[24];
        snprintf( tmp, sizeof( tmp ), "Standard - %d %s modes", modeCount( ), useAGA ? "AGA" : "screen" );
        snprintf( suite, sizeof( suite ), "Standard - %d modes", modeCount( ) );
        snprintf( modes, sizeof( modes ), "%d modes", modeCount( ) );
        button( l.cellX( 2, 3 ), y, runW, l.controlH,
                captionFor( runW, tmp, suite, modes ),
                215, false, true, ButtonStyle::Run,
                useAGA ? "Run CPU, RAM and audio once, then software graphics in all native AGA modes."
                       : "Run CPU, RAM and audio once, software graphics in 42 modes. OpenGL runs separately." );
        y += l.controlStep;
        const char *groups[] = { "CPU", "RAM", "Audio", "2D", "3D", "Demo", "Visualizers", "OpenGL" };
        const char *hints[] = {
            "Run all CPU tests, including Dhrystone, Whetstone and integer arithmetic.",
            "Run all RAM tests to measure memory latency and copy speed.",
            "Run all audio tests for stereo mixing and AHI playback.",
            "Run all 2D drawing, copying and sprite tests in the current screen mode.",
            "Run all software 3D rendering tests in the current screen mode.",
            "Run all demoscene effects in the current screen mode.",
            "Run all music visualizers with synthetic audio in the current screen mode.",
            "Run the eight OpenGL tests. Requires RTG, MiniGL and a 16-bit or 32-bit mode."
        };
        const int ids[] = { 210, 211, 212, 213, 214, 218, 219, 220 };
        const int types[] = { 0, 1, 2, 3, 4, 6, 7, 8 };
        int groupW = l.cellW( 8 );
        for ( int g = 0; g < 8; ++g )
        {
            bool enabled = false;
            for ( int i = 0; !enabled && i < testCount; ++i )
            {
                enabled = chosenTest( types[g], i ) && testReady[i];
            }
            const char *caption = g == 6 ? captionFor( groupW, groups[g], "Vis FX", "FX" )
                                : g == 7 ? captionFor( groupW, groups[g], "GL", "GL" )
                                : g == 2 ? captionFor( groupW, groups[g], "Snd", "Snd" ) : groups[g];
            button( l.cellX( g, 8 ), y, groupW, l.controlH, caption, ids[g], false, enabled,
                    ButtonStyle::Category, hints[g] );
        }
        ui.rect( 8, l.tableY, l.listW, l.tableH, 0xd7dfeb );
        bool category = ui.w >= 760, unit = ui.w >= 600;
        int scoreX = 8 + l.listW * (l.small ? 73 : category ? 64 : unit ? 58 : 63) / 100;
        int categoryX = 8 + l.listW * 42 / 100, unitX = 8 + l.listW * 80 / 100;
        int nameEnd = category ? categoryX : scoreX;
        fitted( 12, l.tableY + (l.small ? 2 : 4), nameEnd - 16, "TEST" );
        fitted( scoreX, l.tableY + (l.small ? 2 : 4), (unit ? unitX : 8 + l.listW) - scoreX - 4,
                 "RESULT" );
        if ( category )
            fitted( categoryX, l.tableY + (l.small ? 2 : 4), scoreX - categoryX - 4, "CATEGORY" );
        if ( unit )
            fitted( unitX, l.tableY + (l.small ? 2 : 4), 8 + l.listW - unitX - 4, "UNIT" );
        for ( int row = 0; row < l.rows && row + scroll < testCount; row++ )
        {
            int i = testAtRow( row + scroll ), y = l.listY + row * l.rowH;
            bool ready = testReady[i];
            bool active = i == selected;
            uint32_t col = ready ? (active ? 0xffffff : 0x28364c) : 0x69717a;
            if ( i == hoveredTest && runningTest < 0 )
                hint = (ready ? "" : unavailable( i, setup ) + " | ") + requirementText( i, setup );
            ui.rect( 8, y, l.listW, l.rowH,
                      !ready    ? (active ? 0xc1c7ce : 0xe1e3e6)
                      : active  ? 0x315c92
                      : row % 2 ? 0xe8edf4
                                : 0xffffff );
            fitted( 12, y + 3, nameEnd - 16, tests[i].name, col );
            if ( category )
                fitted( categoryX, y + 3, scoreX - categoryX - 4, tests[i].category, col );
            fitted( scoreX, y + 3, (unit ? unitX : 8 + l.listW) - scoreX - 4, latestScore[i], col );
            if ( unit )
                fitted( unitX, y + 3, 8 + l.listW - unitX - 4, tests[i].unit, col );
            buttons.push_back( { 8, y, l.listW, l.rowH, 300 + i } );
        }
        if ( l.detailH )
        {
            std::string backend = graphicsTest( selected )
                                      ? std::string( rendererName( selected ) ) +
                                            (rendererSelectable( selected ) ? " | " : " (fixed) | ")
                                      : "";
            if ( selected >= 22 && selected < demo::firstTest )
                backend += std::string( visibilityName( selected ) ) + " | ";
            if ( cullingSelectable( selected ) )
                backend += backfaceCulling ? "BFC+ | " : "BFC- | ";
            fitted( 8, l.detailY + 3, ui.w - 16,
                     backend + tests[selected].name + " | " + tests[selected].unit, 0x354865 );
            if ( !l.small )
                fitted( 8, l.detailY + 19, ui.w - 16,
                         selected >= 24 && selected < demo::firstTest && visibility == Visibility::Faces
                             ? "Global far-to-near face sort, no Z; intersections approximate."
                             : tests[selected].description,
                         0x556278 );
            if ( l.detailH >= 64 )
            {
                if ( graphicsTest( selected ) && latestRow[selected] >= 0 )
                {
                    auto r = history.readAt( latestRow[selected] );
                    if ( !r.empty( ) )
                    {
                        const char *timing = glTest( selected ) ? "GL draw %.3f ms | Swap %.3f ms"
                                             : useAGA ? "Raster %.3f ms | SDL + AGA %.3f ms"
                                                      : "Raster %.3f ms | SDL + RTG %.3f ms";
                        snprintf( tmp, sizeof( tmp ), timing, atof( r[22].c_str( ) ), atof( r[23].c_str( ) ) );
                        fitted( 8, l.detailY + 35, ui.w - 16, tmp );
                    }
                }
                if ( selected >= 23 && selected < demo::firstTest )
                    fitted( 8, l.detailY + 51, ui.w - 16,
                             "BFC: opaque faces only; alpha always stays two-sided.", 0x556278 );
            }
        }
        for ( size_t i = 0; i < credits.size( ); ++i )
            uiText( 8, l.creditY + 1 + i * l.creditPitch( ), credits[i].c_str( ), 0x354865,
                     UILayout::compactCredits( ui.w, ui.h ) );
    }
    else
    {
        drawResults( l );
    }
    if ( picker != SetPicker::Upload )
    {
        drawScrollbar( l );
    }
    ui.rect( 0, l.footerY, ui.w, ui.h - l.footerY, 0xdfe5ee );
    std::string status = editingLabel ? "Label: " + label : message;
    int statusWidth = ui.w - 16;
    if ( tab == TabResults )
    {
        const char *link = ui.w >= 600 ? "Results website" : "WWW";
        int linkWidth = int( strlen( link ) ) * uiCharWidth( );
        int x = ui.w - 8 - linkWidth;
        uiText( x, l.footerY + 6, link, 0x184d91 );
        ui.rect( x, l.footerY + (l.small ? 15 : 18), linkWidth, 1, 0x184d91 );
        buttons.push_back( { x - 4, l.footerY, linkWidth + 8, ui.h - l.footerY, 253,
                             "Open " RESULT_VIEWER_URL " in your browser." } );
        statusWidth -= linkWidth + 12;
    }
    int columns = statusWidth / uiCharWidth( );
    if ( (l.small||tab==TabResults) && int( status.size( ) ) > columns )
    {
        auto split = status.rfind( ' ', columns );
        if ( split == std::string::npos || split == 0 )
            split = columns;
        uiText( 8, l.footerY + 2, status.substr( 0, split ).c_str( ), 0x273d5b, true );
        uiText( 8, l.footerY + 11, status.substr( split + (status[split]==' '), statusWidth / 6 ).c_str( ),
                0x273d5b, true );
    }
    else
        fitted( 8, l.footerY + 6, statusWidth, status, 0x273d5b );
    if ( !hint.empty( ) )
    {
        int top = l.listY + (rowForTest( hoveredTest )-scroll) * l.rowH;
        drawTooltip( l, top, top + l.rowH, hint );
    }
    else if ( hoveredHelp && runningTest < 0 )
    {
        for ( const auto &b : buttons )
        {
            if ( b.help == hoveredHelp )
            {
                drawTooltip( l, b.y, b.y + b.h, b.help );
                break;
            }
        }
    }
    if ( runningTest >= 0 && !graphicsTest( runningTest ) )
    {
        int pw = std::min( l.small ? 250 : 580, ui.w - 24 ), ph = std::min( l.small ? 88 : 186, ui.h - 40 ),
            x = (ui.w-pw) / 2, y = (ui.h-ph) / 2;
        ui.rect( x, y, pw, ph, 0x253c61 );
        ui.rect( x + 3, y + 3, pw - 6, ph - 6, 0xe9edf4 );
        char text[128];
        snprintf( text, sizeof( text ), "Running %d / %d", groupTotal ? groupIndex : 1,
                   groupTotal ? groupTotal : 1 );
        fitted( x + 12, y + (l.small ? 7 : 16), pw - 24, text, 0x233c63 );
        fitted( x + 12, y + (l.small ? 20 : 40), pw - 24, tests[runningTest].name );
        snprintf( text, sizeof( text ), "%.1f / %.1f s | ESC to stop", runningElapsed, duration );
        fitted( x + 12, y + (l.small ? 34 : 65), pw - 24, text );
        int barY = y + (l.small ? 48 : 91), barH = l.small ? 6 : 12;
        ui.rect( x + 12, barY, pw - 24, barH, 0xc6cfdb );
        ui.rect( x + 12, barY, int( (pw-24) * std::min( 1.0, runningElapsed / duration ) ), barH,
                  0x3b6396 );
        int stopW = l.small ? 82 : 170;
        button( (ui.w-stopW) / 2, y + ph - (l.small ? 25 : 42), stopW, l.small ? 17 : 28, "Stop (ESC)",
                 216, true );
    }
    ui.end( );
}
