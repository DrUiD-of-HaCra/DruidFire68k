param (
    [string]$DevRoot = $env:AMIGA_DEV_ROOT,
    [ValidateSet( '68020', '68030', '68040', '68060' )][string]$Cpu = '68020',
    [string]$SdlRoot,
    [switch]$Shared
)
$ErrorActionPreference = 'Stop'
if ( !$DevRoot )
{
    throw 'Set -DevRoot or AMIGA_DEV_ROOT to the directory containing toolchain and sdk.'
}
$dev = (Resolve-Path -LiteralPath $DevRoot).Path
if ( $SdlRoot )
{
    $SdlRoot = (Resolve-Path -LiteralPath $SdlRoot).Path
}
$bin = Join-Path $dev 'toolchain/bin'
$env:PATH = "$bin;" + $env:PATH

# Find an offline or cached input, otherwise fetch and verify the pinned file.
function Get-InputFile( $name, $url, $digest, $local )
{
    $file = Join-Path $inputDir $name
    if ( $local )
    {
        $file = Join-Path $local $name
    }
    elseif ( !(Test-Path -LiteralPath $file) -or (Get-FileHash $file).Hash -ne $digest )
    {
        Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile "$file.part"
        if ( (Get-FileHash "$file.part").Hash -ne $digest )
        {
            throw "Unexpected SHA-256 for $name"
        }
        Move-Item -LiteralPath "$file.part" -Destination $file -Force
    }
    if ( (Get-FileHash $file).Hash -ne $digest )
    {
        throw "Unexpected SHA-256 for $file"
    }
    return $file
}

# Stop at the first compiler, linker or extractor error.
function Invoke-BuildTool( $tool, [string[]]$arguments )
{
    & $tool @arguments
    if ( $LASTEXITCODE -ne 0 )
    {
        throw "$tool exited with code $LASTEXITCODE"
    }
}

Push-Location $PSScriptRoot
try
{
    $inputDir = (New-Item -ItemType Directory -Force build/inputs).FullName
    $lock = [IO.File]::Open( "$PSScriptRoot/build/build.lock", 'OpenOrCreate', 'Write', 'None' )
    $dhry = Get-InputFile 'dhry-c' 'https://www.netlib.org/benchmark/dhry-c' '038a7e9169787125c3451a6c941f3aca5db2d2f3863871afcdce154ef17f4e3e' $env:DRUIDFIRE_BENCHMARK_INPUTS
    $whet = Get-InputFile 'whets.c' 'http://www.roylongbottom.org.uk/whets.c' '8a460024b3a77ba78606e8b95d967520727da450d64b8cf0232ce30528228007' $env:DRUIDFIRE_BENCHMARK_INPUTS
    if ( $Shared -and !$SdlRoot )
    {
        throw 'Pass -SdlRoot with the SDK directory from the shared SDL12-RTG r12 archive.'
    }
    if ( !$SdlRoot )
    {
        $zip = Get-InputFile 'SDL12-RTG-1.2.15-r12.zip' 'https://github.com/DrUiD-of-HaCra/SDL12-RTG/releases/download/1.2.15-r12/SDL12-RTG.zip' '1e1bc535b39e7ed7d275889021a665b1d0ed727116543c999df1bb336246433f'
        Invoke-BuildTool 'tar.exe' @( '-xf', $zip, '-C', $inputDir, 'SDL12-RTG/include', 'SDL12-RTG/lib/libSDL.a', 'SDL12-RTG/lib/libGL.a' )
        $SdlRoot = Join-Path $inputDir 'SDL12-RTG'
    }
    # Read the Netlib shell archive as text. Only extract its three C inputs.
    $archive = [IO.File]::ReadAllLines( $dhry )
    foreach ( $name in 'dhry.h', 'dhry_1.c', 'dhry_2.c' )
    {
        $end = "//GO.SYSIN DD $name"
        $first = [Array]::IndexOf( $archive, "sed >$name <<'$end' 's/^-//'" ) + 1
        $last = [Array]::IndexOf( $archive, $end )
        if ( $first -eq 0 -or $last -le $first )
        {
            throw "Missing $name in Dhrystone archive"
        }
        $archive[$first..($last-1)] -replace '^-', '' | Set-Content "build/$name" -Encoding ASCII
    }
    # These line ranges refer to the exact upstream inputs verified above.
    $d = Get-Content build/dhry_1.c
    $d[0..29] + $d[31..42] | Set-Content build/dhry-globals.inc -Encoding ASCII
    $d[74..81] | Set-Content build/dhry-locals.inc -Encoding ASCII
    $d[89..102] | Set-Content build/dhry-init.inc -Encoding ASCII
    $d[138..182] | Set-Content build/dhry-loop.inc -Encoding ASCII
    $d[279..($d.Length-1)] | Set-Content build/dhry-procedures.inc -Encoding ASCII
    $w = [IO.File]::ReadAllLines( $whet )
    $w[547..770] -replace 'SPDP e1\[4\],timea,timeb, dtime\(\);', 'SPDP e1[4]; double timea,timeb;' | Set-Content build/whet-kernel.inc -Encoding ASCII

    $flags = @( '-O2', "-mcpu=$Cpu", '-mhard-float', '-mcrt=nix20', '-fno-lto', '-D_HAVE_STDINT_H', "-DBENCH_CPU=$Cpu", '-Ibuild', "-I$SdlRoot/include", "-I$dev/sdk/include" )
    $legacy = @( '-fno-inline', '-fno-ipa-cp', '-fno-ipa-sra', '-fno-tree-loop-optimize', '-fno-tree-dce', '-fno-builtin', '-Wno-implicit-function-declaration', '-Wno-implicit-int', '-Wno-int-conversion' )
    $objects = @()
    $application = @( 'src/platform.c', 'src/kernels.c', 'src/result-upload.c' )
    $library = "$SdlRoot/lib/libSDL.a"
    if ( $Shared )
    {
        $application += 'src/shared-platform.c'
        $library = "$SdlRoot/lib/libSDL12RTG.a"
    }
    foreach ( $source in $application + @( 'src/dhrystone.c', 'build/dhry_2.c', 'src/whetstone.c', 'whet-single' ) )
    {
        $object = 'build/' + [IO.Path]::GetFileNameWithoutExtension( $source ) + '.o'
        $precision = @()
        if ( $source -eq 'whet-single' )
        {
            $source = 'src/whetstone.c'
            $precision = @( '-DWHET_SINGLE' )
        }
        $argsC = $flags + $precision + @( '-std=gnu89', '-include', 'string.h', '-c', $source )
        if ( $source -notin $application )
        {
            $argsC += $legacy
        }
        Invoke-BuildTool "$bin/m68k-amigaos-gcc.exe" ($argsC + @( '-o', $object ))
        $objects += $object
    }
    foreach ( $program in 'DruidFire', 'DruidFireCLI' )
    {
        $cpp = $flags + @( '-std=c++17', '-fno-exceptions', '-fno-rtti' )
        if ( $program -eq 'DruidFireCLI' )
        {
            $cpp += '-DDRUIDFIRE_CLI'
        }
        Invoke-BuildTool "$bin/m68k-amigaos-g++.exe" ($cpp + @( '-c', 'src/main.cpp', '-o', "build/$program.o" ))
        Invoke-BuildTool "$bin/m68k-amigaos-g++.exe" ($flags + @("build/$program.o") + $objects + @( "$SdlRoot/lib/libGL.a", $library, "-L$dev/sdk/lib", '-lm', '-Wl,--gc-sections', '-s', '-o', "build/$program.new" ))
    }
    foreach ( $program in 'DruidFire', 'DruidFireCLI' )
    {
        Move-Item -Force -LiteralPath "build/$program.new" -Destination "build/$program"
    }
}
finally
{
    if ( $lock )
    {
        $lock.Dispose( )
    }
    Pop-Location
}
