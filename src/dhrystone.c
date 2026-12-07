#include <stdlib.h>
#include <string.h>
#include "dhry-globals.inc"

// Read the Amiga benchmark clock in seconds.
extern double bench_now( void );

// Run the original workload, time it and validate its final state.
int dhry_run( int Number_Of_Runs, double *elapsed )
{
#include "dhry-locals.inc"

    double begin;
    int valid;
    Next_Ptr_Glob = (Rec_Pointer) malloc( sizeof( Rec_Type ) );
    Ptr_Glob = (Rec_Pointer) malloc( sizeof( Rec_Type ) );
    if ( !Ptr_Glob || !Next_Ptr_Glob )
    {
        free( Ptr_Glob );
        free( Next_Ptr_Glob );
        return 0;
    }
#include "dhry-init.inc"
    begin = bench_now( );
#include "dhry-loop.inc"
    *elapsed = bench_now( ) - begin;
    valid = Int_Glob == 5 && Bool_Glob == 1 && Ch_1_Glob == 'A' && Ch_2_Glob == 'B'
        && Arr_1_Glob[8] == 7 && Arr_2_Glob[8][7] == Number_Of_Runs + 10
        && Ptr_Glob->variant.var_1.Int_Comp == 17 && Next_Ptr_Glob->variant.var_1.Int_Comp == 18
        && Int_1_Loc == 5 && Int_2_Loc == 13 && Int_3_Loc == 7 && Enum_Loc == Ident_2
        && !strcmp( Str_1_Loc, "DHRYSTONE PROGRAM, 1'ST STRING" )
        && !strcmp( Str_2_Loc, "DHRYSTONE PROGRAM, 2'ND STRING" );
    free( Ptr_Glob );
    free( Next_Ptr_Glob );
    return valid;
}

#include "dhry-procedures.inc"
