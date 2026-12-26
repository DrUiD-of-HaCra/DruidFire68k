#pragma once
#include <stdio.h>
#define AB_STRING1( x ) #x
#define AB_STRING( x ) AB_STRING1( x )
#define BENCH_TARGET AB_STRING( BENCH_CPU )
#ifdef __cplusplus
extern "C" {
#endif
enum {
    INFO_SYSTEM,
    INFO_CPU,
    INFO_MEMORY,
    INFO_GRAPHICS,
    INFO_AUDIO,
    INFO_SECTIONS
};
typedef struct {
    int count[INFO_SECTIONS];
    char lines[INFO_SECTIONS][96][112];
    unsigned cpu_flags, cache_flags;
    char cpu[32];
    char graphics[80];
    char audio[80];
    char system[128];
    unsigned chip_kib, fast_kib, vram_kib;
} Hardware;
/* Measurement-time system information, also persisted with benchmark rows. */

// Create the result directory if necessary.
int ensure_results_directory( const char *path );

#define RESULT_UPLOAD_PATH "/results.php"
#define RESULT_VIEWER_URL "https://druidscave.alwaysdata.net/"

// Open the public results viewer in the configured Amiga browser.
int open_results_viewer( void );

// Read a numeric release version, leaving an empty string on failure.
void check_for_updates( const char *host, const char *port, const char *path, char version[16] );

// Post a saved result file and return an error message on failure.
const char *upload_result_file( FILE *file, const char *host, const char *port_text, const char *path );

// Download a length-delimited response into a staging file.
const char *download_result_file( FILE *file, const char *host, const char *port_text, const char *path, long limit );

// Publish a completed temporary results file.
int publish_results_file( const char *temporary, const char *destination );

// Collect the system information stored with benchmark results.
void hardware_read( Hardware *h );

// Check for the Lisa chip and the graphics.library version required by SDL.
int aga_available( void );

// Read the benchmark clock in seconds.
double bench_now( void );

// Check for a break request from the console.
int console_break_requested( void );

enum {
    MEMORY_BLOCK_COUNT = 16
};

// Measure the public memory blocks available for allocation.
void public_memory_blocks( unsigned *bytes, unsigned blocks[MEMORY_BLOCK_COUNT] );
// Load the Workbench tool artwork into SDL.
void window_load_icon( void );

// Attach the minimize gadget to the current Workbench window.
void window_add_iconify( void );

// Consume a verified click on the minimize gadget.
int window_iconify_clicked( unsigned long message_class );

// Check whether the application window is maximized.
int window_is_maximized( void );

// Set the zoom geometry for the application window.
void window_prepare_zoom( int maximized );

// Remember the current window dimensions for restoration.
int window_remember_size( void );

// Apply the client size limits to the window.
void window_size_limits( void );

// Expand the application window to its maximum size.
int window_maximize( void );

// Toggle between the normal and zoomed window sizes.
void window_toggle_zoom( void );

// Read the current window palette into RGB entries.
int window_read_palette( unsigned *rgb );

// Copy ARGB pixels into the application window.
int window_upload_argb( const unsigned *argb, int width, int height );

// Read the width and height of the window client area.
void window_client_size( int *width, int *height );

// Read the dimensions of the public screen.
void public_screen_size( int *width, int *height );

// Measure the requested Dhrystone iterations.
int dhry_run( int runs, double *elapsed );

// Measure the double-precision Whetstone workload.
int whet_run( long passes, double *weighted_seconds, double *checksum );

// Measure the single-precision Whetstone workload.
int whet_run_single( long passes, double *weighted_seconds, double *checksum );
#ifdef __cplusplus
}
#endif
