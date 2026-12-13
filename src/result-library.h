#pragma once
#include <algorithm>
#include <cmath>
#include <dirent.h>
#include <map>
#include <set>
#include <tuple>
#include <strings.h>

// Offsets refer to original CSV records. The local benchmark history remains writable
// even while the user is viewing two imported files.
struct ComparisonRow {
    int a = -1, b = -1;
};
static const char *setDirectory = "PROGDIR:Results";
static ResultSet openedSet, referenceSet;
static CsvRows sessionRows;
static bool sessionOnly = false;
static std::string openedFile, referenceFile, saveName;
static std::string draftOnlineName;
static bool afterRun = false, openedOnline = false;
static bool editingOnlineName = false, selectOnlineName = false;
static std::vector<std::string> setFiles;
static std::vector<ComparisonRow> comparisons;
static std::map<std::string, double> bestPerformance;
static bool comparisonDirty = true, namingSet = false;
enum class SetPicker {
    Closed,
    Load,
    Compare,
    Upload,
    OnlineLoad,
    OnlineCompare
};
static SetPicker picker = SetPicker::Closed;

// Select the primary set of result rows.
static const CsvRows &primaryRows( )
{
    return openedFile.empty( ) ? (sessionOnly ? sessionRows : history) : openedSet.rows;
}

// Prepare the selected measurements with a stable set name and timestamp for upload.
static bool write_upload_csv( FILE *file, const CsvRows &rows, const std::string &name )
{
    std::string header = name.empty( ) ? result_header( ) : setHeader( ) + "\n";
    if ( !file || fputs( header.c_str( ), file ) < 0 )
    {
        return false;
    }
    bool written = true;
    std::string stamp = rows.saved;
    bool useFirstStamp = stamp.empty( );
    bool scanned = rows.scan( [&]( long, Record &row )
    {
        if ( !name.empty( ) )
        {
            if ( useFirstStamp )
            {
                stamp = row[1];
                useFirstStamp = false;
            }
            row.push_back( name );
            row.push_back( stamp );
        }
        written = written && write_csv_row( file, row );
    } );
    return scanned && written && fflush( file ) == 0;
}

// Build a display label for a saved result set.
static std::string setCaption( const ResultSet &set, const std::string &file )
{
    return set.name.empty( ) ? file : set.name;
}

// Normalize the test identifier used in result comparisons.
static std::string canonicalTest( const Record &r )
{
    return r[2] == "3D gradient" ? "2D gradient" : r[2];
}

// Find the test in the displayed ordering.
static int testPosition( const std::string &name )
{
    for ( int row = 0; row < testCount; row++ )
        if ( testNameMatches( testAtRow( row ), name ) )
            return row;
    return testCount;
}
enum ResultField {
    Group,
    Size,
    Bits,
    ScreenMode,
    TestName,
    Renderer,
    Vis,
    Cull,
    FieldCount
};
static std::string filters[FieldCount];
static int filterMenu = -1;
static std::vector<std::string> filterOptions;
static const char *fieldNames[] = { "Group", "Resolution", "Depth",      "Window mode",
                                    "Test",  "Renderer",   "Visibility", "Culling" };

// Read the result field used by the selected filter.
static std::string filterValue( const Record &r, int field )
{
    if ( field == TestName )
        return canonicalTest( r );
    if ( field == Group )
    {
        if ( testNameMatches( 22, r[2] ) )
            return "2D";
        if ( r[3] == "Geiss" || r[3] == "AVS" || r[3] == "MilkDrop 1" || r[3] == "MilkDrop 2" )
            return visualCategory;
        if ( r[2] == "Mode validation" )
            return "Modes";
        if ( r[3].compare( 0, 2, "2D" ) == 0 )
            return "2D";
        if ( r[3].compare( 0, 2, "3D" ) == 0 )
            return "3D";
        return r[3];
    }
    if ( r[10] == "0" )
        return "";
    switch ( field )
    {
    case Size:
        return r[10] + "x" + r[11];
    case Bits:
        return r[12];
    case ScreenMode:
        if ( r[7].find( "; output=offscreen" ) != std::string::npos )
            return "Offscreen";
        return r[16] == "1" ? "Full" : "Window";
    case Renderer:
        return resultRenderer( r );
    case Vis:
        return resultVisibility( r );
    case Cull:
        return !strcmp( resultCulling( r ), "BACK" ) ? "BFC on" : "BFC off";
    default:
        return "";
    }
}

// Check a result against the active filters.
static bool fitsFilters( const Record &r )
{
    for ( int f = 0; f < FieldCount; f++ )
        if ( !filters[f].empty( ) && filterValue( r, f ) != filters[f] )
            return false;
    return true;
}

// Reset the result list position and selection.
static void resetResultView( )
{
    scroll = 0;
    resultSelection = -1;
    comparisonDirty = true;
    filterMenu = -1;
    picker = SetPicker::Closed;
}

// Clear the active result filters.
static void clearFilters( )
{
    for ( auto &filter : filters )
        filter.clear( );
    resetResultView( );
}

// Open the picker for the selected filter.
static void openFilter( int field )
{
    bool closing = filterMenu == field;
    resetResultView( );
    namingSet = false;
    if ( closing )
        return;
    filterMenu = field;
    std::set<std::string> choices;
    for ( const CsvRows *rows : { &primaryRows( ), static_cast<const CsvRows *>( &referenceSet.rows ) } )
        rows->scan( [&]( long, const Record &r )
            {
            if ( field == TestName && !filters[Group].empty( ) && filterValue( r, Group ) != filters[Group] )
                return;
            auto value = filterValue( r, field );
            if ( !value.empty( ) )
                choices.insert( value );
        } );
    filterOptions.assign( choices.begin( ), choices.end( ) );
    if ( field == Bits || field == Size )
    {
        auto numeric = []( const std::string &s )
        {
            auto x = s.find( 'x' );
            return std::make_pair( atoi( s.c_str( ) ), x == s.npos ? 0 : atoi( s.c_str( ) + x + 1 ) );
        };
        std::stable_sort( filterOptions.begin( ), filterOptions.end( ),
                           [&]( const std::string &a, const std::string &b )
                          {
                               return numeric( a ) < numeric( b );
                           } );
    }
    else if ( field == Group )
    {
        auto visual = std::find( filterOptions.begin( ), filterOptions.end( ), visualCategory );
        if ( visual != filterOptions.end( ) )
            std::rotate( visual, visual + 1, filterOptions.end( ) );
    }
    else if ( field == TestName )
    {
        std::stable_sort( filterOptions.begin( ), filterOptions.end( ),
                           []( const std::string &a, const std::string &b )
                          {
                               return testPosition( a ) < testPosition( b );
                           } );
    }
    filterOptions.insert( filterOptions.begin( ), "" );
}

// Identify the metric used for result comparison.
static std::string metricKey( const Record &r )
{
    return csvquote( canonicalTest( r ) ) + "," + csvquote( r[19] );
}

// Build the key that pairs matching results.
static std::string comparisonKey( const Record &r )
{
    std::string key = metricKey( r );
    if ( r[10] == "0" )
        return key;
    for ( int i = 10; i <= 16; i++ )
        key += "," + csvquote( r[i] );
    return key + "," + resultRenderer( r ) + "," + resultVisibility( r ) + "," + resultCulling( r );
}

// Read the performance value from a result row.
static double performance( const Record &r )
{
    if ( r[17] != "OK" )
        return 0;
    char *end;
    double n = strtod( r[18].c_str( ), &end );
    if ( *end || !(n>0) || !std::isfinite( n ) )
        return 0;
    return r[19] == "ns/access" ? 1.0 / n : n;
}

// Pair the current result rows with their comparison rows.
static void rebuildComparisons( )
{
    if ( !comparisonDirty )
        return;
    comparisonDirty = false;
    resultSelection = -1;
    comparisons.clear( );
    bestPerformance.clear( );
    // Numeric display dimensions and the benchmark-list position precede the
    // exact configuration key, which also breaks ties between renderer variants.
    using Order = std::tuple<int, int, int, int, std::string>;
    struct Match {
        ComparisonRow offsets;
        double speed = 0;
        std::string metric;
    };
    std::map<Order, Match> ordered;
    bool single = referenceFile.empty( );
    for ( int side = 0; side < 2; side++ )
    {
        const CsvRows &rows = side ? referenceSet.rows : primaryRows( );
        if ( !rows.scan( [&]( long offset, const Record &r )
                 {
                 if ( !fitsFilters( r ) )
                     return;
                 Order order( atoi( r[10].c_str( ) ), atoi( r[11].c_str( ) ), atoi( r[12].c_str( ) ),
                               testPosition( r[2] ), comparisonKey( r ) );
                 auto &m = ordered[order];
                 if ( side )
                     m.offsets.b = offset;
                 else
                     {
                     m.offsets.a = offset;
                     if ( single )
                         {
                         m.speed = performance( r );
                         m.metric = metricKey( r );
                     }
                 }
             } ) )
        {
            message = "Result file changed or unavailable. Reload it.";
            return;
        }
    }
    for ( const auto &entry : ordered )
    {
        const auto &m = entry.second;
        comparisons.push_back( m.offsets );
        if ( single )
        {
            auto &best = bestPerformance[m.metric];
            best = std::max( best, m.speed );
        }
    }
}

// Build the path of a named result set.
static std::string setPath( const std::string &file )
{
    return std::string( setDirectory ) + "/" + file;
}

// Save exactly the offsets produced by one run under its start time.
static bool saveRun( size_t begin, const std::string &started )
{
    CsvRows run;
    run.path = sessionRows.path;
    run.session = true;
    run.saved = started;
    run.sessionOffsets.assign( sessionRows.sessionOffsets.begin( ) + begin, sessionRows.sessionOffsets.end( ) );
    run.count = run.sessionOffsets.size( );
    if ( run.empty( ) || !ensure_results_directory( setDirectory ) )
    {
        return false;
    }
    std::string name = "Test " + started;
    std::string base = started;
    std::replace( base.begin( ), base.end( ), ':', '-' );
    char tmp[32];
    snprintf( tmp, sizeof( tmp ), "run-%08lx.tmp", (unsigned long)&sessionRows );
    std::string temporary = setPath( tmp );
    std::string file, path;
    for ( unsigned n = 0; ; ++n )
    {
        std::string suffix = n ? "-" + number( n + 1 ) : "";
        file = base + suffix + ".csv";
        path = setPath( file );
        CsvFile existing( path );
        if ( existing.f )
        {
            continue;
        }
        FILE *f = fopen( temporary.c_str( ), "wb" );
        if ( !f )
        {
            return false;
        }
        bool ok = write_upload_csv( f, run, name + suffix );
        ok = fclose( f ) == 0 && ok;
        if ( ok && publish_results_file( temporary.c_str( ), path.c_str( ) ) )
        {
            break;
        }
        remove( temporary.c_str( ) );
        CsvFile otherWriter( path );
        if ( !ok || !otherWriter.f )
        {
            return false;
        }
    }
    if ( !loadSet( path.c_str( ), openedSet ) )
    {
        return false;
    }
    openedFile = file;
    openedOnline = false;
    referenceFile.clear( );
    referenceSet = {};
    clearFilters( );
    return true;
}

// Enumerate the available saved result sets.
static bool scanSets( )
{
    setFiles.clear( );
    if ( !ensure_results_directory( setDirectory ) )
        return false;
    DIR *dir = opendir( setDirectory );
    if ( !dir )
        return false;
    while ( auto *entry = readdir( dir ) )
    {
        std::string name = entry->d_name;
        if ( entry->d_type != DT_DIR && name.size( ) > 4 &&
             !strcasecmp( name.c_str( ) + name.size( ) - 4, ".csv" ) )
            setFiles.push_back( name );
    }
    closedir( dir );
    std::sort( setFiles.begin( ), setFiles.end( ) );
    return true;
}

// Check whether the name can be used for a result set.
static bool validSetName( const std::string &s )
{
    if ( s.empty( ) || s.size( ) > 26 || s.front( ) == ' ' || s.back( ) == ' ' )
        return false;
    for ( unsigned char c : s )
        if ( !(c>='0'&&c<='9') && !(c>='A'&&c<='Z') && !(c>='a'&&c<='z') &&
             c != ' ' && c != '-' && c != '_' && c != '\'' )
            return false;
    return true;
}

// Write the result set under the chosen name.
static bool saveSet( )
{
    if ( !validSetName( saveName ) )
    {
        message = "Use 1-26 letters, digits, spaces, ', - or _.";
        return false;
    }
    const CsvRows &rows = primaryRows( );
    if ( rows.empty( ) )
    {
        message = "No measurements to save.";
        return false;
    }
    if ( !scanSets( ) )
    {
        message = "Cannot open Results drawer.";
        return false;
    }
    std::string file = saveName + ".csv", path = setPath( file );
    for ( auto &name : setFiles )
        if ( !strcasecmp( file.c_str( ), name.c_str( ) ) )
        {
            message = "Name already exists. Choose another.";
            return false;
        }
    // The address is unique among live processes in AmigaOS shared memory.
    char tmp[32];
    snprintf( tmp, sizeof( tmp ), "ab-%08lx.tmp", (unsigned long)&saveName );
    std::string temporary = setPath( tmp ), stamp = timestamp( );
    FILE *f = fopen( temporary.c_str( ), "w" );
    if ( !f )
    {
        message = "Cannot create a file in Results.";
        return false;
    }
    fprintf( f, "%s\n", setHeader( ).c_str( ) );
    bool ok = rows.scan( [&]( long, const Record &row )
        {
        for ( const auto &value : row )
            fprintf( f, "%s,", csvquote( value ).c_str( ) );
        fprintf( f, "%s,%s\n", csvquote( saveName ).c_str( ), csvquote( stamp ).c_str( ) );
    } );
    ok = ok && !ferror( f );
    if ( fclose( f ) != 0 )
        ok = false;
    if ( ok )
        ok = publish_results_file( temporary.c_str( ), path.c_str( ) );
    if ( !ok )
    {
        remove( temporary.c_str( ) );
        message = "Save failed. Check free space and file name.";
        return false;
    }
    message = "Saved " + number( (int)rows.size( ) ) + " measurements in Results/" + file;
    namingSet = false;
    return true;
}

// Load the chosen primary or comparison set.
static void chooseSet( int index )
{
    bool compare = picker == SetPicker::Compare;
    int fileIndex = index;
    ResultSet incoming;
    std::string file = fileIndex >= 0 ? setFiles[fileIndex] : "";
    if ( !file.empty( ) && (!loadSet( setPath( file ).c_str( ), incoming )||incoming.rows.empty( )) )
    {
        message = "Cannot load " + file + " (empty or invalid DruidFire CSV).";
        return;
    }
    if ( compare )
    {
        if ( file.empty( ) )
        {
            incoming.name = index == -2 ? "Local history" : "This session";
            incoming.rows = index == -2 ? history : sessionRows;
        }
        referenceFile = file.empty( ) ? incoming.name : file;
        referenceSet = std::move( incoming );
    }
    else
    {
        openedFile = file;
        openedSet = std::move( incoming );
        sessionOnly = index == -1;
    }
    picker = SetPicker::Closed;
    scroll = 0;
    resultSelection = -1;
    comparisonDirty = true;
    const auto &set = compare ? referenceSet : openedSet;
    message = file.empty( )
                  ? (compare       ? "Comparing with " + referenceFile
                      : sessionOnly ? "Measurements since DruidFire started."
                                    : "Showing local history.")
                  : setCaption( set, file ) + " | " + (set.saved.empty( ) ? "Local CSV" : set.saved) +
                        " | " + number( (int)set.rows.size( ) ) + " records";
}
