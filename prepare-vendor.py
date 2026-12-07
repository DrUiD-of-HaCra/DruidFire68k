"""Reproducible harness adaptation; original benchmark workloads retained."""

from pathlib import Path
import re

p = Path( __file__ ).parent
d = p / 'vendor/dhrystone'
s = (d/'dhry_1.c').read_text( )
s = s.replace(
    'extern char     *malloc ();', '#include <stdlib.h>\n#include <string.h>\nextern double bench_now(void);'
)
s = s[: s.index( '/* variables for time measurement: */' )] + s[s.index( 'main ()' ) :]
start = s.index( 'main ()' )
body = s.index( '{', start )
s = s[:start] + 'int dhry_run(int Number_Of_Runs, double *elapsed)\n' + s[body:]
s = s.replace( '  REG   int             Number_Of_Runs;', '  double begin;\n  int valid;' )
s = s.replace(
    '  Ptr_Glob->Ptr_Comp',
    '  if (!Ptr_Glob || !Next_Ptr_Glob) { free(Ptr_Glob); free(Next_Ptr_Glob); return 0; }\n  Ptr_Glob->Ptr_Comp',
    1,
)
a = s.index( '  printf ("\\n");' )
b = s.index( '  for (Run_Index', a )
s = s[:a] + '  begin = bench_now();\n' + s[b:]
a = s.index( '  /**************/', s.index( 'for (Run_Index' ) )
b = s.index( '\nProc_1', a )
# Replace reporting/timing in main only; all Proc_* and Func_* remain unchanged.
s = s[:a] + '''  *elapsed = bench_now() - begin;
  valid = Int_Glob == 5 && Bool_Glob == 1 && Ch_1_Glob == 'A' && Ch_2_Glob == 'B'
    && Arr_1_Glob[8] == 7 && Arr_2_Glob[8][7] == Number_Of_Runs + 10
    && Ptr_Glob->variant.var_1.Int_Comp == 17 && Next_Ptr_Glob->variant.var_1.Int_Comp == 18
    && Int_1_Loc == 5 && Int_2_Loc == 13 && Int_3_Loc == 7 && Enum_Loc == Ident_2
    && !strcmp(Str_1_Loc,"DHRYSTONE PROGRAM, 1'ST STRING")
    && !strcmp(Str_2_Loc,"DHRYSTONE PROGRAM, 2'ND STRING");
  free(Ptr_Glob); free(Next_Ptr_Glob);
  return valid;
}

''' + s[b:]
(d/'adapted.c').write_text( s )
w = p / 'vendor/whetstone'
s = (w/'author.c').read_text( encoding='latin1' )
# Use the author's SPDP workload in both builds. EClock timestamps need double
# precision even when the workload variables are float.
a = s.index( '    void whetstones(long xtra, long x100, int calibrate)', s.index( 'main()' ) )
b = s.index( '    void pout(char title[18]', a )
kernels = s[a:b].replace( 'SPDP e1[4],timea,timeb, dtime();', 'SPDP e1[4];\n        double timea,timeb;' )
prefix = '''/* Workload: Roy Longbottom, whets.c (1996). See author.c for credits.
 * DruidFire changes: external monotonic timer, no console UI.
 * Built without inlining, IPA or LTO to retain procedure-call workload. */
#include <math.h>
#ifdef WHET_SINGLE
#define SPDP float
#define WHET_RUN whet_run_single
#else
#define SPDP double
#define WHET_RUN whet_run
#endif
extern double bench_now(void);
static double Check, TimeUsed, checks[9], section_times[9];
static double dtime(void) { return bench_now(); }
static void whetstones(long xtra, long x100, int calibrate);
static void pa(SPDP e[4], SPDP t, SPDP t2);
static void po(SPDP e[4], long j, long k, long l);
static void p3(SPDP *x, SPDP *y, SPDP *z, SPDP t, SPDP t1, SPDP t2);
static void pout(char *title, float ops, int type, double value, double seconds, int cal, int section) {
 (void)title; (void)ops; (void)type; (void)cal;
 checks[section]=value; section_times[section]=seconds;
 Check+=value; TimeUsed+=seconds;
}
'''
suffix = '''
int WHET_RUN(long passes, double *weighted_seconds, double *checksum) {
 int i; TimeUsed=0;
 whetstones(passes,100,1);
 *weighted_seconds=TimeUsed; *checksum=Check;
 for(i=1;i<=8;i++) if(!isfinite(checks[i]) || section_times[i]<0) return 0;
 return checks[3]==1.0 && checks[4]==12.0 && checks[7]==3.0 && checks[6]>0.9 && checks[6]<1.1;
}
'''
(w/'adapted.c').write_text( prefix + kernels + suffix )
print( 'Generated faithful workloads with DruidFire timing and validation harnesses.' )
