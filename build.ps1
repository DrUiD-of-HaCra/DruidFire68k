param (
    [ValidateSet( '68020', '68030', '68040', '68060' )][string]$Cpu = '68020',
    [string]$DevRoot = $env:AMIGA_DEV_ROOT,
    [string]$SdlRoot,
    [switch]$Reproduce65
)
$ErrorActionPreference = 'Stop'
if ( !$DevRoot )
{
    throw 'Supply -DevRoot or set AMIGA_DEV_ROOT to the directory containing toolchain and sdk.'
}
if ( $Reproduce65 -and $Cpu -ne '68020' )
{
    throw 'Build 65 targets the 68020. Omit -Reproduce65 for other CPU variants.'
}
$DevRoot = (Resolve-Path -LiteralPath $DevRoot).Path
if ( $SdlRoot )
{
    $SdlRoot = (Resolve-Path -LiteralPath $SdlRoot).Path
}
$bin = Join-Path $DevRoot 'toolchain\bin'
$sdk = Join-Path $DevRoot 'sdk'
if ( !(Test-Path -LiteralPath "$bin/m68k-amigaos-g++.exe") )
{
    throw 'Set -DevRoot to the directory containing toolchain and sdk.'
}
$env:PATH = "$bin;" + $env:PATH
Push-Location $PSScriptRoot
try
{
    New-Item -ItemType Directory -Force build | Out-Null
    $lock = [IO.File]::Open( "$PSScriptRoot/build/build.lock", 'OpenOrCreate', 'Write', 'None' )
    try
    {
        if ( !$SdlRoot )
        {
            $SdlRoot = & python tools/sdl-sdk.py
            if ( $LASTEXITCODE -ne 0 )
            {
                throw 'SDL12-RTG SDK preparation failed.'
            }
        }
        & python tools/benchmark-inputs.py
        if ( $LASTEXITCODE -ne 0 )
        {
            throw 'Benchmark source preparation failed.'
        }
        & python prepare-vendor.py
        if ( $LASTEXITCODE -ne 0 )
        {
            throw 'Vendor preparation failed'
        }
        $base = @('-O2', "-mcpu=$Cpu", '-mhard-float', '-mcrt=nix20', '-fno-lto', '-D_HAVE_STDINT_H', "-DBENCH_CPU=$Cpu")
        $cfiles = @('src/platform.c', 'src/kernels.c', 'vendor/dhrystone/adapted.c', 'vendor/dhrystone/dhry_2.c', 'vendor/whetstone/adapted.c', 'vendor/whetstone/single.c')
        $inputs = @('build.ps1', 'prepare-vendor.py', 'vendor/dhrystone/dhry.h') + $cfiles
        $inputs += Get-ChildItem src, tests -File | Where-Object {
            $_.Extension -eq '.h' -or $_.Name -eq 'main.cpp'
        } | ForEach-Object {
            $_.Directory.Name+'/' + $_.Name
        }
        $manifest = foreach ( $path in ($inputs | Sort-Object -Unique) )
        {
            "$path $((Get-FileHash -LiteralPath $path).Hash)"
        }
        $stream = [IO.MemoryStream]::new( [Text.Encoding]::UTF8.GetBytes( ($manifest -join "`n") ) )
        try
        {
            $revision = (Get-FileHash -InputStream $stream).Hash.Substring( 0, 12 ).ToLowerInvariant( )
        }
        finally
        {
            $stream.Dispose( )
        }
        $counter = "$PSScriptRoot/build/build-number.txt"
        if ( !(Test-Path -LiteralPath $counter) )
        {
            [IO.File]::WriteAllText( $counter, "65" )
        }
        $number = 1 + [long]::Parse( [IO.File]::ReadAllText( $counter ).Trim( ) )
        $date = [DateTime]::UtcNow.ToString( 'yyyy-MM-dd HH:mm:ss UTC', [Globalization.CultureInfo]::InvariantCulture )
        if ( $Reproduce65 )
        {
            $number = 65
            $date = '2026-12-07 02:02:17 UTC'
            $revision = '05d3ea583e6e'
        }
        @("#define DRUIDFIRE_BUILD $number", "#define DRUIDFIRE_DATE `"$date`"", "#define DRUIDFIRE_REVISION `"$revision`"") | Set-Content build/build-info.h -Encoding Ascii
        $objects = @()
        for ( $i = 0; $i -lt $cfiles.Count; $i++ )
        {
            $obj = "build/part$i.o"
            $objects += $obj
            $extra = @()
            if ( $i -ge 2 )
            {
                $extra = @('-fno-inline', '-fno-ipa-cp', '-fno-ipa-sra', '-fno-tree-loop-optimize', '-fno-tree-dce', '-fno-builtin', '-Wno-implicit-function-declaration', '-Wno-implicit-int', '-Wno-int-conversion')
            }
            & "$bin\m68k-amigaos-gcc.exe" @base @extra "-I$SdlRoot/include" "-I$sdk\include" -std=gnu89 -include string.h -c $cfiles[$i] -o $obj
            if ( $LASTEXITCODE -ne 0 )
            {
                throw "Compilation failed: $($cfiles[$i])"
            }
        }
        # Both front ends share the workload objects, build number and source revision.
        foreach ( $program in 'DruidFire', 'DruidFireCLI' )
        {
            $frontEnd = 'build/main.o'
            $defines = @()
            if ( $program -eq 'DruidFireCLI' )
            {
                $frontEnd = 'build/cli.o'
                $defines = @('-DDRUIDFIRE_CLI')
            }
            & "$bin/m68k-amigaos-g++.exe" @base @defines -g -std=c++17 -fno-exceptions -fno-rtti -Ibuild "-I$SdlRoot/include" "-I$sdk/include" -c src/main.cpp -o $frontEnd
            if ( $LASTEXITCODE -ne 0 )
            {
                throw "Compilation failed: $program"
            }
            & "$bin/m68k-amigaos-g++.exe" @base $frontEnd @objects "$SdlRoot/lib/libSDL.a" "-L$sdk/lib" -lm '-Wl,--gc-sections' -o "build/$program.debug"
            if ( $LASTEXITCODE -ne 0 )
            {
                throw "Link failed: $program"
            }
            & "$bin/m68k-amigaos-strip.exe" -o "build/$program.new" "build/$program.debug"
            if ( $LASTEXITCODE -ne 0 )
            {
                throw "Strip failed: $program"
            }
        }
        if ( $Reproduce65 )
        {
            $releaseHashes = @{
                DruidFire = 'BB54B599D8DBFB88F4C12B9696FD59BD4F331255B4AEF87AFB15C2D767983276'
                DruidFireCLI = 'A770BFA085CB7F8A28892BF01960CBFFF52E6D196E87E1FD25DF97E91AC614E8'
            }
            foreach ( $program in $releaseHashes.Keys )
            {
                if ( (Get-FileHash -LiteralPath "build/$program.new").Hash -ne $releaseHashes[$program] )
                {
                    throw "$program differs from the archived build 65 executable."
                }
            }
        }
        # Commit the number before publishing so an interrupted publish cannot reuse it.
        if ( !$Reproduce65 )
        {
            [IO.File]::WriteAllText( "$counter.new", "$number`n" )
            [IO.File]::Replace( "$counter.new", $counter, [NullString]::Value )
        }
        foreach ( $program in 'DruidFire', 'DruidFireCLI' )
        {
            $staged = "$PSScriptRoot/build/$program.new"
            $output = "$PSScriptRoot/build/$program"
            if ( [IO.File]::Exists( $output ) )
            {
                [IO.File]::Replace( $staged, $output, [NullString]::Value )
            }
            else
            {
                [IO.File]::Move( $staged, $output )
            }
        }
        Write-Host "Built DruidFire and DruidFireCLI #$number ($revision, $date) for $Cpu + FPU."
    }
    finally
    {
        $lock.Dispose( )
    }

}
finally
{
    Pop-Location
}
