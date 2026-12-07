param()
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path (Split-Path $PSScriptRoot -Parent) '..'))
$destination=Join-Path $root 'ThirdParty/Microsoft/MsQuic-2.6.4-OpenSSL'
if((Test-Path (Join-Path $destination 'build/native/include/msquic.h')) -and (Test-Path (Join-Path $destination 'build/native/bin/x64/msquic.dll'))){return}
$url='https://api.nuget.org/v3-flatcontainer/microsoft.native.quic.msquic.openssl/2.6.4/microsoft.native.quic.msquic.openssl.2.6.4.nupkg'
$sha='370BAF73845AC516A7ACB53394EBF889CA947F7826A0E74F8F8C332B3627ADB5'
New-Item -ItemType Directory -Force -Path $destination | Out-Null
$archive=Join-Path $destination 'msquic.zip'
Invoke-WebRequest $url -OutFile $archive
if((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash-ne $sha){throw 'MsQuic package SHA-256 mismatch'}
Expand-Archive -LiteralPath $archive -DestinationPath $destination -Force
Write-Output 'Installed Microsoft MsQuic 2.6.4 OpenSSL runtime and headers (pinned package verified).'
