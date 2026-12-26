#include "platform.h"
#include <proto/exec.h>
#include <devices/timer.h>
#include <proto/bsdsocket.h>
#include <sys/filio.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

struct Library *SocketBase;

static struct timerequest *updateTimer;

// Bound startup waits separately from interactive CSV transfers.
static int socket_ready( LONG fd, int writing )
{
    struct timeval timeout = { 10, 0 };
    fd_set ready;
    if ( updateTimer )
    {
        if ( CheckIO( (struct IORequest *)updateTimer ) )
        {
            return 0;
        }
        timeout.tv_secs = 1;
    }
    FD_ZERO( &ready );
    FD_SET( fd, &ready );
    return WaitSelect( fd + 1, writing ? NULL : &ready, writing ? &ready : NULL,
                       NULL, &timeout, NULL ) > 0;
}

// Finish an IPv4 connection with a bounded wait on a nonblocking socket.
static int connect_server( LONG fd, struct sockaddr_in *address )
{
    ULONG nonblocking = 1;
    LONG error = 0;
    socklen_t size = sizeof( error );
    if ( IoctlSocket( fd, FIONBIO, &nonblocking ) < 0 )
    {
        return 0;
    }
    if ( connect( fd, (struct sockaddr *)address, sizeof( *address ) ) == 0 )
    {
        return 1;
    }
    error = Errno( );
    if ( error != EINPROGRESS && error != EWOULDBLOCK )
    {
        return 0;
    }
    return socket_ready( fd, 1 ) && getsockopt( fd, SOL_SOCKET, SO_ERROR, &error, &size ) == 0 && !error;
}

// Send the whole buffer even when TCP accepts only a prefix.
static int send_bytes( LONG fd, char *data, LONG length )
{
    while ( length > 0 && socket_ready( fd, 1 ) )
    {
        LONG count = send( fd, data, length, 0 );
        if ( count <= 0 )
        {
            return 0;
        }
        data += count;
        length -= count;
    }
    return length == 0;
}

// Copy the complete length-delimited reply, including bytes received with its headers.
static const char *read_body( LONG fd, FILE *file, long limit, char *headers, char *body, long pending )
{
    char *line = strstr( headers, "\r\n" ) + 2;
    long length = -1;
    while ( line < body - 2 )
    {
        char *end = strstr( line, "\r\n" );
        if ( !strncasecmp( line, "Content-Length:", 15 ) )
        {
            char *value = line + 15;
            value += strspn( value, " \t" );
            if ( length >= 0 || value == end || value + strspn( value, "0123456789" ) != end )
            {
                return "Invalid HTTP content length.";
            }
            length = strtol( value, NULL, 10 );
        }
        if ( !strncasecmp( line, "Transfer-Encoding:", 18 ) )
        {
            return "Expected a length-delimited HTTP response.";
        }
        line = end + 2;
    }
    if ( length < pending || length > limit )
    {
        return "Invalid HTTP download size.";
    }
    while ( 1 )
    {
        if ( fwrite( body, 1, pending, file ) != (size_t)pending )
        {
            return "Cannot write downloaded data.";
        }
        length -= pending;
        if ( !length )
        {
            return fflush( file ) == 0 ? NULL : "Cannot save downloaded data.";
        }
        body = headers;
        pending = socket_ready( fd, 0 ) ? recv( fd, body, length < 4096 ? length : 4096, 0 ) : -1;
        if ( pending <= 0 )
        {
            return "Incomplete HTTP download.";
        }
    }
}

// Check the HTTP status and receive the body for a successful download.
static const char *read_response( LONG fd, FILE *file, long limit, char *version )
{
    char headers[8193];
    static char status[64];
    size_t used = 0;
    while ( used < sizeof( headers ) - 1 && socket_ready( fd, 0 ) )
    {
        LONG count = recv( fd, headers + used, sizeof( headers ) - 1 - used, 0 );
        if ( count <= 0 )
        {
            break;
        }
        used += count;
        headers[used] = '\0';
        char *end = strstr( headers, "\r\n\r\n" );
        if ( end )
        {
            if ( (strncmp( headers, "HTTP/1.0 ", 9 ) && strncmp( headers, "HTTP/1.1 ", 9 )) ||
                 strspn( headers + 9, "0123456789" ) != 3 ||
                 (headers[12] != ' ' && strncmp( headers + 12, "\r\n", 2 )) )
            {
                return "Invalid HTTP status from result server.";
            }
            if ( limit && !strncmp( headers + 9, "200", 3 ) )
            {
                char *body = end + 4;
                return read_body( fd, file, limit, headers, body, used - (body-headers) );
            }
            if ( !limit && !strncmp( headers + 9, "204", 3 ) )
            {
                if ( version )
                {
                    const char key[] = "X-DruidFire-Version: ";
                    char *line = strstr( headers, "\r\n" ) + 2;
                    while ( line < end )
                    {
                        char *next = strstr( line, "\r\n" );
                        if ( !strncasecmp( line, key, sizeof( key ) - 1 ) )
                        {
                            const char *value = line + sizeof( key ) - 1;
                            size_t length = next - value;
                            if ( length > 0 && length < 16 && strspn( value, "0123456789." ) == length )
                            {
                                memcpy( version, value, length );
                                version[length] = '\0';
                            }
                            break;
                        }
                        line = next + 2;
                    }
                }
                return NULL;
            }
            snprintf( status, sizeof( status ), "Unexpected HTTP %.3s from result server.", headers + 9 );
            return status;
        }
    }
    return "Incomplete HTTP response from result server.";
}

// Post the unmodified CSV as the request body to the configured endpoint.
static const char *send_payload( LONG fd, FILE *file, long length, const char *host, unsigned port,
                                 const char *path )
{
    char buffer[4096];
    int header = snprintf( buffer, sizeof( buffer ),
                           "POST %s HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: text/csv\r\n"
                           "Content-Length: %ld\r\nConnection: close\r\n\r\n", path, host, port, length );
    if ( header < 0 || header >= (int)sizeof( buffer ) || !send_bytes( fd, buffer, header ) )
    {
        return "Cannot send result header.";
    }
    while ( length > 0 )
    {
        size_t chunk = length < (long)sizeof( buffer ) ? (size_t)length : sizeof( buffer );
        if ( fread( buffer, 1, chunk, file ) != chunk )
        {
            return "Cannot read complete result file.";
        }
        if ( !send_bytes( fd, buffer, chunk ) )
        {
            return "Connection lost sending results.";
        }
        length -= chunk;
    }
    return read_response( fd, NULL, 0, NULL );
}

// Request an uncompressed file with an explicit length from the results API.
static const char *get_payload( LONG fd, FILE *file, long limit, const char *host, unsigned port, const char *path )
{
    char header[2048];
    int size = snprintf( header, sizeof( header ), "GET %s HTTP/1.0\r\nHost: %s:%u\r\n"
                         "Accept-Encoding: identity\r\nConnection: close\r\n\r\n", path, host, port );
    if ( size < 0 || size >= (int)sizeof( header ) || !send_bytes( fd, header, size ) )
    {
        return "Cannot send HTTP request.";
    }
    return read_response( fd, file, limit, NULL );
}

// Ask for the latest release without sending a version, identifier or CSV.
static const char *request_version( LONG fd, const char *host, unsigned port, const char *path, char *version )
{
    char header[1024];
    int size = snprintf( header, sizeof( header ), "POST %s?check_for_updates=1 HTTP/1.1\r\n"
                         "Host: %s:%u\r\nX-DruidFire-Check: 1\r\nContent-Length: 0\r\n"
                         "Connection: close\r\n\r\n", path, host, port );
    if ( size < 0 || size >= (int)sizeof( header ) || !send_bytes( fd, header, size ) )
    {
        return "Cannot request release version.";
    }
    return read_response( fd, NULL, 0, version );
}

// Resolve the endpoint and release the socket on every transfer outcome.
static const char *transfer_to_host( FILE *file, long length, const char *host, unsigned port, const char *path,
                                     long limit, char *version )
{
    struct sockaddr_in address = { 0 };
    struct hostent *entry = gethostbyname( (STRPTR)host );
    const char *error;
    LONG fd;
    if ( !entry || entry->h_addrtype != AF_INET || entry->h_length != sizeof( address.sin_addr ) ||
         !entry->h_addr_list || !entry->h_addr_list[0] )
    {
        return "Cannot resolve server address.";
    }
    address.sin_len = sizeof( address );
    address.sin_family = AF_INET;
    address.sin_port = htons( port );
    memcpy( &address.sin_addr, entry->h_addr_list[0], sizeof( address.sin_addr ) );
    fd = socket( AF_INET, SOCK_STREAM, 0 );
    if ( fd < 0 )
    {
        return "Cannot open TCP socket.";
    }
    if ( fd < FD_SETSIZE && connect_server( fd, &address ) )
    {
        if ( version )
        {
            error = request_version( fd, host, port, path, version );
        }
        else
        {
            error = limit ? get_payload( fd, file, limit, host, port, path ) : send_payload( fd, file, length, host, port, path );
        }
    }
    else
    {
        error = "Cannot connect to result server.";
    }
    CloseSocket( fd );
    return error;
}

// Validate the endpoint and open the Amiga network library for one request.
static const char *transfer_file( FILE *file, const char *host, const char *port_text, const char *path,
                                  long limit, char *version )
{
    const char *error;
    const unsigned char *p;
    long length = 0, port = strtol( port_text, NULL, 10 );
    if ( !*host || host[strspn( host, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-" )] ||
         !*port_text || port_text[strspn( port_text, "0123456789" )] || port < 1 || port > 65535 )
    {
        return "Expected a host and TCP port 1-65535.";
    }
    if ( path[0] != '/' || strlen( path ) > (limit ? 1023u : 511u) )
    {
        return "Expected an HTTP path such as /results.php.";
    }
    for ( p = (const unsigned char *)path; *p; ++p )
    {
        if ( *p <= ' ' || *p >= 127 || *p == '#' )
        {
            return "Invalid HTTP path. Use percent encoding.";
        }
    }
    if ( !version && (!file || (!limit && (fseek( file, 0, SEEK_END ) != 0 || (length = ftell( file )) <= 0 ||
                             fseek( file, 0, SEEK_SET ) != 0))) )
    {
        return "Cannot read result file.";
    }
    SocketBase = OpenLibrary( "bsdsocket.library", 4 );
    if ( !SocketBase )
    {
        return "TCP/IP unavailable (bsdsocket.library).";
    }
    if ( version )
    {
        SetSocketSignals( 1UL << updateTimer->tr_node.io_Message.mn_ReplyPort->mp_SigBit, 0, 0 );
    }
    error = transfer_to_host( file, length, host, port, path, limit, version );
    CloseLibrary( SocketBase );
    SocketBase = NULL;
    return error;
}

// Give the optional startup request a private timer signal, including during DNS.
void check_for_updates( const char *host, const char *port, const char *path, char version[16] )
{
    struct MsgPort *reply;
    struct timerequest timer = { 0 };
    struct IORequest *io = (struct IORequest *)&timer;
    version[0] = '\0';
    if ( strchr( path, '?' ) )
    {
        return;
    }
    reply = CreateMsgPort( );
    if ( !reply )
    {
        return;
    }
    io->io_Message.mn_ReplyPort = reply;
    io->io_Message.mn_Length = sizeof( timer );
    if ( !OpenDevice( TIMERNAME, UNIT_VBLANK, io, 0 ) )
    {
        io->io_Command = TR_ADDREQUEST;
        timer.tr_time.tv_secs = 1;
        updateTimer = &timer;
        SendIO( io );
        transfer_file( NULL, host, port, path, 0, version );
        updateTimer = NULL;
        if ( !CheckIO( io ) )
        {
            AbortIO( io );
        }
        WaitIO( io );
        CloseDevice( io );
    }
    DeleteMsgPort( reply );
}

// Upload one saved result set.
const char *upload_result_file( FILE *file, const char *host, const char *port_text, const char *path )
{
    return transfer_file( file, host, port_text, path, 0, NULL );
}

// Download the catalogue or a dataset into the caller's staging file.
const char *download_result_file( FILE *file, const char *host, const char *port_text, const char *path, long limit )
{
    if ( limit <= 0 )
    {
        return "Invalid download limit.";
    }
    return transfer_file( file, host, port_text, path, limit, NULL );
}
