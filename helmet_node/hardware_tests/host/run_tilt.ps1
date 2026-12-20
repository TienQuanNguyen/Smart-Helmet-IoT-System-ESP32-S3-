$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$gcc = (Get-Command gcc -CommandType Application | Select-Object -First 1).Source
$oldPath = $env:PATH
try {
    $env:PATH = (Split-Path $gcc) + ';' + $oldPath
    $flags = @('-std=c11', '-Wall', '-Wextra', '-Werror',
        "-I$PSScriptRoot/stubs", "-I$root/main",
        "-I$root/components/system_state/include",
        "-I$root/components/accident_detector/include",
        "-I$root/components/event_manager/include")
    $sources = @("$PSScriptRoot/test_tilt.c",
        "$root/components/accident_detector/accident_detector.c",
        "$root/components/system_state/system_state.c")
    foreach ($case in 'default','off','on','candidate') {
        $options = @()
        if ($case -ne 'default') {
            $enabled = [int]($case -ne 'off')
            $options += "-DHELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY=$enabled"
        }
        if ($case -eq 'candidate') { $options += '-DHELMET_HOST_TEST_TILT_DEG=57.0f' }
        $exe = Join-Path $env:TEMP "helmet_tilt_${PID}_$case.exe"
        & $gcc @flags @options @sources -lm -o $exe
        if ($LASTEXITCODE) { throw "Compilation failed ($case)" }
        & $exe
        if ($LASTEXITCODE) { throw "Tilt test failed ($case)" }
    }
} finally {
    $env:PATH = $oldPath
}
