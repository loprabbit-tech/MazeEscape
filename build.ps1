$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$outputDirectory = Join-Path $projectRoot "dist"
$output = Join-Path $outputDirectory "MazeEscape.exe"
$compiler = "C:\raylib\w64devkit\bin\gcc.exe"

if (-not (Test-Path -LiteralPath $compiler)) {
    throw "raylib compiler was not found at $compiler"
}

New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
& $compiler (Join-Path $PSScriptRoot "main.c") -o $output `
    -I "C:\raylib\w64devkit\include" -I "C:\raylib\raylib\src" `
    -L "C:\raylib\w64devkit\lib" `
    -lraylib -lopengl32 -lgdi32 -lwinmm -std=c11 -O2 -Wall -Wextra -mwindows

if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE" }
Copy-Item -LiteralPath (Join-Path $projectRoot "assets") -Destination $outputDirectory -Recurse -Force
Write-Host "Built: $output"
