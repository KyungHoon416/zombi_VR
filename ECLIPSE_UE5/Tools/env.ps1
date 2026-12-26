# 휴대용 도구 경로 설정. 다른 PC에서는 ECLIPSE_TOOLS 환경 변수로 위치를 바꾼다.
if (-not $env:ECLIPSE_TOOLS) {
    $env:ECLIPSE_TOOLS = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\eclipse_tools'))
}
$t = $env:ECLIPSE_TOOLS
if (Test-Path "$t\rustup") {
    $env:RUSTUP_HOME = "$t\rustup"
    $env:CARGO_HOME = "$t\cargo"
    $env:CARGO_TARGET_DIR = "$t\target"
    $llvm = (Get-ChildItem "$t\llvm" -Directory | Select-Object -First 1).FullName
    $env:PATH = "$t\cargo\bin;$llvm\bin;$t\git\cmd;$env:PATH"
}
$Root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$Crate = Join-Path $Root 'Native\eclipse_rapier'
$TargetDir = if ($env:CARGO_TARGET_DIR) { $env:CARGO_TARGET_DIR } else { Join-Path $Crate 'target' }
