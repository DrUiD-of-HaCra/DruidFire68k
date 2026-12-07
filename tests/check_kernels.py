"""Catch algebraic folding that invalidates the dependency microbenchmark."""

from pathlib import Path
import os
import re
import subprocess

project = Path( __file__ ).resolve( ).parents[1]
env = os.environ.copy( )
if ( env.get( 'AMIGA_DEV_ROOT' ) ):
    toolbin = Path( env['AMIGA_DEV_ROOT'] ) / 'toolchain' / 'bin'
    env['PATH'] = str( toolbin ) + os.pathsep + env['PATH']
asm = subprocess.check_output(
    [str( toolbin/'m68k-amigaos-objdump.exe' ) if env.get( 'AMIGA_DEV_ROOT' ) else 'm68k-amigaos-objdump.exe',
     '-m', 'm68k:68020', '-d', str( project/'build/part1.o' )],
    env=env,
    text=True,
)
kernel = asm.split( '<_integer_chain>:', 1 )[1].split( '<_pointer_walk>:', 1 )[0]
multiplies = re.findall( r'\bmul[su]l\b', kernel )
assert len( multiplies ) == 8, f'Expected 4 multiplies on each path, got {len( multiplies )}'
print( 'PASS: eight retained multiply instructions (four on each dependency/independent path).' )
