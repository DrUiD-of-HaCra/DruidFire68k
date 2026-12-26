#pragma once

struct ResultServer
{
    char host[256], port[6], path[512];

    // Read the same endpoint for publishing and browsing.
    bool read( bool quiet = false )
    {
        CsvFile config( "PROGDIR:server.txt" );
        char extra;
        int fields = config.f ? fscanf( config.f, "%255s %5s %511s %c", host, port, path, &extra ) : 0;
        if ( fields == 2 )
        {
            strcpy( path, RESULT_UPLOAD_PATH );
        }
        if ( fields != 2 && fields != 3 )
        {
            if ( !quiet )
            {
                message = "Set host, port and optional PHP path in server.txt.";
            }
            return false;
        }
        return true;
    }

    // Add catalogue parameters while preserving any endpoint query string.
    const char *get( FILE *file, const std::string &query, long limit ) const
    {
        std::string target = std::string( path ) + (strchr( path, '?' ) ? "&" : "?") + query;
        return download_result_file( file, host, port, target.c_str( ), limit );
    }
};

// Compare three numeric fields locally and accept no server-supplied text or URLs.
static bool newerRelease( const char *version )
{
    const int current[] = { DRUIDFIRE_MAJOR, DRUIDFIRE_MINOR, DRUIDFIRE_PATCH };
    int difference = 0;
    for ( int i = 0; i < 3; ++i )
    {
        size_t digits = strspn( version, "0123456789" );
        if ( !digits || digits > 4 || version[digits] != (i == 2 ? '\0' : '.') )
        {
            return false;
        }
        if ( !difference )
        {
            difference = atoi( version ) - current[i];
        }
        version += digits;
        if ( i < 2 )
        {
            ++version;
        }
    }
    return difference > 0;
}

// Check once per GUI or CLI launch, before any timed work.
static void startupUpdateCheck( )
{
    ResultServer server;
    CsvFile disabled( "PROGDIR:no-update-check" );
    if ( disabled.f || !server.read( true ) )
    {
        return;
    }
    char version[16];
    check_for_updates( server.host, server.port, server.path, version );
    if ( newerRelease( version ) )
    {
        if ( consoleOnly )
        {
            fprintf( stderr, "DruidFire %s available on GitHub.\n", version );
        }
        else
        {
            message = std::string( "DruidFire " ) + version + " available on GitHub.";
        }
    }
}

struct ServerSet
{
    std::string id, name, hardware, date, count;
};
static std::vector<ServerSet> serverPage;
static std::vector<std::string> pageCursors;
static std::string searchText, submittedSearch;
static bool serverHasNext = false;

struct DownloadedSet
{
    std::string path;

    // Release the temporary Amiga file after the last view using it is replaced.
    ~DownloadedSet( )
    {
        if ( !path.empty( ) )
        {
            remove( path.c_str( ) );
        }
    }
};
static DownloadedSet serverFiles[2];

// Check whether the results picker is showing the remote catalogue.
static bool browsingServer( )
{
    return picker == SetPicker::OnlineLoad || picker == SetPicker::OnlineCompare;
}

// Identify either source of selectable result sets.
static bool inCatalogue( )
{
    return tab == TabResults && (browsingServer( ) || picker == SetPicker::Load || picker == SetPicker::Compare);
}

struct LocalItem
{
    int index;
    std::string name, date, hardware;
    unsigned count;
};
static std::vector<LocalItem> localPage;
static std::string uploadHardware, uploadSummary;

// Format the machine recorded in the CSV, including available memory measurements.
static std::string measuredHardware( const Record &r )
{
    std::string text = r[5];
    if ( r[4].find( "UAE" ) != std::string::npos || r[8].find( "UAE" ) != std::string::npos )
    {
        text = "UAE " + (text.compare( 0, 2, "68" ) == 0 ? text.substr( 2 ) : text);
    }
    for ( const char *key : { "Fast RAM ", "VRAM " } )
    {
        bool vram = key[0] == 'V';
        if ( vram && r[8].find( " / " ) != std::string::npos )
        {
            text += " P96";
        }
        auto pos = r[7].find( key );
        if ( pos != std::string::npos )
        {
            unsigned kib = strtoul( r[7].c_str( ) + pos + strlen( key ), nullptr, 10 );
            if ( kib )
            {
                text += " " + (kib % 1024 ? number( kib ) + " KiB" : number( kib / 1024 ) + " MB");
                text += vram ? " VRAM" : " Fast";
            }
        }
    }
    return text;
}

// Fold ASCII case to apply the same search terms to names and measurements.
static std::string lowerText( std::string text )
{
    for ( char &c : text )
    {
        if ( c >= 'A' && c <= 'Z' )
        {
            c += 'a' - 'A';
        }
    }
    return text;
}

// Look up local sets by all query words and order them by their recorded dates.
static void listLocal( bool compare )
{
    picker = compare ? SetPicker::Compare : SetPicker::Load;
    editingOnlineName = false;
    namingSet = false;
    filterMenu = -1;
    scroll = 0;
    localPage.clear( );
    submittedSearch = searchText;
    bool diskAvailable = scanSets( );
    std::vector<std::string> terms;
    size_t start = searchText.find_first_not_of( ' ' );
    while ( start != std::string::npos )
    {
        size_t end = searchText.find( ' ', start );
        terms.push_back( lowerText( searchText.substr( start, end - start ) ) );
        start = searchText.find_first_not_of( ' ', end );
    }
    if ( sessionPath[0] )
    {
        legacyHistory = read_results( "results.csv" );
    }
    for ( int i = -2 - int( sessionRuns.size( ) ); i < int( setFiles.size( ) ); ++i )
    {
        ResultSet set;
        if ( i >= 0 && !loadSet( setPath( setFiles[i] ).c_str( ), set ) )
        {
            continue;
        }
        const CsvRows &rows = i < 0 ? localRows( i ) : set.rows;
        if ( rows.empty( ) )
        {
            continue;
        }
        LocalItem item{ i, i <= -3 ? sessionRuns[-3-i].name : i == -2 ? "Local history" :
                        i == -1 ? "This session" : setCaption( set, setFiles[i] ), rows.saved, "", rows.size( ) };
        auto firstRow = rows.firstRow( );
        if ( firstRow.empty( ) )
        {
            continue;
        }
        item.hardware = measuredHardware( firstRow );
        if ( item.date.empty( ) )
        {
            item.date = firstRow[1];
        }
        auto pending = terms;

        // Match remaining terms against hardware and tests recorded in this set.
        auto match = [&]( long, const Record &r )
        {
            if ( pending.empty( ) )
            {
                return;
            }
            std::string text = lowerText( item.name + " " + measuredHardware( r ) + " " + r[2] + " " +
                                          r[4] + " " + r[5] + " " + r[7] + " " + r[8] );
            pending.erase( std::remove_if( pending.begin( ), pending.end( ), [&]( const std::string &word )
            {
                return text.find( word ) != std::string::npos;
            } ), pending.end( ) );
        };
        match( 0, firstRow );
        bool ok = pending.empty( ) || rows.scan( match );
        if ( ok && pending.empty( ) )
        {
            localPage.push_back( std::move( item ) );
        }
    }
    std::stable_sort( localPage.begin( ), localPage.end( ), []( const LocalItem &a, const LocalItem &b )
    {
        if ( (a.index<=-3) != (b.index<=-3) )
        {
            return a.index <= -3;
        }
        if ( (a.index<0) != (b.index<0) )
        {
            return a.index >= 0;
        }
        return a.date > b.date;
    } );
    message = diskAvailable ? "" : "Cannot open Results drawer. Showing available measurements.";
}

// Prepare a publication draft from the selected local set.
static void showUpload( )
{
    const CsvRows &rows = primaryRows( );
    Record row = rows.firstRow( );
    if ( row.empty( ) )
    {
        message = "Cannot read measurement.";
        return;
    }
    draftOnlineName = rows.name;
    uploadHardware = measuredHardware( row );
    uploadSummary = rows.count == 1 ? row[2] + "  " + (row[17] == "OK" ? row[18] + " " + row[19] : row[17]) :
                                     number( rows.count ) + " measurements";
    editingOnlineName = true;
    selectOnlineName = true;
    filterMenu = -1;
    namingSet = false;
    tab = TabResults;
    picker = SetPicker::Upload;
    message = "Enter a name. Send publishes measurements and hardware details.";
}

// Encode arbitrary search text as one HTTP query parameter.
static std::string encodeSearch( const std::string &text )
{
    const char *hex = "0123456789ABCDEF";
    std::string encoded;
    for ( unsigned char c : text )
    {
        encoded += '%';
        encoded += hex[c >> 4];
        encoded += hex[c & 15];
    }
    return encoded;
}

// Fetch one page and replace the visible list only after validating the whole response.
static bool fetchServerPage( const std::string &query, const std::string &after )
{
    ResultServer server;
    if ( !server.read( ) )
    {
        return false;
    }
    CsvFile csv( tmpfile( ) );
    if ( !csv.f )
    {
        message = "Cannot create a temporary catalogue.";
        return false;
    }
    message = "Searching the result server...";
    drawUI( );
    const char *error = server.get( csv.f, "details=1&q=" + encodeSearch( query ) + "&after=" + after, 32768 );
    if ( error )
    {
        message = error;
        return false;
    }
    rewind( csv.f );
    char line[1200];
    message = "Invalid server catalogue.";
    if ( !fgets( line, sizeof( line ), csv.f ) )
    {
        return false;
    }
    Record header = csvparse( line );
    bool details = header == Record{ "id", "name", "hardware", "date", "count" };
    if ( !details && header != Record{ "id", "name", "hardware" } )
    {
        return false;
    }
    std::vector<ServerSet> next;
    std::string previous = after;
    while ( fgets( line, sizeof( line ), csv.f ) )
    {
        auto values = csvparse( line );
        if ( next.size( ) >= 26 || !strchr( line, '\n' ) || values.size( ) != header.size( ) || values[0].size( ) != 64 ||
             values[0].find_first_not_of( "0123456789abcdef" ) != std::string::npos || values[0] <= previous )
        {
            return false;
        }
        previous = values[0];
        next.push_back( { values[0], values[1], values[2], details ? values[3] : "", details ? values[4] : "" } );
    }
    if ( ferror( csv.f ) )
    {
        return false;
    }
    serverHasNext = next.size( ) == 26;
    if ( serverHasNext )
    {
        next.pop_back( );
    }
    serverPage.swap( next );
    submittedSearch = query;
    scroll = 0;
    message = serverPage.empty( ) ? "No matching sets." : "Select a set to download.";
    return true;
}

// Download and validate the selected CSV before switching either comparison slot.
static void openServerSet( const ServerSet &item )
{
    ResultServer server;
    if ( !server.read( ) )
    {
        return;
    }
    static unsigned serial;
    char path[40];
    snprintf( path, sizeof( path ), "T:df-%08lx-%08x.csv", (unsigned long)&serverFiles, ++serial );
    DownloadedSet incoming{ path };
    FILE *file = fopen( path, "wb" );
    if ( !file )
    {
        message = "Cannot create a download in T:.";
        return;
    }
    message = "Downloading " + item.name + "...";
    drawUI( );
    const char *error = server.get( file, "id=" + item.id, 8L * 1024 * 1024 );
    bool closed = fclose( file ) == 0;
    if ( error || !closed )
    {
        message = error ? error : "Cannot save downloaded set.";
        return;
    }
    ResultSet loaded;
    if ( !loadSet( path, loaded ) || loaded.rows.empty( ) )
    {
        message = "Invalid DruidFire CSV from server.";
        return;
    }
    bool compare = picker == SetPicker::OnlineCompare;
    loaded.name = item.name;
    (compare ? referenceSet : openedSet) = std::move( loaded );
    (compare ? referenceFile : openedFile) = item.name.empty( ) ? item.id : item.name;
    if ( !compare )
    {
        sessionOnly = false;
        openedOnline = true;
        referenceFile.clear( );
        referenceSet = {};
        clearFilters( );
    }
    serverFiles[compare ? 1 : 0].path.swap( incoming.path );
    resetResultView( );
    message = compare ? "Comparing with " + item.name : item.name;
}
