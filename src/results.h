#pragma once
#include <stdio.h>
#include <string>
#include <vector>
#include <time.h>
#include <string.h>
namespace ab {

// Quote a field for CSV output.
inline std::string csvquote( const std::string &s )
{
    std::string r = "\"";
    for ( char c : s )
    {
        if ( c == '\"' )
            r += '\"';
        if ( c == '\n' || c == '\r' )
            r += ' ';
        else
            r += c;
    }
    return r + '\"';
}

// Parse fields from a CSV record.
inline std::vector<std::string> csvparse( const char *p )
{
    std::vector<std::string> out;
    std::string s;
    bool q = false;
    for ( ; *p && *p != '\n' && *p != '\r'; p++ )
    {
        if ( *p == '\"' )
        {
            if ( q && p[1] == '\"' )
            {
                s += '\"';
                p++;
            }
            else
                q = !q;
        }
        else if ( *p == ',' && !q )
        {
            out.push_back( s );
            s.clear( );
        }
        else
            s += *p;
    }
    out.push_back( s );
    return out;
}
struct Result {
    std::string stamp, test, category, label, cpu, graphics, audio, target, mode, status = "OK", unit, detail;
    int rw = 0, rh = 0, rb = 0, aw = 0, ah = 0, ab = 0, fullscreen = 0;
    unsigned flags = 0, checksum = 0, cache_flags = 0;
    double value = 0, seconds = 0, iterations = 0, render = 0, present = 0;
};

// Convert the numeric value to its text representation.
inline std::string number( double v )
{
    char b[64];
    snprintf( b, sizeof( b ), "%.9g", v );
    return b;
}

// Convert the numeric value to its text representation.
inline std::string number( unsigned v )
{
    char b[32];
    snprintf( b, sizeof( b ), "%u", v );
    return b;
}

// Convert the numeric value to its text representation.
inline std::string number( int v )
{
    char b[32];
    snprintf( b, sizeof( b ), "%d", v );
    return b;
}

// Return the CSV column header for result files.
inline const char *result_header( )
{
    return "schema,timestamp,test,category,label,cpu,cpu_flags,build_target,graphics,audio,requested_width,requested_height,requested_bpp,actual_width,actual_height,actual_bpp,fullscreen,status,value,unit,seconds,iterations,render_ms,present_ms,checksum,detail,exec_cache_flags\n";
}

// Build the ordered CSV fields of a result.
inline std::vector<std::string> fields( const Result &r )
{
    return { "2",
             r.stamp,
             r.test,
             r.category,
             r.label,
             r.cpu,
             number( r.flags ),
             r.target,
             r.graphics,
             r.audio,
             number( r.rw ),
             number( r.rh ),
             number( r.rb ),
             number( r.aw ),
             number( r.ah ),
             number( r.ab ),
             number( r.fullscreen ),
             r.status,
             r.status == "OK" ? number( r.value ) : "",
             r.unit,
             number( r.seconds ),
             number( r.iterations ),
             number( r.render ),
             number( r.present ),
             number( r.checksum ),
             r.detail,
             number( r.cache_flags ) };
}

// Quote a row and write it to the CSV stream.
inline bool write_csv_row( FILE *file, const std::vector<std::string> &values )
{
    std::string line;
    for ( const auto &value : values )
    {
        if ( !line.empty( ) )
            line += ',';
        line += csvquote( value );
    }
    line += '\n';
    return fputs( line.c_str( ), file ) >= 0;
}

// Write one benchmark result to the open file.
inline bool write_result( FILE *file, const Result &result )
{
    return write_csv_row( file, fields( result ) ) && fflush( file ) == 0;
}

// Append a benchmark result and report its file offsets.
inline bool append_result( const char *path, const Result &r, long *position = nullptr,
                            long *end = nullptr )
{
    FILE *f = fopen( path, "a+" );
    if ( !f )
        return false;
    if ( fseek( f, 0, SEEK_END ) )
    {
        fclose( f );
        return false;
    }
    long size = ftell( f );
    if ( size < 0 )
    {
        fclose( f );
        return false;
    }
    if ( size > 0 )
    {
        rewind( f );
        char h[1024];
        if ( !fgets( h, sizeof( h ), f ) || std::string( h ) != result_header( ) )
        {
            fclose( f );
            return false;
        }
        if ( fseek( f, 0, SEEK_END ) )
        {
            fclose( f );
            return false;
        }
    }
    else
        fputs( result_header( ), f );
    long offset = ftell( f );
    if ( offset < 0 )
    {
        fclose( f );
        return false;
    }
    if ( position )
        *position = offset;
    bool ok = write_result( f, r ) && !ferror( f );
    if ( end )
    {
        *end = ftell( f );
        ok = ok && *end >= 0;
    }
    return fclose( f ) == 0 && ok;
}
using Rows = std::vector<std::vector<std::string>>;

// Recognize the saved set header.
inline std::string setHeader( )
{
    std::string header = result_header( );
    header.pop_back( );
    return header + ",set_name,saved_at";
}
using Record = Rows::value_type;
struct CsvFile {
    FILE *f;

    // Take ownership of an already open result stream.
    explicit CsvFile( FILE *stream ) : f( stream )
    {
    }

    // Open the CSV input for reading.
    explicit CsvFile( const std::string &path )
        : f( path.empty( ) ? nullptr : fopen( path.c_str( ), "r" ) )
    {
    }

    // Close the result file.
    ~CsvFile( )
    {
        if ( f )
            fclose( f );
    }

    // Prevent copying resources owned by this instance.
    CsvFile( const CsvFile & ) = delete;
};

// Decode one result record from CSV.
inline bool parseRecord( char *line, Record &r, bool named )
{
    r = csvparse( line );
    return r.size( ) == (named ? 29u : 27u) && r[0] == "2";
}
struct CsvRows {
    std::string path, name, saved;
    unsigned count = 0;
    long end = 0;
    bool named = false, local = false, session = false;
    std::vector<long> sessionOffsets;

    // Return the number of entries.
    unsigned size( ) const
    {
        return count;
    }

    // Return true when the file contains no indexed rows.
    bool empty( ) const
    {
        return !count;
    }

    // Read a result record at the given file offset.
    Record readAt( FILE *f, long offset ) const
    {
        if ( !f || offset < 0 || fseek( f, offset, SEEK_SET ) )
            return {};
        char line[8192];
        Record row;
        if ( !fgets( line, sizeof( line ), f ) || (!strchr( line, '\n' )&&!feof( f )) ||
             !parseRecord( line, row, named ) )
            return {};
        if ( named && (row[27]!=name||row[28]!=saved) )
            return {};
        row.resize( 27 );
        return row;
    }

    // Read a result record at the given file offset.
    Record readAt( long offset ) const
    {
        CsvFile file( path );
        return readAt( file.f, offset );
    }

    // Read the first indexed measurement, skipping damaged lines in legacy history.
    Record firstRow( ) const
    {
        CsvFile file( path );
        if ( empty( ) || !file.f )
        {
            return {};
        }
        if ( session )
        {
            return readAt( file.f, sessionOffsets.front( ) );
        }
        char line[8192];
        if ( !fgets( line, sizeof( line ), file.f ) )
        {
            return {};
        }
        do
        {
            long offset = ftell( file.f );
            Record row = readAt( file.f, offset );
            if ( !row.empty( ) || offset < 0 || ftell( file.f ) <= offset )
            {
                return row;
            }
        } while ( local && !feof( file.f ) && !ferror( file.f ) );
        return {};
    }

    // Scan the result file and index its rows.
    template <typename Visitor> bool scan( Visitor visit ) const
    {
        if ( empty( ) )
            return true;
        CsvFile file( path );
        if ( !file.f )
            return false;
        if ( session )
        {
            for ( long offset : sessionOffsets )
            {
                auto r = readAt( file.f, offset );
                if ( r.empty( ) )
                    return false;
                visit( offset, r );
            }
            return true;
        }
        char line[8192];
        if ( !fgets( line, sizeof( line ), file.f ) )
            return false;
        unsigned seen = 0;
        while ( seen < count )
        {
            long offset = ftell( file.f );
            if ( offset < 0 || !fgets( line, sizeof( line ), file.f ) )
                return false;
            if ( !strchr( line, '\n' ) && !feof( file.f ) )
                return false;
            Record row;
            if ( !parseRecord( line, row, named ) )
            {
                if ( local )
                    continue;
                return false;
            }
            if ( named && (row[27]!=name||row[28]!=saved) )
                return false;
            row.resize( 27 );
            visit( offset, row );
            ++seen;
        }
        return !ferror( file.f );
    }
};
struct ResultSet {
    std::string name, saved;
    CsvRows rows;
};

// Load entries from the selected result set.
inline bool loadSet( const char *path, ResultSet &out, bool allowDamagedRows = false )
{
    CsvFile file( path );
    FILE *f = file.f;
    if ( !f )
        return false;
    char line[8192];
    ResultSet next;
    if ( !fgets( line, sizeof( line ), f ) )
        return false;
    std::string header( line, strcspn( line, "\r\n" ) );
    if ( header.compare( 0, 3, "\xef\xbb\xbf" ) == 0 )
        header.erase( 0, 3 );
    auto &rows = next.rows;
    rows.path = path;
    rows.local = allowDamagedRows;
    rows.named = header == setHeader( );
    if ( !rows.named && header + "\n" != result_header( ) )
        return false;
    while ( fgets( line, sizeof( line ), f ) )
    {
        if ( !strchr( line, '\n' ) && !feof( f ) )
            return false;
        Record r;
        if ( !parseRecord( line, r, rows.named ) )
        {
            if ( rows.local )
                continue;
            return false;
        }
        if ( rows.named )
        {
            if ( !rows.count )
            {
                rows.name = r[27];
                rows.saved = r[28];
            }
            else if ( rows.name != r[27] || rows.saved != r[28] )
                return false;
        }
        ++rows.count;
    }
    rows.end = ftell( f );
    if ( ferror( f ) || rows.end < 0 )
        return false;
    next.name = rows.name;
    next.saved = rows.saved;
    out = std::move( next );
    return true;
}

// Read benchmark results from disk.
inline CsvRows read_results( const char *path )
{
    ResultSet set;
    if ( !loadSet( path, set, true ) )
    {
        set.rows.path = path;
        set.rows.local = true;
    }
    return std::move( set.rows );
}

// Format the timestamp stored with results.
inline std::string timestamp( )
{
    time_t t = time( 0 );
    struct tm *v = localtime( &t );
    char b[40];
    if ( v )
        strftime( b, sizeof( b ), "%Y-%m-%d %H:%M:%S", v );
    else
        strcpy( b, "unknown" );
    return b;
}
}
