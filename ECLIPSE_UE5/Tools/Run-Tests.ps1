# Rust 시험과 C++ 전투 코어 시험을 실행하고 물리 로그를 Docs/Evidence에 남긴다.
param([switch]$SkipRust)
. "$PSScriptRoot\env.ps1"
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$out = Join-Path $TargetDir 'core-tests'
$evidence = Join-Path $Root 'Docs\Evidence'
New-Item -ItemType Directory -Force $out, $evidence | Out-Null

if (-not $SkipRust) {
    & cargo test --lib --quiet --locked --manifest-path "$Crate\Cargo.toml"
    if ($LASTEXITCODE -ne 0) { throw 'Rust 시험 실패' }
}
& cargo build --release --quiet --locked --lib --target x86_64-pc-windows-gnullvm --manifest-path "$Crate\Cargo.toml"
if ($LASTEXITCODE -ne 0) { throw 'Rapier 빌드 실패' }
$lib = Join-Path $TargetDir 'x86_64-pc-windows-gnullvm\release\libeclipse_rapier.a'
$core = Join-Path $Root 'Source\ECLIPSE_UE5\Core'
# UE와 비슷한 조건: 예외와 RTTI 없음, 경고는 오류로 처리
$flags = @('-std=c++20', '-O2', '-fno-exceptions', '-fno-rtti', '-Wall', '-Wextra', '-Wshadow', '-Werror',
    "-I`"$core`"", "-I`"$Root\Source\ThirdParty\EclipseRapier\include`"")
$sources = @("$Root\Tests\EclipseTests.cpp", "$core\EclSpace.cpp", "$core\EclWorld.cpp", "$core\EclCombat.cpp")
$jobs = foreach ($s in $sources) {
    $o = Join-Path $out ([IO.Path]::GetFileNameWithoutExtension($s) + '.o')
    $p = Start-Process clang++ -ArgumentList ($flags + @('-c', "`"$s`"", '-o', "`"$o`"")) -NoNewWindow -PassThru
    $null = $p.Handle  # 종료 코드를 읽으려면 핸들을 미리 잡아야 한다
    [pscustomobject]@{ Process = $p; Object = $o; Source = $s }
}
foreach ($j in $jobs) { $j.Process.WaitForExit() }
$bad = $jobs | Where-Object { $_.Process.ExitCode -ne 0 }
if ($bad) { throw "C++ 컴파일 실패: $($bad.Source -join ', ')" }
& clang++ -static $jobs.Object $lib -lws2_32 -luserenv -lntdll -lbcrypt -lsynchronization -o "$out\EclipseTests.exe"
if ($LASTEXITCODE -ne 0) { throw 'C++ 링크 실패' }
$result = & "$out\EclipseTests.exe" $evidence
$code = $LASTEXITCODE
$result
[IO.File]::WriteAllLines("$evidence\core-tests.txt", [string[]]$result)
if ($code -ne 0) { throw "전투 코어 시험 실패: $code" }
