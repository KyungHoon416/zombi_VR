# Rapier 정적 라이브러리를 대상별로 빌드해 ThirdParty 폴더에 넣는다.
# 정적 라이브러리 생성에는 링커가 필요 없어 Windows에서 iOS용도 만들 수 있다.
# 앱 링크와 실행은 별도 검증이 필요하다.
param([string[]]$Platforms = @('Win64', 'IOS', 'Android'))
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\env.ps1"
$map = @{
    Win64   = @('x86_64-pc-windows-msvc', 'eclipse_rapier.lib')
    IOS     = @('aarch64-apple-ios', 'libeclipse_rapier.a')
    Android = @('aarch64-linux-android', 'libeclipse_rapier.a')
}
# 배포 바이너리에 빌드한 PC의 경로를 남기지 않는다
$cargoHome = if ($env:CARGO_HOME) { $env:CARGO_HOME } else { Join-Path $env:USERPROFILE '.cargo' }
$sysroot = (& rustc --print sysroot)
$env:CARGO_ENCODED_RUSTFLAGS = @("--remap-path-prefix=$cargoHome=cargo", "--remap-path-prefix=$Crate=eclipse_rapier", "--remap-path-prefix=$sysroot=rust") -join [char]0x1f
$cargoArgs = @('build', '--release', '--locked', '--quiet', '--lib', '--manifest-path', "$Crate\Cargo.toml")
foreach ($p in $Platforms) { $cargoArgs += @('--target', $map[$p][0]) }
$ErrorActionPreference = 'Continue'
& cargo @cargoArgs
if ($LASTEXITCODE -ne 0) { throw "cargo build 실패: $LASTEXITCODE" }
$ErrorActionPreference = 'Stop'
foreach ($p in $Platforms) {
    $dst = Join-Path $Root "Source\ThirdParty\EclipseRapier\lib\$p"
    New-Item -ItemType Directory -Force $dst | Out-Null
    Copy-Item (Join-Path $TargetDir "$($map[$p][0])\release\$($map[$p][1])") $dst -Force
    $f = Get-Item (Join-Path $dst $map[$p][1])
    if ($p -ne 'Win64' -and (Get-Command llvm-strip -ErrorAction SilentlyContinue)) {
        & llvm-strip --strip-debug $f.FullName  # COFF 라이브러리는 지원하지 않는다
        $f.Refresh()
    }
    '{0}: {1:N1} MB' -f $p, ($f.Length / 1MB)
}
Remove-Item Env:CARGO_ENCODED_RUSTFLAGS
