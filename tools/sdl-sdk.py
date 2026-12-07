"""Prepare SDL headers and the static library from the pinned SDK release."""

import hashlib
import io
from pathlib import Path
from urllib.request import urlopen
from zipfile import ZipFile

url = 'https://github.com/DrUiD-of-HaCra/SDL12-RTG/releases/download/1.2.14-r1/SDL12-RTG.zip'
expected = 'abf9356fe5c0657544a63bff7b7582a50a797cfa641be0b9408ea0ef5a322311'
cache = Path( __file__ ).resolve( ).parents[1] / 'build' / 'inputs'
cache.mkdir( parents=True, exist_ok=True )
archive = cache / 'SDL12-RTG-1.2.14-r1.zip'
data = archive.read_bytes( ) if archive.is_file( ) else b''
if ( hashlib.sha256( data ).hexdigest( ) != expected ):
    with urlopen( url, timeout=60 ) as response:
        data = response.read( )
    if ( hashlib.sha256( data ).hexdigest( ) != expected ):
        raise ValueError( 'SDL12-RTG SDK download failed SHA-256 verification.' )
    archive.write_bytes( data )

with ZipFile( io.BytesIO( data ) ) as sdk:
    for member in sdk.namelist( ):
        if ( member.startswith( 'SDL12-RTG/include/' ) or member == 'SDL12-RTG/lib/libSDL.a' ):
            sdk.extract( member, cache )
print( cache / 'SDL12-RTG' )
