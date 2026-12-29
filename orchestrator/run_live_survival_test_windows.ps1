$ErrorActionPreference = "Stop"

$OrchestratorRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot = Split-Path -Parent $OrchestratorRoot
$BuildRoot = Join-Path $RepoRoot "engine\build"
$EnvFile = Join-Path $OrchestratorRoot ".env"
$Python = Join-Path $OrchestratorRoot ".venv\Scripts\python.exe"
$EditorTestExe = Join-Path $BuildRoot "Release\aige_editor_approved_plan_handoff_tests.exe"
$ValidationRunnerExe = Join-Path $BuildRoot "Release\aige_project_validation_runner.exe"

function Stop-WithMessage([string]$Message) {
    Write-Error $Message
    exit 1
}

if (-not (Test-Path -LiteralPath $EnvFile -PathType Leaf)) {
    Stop-WithMessage "Arquivo orchestrator\.env nao encontrado. Copie .env.example para .env e configure OPENAI_API_KEY."
}

$Settings = @{}
foreach ($Line in Get-Content -LiteralPath $EnvFile) {
    $Trimmed = $Line.Trim()
    if (-not $Trimmed -or $Trimmed.StartsWith("#")) { continue }
    $Separator = $Trimmed.IndexOf("=")
    if ($Separator -lt 1) { continue }
    $Name = $Trimmed.Substring(0, $Separator).Trim()
    $Value = $Trimmed.Substring($Separator + 1).Trim()
    if (($Value.StartsWith('"') -and $Value.EndsWith('"')) -or
        ($Value.StartsWith("'") -and $Value.EndsWith("'"))) {
        $Value = $Value.Substring(1, $Value.Length - 2)
    }
    $Settings[$Name] = $Value
}

if (-not $Settings.ContainsKey("OPENAI_API_KEY") -or
    [string]::IsNullOrWhiteSpace($Settings["OPENAI_API_KEY"])) {
    Stop-WithMessage "OPENAI_API_KEY nao esta configurada em orchestrator\.env. A chave fica somente no seu PC."
}

if (-not (Test-Path -LiteralPath $Python -PathType Leaf)) {
    Stop-WithMessage "Ambiente Python nao encontrado. Execute orchestrator\start_windows.bat primeiro para criar .venv e instalar dependencias."
}

$env:OPENAI_API_KEY = $Settings["OPENAI_API_KEY"]
$env:AIGE_RUN_LIVE_PROVIDER_TESTS = "1"
$env:AIGE_RUN_LIVE_EDITOR_E2E = "1"
$env:AIGE_EDITOR_HANDOFF_TEST_EXE = $EditorTestExe
$env:AIGE_PROJECT_VALIDATION_RUNNER_EXE = $ValidationRunnerExe

if ($Settings.ContainsKey("AIGE_WORKSPACE")) {
    $env:AIGE_WORKSPACE = $Settings["AIGE_WORKSPACE"]
}

Write-Host "Configurando AIGE para Windows x64..."
& cmake -S (Join-Path $RepoRoot "engine") -B $BuildRoot -G "Visual Studio 18 2026" -A x64
if ($LASTEXITCODE -ne 0) { Stop-WithMessage "Falha ao configurar o projeto CMake." }

Write-Host "Compilando AIGE e os validadores de gameplay..."
& cmake --build $BuildRoot --config Release --parallel 4
if ($LASTEXITCODE -ne 0) { Stop-WithMessage "Falha na compilacao. Nenhum teste com API foi iniciado." }

foreach ($Executable in @($EditorTestExe, $ValidationRunnerExe)) {
    if (-not (Test-Path -LiteralPath $Executable -PathType Leaf)) {
        Stop-WithMessage "Executavel de validacao nao encontrado: $Executable"
    }
}

Write-Host "Executando o teste opt-in com o provedor real e o Editor nativo."
Write-Host "A chamada ao provedor pode consumir creditos da API. A chave nao sera exibida."
Push-Location $OrchestratorRoot
try {
    & $Python -m pytest -q tests/test_api.py::test_live_openai_provider_generates_a_playable_vertical_slice_when_opted_in
    $TestExitCode = $LASTEXITCODE
}
finally {
    Pop-Location
}

if ($TestExitCode -ne 0) {
    Stop-WithMessage "O teste de sobrevivencia falhou. Consulte a saida acima; nenhum PR foi mesclado."
}

Write-Host "SUCESSO: a proposta real foi aprovada, consumida pelo Editor e validada no runtime."
