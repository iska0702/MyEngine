$ErrorActionPreference = 'Stop'
$root = Join-Path $PSScriptRoot '../../ThirdParty/Xiph'
$source = Join-Path $root 'opus-1.5.2'
$archive = Join-Path $root 'opus-1.5.2.tar.gz'
$build = Join-Path $source 'build-windows-x64'
$output = Join-Path $build 'Release/opus.dll'
if (Test-Path -LiteralPath $output) { return }
New-Item -ItemType Directory -Path $root -Force | Out-Null
if (!(Test-Path -LiteralPath (Join-Path $source 'CMakeLists.txt'))) {
    Invoke-WebRequest 'https://downloads.xiph.org/releases/opus/opus-1.5.2.tar.gz' -OutFile $archive
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne '65c1d2f78b9f2fb20082c38cbe47c951ad5839345876e46941612ee87f9a7ce1') {
        throw 'Opus archive SHA-256 mismatch'
    }
    tar.exe -xf $archive -C $root
    if ($LASTEXITCODE) { throw 'Could not extract Opus' }
}
cmake -S $source -B $build -A x64 -DOPUS_BUILD_SHARED_LIBRARY=ON -DOPUS_BUILD_TESTING=OFF -DOPUS_BUILD_PROGRAMS=OFF
if ($LASTEXITCODE) { throw 'Could not configure Opus' }
cmake --build $build --config Release --parallel 4
if ($LASTEXITCODE -or !(Test-Path -LiteralPath $output)) { throw 'Could not build Opus' }
