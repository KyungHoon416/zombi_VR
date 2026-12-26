# UE가 쓰는 MSVC로 전투 코어를 컴파일하고, 저장소에 든 Win64 Rapier 라이브러리와 링크해 시험한다.
# Rust와 llvm-mingw 없이 Visual Studio만 있으면 된다. 저장된 물리 로그는 바꾸지 않는다.
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw 'Visual Studio가 없습니다' }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'C++ 도구가 없습니다' }
$out = Join-Path ([IO.Path]::GetTempPath()) 'eclipse-msvc-tests'
New-Item -ItemType Directory -Force $out | Out-Null
$core = "$root\Source\ECLIPSE_UE5\Core"
$rapier = "$root\Source\ThirdParty\EclipseRapier"
# /MD는 UE의 런타임, 시스템 라이브러리는 EclipseRapier.Build.cs와 같은 목록
$lines = @(
    '@echo off'
    "call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul || exit /b 1"
    "cd /d `"$out`" || exit /b 1"
    "cl /nologo /MP /std:c++20 /O2 /MD /GR- /W4 /WX /utf-8 /D_HAS_EXCEPTIONS=0 /D_CRT_SECURE_NO_WARNINGS /I`"$core`" /I`"$rapier\include`" `"$root\Tests\EclipseTests.cpp`" `"$core\EclSpace.cpp`" `"$core\EclWorld.cpp`" `"$core\EclCombat.cpp`" /Fe:EclipseTests.exe /link `"$rapier\lib\Win64\eclipse_rapier.lib`" synchronization.lib ntdll.lib userenv.lib ws2_32.lib bcrypt.lib || exit /b 1"
    '.\EclipseTests.exe .'
)
[IO.File]::WriteAllLines("$out\build.bat", [string[]]$lines, [Text.Encoding]::Default)
$ErrorActionPreference = 'Continue'
& cmd /c "`"$out\build.bat`""
$code = $LASTEXITCODE
if ($code -ne 0) { throw "MSVC 시험 실패: $code" }
foreach ($name in 'chase.csv', 'contact.csv') {
    $same = (Get-FileHash "$out\$name").Hash -eq (Get-FileHash "$root\Docs\Evidence\$name").Hash
    "$name 이 저장된 clang 로그와 $(if ($same) { '완전히 같음' } else { '다름' })"
}
