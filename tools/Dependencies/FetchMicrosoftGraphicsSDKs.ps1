param([switch]$AgilityOnly)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$microsoft = Join-Path $root 'ThirdParty/Microsoft'
New-Item -ItemType Directory -Path $microsoft -Force | Out-Null

function Install-Package($id, $version, $folder, $hash, $runtime) {
    $target = Join-Path $microsoft $folder
    if (Test-Path -LiteralPath (Join-Path $target $runtime) -PathType Leaf) { return }
    if (Test-Path -LiteralPath $target) { throw "Incomplete SDK installation: $target" }
    New-Item -ItemType Directory -Path (Split-Path -Parent $target) -Force | Out-Null
    $id = $id.ToLowerInvariant()
    $nonce = [guid]::NewGuid().ToString('N')
    $archive = Join-Path ([IO.Path]::GetTempPath()) "idk-sdk-$nonce.zip"
    $staging = Join-Path $microsoft ".sdk-$nonce"
    try {
        Invoke-WebRequest "https://api.nuget.org/v3-flatcontainer/$id/$version/$id.$version.nupkg" -OutFile $archive
        if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $hash) { throw "$id $version package hash mismatch" }
        Expand-Archive -LiteralPath $archive -DestinationPath $staging
        if ((Get-AuthenticodeSignature (Join-Path $staging $runtime)).Status -ne 'Valid') {
            throw "$id $version runtime signature is not valid"
        }
        Move-Item -LiteralPath $staging -Destination $target
        Write-Output "Installed $id $version"
    } finally {
        if (Test-Path -LiteralPath $archive) { Remove-Item -LiteralPath $archive -Force }
    }
}

Install-Package 'Microsoft.Direct3D.D3D12' '1.621.0' 'AgilitySDK-1.621.0' '560FB6B1904812529FB505A71840674EC1F34BBE48FBA47729170370CDAF0141' 'build/native/bin/x64/D3D12Core.dll'
if ($AgilityOnly) { return }
Install-Package 'Microsoft.Web.WebView2' '1.0.4370.26' 'WebView2-1.0.4370.26' '1C0DACAC84B70109B3FD42F90C53A0BA942ABC3A87590D7A4E0CCD86E4A06CF4' 'build/native/x64/WebView2Loader.dll'
Install-Package 'Microsoft.Direct3D.DirectStorage' '1.4.0' 'DirectStorage/sdk-package-1.4.0' '0838E7F71B14ACFBD1AC7ECC5E943F6C95E4F4E679E8A67F8FF6E7C102414321' 'native/bin/x64/dstorage.dll'
Install-Package 'Microsoft.Direct3D.DXC' '1.10.2611.19' 'DXC-1.10.2611.19' 'DF55C8830E00DBDA9B43331BC9FDED0C48F9429F5CA1A5349D8B5AAC4BB22A9D' 'build/native/bin/x64/dxcompiler.dll'

$headers = Join-Path $microsoft 'DirectX-Headers-1.621.0'
if (!(Test-Path -LiteralPath (Join-Path $headers 'include/directx/d3dx12.h'))) {
    if (Test-Path -LiteralPath $headers) { throw "Incomplete DirectX-Headers installation: $headers" }
    $staging = Join-Path $microsoft ('.headers-' + [guid]::NewGuid().ToString('N'))
    & git clone --depth 1 --branch v1.621.0 https://github.com/microsoft/DirectX-Headers.git $staging
    if ($LASTEXITCODE) { throw 'DirectX-Headers download failed' }
    $commit = (& git -C $staging rev-parse HEAD).Trim()
    if ($commit -ne '4f308ef5a88aa602c512e5a1bf47801db851d79c') { throw "Unexpected DirectX-Headers commit: $commit" }
    Move-Item -LiteralPath $staging -Destination $headers
    Write-Output 'Installed Microsoft DirectX-Headers 1.621.0'
}
