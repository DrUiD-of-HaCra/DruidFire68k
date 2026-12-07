"""Prepare the pinned Dhrystone and Whetstone inputs used by the build."""

import hashlib
import os
from pathlib import Path
from urllib.request import urlopen

project = Path( __file__ ).resolve( ).parents[1]
cache = project / 'build' / 'inputs'
cache.mkdir( parents=True, exist_ok=True )

# Reuse a verified local copy or download the exact input from the original distribution.
def input_bytes( name, url, expected ):
    local = os.environ.get( 'DRUIDFIRE_BENCHMARK_INPUTS' )
    path = (Path( local ) if local else cache) / name
    if ( local or path.is_file( ) ):
        data = path.read_bytes( )
    else:
        with urlopen( url, timeout=60 ) as response:
            data = response.read( )
    if ( hashlib.sha256( data ).hexdigest( ) != expected ):
        raise ValueError( f'Unexpected SHA-256 for {name}. Expected {expected}.' )
    if ( not local ):
        (cache/name).write_bytes( data )
    return data

archive = input_bytes(
    'dhry-c', 'https://www.netlib.org/benchmark/dhry-c',
    '038a7e9169787125c3451a6c941f3aca5db2d2f3863871afcdce154ef17f4e3e'
)
whetstone = input_bytes(
    'whets.c', 'https://www.roylongbottom.org.uk/whets.c',
    '8a460024b3a77ba78606e8b95d967520727da450d64b8cf0232ce30528228007'
)
dhry = project / 'vendor' / 'dhrystone'
dhry.mkdir( parents=True, exist_ok=True )
lines = archive.splitlines( )
for name in ( 'dhry.h', 'dhry_1.c', 'dhry_2.c' ):
    marker = b'//GO.SYSIN DD ' + name.encode( 'ascii' )
    header = b"sed >" + name.encode( 'ascii' ) + b" <<'" + marker + b"' 's/^-//'"
    start = lines.index( header ) + 1
    end = lines.index( marker, start )
    payload = (line.removeprefix( b'-' ) for line in lines[start:end])
    (dhry/name).write_bytes( b'\n'.join( payload ) + b'\n' )
(project/'vendor/whetstone/author.c').write_bytes( whetstone )
